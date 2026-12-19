// Хранение на диске: резервные копии, откат транзакций, одновременная работа.
// База в памяти такие ошибки скрывает, поэтому здесь используются настоящие файлы.

#include "stockkeeper/application.h"
#include "stockkeeper/util.h"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

using namespace sk;
namespace fs = std::filesystem;

class StorageTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Имя теста в пути: ctest запускает тесты параллельно.
        dir = fs::path(::testing::TempDir()) /
              (std::string("sk_") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(dir);
        fs::create_directories(dir);
        dbPath = (dir / "main.db").string();

        Application app(dbPath);
        user.login = "manager";
        user.role = Role::Manager;
        app.users.save(user);
        product.sku = "A-1";
        product.name = "Товар";
        product.price = Money::parse("10.00");
        app.products.save(product);
        post(app, DocType::Receipt, 10);
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    void post(Application& app, DocType type, double qty) const {
        auto d = Document::create(type);
        d->counterparty = "Контрагент";
        d->addLine(product, qty, product.price);
        app.stock.post(*d, user);
    }

    fs::path dir;
    std::string dbPath;
    User user;
    Product product;
};

TEST_F(StorageTest, DataSurvivesReopen) {
    Application app(dbPath);
    EXPECT_DOUBLE_EQ(app.stock.quantityOf(product), 10);
    EXPECT_EQ(app.stock.history(product.id, "", "").size(), 1u);
}

TEST_F(StorageTest, RestoreReturnsStateOfBackupMoment) {
    Application app(dbPath);
    std::string copy = (dir / "copy.db").string();
    app.db.backupTo(copy);
    post(app, DocType::Issue, 7);
    ASSERT_DOUBLE_EQ(app.stock.quantityOf(product), 3);

    app.db.restoreFrom(copy);
    EXPECT_DOUBLE_EQ(app.stock.quantityOf(product), 10);
    EXPECT_EQ(app.documents.list({}).size(), 1u);
    EXPECT_TRUE(app.stock.checkInvariant().empty());
    // После восстановления с базой можно работать дальше.
    post(app, DocType::Issue, 4);
    EXPECT_DOUBLE_EQ(app.stock.quantityOf(product), 6);
}

TEST_F(StorageTest, BackupIsSelfContainedFile) {
    Application app(dbPath);
    fs::path copy = dir / "copy.db";
    app.db.backupTo(copy.string());
    EXPECT_FALSE(fs::exists(copy.string() + "-wal"));
    // Байты 18–19 заголовка SQLite: 1 — обычный журнал, 2 — WAL. Копию в режиме WAL
    // нельзя открыть с носителя, доступного только для чтения.
    std::ifstream in(copy, std::ios::binary);
    std::string header(20, '\0');
    in.read(&header[0], 20);
    EXPECT_EQ(header[18], 1);
    EXPECT_EQ(header[19], 1);
}

TEST_F(StorageTest, RestoreRejectsForeignFilesAndKeepsData) {
    Application app(dbPath);
    std::string text = (dir / "notes.txt").string();
    std::ofstream(text) << std::string(4096, 'x');
    EXPECT_THROW(app.db.restoreFrom(text), UserError);
    std::string empty = (dir / "empty.db").string();
    std::ofstream(empty).flush();  // пустой файл — корректная, но чужая база SQLite
    EXPECT_THROW(app.db.restoreFrom(empty), UserError);
    EXPECT_THROW(app.db.restoreFrom((dir / "absent.db").string()), UserError);
    EXPECT_DOUBLE_EQ(app.stock.quantityOf(product), 10);
}

TEST_F(StorageTest, UncommittedWorkIsLostOnClose) {
    {
        Application app(dbPath);
        app.db.beginTransaction();
        post(app, DocType::Issue, 6);
        // Соединение закрывается без commit — как при аварийном завершении.
    }
    Application app(dbPath);
    EXPECT_DOUBLE_EQ(app.stock.quantityOf(product), 10);
    EXPECT_TRUE(app.stock.checkInvariant().empty());
}

TEST_F(StorageTest, InnerRollbackKeepsOuterTransaction) {
    Application app(dbPath);
    Transaction outer(app.db);
    Category kept{0, "Остаётся"};
    app.categories.save(kept);
    {
        Transaction inner(app.db);
        Category dropped{0, "Откатывается"};
        app.categories.save(dropped);
    }
    outer.commit();
    EXPECT_TRUE(app.categories.findByName("Остаётся").has_value());
    EXPECT_FALSE(app.categories.findByName("Откатывается").has_value());
}

// NFR-15: несколько рабочих мест списывают один и тот же товар. Продать можно
// ровно то, что есть, и никто не должен получить ошибку занятой базы.
TEST_F(StorageTest, ConcurrentIssuesNeverOversell) {
    std::atomic<int> sold{0};
    std::atomic<int> rejected{0};
    std::atomic<int> unexpected{0};
    std::vector<std::thread> workers;
    for (int w = 0; w < 5; ++w) {
        workers.emplace_back([&] {
            try {
                Application app(dbPath);
                for (int i = 0; i < 4; ++i) {
                    try {
                        post(app, DocType::Issue, 1);
                        ++sold;
                    } catch (const UserError&) {
                        ++rejected;
                    }
                }
            } catch (const std::exception& e) {
                ++unexpected;
                ADD_FAILURE() << e.what();
            }
        });
    }
    for (auto& t : workers) t.join();
    EXPECT_EQ(unexpected, 0);
    EXPECT_EQ(sold, 10);
    EXPECT_EQ(rejected, 10);
    Application app(dbPath);
    EXPECT_DOUBLE_EQ(app.stock.quantityOf(product), 0);
    EXPECT_TRUE(app.stock.checkInvariant().empty());
}

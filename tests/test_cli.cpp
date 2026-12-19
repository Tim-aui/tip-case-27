// Слой представления: команды выполняются так же, как из консоли, — через
// CliController::run с файлом базы и файлом сессии.

#include "stockkeeper/cli_controller.h"
#include "stockkeeper/util.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace sk;
namespace fs = std::filesystem;

namespace {
const std::string kExamples = STOCKKEEPER_EXAMPLES_DIR;
}

class CliTest : public ::testing::Test {
protected:
    struct Result {
        int code;
        std::string out;
        std::string err;
    };

    void SetUp() override {
        dir = fs::path(::testing::TempDir()) /
              (std::string("cli_") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(dir);
        fs::create_directories(dir);
        db = (dir / "test.db").string();
        Application app(db);
        for (Role r : {Role::Storekeeper, Role::Manager, Role::Admin}) {
            User u;
            u.login = roleToString(r);
            u.role = r;
            app.users.save(u);
            app.db.prepare("INSERT INTO sessions(token, user_id, created_at) VALUES (?, ?, ?)")
                .bind(1, "token-" + u.login).bind(2, u.id).bind(3, nowTimestamp()).run();
        }
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    /// Запуск без входа в систему.
    Result run(std::vector<std::string> args) const {
        args.insert(args.begin(), {"stockkeeper", "--db", db});
        std::vector<char*> argv;
        for (auto& a : args) argv.push_back(&a[0]);
        std::ostringstream out, err;
        CliController cli(out, err);
        int code = cli.run(static_cast<int>(argv.size()), argv.data());
        return {code, out.str(), err.str()};
    }
    /// Запуск от имени пользователя с ролью.
    Result as(Role role, std::vector<std::string> args) const {
        std::ofstream(db + ".session") << "token-" << roleToString(role) << '\n';
        Result r = run(std::move(args));
        fs::remove(db + ".session");
        return r;
    }
    /// Команда, которая обязана завершиться успешно.
    std::string ok(Role role, const std::vector<std::string>& args) const {
        Result r = as(role, args);
        EXPECT_EQ(r.code, 0) << args[0] << ": " << r.err;
        return r.out;
    }
    void loadExamples() const {
        ok(Role::Manager, {"import", "suppliers", kExamples + "/suppliers_cp1251.csv"});
        ok(Role::Manager, {"import", "products", kExamples + "/products.csv"});
        ok(Role::Manager, {"import", "stock", kExamples + "/opening_stock.csv"});
    }
    double quantity(const std::string& sku) const {
        Application app(db);
        return app.stock.quantityOf(app.products.require(sku));
    }

    fs::path dir;
    std::string db;
};

TEST_F(CliTest, HelpAndUnknownCommand) {
    EXPECT_EQ(run({"help"}).code, 0);
    EXPECT_NE(run({"issue", "--help"}).out.find("--to ПОЛУЧАТЕЛЬ"), std::string::npos);
    EXPECT_EQ(run({"nonsense"}).code, 1);
    // Опечатка в опции не должна молча игнорироваться.
    EXPECT_EQ(as(Role::Manager, {"stock", "--bellow-min", "1"}).code, 1);
}

TEST_F(CliTest, EveryDataCommandRequiresLogin) {
    for (const auto& args : std::vector<std::vector<std::string>>{
             {"stock"}, {"find", "x"}, {"category", "list"}, {"supplier", "list"}, {"product", "list"},
             {"doc", "list"}, {"report", "stock"}, {"audit"}, {"check"}}) {
        Result r = run(args);
        EXPECT_EQ(r.code, 1) << args[0];
        EXPECT_NE(r.err.find("Требуется вход"), std::string::npos) << args[0];
        EXPECT_TRUE(r.out.empty()) << args[0] << " выводит данные без входа";
    }
}

// Матрица прав (таблица 3.1 SRS) на уровне команд: забытая проверка прав в
// обработчике — это дыра, которую тест User::can не увидит.
TEST_F(CliTest, PermissionMatrixIsEnforcedByCommands) {
    loadExamples();
    struct Case {
        std::vector<std::string> args;
        bool storekeeper, manager, admin;
    };
    const std::vector<Case> cases = {
        {{"find", "перчатки"}, true, true, true},
        {{"stock"}, true, true, true},
        {{"receive", "--supplier", "МедСнаб", "--sku", "A-100", "--qty", "1"}, true, true, false},
        {{"issue", "--to", "Клиент", "--sku", "A-101", "--qty", "1"}, true, true, false},
        {{"inventory", "start", "--out", (dir / "opis.csv").string()}, true, true, false},
        {{"doc", "storno", "НЕТ"}, true, true, false},
        {{"category", "add", "Новая"}, false, true, false},
        {{"supplier", "add", "Новый"}, false, true, false},
        {{"product", "add", "N-1", "--name", "Новый"}, false, true, false},
        {{"product", "edit", "A-100", "--price", "1"}, false, true, false},
        {{"product", "archive", "K-501"}, false, true, false},
        {{"import", "products", kExamples + "/products.csv"}, false, true, false},
        {{"export", "products", (dir / "p.csv").string()}, false, true, false},
        {{"reorder", "check"}, false, true, false},
        {{"order", "list"}, false, true, false},
        {{"report", "stock"}, false, true, false},
        {{"report", "movement"}, false, true, false},
        {{"report", "abc"}, false, true, false},
        {{"user", "list"}, false, false, true},
        {{"user", "block", "storekeeper-absent"}, false, false, true},
        {{"audit"}, false, false, true},
        {{"backup", "--dir", (dir / "bk").string()}, false, false, true},
        {{"restore", "нет-файла"}, false, false, true},
        {{"check"}, false, false, true},
    };
    for (const auto& c : cases) {
        std::string name = c.args[0] + " " + (c.args.size() > 1 ? c.args[1] : "");
        // Код 2 — «нет прав»; любой другой означает, что проверка прав пройдена.
        EXPECT_EQ(as(Role::Storekeeper, c.args).code != 2, c.storekeeper) << "кладовщик: " << name;
        EXPECT_EQ(as(Role::Manager, c.args).code != 2, c.manager) << "менеджер: " << name;
        EXPECT_EQ(as(Role::Admin, c.args).code != 2, c.admin) << "администратор: " << name;
    }
    EXPECT_NE(ok(Role::Admin, {"audit", "--action", "access_denied"}).find("storekeeper"), std::string::npos);
}

// Главный сценарий SRS: отказ при нехватке → расход → автозаказ → приход по заказу.
TEST_F(CliTest, IssueReorderAndReceiptByOrder) {
    loadExamples();
    Result refused = as(Role::Storekeeper, {"issue", "--to", "ООО Ромашка", "--sku", "A-101", "--qty", "1", "--sku",
                                            "A-100", "--qty", "50"});
    EXPECT_EQ(refused.code, 1);
    EXPECT_NE(refused.err.find("требуется 50, доступно 12"), std::string::npos) << refused.err;
    EXPECT_DOUBLE_EQ(quantity("A-100"), 12);
    EXPECT_DOUBLE_EQ(quantity("A-101"), 30);

    std::string out = ok(Role::Storekeeper, {"issue", "--to", "ООО Ромашка", "--sku", "A-100", "--qty", "5"});
    EXPECT_NE(out.find("Остаток A-100: 7 (ниже минимума)"), std::string::npos) << out;
    EXPECT_NE(out.find("ЗП-0001"), std::string::npos) << out;

    // Приход по неутверждённому заказу невозможен.
    EXPECT_EQ(as(Role::Storekeeper, {"receive", "--order", "ЗП-0001"}).code, 1);
    ok(Role::Manager, {"order", "approve", "ЗП-0001"});
    ok(Role::Storekeeper, {"receive", "--order", "ЗП-0001"});
    EXPECT_DOUBLE_EQ(quantity("A-100"), 57);
    // Заказ закрыт, поэтому принять товар по нему второй раз нельзя.
    EXPECT_EQ(as(Role::Storekeeper, {"receive", "--order", "ЗП-0001"}).code, 1);
    EXPECT_DOUBLE_EQ(quantity("A-100"), 57);
    ok(Role::Admin, {"check"});
}

TEST_F(CliTest, InventoryThroughExportedFile) {
    loadExamples();
    std::string path = (dir / "opis.csv").string();
    ok(Role::Storekeeper, {"inventory", "start", "--category", "СИЗ", "--out", path});
    // Заполняем столбец «Факт» в выгруженном файле, как это делает кладовщик.
    std::stringstream ss;
    ss << std::ifstream(path, std::ios::binary).rdbuf();
    std::string text = ss.str();
    std::string row = ";B-04;30;";
    auto at = text.find(row);
    ASSERT_NE(at, std::string::npos) << text;
    text.insert(at + row.size(), "28");
    std::ofstream(path, std::ios::binary) << text;

    ok(Role::Storekeeper, {"inventory", "load", "ИНВ-0001", path});
    EXPECT_NE(ok(Role::Storekeeper, {"inventory", "diff", "ИНВ-0001"}).find("-900.00"), std::string::npos);
    ok(Role::Storekeeper, {"inventory", "post", "ИНВ-0001"});
    EXPECT_DOUBLE_EQ(quantity("A-101"), 28);
    EXPECT_DOUBLE_EQ(quantity("A-100"), 12);  // не пересчитан — не изменился
}

TEST_F(CliTest, BadImportReportsLinesAndChangesNothing) {
    Result r = as(Role::Manager, {"import", "products", kExamples + "/bad_products.csv"});
    EXPECT_EQ(r.code, 1);
    for (const char* line : {"строка 3", "строка 4", "строка 5"}) EXPECT_NE(r.err.find(line), std::string::npos);
    Application app(db);
    EXPECT_TRUE(app.products.findAll({}).empty());
}

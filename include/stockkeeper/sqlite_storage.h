#pragma once
/// @file sqlite_storage.h
/// Подключение к базе SQLite: подготовленные выражения, транзакции,
/// схема данных, резервное копирование (NFR-3, NFR-6, NFR-15, FR-29, FR-30).

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

namespace sk {

/// Ошибка СУБД.
class DbError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Подготовленное выражение. Параметры передаются только через bind (NFR-6).
class Statement {
public:
    Statement(sqlite3* db, const std::string& sql);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&& o) noexcept;

    Statement& bind(int idx, int v);
    Statement& bind(int idx, std::int64_t v);
    Statement& bind(int idx, double v);
    Statement& bind(int idx, const std::string& v);
    Statement& bind(int idx, const char* v) { return bind(idx, std::string(v)); }
    Statement& bind(int idx, std::optional<int> v);
    Statement& bindNull(int idx);

    /// Шаг выполнения: true — есть строка результата.
    bool step();
    /// Выполнить выражение, не возвращающее строк.
    void run();
    /// Сброс для повторного выполнения с новыми параметрами.
    void reset();

    int colInt(int i) const;
    std::int64_t colInt64(int i) const;
    double colDouble(int i) const;
    std::string colText(int i) const;
    std::optional<int> colOptInt(int i) const;
    bool isNull(int i) const;

private:
    sqlite3* db_;
    sqlite3_stmt* st_ = nullptr;
};

class SqliteStorage {
public:
    /// Открывает (создаёт) базу и применяет схему.
    explicit SqliteStorage(const std::string& path);
    ~SqliteStorage();
    SqliteStorage(const SqliteStorage&) = delete;
    SqliteStorage& operator=(const SqliteStorage&) = delete;

    Statement prepare(const std::string& sql);
    void exec(const std::string& sql);
    std::int64_t lastInsertId() const;
    int changes() const;

    /// Вложенные транзакции реализованы через SAVEPOINT.
    void beginTransaction();
    void commit();
    void rollback();

    /// Онлайн-копия базы в файл (sqlite3_backup).
    void backupTo(const std::string& file);
    /// Восстановление базы из файла копии.
    void restoreFrom(const std::string& file);

    const std::string& path() const { return path_; }

    static constexpr int kSchemaVersion = 1;

private:
    void migrate();
    sqlite3* db_ = nullptr;
    std::string path_;
    int depth_ = 0;
};

/// RAII-транзакция: откатывается, если не была зафиксирована.
class Transaction {
public:
    explicit Transaction(SqliteStorage& db) : db_(db) { db_.beginTransaction(); }
    ~Transaction() {
        if (!done_) {
            try { db_.rollback(); } catch (...) {}
        }
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    void commit() { db_.commit(); done_ = true; }

private:
    SqliteStorage& db_;
    bool done_ = false;
};

} // namespace sk

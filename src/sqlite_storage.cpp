#include "stockkeeper/sqlite_storage.h"

#include "stockkeeper/util.h"

#include <sqlite3.h>

namespace sk {

namespace {

const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS meta (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS users (
    id              INTEGER PRIMARY KEY,
    login           TEXT NOT NULL UNIQUE,
    password_hash   TEXT NOT NULL,
    salt            TEXT NOT NULL,
    role            TEXT NOT NULL CHECK (role IN ('storekeeper','manager','admin')),
    active          INTEGER NOT NULL DEFAULT 1,
    failed_attempts INTEGER NOT NULL DEFAULT 0,
    locked_until    TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS sessions (
    token      TEXT PRIMARY KEY,
    user_id    INTEGER NOT NULL REFERENCES users(id),
    created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS categories (
    id   INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE
);
CREATE TABLE IF NOT EXISTS suppliers (
    id             INTEGER PRIMARY KEY,
    name           TEXT NOT NULL UNIQUE,
    inn            TEXT NOT NULL DEFAULT '',
    contacts       TEXT NOT NULL DEFAULT '',
    lead_time_days INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS products (
    id          INTEGER PRIMARY KEY,
    sku         TEXT NOT NULL UNIQUE,
    name        TEXT NOT NULL,
    unit        TEXT NOT NULL,
    price_kop   INTEGER NOT NULL DEFAULT 0,
    category_id INTEGER REFERENCES categories(id),
    location    TEXT NOT NULL DEFAULT '',
    min_stock   REAL NOT NULL DEFAULT 0,
    reorder_qty REAL NOT NULL DEFAULT 0,
    supplier_id INTEGER REFERENCES suppliers(id),
    archived    INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS stock (
    product_id INTEGER PRIMARY KEY REFERENCES products(id),
    quantity   REAL NOT NULL CHECK (quantity >= -0.000001)
);
CREATE TABLE IF NOT EXISTS documents (
    id           INTEGER PRIMARY KEY,
    type         TEXT NOT NULL,
    number       TEXT NOT NULL UNIQUE,
    ext_number   TEXT NOT NULL DEFAULT '',
    date         TEXT NOT NULL,
    status       TEXT NOT NULL,
    author_id    INTEGER NOT NULL REFERENCES users(id),
    counterparty TEXT NOT NULL DEFAULT '',
    supplier_id  INTEGER REFERENCES suppliers(id),
    reversal_of  INTEGER REFERENCES documents(id),
    based_on     INTEGER REFERENCES documents(id),
    comment      TEXT NOT NULL DEFAULT '',
    created_at   TEXT NOT NULL,
    posted_at    TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS document_lines (
    id          INTEGER PRIMARY KEY,
    document_id INTEGER NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
    line_no     INTEGER NOT NULL,
    product_id  INTEGER NOT NULL REFERENCES products(id),
    quantity    REAL NOT NULL,
    price_kop   INTEGER NOT NULL DEFAULT 0,
    book_qty    REAL NOT NULL DEFAULT 0,
    counted     INTEGER NOT NULL DEFAULT 1
);
CREATE INDEX IF NOT EXISTS ix_lines_doc ON document_lines(document_id);
CREATE TABLE IF NOT EXISTS movements (
    id          INTEGER PRIMARY KEY,
    product_id  INTEGER NOT NULL REFERENCES products(id),
    delta       REAL NOT NULL,
    document_id INTEGER NOT NULL REFERENCES documents(id),
    user_id     INTEGER NOT NULL REFERENCES users(id),
    ts          TEXT NOT NULL,
    doc_date    TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS ix_mov_product ON movements(product_id, doc_date);
CREATE INDEX IF NOT EXISTS ix_mov_date ON movements(doc_date);
CREATE TABLE IF NOT EXISTS counters (
    type TEXT PRIMARY KEY,
    last INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS audit (
    id      INTEGER PRIMARY KEY,
    ts      TEXT NOT NULL,
    user_id INTEGER,
    login   TEXT NOT NULL DEFAULT '',
    action  TEXT NOT NULL,
    details TEXT NOT NULL DEFAULT ''
);
CREATE TRIGGER IF NOT EXISTS audit_no_update BEFORE UPDATE ON audit
BEGIN SELECT RAISE(ABORT, 'журнал аудита не редактируется'); END;
CREATE TRIGGER IF NOT EXISTS audit_no_delete BEFORE DELETE ON audit
BEGIN SELECT RAISE(ABORT, 'журнал аудита не редактируется'); END;
CREATE TRIGGER IF NOT EXISTS movements_no_update BEFORE UPDATE ON movements
BEGIN SELECT RAISE(ABORT, 'движения не редактируются'); END;
)SQL";

/// SQL-функция sk_lower(text): нижний регистр с поддержкой кириллицы.
void skLower(sqlite3_context* ctx, int argc, sqlite3_value** argv) {
    if (argc != 1 || sqlite3_value_type(argv[0]) == SQLITE_NULL) {
        sqlite3_result_null(ctx);
        return;
    }
    const auto* text = reinterpret_cast<const char*>(sqlite3_value_text(argv[0]));
    std::string lower = utf8ToLower(text ? text : "");
    sqlite3_result_text(ctx, lower.c_str(), static_cast<int>(lower.size()), SQLITE_TRANSIENT);
}

} // namespace

// --------------------------------------------------------------- Statement

Statement::Statement(sqlite3* db, const std::string& sql) : db_(db) {
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st_, nullptr) != SQLITE_OK) {
        throw DbError(std::string("Ошибка SQL: ") + sqlite3_errmsg(db));
    }
}

Statement::~Statement() { sqlite3_finalize(st_); }

Statement::Statement(Statement&& o) noexcept : db_(o.db_), st_(o.st_) { o.st_ = nullptr; }

Statement& Statement::bind(int idx, int v) {
    sqlite3_bind_int(st_, idx, v);
    return *this;
}
Statement& Statement::bind(int idx, std::int64_t v) {
    sqlite3_bind_int64(st_, idx, v);
    return *this;
}
Statement& Statement::bind(int idx, double v) {
    sqlite3_bind_double(st_, idx, v);
    return *this;
}
Statement& Statement::bind(int idx, const std::string& v) {
    sqlite3_bind_text(st_, idx, v.c_str(), static_cast<int>(v.size()), SQLITE_TRANSIENT);
    return *this;
}
Statement& Statement::bind(int idx, std::optional<int> v) {
    return v ? bind(idx, *v) : bindNull(idx);
}
Statement& Statement::bindNull(int idx) {
    sqlite3_bind_null(st_, idx);
    return *this;
}

bool Statement::step() {
    int rc = sqlite3_step(st_);
    if (rc == SQLITE_ROW) return true;
    if (rc == SQLITE_DONE) return false;
    std::string msg = sqlite3_errmsg(db_);
    if (rc == SQLITE_CONSTRAINT) throw DbError("Нарушение ограничения данных: " + msg);
    if (rc == SQLITE_BUSY) throw DbError("База данных занята другим пользователем, повторите попытку");
    throw DbError("Ошибка базы данных: " + msg);
}

void Statement::run() {
    while (step()) {
    }
}

void Statement::reset() {
    sqlite3_reset(st_);
    sqlite3_clear_bindings(st_);
}

int Statement::colInt(int i) const { return sqlite3_column_int(st_, i); }
std::int64_t Statement::colInt64(int i) const { return sqlite3_column_int64(st_, i); }
double Statement::colDouble(int i) const { return sqlite3_column_double(st_, i); }
std::string Statement::colText(int i) const {
    const auto* t = reinterpret_cast<const char*>(sqlite3_column_text(st_, i));
    return t ? std::string(t) : std::string();
}
std::optional<int> Statement::colOptInt(int i) const {
    if (isNull(i)) return std::nullopt;
    return colInt(i);
}
bool Statement::isNull(int i) const { return sqlite3_column_type(st_, i) == SQLITE_NULL; }

// ----------------------------------------------------------- SqliteStorage

SqliteStorage::SqliteStorage(const std::string& path) : path_(path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        std::string msg = db_ ? sqlite3_errmsg(db_) : "нет памяти";
        sqlite3_close(db_);
        db_ = nullptr;
        throw DbError("Не удалось открыть базу «" + path + "»: " + msg);
    }
    sqlite3_busy_timeout(db_, 3000); // NFR-15: повтор при занятой базе до 3 с
    sqlite3_create_function(db_, "sk_lower", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, skLower, nullptr,
                            nullptr);
    exec("PRAGMA foreign_keys = ON");
    exec("PRAGMA journal_mode = WAL"); // NFR-3
    exec("PRAGMA synchronous = NORMAL");
    migrate();
}

SqliteStorage::~SqliteStorage() { sqlite3_close(db_); }

Statement SqliteStorage::prepare(const std::string& sql) { return Statement(db_, sql); }

void SqliteStorage::exec(const std::string& sql) {
    char* err = nullptr;
    if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "неизвестная ошибка";
        sqlite3_free(err);
        throw DbError("Ошибка базы данных: " + msg);
    }
}

std::int64_t SqliteStorage::lastInsertId() const { return sqlite3_last_insert_rowid(db_); }
int SqliteStorage::changes() const { return sqlite3_changes(db_); }

void SqliteStorage::beginTransaction() {
    if (depth_ == 0) exec("BEGIN IMMEDIATE");
    else exec("SAVEPOINT sp" + std::to_string(depth_));
    ++depth_;
}

void SqliteStorage::commit() {
    if (depth_ == 0) throw DbError("commit без транзакции");
    --depth_;
    if (depth_ == 0) exec("COMMIT");
    else exec("RELEASE sp" + std::to_string(depth_));
}

void SqliteStorage::rollback() {
    if (depth_ == 0) return;
    --depth_;
    if (depth_ == 0) {
        exec("ROLLBACK");
    } else {
        exec("ROLLBACK TO sp" + std::to_string(depth_));
        exec("RELEASE sp" + std::to_string(depth_));
    }
}

void SqliteStorage::migrate() {
    exec(kSchema);
    auto st = prepare("SELECT value FROM meta WHERE key = 'schema_version'");
    if (!st.step()) {
        prepare("INSERT INTO meta(key, value) VALUES ('schema_version', ?)")
            .bind(1, std::to_string(kSchemaVersion))
            .run();
    }
}

namespace {
void copyDatabase(sqlite3* from, sqlite3* to) {
    sqlite3_backup* b = sqlite3_backup_init(to, "main", from, "main");
    if (!b) throw DbError(std::string("Ошибка резервного копирования: ") + sqlite3_errmsg(to));
    int rc = sqlite3_backup_step(b, -1);
    sqlite3_backup_finish(b);
    if (rc != SQLITE_DONE) throw DbError(std::string("Ошибка резервного копирования: ") + sqlite3_errstr(rc));
}
} // namespace

void SqliteStorage::backupTo(const std::string& file) {
    sqlite3* dst = nullptr;
    if (sqlite3_open(file.c_str(), &dst) != SQLITE_OK) {
        sqlite3_close(dst);
        throw UserError("Не удалось создать файл копии «" + file + "»");
    }
    try {
        copyDatabase(db_, dst);
        // Копия — самостоятельный файл без -wal/-shm: обычный режим журнала.
        sqlite3_exec(dst, "PRAGMA journal_mode = DELETE", nullptr, nullptr, nullptr);
    } catch (...) {
        sqlite3_close(dst);
        throw;
    }
    sqlite3_close(dst);
}

void SqliteStorage::restoreFrom(const std::string& file) {
    sqlite3* src = nullptr;
    if (sqlite3_open_v2(file.c_str(), &src, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        sqlite3_close(src);
        throw UserError("Не удалось открыть файл копии «" + file + "»");
    }
    // Проверяем, что это база StockKeeper.
    sqlite3_stmt* st = nullptr;
    bool ok = sqlite3_prepare_v2(src, "SELECT value FROM meta WHERE key='schema_version'", -1, &st, nullptr) ==
                  SQLITE_OK &&
              sqlite3_step(st) == SQLITE_ROW;
    sqlite3_finalize(st);
    if (!ok) {
        sqlite3_close(src);
        throw UserError("Файл «" + file + "» не является резервной копией StockKeeper");
    }
    try {
        copyDatabase(src, db_);
    } catch (...) {
        sqlite3_close(src);
        throw;
    }
    sqlite3_close(src);
    exec("PRAGMA journal_mode = WAL");
    migrate();
}

} // namespace sk

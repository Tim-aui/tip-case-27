#pragma once
/// @file audit_log.h
/// Журнал аудита (FR-31). Записи не редактируются (триггеры в БД).

#include "stockkeeper/sqlite_storage.h"
#include "stockkeeper/user.h"

#include <string>
#include <vector>

namespace sk {

struct AuditRecord {
    int id = 0;
    std::string timestamp;
    std::string login;
    std::string action;
    std::string details;
};

class AuditLog {
public:
    explicit AuditLog(SqliteStorage& db) : db_(db) {}
    /// Запись действия пользователя (user == nullptr — система / неизвестный пользователь).
    void write(const User* user, const std::string& action, const std::string& details,
               const std::string& loginHint = "");
    /// Последние записи, новые сверху; опционально — по пользователю и действию.
    std::vector<AuditRecord> list(int limit, const std::string& login = "", const std::string& action = "");

private:
    SqliteStorage& db_;
};

} // namespace sk

#pragma once
/// @file auth_service.h
/// Аутентификация, сессии и проверка прав (FR-1…FR-4, NFR-5).

#include "stockkeeper/audit_log.h"
#include "stockkeeper/repositories.h"
#include "stockkeeper/sqlite_storage.h"
#include "stockkeeper/user.h"

#include <optional>
#include <string>

namespace sk {

/// Нет прав на операцию.
class AccessDenied : public UserError {
public:
    using UserError::UserError;
};

struct Session {
    std::string token;
    User user;
};

class AuthService {
public:
    AuthService(SqliteStorage& db, UserRepository& users, AuditLog& audit) : db_(db), users_(users), audit_(audit) {}

    static constexpr int kMaxFailedAttempts = 5;   ///< FR-3
    static constexpr int kLockSeconds = 5 * 60;    ///< FR-3
    static constexpr int kSessionHours = 12;

    /// Вход по логину и паролю; бросает UserError при отказе.
    Session login(const std::string& login, const std::string& password);
    void logout(const std::string& token);
    /// Сессия по токену или nullopt, если токен неизвестен или устарел.
    std::optional<Session> resume(const std::string& token);
    /// Бросает AccessDenied, если у пользователя нет права.
    void require(const Session& s, Permission perm) const;

    /// Нет ни одного пользователя — база только что создана.
    bool needsBootstrap();
    /// Первый администратор (только для пустой базы).
    User bootstrapAdmin(const std::string& login, const std::string& password);

    User createUser(const Session& admin, const std::string& login, const std::string& password, Role role);
    void setActive(const Session& admin, const std::string& login, bool active);
    void resetPassword(const Session& admin, const std::string& login, const std::string& password);
    void changeOwnPassword(Session& s, const std::string& oldPassword, const std::string& newPassword);

private:
    User requireUser(const std::string& login);
    SqliteStorage& db_;
    UserRepository& users_;
    AuditLog& audit_;
};

} // namespace sk

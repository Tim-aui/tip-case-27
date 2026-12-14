#include "stockkeeper/auth_service.h"

#include "stockkeeper/crypto.h"
#include "stockkeeper/util.h"

namespace sk {

Session AuthService::login(const std::string& login, const std::string& password) {
    auto u = users_.findByLogin(login);
    if (!u) {
        audit_.write(nullptr, "login_failed", "неизвестный пользователь", login);
        throw UserError("Неверный логин или пароль");
    }
    if (!u->active) {
        audit_.write(&*u, "login_failed", "учётная запись заблокирована администратором");
        throw UserError("Учётная запись «" + login + "» заблокирована. Обратитесь к администратору");
    }
    std::string now = nowTimestamp();
    if (!u->lockedUntil.empty() && u->lockedUntil > now) {
        throw UserError("Слишком много неудачных попыток. Вход заблокирован до " + u->lockedUntil);
    }
    if (!u->checkPassword(password)) {
        ++u->failedAttempts;
        std::string details = "неверный пароль, попытка " + std::to_string(u->failedAttempts);
        if (u->failedAttempts >= kMaxFailedAttempts) {
            u->failedAttempts = 0;
            u->lockedUntil = timestampAfter(kLockSeconds);
            details += ", вход заблокирован до " + u->lockedUntil;
        }
        users_.save(*u);
        audit_.write(&*u, "login_failed", details);
        throw UserError("Неверный логин или пароль");
    }
    u->failedAttempts = 0;
    u->lockedUntil.clear();
    users_.save(*u);

    Session s{crypto::toHex(crypto::randomBytes(24)), *u};
    db_.prepare("INSERT INTO sessions(token, user_id, created_at) VALUES (?, ?, ?)")
        .bind(1, s.token)
        .bind(2, u->id)
        .bind(3, now)
        .run();
    audit_.write(&*u, "login", "вход в систему");
    return s;
}

void AuthService::logout(const std::string& token) {
    if (auto s = resume(token)) audit_.write(&s->user, "logout", "выход из системы");
    db_.prepare("DELETE FROM sessions WHERE token = ?").bind(1, token).run();
}

std::optional<Session> AuthService::resume(const std::string& token) {
    if (token.empty()) return std::nullopt;
    db_.prepare("DELETE FROM sessions WHERE created_at < ?").bind(1, timestampAfter(-kSessionHours * 3600)).run();
    auto st = db_.prepare("SELECT user_id FROM sessions WHERE token = ?");
    st.bind(1, token);
    if (!st.step()) return std::nullopt;
    auto u = users_.findById(st.colInt(0));
    if (!u || !u->active) return std::nullopt;
    return Session{token, *u};
}

void AuthService::require(const Session& s, Permission perm) const {
    if (!s.user.can(perm)) {
        throw AccessDenied("Доступ запрещён: роль «" + roleTitle(s.user.role) + "» не может выполнять эту операцию");
    }
}

bool AuthService::needsBootstrap() { return users_.count() == 0; }

User AuthService::bootstrapAdmin(const std::string& login, const std::string& password) {
    if (!needsBootstrap()) throw UserError("База данных уже инициализирована");
    User u;
    u.login = login;
    u.role = Role::Admin;
    u.setPassword(password);
    users_.save(u);
    audit_.write(&u, "init", "создана база данных и администратор " + login);
    return u;
}

User AuthService::requireUser(const std::string& login) {
    auto u = users_.findByLogin(login);
    if (!u) throw UserError("Пользователь «" + login + "» не найден");
    return *u;
}

User AuthService::createUser(const Session& admin, const std::string& login, const std::string& password, Role role) {
    require(admin, Permission::Administer);
    User u;
    u.login = login;
    u.role = role;
    u.setPassword(password);
    users_.save(u);
    audit_.write(&admin.user, "user_create", login + " (" + roleTitle(role) + ")");
    return u;
}

void AuthService::setActive(const Session& admin, const std::string& login, bool active) {
    require(admin, Permission::Administer);
    User u = requireUser(login);
    if (u.id == admin.user.id && !active) throw UserError("Нельзя заблокировать собственную учётную запись");
    u.active = active;
    u.failedAttempts = 0;
    u.lockedUntil.clear();
    users_.save(u);
    if (!active) db_.prepare("DELETE FROM sessions WHERE user_id = ?").bind(1, u.id).run();
    audit_.write(&admin.user, active ? "user_unblock" : "user_block", login);
}

void AuthService::resetPassword(const Session& admin, const std::string& login, const std::string& password) {
    require(admin, Permission::Administer);
    User u = requireUser(login);
    u.setPassword(password);
    u.failedAttempts = 0;
    u.lockedUntil.clear();
    users_.save(u);
    db_.prepare("DELETE FROM sessions WHERE user_id = ? AND token <> ?").bind(1, u.id).bind(2, admin.token).run();
    audit_.write(&admin.user, "user_password_reset", login);
}

void AuthService::changeOwnPassword(Session& s, const std::string& oldPassword, const std::string& newPassword) {
    if (!s.user.checkPassword(oldPassword)) throw UserError("Текущий пароль указан неверно");
    s.user.setPassword(newPassword);
    users_.save(s.user);
    audit_.write(&s.user, "password_change", "пароль изменён пользователем");
}

} // namespace sk

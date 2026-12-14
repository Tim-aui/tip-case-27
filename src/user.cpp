#include "stockkeeper/user.h"

#include "stockkeeper/crypto.h"
#include "stockkeeper/util.h"

namespace sk {

std::string roleToString(Role r) {
    switch (r) {
    case Role::Storekeeper: return "storekeeper";
    case Role::Manager: return "manager";
    case Role::Admin: return "admin";
    }
    return "storekeeper";
}

std::string roleTitle(Role r) {
    switch (r) {
    case Role::Storekeeper: return "Кладовщик";
    case Role::Manager: return "Менеджер";
    case Role::Admin: return "Администратор";
    }
    return "";
}

Role roleFromString(const std::string& s) {
    std::string v = utf8ToLower(s);
    if (v == "storekeeper" || v == "кладовщик") return Role::Storekeeper;
    if (v == "manager" || v == "менеджер") return Role::Manager;
    if (v == "admin" || v == "администратор") return Role::Admin;
    throw UserError("Неизвестная роль «" + s + "» (storekeeper, manager, admin)");
}

void User::setPassword(const std::string& password) {
    if (utf8Length(password) < 4) throw UserError("Пароль должен содержать не менее 4 символов");
    crypto::Bytes s = crypto::randomBytes(16);
    salt = crypto::toHex(s);
    passwordHash = crypto::toHex(crypto::pbkdf2Sha256(password, s, kPbkdf2Iterations, 32));
}

bool User::checkPassword(const std::string& password) const {
    if (salt.empty() || passwordHash.empty()) return false;
    std::string h = crypto::toHex(crypto::pbkdf2Sha256(password, crypto::fromHex(salt), kPbkdf2Iterations, 32));
    return crypto::constantTimeEquals(h, passwordHash);
}

bool User::can(Permission p) const {
    switch (p) {
    case Permission::ViewStock:
        return true;
    case Permission::StockOperations:
        return role == Role::Storekeeper || role == Role::Manager;
    case Permission::ManageCatalog:
    case Permission::ManageOrders:
    case Permission::ViewReports:
        return role == Role::Manager;
    case Permission::Administer:
        return role == Role::Admin;
    }
    return false;
}

} // namespace sk

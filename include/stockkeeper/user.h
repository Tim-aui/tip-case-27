#pragma once
/// @file user.h
/// Пользователь, роли и права доступа (FR-1, FR-2, таблица 3.1 SRS).

#include <string>

namespace sk {

enum class Role { Storekeeper, Manager, Admin };

/// Права из матрицы доступа (таблица 3.1).
enum class Permission {
    ViewStock,      ///< поиск, просмотр остатков и документов
    StockOperations,///< приход, расход, инвентаризация, сторно
    ManageCatalog,  ///< справочники, импорт/экспорт
    ManageOrders,   ///< заказы поставщикам
    ViewReports,    ///< отчёты
    Administer,     ///< пользователи, аудит, резервные копии
};

std::string roleToString(Role r);   ///< "storekeeper" / "manager" / "admin"
std::string roleTitle(Role r);      ///< "Кладовщик" / "Менеджер" / "Администратор"
Role roleFromString(const std::string& s); ///< бросает UserError

class User {
public:
    int id = 0;
    std::string login;
    std::string passwordHash; ///< hex PBKDF2-HMAC-SHA256
    std::string salt;         ///< hex
    Role role = Role::Storekeeper;
    bool active = true;
    int failedAttempts = 0;
    std::string lockedUntil;  ///< метка времени или пусто

    /// Число итераций PBKDF2 (NFR-5: не менее 100 000).
    static constexpr unsigned kPbkdf2Iterations = 100000;

    /// Устанавливает новый пароль: генерирует соль и хеш.
    void setPassword(const std::string& password);
    bool checkPassword(const std::string& password) const;
    bool can(Permission p) const;
};

} // namespace sk

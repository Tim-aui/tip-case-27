#pragma once
/// @file application.h
/// Корень композиции: создаёт хранилище, репозитории и сервисы и связывает их.

#include "stockkeeper/audit_log.h"
#include "stockkeeper/auth_service.h"
#include "stockkeeper/order_service.h"
#include "stockkeeper/report_service.h"
#include "stockkeeper/repositories.h"
#include "stockkeeper/sqlite_storage.h"
#include "stockkeeper/stock_service.h"

#include <string>

namespace sk {

class Application {
public:
    /// Открывает (создаёт) базу данных по пути dbPath.
    explicit Application(const std::string& dbPath);

    // Порядок объявления важен: члены создаются сверху вниз.
    SqliteStorage db;
    CategoryRepository categories;
    SupplierRepository suppliers;
    ProductRepository products;
    UserRepository users;
    DocumentRepository documents;
    AuditLog audit;
    AuthService auth;
    StockService stock;
    OrderService orders;
    ReportService reports;

    /// Путь к файлу текущей сессии (рядом с базой).
    std::string sessionFile() const;
};

} // namespace sk

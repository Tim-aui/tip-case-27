#pragma once
/// @file product.h
/// Справочники: категории, поставщики, товары, позиция остатка, движение.

#include "stockkeeper/money.h"
#include "stockkeeper/util.h"

#include <optional>
#include <string>

namespace sk {

struct Category {
    int id = 0;
    std::string name;
};

struct Supplier {
    int id = 0;
    std::string name;
    std::string inn;
    std::string contacts;
    int leadTimeDays = 0;

    /// ИНН: 10 или 12 цифр либо пусто.
    static bool isValidInn(const std::string& inn);
};

class Product {
public:
    int id = 0;
    std::string sku;          ///< артикул, уникальный
    std::string name;
    std::string unit = "шт";
    Money price;
    std::optional<int> categoryId;
    std::string location;     ///< место хранения
    double minStock = 0;      ///< точка заказа
    double reorderQty = 0;    ///< количество дозаказа
    std::optional<int> supplierId; ///< основной поставщик
    bool archived = false;

    /// Нужно ли дозаказать товар при текущем остатке qty (FR-20).
    bool needsReorder(double qty) const;
    /// Проверка обязательных атрибутов; бросает UserError.
    void validate() const;
};

/// Недостаточно товара для списания (FR-13).
class InsufficientStock : public UserError {
public:
    InsufficientStock(const std::string& sku, double available, double requested);
    std::string sku;
    double available;
    double requested;
};

/// Остаток товара на складе (StockItem на диаграмме классов).
class StockItem {
public:
    int productId = 0;
    std::string sku;
    double quantity = 0;

    void increase(double q);
    /// Уменьшение; бросает InsufficientStock, если остатка не хватает (NFR-4).
    void decrease(double q);
};

/// Запись журнала движений (FR-15).
struct StockMovement {
    int id = 0;
    int productId = 0;
    double delta = 0;
    int documentId = 0;
    int userId = 0;
    std::string timestamp;
};

} // namespace sk

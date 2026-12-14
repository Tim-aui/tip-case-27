#pragma once
/// @file order_service.h
/// Контроль минимальных остатков и заказы поставщикам (FR-20…FR-23).

#include "stockkeeper/document.h"
#include "stockkeeper/repositories.h"
#include "stockkeeper/stock_service.h"

#include <string>
#include <vector>

namespace sk {

/// Результат проверки одного товара.
struct ReorderResult {
    std::string sku;
    std::string name;
    double stock = 0;
    double minStock = 0;
    double ordered = 0;          ///< добавлено в заказ
    std::string orderNumber;     ///< пусто — заказ не создан
    std::string note;            ///< причина, если заказ не создан
};

class OrderService {
public:
    OrderService(SqliteStorage& db, ProductRepository& products, SupplierRepository& suppliers,
                 DocumentRepository& docs, StockService& stock)
        : db_(db), products_(products), suppliers_(suppliers), docs_(docs), stock_(stock) {}

    /// Проверка одного товара: при остатке ниже минимума — строка в черновике заказа.
    ReorderResult checkReorder(const Product& p, const User& user);
    /// Проверка всех товаров (команда reorder check).
    std::vector<ReorderResult> checkAll(const User& user);
    /// Проверка товаров из документа (после проведения расхода).
    std::vector<ReorderResult> checkDocument(const Document& doc, const User& user);

    /// Черновик заказа поставщику: существующий или новый.
    std::unique_ptr<Document> createDraftOrder(const Supplier& s, const User& user);
    /// Количество товара в открытых (черновик / утверждён) заказах.
    double openOrderQuantity(int productId);
    /// Утверждение заказа.
    void approve(Document& order, const User& user);
    /// Закрытие утверждённого заказа (товар получен или заказ отменён поставщиком).
    void close(Document& order);
    /// Приходная накладная на основании заказа (FR-23), ещё не проведённая.
    std::unique_ptr<Document> receiptFromOrder(const Document& order);

private:
    SqliteStorage& db_;
    ProductRepository& products_;
    SupplierRepository& suppliers_;
    DocumentRepository& docs_;
    StockService& stock_;
};

} // namespace sk

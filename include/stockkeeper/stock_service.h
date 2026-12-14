#pragma once
/// @file stock_service.h
/// Учёт остатков: проведение документов, движения, сторно, контроль инварианта
/// (FR-12…FR-17, NFR-3, NFR-4).

#include "stockkeeper/document.h"
#include "stockkeeper/repositories.h"
#include "stockkeeper/sqlite_storage.h"
#include "stockkeeper/user.h"

#include <memory>
#include <string>
#include <vector>

namespace sk {

/// Строка списка остатков.
struct StockRow {
    Product product;
    double quantity = 0;
};

/// Отбор для списка остатков (FR-16).
struct StockFilter {
    std::string text;
    std::optional<int> categoryId;
    std::optional<int> supplierId;
    bool belowMinimum = false;
};

/// Запись истории движений товара (FR-17).
struct MovementView {
    std::string date;
    std::string timestamp;
    std::string docNumber;
    DocType docType = DocType::Receipt;
    double delta = 0;
    double balance = 0;  ///< остаток после движения
    std::string login;
};

/// Расхождение инварианта «остаток = сумма движений» (NFR-4).
struct InvariantProblem {
    std::string sku;
    double stored = 0;
    double computed = 0;
};

class StockService {
public:
    StockService(SqliteStorage& db, ProductRepository& products, DocumentRepository& docs)
        : db_(db), products_(products), docs_(docs) {}

    double quantityOf(int productId);
    double quantityOf(const Product& p) { return quantityOf(p.id); }
    StockItem item(int productId);

    /// Проводит документ атомарно (FR-12): номер, движения, статус «Проведён».
    /// При любой ошибке изменения откатываются, документ остаётся черновиком.
    void post(Document& doc, const User& user);

    /// Сторнирование проведённого документа (FR-14): создаёт и проводит
    /// обратный документ того же типа со ссылкой на исходный.
    std::unique_ptr<Document> reverse(Document& original, const User& user);

    /// Изменение остатка с записью движения. Только внутри post()/reverse().
    void move(int productId, double delta);

    std::vector<StockRow> list(const StockFilter& f);
    std::vector<Product> belowMinimum();
    std::vector<MovementView> history(int productId, const std::string& from, const std::string& to);
    std::vector<InvariantProblem> checkInvariant();

private:
    SqliteStorage& db_;
    ProductRepository& products_;
    DocumentRepository& docs_;
    // Контекст текущего проведения.
    int currentDocId_ = 0;
    int currentUserId_ = 0;
    std::string currentDate_;
};

} // namespace sk

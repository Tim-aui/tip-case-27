#pragma once
/// @file document.h
/// Складские документы: абстрактный Document и его наследники
/// GoodsReceipt, GoodsIssue, InventoryCount, PurchaseOrder (диаграмма классов, рис. 2).

#include "stockkeeper/money.h"
#include "stockkeeper/product.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sk {

class StockService;

enum class DocType { Receipt, Issue, Inventory, PurchaseOrder };
enum class DocStatus { Draft, Posted, Cancelled, Closed };

std::string docTypeToString(DocType t);   ///< "receipt", "issue", ...
DocType docTypeFromString(const std::string& s);
std::string docTypeTitle(DocType t);      ///< "Приходная накладная", ...
std::string docStatusToString(DocStatus s);
DocStatus docStatusFromString(const std::string& s);
std::string docStatusTitle(DocStatus s);  ///< "Черновик", "Проведён", ...

/// Строка табличной части. Удаляется вместе с документом (композиция).
struct DocumentLine {
    int productId = 0;
    std::string sku;       ///< заполняется при загрузке, для вывода
    std::string name;      ///< заполняется при загрузке, для вывода
    std::string unit;      ///< заполняется при загрузке, для вывода
    double quantity = 0;   ///< для инвентаризации — фактическое количество
    Money price;
    double bookQty = 0;    ///< учётный остаток (только инвентаризация)
    bool counted = true;   ///< введён ли факт (только инвентаризация)

    Money total() const { return price.times(quantity); }
};

class Document {
public:
    virtual ~Document() = default;

    int id = 0;
    std::string number;
    std::string extNumber;          ///< номер документа контрагента
    std::string date;               ///< ГГГГ-ММ-ДД
    DocStatus status = DocStatus::Draft;
    int authorId = 0;
    std::string counterparty;       ///< получатель / поставщик (текстом)
    std::optional<int> supplierId;
    std::optional<int> reversalOf;  ///< id сторнируемого документа
    std::optional<int> basedOn;     ///< id документа-основания (заказ → приход)
    std::string comment;
    std::string postedAt;
    std::vector<DocumentLine> lines;

    virtual DocType type() const = 0;

    /// Добавляет строку; повторный товар суммируется в существующую строку.
    void addLine(const Product& p, double quantity, Money price);
    /// Проведение: изменяет остатки через StockService (полиморфизм).
    /// Вызывается только из StockService::post внутри транзакции.
    virtual void post(StockService& stock) = 0;
    /// Отмена черновика.
    void cancel();
    Money total() const;
    bool isPosted() const { return status == DocStatus::Posted; }

    static std::unique_ptr<Document> create(DocType t);
    /// Префикс автоматического номера: ПН, РН, ИНВ, ЗП.
    static std::string numberPrefix(DocType t);

protected:
    void requireDraft() const;
    void requireLines() const;
};

class GoodsReceipt : public Document {
public:
    DocType type() const override { return DocType::Receipt; }
    void post(StockService& stock) override;
};

class GoodsIssue : public Document {
public:
    DocType type() const override { return DocType::Issue; }
    /// Проверяет наличие по всем строкам (FR-13), затем списывает.
    void post(StockService& stock) override;
};

class InventoryCount : public Document {
public:
    DocType type() const override { return DocType::Inventory; }
    /// Приводит учётные остатки к фактическим (FR-19).
    void post(StockService& stock) override;
    /// Обновляет учётные количества по текущим остаткам.
    void refreshBook(StockService& stock);
    /// Строки с расхождением факта и учёта.
    std::vector<DocumentLine> discrepancies() const;
    /// Ввод фактического количества по товару.
    void setFact(const Product& p, double fact);
};

class PurchaseOrder : public Document {
public:
    DocType type() const override { return DocType::PurchaseOrder; }
    /// Утверждение заказа: остатки не меняются.
    void post(StockService& stock) override;
    /// Экспорт в CSV (UTF-8 с BOM, разделитель «;») — FR-22.
    void exportCsv(const std::string& path, const std::string& supplierName) const;
    /// Установка количества по товару (0 — удалить строку).
    void setQuantity(const Product& p, double quantity);
};

} // namespace sk

#include "stockkeeper/document.h"

#include "stockkeeper/csv.h"
#include "stockkeeper/stock_service.h"

#include <cmath>

namespace sk {

std::string docTypeToString(DocType t) {
    switch (t) {
    case DocType::Receipt: return "receipt";
    case DocType::Issue: return "issue";
    case DocType::Inventory: return "inventory";
    case DocType::PurchaseOrder: return "order";
    }
    return "";
}

DocType docTypeFromString(const std::string& s) {
    if (s == "receipt") return DocType::Receipt;
    if (s == "issue") return DocType::Issue;
    if (s == "inventory") return DocType::Inventory;
    if (s == "order") return DocType::PurchaseOrder;
    throw UserError("Неизвестный тип документа «" + s + "» (receipt, issue, inventory, order)");
}

std::string docTypeTitle(DocType t) {
    switch (t) {
    case DocType::Receipt: return "Приходная накладная";
    case DocType::Issue: return "Расходная накладная";
    case DocType::Inventory: return "Инвентаризационная опись";
    case DocType::PurchaseOrder: return "Заказ поставщику";
    }
    return "";
}

std::string docStatusToString(DocStatus s) {
    switch (s) {
    case DocStatus::Draft: return "draft";
    case DocStatus::Posted: return "posted";
    case DocStatus::Cancelled: return "cancelled";
    case DocStatus::Closed: return "closed";
    }
    return "";
}

DocStatus docStatusFromString(const std::string& s) {
    if (s == "draft") return DocStatus::Draft;
    if (s == "posted") return DocStatus::Posted;
    if (s == "cancelled") return DocStatus::Cancelled;
    if (s == "closed") return DocStatus::Closed;
    throw UserError("Неизвестный статус документа «" + s + "»");
}

std::string docStatusTitle(DocStatus s) {
    switch (s) {
    case DocStatus::Draft: return "Черновик";
    case DocStatus::Posted: return "Проведён";
    case DocStatus::Cancelled: return "Отменён";
    case DocStatus::Closed: return "Закрыт";
    }
    return "";
}

// ---------------------------------------------------------------- Document

void Document::addLine(const Product& p, double quantity, Money price) {
    requireDraft();
    if (p.archived) throw UserError("Товар " + p.sku + " находится в архиве");
    if (quantity <= kQtyEps && type() != DocType::Inventory) {
        throw UserError("Количество по товару " + p.sku + " должно быть больше нуля");
    }
    for (auto& l : lines) {
        if (l.productId == p.id) {
            l.quantity += quantity;
            l.price = price;
            return;
        }
    }
    DocumentLine l;
    l.productId = p.id;
    l.sku = p.sku;
    l.name = p.name;
    l.unit = p.unit;
    l.quantity = quantity;
    l.price = price;
    lines.push_back(l);
}

void Document::cancel() {
    requireDraft();
    status = DocStatus::Cancelled;
}

Money Document::total() const {
    Money sum;
    for (const auto& l : lines) sum += l.total();
    return sum;
}

std::unique_ptr<Document> Document::create(DocType t) {
    switch (t) {
    case DocType::Receipt: return std::make_unique<GoodsReceipt>();
    case DocType::Issue: return std::make_unique<GoodsIssue>();
    case DocType::Inventory: return std::make_unique<InventoryCount>();
    case DocType::PurchaseOrder: return std::make_unique<PurchaseOrder>();
    }
    return nullptr;
}

std::string Document::numberPrefix(DocType t) {
    switch (t) {
    case DocType::Receipt: return "ПН";
    case DocType::Issue: return "РН";
    case DocType::Inventory: return "ИНВ";
    case DocType::PurchaseOrder: return "ЗП";
    }
    return "";
}

void Document::requireDraft() const {
    if (status != DocStatus::Draft) {
        throw UserError("Документ " + number + " уже " + utf8ToLower(docStatusTitle(status)) +
                        " и не может быть изменён (FR-14: используйте сторно)");
    }
}

void Document::requireLines() const {
    if (lines.empty()) throw UserError("Документ " + number + " не содержит строк");
}

// ------------------------------------------------------------ GoodsReceipt

void GoodsReceipt::post(StockService& stock) {
    requireDraft();
    requireLines();
    for (const auto& l : lines) {
        if (l.quantity <= kQtyEps) throw UserError("Нулевое количество по товару " + l.sku);
        stock.move(l.productId, l.quantity);
    }
}

// -------------------------------------------------------------- GoodsIssue

void GoodsIssue::post(StockService& stock) {
    requireDraft();
    requireLines();
    // Сначала проверяем все строки, чтобы сообщить обо всех нехватках сразу.
    std::string problems;
    for (const auto& l : lines) {
        StockItem item = stock.item(l.productId);
        try {
            item.decrease(l.quantity);
        } catch (const InsufficientStock& e) {
            problems += "\n  " + l.sku + " «" + l.name + "»: требуется " + formatQty(e.requested) +
                        ", доступно " + formatQty(e.available);
        }
    }
    if (!problems.empty()) {
        throw UserError("Недостаточно товара, документ не проведён:" + problems);
    }
    for (const auto& l : lines) stock.move(l.productId, -l.quantity);
}

// ---------------------------------------------------------- InventoryCount

void InventoryCount::refreshBook(StockService& stock) {
    for (auto& l : lines) l.bookQty = stock.quantityOf(l.productId);
}

void InventoryCount::post(StockService& stock) {
    requireDraft();
    requireLines();
    refreshBook(stock);
    for (auto& l : lines) {
        if (!l.counted) l.quantity = l.bookQty; // не пересчитано — без изменений
        double delta = l.quantity - l.bookQty;
        if (std::fabs(delta) > kQtyEps) stock.move(l.productId, delta);
    }
}

std::vector<DocumentLine> InventoryCount::discrepancies() const {
    std::vector<DocumentLine> out;
    for (const auto& l : lines) {
        if (l.counted && std::fabs(l.quantity - l.bookQty) > kQtyEps) out.push_back(l);
    }
    return out;
}

void InventoryCount::setFact(const Product& p, double fact) {
    requireDraft();
    for (auto& l : lines) {
        if (l.productId == p.id) {
            l.quantity = fact;
            l.counted = true;
            return;
        }
    }
    // Товар найден на складе, но отсутствует в описи — добавляем строку.
    DocumentLine l;
    l.productId = p.id;
    l.sku = p.sku;
    l.name = p.name;
    l.unit = p.unit;
    l.price = p.price;
    l.quantity = fact;
    l.counted = true;
    lines.push_back(l);
}

// ----------------------------------------------------------- PurchaseOrder

void PurchaseOrder::post(StockService& /*stock*/) {
    requireDraft();
    requireLines();
    // Утверждение заказа не меняет остатки; статус выставляет StockService.
}

void PurchaseOrder::exportCsv(const std::string& path, const std::string& supplierName) const {
    CsvWriter w(path);
    w.writeRow({"Заказ поставщику", number});
    w.writeRow({"Дата", date});
    w.writeRow({"Поставщик", supplierName});
    w.writeRow({});
    w.writeRow({"№", "Артикул", "Наименование", "Ед.", "Количество", "Цена", "Сумма"});
    int n = 1;
    for (const auto& l : lines) {
        w.writeRow({std::to_string(n++), l.sku, l.name, l.unit, formatQty(l.quantity), l.price.toString(),
                    l.total().toString()});
    }
    w.writeRow({"", "", "Итого", "", "", "", total().toString()});
    w.close();
}

void PurchaseOrder::setQuantity(const Product& p, double quantity) {
    requireDraft();
    for (auto it = lines.begin(); it != lines.end(); ++it) {
        if (it->productId == p.id) {
            if (quantity <= kQtyEps) lines.erase(it);
            else it->quantity = quantity;
            return;
        }
    }
    if (quantity > kQtyEps) addLine(p, quantity, p.price);
}

} // namespace sk

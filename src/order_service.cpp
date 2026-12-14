#include "stockkeeper/order_service.h"

#include "stockkeeper/util.h"

#include <algorithm>

namespace sk {

double OrderService::openOrderQuantity(int productId) {
    auto st = db_.prepare(
        "SELECT COALESCE(SUM(l.quantity), 0) FROM document_lines l JOIN documents d ON d.id = l.document_id "
        "WHERE d.type = 'order' AND d.status IN ('draft', 'posted') AND l.product_id = ?");
    st.bind(1, productId);
    st.step();
    return st.colDouble(0);
}

std::unique_ptr<Document> OrderService::createDraftOrder(const Supplier& s, const User& user) {
    DocumentFilter f;
    f.type = DocType::PurchaseOrder;
    f.status = DocStatus::Draft;
    f.supplierId = s.id;
    f.limit = 1;
    auto existing = docs_.list(f);
    if (!existing.empty()) return std::move(existing.front());

    auto order = Document::create(DocType::PurchaseOrder);
    order->number = docs_.nextNumber(DocType::PurchaseOrder);
    order->date = today();
    order->supplierId = s.id;
    order->counterparty = s.name;
    order->authorId = user.id;
    order->comment = "Сформирован автоматически по минимальным остаткам";
    docs_.save(*order);
    return order;
}

ReorderResult OrderService::checkReorder(const Product& p, const User& user) {
    ReorderResult r;
    r.sku = p.sku;
    r.name = p.name;
    r.stock = stock_.quantityOf(p.id);
    r.minStock = p.minStock;
    if (!p.needsReorder(r.stock)) {
        r.note = "остаток в норме";
        return r;
    }
    // FR-21: не дублируем позиции, уже имеющиеся в открытых заказах.
    double inOrders = openOrderQuantity(p.id);
    if (inOrders > kQtyEps) {
        r.note = "уже заказано " + formatQty(inOrders);
        return r;
    }
    if (!p.supplierId) {
        r.note = "не указан основной поставщик";
        return r;
    }
    auto supplier = suppliers_.findById(*p.supplierId);
    if (!supplier) {
        r.note = "поставщик не найден";
        return r;
    }
    double qty = std::max(p.reorderQty, p.minStock - r.stock);
    Transaction tx(db_);
    auto order = createDraftOrder(*supplier, user);
    order->addLine(p, qty, p.price);
    docs_.save(*order);
    tx.commit();
    r.ordered = qty;
    r.orderNumber = order->number;
    return r;
}

std::vector<ReorderResult> OrderService::checkAll(const User& user) {
    std::vector<ReorderResult> out;
    for (const auto& p : stock_.belowMinimum()) out.push_back(checkReorder(p, user));
    return out;
}

std::vector<ReorderResult> OrderService::checkDocument(const Document& doc, const User& user) {
    std::vector<ReorderResult> out;
    for (const auto& l : doc.lines) {
        auto p = products_.findById(l.productId);
        if (!p) continue;
        auto r = checkReorder(*p, user);
        if (r.minStock > 0 && r.stock < r.minStock) out.push_back(r);
    }
    return out;
}

void OrderService::approve(Document& order, const User& user) {
    if (order.type() != DocType::PurchaseOrder) throw UserError(order.number + " не является заказом поставщику");
    stock_.post(order, user);
}

void OrderService::close(Document& order) {
    if (order.type() != DocType::PurchaseOrder) throw UserError(order.number + " не является заказом поставщику");
    if (order.status == DocStatus::Draft) {
        order.cancel();
    } else if (order.status == DocStatus::Posted) {
        order.status = DocStatus::Closed;
    } else {
        throw UserError("Заказ " + order.number + " уже " + utf8ToLower(docStatusTitle(order.status)));
    }
    docs_.save(order);
}

std::unique_ptr<Document> OrderService::receiptFromOrder(const Document& order) {
    if (order.type() != DocType::PurchaseOrder) throw UserError(order.number + " не является заказом поставщику");
    if (order.status != DocStatus::Posted) {
        throw UserError("Приход оформляется по утверждённому заказу; " + order.number + ": " +
                        utf8ToLower(docStatusTitle(order.status)));
    }
    auto receipt = Document::create(DocType::Receipt);
    receipt->supplierId = order.supplierId;
    receipt->counterparty = order.counterparty;
    receipt->basedOn = order.id;
    receipt->comment = "На основании заказа " + order.number;
    receipt->lines = order.lines;
    return receipt;
}

} // namespace sk

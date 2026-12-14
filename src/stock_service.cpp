#include "stockkeeper/stock_service.h"

#include "stockkeeper/util.h"

#include <cmath>
#include <unordered_map>

namespace sk {

double StockService::quantityOf(int productId) {
    auto st = db_.prepare("SELECT quantity FROM stock WHERE product_id = ?");
    st.bind(1, productId);
    return st.step() ? st.colDouble(0) : 0.0;
}

StockItem StockService::item(int productId) {
    StockItem it;
    it.productId = productId;
    it.quantity = quantityOf(productId);
    if (auto p = products_.findById(productId)) it.sku = p->sku;
    return it;
}

void StockService::move(int productId, double delta) {
    if (currentDocId_ == 0) throw std::logic_error("StockService::move вне проведения документа");
    StockItem it = item(productId);
    if (delta >= 0) it.increase(delta);
    else it.decrease(-delta);  // NFR-4: остаток не может стать отрицательным
    db_.prepare(
           "INSERT INTO stock(product_id, quantity) VALUES (?1, ?2) "
           "ON CONFLICT(product_id) DO UPDATE SET quantity = excluded.quantity")
        .bind(1, productId)
        .bind(2, it.quantity)
        .run();
    db_.prepare("INSERT INTO movements(product_id, delta, document_id, user_id, ts, doc_date) VALUES (?, ?, ?, ?, ?, ?)")
        .bind(1, productId)
        .bind(2, delta)
        .bind(3, currentDocId_)
        .bind(4, currentUserId_)
        .bind(5, nowTimestamp())
        .bind(6, currentDate_)
        .run();
}

void StockService::post(Document& doc, const User& user) {
    const bool isNew = doc.id == 0;
    const std::string oldNumber = doc.number;
    if (doc.status != DocStatus::Draft) {
        throw UserError("Документ " + doc.number + " уже " + utf8ToLower(docStatusTitle(doc.status)));
    }
    try {
        Transaction tx(db_);
        if (doc.number.empty()) {
            doc.number = docs_.nextNumber(doc.type());
        } else if (isNew && docs_.numberExists(doc.number)) {
            throw UserError("Документ с номером " + doc.number + " уже существует");
        }
        if (doc.date.empty()) doc.date = today();
        requireDate(doc.date);
        if (doc.authorId == 0) doc.authorId = user.id;
        if (isNew) docs_.save(doc);

        currentDocId_ = doc.id;
        currentUserId_ = user.id;
        currentDate_ = doc.date;
        doc.post(*this);  // полиморфное проведение
        currentDocId_ = 0;

        doc.status = DocStatus::Posted;
        doc.postedAt = nowTimestamp();
        docs_.save(doc);
        tx.commit();
    } catch (...) {
        currentDocId_ = 0;
        doc.status = DocStatus::Draft;
        doc.postedAt.clear();
        if (isNew) {
            doc.id = 0;
            doc.number = oldNumber;
        }
        throw;
    }
}

std::unique_ptr<Document> StockService::reverse(Document& original, const User& user) {
    if (original.type() == DocType::PurchaseOrder) {
        throw UserError("Заказ поставщику не сторнируется — используйте order close");
    }
    if (!original.isPosted()) {
        throw UserError("Сторнировать можно только проведённый документ (" + original.number + ": " +
                        utf8ToLower(docStatusTitle(original.status)) + ")");
    }
    if (original.reversalOf) throw UserError("Документ " + original.number + " сам является сторно-документом");
    if (docs_.hasReversal(original.id)) throw UserError("Документ " + original.number + " уже сторнирован");

    auto rev = Document::create(original.type());
    rev->date = today();
    rev->counterparty = original.counterparty;
    rev->supplierId = original.supplierId;
    rev->reversalOf = original.id;
    rev->comment = "Сторно документа " + original.number;
    rev->authorId = user.id;
    rev->lines = original.lines;

    Transaction tx(db_);
    rev->number = docs_.nextNumber(rev->type());
    docs_.save(*rev);

    // Обратные движения по каждому движению исходного документа.
    std::vector<std::pair<int, double>> moves;
    {
        auto st = db_.prepare("SELECT product_id, delta FROM movements WHERE document_id = ? ORDER BY id");
        st.bind(1, original.id);
        while (st.step()) moves.emplace_back(st.colInt(0), st.colDouble(1));
    }
    currentDocId_ = rev->id;
    currentUserId_ = user.id;
    currentDate_ = rev->date;
    try {
        for (const auto& [pid, delta] : moves) move(pid, -delta);
    } catch (const InsufficientStock& e) {
        currentDocId_ = 0;
        throw UserError("Сторно невозможно: товар " + e.sku + " уже частично списан (остаток " +
                        formatQty(e.available) + ", требуется вернуть " + formatQty(e.requested) + ")");
    }
    currentDocId_ = 0;

    rev->status = DocStatus::Posted;
    rev->postedAt = nowTimestamp();
    docs_.save(*rev);
    original.status = DocStatus::Cancelled;
    docs_.save(original);
    tx.commit();
    return rev;
}

std::vector<StockRow> StockService::list(const StockFilter& f) {
    std::unordered_map<int, double> qty;
    {
        auto st = db_.prepare("SELECT product_id, quantity FROM stock");
        while (st.step()) qty[st.colInt(0)] = st.colDouble(1);
    }
    Filter pf;
    pf.text = f.text;
    pf.categoryId = f.categoryId;
    pf.supplierId = f.supplierId;
    std::vector<StockRow> out;
    for (auto& p : products_.findAll(pf)) {
        double q = qty.count(p.id) ? qty[p.id] : 0.0;
        if (f.belowMinimum && !p.needsReorder(q)) continue;
        out.push_back({std::move(p), q});
    }
    return out;
}

std::vector<Product> StockService::belowMinimum() {
    StockFilter f;
    f.belowMinimum = true;
    std::vector<Product> out;
    for (auto& r : list(f)) out.push_back(std::move(r.product));
    return out;
}

std::vector<MovementView> StockService::history(int productId, const std::string& from, const std::string& to) {
    double balance = 0;
    if (!from.empty()) {
        auto st = db_.prepare("SELECT COALESCE(SUM(delta), 0) FROM movements WHERE product_id = ? AND doc_date < ?");
        st.bind(1, productId).bind(2, from);
        st.step();
        balance = st.colDouble(0);
    }
    std::string sql =
        "SELECT m.doc_date, m.ts, d.number, d.type, m.delta, u.login FROM movements m "
        "JOIN documents d ON d.id = m.document_id JOIN users u ON u.id = m.user_id "
        "WHERE m.product_id = ?1";
    if (!from.empty()) sql += " AND m.doc_date >= ?2";
    if (!to.empty()) sql += " AND m.doc_date <= ?3";
    sql += " ORDER BY m.doc_date, m.id";
    auto st = db_.prepare(sql);
    st.bind(1, productId);
    if (!from.empty()) st.bind(2, from);
    if (!to.empty()) st.bind(3, to);
    std::vector<MovementView> out;
    while (st.step()) {
        MovementView v;
        v.date = st.colText(0);
        v.timestamp = st.colText(1);
        v.docNumber = st.colText(2);
        v.docType = docTypeFromString(st.colText(3));
        v.delta = st.colDouble(4);
        v.login = st.colText(5);
        balance += v.delta;
        v.balance = balance;
        out.push_back(v);
    }
    return out;
}

std::vector<InvariantProblem> StockService::checkInvariant() {
    auto st = db_.prepare(
        "SELECT p.sku, COALESCE(s.quantity, 0), "
        "COALESCE((SELECT SUM(delta) FROM movements m WHERE m.product_id = p.id), 0) "
        "FROM products p LEFT JOIN stock s ON s.product_id = p.id ORDER BY p.sku");
    std::vector<InvariantProblem> out;
    while (st.step()) {
        InvariantProblem pr{st.colText(0), st.colDouble(1), st.colDouble(2)};
        if (std::fabs(pr.stored - pr.computed) > 1e-6 || pr.stored < -1e-9) out.push_back(pr);
    }
    return out;
}

} // namespace sk

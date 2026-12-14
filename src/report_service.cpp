#include "stockkeeper/report_service.h"

#include "stockkeeper/util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <unordered_map>

namespace sk {

namespace {

std::string percent(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", v);
    return buf;
}

/// Сумма движений по товарам с фильтром по дате документа.
std::unordered_map<int, double> sumMovements(SqliteStorage& db, const std::string& condition,
                                             const std::string& date) {
    std::unordered_map<int, double> out;
    auto st = db.prepare("SELECT product_id, SUM(delta) FROM movements WHERE " + condition +
                         " GROUP BY product_id");
    st.bind(1, date);
    while (st.step()) out[st.colInt(0)] = st.colDouble(1);
    return out;
}

} // namespace

Table ReportService::stockReport(const std::string& date, std::optional<int> categoryId) {
    requireDate(date);
    auto qty = sumMovements(db_, "doc_date <= ?1", date);

    std::map<int, std::string> catNames;
    for (const auto& c : categories_.findAll({})) catNames[c.id] = c.name;

    Filter f;
    f.categoryId = categoryId;
    f.includeArchived = true;
    auto products = products_.findAll(f);
    auto catName = [&](const Product& p) {
        return p.categoryId && catNames.count(*p.categoryId) ? catNames[*p.categoryId] : std::string("Без категории");
    };
    std::stable_sort(products.begin(), products.end(),
                     [&](const Product& a, const Product& b) { return catName(a) < catName(b); });

    Table t({"Категория", "Артикул", "Наименование", "Ед.", "Количество", "Цена", "Стоимость"});
    t.setNumeric({4, 5, 6});
    Money grand;
    Money catSum;
    std::string currentCat;
    bool first = true;
    auto flushCategory = [&] {
        if (!first) t.addRow({"", "", "Итого по категории «" + currentCat + "»", "", "", "", catSum.toString()});
    };
    for (const auto& p : products) {
        double q = qty.count(p.id) ? qty[p.id] : 0.0;
        if (p.archived && std::fabs(q) < kQtyEps) continue;
        std::string cat = catName(p);
        if (first || cat != currentCat) {
            flushCategory();
            currentCat = cat;
            catSum = Money();
            first = false;
        }
        Money value = p.price.times(q);
        catSum += value;
        grand += value;
        t.addRow({cat, p.sku, p.name, p.unit, formatQty(q), p.price.toString(), value.toString()});
    }
    flushCategory();
    t.addFooter({"ИТОГО", "", "", "", "", "", grand.toString()});
    return t;
}

Table ReportService::movementReport(const std::string& from, const std::string& to) {
    requireDate(from);
    requireDate(to);
    if (from > to) throw UserError("Начало периода позже окончания");
    auto opening = sumMovements(db_, "doc_date < ?1", from);

    struct Turnover {
        double in = 0, out = 0, adj = 0;
    };
    std::unordered_map<int, Turnover> turn;
    auto st = db_.prepare(
        "SELECT m.product_id, d.type, SUM(m.delta) FROM movements m JOIN documents d ON d.id = m.document_id "
        "WHERE m.doc_date >= ?1 AND m.doc_date <= ?2 GROUP BY m.product_id, d.type");
    st.bind(1, from).bind(2, to);
    while (st.step()) {
        auto& t = turn[st.colInt(0)];
        DocType type = docTypeFromString(st.colText(1));
        double sum = st.colDouble(2);
        if (type == DocType::Receipt) t.in += sum;
        else if (type == DocType::Issue) t.out += -sum;
        else t.adj += sum;
    }

    Table t({"Артикул", "Наименование", "Ед.", "Нач. остаток", "Приход", "Расход", "Корректировка", "Кон. остаток"});
    t.setNumeric({3, 4, 5, 6, 7});
    Filter f;
    f.includeArchived = true;
    double tin = 0, tout = 0;
    for (const auto& p : products_.findAll(f)) {
        double start = opening.count(p.id) ? opening[p.id] : 0.0;
        Turnover tv = turn.count(p.id) ? turn[p.id] : Turnover{};
        double end = start + tv.in - tv.out + tv.adj;
        if (std::fabs(start) < kQtyEps && std::fabs(tv.in) < kQtyEps && std::fabs(tv.out) < kQtyEps &&
            std::fabs(tv.adj) < kQtyEps) {
            continue;
        }
        tin += tv.in;
        tout += tv.out;
        t.addRow({p.sku, p.name, p.unit, formatQty(start), formatQty(tv.in), formatQty(tv.out), formatQty(tv.adj),
                  formatQty(end)});
    }
    t.addFooter({"Итого", "", "", "", formatQty(tin), formatQty(tout), "", ""});
    return t;
}

Table ReportService::abcAnalysis(const std::string& from, const std::string& to, double thresholdA,
                                 double thresholdB) {
    requireDate(from);
    requireDate(to);
    if (!(thresholdA > 0 && thresholdA < thresholdB && thresholdB < 100)) {
        throw UserError("Пороги ABC должны удовлетворять 0 < A < B < 100");
    }
    std::unordered_map<int, double> sold;
    auto st = db_.prepare(
        "SELECT m.product_id, -SUM(m.delta) FROM movements m JOIN documents d ON d.id = m.document_id "
        "WHERE d.type = 'issue' AND m.doc_date >= ?1 AND m.doc_date <= ?2 GROUP BY m.product_id");
    st.bind(1, from).bind(2, to);
    while (st.step()) sold[st.colInt(0)] = st.colDouble(1);

    struct Item {
        Product p;
        double qty;
        Money amount;
    };
    std::vector<Item> items;
    Money total;
    for (auto& p : products_.findAll({})) {
        double q = sold.count(p.id) ? std::max(0.0, sold[p.id]) : 0.0;
        Money amount = p.price.times(q);
        total += amount;
        items.push_back({std::move(p), q, amount});
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return b.amount < a.amount; });

    Table t({"№", "Артикул", "Наименование", "Расход", "Сумма", "Доля, %", "Накопл., %", "Группа"});
    t.setNumeric({0, 3, 4, 5, 6});
    double cumulative = 0;
    int counts[3] = {0, 0, 0};
    int n = 1;
    for (const auto& it : items) {
        double share = total.kopecks() > 0
                           ? 100.0 * static_cast<double>(it.amount.kopecks()) / static_cast<double>(total.kopecks())
                           : 0.0;
        // Группа определяется накопленной долей ДО товара: первый товар всегда A.
        char group = 'C';
        if (it.amount.kopecks() > 0) {
            if (cumulative < thresholdA) group = 'A';
            else if (cumulative < thresholdB) group = 'B';
        }
        cumulative += share;
        ++counts[group - 'A'];
        t.addRow({std::to_string(n++), it.p.sku, it.p.name, formatQty(it.qty), it.amount.toString(), percent(share),
                  percent(cumulative), std::string(1, group)});
    }
    t.addFooter({"", "", "Итого: A — " + std::to_string(counts[0]) + ", B — " + std::to_string(counts[1]) +
                             ", C — " + std::to_string(counts[2]),
                 "", total.toString(), "100.0", "", ""});
    return t;
}

} // namespace sk

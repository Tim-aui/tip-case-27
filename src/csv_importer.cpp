#include "stockkeeper/csv_importer.h"

#include "stockkeeper/csv.h"
#include "stockkeeper/util.h"

#include <map>
#include <set>

namespace sk {

namespace {

/// Сопоставление столбцов по заголовку. Если первая строка не похожа на
/// заголовок, столбцы берутся по порядку из defaults.
class Columns {
public:
    Columns(const std::vector<CsvRow>& rows, const std::vector<std::vector<std::string>>& aliases) {
        for (std::size_t i = 0; i < aliases.size(); ++i) index_.push_back(static_cast<int>(i));
        if (rows.empty()) return;
        std::vector<int> found(aliases.size(), -1);
        bool any = false;
        const auto& header = rows.front().fields;
        for (std::size_t c = 0; c < header.size(); ++c) {
            std::string h = utf8ToLower(trim(header[c]));
            for (std::size_t k = 0; k < aliases.size(); ++k) {
                for (const auto& a : aliases[k]) {
                    if (h == a && found[k] < 0) {
                        found[k] = static_cast<int>(c);
                        any = true;
                    }
                }
            }
        }
        if (any) {
            hasHeader_ = true;
            index_ = found;
        }
    }
    bool hasHeader() const { return hasHeader_; }
    /// Значение столбца k в строке или пустая строка.
    std::string get(const CsvRow& r, std::size_t k) const {
        int i = index_[k];
        if (i < 0 || static_cast<std::size_t>(i) >= r.fields.size()) return "";
        return trim(r.fields[static_cast<std::size_t>(i)]);
    }
    bool present(std::size_t k) const { return index_[k] >= 0; }

private:
    std::vector<int> index_;
    bool hasHeader_ = false;
};

/// Накопитель ошибок по строкам файла.
class Errors {
public:
    void add(int line, const std::string& msg) { list_.push_back("  строка " + std::to_string(line) + ": " + msg); }
    void throwIfAny(const std::string& path) const {
        if (list_.empty()) return;
        std::string text = "Файл «" + path + "» не загружен, ошибок: " + std::to_string(list_.size());
        std::size_t shown = 0;
        for (const auto& e : list_) {
            if (++shown > 30) {
                text += "\n  ... и ещё " + std::to_string(list_.size() - 30);
                break;
            }
            text += "\n" + e;
        }
        throw UserError(text);
    }

private:
    std::vector<std::string> list_;
};

std::vector<CsvRow> dataRows(const std::vector<CsvRow>& rows, const Columns& cols) {
    if (!cols.hasHeader() || rows.empty()) return rows;
    return std::vector<CsvRow>(rows.begin() + 1, rows.end());
}

} // namespace

ImportResult CsvImporter::importProducts(const std::string& path, const User& user) {
    auto rows = CsvReader::readFile(path);
    Columns cols(rows, {{"sku", "артикул"},
                        {"name", "наименование", "название"},
                        {"unit", "ед.", "ед", "единица"},
                        {"price", "цена"},
                        {"category", "категория"},
                        {"location", "место", "место хранения"},
                        {"min", "min_stock", "мин.", "минимум", "мин. остаток"},
                        {"reorder", "reorder_qty", "дозаказ"},
                        {"supplier", "поставщик"}});
    Errors errors;
    std::vector<Product> parsed;
    std::vector<std::string> categoryNames;
    std::set<std::string> seen;
    for (const auto& r : dataRows(rows, cols)) {
        try {
            Product p;
            std::string sku = cols.get(r, 0);
            if (auto existing = app_.products.findBySku(sku)) p = *existing;
            p.sku = sku;
            if (!seen.insert(sku).second) throw UserError("артикул " + sku + " повторяется в файле");
            if (!cols.get(r, 1).empty() || p.id == 0) p.name = cols.get(r, 1);
            if (!cols.get(r, 2).empty()) p.unit = cols.get(r, 2);
            if (!cols.get(r, 3).empty()) {
                try {
                    p.price = Money::parse(cols.get(r, 3));
                } catch (const std::invalid_argument& e) {
                    throw UserError(std::string("цена: ") + e.what());
                }
            }
            if (!cols.get(r, 5).empty()) p.location = cols.get(r, 5);
            if (!cols.get(r, 6).empty()) p.minStock = parseQuantity(cols.get(r, 6));
            if (!cols.get(r, 7).empty()) p.reorderQty = parseQuantity(cols.get(r, 7));
            std::string supplier = cols.get(r, 8);
            if (!supplier.empty()) {
                auto s = app_.suppliers.findByName(supplier);
                if (!s) throw UserError("поставщик «" + supplier + "» не найден");
                p.supplierId = s->id;
            }
            p.validate();
            parsed.push_back(p);
            categoryNames.push_back(cols.get(r, 4));
        } catch (const UserError& e) {
            errors.add(r.lineNo, e.what());
        }
    }
    errors.throwIfAny(path);
    if (parsed.empty()) throw UserError("Файл «" + path + "» не содержит данных");

    ImportResult res;
    Transaction tx(app_.db);
    for (std::size_t i = 0; i < parsed.size(); ++i) {
        Product& p = parsed[i];
        if (!categoryNames[i].empty()) p.categoryId = app_.categories.obtain(categoryNames[i]).id;
        bool isNew = p.id == 0;
        app_.products.save(p);
        ++(isNew ? res.created : res.updated);
    }
    app_.audit.write(&user, "import_products",
                     path + ": создано " + std::to_string(res.created) + ", обновлено " + std::to_string(res.updated));
    tx.commit();
    return res;
}

ImportResult CsvImporter::importSuppliers(const std::string& path, const User& user) {
    auto rows = CsvReader::readFile(path);
    Columns cols(rows, {{"name", "наименование", "поставщик"},
                        {"inn", "инн"},
                        {"contacts", "контакты"},
                        {"lead_days", "lead_time_days", "срок поставки", "срок"}});
    Errors errors;
    std::vector<Supplier> parsed;
    std::set<std::string> seen;
    for (const auto& r : dataRows(rows, cols)) {
        try {
            Supplier s;
            std::string name = cols.get(r, 0);
            if (name.empty()) throw UserError("не указано наименование");
            if (!seen.insert(utf8ToLower(name)).second) throw UserError("поставщик «" + name + "» повторяется");
            if (auto existing = app_.suppliers.findByName(name)) s = *existing;
            s.name = name;
            if (!cols.get(r, 1).empty()) s.inn = cols.get(r, 1);
            if (!Supplier::isValidInn(s.inn)) throw UserError("ИНН должен состоять из 10 или 12 цифр");
            if (!cols.get(r, 2).empty()) s.contacts = cols.get(r, 2);
            if (!cols.get(r, 3).empty()) s.leadTimeDays = parseInt(cols.get(r, 3));
            if (s.leadTimeDays < 0) throw UserError("срок поставки не может быть отрицательным");
            parsed.push_back(s);
        } catch (const UserError& e) {
            errors.add(r.lineNo, e.what());
        }
    }
    errors.throwIfAny(path);
    if (parsed.empty()) throw UserError("Файл «" + path + "» не содержит данных");

    ImportResult res;
    Transaction tx(app_.db);
    for (auto& s : parsed) {
        bool isNew = s.id == 0;
        app_.suppliers.save(s);
        ++(isNew ? res.created : res.updated);
    }
    app_.audit.write(&user, "import_suppliers",
                     path + ": создано " + std::to_string(res.created) + ", обновлено " + std::to_string(res.updated));
    tx.commit();
    return res;
}

std::vector<LineInput> CsvImporter::readLines(const std::string& path) {
    auto rows = CsvReader::readFile(path);
    Columns cols(rows, {{"sku", "артикул"}, {"qty", "quantity", "количество", "кол-во"}, {"price", "цена"}});
    Errors errors;
    std::vector<LineInput> out;
    for (const auto& r : dataRows(rows, cols)) {
        try {
            LineInput l;
            l.sku = cols.get(r, 0);
            if (!app_.products.findBySku(l.sku)) throw UserError("товар «" + l.sku + "» не найден");
            l.quantity = parseQuantity(cols.get(r, 1));
            if (l.quantity <= kQtyEps) throw UserError("количество должно быть больше нуля");
            if (!cols.get(r, 2).empty()) {
                try {
                    l.price = Money::parse(cols.get(r, 2));
                } catch (const std::invalid_argument& e) {
                    throw UserError(std::string("цена: ") + e.what());
                }
            }
            out.push_back(l);
        } catch (const UserError& e) {
            errors.add(r.lineNo, e.what());
        }
    }
    errors.throwIfAny(path);
    if (out.empty()) throw UserError("Файл «" + path + "» не содержит строк");
    return out;
}

std::vector<LineInput> CsvImporter::readFacts(const std::string& path) {
    auto rows = CsvReader::readFile(path);
    // Опись содержит заголовок; ищем строку заголовка среди первых строк.
    std::vector<std::vector<std::string>> aliases = {
        {"sku", "артикул"}, {"fact", "факт", "фактическое кол-во", "фактически", "qty", "количество"}};
    std::size_t headerRow = 0;
    for (std::size_t i = 0; i < rows.size() && i < 10; ++i) {
        Columns probe(std::vector<CsvRow>(rows.begin() + static_cast<std::ptrdiff_t>(i), rows.end()), aliases);
        if (probe.hasHeader() && probe.present(0) && probe.present(1)) {
            headerRow = i;
            break;
        }
    }
    std::vector<CsvRow> body(rows.begin() + static_cast<std::ptrdiff_t>(headerRow), rows.end());
    Columns cols(body, aliases);
    Errors errors;
    std::vector<LineInput> out;
    for (const auto& r : dataRows(body, cols)) {
        std::string sku = cols.get(r, 0);
        std::string fact = cols.get(r, 1);
        if (sku.empty() || fact.empty()) continue;  // итоговые строки и непересчитанные позиции
        try {
            if (!app_.products.findBySku(sku)) throw UserError("товар «" + sku + "» не найден");
            out.push_back({sku, parseQuantity(fact), std::nullopt});
        } catch (const UserError& e) {
            errors.add(r.lineNo, e.what());
        }
    }
    errors.throwIfAny(path);
    if (out.empty()) throw UserError("В файле «" + path + "» не найдено ни одного фактического количества");
    return out;
}

ImportResult CsvImporter::importOpeningStock(const std::string& path, const User& user) {
    auto lines = readLines(path);
    auto doc = Document::create(DocType::Receipt);
    doc->counterparty = "Ввод начальных остатков";
    doc->comment = "Импорт из " + path;
    for (const auto& l : lines) {
        Product p = app_.products.require(l.sku);
        doc->addLine(p, l.quantity, l.price ? *l.price : p.price);
    }
    app_.stock.post(*doc, user);
    app_.audit.write(&user, "import_stock", path + " → " + doc->number);
    ImportResult res;
    res.created = static_cast<int>(doc->lines.size());
    res.documentNumber = doc->number;
    return res;
}

} // namespace sk

#include "stockkeeper/repositories.h"

#include "stockkeeper/util.h"

#include <cstdio>

namespace sk {

namespace {

/// Шаблон LIKE для подстроки: экранирует % и _, приводит к нижнему регистру.
std::string likePattern(const std::string& text) {
    std::string p = "%";
    for (char c : utf8ToLower(text)) {
        if (c == '%' || c == '_' || c == '\\') p += '\\';
        p += c;
    }
    return p + "%";
}

const char* kProductCols =
    "id, sku, name, unit, price_kop, category_id, location, min_stock, reorder_qty, supplier_id, archived";

Product readProduct(const Statement& st) {
    Product p;
    p.id = st.colInt(0);
    p.sku = st.colText(1);
    p.name = st.colText(2);
    p.unit = st.colText(3);
    p.price = Money::fromKopecks(st.colInt64(4));
    p.categoryId = st.colOptInt(5);
    p.location = st.colText(6);
    p.minStock = st.colDouble(7);
    p.reorderQty = st.colDouble(8);
    p.supplierId = st.colOptInt(9);
    p.archived = st.colInt(10) != 0;
    return p;
}

const char* kUserCols = "id, login, password_hash, salt, role, active, failed_attempts, locked_until";

User readUser(const Statement& st) {
    User u;
    u.id = st.colInt(0);
    u.login = st.colText(1);
    u.passwordHash = st.colText(2);
    u.salt = st.colText(3);
    u.role = roleFromString(st.colText(4));
    u.active = st.colInt(5) != 0;
    u.failedAttempts = st.colInt(6);
    u.lockedUntil = st.colText(7);
    return u;
}

Supplier readSupplier(const Statement& st) {
    Supplier s;
    s.id = st.colInt(0);
    s.name = st.colText(1);
    s.inn = st.colText(2);
    s.contacts = st.colText(3);
    s.leadTimeDays = st.colInt(4);
    return s;
}

const char* kDocCols =
    "id, type, number, ext_number, date, status, author_id, counterparty, supplier_id, reversal_of, based_on, "
    "comment, posted_at";

} // namespace

// ------------------------------------------------------------- Categories

std::optional<Category> CategoryRepository::findById(int id) {
    auto st = db_.prepare("SELECT id, name FROM categories WHERE id = ?");
    st.bind(1, id);
    if (!st.step()) return std::nullopt;
    return Category{st.colInt(0), st.colText(1)};
}

std::vector<Category> CategoryRepository::findAll(const Filter& f) {
    auto st = db_.prepare("SELECT id, name FROM categories WHERE sk_lower(name) LIKE ? ESCAPE '\\' ORDER BY name");
    st.bind(1, likePattern(f.text));
    std::vector<Category> out;
    while (st.step()) out.push_back({st.colInt(0), st.colText(1)});
    return out;
}

void CategoryRepository::save(Category& c) {
    if (trim(c.name).empty()) throw UserError("Не указано название категории");
    if (auto other = findByName(c.name); other && other->id != c.id) {
        throw UserError("Категория «" + c.name + "» уже существует");
    }
    if (c.id == 0) {
        db_.prepare("INSERT INTO categories(name) VALUES (?)").bind(1, c.name).run();
        c.id = static_cast<int>(db_.lastInsertId());
    } else {
        db_.prepare("UPDATE categories SET name = ? WHERE id = ?").bind(1, c.name).bind(2, c.id).run();
    }
}

void CategoryRepository::remove(int id) {
    auto st = db_.prepare("SELECT COUNT(*) FROM products WHERE category_id = ?");
    st.bind(1, id);
    st.step();
    if (st.colInt(0) > 0) throw UserError("Категория используется в товарах и не может быть удалена");
    db_.prepare("DELETE FROM categories WHERE id = ?").bind(1, id).run();
}

std::optional<Category> CategoryRepository::findByName(const std::string& name) {
    auto st = db_.prepare("SELECT id, name FROM categories WHERE sk_lower(name) = ?");
    st.bind(1, utf8ToLower(trim(name)));
    if (!st.step()) return std::nullopt;
    return Category{st.colInt(0), st.colText(1)};
}

Category CategoryRepository::obtain(const std::string& name) {
    if (auto c = findByName(name)) return *c;
    Category c{0, trim(name)};
    save(c);
    return c;
}

// -------------------------------------------------------------- Suppliers

std::optional<Supplier> SupplierRepository::findById(int id) {
    auto st = db_.prepare("SELECT id, name, inn, contacts, lead_time_days FROM suppliers WHERE id = ?");
    st.bind(1, id);
    if (!st.step()) return std::nullopt;
    return readSupplier(st);
}

std::vector<Supplier> SupplierRepository::findAll(const Filter& f) {
    auto st = db_.prepare(
        "SELECT id, name, inn, contacts, lead_time_days FROM suppliers "
        "WHERE sk_lower(name) LIKE ? ESCAPE '\\' ORDER BY name");
    st.bind(1, likePattern(f.text));
    std::vector<Supplier> out;
    while (st.step()) out.push_back(readSupplier(st));
    return out;
}

void SupplierRepository::save(Supplier& s) {
    s.name = trim(s.name);
    if (s.name.empty()) throw UserError("Не указано наименование поставщика");
    if (!Supplier::isValidInn(s.inn)) throw UserError("ИНН должен состоять из 10 или 12 цифр: «" + s.inn + "»");
    if (s.leadTimeDays < 0) throw UserError("Срок поставки не может быть отрицательным");
    if (auto other = findByName(s.name); other && other->id != s.id) {
        throw UserError("Поставщик «" + s.name + "» уже существует");
    }
    if (s.id == 0) {
        db_.prepare("INSERT INTO suppliers(name, inn, contacts, lead_time_days) VALUES (?, ?, ?, ?)")
            .bind(1, s.name).bind(2, s.inn).bind(3, s.contacts).bind(4, s.leadTimeDays)
            .run();
        s.id = static_cast<int>(db_.lastInsertId());
    } else {
        db_.prepare("UPDATE suppliers SET name = ?, inn = ?, contacts = ?, lead_time_days = ? WHERE id = ?")
            .bind(1, s.name).bind(2, s.inn).bind(3, s.contacts).bind(4, s.leadTimeDays).bind(5, s.id)
            .run();
    }
}

void SupplierRepository::remove(int id) {
    auto st = db_.prepare(
        "SELECT (SELECT COUNT(*) FROM products WHERE supplier_id = ?1) + "
        "(SELECT COUNT(*) FROM documents WHERE supplier_id = ?1)");
    st.bind(1, id);
    st.step();
    if (st.colInt(0) > 0) throw UserError("Поставщик используется в товарах или документах");
    db_.prepare("DELETE FROM suppliers WHERE id = ?").bind(1, id).run();
}

std::optional<Supplier> SupplierRepository::findByName(const std::string& name) {
    auto st = db_.prepare(
        "SELECT id, name, inn, contacts, lead_time_days FROM suppliers WHERE sk_lower(name) = ?");
    st.bind(1, utf8ToLower(trim(name)));
    if (!st.step()) return std::nullopt;
    return readSupplier(st);
}

Supplier SupplierRepository::require(const std::string& name) {
    if (auto s = findByName(name)) return *s;
    throw UserError("Поставщик «" + name + "» не найден (см. supplier list)");
}

// --------------------------------------------------------------- Products

std::optional<Product> ProductRepository::findById(int id) {
    auto st = db_.prepare(std::string("SELECT ") + kProductCols + " FROM products WHERE id = ?");
    st.bind(1, id);
    if (!st.step()) return std::nullopt;
    return readProduct(st);
}

std::vector<Product> ProductRepository::findAll(const Filter& f) {
    std::string sql = std::string("SELECT ") + kProductCols +
                      " FROM products WHERE (sk_lower(sku) LIKE ?1 ESCAPE '\\' OR sk_lower(name) LIKE ?1 ESCAPE '\\')";
    if (f.categoryId) sql += " AND category_id = ?2";
    if (f.supplierId) sql += " AND supplier_id = ?3";
    if (!f.includeArchived) sql += " AND archived = 0";
    sql += " ORDER BY sku";
    auto st = db_.prepare(sql);
    st.bind(1, likePattern(f.text));
    if (f.categoryId) st.bind(2, *f.categoryId);
    if (f.supplierId) st.bind(3, *f.supplierId);
    std::vector<Product> out;
    while (st.step()) out.push_back(readProduct(st));
    return out;
}

void ProductRepository::save(Product& p) {
    p.sku = trim(p.sku);
    p.name = trim(p.name);
    p.validate();
    if (auto other = findBySku(p.sku); other && other->id != p.id) {
        throw UserError("Товар с артикулом " + p.sku + " уже существует");
    }
    if (p.id == 0) {
        auto st = db_.prepare(
            "INSERT INTO products(sku, name, unit, price_kop, category_id, location, min_stock, reorder_qty, "
            "supplier_id, archived) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        st.bind(1, p.sku).bind(2, p.name).bind(3, p.unit).bind(4, p.price.kopecks()).bind(5, p.categoryId)
            .bind(6, p.location).bind(7, p.minStock).bind(8, p.reorderQty).bind(9, p.supplierId)
            .bind(10, p.archived ? 1 : 0);
        st.run();
        p.id = static_cast<int>(db_.lastInsertId());
    } else {
        auto st = db_.prepare(
            "UPDATE products SET sku = ?, name = ?, unit = ?, price_kop = ?, category_id = ?, location = ?, "
            "min_stock = ?, reorder_qty = ?, supplier_id = ?, archived = ? WHERE id = ?");
        st.bind(1, p.sku).bind(2, p.name).bind(3, p.unit).bind(4, p.price.kopecks()).bind(5, p.categoryId)
            .bind(6, p.location).bind(7, p.minStock).bind(8, p.reorderQty).bind(9, p.supplierId)
            .bind(10, p.archived ? 1 : 0).bind(11, p.id);
        st.run();
    }
}

bool ProductRepository::hasMovements(int id) {
    auto st = db_.prepare(
        "SELECT EXISTS(SELECT 1 FROM movements WHERE product_id = ?1) OR "
        "EXISTS(SELECT 1 FROM document_lines WHERE product_id = ?1)");
    st.bind(1, id);
    st.step();
    return st.colInt(0) != 0;
}

void ProductRepository::remove(int id) {
    if (hasMovements(id)) {
        throw UserError("По товару есть движения или документы — удаление запрещено, используйте архивирование (FR-6)");
    }
    db_.prepare("DELETE FROM stock WHERE product_id = ?").bind(1, id).run();
    db_.prepare("DELETE FROM products WHERE id = ?").bind(1, id).run();
}

std::optional<Product> ProductRepository::findBySku(const std::string& sku) {
    auto st = db_.prepare(std::string("SELECT ") + kProductCols + " FROM products WHERE sku = ?");
    st.bind(1, trim(sku));
    if (!st.step()) return std::nullopt;
    return readProduct(st);
}

Product ProductRepository::require(const std::string& sku) {
    if (auto p = findBySku(sku)) return *p;
    throw UserError("Товар с артикулом «" + sku + "» не найден");
}

// ------------------------------------------------------------------ Users

std::optional<User> UserRepository::findById(int id) {
    auto st = db_.prepare(std::string("SELECT ") + kUserCols + " FROM users WHERE id = ?");
    st.bind(1, id);
    if (!st.step()) return std::nullopt;
    return readUser(st);
}

std::vector<User> UserRepository::findAll(const Filter& f) {
    auto st = db_.prepare(std::string("SELECT ") + kUserCols +
                          " FROM users WHERE sk_lower(login) LIKE ? ESCAPE '\\' ORDER BY login");
    st.bind(1, likePattern(f.text));
    std::vector<User> out;
    while (st.step()) out.push_back(readUser(st));
    return out;
}

void UserRepository::save(User& u) {
    u.login = trim(u.login);
    if (u.login.empty() || u.login.find(' ') != std::string::npos) {
        throw UserError("Логин не должен быть пустым или содержать пробелы");
    }
    if (auto other = findByLogin(u.login); other && other->id != u.id) {
        throw UserError("Пользователь «" + u.login + "» уже существует");
    }
    if (u.id == 0) {
        db_.prepare(
               "INSERT INTO users(login, password_hash, salt, role, active, failed_attempts, locked_until) "
               "VALUES (?, ?, ?, ?, ?, ?, ?)")
            .bind(1, u.login).bind(2, u.passwordHash).bind(3, u.salt).bind(4, roleToString(u.role))
            .bind(5, u.active ? 1 : 0).bind(6, u.failedAttempts).bind(7, u.lockedUntil)
            .run();
        u.id = static_cast<int>(db_.lastInsertId());
    } else {
        db_.prepare(
               "UPDATE users SET login = ?, password_hash = ?, salt = ?, role = ?, active = ?, "
               "failed_attempts = ?, locked_until = ? WHERE id = ?")
            .bind(1, u.login).bind(2, u.passwordHash).bind(3, u.salt).bind(4, roleToString(u.role))
            .bind(5, u.active ? 1 : 0).bind(6, u.failedAttempts).bind(7, u.lockedUntil).bind(8, u.id)
            .run();
    }
}

void UserRepository::remove(int /*id*/) {
    // Пользователи не удаляются, чтобы не терять связь с документами и аудитом.
    throw UserError("Пользователей нельзя удалять — заблокируйте учётную запись (user block)");
}

std::optional<User> UserRepository::findByLogin(const std::string& login) {
    auto st = db_.prepare(std::string("SELECT ") + kUserCols + " FROM users WHERE login = ?");
    st.bind(1, trim(login));
    if (!st.step()) return std::nullopt;
    return readUser(st);
}

int UserRepository::count() {
    auto st = db_.prepare("SELECT COUNT(*) FROM users");
    st.step();
    return st.colInt(0);
}

// -------------------------------------------------------------- Documents

std::unique_ptr<Document> DocumentRepository::load(Statement& st) {
    auto d = Document::create(docTypeFromString(st.colText(1)));
    d->id = st.colInt(0);
    d->number = st.colText(2);
    d->extNumber = st.colText(3);
    d->date = st.colText(4);
    d->status = docStatusFromString(st.colText(5));
    d->authorId = st.colInt(6);
    d->counterparty = st.colText(7);
    d->supplierId = st.colOptInt(8);
    d->reversalOf = st.colOptInt(9);
    d->basedOn = st.colOptInt(10);
    d->comment = st.colText(11);
    d->postedAt = st.colText(12);
    return d;
}

void DocumentRepository::loadLines(Document& d) {
    auto st = db_.prepare(
        "SELECT l.product_id, p.sku, p.name, p.unit, l.quantity, l.price_kop, l.book_qty, l.counted "
        "FROM document_lines l JOIN products p ON p.id = l.product_id "
        "WHERE l.document_id = ? ORDER BY l.line_no");
    st.bind(1, d.id);
    d.lines.clear();
    while (st.step()) {
        DocumentLine l;
        l.productId = st.colInt(0);
        l.sku = st.colText(1);
        l.name = st.colText(2);
        l.unit = st.colText(3);
        l.quantity = st.colDouble(4);
        l.price = Money::fromKopecks(st.colInt64(5));
        l.bookQty = st.colDouble(6);
        l.counted = st.colInt(7) != 0;
        d.lines.push_back(l);
    }
}

std::unique_ptr<Document> DocumentRepository::findById(int id) {
    auto st = db_.prepare(std::string("SELECT ") + kDocCols + " FROM documents WHERE id = ?");
    st.bind(1, id);
    if (!st.step()) return nullptr;
    auto d = load(st);
    loadLines(*d);
    return d;
}

std::unique_ptr<Document> DocumentRepository::findByNumber(const std::string& number) {
    auto st = db_.prepare(std::string("SELECT ") + kDocCols + " FROM documents WHERE number = ?");
    st.bind(1, trim(number));
    if (!st.step()) return nullptr;
    auto d = load(st);
    loadLines(*d);
    return d;
}

std::unique_ptr<Document> DocumentRepository::require(const std::string& number) {
    auto d = findByNumber(number);
    if (!d) throw UserError("Документ «" + number + "» не найден");
    return d;
}

std::vector<std::unique_ptr<Document>> DocumentRepository::list(const DocumentFilter& f) {
    std::string sql = std::string("SELECT ") + kDocCols + " FROM documents WHERE 1 = 1";
    if (f.type) sql += " AND type = ?1";
    if (f.status) sql += " AND status = ?2";
    if (f.supplierId) sql += " AND supplier_id = ?3";
    if (!f.from.empty()) sql += " AND date >= ?4";
    if (!f.to.empty()) sql += " AND date <= ?5";
    sql += " ORDER BY date DESC, id DESC LIMIT ?6";
    auto st = db_.prepare(sql);
    if (f.type) st.bind(1, docTypeToString(*f.type));
    if (f.status) st.bind(2, docStatusToString(*f.status));
    if (f.supplierId) st.bind(3, *f.supplierId);
    if (!f.from.empty()) st.bind(4, f.from);
    if (!f.to.empty()) st.bind(5, f.to);
    st.bind(6, f.limit);
    std::vector<std::unique_ptr<Document>> out;
    while (st.step()) out.push_back(load(st));
    for (auto& d : out) loadLines(*d);
    return out;
}

void DocumentRepository::save(Document& d) {
    Transaction tx(db_);
    if (d.id == 0) {
        db_.prepare(
               "INSERT INTO documents(type, number, ext_number, date, status, author_id, counterparty, "
               "supplier_id, reversal_of, based_on, comment, created_at, posted_at) "
               "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)")
            .bind(1, docTypeToString(d.type())).bind(2, d.number).bind(3, d.extNumber).bind(4, d.date)
            .bind(5, docStatusToString(d.status)).bind(6, d.authorId).bind(7, d.counterparty)
            .bind(8, d.supplierId).bind(9, d.reversalOf).bind(10, d.basedOn).bind(11, d.comment)
            .bind(12, nowTimestamp()).bind(13, d.postedAt)
            .run();
        d.id = static_cast<int>(db_.lastInsertId());
    } else {
        db_.prepare(
               "UPDATE documents SET number = ?, ext_number = ?, date = ?, status = ?, counterparty = ?, "
               "supplier_id = ?, reversal_of = ?, based_on = ?, comment = ?, posted_at = ? WHERE id = ?")
            .bind(1, d.number).bind(2, d.extNumber).bind(3, d.date).bind(4, docStatusToString(d.status))
            .bind(5, d.counterparty).bind(6, d.supplierId).bind(7, d.reversalOf).bind(8, d.basedOn)
            .bind(9, d.comment).bind(10, d.postedAt).bind(11, d.id)
            .run();
        db_.prepare("DELETE FROM document_lines WHERE document_id = ?").bind(1, d.id).run();
    }
    auto ins = db_.prepare(
        "INSERT INTO document_lines(document_id, line_no, product_id, quantity, price_kop, book_qty, counted) "
        "VALUES (?, ?, ?, ?, ?, ?, ?)");
    int n = 1;
    for (const auto& l : d.lines) {
        ins.bind(1, d.id).bind(2, n++).bind(3, l.productId).bind(4, l.quantity).bind(5, l.price.kopecks())
            .bind(6, l.bookQty).bind(7, l.counted ? 1 : 0);
        ins.run();
        ins.reset();
    }
    tx.commit();
}

std::string DocumentRepository::nextNumber(DocType t) {
    std::string key = docTypeToString(t);
    for (;;) {
        db_.prepare("INSERT INTO counters(type, last) VALUES (?, 1) ON CONFLICT(type) DO UPDATE SET last = last + 1")
            .bind(1, key)
            .run();
        auto st = db_.prepare("SELECT last FROM counters WHERE type = ?");
        st.bind(1, key);
        st.step();
        char buf[16];
        std::snprintf(buf, sizeof buf, "%04d", st.colInt(0));
        std::string number = Document::numberPrefix(t) + "-" + buf;
        if (!numberExists(number)) return number;
    }
}

bool DocumentRepository::numberExists(const std::string& number) {
    auto st = db_.prepare("SELECT 1 FROM documents WHERE number = ?");
    st.bind(1, number);
    return st.step();
}

bool DocumentRepository::hasReversal(int id) {
    auto st = db_.prepare("SELECT 1 FROM documents WHERE reversal_of = ?");
    st.bind(1, id);
    return st.step();
}

} // namespace sk

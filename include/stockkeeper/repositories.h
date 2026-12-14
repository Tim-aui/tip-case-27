#pragma once
/// @file repositories.h
/// Реализации IRepository<T> поверх SqliteStorage.

#include "stockkeeper/document.h"
#include "stockkeeper/product.h"
#include "stockkeeper/repository.h"
#include "stockkeeper/sqlite_storage.h"
#include "stockkeeper/user.h"

#include <memory>

namespace sk {

class CategoryRepository : public IRepository<Category> {
public:
    explicit CategoryRepository(SqliteStorage& db) : db_(db) {}
    std::optional<Category> findById(int id) override;
    std::vector<Category> findAll(const Filter& f) override;
    void save(Category& c) override;
    void remove(int id) override;
    std::optional<Category> findByName(const std::string& name);
    /// Находит категорию по имени или создаёт новую.
    Category obtain(const std::string& name);

private:
    SqliteStorage& db_;
};

class SupplierRepository : public IRepository<Supplier> {
public:
    explicit SupplierRepository(SqliteStorage& db) : db_(db) {}
    std::optional<Supplier> findById(int id) override;
    std::vector<Supplier> findAll(const Filter& f) override;
    void save(Supplier& s) override;
    void remove(int id) override;
    std::optional<Supplier> findByName(const std::string& name);
    /// По имени или бросает UserError.
    Supplier require(const std::string& name);

private:
    SqliteStorage& db_;
};

class ProductRepository : public IRepository<Product> {
public:
    explicit ProductRepository(SqliteStorage& db) : db_(db) {}
    std::optional<Product> findById(int id) override;
    /// Отбор по подстроке артикула/наименования, категории, поставщику.
    std::vector<Product> findAll(const Filter& f) override;
    void save(Product& p) override;
    /// Удаляет товар; бросает UserError, если по нему есть движения (FR-6).
    void remove(int id) override;
    std::optional<Product> findBySku(const std::string& sku);
    /// По артикулу или бросает UserError.
    Product require(const std::string& sku);
    bool hasMovements(int id);

private:
    SqliteStorage& db_;
};

class UserRepository : public IRepository<User> {
public:
    explicit UserRepository(SqliteStorage& db) : db_(db) {}
    std::optional<User> findById(int id) override;
    std::vector<User> findAll(const Filter& f) override;
    void save(User& u) override;
    void remove(int id) override;
    std::optional<User> findByLogin(const std::string& login);
    int count();

private:
    SqliteStorage& db_;
};

/// Отбор документов.
struct DocumentFilter {
    std::optional<DocType> type;
    std::optional<DocStatus> status;
    std::optional<int> supplierId;
    std::string from;  ///< дата с (включительно)
    std::string to;    ///< дата по (включительно)
    int limit = 100;
};

/// Хранилище документов вместе с табличными частями.
class DocumentRepository {
public:
    explicit DocumentRepository(SqliteStorage& db) : db_(db) {}
    std::unique_ptr<Document> findById(int id);
    std::unique_ptr<Document> findByNumber(const std::string& number);
    /// По номеру или бросает UserError.
    std::unique_ptr<Document> require(const std::string& number);
    /// Список заголовков (без строк).
    std::vector<std::unique_ptr<Document>> list(const DocumentFilter& f);
    /// Сохраняет заголовок и перезаписывает строки.
    void save(Document& d);
    /// Следующий автоматический номер: ПН-0001, РН-0002, ...
    std::string nextNumber(DocType t);
    bool numberExists(const std::string& number);
    /// Есть ли уже сторно-документ для данного.
    bool hasReversal(int id);

private:
    std::unique_ptr<Document> load(Statement& st);
    void loadLines(Document& d);
    SqliteStorage& db_;
};

} // namespace sk

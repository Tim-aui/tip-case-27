#pragma once
/// @file repository.h
/// Шаблонный интерфейс хранилища IRepository<T> (NFR-12): бизнес-логика
/// работает с ним, а не с конкретной СУБД, что позволяет подменять хранилище.

#include <optional>
#include <string>
#include <vector>

namespace sk {

/// Условия отбора для findAll. Каждый репозиторий учитывает применимые поля.
struct Filter {
    std::string text;                 ///< подстрока (без учёта регистра)
    std::optional<int> categoryId;
    std::optional<int> supplierId;
    bool includeArchived = false;
};

template <typename T>
class IRepository {
public:
    virtual ~IRepository() = default;
    virtual std::optional<T> findById(int id) = 0;
    virtual std::vector<T> findAll(const Filter& f) = 0;
    /// Вставка (id == 0, id заполняется) или обновление.
    virtual void save(T& obj) = 0;
    virtual void remove(int id) = 0;
};

} // namespace sk

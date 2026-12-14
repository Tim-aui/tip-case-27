#pragma once
/// @file args.h
/// Разбор аргументов командной строки: позиционные аргументы,
/// опции «--ключ значение» / «--ключ=значение» (могут повторяться) и флаги.

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sk {

class Args {
public:
    /// Разбирает аргументы; опции из flagNames не принимают значения.
    static Args parse(const std::vector<std::string>& tokens, const std::set<std::string>& flagNames);
    /// Разбивает строку интерактивного режима на слова с учётом кавычек.
    static std::vector<std::string> tokenize(const std::string& line);

    /// Позиционный аргумент или nullopt.
    std::optional<std::string> pos(std::size_t i) const;
    /// Позиционный аргумент или UserError с подсказкой what.
    std::string requirePos(std::size_t i, const std::string& what) const;
    std::size_t posCount() const { return positional_.size(); }

    bool has(const std::string& name) const { return options_.count(name) > 0; }
    bool flag(const std::string& name) const { return flags_.count(name) > 0; }
    /// Последнее значение опции.
    std::optional<std::string> get(const std::string& name) const;
    std::string get(const std::string& name, const std::string& def) const;
    std::string require(const std::string& name, const std::string& what) const;
    /// Все значения повторяющейся опции в порядке появления.
    std::vector<std::string> getAll(const std::string& name) const;

    /// Сдвигает позиционные аргументы (для подкоманд).
    Args shifted(std::size_t n = 1) const;
    /// Проверка, что нет неизвестных опций.
    void allowOnly(const std::set<std::string>& names) const;

private:
    std::vector<std::string> positional_;
    std::map<std::string, std::vector<std::string>> options_;
    std::set<std::string> flags_;
};

} // namespace sk

#pragma once
/// @file table.h
/// Табличный результат отчёта: вывод в консоль и сохранение в CSV (FR-27).

#include <ostream>
#include <string>
#include <vector>

namespace sk {

class Table {
public:
    explicit Table(std::vector<std::string> headers = {});

    /// Номера столбцов, выравниваемых по правому краю (числа).
    void setNumeric(std::vector<std::size_t> columns) { numeric_ = std::move(columns); }
    void addRow(std::vector<std::string> row);
    /// Итоговая строка (выводится под разделителем).
    void addFooter(std::vector<std::string> row);

    bool empty() const { return rows_.empty(); }
    std::size_t size() const { return rows_.size(); }
    const std::vector<std::string>& headers() const { return headers_; }
    const std::vector<std::vector<std::string>>& rows() const { return rows_; }

    /// Вывод с выравниванием по ширине символов UTF-8.
    void print(std::ostream& out) const;
    void saveCsv(const std::string& path) const;

private:
    std::vector<std::string> headers_;
    std::vector<std::vector<std::string>> rows_;
    std::vector<std::vector<std::string>> footer_;
    std::vector<std::size_t> numeric_;
};

} // namespace sk

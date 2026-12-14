#pragma once
/// @file report_service.h
/// Отчёты: остатки на дату, движение за период, ABC-анализ (FR-24…FR-27).

#include "stockkeeper/repositories.h"
#include "stockkeeper/sqlite_storage.h"
#include "stockkeeper/table.h"

#include <optional>
#include <string>

namespace sk {

class ReportService {
public:
    ReportService(SqliteStorage& db, ProductRepository& products, CategoryRepository& categories)
        : db_(db), products_(products), categories_(categories) {}

    /// Остатки на дату: количество и стоимость, итоги по категориям (FR-24).
    Table stockReport(const std::string& date, std::optional<int> categoryId = std::nullopt);
    /// Движение за период: начальный остаток, приход, расход, корректировки, конечный (FR-25).
    Table movementReport(const std::string& from, const std::string& to);
    /// ABC-анализ по сумме расхода за период (FR-26). Пороги в процентах.
    Table abcAnalysis(const std::string& from, const std::string& to, double thresholdA = 80, double thresholdB = 95);

private:
    SqliteStorage& db_;
    ProductRepository& products_;
    CategoryRepository& categories_;
};

} // namespace sk

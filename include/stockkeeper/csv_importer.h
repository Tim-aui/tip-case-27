#pragma once
/// @file csv_importer.h
/// Импорт справочников, начальных остатков и строк документов из CSV (FR-28, FR-19).
/// Файл проверяется построчно; при любой ошибке ничего не загружается.

#include "stockkeeper/application.h"

#include <string>
#include <vector>

namespace sk {

struct ImportResult {
    int created = 0;
    int updated = 0;
    std::string documentNumber;  ///< для начальных остатков
};

/// Строка документа из файла: артикул, количество, цена (необязательна).
struct LineInput {
    std::string sku;
    double quantity = 0;
    std::optional<Money> price;
};

class CsvImporter {
public:
    explicit CsvImporter(Application& app) : app_(app) {}

    /// sku;name;unit;price;category;location;min;reorder;supplier — новые создаются, существующие обновляются.
    ImportResult importProducts(const std::string& path, const User& user);
    /// name;inn;contacts;lead_days
    ImportResult importSuppliers(const std::string& path, const User& user);
    /// sku;qty;price — проводится одна приходная накладная «Ввод начальных остатков».
    ImportResult importOpeningStock(const std::string& path, const User& user);

    /// Строки документа: sku;qty[;price]. Товары проверяются по справочнику.
    std::vector<LineInput> readLines(const std::string& path);
    /// Фактические количества инвентаризации: столбцы «Артикул» и «Факт»
    /// (формат описи, выгружаемой inventory start) или sku;qty. Пустой факт пропускается.
    std::vector<LineInput> readFacts(const std::string& path);

private:
    Application& app_;
};

} // namespace sk

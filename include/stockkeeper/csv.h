#pragma once
/// @file csv.h
/// Чтение и запись CSV (NFR-13): UTF-8 / Windows-1251, разделители «;» и «,»,
/// экспорт в UTF-8 с BOM для корректного открытия в Excel.

#include <fstream>
#include <string>
#include <vector>

namespace sk {

struct CsvRow {
    int lineNo = 0;                    ///< номер строки в файле (с 1)
    std::vector<std::string> fields;
};

class CsvReader {
public:
    /// Читает весь файл; бросает UserError, если файл не открыт.
    static std::vector<CsvRow> readFile(const std::string& path);
    /// Разбор текста (уже в любой поддерживаемой кодировке).
    static std::vector<CsvRow> parse(std::string text);
    /// Определяет разделитель по первой непустой строке.
    static char detectDelimiter(const std::string& text);
};

class CsvWriter {
public:
    /// Открывает файл и пишет BOM; бросает UserError при ошибке.
    explicit CsvWriter(const std::string& path, char delimiter = ';');
    void writeRow(const std::vector<std::string>& fields);
    void close();

    static std::string escape(const std::string& field, char delimiter);

private:
    std::ofstream out_;
    std::string path_;
    char delim_;
};

} // namespace sk

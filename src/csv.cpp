#include "stockkeeper/csv.h"

#include "stockkeeper/util.h"

#include <sstream>

namespace sk {

std::vector<CsvRow> CsvReader::readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw UserError("Не удалось открыть файл «" + path + "»");
    std::ostringstream ss;
    ss << in.rdbuf();
    return parse(ss.str());
}

char CsvReader::detectDelimiter(const std::string& text) {
    std::size_t semi = 0;
    std::size_t comma = 0;
    bool quoted = false;
    bool any = false;
    for (char c : text) {
        if (c == '"') quoted = !quoted;
        if (quoted) continue;
        if (c == '\n') {
            if (any) break;
            continue;
        }
        if (c != '\r' && c != ' ') any = true;
        if (c == ';') ++semi;
        if (c == ',') ++comma;
    }
    return semi >= comma && semi > 0 ? ';' : (comma > 0 ? ',' : ';');
}

std::vector<CsvRow> CsvReader::parse(std::string text) {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    if (!isValidUtf8(text)) text = cp1251ToUtf8(text);
    char delim = detectDelimiter(text);

    std::vector<CsvRow> rows;
    CsvRow row;
    std::string field;
    bool quoted = false;
    bool fieldStarted = false;
    int line = 1;
    row.lineNo = 1;

    auto endField = [&] {
        row.fields.push_back(fieldStarted ? field : trim(field));
        field.clear();
        fieldStarted = false;
    };
    auto endRow = [&] {
        endField();
        bool empty = true;
        for (const auto& f : row.fields) {
            if (!trim(f).empty()) empty = false;
        }
        if (!empty) rows.push_back(row);
        row = CsvRow{};
        row.lineNo = line;
    };

    for (std::size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    field += '"';
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                if (c == '\n') ++line;
                field += c;
            }
        } else if (c == '"' && trim(field).empty()) {
            quoted = true;
            fieldStarted = true;
            field.clear();
        } else if (c == delim) {
            endField();
        } else if (c == '\n') {
            ++line;
            endRow();
        } else if (c != '\r') {
            field += c;
        }
    }
    if (!field.empty() || !row.fields.empty()) endRow();
    return rows;
}

CsvWriter::CsvWriter(const std::string& path, char delimiter)
    : out_(path, std::ios::binary | std::ios::trunc), path_(path), delim_(delimiter) {
    if (!out_) throw UserError("Не удалось создать файл «" + path + "»");
    out_ << "\xEF\xBB\xBF";
}

std::string CsvWriter::escape(const std::string& f, char delimiter) {
    if (f.find_first_of(std::string("\"\r\n") + delimiter) == std::string::npos) return f;
    std::string s = "\"";
    for (char c : f) {
        if (c == '"') s += '"';
        s += c;
    }
    return s + "\"";
}

void CsvWriter::writeRow(const std::vector<std::string>& fields) {
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i) out_ << delim_;
        out_ << escape(fields[i], delim_);
    }
    out_ << "\r\n";
}

void CsvWriter::close() {
    out_.close();
    if (out_.fail()) throw UserError("Ошибка записи файла «" + path_ + "»");
}

} // namespace sk

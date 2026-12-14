#include "stockkeeper/table.h"

#include "stockkeeper/csv.h"
#include "stockkeeper/util.h"

#include <algorithm>

namespace sk {

Table::Table(std::vector<std::string> headers) : headers_(std::move(headers)) {}

void Table::addRow(std::vector<std::string> row) {
    row.resize(headers_.size());
    rows_.push_back(std::move(row));
}

void Table::addFooter(std::vector<std::string> row) {
    row.resize(headers_.size());
    footer_.push_back(std::move(row));
}

void Table::print(std::ostream& out) const {
    std::vector<std::size_t> w(headers_.size(), 0);
    auto measure = [&](const std::vector<std::string>& r) {
        for (std::size_t i = 0; i < r.size() && i < w.size(); ++i) w[i] = std::max(w[i], utf8Length(r[i]));
    };
    measure(headers_);
    for (const auto& r : rows_) measure(r);
    for (const auto& r : footer_) measure(r);

    auto isNum = [&](std::size_t i) { return std::find(numeric_.begin(), numeric_.end(), i) != numeric_.end(); };
    auto line = [&](const std::vector<std::string>& r) {
        std::string s = " ";
        for (std::size_t i = 0; i < w.size(); ++i) {
            const std::string& cell = i < r.size() ? r[i] : std::string();
            std::string pad(w[i] - utf8Length(cell), ' ');
            if (i > 0) s += "  ";
            s += isNum(i) ? pad + cell : cell + pad;
        }
        while (!s.empty() && s.back() == ' ') s.pop_back();
        out << s << '\n';
    };
    auto rule = [&] {
        std::size_t total = 0;
        for (auto x : w) total += x + 2;
        if (total >= 2) total -= 2;
        std::string s = " ";
        for (std::size_t i = 0; i < total; ++i) s += "─";
        out << s << '\n';
    };

    line(headers_);
    rule();
    for (const auto& r : rows_) line(r);
    if (!footer_.empty()) {
        rule();
        for (const auto& r : footer_) line(r);
    }
}

void Table::saveCsv(const std::string& path) const {
    CsvWriter wr(path);
    wr.writeRow(headers_);
    for (const auto& r : rows_) wr.writeRow(r);
    for (const auto& r : footer_) wr.writeRow(r);
    wr.close();
}

} // namespace sk

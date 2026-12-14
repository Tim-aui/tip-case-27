#include "stockkeeper/util.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <sstream>

namespace sk {

namespace {

std::tm localNow() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}

std::string formatTm(const std::tm& tm, const char* fmt) {
    char buf[64];
    std::strftime(buf, sizeof buf, fmt, &tm);
    return buf;
}

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Кодовые точки Unicode для байтов 0x80–0xBF кодировки Windows-1251.
const std::uint16_t kCp1251High[64] = {
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
    0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x003F, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
    0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
    0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
};

} // namespace

std::string nowTimestamp() { return formatTm(localNow(), "%Y-%m-%d %H:%M:%S"); }
std::string timestampAfter(long seconds) {
    std::time_t t = std::time(nullptr) + seconds;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return formatTm(tm, "%Y-%m-%d %H:%M:%S");
}
std::string today() { return formatTm(localNow(), "%Y-%m-%d"); }
std::string fileTimestamp() { return formatTm(localNow(), "%Y%m%d-%H%M%S"); }

bool isValidDate(const std::string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
        if (d[i] < '0' || d[i] > '9') return false;
    }
    int y = std::stoi(d.substr(0, 4));
    int m = std::stoi(d.substr(5, 2));
    int day = std::stoi(d.substr(8, 2));
    if (m < 1 || m > 12 || day < 1) return false;
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = kDays[m - 1];
    bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (m == 2 && leap) maxDay = 29;
    return day <= maxDay;
}

std::string requireDate(const std::string& date) {
    if (!isValidDate(date)) throw UserError("Неверная дата «" + date + "», ожидается ГГГГ-ММ-ДД");
    return date;
}

std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    auto b = s.find_first_not_of(ws);
    if (b == std::string::npos) return "";
    auto e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

std::string utf8ToLower(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        auto c = static_cast<unsigned char>(s[i]);
        if (c >= 'A' && c <= 'Z') {
            out += static_cast<char>(c + 32);
        } else if (c == 0xD0 && i + 1 < s.size()) {
            auto n = static_cast<unsigned char>(s[i + 1]);
            if (n >= 0x90 && n <= 0x9F) {          // А..П → а..п
                out += static_cast<char>(0xD0);
                out += static_cast<char>(n + 0x20);
            } else if (n >= 0xA0 && n <= 0xAF) {   // Р..Я → р..я
                out += static_cast<char>(0xD1);
                out += static_cast<char>(n - 0x20);
            } else if (n >= 0x80 && n <= 0x8F) {   // Ѐ..Џ (в т.ч. Ё) → ѐ..џ
                out += static_cast<char>(0xD1);
                out += static_cast<char>(n + 0x10);
            } else {
                out += static_cast<char>(c);
                out += static_cast<char>(n);
            }
            ++i;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

std::size_t utf8Length(const std::string& s) {
    std::size_t n = 0;
    for (char ch : s) {
        if ((static_cast<unsigned char>(ch) & 0xC0) != 0x80) ++n;
    }
    return n;
}

bool isValidUtf8(const std::string& s) {
    std::size_t i = 0;
    while (i < s.size()) {
        auto c = static_cast<unsigned char>(s[i]);
        int extra;
        if (c < 0x80) extra = 0;
        else if ((c & 0xE0) == 0xC0 && c >= 0xC2) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else if ((c & 0xF8) == 0xF0 && c <= 0xF4) extra = 3;
        else return false;
        if (i + extra >= s.size() + (extra == 0 ? 1 : 0)) return false;
        for (int k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        }
        i += extra + 1;
    }
    return true;
}

std::string cp1251ToUtf8(const std::string& s) {
    std::string out;
    out.reserve(s.size() * 2);
    for (char ch : s) {
        auto c = static_cast<unsigned char>(ch);
        if (c < 0x80) out += ch;
        else if (c >= 0xC0) appendUtf8(out, 0x0410 + (c - 0xC0));
        else appendUtf8(out, kCp1251High[c - 0x80]);
    }
    return out;
}

double parseQuantity(const std::string& text) {
    std::string s = trim(text);
    for (char& c : s) {
        if (c == ',') c = '.';
    }
    if (s.empty()) throw UserError("Не указано количество");
    std::size_t pos = 0;
    double v;
    try {
        v = std::stod(s, &pos);
    } catch (const std::exception&) {
        throw UserError("Неверное количество: «" + text + "»");
    }
    if (pos != s.size() || !std::isfinite(v)) throw UserError("Неверное количество: «" + text + "»");
    if (v < 0) throw UserError("Количество не может быть отрицательным: " + text);
    return v;
}

int parseInt(const std::string& text) {
    std::string s = trim(text);
    std::size_t pos = 0;
    int v;
    try {
        v = std::stoi(s, &pos);
    } catch (const std::exception&) {
        throw UserError("Ожидается целое число: «" + text + "»");
    }
    if (pos != s.size()) throw UserError("Ожидается целое число: «" + text + "»");
    return v;
}

std::string formatQty(double q) {
    if (std::fabs(q) < kQtyEps) return "0";
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.3f", q);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

} // namespace sk

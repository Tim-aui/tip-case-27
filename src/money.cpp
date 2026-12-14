#include "stockkeeper/money.h"

#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace sk {

Money Money::parse(const std::string& text) {
    std::string s;
    for (char c : text) {
        if (c != ' ') s += c;
    }
    if (s.empty()) throw std::invalid_argument("пустая сумма");

    bool negative = false;
    std::size_t i = 0;
    if (s[0] == '-' || s[0] == '+') {
        negative = s[0] == '-';
        i = 1;
    }
    std::int64_t rubles = 0;
    std::int64_t kop = 0;
    int fracDigits = 0;
    bool seenSep = false;
    bool seenDigit = false;
    for (; i < s.size(); ++i) {
        char c = s[i];
        if (c == '.' || c == ',') {
            if (seenSep) throw std::invalid_argument("неверная сумма: " + text);
            seenSep = true;
        } else if (c >= '0' && c <= '9') {
            seenDigit = true;
            if (seenSep) {
                if (++fracDigits > 2) throw std::invalid_argument("больше двух знаков копеек: " + text);
                kop = kop * 10 + (c - '0');
            } else {
                rubles = rubles * 10 + (c - '0');
                if (rubles > 1000000000000LL) throw std::invalid_argument("слишком большая сумма: " + text);
            }
        } else {
            throw std::invalid_argument("неверная сумма: " + text);
        }
    }
    if (!seenDigit) throw std::invalid_argument("неверная сумма: " + text);
    if (fracDigits == 1) kop *= 10;
    std::int64_t total = rubles * 100 + kop;
    return fromKopecks(negative ? -total : total);
}

std::string Money::toString() const {
    std::int64_t a = std::llabs(kop_);
    std::string frac = std::to_string(a % 100);
    if (frac.size() < 2) frac = "0" + frac;
    return (kop_ < 0 ? "-" : "") + std::to_string(a / 100) + "." + frac;
}

Money Money::times(double quantity) const {
    double v = static_cast<double>(kop_) * quantity;
    return fromKopecks(static_cast<std::int64_t>(std::llround(v)));
}

} // namespace sk

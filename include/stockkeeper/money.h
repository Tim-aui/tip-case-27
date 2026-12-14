#pragma once
/// @file money.h
/// Денежная сумма в целых копейках (NFR-14): без ошибок округления double.

#include <cstdint>
#include <string>

namespace sk {

class Money {
public:
    Money() = default;
    static Money fromKopecks(std::int64_t kop) { Money m; m.kop_ = kop; return m; }

    /// Разбор строки вида "123", "123.4", "123,45", "-5.00".
    /// Бросает std::invalid_argument при неверном формате.
    static Money parse(const std::string& text);

    std::int64_t kopecks() const { return kop_; }

    /// Строка вида "1234.50".
    std::string toString() const;

    /// Сумма за количество единиц (округление до копейки, половина — от нуля).
    Money times(double quantity) const;

    Money operator+(Money o) const { return fromKopecks(kop_ + o.kop_); }
    Money operator-(Money o) const { return fromKopecks(kop_ - o.kop_); }
    Money& operator+=(Money o) { kop_ += o.kop_; return *this; }
    bool operator==(Money o) const { return kop_ == o.kop_; }
    bool operator!=(Money o) const { return kop_ != o.kop_; }
    bool operator<(Money o) const { return kop_ < o.kop_; }

private:
    std::int64_t kop_ = 0;
};

} // namespace sk

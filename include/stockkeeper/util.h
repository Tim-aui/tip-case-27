#pragma once
/// @file util.h
/// Вспомогательные функции: даты, строки, UTF-8, количества.

#include <stdexcept>
#include <string>
#include <vector>

namespace sk {

/// Ошибка, понятная пользователю (выводится как есть, код возврата 1).
class UserError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Текущие дата и время "YYYY-MM-DD HH:MM:SS" (локальное время).
std::string nowTimestamp();
/// Метка времени через seconds секунд от текущего момента (может быть < 0).
std::string timestampAfter(long seconds);
/// Текущая дата "YYYY-MM-DD".
std::string today();
/// Проверка формата даты "YYYY-MM-DD" и её корректности.
bool isValidDate(const std::string& date);
/// Возвращает дату или бросает UserError.
std::string requireDate(const std::string& date);
/// Метка времени для имени файла: "YYYYMMDD-HHMMSS".
std::string fileTimestamp();

std::string trim(const std::string& s);
std::vector<std::string> split(const std::string& s, char sep);

/// Нижний регистр для ASCII и кириллицы в UTF-8 (FR-9: поиск без учёта регистра).
std::string utf8ToLower(const std::string& s);
/// Число символов (кодовых точек) в UTF-8 строке.
std::size_t utf8Length(const std::string& s);
/// Проверка корректности UTF-8.
bool isValidUtf8(const std::string& s);
/// Перекодировка Windows-1251 → UTF-8 (NFR-13).
std::string cp1251ToUtf8(const std::string& s);

/// Разбор количества (неотрицательное, допускается запятая). Бросает UserError.
double parseQuantity(const std::string& text);
/// Разбор целого числа. Бросает UserError.
int parseInt(const std::string& text);
/// Количество без лишних нулей: 5, 2.5, 0.125.
std::string formatQty(double q);

/// Погрешность сравнения количеств.
constexpr double kQtyEps = 1e-9;

} // namespace sk

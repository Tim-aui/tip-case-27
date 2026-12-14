#pragma once
/// @file console.h
/// Ввод с консоли: пароль без эха (NFR-5), подтверждения, настройка UTF-8.

#include <string>

namespace sk::console {

/// Подготовка консоли (UTF-8 в Windows).
void init();
/// Подключён ли стандартный ввод к терминалу.
bool isInteractive();
/// Чтение строки с приглашением. false — конец ввода.
bool readLine(const std::string& prompt, std::string& line);
/// Чтение пароля без отображения на экране.
std::string readPassword(const std::string& prompt);
/// Запрос подтверждения («да»/«yes»).
bool confirm(const std::string& question);

} // namespace sk::console

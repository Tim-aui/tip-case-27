#include "stockkeeper/console.h"

#include "stockkeeper/util.h"

#include <iostream>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace sk::console {

void init() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

bool isInteractive() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

bool readLine(const std::string& prompt, std::string& line) {
    if (isInteractive()) std::cout << prompt << std::flush;
    if (!std::getline(std::cin, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return true;
}

std::string readPassword(const std::string& prompt) {
    std::string pwd;
    if (!isInteractive()) {
        // Пакетный режим: пароль читается из стандартного ввода (например, из файла).
        if (!std::getline(std::cin, pwd)) throw UserError("Пароль не передан во входном потоке");
        if (!pwd.empty() && pwd.back() == '\r') pwd.pop_back();
        return pwd;
    }
    std::cout << prompt << std::flush;
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(h, &mode);
    SetConsoleMode(h, mode & ~ENABLE_ECHO_INPUT);
    std::getline(std::cin, pwd);
    SetConsoleMode(h, mode);
#else
    termios old{};
    tcgetattr(STDIN_FILENO, &old);
    termios noecho = old;
    noecho.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &noecho);
    std::getline(std::cin, pwd);
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
#endif
    std::cout << '\n';
    return pwd;
}

bool confirm(const std::string& question) {
    std::string answer;
    if (!readLine(question + " [да/нет]: ", answer)) return false;
    answer = utf8ToLower(trim(answer));
    return answer == "да" || answer == "д" || answer == "yes" || answer == "y";
}

} // namespace sk::console

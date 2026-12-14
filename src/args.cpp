#include "stockkeeper/args.h"

#include "stockkeeper/util.h"

#include <algorithm>

namespace sk {

Args Args::parse(const std::vector<std::string>& tokens, const std::set<std::string>& flagNames) {
    Args a;
    bool onlyPositional = false;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const std::string& t = tokens[i];
        if (onlyPositional) {
            a.positional_.push_back(t);
        } else if (t == "--") {
            onlyPositional = true;
        } else if (t == "-h") {
            a.flags_.insert("help");
        } else if (t.size() > 2 && t.compare(0, 2, "--") == 0) {
            std::string name = t.substr(2);
            std::string value;
            bool hasValue = false;
            if (auto eq = name.find('='); eq != std::string::npos) {
                value = name.substr(eq + 1);
                name = name.substr(0, eq);
                hasValue = true;
            }
            if (flagNames.count(name)) {
                if (hasValue) throw UserError("Опция --" + name + " не принимает значения");
                a.flags_.insert(name);
                continue;
            }
            if (!hasValue) {
                if (i + 1 >= tokens.size()) throw UserError("Для опции --" + name + " не указано значение");
                value = tokens[++i];
            }
            a.options_[name].push_back(value);
        } else {
            a.positional_.push_back(t);
        }
    }
    return a;
}

std::vector<std::string> Args::tokenize(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool inToken = false;
    char quote = 0;
    for (char c : line) {
        if (quote) {
            if (c == quote) quote = 0;
            else cur += c;
        } else if (c == '"' || c == '\'') {
            quote = c;
            inToken = true;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (inToken) {
                out.push_back(cur);
                cur.clear();
                inToken = false;
            }
        } else {
            cur += c;
            inToken = true;
        }
    }
    if (quote) throw UserError("Не закрыта кавычка");
    if (inToken) out.push_back(cur);
    return out;
}

std::optional<std::string> Args::pos(std::size_t i) const {
    if (i < positional_.size()) return positional_[i];
    return std::nullopt;
}

std::string Args::requirePos(std::size_t i, const std::string& what) const {
    if (i < positional_.size()) return positional_[i];
    throw UserError("Не указан аргумент: " + what);
}

std::optional<std::string> Args::get(const std::string& name) const {
    auto it = options_.find(name);
    if (it == options_.end() || it->second.empty()) return std::nullopt;
    return it->second.back();
}

std::string Args::get(const std::string& name, const std::string& def) const {
    auto v = get(name);
    return v ? *v : def;
}

std::string Args::require(const std::string& name, const std::string& what) const {
    auto v = get(name);
    if (!v || trim(*v).empty()) throw UserError("Не указана опция --" + name + " (" + what + ")");
    return *v;
}

std::vector<std::string> Args::getAll(const std::string& name) const {
    auto it = options_.find(name);
    return it == options_.end() ? std::vector<std::string>{} : it->second;
}

Args Args::shifted(std::size_t n) const {
    Args a = *this;
    a.positional_.erase(a.positional_.begin(),
                        a.positional_.begin() + static_cast<std::ptrdiff_t>(std::min(n, a.positional_.size())));
    return a;
}

void Args::allowOnly(const std::set<std::string>& names) const {
    for (const auto& [name, _] : options_) {
        if (!names.count(name)) throw UserError("Неизвестная опция --" + name + " (см. --help)");
    }
    for (const auto& name : flags_) {
        if (name != "help" && !names.count(name)) throw UserError("Неизвестная опция --" + name + " (см. --help)");
    }
}

} // namespace sk

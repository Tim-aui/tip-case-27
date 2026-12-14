#include "stockkeeper/cli_controller.h"

#include "stockkeeper/console.h"
#include "stockkeeper/csv.h"
#include "stockkeeper/csv_importer.h"
#include "stockkeeper/util.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace sk {

namespace {

const std::set<std::string> kFlags = {"all", "below-min", "yes", "help"};

std::string firstDayOfMonth() { return today().substr(0, 8) + "01"; }

std::optional<double> optQty(const Args& a, const std::string& name) {
    if (auto v = a.get(name)) return parseQuantity(*v);
    return std::nullopt;
}

Money parseMoney(const std::string& text) {
    try {
        return Money::parse(text);
    } catch (const std::invalid_argument& e) {
        throw UserError(std::string("Неверная цена: ") + e.what());
    }
}

std::string plural(std::size_t n, const char* one, const char* few, const char* many) {
    std::size_t m100 = n % 100, m10 = n % 10;
    if (m100 >= 11 && m100 <= 14) return std::to_string(n) + " " + many;
    if (m10 == 1) return std::to_string(n) + " " + one;
    if (m10 >= 2 && m10 <= 4) return std::to_string(n) + " " + few;
    return std::to_string(n) + " " + many;
}

} // namespace

CliController::CliController(std::ostream& out, std::ostream& err) : out_(out), err_(err) {
    if (const char* env = std::getenv("STOCKKEEPER_DB")) dbPath_ = env;
    if (dbPath_.empty()) dbPath_ = "stockkeeper.db";
    registerCommands();
}

CliController::~CliController() = default;

// ================================================================ команды

void CliController::registerCommands() {
    using C = CliController;
    commands_ = {
        {"help", "help [команда]", "справка по командам", "", {}, &C::cmdHelp, false},
        {"version", "version", "версия программы", "", {}, &C::cmdVersion, false},
        {"init", "init [--admin ЛОГИН]", "создать базу данных и первого администратора",
         "Создаёт файл базы (по умолчанию stockkeeper.db) и учётную запись администратора.\n"
         "Пароль запрашивается с клавиатуры (или читается из стандартного ввода).",
         {"admin"}, &C::cmdInit, false},
        {"login", "login ЛОГИН", "вход в систему (FR-1)",
         "Пароль вводится без отображения на экране. Сессия действует 12 часов.\n"
         "После 5 неудачных попыток вход блокируется на 5 минут (FR-3).",
         {}, &C::cmdLogin, false},
        {"logout", "logout", "выход из системы", "", {}, &C::cmdLogout, false},
        {"whoami", "whoami", "текущий пользователь и его права", "", {}, &C::cmdWhoami, true},
        {"passwd", "passwd", "сменить собственный пароль", "", {}, &C::cmdPasswd, true},
        {"shell", "shell", "интерактивный режим",
         "Команды вводятся без префикса stockkeeper. exit или quit — выход.", {}, &C::cmdShell, false},

        {"user add", "user add ЛОГИН --role storekeeper|manager|admin", "создать пользователя (FR-4)", "",
         {"role"}, &C::cmdUserAdd},
        {"user list", "user list", "список пользователей", "", {}, &C::cmdUserList},
        {"user block", "user block ЛОГИН", "заблокировать пользователя", "", {}, &C::cmdUserBlock},
        {"user unblock", "user unblock ЛОГИН", "разблокировать пользователя", "", {}, &C::cmdUserUnblock},
        {"user reset-password", "user reset-password ЛОГИН", "сбросить пароль пользователя", "", {},
         &C::cmdUserReset},

        {"category add", "category add НАЗВАНИЕ", "добавить категорию (FR-7)", "", {}, &C::cmdCategoryAdd},
        {"category list", "category list", "список категорий", "", {}, &C::cmdCategoryList},
        {"category remove", "category remove НАЗВАНИЕ", "удалить неиспользуемую категорию", "", {},
         &C::cmdCategoryRemove},

        {"supplier add", "supplier add НАИМЕНОВАНИЕ [--inn ИНН] [--contacts ТЕКСТ] [--lead-days N]",
         "добавить поставщика (FR-8)", "", {"inn", "contacts", "lead-days"}, &C::cmdSupplierAdd},
        {"supplier edit",
         "supplier edit НАИМЕНОВАНИЕ [--name НОВОЕ] [--inn ИНН] [--contacts ТЕКСТ] [--lead-days N]",
         "изменить поставщика", "", {"name", "inn", "contacts", "lead-days"}, &C::cmdSupplierEdit},
        {"supplier list", "supplier list [--search ТЕКСТ]", "список поставщиков", "", {"search"},
         &C::cmdSupplierList},
        {"supplier remove", "supplier remove НАИМЕНОВАНИЕ", "удалить неиспользуемого поставщика", "", {},
         &C::cmdSupplierRemove},

        {"product add",
         "product add АРТИКУЛ --name НАИМЕНОВАНИЕ [--unit ЕД] [--price ЦЕНА] [--category КАТ]\n"
         "            [--location МЕСТО] [--min МИН_ОСТАТОК] [--reorder ДОЗАКАЗ] [--supplier ПОСТАВЩИК]",
         "добавить товар (FR-5)", "Категория создаётся автоматически, если её ещё нет.",
         {"name", "unit", "price", "category", "location", "min", "reorder", "supplier"}, &C::cmdProductAdd},
        {"product edit", "product edit АРТИКУЛ [--new-sku АРТ] [--name ...] [--unit ...] [--price ...] [...]",
         "изменить товар", "Опции те же, что у product add. Пустое значение --supplier \"\" снимает поставщика.",
         {"new-sku", "name", "unit", "price", "category", "location", "min", "reorder", "supplier"},
         &C::cmdProductEdit},
        {"product show", "product show АРТИКУЛ", "карточка товара", "", {}, &C::cmdProductShow},
        {"product list", "product list [--category КАТ] [--supplier ПОСТ] [--all]",
         "список товаров (--all — вместе с архивными)", "", {"category", "supplier", "all"}, &C::cmdProductList},
        {"product archive", "product archive АРТИКУЛ", "перенести товар в архив (FR-6)", "", {},
         &C::cmdProductArchive},
        {"product restore", "product restore АРТИКУЛ", "вернуть товар из архива", "", {}, &C::cmdProductRestore},
        {"product remove", "product remove АРТИКУЛ", "удалить товар без движений (FR-6)", "", {},
         &C::cmdProductRemove},
        {"find", "find ТЕКСТ", "поиск товара по артикулу или части названия (FR-9)",
         "Поиск без учёта регистра, в том числе для кириллицы.", {}, &C::cmdFind},

        {"stock", "stock [--search ТЕКСТ] [--category КАТ] [--supplier ПОСТ] [--below-min] [--out ФАЙЛ.csv]",
         "текущие остатки (FR-16)", "", {"search", "category", "supplier", "below-min", "out"}, &C::cmdStock},
        {"history", "history АРТИКУЛ [--from ДАТА] [--to ДАТА]", "история движений товара (FR-17)", "",
         {"from", "to"}, &C::cmdHistory},
        {"receive",
         "receive --supplier ПОСТАВЩИК --sku АРТ --qty КОЛ [--price ЦЕНА] [--sku ... --qty ...]\n"
         "        [--file СТРОКИ.csv] [--doc НОМЕР] [--ext НОМЕР_ПОСТАВЩИКА] [--date ДАТА] [--order ЗП-NNNN]",
         "оформить и провести приход (FR-10, FR-23)",
         "Строки задаются парами --sku/--qty (можно несколько) или файлом CSV: артикул;количество;цена.\n"
         "--order — приход на основании утверждённого заказа поставщику (строки переносятся из заказа).",
         {"supplier", "sku", "qty", "price", "file", "doc", "ext", "date", "order", "comment"}, &C::cmdReceive},
        {"issue",
         "issue --to ПОЛУЧАТЕЛЬ --sku АРТ --qty КОЛ [--sku ... --qty ...] [--file СТРОКИ.csv]\n"
         "      [--doc НОМЕР] [--date ДАТА]",
         "оформить и провести расход с контролем остатка (FR-11, FR-13)",
         "Если по любой строке товара не хватает, документ не проводится и выводится доступное количество.\n"
         "После проведения проверяются минимальные остатки и при необходимости создаётся черновик заказа (FR-20).",
         {"to", "sku", "qty", "price", "file", "doc", "date", "comment"}, &C::cmdIssue},
        {"doc list", "doc list [--type receipt|issue|inventory|order] [--status ...] [--from] [--to] [--limit N]",
         "список документов", "", {"type", "status", "from", "to", "limit"}, &C::cmdDocList},
        {"doc show", "doc show НОМЕР", "документ с табличной частью", "", {}, &C::cmdDocShow},
        {"doc storno", "doc storno НОМЕР", "сторнировать проведённый документ (FR-14)",
         "Создаётся и проводится обратный документ со ссылкой на исходный; исходный получает статус «Отменён».",
         {}, &C::cmdDocStorno},
        {"doc cancel", "doc cancel НОМЕР", "отменить черновик", "", {}, &C::cmdDocCancel},

        {"inventory start", "inventory start [--category КАТ] [--out ОПИСЬ.csv]",
         "начать инвентаризацию и выгрузить опись (FR-18)",
         "Создаёт черновик описи с учётными остатками и сохраняет её в CSV для печати и заполнения.", {"category", "out"},
         &C::cmdInventoryStart},
        {"inventory set", "inventory set НОМЕР --sku АРТ --qty ФАКТ [--sku ... --qty ...]",
         "ввести фактическое количество", "", {"sku", "qty"}, &C::cmdInventorySet},
        {"inventory load", "inventory load НОМЕР ФАЙЛ.csv", "загрузить заполненную опись (FR-19)", "", {},
         &C::cmdInventoryLoad},
        {"inventory diff", "inventory diff НОМЕР [--out ФАЙЛ.csv]", "ведомость расхождений", "", {"out"},
         &C::cmdInventoryDiff},
        {"inventory post", "inventory post НОМЕР", "провести инвентаризацию: остатки = факт",
         "Позиции без введённого факта остаются без изменений.", {}, &C::cmdInventoryPost},

        {"reorder check", "reorder check", "проверить минимальные остатки и сформировать заказы (FR-20, FR-21)", "",
         {}, &C::cmdReorderCheck},
        {"order new", "order new --supplier ПОСТАВЩИК", "черновик заказа поставщику", "", {"supplier"},
         &C::cmdOrderNew},
        {"order list", "order list [--status draft|posted|closed|cancelled]", "список заказов", "", {"status"},
         &C::cmdOrderList},
        {"order show", "order show НОМЕР", "заказ с позициями", "", {}, &C::cmdOrderShow},
        {"order set", "order set НОМЕР --sku АРТ --qty КОЛ [...]", "изменить количество в заказе (0 — удалить)",
         "", {"sku", "qty"}, &C::cmdOrderSet},
        {"order approve", "order approve НОМЕР", "утвердить заказ (FR-22)", "", {}, &C::cmdOrderApprove},
        {"order export", "order export НОМЕР [--out ФАЙЛ.csv]", "выгрузить заказ в CSV для отправки (FR-22)",
         "Файл в UTF-8 с BOM и разделителем «;» открывается в Excel без потери кириллицы.", {"out"},
         &C::cmdOrderExport},
        {"order close", "order close НОМЕР", "закрыть утверждённый или отменить черновой заказ", "", {},
         &C::cmdOrderClose},

        {"report stock", "report stock [--date ДАТА] [--category КАТ] [--out ФАЙЛ.csv]",
         "остатки на дату с итогами по категориям (FR-24)", "", {"date", "category", "out"}, &C::cmdReportStock},
        {"report movement", "report movement [--from ДАТА] [--to ДАТА] [--out ФАЙЛ.csv]",
         "движение за период (FR-25)", "По умолчанию — с начала текущего месяца по сегодня.", {"from", "to", "out"},
         &C::cmdReportMovement},
        {"report abc", "report abc [--from ДАТА] [--to ДАТА] [--a 80] [--b 95] [--out ФАЙЛ.csv]",
         "ABC-анализ по сумме расхода (FR-26)", "", {"from", "to", "a", "b", "out"}, &C::cmdReportAbc},
        {"import", "import products|suppliers|stock ФАЙЛ.csv", "импорт из CSV (FR-28)",
         "products:  артикул;наименование;ед;цена;категория;место;мин;дозаказ;поставщик\n"
         "suppliers: наименование;инн;контакты;срок_поставки\n"
         "stock:     артикул;количество;цена — начальные остатки (проводится приходная накладная)\n"
         "Первая строка может быть заголовком. Кодировки UTF-8 и Windows-1251, разделители «;» и «,».\n"
         "При ошибке в любой строке файл не загружается, выводятся номера строк и причины.",
         {}, &C::cmdImport},
        {"export products", "export products ФАЙЛ.csv", "выгрузить справочник товаров в CSV", "", {},
         &C::cmdExportProducts},

        {"audit", "audit [--limit N] [--user ЛОГИН] [--action ДЕЙСТВИЕ]", "журнал аудита (FR-31)", "",
         {"limit", "user", "action"}, &C::cmdAudit},
        {"backup", "backup [--dir КАТАЛОГ]", "резервная копия базы (FR-29)", "Имя файла содержит дату и время.",
         {"dir"}, &C::cmdBackup},
        {"restore", "restore ФАЙЛ [--yes]", "восстановить базу из копии (FR-30)",
         "Перед восстановлением текущая база автоматически копируется в каталог backups.", {"yes"},
         &C::cmdRestore},
        {"check", "check", "проверить инвариант «остаток = сумма движений» (NFR-4)", "", {}, &C::cmdCheck},
    };
}

const CliController::Command* CliController::findCommand(const std::vector<std::string>& pos,
                                                         std::size_t& consumed) const {
    for (std::size_t n = std::min<std::size_t>(2, pos.size()); n >= 1; --n) {
        std::string name = pos[0];
        for (std::size_t i = 1; i < n; ++i) name += " " + pos[i];
        for (const auto& c : commands_) {
            if (c.name == name) {
                consumed = n;
                return &c;
            }
        }
    }
    return nullptr;
}

int CliController::run(int argc, char** argv) {
    std::vector<std::string> tokens;
    for (int i = 1; i < argc; ++i) {
        std::string t = argv[i];
        if (t == "--db" && i + 1 < argc) {
            dbPath_ = argv[++i];
        } else if (t.rfind("--db=", 0) == 0) {
            dbPath_ = t.substr(5);
        } else {
            tokens.push_back(t);
        }
    }
    if (tokens.empty()) {
        printHelp("");
        return 0;
    }
    return execute(tokens);
}

int CliController::execute(const std::vector<std::string>& tokens) {
    try {
        Args args = Args::parse(tokens, kFlags);
        std::vector<std::string> pos;
        for (std::size_t i = 0; i < args.posCount(); ++i) pos.push_back(*args.pos(i));
        if (pos.empty()) {
            if (args.flag("help")) {
                printHelp("");
                return 0;
            }
            throw UserError("Не указана команда. Список команд: stockkeeper help");
        }
        std::size_t consumed = 0;
        const Command* cmd = findCommand(pos, consumed);
        if (!cmd) {
            // Группа без подкоманды (например, «product») — показать её команды.
            bool group = false;
            for (const auto& c : commands_) {
                if (c.name.rfind(pos[0] + " ", 0) == 0) group = true;
            }
            if (group) {
                printHelp(pos[0]);
                return args.flag("help") ? 0 : 1;
            }
            throw UserError("Неизвестная команда «" + pos[0] + "». Список команд: stockkeeper help");
        }
        if (args.flag("help")) {
            printCommandHelp(*cmd);
            return 0;
        }
        args.allowOnly(cmd->options);
        if (cmd->needsLogin) session();
        (this->*(cmd->handler))(args.shifted(consumed));
        return 0;
    } catch (const AccessDenied& e) {
        err_ << e.what() << '\n';
        if (session_) app().audit.write(&session_->user, "access_denied", e.what());
        return 2;
    } catch (const UserError& e) {
        err_ << "Ошибка: " << e.what() << '\n';
        return 1;
    } catch (const DbError& e) {
        err_ << e.what() << '\n';
        return 3;
    } catch (const std::exception& e) {
        err_ << "Внутренняя ошибка: " << e.what() << '\n';
        return 3;
    }
}

Application& CliController::app() {
    if (!app_) app_ = std::make_unique<Application>(dbPath_);
    return *app_;
}

Session& CliController::session() {
    if (session_) {
        // Проверяем, что сессия не отозвана (блокировка, сброс пароля).
        if (auto s = app().auth.resume(session_->token)) {
            session_ = s;
            return *session_;
        }
        session_.reset();
    }
    std::ifstream in(app().sessionFile());
    std::string token;
    if (in) std::getline(in, token);
    if (auto s = app().auth.resume(trim(token))) {
        session_ = s;
        return *session_;
    }
    if (app().auth.needsBootstrap()) throw UserError("База данных пуста. Выполните: stockkeeper init");
    throw UserError("Требуется вход в систему: stockkeeper login ЛОГИН");
}

void CliController::requirePerm(Permission p) { app().auth.require(session(), p); }

// =================================================================== справка

void CliController::printHelp(const std::string& topic) {
    if (!topic.empty()) {
        for (const auto& c : commands_) {
            if (c.name == topic) {
                printCommandHelp(c);
                return;
            }
        }
    }
    out_ << "StockKeeper " << kVersion << " — система управления складом\n\n"
         << "Использование: stockkeeper [--db ФАЙЛ.db] КОМАНДА [аргументы]\n\n";
    struct Group {
        const char* title;
        std::vector<std::string> prefixes;
    };
    const std::vector<Group> groups = {
        {"Общие", {"help", "version", "init", "login", "logout", "whoami", "passwd", "shell"}},
        {"Справочники", {"category", "supplier", "product", "find"}},
        {"Остатки и документы", {"stock", "history", "receive", "issue", "doc"}},
        {"Инвентаризация", {"inventory"}},
        {"Закупки", {"reorder", "order"}},
        {"Отчёты, импорт и экспорт", {"report", "import", "export"}},
        {"Администрирование", {"user", "audit", "backup", "restore", "check"}},
    };
    for (const auto& g : groups) {
        bool printedTitle = false;
        for (const auto& c : commands_) {
            std::string first = c.name.substr(0, c.name.find(' '));
            bool match = false;
            for (const auto& p : g.prefixes) match = match || first == p;
            if (!match || (!topic.empty() && first != topic)) continue;
            if (!printedTitle) {
                out_ << g.title << ":\n";
                printedTitle = true;
            }
            std::string pad(c.name.size() < 22 ? 22 - c.name.size() : 1, ' ');
            out_ << "  " << c.name << pad << c.summary << '\n';
        }
        if (printedTitle) out_ << '\n';
    }
    out_ << "Подробнее о команде: stockkeeper help КОМАНДА или stockkeeper КОМАНДА --help\n"
         << "База данных: --db ФАЙЛ или переменная STOCKKEEPER_DB (по умолчанию stockkeeper.db)\n";
}

void CliController::printCommandHelp(const Command& c) {
    out_ << "stockkeeper " << c.usage << "\n\n  " << c.summary << '\n';
    if (!c.details.empty()) out_ << '\n' << c.details << '\n';
}

void CliController::cmdHelp(const Args& a) {
    std::string topic;
    for (std::size_t i = 0; i < a.posCount(); ++i) topic += (i ? " " : "") + *a.pos(i);
    printHelp(topic);
}

void CliController::cmdVersion(const Args&) {
    out_ << "StockKeeper " << kVersion << " (C++17, SQLite)\n";
}

// =========================================================== вход и выход

void CliController::cmdInit(const Args& a) {
    if (!app().auth.needsBootstrap()) {
        out_ << "База данных «" << dbPath_ << "» уже инициализирована.\n";
        return;
    }
    std::string login = a.get("admin", "admin");
    std::string pwd = console::readPassword("Пароль администратора " + login + ": ");
    if (console::isInteractive()) {
        if (console::readPassword("Повторите пароль: ") != pwd) throw UserError("Пароли не совпадают");
    }
    app().auth.bootstrapAdmin(login, pwd);
    out_ << "Создана база данных «" << dbPath_ << "» и администратор «" << login << "».\n"
         << "Войдите: stockkeeper login " << login << '\n';
}

void CliController::cmdLogin(const Args& a) {
    std::string login = a.requirePos(0, "логин");
    std::string pwd = console::readPassword("Пароль: ");
    Session s = app().auth.login(login, pwd);
    {
        std::ofstream f(app().sessionFile(), std::ios::trunc);
        if (!f) throw UserError("Не удалось сохранить сессию в «" + app().sessionFile() + "»");
        f << s.token << '\n';
    }
    fs::permissions(app().sessionFile(), fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace);
    session_ = s;
    out_ << "Вход выполнен: " << s.user.login << " (" << roleTitle(s.user.role) << ")\n";
}

void CliController::cmdLogout(const Args&) {
    std::ifstream in(app().sessionFile());
    std::string token;
    if (in) std::getline(in, token);
    in.close();
    if (session_) token = session_->token;
    app().auth.logout(trim(token));
    std::error_code ec;
    fs::remove(app().sessionFile(), ec);
    session_.reset();
    out_ << "Выход выполнен.\n";
}

void CliController::cmdWhoami(const Args&) {
    const User& u = session().user;
    out_ << "Пользователь: " << u.login << "\nРоль: " << roleTitle(u.role) << "\nПрава:";
    struct P {
        Permission p;
        const char* title;
    };
    for (const auto& p : {P{Permission::ViewStock, "поиск и просмотр остатков"},
                          P{Permission::StockOperations, "приход, расход, инвентаризация"},
                          P{Permission::ManageCatalog, "справочники, импорт"},
                          P{Permission::ManageOrders, "заказы поставщикам"},
                          P{Permission::ViewReports, "отчёты"},
                          P{Permission::Administer, "пользователи, аудит, резервные копии"}}) {
        if (u.can(p.p)) out_ << "\n  • " << p.title;
    }
    out_ << '\n';
}

void CliController::cmdPasswd(const Args&) {
    std::string oldPwd = console::readPassword("Текущий пароль: ");
    std::string newPwd = console::readPassword("Новый пароль: ");
    if (console::isInteractive() && console::readPassword("Повторите новый пароль: ") != newPwd) {
        throw UserError("Пароли не совпадают");
    }
    app().auth.changeOwnPassword(session(), oldPwd, newPwd);
    out_ << "Пароль изменён.\n";
}

void CliController::cmdShell(const Args&) {
    if (interactive_) throw UserError("Интерактивный режим уже запущен");
    interactive_ = true;
    out_ << "StockKeeper " << kVersion << " — интерактивный режим. help — список команд, exit — выход.\n";
    std::string line;
    for (;;) {
        std::string who = session_ ? session_->user.login : "";
        if (!console::readLine("stockkeeper" + (who.empty() ? "" : "(" + who + ")") + "> ", line)) break;
        std::vector<std::string> tokens;
        try {
            tokens = Args::tokenize(line);
        } catch (const UserError& e) {
            err_ << "Ошибка: " << e.what() << '\n';
            continue;
        }
        if (tokens.empty()) continue;
        if (tokens[0] == "exit" || tokens[0] == "quit" || tokens[0] == "выход") break;
        if (tokens[0] == "shell") continue;
        execute(tokens);
        out_.flush();
    }
    interactive_ = false;
}

// ============================================================ пользователи

void CliController::cmdUserAdd(const Args& a) {
    requirePerm(Permission::Administer);
    std::string login = a.requirePos(0, "логин");
    Role role = roleFromString(a.require("role", "роль"));
    std::string pwd = console::readPassword("Пароль для " + login + ": ");
    app().auth.createUser(session(), login, pwd, role);
    out_ << "Создан пользователь «" << login << "» (" << roleTitle(role) << ").\n";
}

void CliController::cmdUserList(const Args&) {
    requirePerm(Permission::Administer);
    Table t({"Логин", "Роль", "Состояние"});
    for (const auto& u : app().users.findAll({})) {
        std::string state = u.active ? "активен" : "заблокирован";
        if (!u.lockedUntil.empty() && u.lockedUntil > nowTimestamp()) state += ", вход закрыт до " + u.lockedUntil;
        t.addRow({u.login, roleTitle(u.role), state});
    }
    t.print(out_);
}

void CliController::cmdUserBlock(const Args& a) {
    std::string login = a.requirePos(0, "логин");
    app().auth.setActive(session(), login, false);
    out_ << "Пользователь «" << login << "» заблокирован.\n";
}

void CliController::cmdUserUnblock(const Args& a) {
    std::string login = a.requirePos(0, "логин");
    app().auth.setActive(session(), login, true);
    out_ << "Пользователь «" << login << "» разблокирован.\n";
}

void CliController::cmdUserReset(const Args& a) {
    requirePerm(Permission::Administer);
    std::string login = a.requirePos(0, "логин");
    std::string pwd = console::readPassword("Новый пароль для " + login + ": ");
    app().auth.resetPassword(session(), login, pwd);
    out_ << "Пароль пользователя «" << login << "» изменён.\n";
}

// ============================================================ справочники

void CliController::cmdCategoryAdd(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Category c{0, trim(a.requirePos(0, "название категории"))};
    app().categories.save(c);
    app().audit.write(&session().user, "category_add", c.name);
    out_ << "Добавлена категория «" << c.name << "».\n";
}

void CliController::cmdCategoryList(const Args&) {
    Table t({"Категория", "Товаров"});
    t.setNumeric({1});
    for (const auto& c : app().categories.findAll({})) {
        Filter f;
        f.categoryId = c.id;
        t.addRow({c.name, std::to_string(app().products.findAll(f).size())});
    }
    t.print(out_);
}

void CliController::cmdCategoryRemove(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    std::string name = a.requirePos(0, "название категории");
    auto c = app().categories.findByName(name);
    if (!c) throw UserError("Категория «" + name + "» не найдена");
    app().categories.remove(c->id);
    app().audit.write(&session().user, "category_remove", c->name);
    out_ << "Категория «" << c->name << "» удалена.\n";
}

void CliController::cmdSupplierAdd(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Supplier s;
    s.name = a.requirePos(0, "наименование поставщика");
    s.inn = a.get("inn", "");
    s.contacts = a.get("contacts", "");
    if (auto d = a.get("lead-days")) s.leadTimeDays = parseInt(*d);
    app().suppliers.save(s);
    app().audit.write(&session().user, "supplier_add", s.name);
    out_ << "Добавлен поставщик «" << s.name << "».\n";
}

void CliController::cmdSupplierEdit(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Supplier s = app().suppliers.require(a.requirePos(0, "наименование поставщика"));
    if (auto v = a.get("name")) s.name = *v;
    if (auto v = a.get("inn")) s.inn = *v;
    if (auto v = a.get("contacts")) s.contacts = *v;
    if (auto v = a.get("lead-days")) s.leadTimeDays = parseInt(*v);
    app().suppliers.save(s);
    app().audit.write(&session().user, "supplier_edit", s.name);
    out_ << "Поставщик «" << s.name << "» изменён.\n";
}

void CliController::cmdSupplierList(const Args& a) {
    Filter f;
    f.text = a.get("search", "");
    Table t({"Поставщик", "ИНН", "Контакты", "Срок, дн."});
    t.setNumeric({3});
    for (const auto& s : app().suppliers.findAll(f)) {
        t.addRow({s.name, s.inn, s.contacts, std::to_string(s.leadTimeDays)});
    }
    t.print(out_);
}

void CliController::cmdSupplierRemove(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Supplier s = app().suppliers.require(a.requirePos(0, "наименование поставщика"));
    app().suppliers.remove(s.id);
    app().audit.write(&session().user, "supplier_remove", s.name);
    out_ << "Поставщик «" << s.name << "» удалён.\n";
}

void CliController::applyProductOptions(Product& p, const Args& a) {
    if (auto v = a.get("name")) p.name = *v;
    if (auto v = a.get("unit")) p.unit = *v;
    if (auto v = a.get("price")) p.price = parseMoney(*v);
    if (auto v = a.get("location")) p.location = *v;
    if (auto v = optQty(a, "min")) p.minStock = *v;
    if (auto v = optQty(a, "reorder")) p.reorderQty = *v;
    if (auto v = a.get("category")) {
        if (trim(*v).empty()) p.categoryId.reset();
        else p.categoryId = app().categories.obtain(*v).id;
    }
    if (auto v = a.get("supplier")) {
        if (trim(*v).empty()) p.supplierId.reset();
        else p.supplierId = app().suppliers.require(*v).id;
    }
}

void CliController::cmdProductAdd(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Product p;
    p.sku = a.requirePos(0, "артикул");
    a.require("name", "наименование");
    Transaction tx(app().db);
    applyProductOptions(p, a);
    app().products.save(p);
    app().audit.write(&session().user, "product_add", p.sku + " «" + p.name + "»");
    tx.commit();
    out_ << "Добавлен товар " << p.sku << " «" << p.name << "».\n";
}

void CliController::cmdProductEdit(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Product p = app().products.require(a.requirePos(0, "артикул"));
    std::string oldSku = p.sku;
    Transaction tx(app().db);
    applyProductOptions(p, a);
    if (auto v = a.get("new-sku")) p.sku = *v;
    app().products.save(p);
    app().audit.write(&session().user, "product_edit", oldSku + (oldSku != p.sku ? " → " + p.sku : ""));
    tx.commit();
    out_ << "Товар " << p.sku << " изменён.\n";
}

std::string CliController::supplierName(std::optional<int> id) {
    if (!id) return "";
    auto s = app().suppliers.findById(*id);
    return s ? s->name : "";
}

void CliController::cmdProductShow(const Args& a) {
    Product p = app().products.require(a.requirePos(0, "артикул"));
    std::string cat;
    if (p.categoryId) {
        if (auto c = app().categories.findById(*p.categoryId)) cat = c->name;
    }
    double q = app().stock.quantityOf(p);
    out_ << "Артикул:          " << p.sku << (p.archived ? "  [в архиве]" : "") << '\n'
         << "Наименование:     " << p.name << '\n'
         << "Категория:        " << cat << '\n'
         << "Единица:          " << p.unit << '\n'
         << "Цена:             " << p.price.toString() << '\n'
         << "Место хранения:   " << p.location << '\n'
         << "Остаток:          " << formatQty(q) << (p.needsReorder(q) ? "  (ниже минимума)" : "") << '\n'
         << "Мин. остаток:     " << formatQty(p.minStock) << '\n'
         << "Дозаказ:          " << formatQty(p.reorderQty) << '\n'
         << "Поставщик:        " << supplierName(p.supplierId) << '\n';
}

void CliController::cmdProductList(const Args& a) {
    Filter f;
    f.includeArchived = a.flag("all");
    if (auto v = a.get("category")) {
        auto c = app().categories.findByName(*v);
        if (!c) throw UserError("Категория «" + *v + "» не найдена");
        f.categoryId = c->id;
    }
    if (auto v = a.get("supplier")) f.supplierId = app().suppliers.require(*v).id;
    Table t({"Артикул", "Наименование", "Ед.", "Цена", "Мин.", "Дозаказ", "Место", "Поставщик"});
    t.setNumeric({3, 4, 5});
    for (const auto& p : app().products.findAll(f)) {
        t.addRow({p.sku + (p.archived ? " (арх.)" : ""), p.name, p.unit, p.price.toString(), formatQty(p.minStock),
                  formatQty(p.reorderQty), p.location, supplierName(p.supplierId)});
    }
    t.print(out_);
    out_ << "Всего: " << t.size() << '\n';
}

void CliController::cmdProductArchive(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Product p = app().products.require(a.requirePos(0, "артикул"));
    p.archived = true;
    app().products.save(p);
    app().audit.write(&session().user, "product_archive", p.sku);
    out_ << "Товар " << p.sku << " перенесён в архив.\n";
}

void CliController::cmdProductRestore(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Product p = app().products.require(a.requirePos(0, "артикул"));
    p.archived = false;
    app().products.save(p);
    app().audit.write(&session().user, "product_restore", p.sku);
    out_ << "Товар " << p.sku << " возвращён из архива.\n";
}

void CliController::cmdProductRemove(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    Product p = app().products.require(a.requirePos(0, "артикул"));
    app().products.remove(p.id);
    app().audit.write(&session().user, "product_remove", p.sku);
    out_ << "Товар " << p.sku << " удалён.\n";
}

void CliController::cmdFind(const Args& a) {
    requirePerm(Permission::ViewStock);
    std::string query;
    for (std::size_t i = 0; i < a.posCount(); ++i) query += (i ? " " : "") + *a.pos(i);
    if (trim(query).empty()) throw UserError("Не указан текст для поиска");
    std::vector<StockRow> rows;
    // Точное совпадение артикула — первым (FR-9).
    if (auto exact = app().products.findBySku(query)) rows.push_back({*exact, app().stock.quantityOf(*exact)});
    StockFilter f;
    f.text = query;
    for (auto& r : app().stock.list(f)) {
        if (rows.empty() || r.product.id != rows.front().product.id) rows.push_back(std::move(r));
    }
    if (rows.empty()) {
        out_ << "Ничего не найдено по запросу «" << query << "».\n";
        return;
    }
    Table t({"SKU", "Наименование", "Ед.", "Остаток", "Мин.", "Место"});
    t.setNumeric({3, 4});
    for (const auto& r : rows) {
        t.addRow({r.product.sku, r.product.name, r.product.unit, formatQty(r.quantity), formatQty(r.product.minStock),
                  r.product.location});
    }
    t.print(out_);
}

// ======================================================= остатки, документы

void CliController::printTable(const Table& t, const Args& a) {
    t.print(out_);
    if (auto path = a.get("out")) {
        t.saveCsv(*path);
        out_ << "Сохранено в файл «" << *path << "».\n";
    }
}

void CliController::cmdStock(const Args& a) {
    requirePerm(Permission::ViewStock);
    StockFilter f;
    f.text = a.get("search", "");
    f.belowMinimum = a.flag("below-min");
    if (auto v = a.get("category")) {
        auto c = app().categories.findByName(*v);
        if (!c) throw UserError("Категория «" + *v + "» не найдена");
        f.categoryId = c->id;
    }
    if (auto v = a.get("supplier")) f.supplierId = app().suppliers.require(*v).id;
    Table t({"SKU", "Наименование", "Ед.", "Остаток", "Мин.", "Место", "Состояние"});
    t.setNumeric({3, 4});
    std::size_t below = 0;
    for (const auto& r : app().stock.list(f)) {
        bool low = r.product.needsReorder(r.quantity);
        below += low ? 1 : 0;
        t.addRow({r.product.sku, r.product.name, r.product.unit, formatQty(r.quantity), formatQty(r.product.minStock),
                  r.product.location, low ? "ниже минимума" : ""});
    }
    printTable(t, a);
    out_ << "Позиций: " << t.size() << ", ниже минимума: " << below << '\n';
}

void CliController::cmdHistory(const Args& a) {
    requirePerm(Permission::ViewStock);
    Product p = app().products.require(a.requirePos(0, "артикул"));
    std::string from = a.get("from", "");
    std::string to = a.get("to", "");
    if (!from.empty()) requireDate(from);
    if (!to.empty()) requireDate(to);
    out_ << "История движений " << p.sku << " «" << p.name << "»\n";
    Table t({"Дата", "Документ", "Тип", "Изменение", "Остаток", "Пользователь"});
    t.setNumeric({3, 4});
    for (const auto& m : app().stock.history(p.id, from, to)) {
        t.addRow({m.date, m.docNumber, docTypeTitle(m.docType), (m.delta > 0 ? "+" : "") + formatQty(m.delta),
                  formatQty(m.balance), m.login});
    }
    t.print(out_);
}

void CliController::fillLines(Document& doc, const Args& a, bool usePriceFromProduct) {
    auto skus = a.getAll("sku");
    auto qtys = a.getAll("qty");
    auto prices = a.getAll("price");
    if (skus.size() != qtys.size()) throw UserError("Каждому --sku должен соответствовать --qty");
    if (!prices.empty() && prices.size() != skus.size()) {
        throw UserError("Если цена указывается, --price нужен для каждой строки");
    }
    for (std::size_t i = 0; i < skus.size(); ++i) {
        Product p = app().products.require(skus[i]);
        double q = parseQuantity(qtys[i]);
        Money price = prices.empty() || usePriceFromProduct ? p.price : parseMoney(prices[i]);
        doc.addLine(p, q, price);
    }
    if (auto file = a.get("file")) {
        CsvImporter imp(app());
        for (const auto& l : imp.readLines(*file)) {
            Product p = app().products.require(l.sku);
            doc.addLine(p, l.quantity, l.price && !usePriceFromProduct ? *l.price : p.price);
        }
    }
    if (doc.lines.empty()) throw UserError("Не указаны строки документа: --sku АРТ --qty КОЛ или --file ФАЙЛ.csv");
}

void CliController::cmdReceive(const Args& a) {
    requirePerm(Permission::StockOperations);
    Session& s = session();
    std::unique_ptr<Document> doc;
    std::unique_ptr<Document> order;
    if (auto orderNo = a.get("order")) {
        if (a.has("sku") || a.has("file")) throw UserError("При --order строки берутся из заказа");
        order = requireDoc(*orderNo, DocType::PurchaseOrder);
        doc = app().orders.receiptFromOrder(*order);
    } else {
        doc = Document::create(DocType::Receipt);
        Supplier sup = app().suppliers.require(a.require("supplier", "поставщик"));
        doc->supplierId = sup.id;
        doc->counterparty = sup.name;
        fillLines(*doc, a, false);
    }
    doc->number = a.get("doc", "");
    doc->extNumber = a.get("ext", "");
    doc->date = a.get("date", "");
    if (auto c = a.get("comment")) doc->comment = *c;

    Transaction tx(app().db);
    app().stock.post(*doc, s.user);
    if (order) app().orders.close(*order);
    app().audit.write(&s.user, "post", doc->number + " " + docTypeTitle(doc->type()) + ", " + doc->counterparty +
                                           ", сумма " + doc->total().toString());
    tx.commit();

    out_ << "Приходная накладная " << doc->number << " проведена: " << plural(doc->lines.size(), "строка", "строки", "строк")
         << " на сумму " << doc->total().toString() << ".\n";
    for (const auto& l : doc->lines) {
        out_ << "  Остаток " << l.sku << ": " << formatQty(app().stock.quantityOf(l.productId)) << '\n';
    }
    if (order) out_ << "Заказ " << order->number << " закрыт.\n";
}

void CliController::cmdIssue(const Args& a) {
    requirePerm(Permission::StockOperations);
    Session& s = session();
    auto doc = Document::create(DocType::Issue);
    doc->counterparty = trim(a.require("to", "получатель"));
    doc->number = a.get("doc", "");
    doc->date = a.get("date", "");
    if (auto c = a.get("comment")) doc->comment = *c;
    fillLines(*doc, a, true);

    Transaction tx(app().db);
    app().stock.post(*doc, s.user);
    app().audit.write(&s.user, "post", doc->number + " " + docTypeTitle(doc->type()) + ", " + doc->counterparty +
                                           ", сумма " + doc->total().toString());
    tx.commit();

    out_ << "Накладная " << doc->number << " проведена.";
    for (const auto& l : doc->lines) {
        auto p = app().products.findById(l.productId);
        double q = app().stock.quantityOf(l.productId);
        out_ << " Остаток " << l.sku << ": " << formatQty(q) << (p && p->needsReorder(q) ? " (ниже минимума)." : ".");
    }
    out_ << '\n';
    // FR-20: проверка минимальных остатков после каждого расхода.
    for (const auto& r : app().orders.checkDocument(*doc, s.user)) {
        if (!r.orderNumber.empty()) {
            auto order = app().documents.findByNumber(r.orderNumber);
            out_ << "Создан черновик заказа " << r.orderNumber << " поставщику «"
                 << (order ? order->counterparty : "") << "»: " << r.sku << " × " << formatQty(r.ordered) << ".\n";
        } else if (r.note != "остаток в норме") {
            out_ << "Товар " << r.sku << " ниже минимума, заказ не создан: " << r.note << ".\n";
        }
    }
}

std::unique_ptr<Document> CliController::requireDoc(const std::string& number, DocType type) {
    auto d = app().documents.require(number);
    if (d->type() != type) {
        throw UserError("Документ " + number + " — " + utf8ToLower(docTypeTitle(d->type())) + ", ожидается " +
                        utf8ToLower(docTypeTitle(type)));
    }
    return d;
}

void CliController::printDocument(const Document& d) {
    out_ << docTypeTitle(d.type()) << " № " << d.number << " от " << d.date << '\n'
         << "Статус: " << docStatusTitle(d.status) << (d.postedAt.empty() ? "" : " (" + d.postedAt + ")") << '\n';
    if (!d.counterparty.empty()) {
        out_ << (d.type() == DocType::Issue ? "Получатель: " : "Контрагент: ") << d.counterparty << '\n';
    }
    if (!d.extNumber.empty()) out_ << "Номер поставщика: " << d.extNumber << '\n';
    if (auto author = app().users.findById(d.authorId)) out_ << "Автор: " << author->login << '\n';
    if (d.reversalOf) {
        if (auto o = app().documents.findById(*d.reversalOf)) out_ << "Сторно документа: " << o->number << '\n';
    }
    if (d.basedOn) {
        if (auto o = app().documents.findById(*d.basedOn)) out_ << "Основание: " << o->number << '\n';
    }
    if (!d.comment.empty()) out_ << "Комментарий: " << d.comment << '\n';
    out_ << '\n';
    if (d.type() == DocType::Inventory) {
        Table t({"№", "Артикул", "Наименование", "Ед.", "Учёт", "Факт", "Разница"});
        t.setNumeric({0, 4, 5, 6});
        int n = 1;
        for (const auto& l : d.lines) {
            double diff = l.quantity - l.bookQty;
            t.addRow({std::to_string(n++), l.sku, l.name, l.unit, formatQty(l.bookQty),
                      l.counted ? formatQty(l.quantity) : "—",
                      l.counted ? (diff > 0 ? "+" : "") + formatQty(diff) : ""});
        }
        t.print(out_);
        return;
    }
    Table t({"№", "Артикул", "Наименование", "Ед.", "Количество", "Цена", "Сумма"});
    t.setNumeric({0, 4, 5, 6});
    int n = 1;
    for (const auto& l : d.lines) {
        t.addRow({std::to_string(n++), l.sku, l.name, l.unit, formatQty(l.quantity), l.price.toString(),
                  l.total().toString()});
    }
    t.addFooter({"", "", "Итого", "", "", "", d.total().toString()});
    t.print(out_);
}

void CliController::cmdDocList(const Args& a) {
    requirePerm(Permission::ViewStock);
    DocumentFilter f;
    if (auto v = a.get("type")) f.type = docTypeFromString(*v);
    if (auto v = a.get("status")) f.status = docStatusFromString(*v);
    if (auto v = a.get("from")) f.from = requireDate(*v);
    if (auto v = a.get("to")) f.to = requireDate(*v);
    if (auto v = a.get("limit")) f.limit = parseInt(*v);
    Table t({"Номер", "Дата", "Тип", "Статус", "Контрагент", "Строк", "Сумма"});
    t.setNumeric({5, 6});
    for (const auto& d : app().documents.list(f)) {
        t.addRow({d->number, d->date, docTypeTitle(d->type()), docStatusTitle(d->status), d->counterparty,
                  std::to_string(d->lines.size()), d->total().toString()});
    }
    t.print(out_);
}

void CliController::cmdDocShow(const Args& a) {
    requirePerm(Permission::ViewStock);
    printDocument(*app().documents.require(a.requirePos(0, "номер документа")));
}

void CliController::cmdDocStorno(const Args& a) {
    requirePerm(Permission::StockOperations);
    auto d = app().documents.require(a.requirePos(0, "номер документа"));
    Transaction tx(app().db);
    auto rev = app().stock.reverse(*d, session().user);
    app().audit.write(&session().user, "storno", d->number + " → " + rev->number);
    tx.commit();
    out_ << "Документ " << d->number << " сторнирован документом " << rev->number << ".\n";
}

void CliController::cmdDocCancel(const Args& a) {
    auto d = app().documents.require(a.requirePos(0, "номер документа"));
    requirePerm(d->type() == DocType::PurchaseOrder ? Permission::ManageOrders : Permission::StockOperations);
    d->cancel();
    app().documents.save(*d);
    app().audit.write(&session().user, "cancel", d->number);
    out_ << "Черновик " << d->number << " отменён.\n";
}

// ========================================================= инвентаризация

void CliController::cmdInventoryStart(const Args& a) {
    requirePerm(Permission::StockOperations);
    StockFilter f;
    std::string scope = "весь склад";
    if (auto v = a.get("category")) {
        auto c = app().categories.findByName(*v);
        if (!c) throw UserError("Категория «" + *v + "» не найдена");
        f.categoryId = c->id;
        scope = "категория «" + c->name + "»";
    }
    auto rows = app().stock.list(f);
    if (rows.empty()) throw UserError("Нет товаров для инвентаризации");

    auto doc = Document::create(DocType::Inventory);
    doc->date = today();
    doc->authorId = session().user.id;
    doc->comment = scope;
    for (const auto& r : rows) {
        DocumentLine l;
        l.productId = r.product.id;
        l.sku = r.product.sku;
        l.name = r.product.name;
        l.unit = r.product.unit;
        l.price = r.product.price;
        l.bookQty = r.quantity;
        l.quantity = 0;
        l.counted = false;
        doc->lines.push_back(l);
    }
    Transaction tx(app().db);
    doc->number = app().documents.nextNumber(DocType::Inventory);
    app().documents.save(*doc);
    app().audit.write(&session().user, "inventory_start", doc->number + ", " + scope);
    tx.commit();

    std::string path = a.get("out", doc->number + ".csv");
    CsvWriter w(path);
    w.writeRow({"Инвентаризационная опись", doc->number, "от " + doc->date, scope});
    w.writeRow({"№", "Артикул", "Наименование", "Ед.", "Место", "Учёт", "Факт"});
    int n = 1;
    for (const auto& r : rows) {
        w.writeRow({std::to_string(n++), r.product.sku, r.product.name, r.product.unit, r.product.location,
                    formatQty(r.quantity), ""});
    }
    w.close();
    out_ << "Начата инвентаризация " << doc->number << " (" << scope << ", "
         << plural(rows.size(), "позиция", "позиции", "позиций") << ").\n"
         << "Опись для печати и заполнения: " << path << "\n"
         << "Далее: inventory load " << doc->number << " " << path << " или inventory set " << doc->number
         << " --sku АРТ --qty ФАКТ\n";
}

void CliController::cmdInventorySet(const Args& a) {
    requirePerm(Permission::StockOperations);
    auto doc = requireDoc(a.requirePos(0, "номер описи"), DocType::Inventory);
    auto& inv = static_cast<InventoryCount&>(*doc);
    auto skus = a.getAll("sku");
    auto qtys = a.getAll("qty");
    if (skus.empty() || skus.size() != qtys.size()) throw UserError("Укажите пары --sku АРТ --qty ФАКТ");
    for (std::size_t i = 0; i < skus.size(); ++i) inv.setFact(app().products.require(skus[i]), parseQuantity(qtys[i]));
    app().documents.save(inv);
    out_ << "Введено фактических количеств: " << skus.size() << ".\n";
}

void CliController::cmdInventoryLoad(const Args& a) {
    requirePerm(Permission::StockOperations);
    auto doc = requireDoc(a.requirePos(0, "номер описи"), DocType::Inventory);
    auto& inv = static_cast<InventoryCount&>(*doc);
    CsvImporter imp(app());
    auto facts = imp.readFacts(a.requirePos(1, "файл описи"));
    for (const auto& f : facts) inv.setFact(app().products.require(f.sku), f.quantity);
    app().documents.save(inv);
    out_ << "Загружено фактических количеств: " << facts.size() << ". Расхождения: inventory diff " << inv.number
         << '\n';
}

void CliController::cmdInventoryDiff(const Args& a) {
    requirePerm(Permission::StockOperations);
    auto doc = requireDoc(a.requirePos(0, "номер описи"), DocType::Inventory);
    auto& inv = static_cast<InventoryCount&>(*doc);
    if (inv.status == DocStatus::Draft) inv.refreshBook(app().stock);
    Table t({"Артикул", "Наименование", "Ед.", "Учёт", "Факт", "Излишек", "Недостача", "Сумма"});
    t.setNumeric({3, 4, 5, 6, 7});
    Money surplus, shortage;
    for (const auto& l : inv.discrepancies()) {
        double diff = l.quantity - l.bookQty;
        Money sum = l.price.times(diff);
        (diff > 0 ? surplus : shortage) += sum;
        t.addRow({l.sku, l.name, l.unit, formatQty(l.bookQty), formatQty(l.quantity), diff > 0 ? formatQty(diff) : "",
                  diff < 0 ? formatQty(-diff) : "", sum.toString()});
    }
    t.addFooter({"Итого", "", "", "", "", "излишки", "недостачи", ""});
    t.addFooter({"", "", "", "", "", surplus.toString(), shortage.toString(), (surplus + shortage).toString()});
    out_ << "Ведомость расхождений по описи " << inv.number << " (" << docStatusTitle(inv.status) << ")\n";
    if (t.empty()) out_ << "Расхождений нет.\n";
    else printTable(t, a);
    std::size_t uncounted = 0;
    for (const auto& l : inv.lines) uncounted += l.counted ? 0 : 1;
    if (uncounted) out_ << "Не пересчитано позиций: " << uncounted << " (при проведении останутся без изменений)\n";
}

void CliController::cmdInventoryPost(const Args& a) {
    requirePerm(Permission::StockOperations);
    auto doc = requireDoc(a.requirePos(0, "номер описи"), DocType::Inventory);
    auto& inv = static_cast<InventoryCount&>(*doc);
    Transaction tx(app().db);
    app().stock.post(inv, session().user);
    auto diffs = inv.discrepancies();
    app().audit.write(&session().user, "post",
                      inv.number + " Инвентаризация, расхождений: " + std::to_string(diffs.size()));
    tx.commit();
    out_ << "Инвентаризация " << inv.number << " проведена. Скорректировано позиций: " << diffs.size()
         << ". Учётные остатки приведены к фактическим.\n";
}

// =================================================================== закупки

void CliController::reportReorder(const std::vector<ReorderResult>& results) {
    if (results.empty()) {
        out_ << "Все остатки не ниже минимальных.\n";
        return;
    }
    Table t({"SKU", "Наименование", "Остаток", "Мин.", "Заказано", "Заказ / примечание"});
    t.setNumeric({2, 3, 4});
    for (const auto& r : results) {
        t.addRow({r.sku, r.name, formatQty(r.stock), formatQty(r.minStock), r.ordered > 0 ? formatQty(r.ordered) : "",
                  r.orderNumber.empty() ? r.note : r.orderNumber});
    }
    t.print(out_);
}

void CliController::cmdReorderCheck(const Args&) {
    requirePerm(Permission::ManageOrders);
    auto results = app().orders.checkAll(session().user);
    std::size_t created = 0;
    for (const auto& r : results) created += r.orderNumber.empty() ? 0 : 1;
    app().audit.write(&session().user, "reorder_check", "ниже минимума: " + std::to_string(results.size()) +
                                                            ", добавлено в заказы: " + std::to_string(created));
    reportReorder(results);
}

void CliController::cmdOrderNew(const Args& a) {
    requirePerm(Permission::ManageOrders);
    Supplier s = app().suppliers.require(a.require("supplier", "поставщик"));
    auto order = app().orders.createDraftOrder(s, session().user);
    out_ << "Черновик заказа " << order->number << " поставщику «" << s.name << "».\n";
}

void CliController::cmdOrderList(const Args& a) {
    requirePerm(Permission::ManageOrders);
    DocumentFilter f;
    f.type = DocType::PurchaseOrder;
    if (auto v = a.get("status")) f.status = docStatusFromString(*v);
    Table t({"Номер", "Дата", "Поставщик", "Статус", "Позиций", "Сумма"});
    t.setNumeric({4, 5});
    for (const auto& d : app().documents.list(f)) {
        t.addRow({d->number, d->date, d->counterparty, docStatusTitle(d->status), std::to_string(d->lines.size()),
                  d->total().toString()});
    }
    t.print(out_);
}

void CliController::cmdOrderShow(const Args& a) {
    requirePerm(Permission::ManageOrders);
    printDocument(*requireDoc(a.requirePos(0, "номер заказа"), DocType::PurchaseOrder));
}

void CliController::cmdOrderSet(const Args& a) {
    requirePerm(Permission::ManageOrders);
    auto doc = requireDoc(a.requirePos(0, "номер заказа"), DocType::PurchaseOrder);
    auto& order = static_cast<PurchaseOrder&>(*doc);
    auto skus = a.getAll("sku");
    auto qtys = a.getAll("qty");
    if (skus.empty() || skus.size() != qtys.size()) throw UserError("Укажите пары --sku АРТ --qty КОЛ");
    for (std::size_t i = 0; i < skus.size(); ++i) {
        order.setQuantity(app().products.require(skus[i]), parseQuantity(qtys[i]));
    }
    app().documents.save(order);
    app().audit.write(&session().user, "order_edit", order.number);
    out_ << "Заказ " << order.number << " изменён: " << plural(order.lines.size(), "позиция", "позиции", "позиций")
         << " на сумму " << order.total().toString() << ".\n";
}

void CliController::cmdOrderApprove(const Args& a) {
    requirePerm(Permission::ManageOrders);
    auto order = requireDoc(a.requirePos(0, "номер заказа"), DocType::PurchaseOrder);
    Transaction tx(app().db);
    app().orders.approve(*order, session().user);
    app().audit.write(&session().user, "order_approve", order->number + ", сумма " + order->total().toString());
    tx.commit();
    out_ << "Заказ " << order->number << " утверждён. Выгрузка для отправки: order export " << order->number << '\n';
}

void CliController::cmdOrderExport(const Args& a) {
    requirePerm(Permission::ManageOrders);
    auto doc = requireDoc(a.requirePos(0, "номер заказа"), DocType::PurchaseOrder);
    const auto& order = static_cast<const PurchaseOrder&>(*doc);
    if (order.lines.empty()) throw UserError("Заказ " + order.number + " не содержит позиций");
    std::string path = a.get("out", order.number + ".csv");
    order.exportCsv(path, order.counterparty);
    app().audit.write(&session().user, "order_export", order.number + " → " + path);
    out_ << "Заказ " << order.number << " сохранён в «" << path << "»";
    if (order.status == DocStatus::Draft) out_ << " (внимание: заказ ещё не утверждён)";
    out_ << ".\n";
}

void CliController::cmdOrderClose(const Args& a) {
    requirePerm(Permission::ManageOrders);
    auto order = requireDoc(a.requirePos(0, "номер заказа"), DocType::PurchaseOrder);
    app().orders.close(*order);
    app().audit.write(&session().user, "order_close", order->number);
    out_ << "Заказ " << order->number << ": " << utf8ToLower(docStatusTitle(order->status)) << ".\n";
}

// ============================================================= отчёты, CSV

void CliController::cmdReportStock(const Args& a) {
    requirePerm(Permission::ViewReports);
    std::string date = requireDate(a.get("date", today()));
    std::optional<int> cat;
    if (auto v = a.get("category")) {
        auto c = app().categories.findByName(*v);
        if (!c) throw UserError("Категория «" + *v + "» не найдена");
        cat = c->id;
    }
    out_ << "Отчёт об остатках на " << date << '\n';
    printTable(app().reports.stockReport(date, cat), a);
}

void CliController::cmdReportMovement(const Args& a) {
    requirePerm(Permission::ViewReports);
    std::string from = requireDate(a.get("from", firstDayOfMonth()));
    std::string to = requireDate(a.get("to", today()));
    out_ << "Движение товаров за период " << from << " — " << to << '\n';
    printTable(app().reports.movementReport(from, to), a);
}

void CliController::cmdReportAbc(const Args& a) {
    requirePerm(Permission::ViewReports);
    std::string from = requireDate(a.get("from", firstDayOfMonth()));
    std::string to = requireDate(a.get("to", today()));
    double pa = a.has("a") ? parseQuantity(*a.get("a")) : 80;
    double pb = a.has("b") ? parseQuantity(*a.get("b")) : 95;
    out_ << "ABC-анализ по сумме расхода за " << from << " — " << to << " (пороги " << formatQty(pa) << " % / "
         << formatQty(pb) << " %)\n";
    printTable(app().reports.abcAnalysis(from, to, pa, pb), a);
}

void CliController::cmdImport(const Args& a) {
    std::string what = a.requirePos(0, "что импортировать: products, suppliers или stock");
    std::string file = a.requirePos(1, "файл CSV");
    CsvImporter imp(app());
    const User& u = session().user;
    if (what == "products") {
        requirePerm(Permission::ManageCatalog);
        auto r = imp.importProducts(file, u);
        out_ << "Импорт товаров завершён: создано " << r.created << ", обновлено " << r.updated << ".\n";
    } else if (what == "suppliers") {
        requirePerm(Permission::ManageCatalog);
        auto r = imp.importSuppliers(file, u);
        out_ << "Импорт поставщиков завершён: создано " << r.created << ", обновлено " << r.updated << ".\n";
    } else if (what == "stock") {
        requirePerm(Permission::ManageCatalog);
        auto r = imp.importOpeningStock(file, u);
        out_ << "Начальные остатки загружены документом " << r.documentNumber << ": "
             << plural(static_cast<std::size_t>(r.created), "позиция", "позиции", "позиций") << ".\n";
    } else {
        throw UserError("Неизвестный тип импорта «" + what + "» (products, suppliers, stock)");
    }
}

void CliController::cmdExportProducts(const Args& a) {
    requirePerm(Permission::ManageCatalog);
    std::string path = a.requirePos(0, "файл CSV");
    CsvWriter w(path);
    w.writeRow({"Артикул", "Наименование", "Ед.", "Цена", "Категория", "Место", "Мин.", "Дозаказ", "Поставщик",
                "Остаток"});
    std::size_t n = 0;
    for (const auto& p : app().products.findAll({})) {
        std::string cat;
        if (p.categoryId) {
            if (auto c = app().categories.findById(*p.categoryId)) cat = c->name;
        }
        w.writeRow({p.sku, p.name, p.unit, p.price.toString(), cat, p.location, formatQty(p.minStock),
                    formatQty(p.reorderQty), supplierName(p.supplierId), formatQty(app().stock.quantityOf(p))});
        ++n;
    }
    w.close();
    app().audit.write(&session().user, "export_products", path);
    out_ << "Выгружено товаров: " << n << " → «" << path << "».\n";
}

// ========================================================= администрирование

void CliController::cmdAudit(const Args& a) {
    requirePerm(Permission::Administer);
    int limit = a.has("limit") ? parseInt(*a.get("limit")) : 50;
    Table t({"№", "Время", "Пользователь", "Действие", "Подробности"});
    t.setNumeric({0});
    for (const auto& r : app().audit.list(limit, a.get("user", ""), a.get("action", ""))) {
        t.addRow({std::to_string(r.id), r.timestamp, r.login, r.action, r.details});
    }
    t.print(out_);
}

void CliController::cmdBackup(const Args& a) {
    requirePerm(Permission::Administer);
    fs::path dir = a.get("dir", "backups");
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) throw UserError("Не удалось создать каталог «" + dir.string() + "»: " + ec.message());
    fs::path file = dir / ("stockkeeper-" + fileTimestamp() + ".db");
    app().audit.write(&session().user, "backup", file.string());
    app().db.backupTo(file.string());
    out_ << "Резервная копия создана: " << file.string() << " (" << fs::file_size(file) << " байт)\n";
}

void CliController::cmdRestore(const Args& a) {
    requirePerm(Permission::Administer);
    std::string file = a.requirePos(0, "файл резервной копии");
    if (!fs::exists(file)) throw UserError("Файл «" + file + "» не найден");
    if (!a.flag("yes") &&
        !console::confirm("Текущие данные будут заменены данными из «" + file + "». Продолжить?")) {
        out_ << "Восстановление отменено.\n";
        return;
    }
    User admin = session().user;
    fs::create_directories("backups");
    fs::path safety = fs::path("backups") / ("before-restore-" + fileTimestamp() + ".db");
    app().db.backupTo(safety.string());
    app().db.restoreFrom(file);
    app().audit.write(&admin, "restore", file + " (предыдущее состояние сохранено в " + safety.string() + ")");
    session_.reset();
    std::error_code ec;
    fs::remove(app().sessionFile(), ec);
    out_ << "База восстановлена из «" << file << "». Предыдущее состояние сохранено в " << safety.string()
         << ".\nВойдите заново: stockkeeper login ЛОГИН\n";
}

void CliController::cmdCheck(const Args&) {
    requirePerm(Permission::Administer);
    auto problems = app().stock.checkInvariant();
    if (problems.empty()) {
        out_ << "Проверка пройдена: остатки всех товаров равны сумме движений и неотрицательны.\n";
        return;
    }
    Table t({"SKU", "Остаток в базе", "Сумма движений"});
    t.setNumeric({1, 2});
    for (const auto& p : problems) t.addRow({p.sku, formatQty(p.stored), formatQty(p.computed)});
    t.print(out_);
    throw UserError("Обнаружены расхождения: " + std::to_string(problems.size()));
}

} // namespace sk

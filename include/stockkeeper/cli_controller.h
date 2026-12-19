#pragma once
/// @file cli_controller.h
/// Слой представления: разбор команд, проверка прав, вывод результатов.
/// Работает в пакетном режиме (одна команда) и интерактивном (shell).

#include "stockkeeper/application.h"
#include "stockkeeper/args.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace sk {

class CliController {
public:
    CliController(std::ostream& out, std::ostream& err);
    ~CliController();

    /// Точка входа: argv[0] пропускается. Возвращает код завершения.
    int run(int argc, char** argv);
    /// Выполнение одной команды (используется в shell и тестах).
    int execute(const std::vector<std::string>& tokens);

    static constexpr const char* kVersion = STOCKKEEPER_VERSION;

private:
    using Handler = void (CliController::*)(const Args&);
    struct Command {
        std::string name;      ///< "product add"
        std::string usage;     ///< строка использования
        std::string summary;   ///< краткое описание
        std::string details;   ///< подробная справка
        std::set<std::string> options;
        Handler handler = nullptr;
        bool needsLogin = true;
    };

    void registerCommands();
    const Command* findCommand(const std::vector<std::string>& positional, std::size_t& consumed) const;
    Application& app();
    Session& session();
    void requirePerm(Permission p);
    void printHelp(const std::string& topic);
    void printCommandHelp(const Command& c);

    // Общие
    void cmdHelp(const Args& a);
    void cmdVersion(const Args& a);
    void cmdInit(const Args& a);
    void cmdLogin(const Args& a);
    void cmdLogout(const Args& a);
    void cmdWhoami(const Args& a);
    void cmdPasswd(const Args& a);
    void cmdShell(const Args& a);
    // Пользователи
    void cmdUserAdd(const Args& a);
    void cmdUserList(const Args& a);
    void cmdUserBlock(const Args& a);
    void cmdUserUnblock(const Args& a);
    void cmdUserReset(const Args& a);
    // Справочники
    void cmdCategoryAdd(const Args& a);
    void cmdCategoryList(const Args& a);
    void cmdCategoryRemove(const Args& a);
    void cmdSupplierAdd(const Args& a);
    void cmdSupplierEdit(const Args& a);
    void cmdSupplierList(const Args& a);
    void cmdSupplierRemove(const Args& a);
    void cmdProductAdd(const Args& a);
    void cmdProductEdit(const Args& a);
    void cmdProductShow(const Args& a);
    void cmdProductList(const Args& a);
    void cmdProductArchive(const Args& a);
    void cmdProductRestore(const Args& a);
    void cmdProductRemove(const Args& a);
    void cmdFind(const Args& a);
    // Остатки и документы
    void cmdStock(const Args& a);
    void cmdHistory(const Args& a);
    void cmdReceive(const Args& a);
    void cmdIssue(const Args& a);
    void cmdDocList(const Args& a);
    void cmdDocShow(const Args& a);
    void cmdDocStorno(const Args& a);
    void cmdDocCancel(const Args& a);
    // Инвентаризация
    void cmdInventoryStart(const Args& a);
    void cmdInventorySet(const Args& a);
    void cmdInventoryLoad(const Args& a);
    void cmdInventoryDiff(const Args& a);
    void cmdInventoryPost(const Args& a);
    // Закупки
    void cmdReorderCheck(const Args& a);
    void cmdOrderNew(const Args& a);
    void cmdOrderList(const Args& a);
    void cmdOrderShow(const Args& a);
    void cmdOrderSet(const Args& a);
    void cmdOrderApprove(const Args& a);
    void cmdOrderExport(const Args& a);
    void cmdOrderClose(const Args& a);
    // Отчёты, импорт, экспорт
    void cmdReportStock(const Args& a);
    void cmdReportMovement(const Args& a);
    void cmdReportAbc(const Args& a);
    void cmdImport(const Args& a);
    void cmdExportProducts(const Args& a);
    // Администрирование
    void cmdAudit(const Args& a);
    void cmdBackup(const Args& a);
    void cmdRestore(const Args& a);
    void cmdCheck(const Args& a);

    // Вспомогательные
    void applyProductOptions(Product& p, const Args& a);
    void fillLines(Document& doc, const Args& a, bool usePriceFromProduct);
    void printDocument(const Document& d);
    void printTable(const Table& t, const Args& a);
    void reportReorder(const std::vector<ReorderResult>& results);
    std::unique_ptr<Document> requireDoc(const std::string& number, DocType type);
    std::string supplierName(std::optional<int> id);

    std::ostream& out_;
    std::ostream& err_;
    std::string dbPath_;
    std::unique_ptr<Application> app_;
    std::optional<Session> session_;
    bool interactive_ = false;
    std::vector<Command> commands_;
};

} // namespace sk

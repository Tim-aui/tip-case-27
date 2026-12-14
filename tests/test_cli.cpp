// Сквозной тест слоя представления: команды выполняются так же, как из консоли.

#include "stockkeeper/cli_controller.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <sstream>

using namespace sk;

TEST(Cli, HelpAndUnknownCommand) {
    std::ostringstream out, err;
    CliController cli(out, err);
    EXPECT_EQ(cli.execute({"help"}), 0);
    EXPECT_NE(out.str().find("receive"), std::string::npos);
    EXPECT_EQ(cli.execute({"nonsense"}), 1);
    EXPECT_NE(err.str().find("Неизвестная команда"), std::string::npos);
    EXPECT_EQ(cli.execute({"issue", "--help"}), 0);
    EXPECT_NE(out.str().find("--to ПОЛУЧАТЕЛЬ"), std::string::npos);
}

TEST(Cli, CommandsRequireLogin) {
    std::string db = ::testing::TempDir() + "cli_login.db";
    std::remove(db.c_str());
    std::remove((db + ".session").c_str());
    std::ostringstream out, err;
    CliController cli(out, err);
    char prog[] = "stockkeeper";
    char opt[] = "--db";
    std::vector<char> dbArg(db.begin(), db.end());
    dbArg.push_back('\0');
    char cmd[] = "stock";
    char* argv[] = {prog, opt, dbArg.data(), cmd};
    EXPECT_EQ(cli.run(4, argv), 1);
    EXPECT_NE(err.str().find("stockkeeper init"), std::string::npos);
}

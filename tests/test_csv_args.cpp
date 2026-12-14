#include "stockkeeper/args.h"
#include "stockkeeper/csv.h"
#include "stockkeeper/util.h"

#include <gtest/gtest.h>

using namespace sk;

TEST(Csv, ParsesSemicolonWithQuotes) {
    auto rows = CsvReader::parse("a;b;c\r\n1;\"x;y\";\"he said \"\"hi\"\"\"\n");
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[1].fields[1], "x;y");
    EXPECT_EQ(rows[1].fields[2], "he said \"hi\"");
    EXPECT_EQ(rows[1].lineNo, 2);
}

TEST(Csv, DetectsCommaAndSkipsBomAndEmptyLines) {
    auto rows = CsvReader::parse("\xEF\xBB\xBFsku,qty\n\nA-1,5\n");
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].fields[0], "sku");
    EXPECT_EQ(rows[1].fields[1], "5");
    EXPECT_EQ(rows[1].lineNo, 3);
}

TEST(Csv, ConvertsWindows1251) {
    auto rows = CsvReader::parse(std::string("\xD2\xEE\xE2\xE0\xF0;1\n"));  // «Товар» в CP1251
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].fields[0], "Товар");
}

TEST(Csv, EscapesFieldsOnWrite) {
    EXPECT_EQ(CsvWriter::escape("plain", ';'), "plain");
    EXPECT_EQ(CsvWriter::escape("a;b", ';'), "\"a;b\"");
    EXPECT_EQ(CsvWriter::escape("q\"q", ';'), "\"q\"\"q\"");
}

TEST(Args, ParsesOptionsFlagsAndRepeats) {
    auto a = Args::parse({"issue", "--to", "ООО Ромашка", "--sku", "A", "--qty=2", "--sku", "B", "--qty", "3",
                          "--yes"},
                         {"yes"});
    EXPECT_EQ(*a.pos(0), "issue");
    EXPECT_EQ(*a.get("to"), "ООО Ромашка");
    EXPECT_EQ(a.getAll("sku"), (std::vector<std::string>{"A", "B"}));
    EXPECT_EQ(a.getAll("qty"), (std::vector<std::string>{"2", "3"}));
    EXPECT_TRUE(a.flag("yes"));
    EXPECT_THROW(a.allowOnly({"to"}), UserError);
}

TEST(Args, MissingValueIsError) {
    EXPECT_THROW(Args::parse({"find", "--category"}, {}), UserError);
}

TEST(Args, TokenizeRespectsQuotes) {
    auto t = Args::tokenize(R"(issue --to "ООО Ромашка" --sku 'A 1')");
    ASSERT_EQ(t.size(), 5u);
    EXPECT_EQ(t[2], "ООО Ромашка");
    EXPECT_EQ(t[4], "A 1");
    EXPECT_THROW(Args::tokenize("find \"open"), UserError);
}

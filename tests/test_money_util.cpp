#include "stockkeeper/money.h"
#include "stockkeeper/util.h"

#include <gtest/gtest.h>

using namespace sk;

TEST(Money, ParsesRublesAndKopecks) {
    EXPECT_EQ(Money::parse("123").kopecks(), 12300);
    EXPECT_EQ(Money::parse("123.4").kopecks(), 12340);
    EXPECT_EQ(Money::parse("123,45").kopecks(), 12345);
    EXPECT_EQ(Money::parse("-0.05").kopecks(), -5);
    EXPECT_EQ(Money::parse("1 000.00").kopecks(), 100000);
}

TEST(Money, RejectsInvalid) {
    EXPECT_THROW(Money::parse(""), std::invalid_argument);
    EXPECT_THROW(Money::parse("abc"), std::invalid_argument);
    EXPECT_THROW(Money::parse("1.234"), std::invalid_argument);
    EXPECT_THROW(Money::parse("1.2.3"), std::invalid_argument);
}

TEST(Money, FormatsAndMultipliesWithoutFloatErrors) {
    EXPECT_EQ(Money::fromKopecks(12345).toString(), "123.45");
    EXPECT_EQ(Money::fromKopecks(-5).toString(), "-0.05");
    // 0.1 + 0.2 в double != 0.3, а в копейках — точно.
    EXPECT_EQ((Money::parse("0.10") + Money::parse("0.20")), Money::parse("0.30"));
    EXPECT_EQ(Money::parse("120.50").times(3).toString(), "361.50");
    EXPECT_EQ(Money::parse("0.33").times(0.5).kopecks(), 17);  // округление половины от нуля
}

TEST(Util, Utf8LowerHandlesCyrillic) {
    EXPECT_EQ(utf8ToLower("ПЕРЧАТКИ Ёлка ABC"), "перчатки ёлка abc");
    EXPECT_EQ(utf8ToLower("ЯЮЭ"), "яюэ");
}

TEST(Util, Utf8LengthAndValidation) {
    EXPECT_EQ(utf8Length("Склад"), 5u);
    EXPECT_TRUE(isValidUtf8("Привет"));
    EXPECT_FALSE(isValidUtf8(std::string("\xCF\xF0\xE8")));  // «При» в CP1251
}

TEST(Util, Cp1251ToUtf8) {
    EXPECT_EQ(cp1251ToUtf8(std::string("\xCF\xF0\xE8\xE2\xE5\xF2")), "Привет");
    EXPECT_EQ(cp1251ToUtf8(std::string("\xA8\xB8")), "Ёё");
}

TEST(Util, Dates) {
    EXPECT_TRUE(isValidDate("2024-02-29"));
    EXPECT_FALSE(isValidDate("2023-02-29"));
    EXPECT_FALSE(isValidDate("2024-13-01"));
    EXPECT_FALSE(isValidDate("01.02.2024"));
    EXPECT_THROW(requireDate("завтра"), UserError);
}

TEST(Util, Quantities) {
    EXPECT_DOUBLE_EQ(parseQuantity("2,5"), 2.5);
    EXPECT_THROW(parseQuantity("-1"), UserError);
    EXPECT_THROW(parseQuantity("5шт"), UserError);
    EXPECT_EQ(formatQty(5), "5");
    EXPECT_EQ(formatQty(2.5), "2.5");
    EXPECT_EQ(formatQty(0.125), "0.125");
}

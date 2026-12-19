// Отчёты и импорт CSV.

#include "fixture.h"

#include "stockkeeper/csv_importer.h"
#include "stockkeeper/util.h"

#include <cstdio>
#include <fstream>

using namespace sk;

namespace {
std::string writeTemp(const std::string& name, const std::string& content) {
    std::string path = ::testing::TempDir() + name;
    std::ofstream(path, std::ios::binary) << content;
    return path;
}
} // namespace

TEST_F(WarehouseTest, StockReportOnDate) {
    receipt(gloves, 10, "2026-01-10");
    issue(gloves, 4, "2026-01-20");
    Table onJan15 = app->reports.stockReport("2026-01-15");
    Table onJan31 = app->reports.stockReport("2026-01-31");
    auto qtyOf = [](const Table& t, const std::string& sku) {
        for (const auto& r : t.rows()) {
            if (r[1] == sku) return r[4];
        }
        return std::string("?");
    };
    EXPECT_EQ(qtyOf(onJan15, "A-100"), "10");
    EXPECT_EQ(qtyOf(onJan31, "A-100"), "6");
    // Движения самого дня отчёта входят в остаток.
    EXPECT_EQ(qtyOf(app->reports.stockReport("2026-01-10"), "A-100"), "10");
    EXPECT_EQ(qtyOf(app->reports.stockReport("2026-01-09"), "A-100"), "0");
}

TEST_F(WarehouseTest, MovementReportBalances) {
    receipt(gloves, 10, "2026-01-05");
    receipt(gloves, 5, "2026-02-03");
    issue(gloves, 8, "2026-02-10");
    Table t = app->reports.movementReport("2026-02-01", "2026-02-28");
    ASSERT_EQ(t.rows().size(), 1u);
    const auto& r = t.rows()[0];
    EXPECT_EQ(r[3], "10");  // начальный остаток
    EXPECT_EQ(r[4], "5");   // приход
    EXPECT_EQ(r[5], "8");   // расход
    EXPECT_EQ(r[7], "7");   // конечный остаток
}

TEST_F(WarehouseTest, AbcAnalysisGroups) {
    auto c = addProduct("C-1", "Дешёвый товар", "1.00", 0, 0, false);
    receipt(gloves, 100);
    receipt(masks, 100);
    receipt(c, 100);
    issue(gloves, 20);  // 9000
    issue(masks, 10);   // 1205
    issue(c, 5);        // 5
    Table t = app->reports.abcAnalysis(today(), today());
    ASSERT_EQ(t.rows().size(), 3u);
    EXPECT_EQ(t.rows()[0][1], "A-100");
    EXPECT_EQ(t.rows()[0][7], "A");
    EXPECT_EQ(t.rows()[1][7], "B");
    EXPECT_EQ(t.rows()[2][7], "C");
    EXPECT_THROW(app->reports.abcAnalysis(today(), today(), 95, 80), UserError);
}

TEST_F(WarehouseTest, ImportProductsIsAllOrNothing) {
    std::string bad = writeTemp("bad.csv",
                                "Артикул;Наименование;Ед.;Цена\n"
                                "N-1;Новый;шт;10\n"
                                ";Без артикула;шт;10\n");
    CsvImporter imp(*app);
    try {
        imp.importProducts(bad, manager);
        FAIL();
    } catch (const UserError& e) {
        EXPECT_NE(std::string(e.what()).find("строка 3"), std::string::npos);
    }
    EXPECT_FALSE(app->products.findBySku("N-1").has_value());  // ничего не загружено

    std::string good = writeTemp("good.csv",
                                 "sku,name,unit,price,category\n"
                                 "N-1,Новый,шт,10.5,Разное\n"
                                 "A-100,Перчатки (новое имя),уп.,460,СИЗ\n");
    auto res = imp.importProducts(good, manager);
    EXPECT_EQ(res.created, 1);
    EXPECT_EQ(res.updated, 1);
    EXPECT_EQ(app->products.require("A-100").price.toString(), "460.00");
    EXPECT_TRUE(app->categories.findByName("разное").has_value());
}

TEST_F(WarehouseTest, ImportOpeningStockPostsReceipt) {
    std::string f = writeTemp("stock.csv", "A-100;12;400,00\nA-200;3,5\n");
    CsvImporter imp(*app);
    auto res = imp.importOpeningStock(f, manager);
    EXPECT_EQ(res.documentNumber, "ПН-0001");
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(masks), 3.5);
    auto doc = app->documents.require("ПН-0001");
    EXPECT_EQ(doc->lines[0].price.toString(), "400.00");  // цена из файла
    EXPECT_EQ(doc->lines[1].price.toString(), "120.50");  // цена из справочника
}

TEST_F(WarehouseTest, PurchaseOrderExportHasBomAndSemicolons) {
    receipt(gloves, 12);
    issue(gloves, 5);
    app->orders.checkAll(manager);
    auto order = app->documents.require("ЗП-0001");
    std::string path = ::testing::TempDir() + "order.csv";
    static_cast<PurchaseOrder&>(*order).exportCsv(path, supplier.name);
    std::ifstream in(path, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(content.substr(0, 3), "\xEF\xBB\xBF");
    EXPECT_NE(content.find("A-100;Перчатки нитриловые;уп.;50;450.00;22500.00"), std::string::npos);
}

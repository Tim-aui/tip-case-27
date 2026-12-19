// Учёт остатков: проведение, контроль остатка, сторно, инвентаризация, заказы.

#include "fixture.h"

#include "stockkeeper/util.h"

using namespace sk;

TEST_F(WarehouseTest, ReceiptIncreasesStockAndRecordsMovement) {
    auto d = receipt(gloves, 12);
    EXPECT_EQ(d->number, "ПН-0001");
    EXPECT_EQ(d->status, DocStatus::Posted);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(gloves), 12);
    auto h = app->stock.history(gloves.id, "", "");
    ASSERT_EQ(h.size(), 1u);
    EXPECT_DOUBLE_EQ(h[0].delta, 12);
    EXPECT_EQ(h[0].login, "manager");
}

TEST_F(WarehouseTest, IssueBeyondStockIsRejectedAtomically) {
    receipt(gloves, 12);
    receipt(masks, 5);
    auto d = Document::create(DocType::Issue);
    d->counterparty = "ООО Ромашка";
    d->addLine(masks, 2, masks.price);    // этой строки хватает
    d->addLine(gloves, 20, gloves.price);  // а этой — нет
    try {
        app->stock.post(*d, manager);
        FAIL() << "ожидалась ошибка нехватки товара";
    } catch (const UserError& e) {
        EXPECT_NE(std::string(e.what()).find("доступно 12"), std::string::npos);
    }
    // FR-12: ни одна строка не проведена, документ не сохранён.
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(masks), 5);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(gloves), 12);
    EXPECT_EQ(d->status, DocStatus::Draft);
    EXPECT_EQ(d->id, 0);
    EXPECT_TRUE(app->documents.list({}).size() == 2u);
}

TEST_F(WarehouseTest, PostedDocumentIsImmutable) {
    auto d = receipt(gloves, 3);
    EXPECT_THROW(d->addLine(gloves, 1, gloves.price), UserError);
    EXPECT_THROW(app->stock.post(*d, manager), UserError);
}

TEST_F(WarehouseTest, StornoRevertsMovementsAndKeepsHistory) {
    auto r = receipt(gloves, 10);
    auto rev = app->stock.reverse(*r, manager);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(gloves), 0);
    EXPECT_EQ(rev->reversalOf, r->id);
    EXPECT_EQ(app->documents.require(r->number)->status, DocStatus::Cancelled);
    EXPECT_EQ(app->stock.history(gloves.id, "", "").size(), 2u);  // история сохранена
    EXPECT_THROW(app->stock.reverse(*rev, manager), UserError);    // сторно сторно запрещено
}

TEST_F(WarehouseTest, StornoOfSpentReceiptIsRejected) {
    auto r = receipt(gloves, 10);
    issue(gloves, 4);
    EXPECT_THROW(app->stock.reverse(*r, manager), UserError);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(gloves), 6);
}

TEST_F(WarehouseTest, InventoryBringsStockToFact) {
    receipt(gloves, 30);
    receipt(masks, 10);
    auto doc = Document::create(DocType::Inventory);
    auto& inv = static_cast<InventoryCount&>(*doc);
    inv.number = app->documents.nextNumber(DocType::Inventory);
    inv.setFact(gloves, 28);
    inv.refreshBook(app->stock);
    auto diffs = inv.discrepancies();
    ASSERT_EQ(diffs.size(), 1u);
    EXPECT_DOUBLE_EQ(diffs[0].bookQty, 30);
    app->stock.post(inv, manager);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(gloves), 28);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(masks), 10);  // не пересчитан — без изменений
}

TEST_F(WarehouseTest, InvariantHolds) {
    receipt(gloves, 30);
    issue(gloves, 7);
    receipt(masks, 2);
    EXPECT_TRUE(app->stock.checkInvariant().empty());
    // Ручная порча данных обнаруживается.
    app->db.exec("UPDATE stock SET quantity = 99 WHERE product_id = " + std::to_string(gloves.id));
    EXPECT_EQ(app->stock.checkInvariant().size(), 1u);
}

TEST_F(WarehouseTest, ReorderCreatesSingleDraftWithoutDuplicates) {
    receipt(gloves, 12);
    auto d = issue(gloves, 5);  // остаток 7 < 10
    auto r = app->orders.checkDocument(*d, manager);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0].orderNumber, "ЗП-0001");
    EXPECT_DOUBLE_EQ(r[0].ordered, 50);
    // Повторная проверка не дублирует позицию (FR-21).
    auto again = app->orders.checkAll(manager);
    ASSERT_EQ(again.size(), 1u);
    EXPECT_TRUE(again[0].orderNumber.empty());
    EXPECT_DOUBLE_EQ(app->orders.openOrderQuantity(gloves.id), 50);
}

TEST_F(WarehouseTest, ReceiptFromApprovedOrder) {
    receipt(gloves, 12);
    issue(gloves, 5);
    app->orders.checkAll(manager);
    auto order = app->documents.require("ЗП-0001");
    EXPECT_THROW(app->orders.receiptFromOrder(*order), UserError);  // ещё не утверждён
    app->orders.approve(*order, manager);
    auto rec = app->orders.receiptFromOrder(*order);
    app->stock.post(*rec, manager);
    app->orders.close(*order);
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(gloves), 57);
    EXPECT_EQ(app->documents.require("ЗП-0001")->status, DocStatus::Closed);
}

TEST_F(WarehouseTest, ProductWithMovementsCannotBeDeleted) {
    receipt(gloves, 1);
    EXPECT_THROW(app->products.remove(gloves.id), UserError);
    EXPECT_NO_THROW(app->products.remove(masks.id));
}

TEST_F(WarehouseTest, SearchIsCaseInsensitiveForCyrillic) {
    Filter f;
    f.text = "ПЕРЧАТ";
    auto found = app->products.findAll(f);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].sku, "A-100");
    f.text = "a-2";
    EXPECT_EQ(app->products.findAll(f).size(), 1u);
    f.text = "%";  // спецсимволы LIKE экранируются
    EXPECT_TRUE(app->products.findAll(f).empty());
}

TEST_F(WarehouseTest, AuditCannotBeModified) {
    app->audit.write(&manager, "test", "запись");
    EXPECT_THROW(app->db.exec("UPDATE audit SET action = 'x'"), DbError);
    EXPECT_THROW(app->db.exec("DELETE FROM audit"), DbError);
}

// Граница FR-20: заказ нужен, когда остаток НИЖЕ минимума, а не равен ему.
TEST_F(WarehouseTest, StockEqualToMinimumIsNotReordered) {
    receipt(gloves, 12);
    issue(gloves, 2);  // ровно минимум — 10
    EXPECT_TRUE(app->orders.checkAll(manager).empty());
    issue(gloves, 1);
    EXPECT_EQ(app->orders.checkAll(manager).size(), 1u);
}

TEST_F(WarehouseTest, ExactStockCanBeIssuedToZero) {
    receipt(masks, 0.3);
    issue(masks, 0.1);
    issue(masks, 0.2);  // 0.3 - 0.1 в double меньше 0.2
    EXPECT_DOUBLE_EQ(app->stock.quantityOf(masks), 0);
    EXPECT_THROW(issue(masks, 0.001), UserError);
}

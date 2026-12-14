#pragma once
// Общая тестовая обвязка: база в памяти и заполненные справочники.

#include "stockkeeper/application.h"

#include <gtest/gtest.h>

#include <memory>

class WarehouseTest : public ::testing::Test {
protected:
    void SetUp() override {
        app = std::make_unique<sk::Application>(":memory:");
        manager.login = "manager";
        manager.role = sk::Role::Manager;
        manager.passwordHash = "x";
        manager.salt = "00";
        app->users.save(manager);

        sk::Supplier s;
        s.name = "МедСнаб";
        app->suppliers.save(s);
        supplier = s;

        gloves = addProduct("A-100", "Перчатки нитриловые", "450.00", 10, 50, true);
        masks = addProduct("A-200", "Маска медицинская", "120.50", 0, 0, false);
    }

    sk::Product addProduct(const std::string& sku, const std::string& name, const std::string& price, double minStock,
                           double reorder, bool withSupplier) {
        sk::Product p;
        p.sku = sku;
        p.name = name;
        p.unit = "уп.";
        p.price = sk::Money::parse(price);
        p.minStock = minStock;
        p.reorderQty = reorder;
        if (withSupplier) p.supplierId = supplier.id;
        app->products.save(p);
        return p;
    }

    std::unique_ptr<sk::Document> receipt(const sk::Product& p, double qty, const std::string& date = "") {
        auto d = sk::Document::create(sk::DocType::Receipt);
        d->counterparty = supplier.name;
        d->supplierId = supplier.id;
        d->date = date;
        d->addLine(p, qty, p.price);
        app->stock.post(*d, manager);
        return d;
    }

    std::unique_ptr<sk::Document> issue(const sk::Product& p, double qty, const std::string& date = "") {
        auto d = sk::Document::create(sk::DocType::Issue);
        d->counterparty = "ООО Ромашка";
        d->date = date;
        d->addLine(p, qty, p.price);
        app->stock.post(*d, manager);
        return d;
    }

    std::unique_ptr<sk::Application> app;
    sk::User manager;
    sk::Supplier supplier;
    sk::Product gloves;
    sk::Product masks;
};

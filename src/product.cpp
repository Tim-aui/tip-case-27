#include "stockkeeper/product.h"

namespace sk {

bool Supplier::isValidInn(const std::string& inn) {
    if (inn.empty()) return true;
    if (inn.size() != 10 && inn.size() != 12) return false;
    for (char c : inn) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

bool Product::needsReorder(double qty) const {
    return !archived && minStock > kQtyEps && qty < minStock - kQtyEps;
}

void Product::validate() const {
    if (trim(sku).empty()) throw UserError("Не указан артикул (SKU)");
    if (sku.find(' ') != std::string::npos) throw UserError("Артикул не должен содержать пробелов: «" + sku + "»");
    if (trim(name).empty()) throw UserError("Не указано наименование товара");
    if (trim(unit).empty()) throw UserError("Не указана единица измерения");
    if (price.kopecks() < 0) throw UserError("Цена не может быть отрицательной");
    if (minStock < 0 || reorderQty < 0) throw UserError("Минимальный остаток и дозаказ не могут быть отрицательными");
}

InsufficientStock::InsufficientStock(const std::string& sku_, double available_, double requested_)
    : UserError("Недостаточно товара " + sku_ + ": требуется " + formatQty(requested_) + ", доступно " +
                formatQty(available_)),
      sku(sku_), available(available_), requested(requested_) {}

void StockItem::increase(double q) { quantity += q; }

void StockItem::decrease(double q) {
    if (q > quantity + kQtyEps) throw InsufficientStock(sku, quantity, q);
    quantity -= q;
    if (quantity < kQtyEps) quantity = 0;
}

} // namespace sk

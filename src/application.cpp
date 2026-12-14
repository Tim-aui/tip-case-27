#include "stockkeeper/application.h"

namespace sk {

Application::Application(const std::string& dbPath)
    : db(dbPath),
      categories(db),
      suppliers(db),
      products(db),
      users(db),
      documents(db),
      audit(db),
      auth(db, users, audit),
      stock(db, products, documents),
      orders(db, products, suppliers, documents, stock),
      reports(db, products, categories) {}

std::string Application::sessionFile() const { return db.path() + ".session"; }

} // namespace sk

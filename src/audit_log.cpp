#include "stockkeeper/audit_log.h"

#include "stockkeeper/util.h"

namespace sk {

void AuditLog::write(const User* user, const std::string& action, const std::string& details,
                     const std::string& loginHint) {
    auto st = db_.prepare("INSERT INTO audit(ts, user_id, login, action, details) VALUES (?, ?, ?, ?, ?)");
    st.bind(1, nowTimestamp());
    if (user) st.bind(2, user->id);
    else st.bindNull(2);
    st.bind(3, user ? user->login : loginHint).bind(4, action).bind(5, details);
    st.run();
}

std::vector<AuditRecord> AuditLog::list(int limit, const std::string& login, const std::string& action) {
    std::string sql = "SELECT id, ts, login, action, details FROM audit WHERE 1 = 1";
    if (!login.empty()) sql += " AND login = ?2";
    if (!action.empty()) sql += " AND action = ?3";
    sql += " ORDER BY id DESC LIMIT ?1";
    auto st = db_.prepare(sql);
    st.bind(1, limit);
    if (!login.empty()) st.bind(2, login);
    if (!action.empty()) st.bind(3, action);
    std::vector<AuditRecord> out;
    while (st.step()) {
        out.push_back({st.colInt(0), st.colText(1), st.colText(2), st.colText(3), st.colText(4)});
    }
    return out;
}

} // namespace sk

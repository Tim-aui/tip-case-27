// Аутентификация, блокировка и права доступа.

#include "stockkeeper/application.h"
#include "stockkeeper/util.h"

#include <gtest/gtest.h>

using namespace sk;

class AuthTest : public ::testing::Test {
protected:
    Application app{":memory:"};
};

TEST_F(AuthTest, BootstrapLoginAndResume) {
    EXPECT_TRUE(app.auth.needsBootstrap());
    app.auth.bootstrapAdmin("admin", "admin123");
    EXPECT_FALSE(app.auth.needsBootstrap());
    EXPECT_THROW(app.auth.bootstrapAdmin("admin2", "x12345"), UserError);

    Session s = app.auth.login("admin", "admin123");
    EXPECT_EQ(s.user.role, Role::Admin);
    auto resumed = app.auth.resume(s.token);
    ASSERT_TRUE(resumed.has_value());
    EXPECT_EQ(resumed->user.login, "admin");
    app.auth.logout(s.token);
    EXPECT_FALSE(app.auth.resume(s.token).has_value());
}

TEST_F(AuthTest, LockoutAfterFiveFailures) {
    app.auth.bootstrapAdmin("admin", "admin123");
    for (int i = 0; i < AuthService::kMaxFailedAttempts; ++i) {
        EXPECT_THROW(app.auth.login("admin", "wrong"), UserError);
    }
    // Даже верный пароль не принимается во время блокировки (FR-3).
    try {
        app.auth.login("admin", "admin123");
        FAIL();
    } catch (const UserError& e) {
        EXPECT_NE(std::string(e.what()).find("заблокирован"), std::string::npos);
    }
}

TEST_F(AuthTest, OnlyAdminManagesUsers) {
    app.auth.bootstrapAdmin("admin", "admin123");
    Session admin = app.auth.login("admin", "admin123");
    app.auth.createUser(admin, "sk1", "pass1", Role::Storekeeper);
    Session sk1 = app.auth.login("sk1", "pass1");
    EXPECT_THROW(app.auth.createUser(sk1, "x", "pass1", Role::Admin), AccessDenied);
    EXPECT_THROW(app.auth.require(sk1, Permission::ManageCatalog), AccessDenied);
    EXPECT_NO_THROW(app.auth.require(sk1, Permission::StockOperations));

    // Блокировка администратором закрывает текущую сессию.
    app.auth.setActive(admin, "sk1", false);
    EXPECT_FALSE(app.auth.resume(sk1.token).has_value());
    EXPECT_THROW(app.auth.login("sk1", "pass1"), UserError);
}

TEST_F(AuthTest, LoginFailuresAreAudited) {
    app.auth.bootstrapAdmin("admin", "admin123");
    EXPECT_THROW(app.auth.login("nobody", "x"), UserError);
    auto records = app.audit.list(10, "", "login_failed");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].login, "nobody");
}

TEST_F(AuthTest, SessionExpiresAfterTwelveHours) {
    app.auth.bootstrapAdmin("admin", "admin123");
    Session s = app.auth.login("admin", "admin123");
    auto ageHours = [&](int h) {
        app.db.prepare("UPDATE sessions SET created_at = ?").bind(1, timestampAfter(-3600L * h)).run();
    };
    ageHours(11);
    EXPECT_TRUE(app.auth.resume(s.token).has_value());
    ageHours(13);
    EXPECT_FALSE(app.auth.resume(s.token).has_value());
}

TEST_F(AuthTest, PasswordResetClosesSessionsAndReplacesPassword) {
    app.auth.bootstrapAdmin("admin", "admin123");
    Session admin = app.auth.login("admin", "admin123");
    app.auth.createUser(admin, "sk1", "pass1", Role::Storekeeper);
    Session stolen = app.auth.login("sk1", "pass1");
    app.auth.resetPassword(admin, "sk1", "pass2");
    EXPECT_FALSE(app.auth.resume(stolen.token).has_value());
    EXPECT_THROW(app.auth.login("sk1", "pass1"), UserError);
    EXPECT_NO_THROW(app.auth.login("sk1", "pass2"));
    EXPECT_TRUE(app.auth.resume(admin.token).has_value());
}

TEST_F(AuthTest, LockoutEndsAndSuccessResetsCounter) {
    app.auth.bootstrapAdmin("admin", "admin123");
    for (int i = 0; i < 4; ++i) EXPECT_THROW(app.auth.login("admin", "wrong"), UserError);
    EXPECT_NO_THROW(app.auth.login("admin", "admin123"));  // счётчик сброшен
    for (int i = 0; i < 4; ++i) EXPECT_THROW(app.auth.login("admin", "wrong"), UserError);
    EXPECT_NO_THROW(app.auth.login("admin", "admin123"));
    app.db.prepare("UPDATE users SET locked_until = ?").bind(1, timestampAfter(-1)).run();
    EXPECT_NO_THROW(app.auth.login("admin", "admin123"));  // срок блокировки истёк
}

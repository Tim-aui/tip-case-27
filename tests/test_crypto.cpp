#include "stockkeeper/crypto.h"
#include "stockkeeper/user.h"

#include <gtest/gtest.h>

using namespace sk;
using namespace sk::crypto;

namespace {
Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }
} // namespace

TEST(Crypto, Sha256KnownVectors) {
    EXPECT_EQ(toHex(sha256(bytes(""))), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(toHex(sha256(bytes("abc"))), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(toHex(sha256(bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"))),
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(Crypto, HmacSha256Rfc4231) {
    // RFC 4231, тест 2
    EXPECT_EQ(toHex(hmacSha256(bytes("Jefe"), bytes("what do ya want for nothing?"))),
              "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
}

TEST(Crypto, Pbkdf2Sha256Rfc7914) {
    // RFC 7914, раздел 11
    EXPECT_EQ(toHex(pbkdf2Sha256("passwd", bytes("salt"), 1, 64)),
              "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"
              "49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783");
}

TEST(Crypto, HexRoundTripAndConstantTimeCompare) {
    Bytes b = {0x00, 0x7f, 0xff};
    EXPECT_EQ(fromHex(toHex(b)), b);
    EXPECT_TRUE(constantTimeEquals("abc", "abc"));
    EXPECT_FALSE(constantTimeEquals("abc", "abd"));
    EXPECT_FALSE(constantTimeEquals("abc", "ab"));
}

TEST(User, PasswordIsSaltedHash) {
    User a, b;
    a.setPassword("secret1");
    b.setPassword("secret1");
    EXPECT_NE(a.passwordHash, "secret1");
    EXPECT_NE(a.salt, b.salt);                  // разные соли
    EXPECT_NE(a.passwordHash, b.passwordHash);  // → разные хеши
    EXPECT_TRUE(a.checkPassword("secret1"));
    EXPECT_FALSE(a.checkPassword("secret2"));
}

TEST(User, PermissionMatrix) {
    User sk, mgr, adm;
    sk.role = Role::Storekeeper;
    mgr.role = Role::Manager;
    adm.role = Role::Admin;
    EXPECT_TRUE(sk.can(Permission::StockOperations));
    EXPECT_FALSE(sk.can(Permission::ManageCatalog));
    EXPECT_TRUE(mgr.can(Permission::StockOperations));
    EXPECT_TRUE(mgr.can(Permission::ViewReports));
    EXPECT_FALSE(mgr.can(Permission::Administer));
    EXPECT_FALSE(adm.can(Permission::StockOperations));
    EXPECT_TRUE(adm.can(Permission::Administer));
    EXPECT_TRUE(adm.can(Permission::ViewStock));
}

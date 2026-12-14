#pragma once
/// @file crypto.h
/// Собственная реализация SHA-256, HMAC-SHA256 и PBKDF2 (NFR-5: хранение паролей).

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sk::crypto {

using Bytes = std::vector<std::uint8_t>;
using Digest = std::array<std::uint8_t, 32>;

/// Потоковый вычислитель SHA-256 (FIPS 180-4).
class Sha256 {
public:
    Sha256();
    void update(const std::uint8_t* data, std::size_t len);
    void update(const Bytes& data) { update(data.data(), data.size()); }
    Digest finish();

private:
    void block(const std::uint8_t* p);
    std::uint32_t h_[8];
    std::uint8_t buf_[64];
    std::size_t bufLen_ = 0;
    std::uint64_t total_ = 0;
};

Digest sha256(const Bytes& data);
Digest hmacSha256(const Bytes& key, const Bytes& message);
/// PBKDF2-HMAC-SHA256 (RFC 8018).
Bytes pbkdf2Sha256(const std::string& password, const Bytes& salt, std::uint32_t iterations, std::size_t length);

/// Криптографически случайные байты (std::random_device).
Bytes randomBytes(std::size_t n);
std::string toHex(const std::uint8_t* data, std::size_t n);
inline std::string toHex(const Bytes& b) { return toHex(b.data(), b.size()); }
inline std::string toHex(const Digest& d) { return toHex(d.data(), d.size()); }
Bytes fromHex(const std::string& hex);

/// Сравнение строк за постоянное время.
bool constantTimeEquals(const std::string& a, const std::string& b);

} // namespace sk::crypto

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  Digest — paketlerin ve macOS kod imzasının dosya özetleri
//
//  macOS kod imzası sayfa özetleri için SHA-256, uygulama paketinin eski
//  (v1) kaynak mührü için SHA-1 ister; CodeResources plist'i özetleri base64
//  yazar. Oyun paketi yalnız SHA-256 kullanır. Özet bir imza değildir.
// ══════════════════════════════════════════════════════════════════════════════
namespace Digest {

using Sha256 = std::array<std::uint8_t, 32>;
using Sha1 = std::array<std::uint8_t, 20>;

Sha256 sha256(const void* data, std::size_t size);
inline Sha256 sha256(const std::string& s) { return sha256(s.data(), s.size()); }
Sha1 sha1(const void* data, std::size_t size);
inline Sha1 sha1(const std::string& s) { return sha1(s.data(), s.size()); }

std::string base64(const std::uint8_t* data, std::size_t size);
std::string hex(const std::uint8_t* data, std::size_t size);

} // namespace Digest

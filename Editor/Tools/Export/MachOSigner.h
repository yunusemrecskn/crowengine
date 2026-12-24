#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  MachOSigner — macOS uygulamasını ad-hoc imzalar (her işletim sisteminde)
//
//  Godot'nun "Built-in (ad-hoc)" imzası gibi: Windows'ta dışa aktarılan Mac
//  oyunu da geçerli imzayla çıkar. Apple Silicon imzasız ya da mührü bozuk
//  kodu çalıştırmaz; Gatekeeper mührü bozuk uygulamaya "hasarlı" der. Bu
//  yüzden kopyalanan çalıştırıcının içeriği değişince (Info.plist, game.pak,
//  ikon, script modülü) bütün paket yeniden mühürlenir:
//
//    1. İç içe kod (Contents/Frameworks/*.dylib, MacOS/ altındaki yardımcılar)
//       tek tek imzalanır.
//    2. _CodeSignature/CodeResources: her kaynağın SHA-1 (v1) ve SHA-256 (v2)
//       özeti, iç içe kodun cdhash'i ve gereksinimi (codesign'ın kurallarıyla).
//    3. Ana çalıştırıcı: kod sayfalarının SHA-256 özetleri (arm64'te 16 KB,
//       x86_64'te 4 KB sayfa), Info.plist ve CodeResources özel yuvalarda.
//
//  Biçim: SuperBlob (0xfade0cc0) = CodeDirectory v0x20400 (ad-hoc bayrağı,
//  execSeg alanları) + boş gereksinim kümesi + boş CMS kabı — `codesign
//  --sign -` çıktısının aynısı. Evrensel (fat) dosyada her dilim ayrı
//  imzalanır ve dilimler hizalamalarıyla yeniden dizilir. Testler sonucu
//  macOS'ta `codesign --verify --deep --strict` ile doğrular.
// ══════════════════════════════════════════════════════════════════════════════
namespace MachOSigner {

using CdHash = std::array<std::uint8_t, 20>;

struct SliceHash {
    std::uint32_t cpuType = 0;
    CdHash cdhash{};
};

struct SignInput {
    std::string identifier;                    // kod kimliği (paket kimliği ya da dosya adı)
    const std::string* infoPlist = nullptr;    // ana çalıştırıcı: Info.plist baytları (yuva -1)
    const std::string* codeResources = nullptr;// ana çalıştırıcı: CodeResources baytları (yuva -3)
};

// İlk baytlar: 64 bit Mach-O ya da evrensel (fat) dosya mı?
bool isMachO(const std::string& head);

// Bellekteki Mach-O'yu (ince ya da evrensel) imzalar.
bool signBinary(std::string& binary, const SignInput& input, std::vector<SliceHash>& hashes,
                std::string& error);
bool signFile(const std::filesystem::path& file, const SignInput& input,
              std::vector<SliceHash>& hashes, std::string& error);

// Bütün paketi imzalar (yukarıdaki sıra). bundleId ana çalıştırıcının kimliği olur.
bool signBundle(const std::filesystem::path& app, const std::string& bundleId, std::string& error);

// Test ve öz denetim: her dilimin kod sayfası özetleri imzadakiyle aynı mı?
bool verifyBinary(const std::string& binary, std::vector<SliceHash>* hashes, std::string& error);

// Info.plist (XML) içindeki dizge değeri; yoksa boş.
std::string plistString(const std::string& xml, const std::string& key);

} // namespace MachOSigner

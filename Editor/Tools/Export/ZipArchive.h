#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  ZipArchive — dışa aktarmanın zip yazıcısı ve şablon kurulumunun okuyucusu
//
//  Yazıcı Unix izinlerini saklar (zip "made by" = UNIX): Mac uygulamasının
//  çalıştırıcısı Windows'ta paketlense de Mac'te açılınca çalıştırılabilir
//  kalır. Mach-O / betik başlıklı ya da (POSIX'te) çalıştırma izinli dosyalar
//  0755, diğerleri 0644 yazılır. Adlar UTF-8'dir; dış araç kullanılmaz
//  (Windows'un tar.exe'si Türkçe karakterli yolları açamaz).
//
//  Okuyucu: saklanan (0) ve deflate (8) girdiler, CRC denetimiyle. Güvensiz
//  adlar ("..", mutlak yol) girdiler listesine alınmaz.
// ══════════════════════════════════════════════════════════════════════════════
namespace ZipArchive {

// Klasörü "<klasör adı>/..." adlarıyla zip'e yazar.
bool writeFolder(const std::filesystem::path& zip, const std::filesystem::path& folder,
                 std::string& error);

// İlk baytlardan: Mach-O (ince/evrensel), ELF ya da "#!" betiği mi?
bool looksExecutable(const std::string& head);

struct Entry {
    std::string   name;              // '/' ayraçlı, göreli
    std::uint32_t mode = 0;          // Unix izinleri (yoksa 0)
    bool          directory = false;
    std::uint64_t size = 0;          // açılmış boyut
    // iç bilgiler
    std::uint16_t method = 0;
    std::uint32_t crc = 0;
    std::uint64_t compressedSize = 0;
    std::uint64_t localHeader = 0;
};

class Reader {
public:
    bool open(const std::filesystem::path& zip, std::string& error);
    const std::vector<Entry>& entries() const { return m_entries; }
    bool read(const Entry& entry, std::string& out, std::string& error) const;

private:
    std::string m_data;
    std::vector<Entry> m_entries;
};

} // namespace ZipArchive

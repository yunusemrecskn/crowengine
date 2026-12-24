#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  AppIcons — projenin PNG ikonundan platform ikonları (işletim sisteminden bağımsız)
//
//  macOS: AppIcon.icns (16–1024 px; büyükler PNG, 16/32 px ARGB — iconutil'in
//  yazdığı türlerle aynı). Windows: .exe'nin ikon grubu için PNG görüntüler
//  (Vista'dan beri her boyutta PNG kabul edilir). Ölçekleme önceden çarpılmış
//  alfayla yapılır: saydam kenarlarda koyu hale oluşmaz. Kaynak kare değilse
//  ortalanıp saydam kenarla kareye tamamlanır.
// ══════════════════════════════════════════════════════════════════════════════
namespace AppIcons {

struct Image {
    int size = 0;                        // kare: size × size
    std::vector<unsigned char> rgba;     // satır 0 = üst
};

// PNG'yi okur ve kareye tamamlar. Başarısızsa false (error doldurulur).
bool load(const std::filesystem::path& png, Image& out, std::string& error);
Image resized(const Image& source, int size);
std::string encodePng(const Image& image);

// Bütün boyutlarıyla .icns dosyasının baytları.
std::string makeIcns(const Image& source);

// Windows ikon grubu boyutları: 16, 24, 32, 48, 64, 128, 256 (PNG kodlu).
struct IconEntry { int size; std::string png; };
std::vector<IconEntry> windowsIcons(const Image& source);
std::string makeIco(const Image& source);

} // namespace AppIcons

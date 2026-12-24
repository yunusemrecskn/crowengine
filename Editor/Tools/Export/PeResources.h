#pragma once
#include "Editor/Tools/Export/AppIcons.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  PeResources — Windows .exe'nin kaynaklarını (ikon, sürüm bilgisi) yeniden yazar
//
//  Windows API'si (UpdateResource) yalnız Windows'ta vardır; Mac'te Windows
//  oyunu üretilirken de oyunun ikonu ve adı .exe'ye girmeli (Godot 4.3'ün
//  şablon düzenleyicisi gibi). Bu yüzden .rsrc bölümü dosyadan okunur,
//  ağaç (tür → ad → dil) bellekte değiştirilir ve yeniden dizilir:
//
//    • İkon: ilk ikon grubunun gösterdiği RT_ICON'lar silinir; 16–256 px PNG
//      görüntüler ve onları gösteren yeni grup yazılır (Gezgin bu grubu gösterir).
//    • Sürüm: RT_VERSION (VS_VERSIONINFO: dosya açıklaması = oyunun adı,
//      sürüm, özgün dosya adı) — Görev Yöneticisi ve Özellikler > Ayrıntılar.
//
//  .rsrc büyüyüp küçülebildiği için ardından gelen bölümler kaydırılır; bu
//  yalnız ardındaki bölüm .reloc ise güvenlidir (MSVC'nin dizilişi). Başka
//  düzende false döner ve dosya değişmez. Varsa Authenticode imzası atılır
//  (içerik değiştiği için geçersizdir). Paket bu işlemden SONRA eklenir.
// ══════════════════════════════════════════════════════════════════════════════
namespace PeResources {

struct VersionInfo {
    std::string title;      // FileDescription / ProductName
    std::string version;    // "1.2.3"
    std::string fileName;   // InternalName; OriginalFilename = fileName + ".exe"
};

// Bellekteki PE'yi değiştirir. icons boşsa ikon, version null ise sürüm dokunulmaz.
bool apply(std::string& pe, const std::vector<AppIcons::IconEntry>& icons,
           const VersionInfo* version, std::string& error);
bool applyFile(const std::filesystem::path& exe, const std::vector<AppIcons::IconEntry>& icons,
               const VersionInfo* version, std::string& error);

// Okuma (testler ve şablon sürümü için).
struct Resource {
    std::uint16_t type = 0;      // yalnız sayı kimlikli türler
    std::uint16_t id = 0;        // ad sayıysa; adlı kaynaklarda 0
    std::uint16_t language = 0;
    std::string data;
};
bool list(const std::string& pe, std::vector<Resource>& out, std::string& error);

// RT_VERSION'daki dosya sürümü ("5.2.0"); yoksa boş.
std::string fileVersion(const std::string& pe);
// StringFileInfo'daki bir değer (UTF-8'e çevrilmiş); yoksa boş.
std::string versionString(const std::string& pe, const std::string& key);

} // namespace PeResources

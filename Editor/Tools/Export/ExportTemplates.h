#pragma once
#include "RHI/RenderCaps.h"
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  ExportTemplates — dışa aktarma şablonları (Godot'nun "Export Templates"ı gibi)
//
//  Şablon = o platformun hazır oyun çalıştırıcısı: macOS için
//  CrowEnginePlayer.app, Windows için CrowEnginePlayer.exe + yanındaki DLL'ler.
//  Oyun için motor derlenmez; şablon kopyalanır, oyunun paketi eklenir. Bu
//  yüzden Mac'te Windows oyunu, Windows'ta Mac oyunu üretmek için yalnız o
//  platformun şablonu gerekir. Şablon motorla AYNI sürümde olmalıdır (paket
//  ve script ABI'si sürüme bağlıdır).
//
//  Arama sırası (find):
//    1. CROWENGINE_PLAYER ortam değişkeni (yalnız bu bilgisayarın platformu)
//    2. Kurulumla gelen: <motor verisi>/player/   (bu bilgisayarın platformu)
//       ya da <motor verisi>/export_templates/<platform>/ (paketleme öbür
//       platformun şablonunu kurulumun içine koyduysa: tools/package_mac.sh,
//       tools/windows/CrowEngine.ps1)
//    3. Kullanıcının kurduğu: <kullanıcı verisi>/export_templates/<sürüm>/<platform>/
//    4. Geliştirme derlemesinin çalıştırıcısı (bu bilgisayarın platformu)
//
//  Kurulum zip'ten yapılır: motorun paylaştığı şablon zip'i ("Şablonu paylaş")
//  ya da yayın sayfasındaki şablon/Windows sürüm zip'i. Zip'te
//  CrowEnginePlayer.app ya da CrowEnginePlayer.exe aranır; sürüm şablonun
//  kendisinden (Info.plist / .exe sürüm bilgisi) ya da version.txt'den okunur.
// ══════════════════════════════════════════════════════════════════════════════
namespace ExportTemplates {

enum class Source { None, Override, Bundled, Installed, Development };

struct Status {
    RenderPlatform platform = RenderPlatform::MacOS;
    Source source = Source::None;
    std::filesystem::path player;   // .app klasörü ya da .exe
    bool ok() const { return source != Source::None; }
};

// Desteklenen hedefler (macOS, Windows).
const std::vector<RenderPlatform>& platforms();
// Çalıştırıcının adı: CrowEnginePlayer.app / CrowEnginePlayer.exe.
const char* playerName(RenderPlatform platform);
// Arayüz ve dosya adlarındaki ad: "macOS" / "Windows".
const char* displayName(RenderPlatform platform);

Status find(RenderPlatform platform);
std::filesystem::path root();                                  // <kullanıcı verisi>/export_templates
std::filesystem::path installDirectory(RenderPlatform platform);// root/<sürüm>/<platform>

using Progress = std::function<void(const std::string&)>;

// Zip'ten kurar; bulunan platformlar installed'a yazılır. Sürüm motorunkiyle
// aynı değilse ya da zip'te şablon yoksa false.
bool install(const std::filesystem::path& zip, std::vector<RenderPlatform>& installed,
             std::string& error, const Progress& progress = {});
bool uninstall(RenderPlatform platform, std::string& error);

// Yayın sayfasından indirip kurar (curl; adres CMake'teki CROWENGINE_TEMPLATES_URL).
std::string downloadUrl(RenderPlatform platform);
bool download(RenderPlatform platform, std::vector<RenderPlatform>& installed, std::string& error,
              const Progress& progress = {});

// Bu bilgisayarın şablonunu başka bilgisayarda kurulabilecek zip'e yazar
// (CrowEngine-<sürüm>-templates-<platform>.zip).
bool pack(RenderPlatform platform, const std::filesystem::path& zip, std::string& error);
std::string packFileName(RenderPlatform platform);

} // namespace ExportTemplates

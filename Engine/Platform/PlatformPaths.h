#pragma once

#include <filesystem>
#include <string>

// Platform-specific process and bundle paths (macOS and Windows). Keeping
// these queries in one place keeps OS-specific code out of editor/runtime code.
namespace PlatformPaths {

// Absolute, normalized path of the currently running executable.  Returns an
// empty path only when the operating system query fails.
std::filesystem::path executablePath();

// Parent directory of executablePath(), or an empty path on failure.
std::filesystem::path executableDirectory();

// macOS .app: Contents/Resources when present.  Other layouts/platforms:
// executableDirectory().
std::filesystem::path resourceDirectory();

// Motorun kendi salt-okunur verileri (editör fontları, proje şablonları,
// script SDK'sı, oyun çalıştırıcısı). Paketlenmiş uygulamada
// <resourceDirectory>/engine; geliştirme derlemesinde kaynak ağacının kökü.
// CROWENGINE_DATA_DIR ortam değişkeni ikisini de geçersiz kılar. Bulunamazsa boş.
std::filesystem::path engineDataDirectory();

// Kullanıcıya ait yazılabilir klasörler (uygulama güncellense de korunur).
//   userDataDirectory  : ayarlar, son projeler    (macOS: ~/Library/Application Support/CrowEngine/CrowEngine)
//   cacheDirectory     : yeniden üretilebilir     (macOS: ~/Library/Caches/CrowEngine)
//   logDirectory       : günlük dosyaları         (macOS: ~/Library/Logs/CrowEngine)
//   documentsDirectory : kullanıcının Belgeler klasörü (yeni projelerin varsayılan yeri)
// appName boşsa "CrowEngine". Klasör yoksa oluşturulur; başarısızsa boş yol.
std::filesystem::path userDataDirectory(const std::string& appName = {});
std::filesystem::path cacheDirectory(const std::string& appName = {});
std::filesystem::path logDirectory(const std::string& appName = {});
std::filesystem::path documentsDirectory();

} // namespace PlatformPaths

#include "Editor/Tools/Export/ExportTemplates.h"
#include "Editor/Tools/Export/MachOSigner.h"
#include "Editor/Tools/Export/PeResources.h"
#include "Editor/Tools/Export/ZipArchive.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include "Platform/PlatformPaths.h"
#include "Platform/Process.h"
#include "Scene/ProjectSettings.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>

#ifndef CROWENGINE_TEMPLATES_URL
  #define CROWENGINE_TEMPLATES_URL ""
#endif

namespace fs = std::filesystem;

namespace ExportTemplates {
namespace {

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    for (std::size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
        s.replace(at, from.size(), to);
    return s;
}

std::string trimmed(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    return s.substr(start);
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isDll(const fs::path& p) {
    std::string x = p.extension().string();
    std::transform(x.begin(), x.end(), x.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return x == ".dll";
}

// Zip girdisini diske yazar (Unix çalıştırma izni korunur). Sembolik bağlantı
// kurulmaz: şablon paketleyici yalnız düz dosya yazar. Bağlantının hedefi zip'te
// serbesttir; sonraki bir girdi onun içinden şablon klasörünün dışına yazabilir.
bool extract(const ZipArchive::Reader& zip, const ZipArchive::Entry& entry, const fs::path& target,
             std::string& error) {
    std::error_code ec;
    if ((entry.mode & 0170000u) == 0120000u) {
        error = tr("Şablonda sembolik bağlantı var, kurulmadı: ") + entry.name;
        return false;
    }
    if (entry.directory) { fs::create_directories(target, ec); return !ec; }
    std::string data;
    if (!zip.read(entry, data, error)) return false;
    fs::create_directories(target.parent_path(), ec);
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) { error = tr("Yazılamadı: ") + target.u8string(); return false; }
    out.close();
#if !defined(_WIN32)
    if (entry.mode & 0111u)
        fs::permissions(target, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                        fs::perm_options::add, ec);
#endif
    return true;
}

// Hazırlanan klasörü kurulu şablonun yerine koyar. Eskisi ancak yenisi yerine
// oturunca silinir: olmazsa (dosya kullanımda) çalışan şablon yerinde kalır.
bool replaceDirectory(const fs::path& staged, const fs::path& final, std::string& error) {
    std::error_code ec, cleanup;
    auto failed = [&] {
        error = tr("Şablon yerleştirilemedi: ") + ec.message();
        fs::remove_all(staged, cleanup);
        return false;
    };
    fs::create_directories(final.parent_path(), ec);
    fs::path previous;
    if (fs::exists(final, ec)) {
        // Önceki güncellemeden silinemeyen bir artık kaldıysa başka ad.
        for (int i = 0; i < 10; ++i) {
            previous = final.parent_path() / fs::u8path("." + final.filename().u8string() + "-previous" + (i ? std::to_string(i) : ""));
            fs::remove_all(previous, cleanup);
            if (!fs::exists(previous, cleanup)) break;
        }
        ec.clear();
        fs::rename(final, previous, ec);
        if (ec) return failed();
    }
    fs::rename(staged, final, ec);
    if (ec) {
        if (!previous.empty()) fs::rename(previous, final, cleanup);
        return failed();
    }
    if (!previous.empty()) fs::remove_all(previous, cleanup);
    return true;
}

} // namespace

const std::vector<RenderPlatform>& platforms() {
    static const std::vector<RenderPlatform> list{ RenderPlatform::MacOS, RenderPlatform::Windows };
    return list;
}

const char* playerName(RenderPlatform platform) {
    return platform == RenderPlatform::MacOS ? "CrowEnginePlayer.app" : "CrowEnginePlayer.exe";
}

const char* displayName(RenderPlatform platform) { return RHI::platformName(platform); }

fs::path root() {
    const fs::path data = PlatformPaths::userDataDirectory();
    return data.empty() ? fs::path{} : data / "export_templates";
}

fs::path installDirectory(RenderPlatform platform) {
    const fs::path base = root();
    return base.empty() ? fs::path{} : base / ProjectSettings::engineVersion() / RHI::platformKey(platform);
}

Status find(RenderPlatform platform) {
    Status s;
    s.platform = platform;
    std::error_code ec;
    const bool host = platform == RHI::hostPlatform();
    if (host) {
        if (const char* overridden = std::getenv("CROWENGINE_PLAYER"); overridden && overridden[0]) {
            s.source = Source::Override;
            s.player = fs::u8path(overridden);
            return s;
        }
    }
    // Kurulumla gelen: bu platformun çalıştırıcısı player/'da; paketleme öbür
    // platformun şablonunu da koyduysa export_templates/<platform>/'da.
    if (const fs::path data = PlatformPaths::engineDataDirectory(); !data.empty()) {
        const fs::path bundled = host ? data / "player" / playerName(platform)
                                      : data / "export_templates" / RHI::platformKey(platform) / playerName(platform);
        if (fs::exists(bundled, ec)) { s.source = Source::Bundled; s.player = bundled; return s; }
    }
    if (const fs::path dir = installDirectory(platform); !dir.empty()) {
        const fs::path installed = dir / playerName(platform);
        if (fs::exists(installed, ec)) { s.source = Source::Installed; s.player = installed; return s; }
    }
#ifdef CROWENGINE_DEV_PLAYER
    if (host && fs::exists(CROWENGINE_DEV_PLAYER, ec)) {
        s.source = Source::Development;
        s.player = CROWENGINE_DEV_PLAYER;
    }
#endif
    return s;
}

bool install(const fs::path& zipPath, std::vector<RenderPlatform>& installed, std::string& error,
             const Progress& progress) {
    installed.clear();
    if (progress) progress(tr("Zip okunuyor..."));
    ZipArchive::Reader zip;
    if (!zip.open(zipPath, error)) return false;
    const auto& entries = zip.entries();

    // Şablonların kökleri ve sürüm dosyası.
    std::string macRoot, winRoot, versionText;
    std::size_t versionDepth = SIZE_MAX;
    for (const ZipArchive::Entry& e : entries) {
        if (macRoot.empty() && endsWith(e.name, "CrowEnginePlayer.app/Contents/Info.plist"))
            macRoot = e.name.substr(0, e.name.size() - std::string("Contents/Info.plist").size());
        if (winRoot.empty() && !e.directory && (e.name == "CrowEnginePlayer.exe" || endsWith(e.name, "/CrowEnginePlayer.exe")))
            winRoot = e.name.substr(0, e.name.size() - std::string("CrowEnginePlayer.exe").size());
        if (!e.directory && (e.name == "version.txt" || endsWith(e.name, "/version.txt"))) {
            const std::size_t depth = static_cast<std::size_t>(std::count(e.name.begin(), e.name.end(), '/'));
            if (depth < versionDepth) {
                std::string text, readError;
                if (zip.read(e, text, readError)) { versionText = trimmed(text); versionDepth = depth; }
            }
        }
    }
    if (macRoot.empty() && winRoot.empty()) {
        error = tr("Zip'te CrowEngine oyun çalıştırıcısı (CrowEnginePlayer.app ya da CrowEnginePlayer.exe) yok.");
        return false;
    }
    const std::string engine = ProjectSettings::engineVersion();
    auto checkVersion = [&](const char* what, std::string version) {
        if (version.empty()) version = versionText;
        if (version.empty()) {
            error = std::string(what) + tr(" şablonunun sürümü okunamadı.");
            return false;
        }
        if (version != engine) {
            error = std::string(what) + tr(" şablonu CrowEngine ") + version + tr(" için; bu editör ") + engine +
                    tr(". Aynı sürümün şablonunu kurun.");
            return false;
        }
        return true;
    };

    std::error_code ec;
    if (!macRoot.empty()) {
        std::string plist, version;
        for (const ZipArchive::Entry& e : entries)
            if (e.name == macRoot + "Contents/Info.plist" && zip.read(e, plist, error))
                version = MachOSigner::plistString(plist, "CFBundleShortVersionString");
        if (!checkVersion("macOS", version)) return false;
        if (progress) progress(tr("macOS şablonu kuruluyor..."));
        const fs::path final = installDirectory(RenderPlatform::MacOS);
        if (final.empty()) { error = tr("Kullanıcı veri klasörü bulunamadı."); return false; }
        const fs::path staged = final.parent_path() / ".macos-incoming";
        fs::remove_all(staged, ec);
        for (const ZipArchive::Entry& e : entries) {
            if (e.name.rfind(macRoot, 0) != 0 || e.name.size() == macRoot.size()) continue;
            const fs::path target = staged / playerName(RenderPlatform::MacOS) / fs::u8path(e.name.substr(macRoot.size()));
            if (!extract(zip, e, target, error)) { fs::remove_all(staged, ec); return false; }
        }
        if (!replaceDirectory(staged, final, error)) return false;
        installed.push_back(RenderPlatform::MacOS);
    }
    if (!winRoot.empty()) {
        std::string exe, version;
        for (const ZipArchive::Entry& e : entries)
            if (e.name == winRoot + "CrowEnginePlayer.exe" && zip.read(e, exe, error))
                version = PeResources::fileVersion(exe);
        if (!checkVersion("Windows", version)) return false;
        if (progress) progress(tr("Windows şablonu kuruluyor..."));
        const fs::path final = installDirectory(RenderPlatform::Windows);
        if (final.empty()) { error = tr("Kullanıcı veri klasörü bulunamadı."); return false; }
        const fs::path staged = final.parent_path() / ".windows-incoming";
        fs::remove_all(staged, ec);
        for (const ZipArchive::Entry& e : entries) {
            if (e.directory || e.name.rfind(winRoot, 0) != 0) continue;
            const std::string rel = e.name.substr(winRoot.size());
            if (rel.find('/') != std::string::npos) continue;   // yalnız çalıştırıcının yanındakiler
            if (rel != "CrowEnginePlayer.exe" && !isDll(fs::u8path(rel))) continue;
            if (!extract(zip, e, staged / fs::u8path(rel), error)) { fs::remove_all(staged, ec); return false; }
        }
        if (!replaceDirectory(staged, final, error)) return false;
        installed.push_back(RenderPlatform::Windows);
    }
    return true;
}

bool uninstall(RenderPlatform platform, std::string& error) {
    std::error_code ec;
    const fs::path dir = installDirectory(platform);
    if (dir.empty()) return true;
    fs::remove_all(dir, ec);
    if (ec) { error = tr("Şablon silinemedi: ") + ec.message(); return false; }
    fs::remove(dir.parent_path(), ec);   // sürüm klasörü boşaldıysa
    return true;
}

std::string downloadUrl(RenderPlatform platform) {
    const std::string pattern = CROWENGINE_TEMPLATES_URL;
    if (pattern.empty()) return {};
    return replaceAll(replaceAll(pattern, "{version}", ProjectSettings::engineVersion()),
                      "{platform}", displayName(platform));
}

std::string packFileName(RenderPlatform platform) {
    return std::string("CrowEngine-") + ProjectSettings::engineVersion() + "-templates-" + displayName(platform) + ".zip";
}

bool download(RenderPlatform platform, std::vector<RenderPlatform>& installed, std::string& error,
              const Progress& progress) {
    const std::string url = downloadUrl(platform);
    if (url.empty()) { error = tr("Bu derlemede şablon indirme adresi yok."); return false; }
    const fs::path cache = PlatformPaths::cacheDirectory();
    if (cache.empty()) { error = tr("Önbellek klasörü bulunamadı."); return false; }
    const fs::path file = cache / ("download-" + packFileName(platform));
    std::error_code ec;
    fs::remove(file, ec);
    if (progress) progress(tr("İndiriliyor: ") + url);
#if defined(_WIN32)
    const std::string curl = "curl.exe";      // Windows 10 1803+ ile gelir
#else
    const std::string curl = "/usr/bin/curl";
#endif
    std::string output;
    const int code = Process::capture({ curl, "-fsSL", "--max-time", "900", "-o", file.string(), url }, output);
    if (code != 0 || !fs::is_regular_file(file, ec)) {
        fs::remove(file, ec);
        error = tr("İndirilemedi: ") + url + (output.empty() ? std::string() : " — " + trimmed(output)) +
                tr(" (Yayın sayfasında bu sürümün şablon paketi olmayabilir; şablonu zip dosyasından kurabilirsiniz.)");
        return false;
    }
    const bool ok = install(file, installed, error, progress);
    fs::remove(file, ec);
    return ok;
}

bool pack(RenderPlatform platform, const fs::path& zip, std::string& error) {
    const Status status = find(platform);
    if (!status.ok()) { error = std::string(displayName(platform)) + tr(" şablonu yok."); return false; }
    const fs::path cache = PlatformPaths::cacheDirectory();
    if (cache.empty()) { error = tr("Önbellek klasörü bulunamadı."); return false; }
    const fs::path work = cache / "template-pack";
    const fs::path top = work / "templates";
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(top / RHI::platformKey(platform), ec);
    if (!FileUtil::writeFileAtomically(top / "version.txt", std::string(ProjectSettings::engineVersion()) + "\n", &error))
        return false;
    if (platform == RenderPlatform::MacOS) {
        fs::copy(status.player, top / "macos" / playerName(platform),
                 fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    } else {
        fs::copy_file(status.player, top / "windows" / playerName(platform), ec);
        for (const auto& e : fs::directory_iterator(status.player.parent_path(), ec)) {
            if (!e.is_regular_file() || !isDll(e.path()) || e.path().filename() == "GameScripts.dll") continue;
            std::error_code copyEc;
            fs::copy_file(e.path(), top / "windows" / e.path().filename(), copyEc);
            if (copyEc) { ec = copyEc; break; }
        }
    }
    if (ec) { error = tr("Şablon kopyalanamadı: ") + ec.message(); fs::remove_all(work, ec); return false; }
    const bool ok = ZipArchive::writeFolder(zip, top, error);
    fs::remove_all(work, ec);
    return ok;
}

} // namespace ExportTemplates

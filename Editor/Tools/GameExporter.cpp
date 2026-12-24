#include "Editor/Tools/GameExporter.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/Content/EditableText.h"
#include "Editor/Tools/AtlasBuilder.h"
#include "Editor/Tools/Export/AppIcons.h"
#include "Editor/Tools/Export/ExportTemplates.h"
#include "Editor/Tools/Export/MachOSigner.h"
#include "Editor/Tools/Export/PeResources.h"
#include "Editor/Tools/Export/ZipArchive.h"
#include "Editor/Content/AssetTypes.h"
#include "Core/FileUtil.h"
#include "Core/Log.h"
#include "Platform/PlatformPaths.h"
#include "Platform/Process.h"
#include "Core/VirtualFS.h"
#include "Renderer/ShaderPackage.h"
#include "Systems/GPUParticles.h"
#include "Gameplay/ScriptModule.h"
#include "Editor/Tools/ScriptBuilder.h"
#include "Scene/ProjectSettings.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

// ════════════════════════════════════════════════════════════════════════════
std::string GameExporter::selfExePath() {
    return PlatformPaths::executablePath().string();
}

fs::path GameExporter::playerTemplate() {
    return ExportTemplates::find(RHI::hostPlatform()).player;
}

namespace {

// ── kopyalanacak varlık uzantıları (küçük harf) ─────────────────────────────
bool isAssetExt(std::string ext) {
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // Editörün tanıdığı türlerle aynı liste (Editor/Content/AssetTypes.h): editörde
    // çalışan dosya dışa aktarılan oyunda da bulunur.
    return AssetTypes::isGameAsset(ext);
}

// ── atlanacak geliştirme klasörleri ─────────────────────────────────────────
bool isSkippedDir(const std::string& name) {
    static const std::set<std::string> skip = {
        "build", "x64", "debug", "release", ".vs", ".git", ".vscode",
        "vendor", "docs", "tests", "export", "node_modules", "__pycache__",
        ".editor_play",   // editörün Oynat modu geçici klasörü
        ".crowengine",      // script derleme çıktısı ve yedekler
        "dist", ".github", "tools", "scripts",
    };
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return skip.count(lower) > 0;
}

bool isSkippedFile(const std::string& name) {
    static const std::set<std::string> skip = {
        "game_boot.json", "imgui.ini", ".editor_play_tmp.json",
        "vcpkg.json", "vcpkg-configuration.json", "CMakePresets.json",
        "CMakeUserPresets.json", "compile_commands.json", "CMakeLists.txt",
    };
    return skip.count(name) > 0 || (!name.empty() && name[0] == '.');
}

// Gizli bilgi taşıyabilecek bilinen dosyalar (Steam AppID ve anahtarı, hizmet
// hesabı). Hiçbir pakete girmez; atlanan her dosya dışa aktarma günlüğüne yazılır.
bool isSecretFile(const std::string& name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower == "steam_appid.txt" || lower == "steam_api_key.txt" ||
           lower == "credentials.json" || lower == "secrets.json" || lower == "service-account.json";
}

std::string xmlEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += c;
        }
    }
    return out;
}

// Dosya adı olarak güvenli: yol ayraçları ve denetim karakterleri atılır.
std::string safeFileName(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|' || static_cast<unsigned char>(c) < 0x20)
            continue;
        out += c;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && (out.front() == ' ' || out.front() == '.')) out.erase(out.begin());
    return out;
}

void progress(const ExportOptions& opt, const std::string& line) {
    LOG_INFO("Dışa aktarma: " << line);
    if (opt.onLine) opt.onLine(line);
}

std::string makeInfoPlist(const std::string& executable, const std::string& name,
                          const std::string& bundleId, const std::string& version,
                          const std::string& minSystem, bool hasIcon) {
    std::ostringstream p;
    p << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
         "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
      << "<plist version=\"1.0\">\n<dict>\n";
    auto kv = [&](const char* k, const std::string& v) {
        p << "    <key>" << k << "</key>\n    <string>" << xmlEscape(v) << "</string>\n";
    };
    kv("CFBundleDevelopmentRegion", "tr");
    kv("CFBundleDisplayName", name);
    kv("CFBundleName", name);
    kv("CFBundleExecutable", executable);
    kv("CFBundleIdentifier", bundleId);
    kv("CFBundleInfoDictionaryVersion", "6.0");
    kv("CFBundlePackageType", "APPL");
    kv("CFBundleShortVersionString", version);
    kv("CFBundleVersion", version);
    if (!minSystem.empty()) kv("LSMinimumSystemVersion", minSystem);
    kv("LSApplicationCategoryType", "public.app-category.games");
    kv("NSPrincipalClass", "NSApplication");
    if (hasIcon) kv("CFBundleIconFile", "AppIcon");
    p << "    <key>NSHighResolutionCapable</key>\n    <true/>\n"
      << "    <key>NSSupportsAutomaticGraphicsSwitching</key>\n    <true/>\n"
      << "</dict>\n</plist>\n";
    return p.str();
}

bool isDll(const fs::path& p) {
    std::string x = p.extension().string();
    std::transform(x.begin(), x.end(), x.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return x == ".dll";
}

// Hedef platformun script modülünün adı (GameScripts.dylib / GameScripts.dll).
const char* moduleName(RenderPlatform platform) {
    return platform == RenderPlatform::MacOS ? "GameScripts.dylib" : "GameScripts.dll";
}

// Modül bu motor sürümüyle ve tam olarak projenin şimdiki script'lerinden mi
// derlenmiş? Dosya zamanları değil içerik özetleri karşılaştırılır: silinen
// script'i zaman göstermez, kopyalanan projede zamanlar anlamsızdır.
bool freshModule(const fs::path& candidate, const fs::path& projectRoot) {
    return ScriptBuilder::moduleCompatible(candidate) &&
           ScriptBuilder::moduleMatchesInputs(candidate, projectRoot);
}

// İlk baytlar hedefin modül biçimi mi (Mach-O / PE)?
bool moduleFormat(const fs::path& module, RenderPlatform platform) {
    std::ifstream in(module, std::ios::binary);
    char head[4] = {};
    in.read(head, 4);
    if (in.gcount() < 4) return false;
    if (platform == RenderPlatform::Windows) return head[0] == 'M' && head[1] == 'Z';
    return MachOSigner::isMachO(std::string(head, 4));
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════
bool GameExporter::writeZip(const fs::path& zipPath, const fs::path& folder, std::string& error) {
    return ZipArchive::writeFolder(zipPath, folder, error);
}

// ════════════════════════════════════════════════════════════════════════════
std::vector<std::pair<std::string, fs::path>>
GameExporter::collectAssets(const fs::path& projectRoot, const fs::path& excludeDir, std::string* error,
                            bool sealed) {
    std::vector<std::pair<std::string, fs::path>> out;
    std::error_code ec;
    if (error) error->clear();
    // Mühürlü pakette her girdi gerçek bir dosyadır; sembolik bağlantı ve
    // okunamayan klasör hatadır. Normal dışa aktarma bağlantılı dosyaları
    // izler ve okunamayan klasörü atlar. Taramayı yarıda kesen başka bir hata
    // iki kipte de bildirilir: eksik bir varlık listesi sessizce dönmez.
    const auto options = sealed ? fs::directory_options::none : fs::directory_options::skip_permission_denied;
    for (auto it = fs::recursive_directory_iterator(projectRoot, options, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::path& p = it->path();
        const std::string fname = p.filename().u8string();
        std::error_code entryEc;
        if (sealed) {
            const auto status = it->symlink_status(entryEc);
            if (entryEc) { ec = entryEc; break; }
            if (fs::is_symlink(status)) {
                if (isSkippedFile(fname) || isSkippedDir(fname)) continue;
                if (error) *error = "Paket girdisi sembolik bağlantı olamaz: " + p.u8string();
                return {};
            }
        }
        if (it->is_directory(entryEc)) {
            const fs::path pc = fs::weakly_canonical(p, entryEc);
            if (entryEc && sealed) { ec = entryEc; break; }
            const bool insideOut = !excludeDir.empty() && !entryEc && FileUtil::isInside(pc, excludeDir);
            if (isSkippedDir(fname) || (!fname.empty() && fname[0] == '.') || insideOut)
                it.disable_recursion_pending();
            continue;
        }
        if (entryEc && sealed) { ec = entryEc; break; }
        const bool regular = it->is_regular_file(entryEc);
        if (entryEc && sealed) { ec = entryEc; break; }
        if (!regular || isSkippedFile(fname) || !isAssetExt(p.extension().u8string())) continue;
        const fs::path rel = p.lexically_relative(projectRoot);
        if (rel.empty()) continue;
        out.emplace_back(rel.generic_u8string(), p);
    }
    if (ec) {
        if (error) *error = "Varlık klasörü okunamadı: " + ec.message();
        return {};
    }
    std::sort(out.begin(), out.end());
    return out;
}

GameExporter::ScriptPlan GameExporter::scriptPlan(const fs::path& projectRoot, RenderPlatform platform,
                                                  fs::path* module) {
    const std::vector<fs::path> sources = ScriptBuilder::findSources(projectRoot);
    if (sources.empty()) return ScriptPlan::None;
    if (platform == RHI::hostPlatform()) return ScriptPlan::Build;
    for (ScriptBuilder::Config config : { ScriptBuilder::Config::Release, ScriptBuilder::Config::Debug }) {
        const fs::path candidate = ScriptBuilder::buildDirectory(projectRoot, config) / moduleName(platform);
        if (!freshModule(candidate, projectRoot) || !moduleFormat(candidate, platform)) continue;
        if (module) *module = candidate;
        return ScriptPlan::Prebuilt;
    }
    return ScriptPlan::Missing;
}

ExportOptions GameExporter::optionsFromProject(const std::string& projectRoot, const ProjectInfo& info,
                                               RenderPlatform platform) {
    ExportOptions o;
    o.platform = platform;
    o.projectRoot = projectRoot;
    o.exeName = info.name;
    o.scene = ProjectSettings::resolveStartScene(projectRoot);
    o.title = info.game.title.empty() ? info.name : info.game.title;
    o.width = info.game.width;
    o.height = info.game.height;
    o.fullscreen = info.game.fullscreen;
    o.version = info.game.version.empty() ? "1.0.0" : info.game.version;
    o.bundleId = info.game.bundleId;
    o.icon = info.game.icon;
    o.language = info.game.language.empty() ? "auto" : info.game.language;
    o.renderer = info.game.renderers[platform];   // paket bu platform için: onun seçimi
    o.scriptUnits = info.layers.scriptUnits;
    o.interpolation = info.layers.interpolation;
    o.audio = info.audio;
    o.screen = info.game.screenScaling();
    o.windowWidth = info.game.windowWidth;
    o.windowHeight = info.game.windowHeight;
    return o;
}

namespace {
// Build beside the destination, then publish. A late pack/sign/zip failure
// must not remove the user's last working export. Backups also allow rollback
// if publishing one of the two artifacts fails.
struct ExportStage {
    fs::path path;
    bool keep = false;
    ~ExportStage() { if (!keep && !path.empty()) { std::error_code ec; fs::remove_all(path, ec); } }
    bool create(const fs::path& out, std::string& error) {
        static std::atomic<unsigned> next{0};
        for (int i = 0; i < 64; ++i) {
            const auto candidate = out / (".crowengine-export-" + std::to_string(Process::currentId()) +
                                           "-" + std::to_string(next.fetch_add(1)));
            std::error_code ec;
            if (fs::create_directory(candidate, ec)) { path = candidate; return true; }
            if (ec && ec != std::errc::file_exists) break;
        }
        error = tr("Geçici dışa aktarma klasörü oluşturulamadı.");
        return false;
    }
    bool publish(const fs::path& out, const std::vector<fs::path>& artifacts, std::string& error) {
        struct Entry { fs::path source, target, backup; bool saved = false, installed = false; };
        std::vector<Entry> entries;
        for (const auto& source : artifacts)
            entries.push_back({source, out / source.filename(), path / ("previous-" + std::to_string(entries.size()))});
        std::error_code ec;
        for (auto& entry : entries) {
            if (fs::exists(entry.target, ec)) {
                if (fs::is_directory(entry.target, ec) != fs::is_directory(entry.source, ec)) {
                    error = tr("Hedef türü farklı: ") + entry.target.u8string();
                    break;
                }
                fs::rename(entry.target, entry.backup, ec);
                if (ec) { error = tr("Eski çıktı korunamadı: ") + ec.message(); break; }
                entry.saved = true;
            }
            fs::rename(entry.source, entry.target, ec);
            if (ec) { error = tr("Yeni çıktı yerleştirilemedi: ") + ec.message(); break; }
            entry.installed = true;
        }
        if (error.empty()) return true;
        for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
            if (it->installed) fs::rename(it->target, it->source, ec);
            if (it->saved) {
                fs::rename(it->backup, it->target, ec);
                if (ec) { keep = true; error += tr(" — Yedek korundu: ") + it->backup.u8string(); }
            }
        }
        return false;
    }
};

// Script modülü: hedef bu sistemse Release derlenir; başka sistem için o
// sistemde derlenmiş, kaynaklardan yeni bir modül aranır (çapraz derleme yok:
// Mac kodu Apple'ın SDK'sını, Windows kodu MSVC'yi ister).
bool prepareScripts(const ExportOptions& opt, const fs::path& projectRoot, fs::path& module,
                    ExportReport& rep, std::string& err) {
    const std::vector<fs::path> sources = ScriptBuilder::findSources(projectRoot);
    if (sources.empty()) return true;
    if (opt.platform == RHI::hostPlatform()) {
        if (!ScriptBuilder::supported()) return true;
        progress(opt, tr("Script'ler derleniyor (Release)..."));
        ScriptBuilder::Request request;
        request.projectRoot = projectRoot;
        request.config = ScriptBuilder::Config::Release;
        const ScriptBuilder::Result built = ScriptBuilder::build(request, opt.onLine);
        if (built.ok) {
            module = built.module;
        } else if (built.toolchainMissing) {
            // Derleyici yok: kaynaklardan yeni hazır modül (şablonla gelen) varsa o.
            const fs::path prebuilt = ScriptBuilder::defaultModulePath(projectRoot, ScriptBuilder::Config::Debug);
            if (!freshModule(prebuilt, projectRoot)) { err = built.error; return false; }
            progress(opt, tr("Derleyici yok: hazır derlenmiş script modülü kullanılıyor."));
            module = prebuilt;
        } else {
            err = tr("Script'ler derlenemedi: ") + built.error;
            return false;
        }
        rep.scripts = true;
        return true;
    }
    fs::path candidate;
    if (GameExporter::scriptPlan(projectRoot, opt.platform, &candidate) == GameExporter::ScriptPlan::Prebuilt) {
        progress(opt, std::string(tr("Script'ler: ")) + ExportTemplates::displayName(opt.platform) +
                      tr(" için önceden derlenmiş modül kullanılıyor (") +
                      candidate.lexically_relative(projectRoot).generic_u8string() + ")");
        module = candidate;
        rep.scripts = true;
        rep.prebuiltScripts = true;
        return true;
    }
    err = opt.platform == RenderPlatform::MacOS
        ? tr("Bu projenin C++ script'leri var. macOS için script yalnız bir Mac'te derlenebilir "
             "(Apple'ın SDK'sı başka sistemde kullanılamaz). Projeyi bir kez Mac'teki CrowEngine'de açıp "
             "script'leri derleyin: modül proje klasörüne (.crowengine/build) yazılır ve projeyle taşınır. "
             "Sonra buradan dışa aktarın.")
        : tr("Bu projenin C++ script'leri var. Windows için script yalnız Windows'ta (Visual Studio "
             "derleyicisiyle) derlenebilir. Projeyi bir kez Windows'taki CrowEngine'de açıp script'leri "
             "derleyin: modül proje klasörüne (.crowengine/build) yazılır ve projeyle taşınır. Sonra buradan "
             "dışa aktarın.");
    return false;
}

// Bir platformun çıktısını hazırlayan adımların ortak girdileri.
struct Build {
    const ExportOptions& opt;
    std::string appName;
    fs::path out;          // geçici (stage) klasör
    fs::path publishOut;   // kullanıcının seçtiği hedef
    fs::path player;       // şablon (.app / .exe)
    fs::path iconPng;      // boşsa şablonun ikonu kalır
    fs::path scriptModule; // boşsa script yok
    const std::vector<PakWriter::Entry>& entries;
    ExportReport& rep;
};

// ── macOS: şablondan .app, Info.plist, ikon, paket, imza, zip ──────────────
bool buildMac(Build& b, std::string& err) {
    std::error_code ec;
    const ExportOptions& opt = b.opt;
    const fs::path app = b.out / fs::u8path(b.appName + ".app");
    const fs::path previousApp = b.publishOut / app.filename();
    // Yalnız daha önce bizim ürettiğimiz bir uygulamanın üstüne yazılır.
    if (fs::exists(previousApp, ec) && !fs::exists(previousApp / "Contents" / "Info.plist", ec)) {
        err = tr("Hedefte aynı adlı başka bir dosya var: ") + previousApp.u8string();
        return false;
    }
    progress(opt, tr("Uygulama hazırlanıyor..."));
    fs::copy(b.player, app, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    if (ec) { err = tr("Oyun çalıştırıcısı kopyalanamadı: ") + ec.message(); return false; }

    const fs::path contents = app / "Contents";
    fs::create_directories(contents / "Resources", ec);
    std::string templatePlist;
    FileUtil::readFile(b.player / "Contents" / "Info.plist", templatePlist);
    const std::string templateExe = MachOSigner::plistString(templatePlist, "CFBundleExecutable");
    const std::string minSystem = MachOSigner::plistString(templatePlist, "LSMinimumSystemVersion");
    const fs::path exeFrom = contents / "MacOS" / fs::u8path(templateExe.empty() ? "CrowEnginePlayer" : templateExe);
    const fs::path exeTo = contents / "MacOS" / fs::u8path(b.appName);
    if (exeFrom != exeTo) {
        fs::rename(exeFrom, exeTo, ec);
        if (ec) { err = tr("Çalıştırıcı adlandırılamadı: ") + ec.message(); return false; }
    }

    bool hasIcon = fs::exists(contents / "Resources" / "AppIcon.icns", ec);
    if (!b.iconPng.empty()) {
        progress(opt, tr("İkon hazırlanıyor..."));
        AppIcons::Image image;
        if (!AppIcons::load(b.iconPng, image, err)) return false;
        if (!FileUtil::writeFileAtomically(contents / "Resources" / "AppIcon.icns", AppIcons::makeIcns(image), &err))
            return false;
        hasIcon = true;
    }
    const std::string bundleId = opt.bundleId.empty()
        ? "com.crowengine." + ProjectSettings::slug(b.appName) : opt.bundleId;
    if (!FileUtil::writeFileAtomically(contents / "Info.plist",
            makeInfoPlist(b.appName, opt.title.empty() ? b.appName : opt.title, bundleId,
                          opt.version.empty() ? "1.0.0" : opt.version, minSystem, hasIcon), &err))
        return false;

    progress(opt, tr("Varlıklar paketleniyor (") + std::to_string(b.rep.assets) + " dosya)...");
    if (!PakWriter::write(contents / "Resources" / "game.pak", b.entries, err, false, &b.rep.packBytes)) {
        err = tr("Paket yazılamadı: ") + err;
        return false;
    }
    if (!b.scriptModule.empty()) {
        fs::create_directories(contents / "Frameworks", ec);
        fs::copy_file(b.scriptModule, contents / "Frameworks" / "GameScripts.dylib",
                      fs::copy_options::overwrite_existing, ec);
        if (ec) { err = tr("Script modülü kopyalanamadı: ") + ec.message(); return false; }
    }

    // Ad-hoc imza (her sistemde aynı imzalayıcı): Apple Silicon imzasız kodu
    // çalıştırmaz; içerik değiştiği için bütün paket yeniden mühürlenir.
    progress(opt, tr("İmzalanıyor..."));
    if (!MachOSigner::signBundle(app, bundleId, err)) {
        err = tr("Uygulama imzalanamadı: ") + err;
        return false;
    }
    b.rep.app = app;

    // Mac dışında .app klasörü çalıştırma iznini taşıyamaz: paylaşılacak olan zip'tir.
    if (opt.zip || RHI::hostPlatform() != RenderPlatform::MacOS) {
        progress(opt, tr("Paylaşım dosyası (.zip) hazırlanıyor..."));
        const fs::path zip = b.out / fs::u8path(b.appName + "-macOS.zip");
        if (!ZipArchive::writeFolder(zip, app, err)) { err = tr("Zip oluşturulamadı: ") + err; return false; }
        b.rep.zip = zip;
    }
    return true;
}

// ── Windows: <Ad>/<Ad>.exe (kaynaklar + sonuna paket) ve DLL'ler, zip ──────
bool buildWindows(Build& b, std::string& err) {
    std::error_code ec;
    const ExportOptions& opt = b.opt;
    const fs::path gameDir = b.out / fs::u8path(b.appName);
    const fs::path previousGame = b.publishOut / gameDir.filename();
    if (fs::exists(previousGame, ec) && !fs::is_directory(previousGame, ec)) {
        err = tr("Hedefte aynı adlı bir dosya var: ") + previousGame.u8string();
        return false;
    }
    if (fs::is_directory(previousGame, ec)) {
        fs::copy(previousGame, gameDir, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
        if (ec) { err = tr("Eski çıktı kopyalanamadı: ") + ec.message(); return false; }
    }
    fs::create_directories(gameDir, ec);
    const fs::path exeDst = gameDir / fs::u8path(b.appName + ".exe");
    progress(opt, tr("Uygulama hazırlanıyor..."));
    fs::copy_file(b.player, exeDst, fs::copy_options::overwrite_existing, ec);
    if (ec) { err = tr("Çalıştırıcı kopyalanamadı: ") + ec.message(); return false; }

    // İkon ve sürüm bilgisi .exe'nin kaynaklarına; paket sona eklenmeden ÖNCE.
    {
        std::vector<AppIcons::IconEntry> icons;
        if (!b.iconPng.empty()) {
            progress(opt, tr("İkon hazırlanıyor..."));
            AppIcons::Image image;
            std::string iconError;
            if (AppIcons::load(b.iconPng, image, iconError)) icons = AppIcons::windowsIcons(image);
            else progress(opt, tr("Uyarı: ") + iconError + tr(" (motorun ikonu kullanılacak)"));
        }
        PeResources::VersionInfo version{ opt.title.empty() ? b.appName : opt.title,
                                          opt.version.empty() ? "1.0.0" : opt.version, b.appName };
        std::string resourceError;
        if (!PeResources::applyFile(exeDst, icons, &version, resourceError))
            progress(opt, tr("Uyarı: ikon ve sürüm bilgisi yazılamadı: ") + resourceError);
    }
    // Çalıştırıcının yanındaki DLL'ler: motor (CrowEngineCore.dll), SDL2, Box2D...
    for (const auto& e : fs::directory_iterator(b.player.parent_path(), ec)) {
        if (!e.is_regular_file() || !isDll(e.path())) continue;
        if (e.path().filename() == "GameScripts.dll") continue;
        std::error_code copyEc;
        fs::copy_file(e.path(), gameDir / e.path().filename(), fs::copy_options::overwrite_existing, copyEc);
        if (copyEc) {
            err = tr("DLL kopyalanamadı: ") + e.path().filename().u8string() + " — " + copyEc.message();
            return false;
        }
    }
    progress(opt, tr("Varlıklar paketleniyor (") + std::to_string(b.rep.assets) + " dosya)...");
    if (!PakWriter::write(exeDst, b.entries, err, /*append=*/true, &b.rep.packBytes)) {
        err = tr("Paket yazılamadı: ") + err;
        return false;
    }
    if (!b.scriptModule.empty()) {
        fs::copy_file(b.scriptModule, gameDir / "GameScripts.dll", fs::copy_options::overwrite_existing, ec);
        if (ec) { err = tr("Script modülü kopyalanamadı: ") + ec.message(); return false; }
    } else {
        fs::remove(gameDir / "GameScripts.dll", ec);   // eski dışa aktarmadan kalan
    }
    b.rep.app = exeDst;

    if (opt.zip) {
        progress(opt, tr("Paylaşım dosyası (.zip) hazırlanıyor..."));
        const fs::path zip = b.out / fs::u8path(b.appName + "-Windows.zip");
        if (!ZipArchive::writeFolder(zip, gameDir, err)) { err = tr("Zip oluşturulamadı: ") + err; return false; }
        b.rep.zip = zip;
    }
    return true;
}

// Normal dışa aktarma ve statik yayın sürümü aynı sahne, atlas ve açılış
// verisini kullanır. Script derlemesi ve platforma özgü paketleme ayrıdır.
bool makePackEntries(const ExportOptions& opt, const fs::path& projectRoot, const fs::path& outCanon,
                     const std::string& bootScene, const fs::path& iconPng, bool sealed,
                     std::vector<PakWriter::Entry>& entries, ExportReport& rep, std::string& err) {
    auto assets = GameExporter::collectAssets(projectRoot, outCanon, &err, sealed);
    if (!err.empty()) return false;
    assets.erase(std::remove_if(assets.begin(), assets.end(), [&](const auto& asset) {
        if (!isSecretFile(fs::u8path(asset.first).filename().u8string())) return false;
        progress(opt, tr("Pakete alınmadı (gizli bilgi taşıyabilir): ") + asset.first);
        return true;
    }), assets.end());
    if (sealed) {
        assets.erase(std::remove_if(assets.begin(), assets.end(), [](const auto& asset) {
            return asset.first == "project.json" || asset.first == "template.json";
        }), assets.end());
    }
    if (std::none_of(assets.begin(), assets.end(), [&](const auto& asset) { return asset.first == bootScene; })) {
        err = tr("Başlangıç sahnesi proje içinde bulunamadı.");
        return false;
    }
    for (const auto& [relative, path] : assets) {
        if (!AssetTypes::isTranslationTable(fs::u8path(relative))) continue;
        std::string text;
        if (!FileUtil::readFile(path, text)) {
            err = tr("Dosya okunamadı: ") + relative;
            return false;
        }
        const auto issue = Localization::checkTable(Localization::parseCsv(text));
        if (issue.code != Localization::TableIssue::Ok) {
            err = relative + " — " + EditableText::tableError(issue);
            return false;
        }
    }
    AtlasBuilder::Result atlas;
    if (opt.atlas) {
        progress(opt, tr("Sprite atlası hazırlanıyor..."));
        std::string atlasError;
        if (!AtlasBuilder::build(projectRoot, assets, atlas, atlasError)) {
            err = tr("Sprite atlası kurulamadı: ") + atlasError;
            return false;
        }
    }
    auto bakeShader = [&](const std::string& name, const std::string& source) {
        std::string cooked;
        if (!ShaderPackage::bake(source, opt.platform == RenderPlatform::MacOS, cooked, err)) {
            err = name + ": " + err;
            return false;
        }
        entries.push_back({ name, {}, std::move(cooked) });
        return true;
    };
    if (sealed) {
        // Yayın oyuncusu GPU parçacık programını yalnız paketten okur.
        if (!ShaderCompiler::available()) {
            err = tr("Mühürlü paket shader derleyicisi ister; bu editör onsuz derlenmiş.");
            return false;
        }
        if (!bakeShader(ShaderPackage::kParticles, GPUParticles::shaderSource())) return false;
    }
    for (const auto& [name, source] : assets) {
        if (std::binary_search(atlas.packed.begin(), atlas.packed.end(), name)) continue;
        if (sealed) {
            std::string ext = source.extension().u8string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".shader") {
                std::string text;
                if (!FileUtil::readFile(source, text)) { err = name + " okunamadı"; return false; }
                if (!bakeShader(name, text)) return false;
                continue;
            }
        }
        entries.push_back(PakWriter::Entry{ name, source, {} });
    }
    rep.assets = static_cast<int>(entries.size());
    rep.atlasSprites = static_cast<int>(atlas.packed.size());
    rep.atlasPages = atlas.pages;
    if (rep.atlasSprites > 0)
        progress(opt, "Atlas: " + std::to_string(rep.atlasSprites) + tr(" görsel, ") +
                      std::to_string(rep.atlasPages) + " sayfa");
    for (PakWriter::Entry& e : atlas.entries) entries.push_back(std::move(e));
    {
        json boot;
        boot["scene"]      = bootScene;
        boot["title"]      = opt.title;
        boot["width"]      = opt.width;
        boot["height"]     = opt.height;
        boot["fullscreen"] = opt.fullscreen;
        boot["version"]    = opt.version;
        boot["language"]   = opt.language.empty() ? std::string("auto") : opt.language;
        boot["renderer"]   = opt.renderer.empty() ? std::string("auto") : opt.renderer;
        boot["scriptUnits"] = opt.scriptUnits == "meters" ? "meters" : "pixels";
        boot["interpolation"] = opt.interpolation;
        if (const json audio = json::parse(ProjectSettings::audioMixJson(opt.audio)); !audio.empty())
            boot["audio"] = audio;
        if (opt.screen.mode != StretchMode::Disabled) boot["stretch"] = ScreenFit::modeKey(opt.screen.mode);
        if (opt.screen.aspect != StretchAspect::Keep) boot["aspect"] = ScreenFit::aspectKey(opt.screen.aspect);
        if (opt.screen.integerScale) boot["integerScale"] = true;
        if (opt.screen.pixelSnap) boot["pixelSnap"] = true;
        if (opt.windowWidth > 0 && opt.windowHeight > 0) {
            boot["windowWidth"] = opt.windowWidth;
            boot["windowHeight"] = opt.windowHeight;
        }
        // Çalışan pencerenin simgesi (C4): ayrı bir girdi, atlas ya da adlandırma onu etkilemez.
        if (std::string icon; !iconPng.empty() && FileUtil::readFile(iconPng, icon)) {
            entries.push_back(PakWriter::Entry{ "game_icon.png", {}, std::move(icon) });
            boot["icon"] = "game_icon.png";
        }
        entries.push_back(PakWriter::Entry{ "game_boot.json", {}, boot.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) });
    }

    return true;
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════
bool GameExporter::cook(const ExportOptions& opt, const fs::path& destination, std::string& root,
                        std::string& err) {
    root.clear();
    err.clear();
    std::error_code ec;
    const auto project = fs::canonical(fs::u8path(opt.projectRoot), ec);
    if (ec || project.empty() || !fs::is_directory(project, ec) || opt.scene.empty() ||
        opt.width < kMinGameSize || opt.height < kMinGameSize || opt.width > kMaxGameSize || opt.height > kMaxGameSize) {
        err = "Yayın projesi, başlangıç sahnesi veya çözünürlük geçersiz.";
        return false;
    }
    const auto scene = fs::canonical(project / fs::u8path(opt.scene), ec);
    if (ec || !FileUtil::isInside(scene, project) || !fs::is_regular_file(scene, ec)) {
        err = tr("Başlangıç sahnesi proje içinde bulunamadı.");
        return false;
    }
    fs::path icon;
    if (!opt.icon.empty()) {
        icon = fs::canonical(project / fs::u8path(opt.icon), ec);
        if (ec || !FileUtil::isInside(icon, project) || !fs::is_regular_file(icon, ec)) {
            err = tr("İkon dosyası bulunamadı: ") + opt.icon;
            return false;
        }
    }
    const auto out = fs::absolute(destination, ec);
    if (ec || destination.empty() || fs::exists(out, ec) || ec) {
        err = "Paket için henüz var olmayan bir hedef klasör seçin.";
        return false;
    }
    std::vector<PakWriter::Entry> entries;
    ExportReport rep;
    if (!makePackEntries(opt, project, {}, scene.lexically_relative(project).generic_u8string(), icon, true,
                         entries, rep, err)) return false;

    fs::create_directories(out.parent_path(), ec);
    if (ec) { err = tr("Hedef klasör oluşturulamadı: ") + out.u8string(); return false; }
    ExportStage stage;
    if (!stage.create(out.parent_path(), err)) return false;
    std::string digest;
    if (!PakWriter::writeSealed(stage.path / "game.pak", entries, digest, err, &rep.packBytes)) return false;
    if (!icon.empty()) {
        AppIcons::Image image;
        if (!AppIcons::load(icon, image, err)) return false;
        if (!FileUtil::writeFileAtomically(stage.path / "AppIcon.icns", AppIcons::makeIcns(image), &err) ||
            !FileUtil::writeFileAtomically(stage.path / "AppIcon.ico", AppIcons::makeIco(image), &err)) return false;
    }
    // Bu dosya yalnız derleme girdisidir. Oyuncu beklenen özeti diskten okumaz.
    const json metadata = { {"format", 2}, {"root", digest}, {"entries", entries.size()}, {"bytes", rep.packBytes},
                            {"name", opt.exeName}, {"title", opt.title}, {"version", opt.version},
                            {"bundleId", opt.bundleId.empty() ? "com.crowengine." + ProjectSettings::slug(opt.exeName)
                                                              : opt.bundleId} };
    if (!FileUtil::writeFileAtomically(stage.path / "release.json", metadata.dump(2), &err)) return false;
    fs::rename(stage.path, out, ec);
    if (ec) { err = "Paket hedefe taşınamadı: " + ec.message(); return false; }
    stage.keep = true;
    root = std::move(digest);
    return true;
}

bool GameExporter::validName(const std::string& name) {
    if (name.empty() || name.size() > 240 || name != safeFileName(name)) return false;
    std::string stem = name.substr(0, name.find('.'));
    std::transform(stem.begin(), stem.end(), stem.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (stem == "aux" || stem == "con" || stem == "nul" || stem == "prn") return false;
    return !(stem.size() == 4 && (stem.compare(0, 3, "com") == 0 || stem.compare(0, 3, "lpt") == 0) &&
             stem[3] >= '1' && stem[3] <= '9');
}

bool GameExporter::run(const ExportOptions& opt, std::string& summary, std::string& err,
                       ExportReport* report) {
    err.clear(); summary.clear();
    ExportReport rep;
    rep.platform = opt.platform;
    std::error_code ec;

    if (opt.scene.empty()) { err = tr("Başlangıç sahnesi boş."); return false; }
    const std::string& appName = opt.exeName;
    if (!validName(appName)) {
        err = tr("Uygulama adı boş ya da geçersiz karakter içeriyor ( / \\ : * ? \" < > | ).");
        return false;
    }
    if (opt.width < kMinGameSize || opt.height < kMinGameSize ||
        opt.width > kMaxGameSize || opt.height > kMaxGameSize) {
        err = tr("Çözünürlük ") + std::to_string(kMinGameSize) + "x" + std::to_string(kMinGameSize) + tr(" ile 16384x16384 arasında olmalı.");
        return false;
    }
    const ExportTemplates::Status templ = ExportTemplates::find(opt.platform);
    if (!templ.ok()) {
        err = opt.platform == RHI::hostPlatform()
            ? std::string(tr("Oyun çalıştırıcısı (")) + ExportTemplates::playerName(opt.platform) +
                  tr(") bulunamadı; CrowEngine kurulumu eksik.")
            : std::string(ExportTemplates::displayName(opt.platform)) +
                  tr(" dışa aktarma şablonu kurulu değil. Dışa aktarma penceresindeki \"Şablonlar\"dan kurun.");
        return false;
    }

    // ── 0) Yollar ───────────────────────────────────────────────────────
    fs::path requestedRoot = opt.projectRoot.empty()
                           ? fs::current_path(ec) : fs::u8path(opt.projectRoot);
    if (ec) { err = tr("Proje klasörü belirlenemedi."); return false; }
    requestedRoot = fs::absolute(requestedRoot, ec);
    const fs::path projectRoot = ec ? fs::path{} : fs::weakly_canonical(requestedRoot, ec);
    if (ec || projectRoot.empty() || !fs::is_directory(projectRoot, ec)) {
        err = tr("Proje klasörü bulunamadı.");
        return false;
    }
    const fs::path requestedOut = fs::u8path(opt.outDir);
    fs::path out = requestedOut.is_absolute() ? requestedOut : projectRoot / requestedOut;
    out = fs::absolute(out, ec);
    if (ec) { err = tr("Hedef yol geçersiz."); return false; }

    // Paketteki sahne yolu proje-göreli ve taşınabilir olmalı.
    const fs::path requestedScene = fs::u8path(opt.scene);
    fs::path scenePath = requestedScene.is_absolute() ? requestedScene : projectRoot / requestedScene;
    scenePath = fs::weakly_canonical(scenePath, ec);
    if (ec || !fs::is_regular_file(scenePath, ec) || !FileUtil::isInside(scenePath, projectRoot)) {
        err = tr("Başlangıç sahnesi proje içinde bulunamadı.");
        return false;
    }
    const std::string bootScene = scenePath.lexically_relative(projectRoot).generic_u8string();

    fs::path iconPng;
    if (!opt.icon.empty()) {
        const fs::path requested = fs::u8path(opt.icon);
        iconPng = fs::weakly_canonical(requested.is_absolute() ? requested : projectRoot / requested, ec);
        if (ec || !fs::is_regular_file(iconPng, ec)) {
            err = tr("İkon dosyası bulunamadı: ") + opt.icon;
            return false;
        }
    }

    // ── 1) Script'ler ───────────────────────────────────────────────────
    fs::path scriptModule;
    if (!prepareScripts(opt, projectRoot, scriptModule, rep, err)) return false;

    fs::create_directories(out, ec);
    if (ec) { err = tr("Hedef klasör oluşturulamadı: ") + out.u8string(); return false; }
    const fs::path outCanon = fs::weakly_canonical(out, ec);
    if (ec || FileUtil::isInside(projectRoot, outCanon)) {
        err = tr("Dışa aktarma hedefi proje klasörü ya da üst klasörü olamaz.");
        return false;
    }

    // ── 2) Varlıklar + açılış ayarı → paket girdileri ───────────────────
    std::vector<PakWriter::Entry> entries;
    if (!makePackEntries(opt, projectRoot, outCanon, bootScene, iconPng, false, entries, rep, err)) return false;

    const fs::path publishOut = out;
    ExportStage stage;
    if (!stage.create(publishOut, err)) return false;

    // ── 3) Hedef platformun çıktısı ─────────────────────────────────────
    Build build{ opt, appName, stage.path, publishOut, templ.player, iconPng, scriptModule, entries, rep };
    const bool built = opt.platform == RenderPlatform::MacOS ? buildMac(build, err) : buildWindows(build, err);
    if (!built) return false;

    std::vector<fs::path> artifacts;
    artifacts.push_back(opt.platform == RenderPlatform::MacOS ? rep.app : rep.app.parent_path());
    if (!rep.zip.empty()) artifacts.push_back(rep.zip);
    const fs::path relativeApp = rep.app.lexically_relative(stage.path);
    const fs::path relativeZip = rep.zip.empty() ? fs::path{} : rep.zip.lexically_relative(stage.path);
    if (!stage.publish(publishOut, artifacts, err)) return false;
    rep.app = publishOut / relativeApp;
    if (!relativeZip.empty()) rep.zip = publishOut / relativeZip;

    char buf[512];
    const std::string atlasNote = rep.atlasSprites > 0
        ? tr(", atlas: ") + std::to_string(rep.atlasSprites) + tr(" görsel") : std::string();
    std::snprintf(buf, sizeof(buf), tr("%s — %d varlık (%.1f MB)%s%s"),
                  rep.app.filename().u8string().c_str(), rep.assets,
                  static_cast<double>(rep.packBytes) / (1024.0 * 1024.0),
                  rep.scripts ? tr(", script'ler derlendi") : "", atlasNote.c_str());
    summary = buf;
    if (report) *report = rep;
    LOG_INFO("Dışa aktarma tamam: " << rep.app.u8string());
    return true;
}

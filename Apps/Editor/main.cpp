// ╔══════════════════════════════════════════════════════════════════════════╗
// ║  Editör giriş noktası (CrowEngine)                                        ║
// ║                                                                          ║
// ║  Komut satırı araçları (--export, --build-scripts, şablonlar) pencere    ║
// ║  açmaz.                                                                  ║
// ║  --project, game.pak ya da game_boot.json varsa uygulama oyun olarak     ║
// ║  açılır (Runtime/GameLauncher); yoksa Dear ImGui editörü.                ║
// ╚══════════════════════════════════════════════════════════════════════════╝
#ifndef SDL_MAIN_HANDLED   // CMake de tanımlar
  #define SDL_MAIN_HANDLED
#endif

#include "Runtime/GameLauncher.h"
#include "Platform/Window.h"
#include <cstdio>
#include <cstdlib>
#include "Gameplay/ScriptRegistry.h"
#include "Platform/PlatformPaths.h"
#include "Platform/CrashHandler.h"
#include "Platform/Process.h"
#include "Scene/ProjectSettings.h"
#include "Core/Log.h"
#include "Editor/App/EditorApp.h"
#include "Editor/Tools/GameExporter.h"
#include "Editor/Tools/Export/ExportTemplates.h"
#include "Editor/Tools/ScriptBuilder.h"
#include <SDL2/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Editör, script'lerin kaydını yalnız günlüğe yazar (oyuna özgü kayıt yok).
class EditorHost : public EditorApp {
public:
    using EditorApp::EditorApp;
    void onRegisterContent() override { ScriptRegistry::logRegistered(); }
};

// --platform macos | windows | all (yoksa bu bilgisayarın platformu).
bool parsePlatforms(int argc, char** argv, std::vector<RenderPlatform>& out) {
    out = { RHI::hostPlatform() };
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) != "--platform") continue;
        const std::string value = argv[i + 1];
        RenderPlatform p{};
        if (value == "all") out = ExportTemplates::platforms();
        else if (RHI::parsePlatform(value, p)) out = { p };
        else {
            std::fprintf(stderr, "Bilinmeyen platform: %s (macos, windows ya da all)\n", value.c_str());
            return false;
        }
    }
    return true;
}

// Komut satırından dışa aktarma (pencere açılmaz):
//   CrowEngine --export <proje> [--platform macos|windows|all] [--out <klasör>]
//              [--name <ad>] [--no-zip] [--no-atlas]
// Ayarlar projenin project.json dosyasından (game bölümü) gelir. Başka
// platform için o platformun dışa aktarma şablonu kurulu olmalıdır.
int cookFromCommandLine(int argc, char** argv) {
    if (argc != 4 && !(argc == 6 && std::string(argv[4]) == "--scene")) {
        std::fprintf(stderr, "CrowEngine --cook <proje> <yeni klasör> [--scene <sahne>]\n");
        return 2;
    }
    const std::string project = argv[2];
    ProjectInfo info;
    if (!ProjectSettings::isProject(project) || !ProjectSettings::load(project, info)) {
        std::fprintf(stderr, "Proje ayarları okunamadı: %s\n", argv[2]);
        return 2;
    }
    auto opt = GameExporter::optionsFromProject(project, info);
    if (argc == 6) opt.scene = argv[5];
    else if (!info.startScene.empty()) opt.scene = info.startScene;
    std::string root, error;
    if (!GameExporter::cook(opt, fs::u8path(argv[3]), root, error)) {
        std::fprintf(stderr, "Paket oluşturulamadı: %s\n", error.c_str());
        return 1;
    }
    std::printf("MEPAK002 %s\n", root.c_str());
    return 0;
}

int exportFromCommandLine(int argc, char** argv) {
    std::string project, outDir = "export", name;
    bool zip = true, atlas = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--export" && i + 1 < argc) project = argv[++i];
        else if (a == "--out" && i + 1 < argc) outDir = argv[++i];
        else if (a == "--name" && i + 1 < argc) name = argv[++i];
        else if (a == "--no-zip") zip = false;
        else if (a == "--no-atlas") atlas = false;
    }
    std::vector<RenderPlatform> platforms;
    if (!parsePlatforms(argc, argv, platforms)) return 2;
    if (project.empty() || !ProjectSettings::isProject(project)) {
        std::fprintf(stderr, "Proje bulunamadı (project.json yok): %s\n", project.c_str());
        return 2;
    }
    ProjectInfo info;
    ProjectSettings::load(project, info);
    for (RenderPlatform platform : platforms) {
        // Bütün proje ayarları (arka uç, script hız birimi, ses yolları, ekran ölçekleme
        // dahil) editörün dışa aktarma penceresiyle aynı kaynaktan.
        ExportOptions o = GameExporter::optionsFromProject(project, info, platform);
        o.outDir = outDir;
        if (!name.empty()) o.exeName = name;
        o.zip = zip;
        o.atlas = atlas;
        o.onLine = [](const std::string& line) { std::printf("%s\n", line.c_str()); };
        std::string summary, error;
        ExportReport report;
        std::printf("── %s ──\n", ExportTemplates::displayName(platform));
        if (!GameExporter::run(o, summary, error, &report)) {
            std::fprintf(stderr, "Dışa aktarma başarısız (%s): %s\n", ExportTemplates::displayName(platform),
                         error.c_str());
            return 1;
        }
        std::printf("Hazır: %s\n", report.app.u8string().c_str());
        if (!report.zip.empty()) std::printf("Paylaşım: %s\n", report.zip.u8string().c_str());
    }
    return 0;
}

// Dışa aktarma şablonları (paketleme betikleri ve otomasyon için):
//   CrowEngine --install-templates <zip>
//   CrowEngine --pack-templates <zip> [--platform macos|windows]
int templatesFromCommandLine(int argc, char** argv) {
    std::string install, pack;
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--install-templates") install = argv[i + 1];
        if (a == "--pack-templates") pack = argv[i + 1];
    }
    std::string error;
    if (!install.empty()) {
        std::vector<RenderPlatform> installed;
        if (!ExportTemplates::install(fs::u8path(install), installed, error,
                                      [](const std::string& line) { std::printf("%s\n", line.c_str()); })) {
            std::fprintf(stderr, "Şablon kurulamadı: %s\n", error.c_str());
            return 1;
        }
        for (RenderPlatform p : installed)
            std::printf("Kuruldu: %s → %s\n", ExportTemplates::displayName(p),
                        ExportTemplates::installDirectory(p).u8string().c_str());
        return 0;
    }
    std::vector<RenderPlatform> platforms;
    if (pack.empty() || !parsePlatforms(argc, argv, platforms) || platforms.size() != 1) {
        std::fprintf(stderr, "Kullanım: --pack-templates <zip> [--platform macos|windows]\n");
        return 2;
    }
    if (!ExportTemplates::pack(platforms.front(), fs::u8path(pack), error)) {
        std::fprintf(stderr, "Şablon paketlenemedi: %s\n", error.c_str());
        return 1;
    }
    std::printf("Şablon: %s\n", pack.c_str());
    return 0;
}

// Komut satırından script derleme (paketleme şablonun hazır modülünü böyle üretir):
//   CrowEngine --build-scripts <proje> [--release] [--out <modül dosyası>]
int buildScriptsFromCommandLine(int argc, char** argv) {
    ScriptBuilder::Request request;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--build-scripts" && i + 1 < argc) request.projectRoot = fs::u8path(argv[++i]);
        else if (a == "--release") request.config = ScriptBuilder::Config::Release;
        else if (a == "--out" && i + 1 < argc) request.output = fs::u8path(argv[++i]);
    }
    if (request.projectRoot.empty()) {
        std::fprintf(stderr, "Proje klasörü verilmedi.\n");
        return 2;
    }
    const ScriptBuilder::Result result = ScriptBuilder::build(
        request, [](const std::string& line) { std::printf("%s\n", line.c_str()); });
    if (!result.ok) {
        std::fprintf(stderr, "Script derlemesi başarısız: %s\n", result.error.c_str());
        return 1;
    }
    std::printf("%s\n", result.noScripts ? "Projede script yok." : result.module.string().c_str());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    GameLauncher::prepareProcess();
    if (argc > 1 && std::string(argv[1]) == "--cook") return cookFromCommandLine(argc, argv);
    std::string rendererError;
    if (!Window::configureBackendArguments(argc, argv, rendererError)) {
        std::fprintf(stderr, "%s\n", rendererError.c_str());
        return 2;
    }
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--export") return exportFromCommandLine(argc, argv);
        if (std::string(argv[i]) == "--build-scripts") return buildScriptsFromCommandLine(argc, argv);
        if (std::string(argv[i]) == "--install-templates" || std::string(argv[i]) == "--pack-templates")
            return templatesFromCommandLine(argc, argv);
        if (std::string(argv[i]) == EditorApp::kReopenProjectArg) EditorApp::setReopenLastProject(true);
    }
    GameLauncher::Options options;
#ifdef CROWENGINE_EMBEDDED_GAME
    // Script'leri uygulamaya gömülü derleme (script host'suz Windows): proje
    // seçilmemişse gömülü oyunun şablonu açılır.
    options.embeddedTemplate = CROWENGINE_EMBEDDED_GAME;
#endif
    int exitCode = 0;
    if (GameLauncher::runIfGame(argc, argv, exitCode, options)) return exitCode;

    if (const fs::path logs = PlatformPaths::logDirectory(); !logs.empty()) {
        Log::openFile((logs / "editor.log").string());
        CrashHandler::install("CrowEngine", logs / "crash.log", /*dialog=*/true);
    }
    AppConfig cfg = GameLauncher::windowDefaults();
    cfg.title = "CrowEngine";
    // Pencere son kullanılan boyutla açılır (ilk açılışta açılış ekranı boyutu).
    // Otomasyonun CROWENGINE_WINDOW_SIZE'ı önceliklidir.
    if (!std::getenv("CROWENGINE_WINDOW_SIZE")) EditorApp::initialWindowSize(cfg.width, cfg.height);
    // Editörün çizim arka ucu: Ayarlar > Editör > Çizim (CROWENGINE_RHI ezer).
    cfg.backend = GameLauncher::rendererFromSetting(EditorApp::savedRenderer());
    // Ana araç çubuğu, dock başlıkları ve modal düğmeleri üst üste binmesin.
    cfg.minWidth = 900;
    cfg.minHeight = 600;
    // Arka plandaki editöre ilk tıklama pencereyi öne getirirken düğmeye /
    // alana da ulaşsın (yoksa her alan için iki tık gerekirdi). Oyunda kapalı
    // kalır: odak tıklaması oyunda ateş etmesin.
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    EditorHost app(cfg);
    app.run();
    // Ayarlar > Çizim > "Şimdi yeniden başlat": yeni arka uçla, aynı projeyle
    // yeniden açılır (normal açılış Proje Yöneticisi'yle başlar).
    if (EditorApp::restartRequested()) {
        std::string error;
        if (!Process::launchDetached({ PlatformPaths::executablePath().u8string(), EditorApp::kReopenProjectArg },
                                     &error))
            LOG_ERROR("Editör yeniden açılamadı: " << error);
    }
    return 0;
}

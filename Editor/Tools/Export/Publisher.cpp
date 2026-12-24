#include "Editor/Tools/Export/Publisher.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include "Platform/PlatformPaths.h"
#include "Platform/Process.h"
#include <algorithm>
#include <charconv>
#include <system_error>

namespace Publisher {
namespace fs = std::filesystem;
namespace {
// Çalışma klasörü, proje dosyaları ve CROWENGINE_DATA_DIR çalıştırılacak
// aracın konumunu belirleyemez.
fs::path toolsRoot() {
#ifdef CROWENGINE_DEV_SOURCE_DIR
    return fs::u8path(CROWENGINE_DEV_SOURCE_DIR);
#else
    const auto resources = PlatformPaths::resourceDirectory();
    return resources.empty() ? fs::path{} : resources / "engine" / "publisher";
#endif
}

bool validId(const std::string& id) {
    if (id.empty() || id.front() == '0' || id.size() > 10) return false;
    std::uint32_t n = 0;
    const auto result = std::from_chars(id.data(), id.data() + id.size(), n);
    return result.ec == std::errc{} && result.ptr == id.data() + id.size() && n > 0;
}

bool versionNumber(const std::string& version) {
    int dots = 0;
    bool digit = false;
    for (char c : version) {
        if (c >= '0' && c <= '9') digit = true;
        else if (c == '.' && digit) { ++dots; digit = false; }
        else return false;
    }
    return digit && dots == 2;
}

fs::path destination(const ExportOptions& options, std::string& error) {
    std::error_code ec;
    const auto project = fs::canonical(fs::u8path(options.projectRoot), ec);
    if (ec || options.outDir.empty()) {
        error = tr("Proje veya hedef klasör geçersiz.");
        return {};
    }
    const auto output = fs::weakly_canonical(project / fs::u8path(options.outDir), ec);
    if (ec || FileUtil::isInside(project, output)) {
        error = tr("Dışa aktarma hedefi proje klasörü ya da üst klasörü olamaz.");
        return {};
    }
    // Önceki yayınların manifestleri sonraki pakete varlık olarak girmesin.
    if (FileUtil::isInside(output, project)) {
        const auto folder = *output.lexically_relative(project).begin();
        if (folder != "export" && folder != "dist" && folder != "build") {
            error = tr("Yayın için proje içindeki export, build veya dist klasörünü ya da proje dışında bir klasör seçin.");
            return {};
        }
    }
    return output;
}
} // namespace

bool available() {
    const fs::path root = toolsRoot();
    std::error_code ec;
    return !root.empty() && fs::is_regular_file(root / "tools/ship_game.py", ec) &&
           fs::is_regular_file(root / "cmake/Shipping.cmake", ec);
}

bool validate(const ExportOptions& options, const Settings& settings, std::string& error) {
    error.clear();
    if (settings.mode == Mode::Standard) return true;
    const bool steam = settings.mode == Mode::Steam;
    if (options.platform != RHI::hostPlatform() || !available())
        error = tr("Bu sistem için yayın araçları kurulu değil.");
    else if (!GameExporter::validName(options.exeName) || options.exeName.size() > 128 ||
             options.exeName.find_first_of(";&$#\x7f") != std::string::npos)
        error = tr("Geçersiz yayın adı. Yol veya kabuk karakterleri kullanmayın.");
    else if (!versionNumber(options.version))
        error = tr("Sürümü 1.0.0 biçiminde girin.");
    else if ((steam || !settings.steamSdk.empty()) && !validId(settings.appId))
        error = tr("AppID 1 ile 4294967295 arasında bir sayı olmalı.");
    else if (steam && !validId(settings.depotId))
        error = tr("DepotID 1 ile 4294967295 arasında bir sayı olmalı.");
    else if (!settings.steamSdk.empty()) {
        std::error_code ec;
        const auto sdk = fs::u8path(settings.steamSdk);
        if (!sdk.is_absolute() || !fs::is_regular_file(sdk / "public/steam/steam_api.h", ec))
            error = tr("Steamworks SDK içindeki sdk klasörünü seçin.");
    }
    return error.empty() && !destination(options, error).empty();
}

bool run(const ExportOptions& options, const Settings& settings, std::string& summary,
         std::string& error, ExportReport& report) {
    if (settings.mode == Mode::Standard) return GameExporter::run(options, summary, error, &report);
    summary.clear();
    report = {};
    if (!validate(options, settings, error)) return false;
    const bool steam = settings.mode == Mode::Steam;
    const auto root = toolsRoot();
    const auto project = fs::u8path(options.projectRoot);
    const auto base = destination(options, error);
    if (base.empty()) return false;
    const std::string stem = options.exeName + "-" + options.version + (steam ? "-Steam" : "-Release");
    fs::path output = base / fs::u8path(stem);
    std::error_code ec;
    for (int i = 2; fs::exists(output, ec); ++i)
        output = base / fs::u8path(stem + "-" + std::to_string(i));
    if (ec) { error = tr("Hedef yol geçersiz."); return false; }

    Process::Options process;
    process.workingDirectory = root.u8string();
    for (auto& entry : Process::currentEnvironment()) {
        if (entry.rfind("CROWENGINE_", 0) == 0 && entry.rfind("CROWENGINE_USER_ROOT=", 0) != 0) continue;
#ifdef __APPLE__
        if (entry.rfind("PATH=", 0) == 0) continue;
#endif
        process.environment.push_back(std::move(entry));
    }
#ifdef __APPLE__
    process.environment.emplace_back("PATH=/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin");
    std::vector<std::string> args{"/usr/bin/python3"};
    const std::string suffix = ".app";
#else
    std::vector<std::string> args{"py.exe", "-3"};
    const std::string suffix = ".exe";
#endif
    args.insert(args.end(), {"-I", "-B", "-u", "-X", "utf8", (root / "tools/ship_game.py").u8string(),
        "build", project.u8string(), "--editor", PlatformPaths::executablePath().u8string(),
        "--out", output.u8string(), "--name=" + options.exeName, "--scene=" + options.scene});
    if (steam || !settings.steamSdk.empty()) args.push_back("--app-id=" + settings.appId);
    if (!settings.steamSdk.empty()) args.push_back("--steam-sdk=" + settings.steamSdk);
    if (steam) {
        args.push_back("--steam-depot=" + settings.depotId);
        if (!settings.preview) args.push_back("--upload-config");
    }
    std::string last, diagnostic;
    process.onLine = [&](const std::string& line) {
        if (line.empty()) return;
        last = line;
        if (diagnostic.empty() && (line.find("error:") != std::string::npos ||
            line.find("CMake Error") != std::string::npos || line.find("Hata:") != std::string::npos))
            diagnostic = line;
        if (options.onLine) options.onLine(line);
    };
    int code = Process::run(args, process, &error);
#ifdef _WIN32
    if (code == -1) {
        args.erase(args.begin());
        args.front() = "python.exe";
        error.clear();
        code = Process::run(args, process, &error);
    }
#endif
    if (code != 0) {
        if (error.empty()) error = diagnostic.empty() ? last : diagnostic;
        if (error.empty()) error = tr("Yayın oluşturulamadı. Python, CMake ve C++ araçlarını denetleyin.");
        return false;
    }
    report.platform = options.platform;
    report.app = (steam ? output / "Game" : output) / fs::u8path(options.exeName + suffix);
    if (steam) report.steamDirectory = output / "SteamPipe";
    if (!fs::exists(report.app, ec) || (steam && !fs::is_regular_file(report.steamDirectory / "manifest.json", ec))) {
        error = tr("Yayın çıktısı bulunamadı.");
        return false;
    }
    summary = steam ? (settings.preview ? tr("SteamPipe önizlemesi doğrulandı. Yükleme yapılmadı.")
                                        : tr("SteamPipe dosyaları doğrulandı. Yükleme yapılmadı."))
                    : tr("Mühürlü oyun ve içeriği doğrulandı.");
    return true;
}
} // namespace Publisher

#include "Editor/App/EditorPreferences.h"
#include "Platform/PlatformPaths.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <system_error>

namespace EditorAppInternal {

std::filesystem::path editorPreferencesPath() {
    // Görsel regresyon/CI çalıştırmaları gerçek kullanıcının son projesini ve
    // dock düzenini değiştirmesin. Normal uygulama bu değişkeni tanımlamaz.
    if (const char* disabled = std::getenv("CROWENGINE_EDITOR_NO_PERSIST")) {
        if (disabled[0] != '\0' && std::strcmp(disabled, "0") != 0)
            return {};
    }
    // Kullanıcı veri klasörü (eski MyEngine klasörü varsa ilk çağrıda taşınır;
    // CROWENGINE_USER_ROOT verilmişse oraya yönelir).
    const std::filesystem::path dir = PlatformPaths::userDataDirectory();
    return dir.empty() ? std::filesystem::path{} : dir / "editor_state.json";
}

bool loadEditorPreferences(EditorPreferences& preferences) {
    const std::filesystem::path path = editorPreferencesPath();
    if (path.empty()) return false;
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return false;
    try {
        const nlohmann::json data = nlohmann::json::parse(stream);
        preferences.layoutVersion = data.value("layoutVersion", 0);
        preferences.projectRoot = data.value("projectRoot", std::string{});
        preferences.scenePath = data.value("scenePath", std::string{});
        if (const auto key = data.find("themeKey"); key != data.end() && key->is_string())
            preferences.themeKey = key->get<std::string>();
        else if (const auto index = data.find("theme"); index != data.end() && index->is_number_integer())
            // 5.2 öncesi dosyalar temayı sıra numarasıyla yazardı.
            preferences.themeKey = EditorTheme::key(EditorTheme::fromLegacyIndex(index->get<int>()));
        preferences.showConsole = data.value("showConsole", true);
        preferences.showProfiler = data.value("showProfiler", false);
        preferences.showTiles = data.value("showTiles", false);
        preferences.showHistory = data.value("showHistory", false);
        preferences.showAnimTree = data.value("showAnimTree", false);
        preferences.snap = data.value("snap", false);
        preferences.snapMove = data.value("snapMove", 16.f);
        preferences.snapAngle = data.value("snapAngle", 15.f);
        preferences.showGrid = data.value("showGrid", true);
        preferences.showRulers = data.value("showRulers", true);
        preferences.snapObjects = data.value("snapObjects", true);
        preferences.showCode = data.value("showCode", false);
        preferences.showGameView = data.value("showGameView", true);
        preferences.codeTheme = data.value("codeTheme", preferences.codeTheme);
        preferences.codeFontName = data.value("codeFontName", std::string{});
        preferences.codeFontSize = data.value("codeFontSize", 14.f);
        preferences.checkUpdates = data.value("checkUpdates", true);
        preferences.renderer = data.value("renderer", std::string("auto"));
        preferences.lastUpdateCheck = data.value("lastUpdateCheck", 0LL);
        preferences.knownVersion = data.value("knownVersion", std::string{});
        preferences.knownPage = data.value("knownPage", std::string{});
        preferences.language = data.value("language", std::string("auto"));
        preferences.workspace = std::clamp(data.value("workspace", 0), 0, Workspace::kCount - 1);
        if (const auto list = data.find("workspaces"); list != data.end() && list->is_array()) {
            for (std::size_t i = 0; i < list->size() && i < preferences.layouts.size(); ++i) {
                const nlohmann::json& item = (*list)[i];
                if (!item.is_object()) continue;
                Workspace::Layout& l = preferences.layouts[i];
                l.left = item.value("left", l.left);
                l.right = item.value("right", l.right);
                l.bottom = item.value("bottom", l.bottom);
                l.showLeft = item.value("showLeft", l.showLeft);
                l.showRight = item.value("showRight", l.showRight);
                l.showBottom = item.value("showBottom", l.showBottom);
                l = Workspace::sanitize(l);
            }
        }
        if (const auto window = data.find("window"); window != data.end() && window->is_object()) {
            preferences.windowX = window->value("x", 0);
            preferences.windowY = window->value("y", 0);
            preferences.windowW = window->value("w", 0);
            preferences.windowH = window->value("h", 0);
            preferences.windowMaximized = window->value("maximized", false);
            preferences.windowValid = preferences.windowW >= 320 && preferences.windowH >= 240;
        }
        return true;
    } catch (...) {
        return false;
    }
}

void saveEditorPreferences(const EditorPreferences& preferences) {
    const std::filesystem::path path = editorPreferencesPath();
    if (path.empty()) return;
    const std::filesystem::path temporary = path.string() + ".tmp";
    nlohmann::json data = {
        {"layoutVersion", preferences.layoutVersion},
        {"projectRoot", preferences.projectRoot},
        {"scenePath", preferences.scenePath},
        {"themeKey", preferences.themeKey},
        {"showConsole", preferences.showConsole},
        {"showProfiler", preferences.showProfiler},
        {"showTiles", preferences.showTiles},
        {"showHistory", preferences.showHistory},
        {"showAnimTree", preferences.showAnimTree},
        {"snap", preferences.snap},
        {"snapMove", preferences.snapMove},
        {"snapAngle", preferences.snapAngle},
        {"showGrid", preferences.showGrid},
        {"showRulers", preferences.showRulers},
        {"snapObjects", preferences.snapObjects},
        {"showCode", preferences.showCode},
        {"showGameView", preferences.showGameView},
        {"codeTheme", preferences.codeTheme},
        {"codeFontName", preferences.codeFontName},
        {"codeFontSize", preferences.codeFontSize},
        {"checkUpdates", preferences.checkUpdates},
        {"renderer", preferences.renderer},
        {"lastUpdateCheck", preferences.lastUpdateCheck},
        {"knownVersion", preferences.knownVersion},
        {"knownPage", preferences.knownPage},
        {"workspace", preferences.workspace},
        {"language", preferences.language},
    };
    nlohmann::json layouts = nlohmann::json::array();
    for (const Workspace::Layout& l : preferences.layouts)
        layouts.push_back({ {"left", l.left}, {"right", l.right}, {"bottom", l.bottom},
                            {"showLeft", l.showLeft}, {"showRight", l.showRight},
                            {"showBottom", l.showBottom} });
    data["workspaces"] = layouts;
    if (preferences.windowValid)
        data["window"] = { {"x", preferences.windowX}, {"y", preferences.windowY},
                           {"w", preferences.windowW}, {"h", preferences.windowH},
                           {"maximized", preferences.windowMaximized} };
    std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
    if (!stream) return;
    stream << data.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
    stream.close();
    if (!stream) return;
    std::error_code ec;
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(temporary, path, ec);
    }
}

} // namespace EditorAppInternal

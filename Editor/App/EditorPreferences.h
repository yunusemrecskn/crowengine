#pragma once
#include "Editor/UI/CodeTheme.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/Shell/Workspace.h"
#include <array>
#include <filesystem>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  Editörün kullanıcı tercihleri (son proje, tema, paneller, kod fontu,
//  güncelleme denetimi): SDL'nin tercih klasöründe editor_state.json.
//  CROWENGINE_EDITOR_NO_PERSIST tanımlıysa (görsel doğrulama) hiç okunmaz/yazılmaz.
// ══════════════════════════════════════════════════════════════════════════════
namespace EditorAppInternal {

// Varsayılan dock yerleşimi değiştiğinde artırılır. Kayıtlı sürüm daha eskiyse
// kullanıcının eski imgui.ini düzeni bir kez yeni varsayılanla değiştirilir;
// aksi halde eski düzen yeni yerleşimi hep ezerdi.
// 4: kilitli çalışma alanları ve Fener kimliği (tema bir kez Fener'e geçer).
// 5: bölgelerin sekme çubuğu editörün kendi panel başlığıdır (ImGui sekmesi yok).
inline constexpr int kLayoutVersion = 5;

struct EditorPreferences {
    int layoutVersion = 0;
    std::string projectRoot;
    std::string scenePath;
    // Temanın kalıcı anahtarı (EditorTheme::key); boşsa varsayılan tema.
    std::string themeKey = EditorTheme::key(EditorTheme::kDefault);
    // Editörün dili: "auto" (sistem dili), "tr", "en" (EditorLang::resolve).
    std::string language = "auto";
    bool showConsole = true;
    bool showProfiler = false;
    bool showTiles = false;
    bool showHistory = false;
    bool showAnimTree = false;
    // Sahne görünümü (C2.7): ızgara, kenetleme, cetvel ve hizalama.
    bool  snap = false;
    float snapMove = 16.f;
    float snapAngle = 15.f;
    bool  showGrid = true;
    bool  showRulers = true;
    bool  snapObjects = true;
    bool showCode = false;
    bool showGameView = true;
    // Kod editörü görünümü. Font ADIYLA saklanır (indeks değil): kullanıcı
    // fontu kaldırırsa ya da projeyi başka makineye taşırsa liste kayar,
    // ad ise anlamını korur.
    int         codeTheme = static_cast<int>(CodeTheme::kDefault);
    std::string codeFontName;
    float       codeFontSize = 14.f;
    // Güncelleme denetimi
    bool        checkUpdates = true;
    std::string renderer = "auto";        // editörün çizim arka ucu (Ayarlar > Çizim)
    long long   lastUpdateCheck = 0;      // Unix saniyesi
    std::string knownVersion, knownPage;  // bilinen en yeni sürüm (çevrimdışı da göster)
    // Çalışma alanı ve her alanın bölge oranları/görünürlüğü.
    int workspace = 0;
    std::array<Workspace::Layout, Workspace::kCount> layouts{
        Workspace::defaults(Workspace::Id::Scene), Workspace::defaults(Workspace::Id::Animation),
        Workspace::defaults(Workspace::Id::Code) };
    // Editör penceresinin son konumu ve boyutu (mantıksal piksel).
    bool windowValid = false;
    int  windowX = 0, windowY = 0, windowW = 0, windowH = 0;
    bool windowMaximized = false;
};

// Boş yol: kalıcılık kapalı (CROWENGINE_EDITOR_NO_PERSIST).
std::filesystem::path editorPreferencesPath();
bool loadEditorPreferences(EditorPreferences& preferences);
void saveEditorPreferences(const EditorPreferences& preferences);

} // namespace EditorAppInternal

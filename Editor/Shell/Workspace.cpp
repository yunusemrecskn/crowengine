#include "Editor/Shell/Workspace.h"
#include "Editor/UI/EditorLang.h"
#include <algorithm>
#include <cstring>

namespace Workspace {
namespace {

// Panellerin ImGui pencere adları (panellerin Begin/BeginPanel çağrılarıyla aynı).
constexpr const char* kHierarchy = "Hiyerarşi";
constexpr const char* kInspector = "Inspector";
constexpr const char* kViewport  = "Sahne###Viewport";
constexpr const char* kGame      = "Oyun###GameView";
constexpr const char* kCode      = "Kod Editörü";
constexpr const char* kFiles     = "Proje";
constexpr const char* kConsole   = "Konsol";
constexpr const char* kProfiler  = "Profiler";
constexpr const char* kTimeline  = "Animasyon";
constexpr const char* kStates    = "Durum Makinesi";
constexpr const char* kTiles     = "Tile Paleti";
constexpr const char* kHistory   = "Geçmiş";
constexpr const char* kRemote    = "Canlı Oyun";

// Her bölgenin sekmeleri; her panel her çalışma alanında tam bir bölgede durur.
constexpr const char* kSceneLeft[]   = { kHierarchy };
constexpr const char* kSceneCenter[] = { kViewport, kGame, kCode, kStates };
constexpr const char* kSceneRight[]  = { kInspector, kTiles, kHistory };
constexpr const char* kSceneBottom[] = { kFiles, kConsole, kTimeline, kProfiler, kRemote };

constexpr const char* kAnimLeft[]   = { kHierarchy };
constexpr const char* kAnimCenter[] = { kViewport, kGame, kCode };
constexpr const char* kAnimRight[]  = { kInspector, kTiles, kHistory };
constexpr const char* kAnimBottom[] = { kTimeline, kStates, kConsole, kFiles, kProfiler, kRemote };

constexpr const char* kCodeLeft[]   = { kFiles, kHierarchy };
constexpr const char* kCodeCenter[] = { kCode, kViewport, kGame, kStates };
constexpr const char* kCodeRight[]  = { kInspector, kTiles, kHistory };
constexpr const char* kCodeBottom[] = { kConsole, kProfiler, kTimeline, kRemote };

template <std::size_t N>
constexpr RegionPanels list(const char* const (&windows)[N]) {
    return RegionPanels{ windows, static_cast<int>(N) };
}

} // namespace

const char* name(Id id) {
    switch (id) {
        case Id::Scene:     return tr("Sahne");
        case Id::Animation: return tr("Animasyon");
        case Id::Code:      return tr("Kod");
        default:            return "?";
    }
}

const char* tooltip(Id id) {
    switch (id) {
        case Id::Scene:
            return tr("Sahne çalışma alanı  (Ctrl/⌘+1)\nNesneleri yerleştir ve düzenle");
        case Id::Animation:
            return tr("Animasyon çalışma alanı  (Ctrl/⌘+2)\nZaman çizelgesi ve durum makinesi geniş alanda");
        case Id::Code:
            return tr("Kod çalışma alanı  (Ctrl/⌘+3)\nKod editörü ortada, dosyalar solda, konsol altta");
        default:
            return "";
    }
}

Layout defaults(Id id) {
    Layout l;
    switch (id) {
        case Id::Animation:
            l.left = 0.15f; l.right = 0.28f; l.bottom = 0.42f;
            break;
        case Id::Code:
            l.left = 0.20f; l.right = 0.26f; l.bottom = 0.24f;
            l.showRight = false;   // kod geniş ister; Inspector bir tıkla açılır
            break;
        case Id::Scene:
        default:
            l.left = 0.16f; l.right = 0.31f; l.bottom = 0.30f;
            break;
    }
    return l;
}

RegionPanels panels(Id id, Region region) {
    switch (id) {
        case Id::Animation:
            switch (region) {
                case Region::Left:   return list(kAnimLeft);
                case Region::Center: return list(kAnimCenter);
                case Region::Right:  return list(kAnimRight);
                case Region::Bottom: return list(kAnimBottom);
            }
            break;
        case Id::Code:
            switch (region) {
                case Region::Left:   return list(kCodeLeft);
                case Region::Center: return list(kCodeCenter);
                case Region::Right:  return list(kCodeRight);
                case Region::Bottom: return list(kCodeBottom);
            }
            break;
        case Id::Scene:
        default:
            switch (region) {
                case Region::Left:   return list(kSceneLeft);
                case Region::Center: return list(kSceneCenter);
                case Region::Right:  return list(kSceneRight);
                case Region::Bottom: return list(kSceneBottom);
            }
            break;
    }
    return RegionPanels{ nullptr, 0 };
}

Region regionOf(Id id, const char* window) {
    if (!window) return Region::Center;
    for (Region region : { Region::Left, Region::Center, Region::Right, Region::Bottom }) {
        const RegionPanels p = panels(id, region);
        for (int i = 0; i < p.count; ++i)
            if (std::strcmp(p.windows[i], window) == 0) return region;
    }
    return Region::Center;
}

Layout sanitize(Layout layout) {
    auto ok = [](float v) { return v == v; };   // NaN değil
    const Layout fallback;
    layout.left   = ok(layout.left)   ? std::clamp(layout.left,   0.08f, 0.45f) : fallback.left;
    layout.right  = ok(layout.right)  ? std::clamp(layout.right,  0.10f, 0.55f) : fallback.right;
    layout.bottom = ok(layout.bottom) ? std::clamp(layout.bottom, 0.10f, 0.70f) : fallback.bottom;
    return layout;
}

} // namespace Workspace

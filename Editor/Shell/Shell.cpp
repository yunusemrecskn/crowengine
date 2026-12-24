#include "Editor/App/EditorApp.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/ImGuiBackend/ImGuiBackend.h"
#include "Editor/Tools/CodeCompletion.h"
#include "Editor/Content/AssetTypes.h"
#include "Editor/Content/ScriptTemplates.h"
#include "Platform/InputMap.h"
#include "Renderer/ShaderLibrary.h"
#include <chrono>
#include "Editor/Tools/NativeFileDialog.h"
#include "Editor/Content/EntityTemplates.h"
#include "Editor/UI/EditorAnim.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/CodeTheme.h"
#include "Scene/Scene.h"
#include "Runtime/SceneManager.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Hierarchy.h"
#include "Scene/Components/Components.h"
#include "Renderer/Renderer2D.h"
#include "SceneRender/DebugDraw.h"
#include "Renderer/Font.h"
#include "Platform/Input.h"
#include "Core/Log.h"
#include "Runtime/RuntimeScene.h"
#include "Audio/AudioEngine.h"
#include "Scene/ProjectSettings.h"
#include "Scene/GameData.h"
#include "SceneRender/SceneRenderer.h"
#include "Scene/Import/TiledImporter.h"
#include "Assets/AssetManager.h"
#include "Platform/PlatformPaths.h"
#include "Core/FileUtil.h"
#include "Core/Localization.h"
#include "Platform/Process.h"
#include "Systems/ParticleSystem.h"
#include "Systems/UISystem.h"
#include "Editor/UI/EditorWidgets.h"
#include "Gameplay/ScriptModule.h"
#include "Editor/Tools/ScriptBuilder.h"
#include "Gameplay/ScriptRegistry.h"
#include "Editor/Tools/GameExporter.h"
#include "nlohmann/json.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <cfloat>   // DockBuilder API
#include <imgui_impl_sdl2.h>
#include <SDL2/SDL.h>
#include "RHI/GraphicsDevice.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <unordered_map>
#include <fstream>
#include <limits>
#include <iterator>
#include <utility>
#include <vector>
#include "Editor/App/EditorAppInternal.h"
#include "Editor/Viewport/Picking.h"

// ════════════════════════════════════════════════════════════════════════════
//  EditorApp — Kabuk: etkinlik çubuğu, dock yerleşimi, tema menüsü, çıkış onayı, durum
//  çubuğu ve oyun önizleme paneli.
//  (Faz B10c: EditorApp.cpp alanlarına bölündü; sınıf Editor/App/EditorApp.h.)
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;
using namespace Picking;

// ════════════════════════════════════════════════════════════════════════════
//  Çalışma alanları ve kilitli yerleşim (Editor/Shell/Workspace.h)
//
//  Yerleşim DockBuilder ile kurulur; dock alanı NoUndocking + NoDockingSplit
//  ile kilitlidir: sekmeler kendi bölgesinde sıralanır, panel koparılıp yüzen
//  pencereye dönüşmez. Yeniden kurulumda bölge oranları ve seçili sekmeler
//  korunur; gizli bölgenin panelleri çizilmez.
// ════════════════════════════════════════════════════════════════════════════
namespace {
// Pencerenin şu anki dock düğümü (yoksa nullptr).
ImGuiDockNode* dockNodeOf(const char* window) {
    ImGuiWindow* w = ImGui::FindWindowByName(window);
    return (w && w->DockNode && w->DockIsActive) ? w->DockNode : nullptr;
}

// Bölgenin şu anki düğümü: bölgedeki panellerden birinin düğümü.
ImGuiDockNode* regionNode(Workspace::Id ws, Workspace::Region region) {
    const Workspace::RegionPanels p = Workspace::panels(ws, region);
    for (int i = 0; i < p.count; ++i)
        if (ImGuiDockNode* node = dockNodeOf(p.windows[i])) return node;
    return nullptr;
}

// Pencerenin sekme kimliği; pencere henüz hiç çizilmemiş olsa da ImGui'nin
// hesapladığı değerle aynıdır (ImGuiWindow: ID = ImHashStr(ad), TabId =
// GetID("#TAB")). Yeni kurulan düğümde seçili sekmeyi önceden vermek için.
ImGuiID tabIdOf(const char* window) {
    if (const ImGuiWindow* w = ImGui::FindWindowByName(window)) return w->TabId;
    return ImHashStr("#TAB", 0, ImHashStr(window));
}

// Paneli kendi bölgesinde öne alır. Bölgelerin ImGui sekme çubuğu yoktur
// (NoTabBar): düğümün görünen penceresi listesinin ilkidir, seçim listeyi
// yeniden sıralar ve bir sonraki karede görünür. Bölgedeki bütün paneller
// çizilmeye devam eder; geçişte boş kare olmaz.
void selectTab(const char* window) {
    ImGuiWindow* w = ImGui::FindWindowByName(window);
    if (!w || !w->DockNode) return;
    ImGuiDockNode* node = w->DockNode;
    node->SelectedTabId = w->TabId;
    ImVector<ImGuiWindow*>& list = node->Windows;
    for (int i = 1; i < list.Size; ++i)
        if (list[i] == w) {
            list.erase(list.Data + i);
            list.push_front(w);
            break;
        }
}

// Pencere adının görünen kısmı ("Sahne###Viewport" → "Sahne").
std::string panelLabel(const char* window) {
    const char* hidden = std::strstr(window, "###");
    return tr(hidden ? std::string(window, static_cast<std::size_t>(hidden - window)) : std::string(window));
}

constexpr int regionIndex(Workspace::Region region) { return static_cast<int>(region); }

bool* regionFlag(Workspace::Layout& l, Workspace::Region region) {
    switch (region) {
        case Workspace::Region::Left:   return &l.showLeft;
        case Workspace::Region::Right:  return &l.showRight;
        case Workspace::Region::Bottom: return &l.showBottom;
        default:                        return nullptr;
    }
}
} // namespace

bool EditorApp::regionShown(Workspace::Region region) const {
    Workspace::Layout l = m_layouts[static_cast<std::size_t>(m_workspace)];
    const bool* flag = regionFlag(l, region);
    return flag ? *flag : true;   // orta bölge hep görünür
}

bool EditorApp::panelShown(const char* window) const {
    return regionShown(Workspace::regionOf(m_workspace, window));
}

bool EditorApp::panelWillDraw(const char* window) const {
    const std::string name(window);
    if (name == "Oyun###GameView") return m_showGameView;
    if (name == "Kod Editörü")     return m_showCode;
    if (name == "Konsol")          return m_showConsole;
    if (name == "Profiler")        return m_showProfiler;
    if (name == "Animasyon")       return m_showAnimation;
    if (name == "Durum Makinesi")  return m_showAnimTree;
    if (name == "Tile Paleti")     return m_showTiles;
    if (name == "Geçmiş")          return m_showHistory;
    if (name == "Canlı Oyun")      return m_showRemote;
    return true;   // ana paneller (Hiyerarşi, Inspector, Sahne, Proje) hep çizilir
}

bool EditorApp::tilePaintingActive() const {
    return m_tiles.paintMode && m_showTiles && panelShown("Tile Paleti");
}

void EditorApp::revealPanel(const char* window) {
    const Workspace::Region region = Workspace::regionOf(m_workspace, window);
    if (regionShown(region)) return;
    captureWorkspaceLayout();
    const auto i = static_cast<std::size_t>(m_workspace);
    if (bool* flag = regionFlag(m_layouts[i], region)) *flag = true;
    m_focusMode[i] = false;
    m_resetLayout = true;
    m_prefsDirty = true;
}

void EditorApp::captureWorkspaceLayout() {
    ImGuiDockNode* root = m_dockspaceId ? ImGui::DockBuilderGetNode(m_dockspaceId) : nullptr;
    if (!root || root->Size.x < 64.f || root->Size.y < 64.f) return;
    using Workspace::Region;
    Workspace::Layout& l = m_layouts[static_cast<std::size_t>(m_workspace)];
    const float width = root->Size.x, height = root->Size.y;
    const ImGuiDockNode* left   = l.showLeft   ? regionNode(m_workspace, Region::Left)   : nullptr;
    const ImGuiDockNode* right  = l.showRight  ? regionNode(m_workspace, Region::Right)  : nullptr;
    const ImGuiDockNode* bottom = l.showBottom ? regionNode(m_workspace, Region::Bottom) : nullptr;
    // DockBuilderSplitNode'un kuralı: sol tüm genişliğe, sağ soldan kalana,
    // alt orta sütunun (dock alanıyla aynı) yüksekliğine göre.
    const float leftWidth = left ? left->Size.x : 0.f;
    if (left && leftWidth > 0.f) l.left = leftWidth / width;
    if (right && right->Size.x > 0.f && width - leftWidth > 1.f) l.right = right->Size.x / (width - leftWidth);
    if (bottom && bottom->Size.y > 0.f) l.bottom = bottom->Size.y / height;
    l = Workspace::sanitize(l);
    // Bölgelerin seçili sekmeleri yeniden kurulumdan sonra yine seçili olur.
    for (Region region : { Region::Left, Region::Center, Region::Right, Region::Bottom }) {
        std::string& tab = m_regionTabs[static_cast<std::size_t>(regionIndex(region))];
        tab.clear();
        if (const ImGuiDockNode* node = regionNode(m_workspace, region); node && node->VisibleWindow)
            tab = node->VisibleWindow->Name;
    }
}

void EditorApp::setWorkspace(Workspace::Id id) {
    if (id == m_workspace || id == Workspace::Id::COUNT) return;
    captureWorkspaceLayout();
    m_regionTabs = {};   // başka bölgeler: yeni alan kendi varsayılan sekmelerini seçer
    m_workspace = id;
    m_resetLayout = true;
    m_prefsDirty = true;
    switch (id) {
        case Workspace::Id::Animation:
            m_showAnimation = true;
            m_focusAnimationPanel = true;
            m_focusViewportPanel = true;
            break;
        case Workspace::Id::Code:
            m_showCode = true;
            m_showConsole = true;
            m_focusProjectPanel = true;
            m_focusCodePanel = true;
            break;
        case Workspace::Id::Scene:
        default:
            m_focusProjectPanel = true;
            m_focusViewportPanel = true;
            break;
    }
    m_status = std::string(tr("Çalışma alanı: ")) + Workspace::name(id);
}

void EditorApp::toggleRegion(Workspace::Region region) {
    const auto i = static_cast<std::size_t>(m_workspace);
    bool* flag = regionFlag(m_layouts[i], region);
    if (!flag) return;
    captureWorkspaceLayout();
    *flag = !*flag;
    m_focusMode[i] = false;
    m_resetLayout = true;
    m_prefsDirty = true;
}

void EditorApp::toggleFocusMode() {
    const auto i = static_cast<std::size_t>(m_workspace);
    Workspace::Layout& l = m_layouts[i];
    captureWorkspaceLayout();
    const bool anyShown = l.showLeft || l.showRight || l.showBottom;
    if (!m_focusMode[i] && anyShown) {
        m_beforeFocusMode[i] = l;
        l.showLeft = l.showRight = l.showBottom = false;
        m_focusMode[i] = true;
        m_status = tr("Odak kipi: paneller gizli. Geri getirmek için Ctrl/⌘+. ya da durum çubuğu.");
    } else {
        const Workspace::Layout before = m_focusMode[i] ? m_beforeFocusMode[i] : Workspace::defaults(m_workspace);
        l.showLeft = before.showLeft || !anyShown;
        l.showRight = before.showRight;
        l.showBottom = before.showBottom || !anyShown;
        m_focusMode[i] = false;
        m_status = tr("Paneller geri geldi.");
    }
    m_resetLayout = true;
    m_prefsDirty = true;
}

void EditorApp::applyPanelFocus() {
    // Her istenen panel kendi bölgesinde seçili sekme olur; klavye odağını en
    // son istenen alır. Gizli bölgedeki panel istenirse bölge açılır ve istek
    // bir sonraki karede (yerleşim kurulunca) uygulanır.
    const char* keyboard = nullptr;
    auto focus = [this, &keyboard](bool& flag, const char* window) {
        if (!flag) return;
        if (!panelShown(window)) {
            revealPanel(window);
            return;
        }
        selectTab(window);
        keyboard = window;
        flag = false;
        // Kurulumun bekleyen seçimi bu bölgede açık isteği ezmesin.
        if (m_pendingTabFrames > 0)
            m_pendingTabs[static_cast<std::size_t>(regionIndex(Workspace::regionOf(m_workspace, window)))] = window;
    };
    focus(m_focusProjectPanel, "Proje");
    focus(m_focusCodePanel, "Kod Editörü");
    focus(m_focusAnimationPanel, "Animasyon");
    focus(m_focusAnimTree, "Durum Makinesi");
    focus(m_focusProfilerPanel, "Profiler");
    focus(m_focusViewportPanel, "Sahne###Viewport");
    if (m_focusRequest) {
        if (!panelShown(m_focusRequest)) {
            revealPanel(m_focusRequest);
        } else {
            selectTab(m_focusRequest);
            keyboard = m_focusRequest;
            if (m_pendingTabFrames > 0)
                m_pendingTabs[static_cast<std::size_t>(regionIndex(Workspace::regionOf(m_workspace, m_focusRequest)))] =
                    m_focusRequest;
            m_focusRequest = nullptr;
        }
    }
    if (m_pendingTabFrames > 0) {
        for (const std::string& name : m_pendingTabs)
            if (!name.empty()) selectTab(name.c_str());
        // ImGui klavye odağındaki pencerenin sekmesini her karede seçili tutar;
        // açılışta en son oluşturulan panel (Oyun) odağı alıp ortayı ele
        // geçirmesin: açık istek yoksa odak orta bölgenin seçili sekmesinde.
        const std::string& center = m_pendingTabs[static_cast<std::size_t>(regionIndex(Workspace::Region::Center))];
        if (!keyboard && !center.empty() && m_pendingTabFrames == 1 &&
            !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
            ImGui::SetWindowFocus(center.c_str());
        if (--m_pendingTabFrames == 0) m_pendingTabs = {};
    }
    if (keyboard && ImGui::FindWindowByName(keyboard)) ImGui::SetWindowFocus(keyboard);
}

// ════════════════════════════════════════════════════════════════════════════
//  Ayarlar listesi (başlıktaki ⚙): tema galerisi, yerleşim, yardım
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::drawSettingsMenu() {
    MenuSection(tr("Tema"));
    drawThemeGallery();
    ImGui::Separator();
    drawEditorLanguageMenu();
    ImGui::Separator();
    MenuSection(tr("Yerleşim"));
    m_actions.menuItem("view.focusMode", m_focusMode[static_cast<std::size_t>(m_workspace)]);
    m_actions.menuItem("view.resetLayout");
    ImGui::Separator();
    m_actions.menuItem("project.settings");
    if (m_updates.enabled() &&
        ImGui::MenuItem(tr("Güncellemeleri denetle"), nullptr, &m_checkUpdates)) {
        if (m_checkUpdates) m_updates.start();
        persistEditorPreferences();
    }
    ImGui::Separator();
    m_actions.menuItem("palette.open");
    m_actions.menuItem("help.about");
}

// ════════════════════════════════════════════════════════════════════════════
//  Yerleşimi kurar (ilk açılış, çalışma alanı değişimi, bölge göster/gizle,
//  "Düzeni sıfırla"). size: dock alanının o anki boyutu (oranlar buna göre).
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::setupDockLayout(unsigned int dockspaceId, ImVec2 size) {
    using Workspace::Region;
    const Workspace::Layout l = Workspace::sanitize(m_layouts[static_cast<std::size_t>(m_workspace)]);
    ImGui::DockBuilderRemoveNode(dockspaceId);
    ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspaceId, ImVec2(std::max(size.x, 64.f), std::max(size.y, 64.f)));

    //  ┌──────────┬──────────────────────────┬────────────┐
    //  │   Sol    │   Orta (Sahne, Kod...)   │    Sağ     │
    //  │          ├──────────────────────────┤ (Inspector)│
    //  │          │   Alt (Proje, Konsol)    │            │
    //  └──────────┴──────────────────────────┴────────────┘
    // Orta bölge daima en büyük alanı alır; gizli bölge hiç bölünmez.
    ImGuiID center = dockspaceId;
    ImGuiID left = 0, right = 0, bottom = 0;
    if (l.showLeft)   left   = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left,  l.left,   nullptr, &center);
    if (l.showRight)  right  = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, l.right,  nullptr, &center);
    if (l.showBottom) bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down,  l.bottom, nullptr, &center);

    // Gizli bölgenin panelleri çizilmez; yine de ortaya bağlanır ki bir kare
    // çizilseler bile yüzen pencereye dönüşmesinler.
    auto dock = [&](Region region, ImGuiID node) {
        const Workspace::RegionPanels p = Workspace::panels(m_workspace, region);
        for (int i = 0; i < p.count; ++i) ImGui::DockBuilderDockWindow(p.windows[i], node ? node : center);
    };
    dock(Region::Center, center);
    dock(Region::Left, left);
    dock(Region::Right, right);
    dock(Region::Bottom, bottom);
    // Bölgelerin sekme çubuğunu ImGui değil panel başlığı çizer.
    for (const ImGuiID id : { left, center, right, bottom })
        if (ImGuiDockNode* node = id ? ImGui::DockBuilderGetNode(id) : nullptr)
            node->SetLocalFlags(node->LocalFlags | ImGuiDockNodeFlags_NoTabBar);
    ImGui::DockBuilderFinish(dockspaceId);

    // Seçili sekmeler: korunan seçim (bölge açılıp kapanırken), yoksa bölgenin
    // çizilecek ilk paneli. Yeni düğümün sekme çubuğu bunu ilk karede okur.
    for (Region region : { Region::Left, Region::Center, Region::Right, Region::Bottom }) {
        const ImGuiID id = region == Region::Left ? left : region == Region::Right ? right
                         : region == Region::Bottom ? bottom : center;
        ImGuiDockNode* node = id ? ImGui::DockBuilderGetNode(id) : nullptr;
        if (!node) continue;
        std::string& kept = m_regionTabs[static_cast<std::size_t>(regionIndex(region))];
        const char* chosen = nullptr;
        if (!kept.empty() && Workspace::regionOf(m_workspace, kept.c_str()) == region &&
            panelWillDraw(kept.c_str()))
            chosen = kept.c_str();
        const Workspace::RegionPanels p = Workspace::panels(m_workspace, region);
        for (int i = 0; !chosen && i < p.count; ++i)
            if (panelWillDraw(p.windows[i])) chosen = p.windows[i];
        if (chosen) node->SelectedTabId = tabIdOf(chosen);
        m_pendingTabs[static_cast<std::size_t>(regionIndex(region))] = chosen ? chosen : "";
        kept.clear();
    }
    m_pendingTabFrames = 3;
}

// ════════════════════════════════════════════════════════════════════════════
//  Tema menüsü / sahne zemini / çıkış onayı
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::drawThemeMenu() {
    if (!ImGui::BeginMenu(tr("Tema"))) return;
    drawThemeGallery();
    ImGui::Separator();
    m_actions.menuItem("view.themeEditor");
    ImGui::EndMenu();
}

void EditorApp::openThemeEditor() {
    // Özel tema ilk kez düzenleniyorsa o anki temadan başlar.
    const int preset = m_theme == EditorTheme::Id::Custom ? -1 : static_cast<int>(m_theme);
    if (!EditorTheme::g_customBaseSet) {
        EditorTheme::g_customBase =
            EditorTheme::basePalette(m_theme == EditorTheme::Id::Custom ? EditorTheme::kDefault : m_theme);
        EditorTheme::g_customBaseSet = true;
    }
    if (m_theme != EditorTheme::Id::Custom) {
        m_theme = EditorTheme::Id::Custom;
        EditorTheme::Apply(m_theme);
        persistEditorPreferences();
    }
    m_themeEditor.open(preset);
}

void EditorApp::setEditorLanguage(const std::string& preference) {
    m_language = preference;
    EditorLang::setLanguage(EditorLang::resolve(preference));
    m_status = EditorLang::english() ? "Language: English" : "Dil: Türkçe";
    persistEditorPreferences();
}

void EditorApp::drawEditorLanguageMenu() {
    // Dil adları kendi dillerinde yazılır: yanlış dili seçen kullanıcı da
    // geri dönmeyi bulabilsin. Değişiklik bir sonraki karede bütün arayüze
    // yansır; nesne, dosya ve sahne adları değişmez.
    MenuSection(tr("Editör dili"));
    static const char* const keys[] = { "auto", "tr", "en" };
    const char* labels[] = { tr("Sistem"), "Türkçe", "English" };
    int current = 0;
    for (int i = 0; i < 3; ++i)
        if (m_language == keys[i]) current = i;
    const int picked = EditorUI::Segmented("##editor_language", labels, 3, current);
    if (picked >= 0 && picked != current) setEditorLanguage(keys[picked]);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", tr("Sistem: işletim sisteminin dili Türkçeyse Türkçe, değilse İngilizce."));
}

void EditorApp::drawThemeGallery() {
    // Galeri: her tema, kendi renkleriyle çizilmiş küçük bir editör
    // önizlemesidir. Tıklamak menüyü kapatmaz; temalar yan yana denenebilir.
    const auto& cur = EditorTheme::pal();
    const ImVec2 card(136.f, 70.f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int count = 0;
    const EditorTheme::Id* order = EditorTheme::galleryOrder(count);
    for (int i = 0; i < count; ++i) {
        const auto id = order[i];
        const EditorTheme::Palette p = EditorTheme::palette(id);
        if (i % 2) ImGui::SameLine(0.f, 10.f);
        ImGui::PushID(static_cast<int>(id));
        const bool clicked = ImGui::InvisibleButton("##theme", ImVec2(card.x, card.y + 24.f));
        const bool hov = ImGui::IsItemHovered();
        const bool sel = m_theme == id;
        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx(mn.x + card.x, mn.y + card.y);
        auto col = [](const ImVec4& v) { return EditorTheme::U32(v); };

        dl->AddRectFilled(mn, mx, col(p.canvas), EditorTheme::kRadiusLg);
        // başlık: logo noktası + ortada Oynat hapı
        dl->AddCircleFilled(ImVec2(mn.x + 11.f, mn.y + 9.f), 3.5f, col(p.accent));
        dl->AddRectFilled(ImVec2(mn.x + card.x * 0.5f - 11.f, mn.y + 5.f),
                          ImVec2(mn.x + card.x * 0.5f + 11.f, mn.y + 13.f), col(p.accent2), 4.f);
        // sol panel: seçili satır aksan renginde
        const ImVec2 lp0(mn.x + 6.f, mn.y + 18.f), lp1(mn.x + 44.f, mx.y - 6.f);
        dl->AddRectFilled(lp0, lp1, col(p.bg0), EditorTheme::kRadius);
        dl->AddRectFilled(ImVec2(lp0.x + 4.f, lp0.y + 6.f), ImVec2(lp1.x - 4.f, lp0.y + 12.f),
                          col(EditorTheme::alpha(p.accent, 0.85f)), 2.f);
        for (int r = 0; r < 3; ++r)
            dl->AddRectFilled(ImVec2(lp0.x + 5.f, lp0.y + 17.f + r * 8.f),
                              ImVec2(lp1.x - 8.f - r * 4.f, lp0.y + 20.f + r * 8.f),
                              col(EditorTheme::alpha(p.textDim, 0.7f)), 1.5f);
        // sahne görünümü: temanın düz sahne zemini + bir nesne
        const ImVec2 v0(mn.x + 48.f, mn.y + 18.f), v1(mx.x - 6.f, mx.y - 6.f);
        dl->AddRectFilled(v0, v1, col(ImVec4(p.scene[0], p.scene[1], p.scene[2], 1.f)));
        const ImVec2 oc((v0.x + v1.x) * 0.5f, (v0.y + v1.y) * 0.5f + 2.f);
        dl->AddRectFilled(ImVec2(oc.x - 9.f, oc.y - 9.f), ImVec2(oc.x + 9.f, oc.y + 9.f),
                          col(p.accent), 3.f);
        dl->AddRect(ImVec2(oc.x - 12.f, oc.y - 12.f), ImVec2(oc.x + 12.f, oc.y + 12.f),
                    col(p.accentHi), 3.f, 0, 1.2f);

        dl->AddRect(mn, mx, col(sel ? cur.accent : (hov ? cur.textDim : cur.border)), EditorTheme::kRadiusLg, 0,
                    sel ? 2.f : 1.f);
        dl->AddText(ImVec2(mn.x + 3.f, mx.y + 5.f), col(sel || hov ? cur.text : cur.textDim),
                    EditorTheme::name(id));
        if (clicked && !sel) {
            m_theme = id;
            EditorTheme::Apply(m_theme);     // anında uygula
            m_status = std::string("Tema: ") + EditorTheme::name(id);
            persistEditorPreferences();
        }
        ImGui::PopID();
    }
}

void EditorApp::drawSceneBackdrop(float vw, float vh) {
    // Editör kamerasının gördüğü dünya dikdörtgenini temanın düz sahne zeminiyle kapla.
    EditorTheme::Palette p = EditorTheme::palette(m_theme);
    const glm::vec4 color = { p.scene[0], p.scene[1], p.scene[2], 1.f };

    float halfW = (vw * 0.5f) / m_zoom;
    float halfH = (vh * 0.5f) / m_zoom;
    glm::vec3 center = { m_camPos.x, m_camPos.y, 0.f };
    glm::vec2 size = { halfW * 2.2f, halfH * 2.2f };   // biraz taşır (kenar boşluğu olmasın)

    Renderer2D::drawQuad(center, size, color);
}

void EditorApp::requestQuit() {
    if (anyDocumentDirty()) {
        m_quitError.clear();
        m_quitRequested = true;
        m_openQuitPopup = true;
    }
    else quit();
}

void EditorApp::reloadSceneFromDisk() {
    auto sc = std::make_shared<Scene>("Editor");
    if (!SceneSerializer::readDocument(*sc, m_scenePath, &m_sceneRevision)) {
        m_status = tr("Sahne dosyası okunamadı: ") + m_scenePath + " — " + SceneSerializer::lastError();
        return;
    }
    m_animation.reset();   // eski sahnenin önizlemesi sahneyle birlikte gider
    const bool was3D = sceneLooks3D();
    m_editScene = sc;
    if (sceneLooks3D() != was3D) resetSceneView();
    else {
        cancelSceneGestures();
        m_selection.clear(m_selected);
    }
    m_history.reset(*m_editScene);   // diskteki hal = kaydedilmiş hal
    clearAutosave();
    markDirty(false);
    m_status = tr("Sahne JSON'dan tazelendi: ") + m_scenePath;
}

void EditorApp::drawSceneChangedPopup() {
    const char* title = tr("Sahne dosyası değişti");
    if (m_openSceneChangedPopup) { ImGui::OpenPopup(title); m_openSceneChangedPopup = false; }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted(tr("Açık sahnenin dosyası kod editöründe kaydedildi, ama sahnede"));
    ImGui::TextUnformatted(tr("kaydedilmemiş değişiklikler var."));
    ImGui::Separator();
    if (ImGui::Button(tr("Dosyadaki hali yükle"), ImVec2(170, 0))) {
        reloadSceneFromDisk();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Sahnedeki değişiklikleri koru"), ImVec2(210, 0))) {
        m_status = tr("Sahnedeki değişiklikler korundu. Farklı kaydet ile bir kopya oluşturun.");
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorApp::drawQuitConfirmPopup() {
    if (m_openQuitPopup) { ImGui::OpenPopup(tr("Kaydedilmemiş Değişiklikler")); m_openQuitPopup = false; }

    // ortala
    ImVec2 cn = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(cn, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(tr("Kaydedilmemiş Değişiklikler"), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text(tr("Kaydedilmemiş değişiklikler var:"));
        ImGui::Separator();
        if (m_dirty)
            ImGui::BulletText(tr("Sahne: %s"), m_scenePath.c_str());
        for (std::size_t i = 0; i < m_tabs.size(); ++i)   // diğer sekmeler
            if (static_cast<int>(i) != m_activeTab && m_tabs[i].dirty)
                ImGui::BulletText(tr("Sahne: %s"), m_tabs[i].path.c_str());
        for (auto& d : m_code.dirtyList())
            ImGui::BulletText("%s", d.c_str());
        if (m_translationTable.dirty())
            ImGui::BulletText(tr("Çeviri tablosu: %s"), m_translationTable.path().c_str());
        ImGui::Separator();

        if (!m_quitError.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420.f);
            ImGui::TextUnformatted(m_quitError.c_str());
            ImGui::PopTextWrapPos();
        }
        if (ImGui::Button(tr("Kaydet ve Çık"), ImVec2(130, 0))) {
            if (saveAllDocuments(m_quitError)) {
                m_quitRequested = false;
                ImGui::CloseCurrentPopup();
                quit();
            } else {
                m_status = tr("Çıkış durduruldu: bazı değişiklikler kaydedilemedi.");
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Kaydetmeden Çık"), ImVec2(140, 0))) {
            clearAllAutosaves();   // değişiklikler bilerek atıldı: kurtarma önerilmesin
            ImGui::CloseCurrentPopup();
            quit();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("İptal"), ImVec2(90, 0))) {
            m_quitRequested = false;
            g_restartRequested = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// ════════════════════════════════════════════════════════════════════════════
//  DURUM ÇUBUĞU: sol=mod rozeti + durum mesajı, sağ=canlı metrikler
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::drawStatusBar() {
    const auto& pal = EditorTheme::pal();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::BeginChild("##StatusBar", ImVec2(0.f, 0.f), false,
                      ImGuiWindowFlags_NoScrollbar);

    // Bütün öğeler aynı orta çizgiye hizalanır: rozetler, durum yazısı, FPS
    // hapı ve metrikler. (AlignTextToFramePadding yazıyı rozetten aşağı itiyordu.)
    const float line = ImGui::GetTextLineHeight();
    const float midY = ImGui::GetWindowHeight() * 0.5f;
    const float badgeY = midY - (line + 6.f) * 0.5f;
    const float textY = midY - line * 0.5f;
    ImGui::SetCursorPos(ImVec2(14.f, badgeY));

    // mod rozeti
    if (m_playing) {
        if (m_paused)
            EditorUI::Badge("DURAKLATILDI", IM_COL32(236, 172, 52, 255),
                            IM_COL32(20, 20, 20, 255));
        else
            EditorUI::Badge("OYNANIYOR", IM_COL32(222, 72, 64, 255),
                            IM_COL32_WHITE, /*pulsing*/ true);
    } else {
        EditorUI::Badge(tr("DÜZENLEME"), EditorTheme::U32(EditorTheme::alpha(pal.accent, 0.16f)),
                        EditorTheme::U32(pal.accent));
    }

    // Script derleme durumu (hot reload)
    if (m_hotReload.state() == ScriptHotReload::State::Building) {
        ImGui::SameLine(0.f, 8.f);
        ImGui::SetCursorPosY(badgeY);
        EditorUI::Badge(tr("SCRIPT DERLENİYOR"), EditorTheme::U32(EditorTheme::alpha(pal.accent2, 0.22f)),
                        EditorTheme::U32(pal.accent2), /*pulsing*/ true);
    } else if (m_hotReload.state() == ScriptHotReload::State::NoCompiler) {
        ImGui::SameLine(0.f, 8.f);
        ImGui::SetCursorPosY(badgeY);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        EditorUI::Badge(tr("DERLEYİCİ YOK"), EditorTheme::U32(EditorTheme::alpha(pal.accent2, 0.22f)),
                        EditorTheme::U32(pal.accent2));
        const ImVec2 end(ImGui::GetItemRectMax());
        if (ImGui::IsMouseHoveringRect(at, end)) {
            ImGui::SetTooltip(tr("%s\nTıkla: kurulumu başlat"), m_hotReload.lastError().c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) installScriptCompiler();
        }
    } else if (m_hotReload.state() == ScriptHotReload::State::Failed) {
        ImGui::SameLine(0.f, 8.f);
        ImGui::SetCursorPosY(badgeY);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        EditorUI::Badge(tr("SCRIPT HATASI"), IM_COL32(222, 72, 64, 255), IM_COL32_WHITE);
        const ImVec2 end(ImGui::GetItemRectMax());
        if (ImGui::IsMouseHoveringRect(at, end)) {
            ImGui::SetTooltip(tr("%s\nTıkla: Konsol"), m_hotReload.lastError().c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_showConsole = true;
                m_focusRequest = "Konsol";
            }
        }
    }

    if (m_updates.available()) {
        ImGui::SameLine(0.f, 8.f);
        ImGui::SetCursorPosY(badgeY);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        EditorUI::Badge(tr("GÜNCELLEME"), EditorTheme::U32(EditorTheme::alpha(pal.accent2, 0.22f)),
                        EditorTheme::U32(pal.accent2));
        const ImVec2 end(ImGui::GetItemRectMax());
        if (ImGui::IsMouseHoveringRect(at, end)) {
            ImGui::SetTooltip(tr("CrowEngine %s çıktı.\nTıkla: indirme sayfası"), m_updates.latestVersion().c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) openUrl(m_updates.releasePage());
        }
    }

    ImGui::SameLine(0.f, 10.f);
    ImGui::SetCursorPosY(textY);
    ImGui::PushStyleColor(ImGuiCol_Text, EditorTheme::mix(pal.text, pal.textDim, 0.3f));
    ImGui::TextUnformatted(tr(m_status.c_str()));   // "Hazır" gibi sabit durumlar da çevrilsin
    ImGui::PopStyleColor();

    // sağ blok: sade metrikler. FPS tıklanabilir → Profiler (ayrıntılı
    // kare süresi, draw call, culling ve sahne CPU grafikleri orada).
    {
        auto st = Renderer2D::getStats();
        Scene* sc = m_playing ? SceneManager::getCurrent() : m_editScene.get();
        int ents = sc ? (int)sc->getRegistry().view<TagComponent>().size() : 0;

        char fps[32];
        std::snprintf(fps, sizeof(fps), tr("%.0f FPS"), getFPS());
        char right[128];
        std::snprintf(right, sizeof(right), tr("%u çizim   ·   %d nesne   ·   %%%d"),
                      st.drawCalls, ents, (int)(m_zoom * 100.f));

        const float gap = 18.f;
        const float fpsW = ImGui::CalcTextSize(fps).x + 12.f;
        // Çalışan grafik API'si; tıklayınca Ayarlar › Çizim (bu bilgisayar,
        // editörün API'si; oyununki oradan bir bağlantıyla Proje › Grafik).
        const char* api = RHI::backendName(m_window.getBackend());
        const float apiW = ImGui::CalcTextSize(api).x;
        // Bölge düğmeleri: sol · alt · sağ · odak kipi (yerleşimi tek tıkla sadeleştirir).
        const ImVec2 regionBtn(26.f, line + 6.f);
        const float regionsW = regionBtn.x * 4.f + 2.f * 3.f + gap;
        const float w = regionsW + fpsW + gap + ImGui::CalcTextSize(right).x + gap + apiW;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 20.f,
                                 ImGui::GetWindowWidth() - w - 14.f));
        {
            using EditorUI::Icon;
            using Workspace::Region;
            const bool focusMode = m_focusMode[static_cast<std::size_t>(m_workspace)];
            struct Toggle { const char* id; Icon icon; bool on; const char* action; };
            const Toggle toggles[] = {
                { "##sb_left",   Icon::PanelLeft,   regionShown(Region::Left),   "view.toggleLeft" },
                { "##sb_bottom", Icon::PanelBottom, regionShown(Region::Bottom), "view.toggleBottom" },
                { "##sb_right",  Icon::PanelRight,  regionShown(Region::Right),  "view.toggleRight" },
                { "##sb_focus",  Icon::Focus,       focusMode,                   "view.focusMode" },
            };
            ImGui::SetCursorPosY(midY - regionBtn.y * 0.5f);
            for (int i = 0; i < 4; ++i) {
                if (i) ImGui::SameLine(0.f, 2.f);
                const Toggle& t = toggles[i];
                const EditorAction* action = m_actions.find(t.action);
                std::string tip = action ? std::string(action->displayTitle()) : std::string(t.action);
                if (const std::string keys = m_actions.shortcutText(t.action); !keys.empty())
                    tip += "  (" + keys + ")";
                // Sakin aç/kapa: açıkken simge vurgu renginde, kapalıyken soluk;
                // zemin yalnız fare üstündeyken.
                const ImVec2 at = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton(t.id, regionBtn)) m_actions.run(t.action);
                const bool hov = ImGui::IsItemHovered();
                if (hov && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", tip.c_str());
                ImDrawList* dl = ImGui::GetWindowDrawList();
                if (hov) dl->AddRectFilled(at, ImVec2(at.x + regionBtn.x, at.y + regionBtn.y),
                                           EditorTheme::U32(pal.bg2), 6.f);
                const ImVec4 col = t.on ? pal.accent : (hov ? pal.text : pal.textDim);
                EditorUI::DrawIcon(dl, t.icon, ImVec2(at.x + regionBtn.x * 0.5f, at.y + regionBtn.y * 0.5f),
                                   6.f, EditorTheme::U32(col), 1.6f);
            }
        }
        ImGui::SameLine(0.f, gap);
        // FPS, Profiler'ı açıp kapatan küçük bir haptır (açıkken aksan tonunda).
        {
            const ImVec2 size(fpsW, line + 6.f);
            ImGui::SetCursorPosY(midY - size.y * 0.5f);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##fps", size)) {
                m_showProfiler = !m_showProfiler;
                m_focusProfilerPanel = m_showProfiler;
            }
            const bool hov = ImGui::IsItemHovered();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 mx(at.x + size.x, at.y + size.y);
            if (m_showProfiler || hov)
                dl->AddRectFilled(at, mx, EditorTheme::U32(m_showProfiler
                                          ? EditorTheme::alpha(pal.accent, 0.18f) : pal.bg2),
                                  size.y * 0.5f);
            const ImVec2 ts = ImGui::CalcTextSize(fps);
            dl->AddText(ImVec2(at.x + (size.x - ts.x) * 0.5f, at.y + (size.y - ts.y) * 0.5f),
                        EditorTheme::U32(m_showProfiler ? pal.accent : pal.textDim), fps);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(tr("Profiler'ı aç/kapat\n%s"),
                              getConfig().vsync ? tr("VSync açık: FPS ekran hızına kilitli.")
                                                : tr("VSync kapalı: ham FPS ölçülüyor."));
        ImGui::SameLine(0.f, gap);
        ImGui::SetCursorPosY(textY);
        ImGui::TextDisabled("%s", right);
        ImGui::SameLine(0.f, gap);
        ImGui::SetCursorPosY(textY);
        {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##sb_api", ImVec2(apiW, line))) openSettings(SettingsWindow::Page::EditorRendering);
            const float hover = EditorAnim::itemHover();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                const GraphicsDevice* dev = RHI::device();
                ImGui::SetTooltip(tr("Grafik API'si: %s · %s\nTıkla: Ayarlar › Çizim"), api, dev ? dev->deviceName() : "");
            }
            ImGui::GetWindowDrawList()->AddText(at, EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.text, hover)), api);
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

// ════════════════════════════════════════════════════════════════════════════
//  v3.5 — OYUN ÖNİZLEME: primary kameranın CANLI görüntüsü (Unity 'Game')
//  Panel neyse oyuncunun çözünürlüğü odur — kamerayı editörde kaydır,
//  oyuncunun tam olarak ne göreceğini yan panelde izle.
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::drawGameView() {
    if (!m_showGameView) {
        m_gameViewVisible = false;
        return;
    }
    m_gameViewVisible = EditorUI::BeginPanel(kGameViewWindow, &m_showGameView);
    if (!m_gameViewVisible) { ImGui::End(); return; }

    if (m_playing) {
        ImGui::TextDisabled(tr("Oynarken oyun Sahne sekmesinde görünür."));
        ImGui::End();
        return;
    }
    if (!m_editScene || !m_editScene->hasCamera()) {
        ImGui::TextWrapped(tr("Sahnede ana kamera yok."));
        ImGui::TextDisabled(tr("Sahnede + Ekle > Kamera ile ekleyin;\n"
                            "Inspector'da 'Ana kamera' işaretli olsun."));
        ImGui::End();
        return;
    }

    ImVec2 avail = ImGui::GetContentRegionAvail();
    avail.x = std::max(avail.x, 8.f);
    avail.y = std::max(avail.y, 8.f);
    m_gameViewSize = { avail.x, avail.y };   // GL fazı gelecek frame bu boyuta çizer

    ImGui::Image((ImTextureID)ImGuiBackend::textureId(m_gameFbo.getColorTexture()),
                 avail, ImVec2(0, 1), ImVec2(1, 0));

    // köşe: çözünürlük etiketi
    ImDrawList* dl = ImGui::GetWindowDrawList();
    char res[64];
    if (Application::screenScaling().mode == StretchMode::Disabled)
        std::snprintf(res, sizeof(res), "%dx%d", (int)avail.x, (int)avail.y);
    else   // ölçeklemede oyunun gördüğü (mantıksal) çözünürlük de
        std::snprintf(res, sizeof(res), tr("%dx%d · oyun %dx%d"), (int)avail.x, (int)avail.y,
                      (int)std::lround(m_previewLayout.viewW), (int)std::lround(m_previewLayout.viewH));
    ImVec2 p(ImGui::GetItemRectMin().x + 8.f, ImGui::GetItemRectMax().y - 24.f);
    dl->AddRectFilled(p, ImVec2(p.x + ImGui::CalcTextSize(res).x + 12.f, p.y + 18.f),
                      IM_COL32(0, 0, 0, 140), 4.f);
    dl->AddText(ImVec2(p.x + 6.f, p.y + 2.f), IM_COL32(230, 230, 230, 220), res);

    ImGui::End();
}

// ════════════════════════════════════════════════════════════════════════════
//  Pencere geometrisi
//
//  Editör son kullanılan konum ve boyutla açılır; ekran düzeni değiştiyse
//  pencere görünür alana sığdırılır. İlk açılışta ekranın kullanılabilir
//  alanının büyük kısmını kaplar. Proje seçimi (açılış ekranı) derli toplu
//  bir pencerede başlar, proje açılınca editör boyutuna büyür.
// ════════════════════════════════════════════════════════════════════════════
namespace {
// Ekranın kullanılabilir alanı (macOS'ta menü çubuğu ve Dock, Windows'ta
// görev çubuğu hariç).
SDL_Rect usableBounds(int display) {
    SDL_Rect r{ 0, 0, 1280, 800 };
    if (display < 0) display = 0;
    if (SDL_GetDisplayUsableBounds(display, &r) != 0) SDL_GetDisplayBounds(display, &r);
    return r;
}

// Dikdörtgenin yeterince göründüğü ekran; yoksa -1 (ekran çıkarılmış).
int displayShowing(const SDL_Rect& rect) {
    const int count = SDL_GetNumVideoDisplays();
    for (int i = 0; i < count; ++i) {
        SDL_Rect bounds, overlap;
        if (SDL_GetDisplayUsableBounds(i, &bounds) != 0) continue;
        if (SDL_IntersectRect(&rect, &bounds, &overlap) && overlap.w >= 200 && overlap.h >= 120) return i;
    }
    return -1;
}

void centerIn(SDL_Window* window, const SDL_Rect& bounds, int w, int h) {
    SDL_SetWindowSize(window, w, h);
    SDL_SetWindowPosition(window, bounds.x + (bounds.w - w) / 2, bounds.y + (bounds.h - h) / 2);
}
} // namespace

void EditorApp::restoreWindowGeometry(bool launcher) {
    SDL_Window* window = getWindow().getSDLWindow();
    // Otomasyon (ekran görüntüleri, tarama) pencere boyutunu kendisi verir.
    if (!window || std::getenv("CROWENGINE_WINDOW_SIZE")) return;
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) return;
    const int current = std::max(0, SDL_GetWindowDisplayIndex(window));
    if (launcher) {
        const SDL_Rect b = usableBounds(current);
        centerIn(window, b, std::min(1120, b.w * 88 / 100), std::min(720, b.h * 88 / 100));
        m_launcherSized = true;
        return;
    }
    m_launcherSized = false;
    const WindowGeometry& g = m_editorGeometry;
    if (g.valid) {
        SDL_Rect r{ g.x, g.y, g.w, g.h };
        if (const int display = displayShowing(r); display >= 0) {
            const SDL_Rect b = usableBounds(display);
            r.w = std::min(r.w, b.w);
            r.h = std::min(r.h, b.h);
            r.x = std::clamp(r.x, b.x, b.x + b.w - r.w);
            r.y = std::clamp(r.y, b.y, b.y + b.h - r.h);
            SDL_SetWindowSize(window, r.w, r.h);
            SDL_SetWindowPosition(window, r.x, r.y);
            if (g.maximized) SDL_MaximizeWindow(window);
            return;
        }
    }
    // İlk açılış ya da kayıtlı ekran artık yok: kullanılabilir alanın çoğu, ortada.
    const SDL_Rect b = usableBounds(current);
    centerIn(window, b, b.w * 92 / 100, b.h * 92 / 100);
}

void EditorApp::rememberWindowGeometry() {
    SDL_Window* window = getWindow().getSDLWindow();
    // Açılış ekranının küçük penceresi editörün boyutu sayılmaz.
    if (!window || m_showProjectManager || !m_hasProject || m_launcherSized ||
        std::getenv("CROWENGINE_WINDOW_SIZE"))
        return;
    const Uint32 flags = SDL_GetWindowFlags(window);
    if (flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED)) return;
    if (flags & SDL_WINDOW_MAXIMIZED) {
        // Büyütülmüşken normal boyut korunur; yalnız durum kaydedilir.
        if (!m_editorGeometry.valid) {
            SDL_GetWindowPosition(window, &m_editorGeometry.x, &m_editorGeometry.y);
            SDL_GetWindowSize(window, &m_editorGeometry.w, &m_editorGeometry.h);
            m_editorGeometry.valid = m_editorGeometry.w >= 320 && m_editorGeometry.h >= 240;
        }
        m_editorGeometry.maximized = true;
        return;
    }
    WindowGeometry g;
    SDL_GetWindowPosition(window, &g.x, &g.y);
    SDL_GetWindowSize(window, &g.w, &g.h);
    g.valid = g.w >= 320 && g.h >= 240;
    if (g.valid) m_editorGeometry = g;
}

void EditorApp::fitWindowForEditor() {
    if (m_launcherSized) restoreWindowGeometry(/*launcher=*/false);
}

// ════════════════════════════════════════════════════════════════════════════
//  Panel başlığı — bütün panellerde aynı dil
//
//  Solda bölgenin panelleri (sekme), etkin olanın altında kayan vurgu
//  çizgisi; sağda panelin yalnız birkaç eylemi (ara, +, ⋯). Sağ tık bir
//  sekmede ikincil paneli kapatır. Panel içerikleri kendi araç çubuklarını
//  çizmez: bir şeye nereden ulaşılacağı her panelde aynıdır.
// ════════════════════════════════════════════════════════════════════════════
bool EditorApp::closePanel(const char* window) {
    const std::string name(window);
    bool* flag = name == "Oyun###GameView" ? &m_showGameView
               : name == "Kod Editörü"     ? &m_showCode
               : name == "Konsol"          ? &m_showConsole
               : name == "Profiler"        ? &m_showProfiler
               : name == "Animasyon"       ? &m_showAnimation
               : name == "Durum Makinesi"  ? &m_showAnimTree
               : name == "Tile Paleti"     ? &m_showTiles
               : name == "Geçmiş"          ? &m_showHistory
               : name == "Canlı Oyun"      ? &m_showRemote
               : nullptr;
    if (!flag) return false;
    *flag = false;
    if (flag == &m_showAnimation) m_animation.endPreview(m_editScene.get());
    m_prefsDirty = true;
    return true;
}

void EditorApp::drawPanelHeader(const char* window, const EditorUI::HeaderActions& actions) {
    const auto& pal = EditorTheme::pal();
    ImGuiWindow* self = ImGui::GetCurrentWindow();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Sağdaki eylemleri panel çizdi (sağdan sola); sekmeler onların soluna sığar.
    const ImVec2 barMin = actions.min(), barMax = actions.max();
    const float cy = (barMin.y + barMax.y) * 0.5f;

    // Sekmeler: bölgede çizilen paneller, çalışma alanının sırasıyla. Yüzen ya
    // da bölgesiz bir pencerede yalnız kendi adı.
    std::vector<const char*> tabs;
    if (self->DockNode) {
        const Workspace::RegionPanels p =
            Workspace::panels(m_workspace, Workspace::regionOf(m_workspace, window));
        for (int i = 0; i < p.count; ++i)
            if (panelWillDraw(p.windows[i])) tabs.push_back(p.windows[i]);
    }
    if (std::find_if(tabs.begin(), tabs.end(),
                     [&](const char* t) { return std::strcmp(t, window) == 0; }) == tabs.end())
        tabs.assign(1, window);

    // Başlığın altında panel boyunca ince çizgi; seçili sekmenin huzmesi
    // bu çizginin üstüne oturur.
    dl->AddLine(ImVec2(self->Pos.x, barMax.y - 0.5f), ImVec2(self->Pos.x + self->Size.x, barMax.y - 0.5f),
                EditorTheme::U32(pal.light ? pal.border : EditorTheme::mix(pal.border, pal.edge, 0.25f)), 1.f);

    // Sekme adları vurgu yüzüyle (Medium); seçili olmayanlar soluk.
    ImFont* tabFont = EditorUI::StrongFont();
    const float tabSize = ImGui::GetFontSize();
    ImGui::PushClipRect(barMin, ImVec2(std::max(barMin.x, actions.left() - 6.f), barMax.y), true);
    float x = barMin.x + 14.f;
    float activeX = x, activeW = 0.f;
    for (const char* tab : tabs) {
        const std::string label = panelLabel(tab);
        const ImVec2 ts = tabFont->CalcTextSizeA(tabSize, FLT_MAX, 0.f, label.c_str());
        const bool active = std::strcmp(tab, window) == 0;
        ImGui::PushID(tab);
        ImGui::SetCursorScreenPos(ImVec2(x - 6.f, barMin.y));
        const bool clicked = ImGui::InvisibleButton("##tab", ImVec2(ts.x + 12.f, barMax.y - barMin.y));
        const bool hov = ImGui::IsItemHovered();
        const float hoverT = EditorAnim::approach(ImGui::GetItemID(), hov ? 1.f : 0.f, 16.f);
        // Ana paneller (Hiyerarşi, Inspector, Sahne, Proje) kapanmaz; ikinciller
        // sağ tıkla kapatılır ve Görünüm menüsünden yeniden açılır.
        const bool closable = panelWillDraw(tab) && !(std::strcmp(tab, "Hiyerarşi") == 0 ||
            std::strcmp(tab, "Inspector") == 0 || std::strcmp(tab, "Sahne###Viewport") == 0 ||
            std::strcmp(tab, "Proje") == 0);
        if (closable && ImGui::BeginPopupContextItem("##tab_menu")) {
            if (ImGui::MenuItem(tr("Paneli kapat"))) closePanel(tab);
            ImGui::EndPopup();
        }
        ImGui::PopID();
        if (clicked && !active) selectTab(tab);
        const ImVec4 col = active ? pal.text : EditorTheme::mix(pal.textDim, pal.text, hoverT * 0.7f);
        dl->AddText(tabFont, tabSize, ImVec2(x, cy - ts.y * 0.5f - 1.f), EditorTheme::U32(col), label.c_str());
        if (active) { activeX = x; activeW = ts.x; }
        x += ts.x + 22.f;
    }
    // Kayan vurgu çizgisi: düğüm başına; sekme değişince yeni yerine akar.
    const ImGuiID lineId = self->DockNode ? self->DockNode->ID : self->ID;
    // Düğüm kimlikleri küçük sayılardır (1, 2, 3…): XOR ile türetilen
    // anahtarlar komşu düğümlerde çakışır; tohumlu hash kullanılır.
    const float lx = EditorAnim::glide(ImHashStr("##tab_line_x", 0, lineId), activeX - barMin.x, 20.f);
    const float lw = EditorAnim::glide(ImHashStr("##tab_line_w", 0, lineId), activeW, 20.f);
    dl->AddRectFilled(ImVec2(barMin.x + lx, barMax.y - EditorTheme::kBeam), ImVec2(barMin.x + lx + lw, barMax.y),
                      EditorTheme::U32(pal.light ? pal.accentLo : pal.accent));
    ImGui::PopClipRect();
}

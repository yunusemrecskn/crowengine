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
#include <imgui_internal.h>   // DockBuilder API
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
//  EditorApp — Başlık çubuğu: menüler, sahne listesi, oynatma ve kaydetme grupları.
//  (Faz B10c: EditorApp.cpp alanlarına bölündü; sınıf Editor/App/EditorApp.h.)
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;
using namespace Picking;

// ════════════════════════════════════════════════════════════════════════════
//  BAŞLIK ÇUBUĞU — tek satır
//    sol:  fener · Dosya Düzen Görünüm Yardım · çalışma alanı (Sahne·Animasyon·Kod)
//    orta: Oynat ▾ (oynarken Durdur · Duraklat · Tek kare)
//    sağ:  sahne ▾ · geri al · yinele · Kaydet ▾ · ⚙
//  Sahne araçları (seç/taşı/döndür/ölçekle, kenetleme, ekle) Sahne panelinin
//  üstündedir; başlıkta yalnız bütün editörü ilgilendiren eylemler durur.
//  Oynarken başlığın alt kenarında fener ışığı yanar.
// ════════════════════════════════════════════════════════════════════════════
namespace {
// Başlık çubuğu dar aralıkla çizilir; açılan listeler normal, ferah
// aralıkla çizilsin diye liste süresince stil geri alınır.
struct HeaderPopupStyle {
    HeaderPopupStyle() {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 8.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f, 10.f));
    }
    ~HeaderPopupStyle() { ImGui::PopStyleVar(2); }
};
} // namespace

void EditorApp::drawToolbar() {
    using EditorUI::Icon;
    using EditorUI::ToolButton;
    const auto& pal = EditorTheme::pal();
    const ImVec2 BTN(30.f, 28.f);
    const float kBarH = 46.f;
    const bool edit = !m_playing;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.f, 0.f));
    ImGui::BeginChild("##Header", ImVec2(0.f, kBarH), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    const float barW = ImGui::GetWindowWidth();
    const float y = (kBarH - BTN.y) * 0.5f;

    // ── Karga işareti (tıklayınca Proje Yöneticisi) ─────────────────────
    {
        const float s = 26.f;
        const ImVec2 mn(wp.x + 14.f, wp.y + (kBarH - s) * 0.5f);
        ImGui::SetCursorScreenPos(mn);
        if (ImGui::InvisibleButton("##brand", ImVec2(s, s))) m_actions.run("project.manager");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip(tr("CrowEngine %s\nTıkla: Proje Yöneticisi"), ProjectSettings::engineVersion());
        EditorUI::DrawBrandMark(dl, mn, s);
    }
    ImGui::SetCursorPos(ImVec2(50.f, y));

    // ── Menüler: tıkla aç; biri açıkken diğerlerinin üstüne gelmek geçer ──
    struct HeaderMenu { const char* label; const char* button; const char* popup; };
    static const HeaderMenu menus[] = {
        { "Dosya",   "##hb_file", "##hm_file" },
        { "Düzen",   "##hb_edit", "##hm_edit" },
        { "Görünüm", "##hb_view", "##hm_view" },
        { "Yardım",  "##hb_help", "##hm_help" },
    };
    bool anyMenuOpen = false;
    for (const HeaderMenu& m : menus) anyMenuOpen |= ImGui::IsPopupOpen(m.popup);

    auto sceneListItems = [this] {
        const std::string current = relativeToProject(m_scenePath);
        if (m_sceneList.empty()) ImGui::TextDisabled(tr("Projede sahne dosyası yok."));
        for (const std::string& rel : m_sceneList) {
            const bool isCurrent = rel == current;
            if (ImGui::MenuItem(rel.c_str(), rel == m_startScene ? tr("başlangıç") : nullptr,
                                isCurrent, !m_playing) && !isCurrent)
                requestOpenScene((std::filesystem::path(m_projectRoot) / rel).string());
        }
    };

    auto menuBody = [&](int index) {
        switch (index) {
        case 0:   // Dosya
            MenuSection(tr("Proje"));
            m_actions.menuItem("project.manager");
            m_actions.menuItem("project.open");
            m_actions.menuItem("project.settings");
            m_actions.menuItem(m_restricted ? "project.trust" : "project.untrust");
            MenuSection(tr("Sahne"));
            m_actions.menuItem("scene.new");
            if (ImGui::BeginMenu(tr("Sahne aç"), edit)) {
                if (ImGui::IsWindowAppearing()) refreshSceneList();
                sceneListItems();
                ImGui::EndMenu();
            }
            m_actions.menuItem("scene.save");
            m_actions.menuItem("project.saveAll");
            m_actions.menuItem("scene.saveAs");
            m_actions.menuItem("scene.settings");
            MenuSection(tr("İçe aktar"));
            m_actions.menuItem("project.import");
            m_actions.menuItem("project.importTiled");
            MenuSection(tr("Oyun"));
            m_actions.menuItem("project.translations");
            m_actions.menuItem("game.export");
            if (m_hotReload.enabled()) m_actions.menuItem("scripts.rebuild");
            ImGui::Separator();
            m_actions.menuItem("app.quit");
            break;
        case 1:   // Düzen
            MenuSection(tr("Sahne"));
            m_actions.menuItem("edit.undo");
            m_actions.menuItem("edit.redo");
            MenuSection(tr("Seçili nesne"));
            if (ImGui::BeginMenu(tr("Nesne ekle"), edit)) {
                EntityTemplates::Kind kind{};
                if (EntityTemplates::drawMenu(kind)) spawnTemplate(kind, m_camPos);
                ImGui::EndMenu();
            }
            m_actions.menuItem("edit.cut");
            m_actions.menuItem("edit.copy");
            m_actions.menuItem("edit.paste");
            m_actions.menuItem("edit.duplicate");
            m_actions.menuItem("edit.delete");
            m_actions.menuItem("edit.focus");
            m_actions.menuItem("edit.savePrefab");
            MenuSection(tr("Bul"));
            m_actions.menuItem("project.quickOpen");
            m_actions.menuItem("project.findInFiles");
            MenuSection(tr("Sahne görünümü"));
            ImGui::MenuItem(tr("Izgaraya kenetle"), nullptr, &m_snap, edit);
            m_actions.menuItem("view.colliders", Application::showColliders());
            break;
        case 2: { // Görünüm
            MenuSection(tr("Çalışma alanı"));
            m_actions.menuItem("workspace.scene", m_workspace == Workspace::Id::Scene);
            m_actions.menuItem("workspace.animation", m_workspace == Workspace::Id::Animation);
            m_actions.menuItem("workspace.code", m_workspace == Workspace::Id::Code);
            MenuSection(tr("Bölgeler"));
            m_actions.menuItem("view.toggleLeft", regionShown(Workspace::Region::Left));
            m_actions.menuItem("view.toggleRight", regionShown(Workspace::Region::Right));
            m_actions.menuItem("view.toggleBottom", regionShown(Workspace::Region::Bottom));
            m_actions.menuItem("view.focusMode", m_focusMode[static_cast<std::size_t>(m_workspace)]);
            MenuSection("Paneller");
            bool changed = false;
            changed |= ImGui::MenuItem(tr("Oyun"), nullptr, &m_showGameView);
            changed |= ImGui::MenuItem(tr("Kod Editörü"), nullptr, &m_showCode);
            if (ImGui::MenuItem(tr("Konsol"), nullptr, &m_showConsole) && m_showConsole) {
                changed = true;
                m_focusRequest = tr("Konsol");
            }
            if (ImGui::MenuItem(tr("Profiler"), nullptr, &m_showProfiler) && m_showProfiler)
                m_focusProfilerPanel = true;
            if (ImGui::MenuItem(tr("Animasyon"), nullptr, &m_showAnimation) && m_showAnimation)
                m_focusAnimationPanel = true;
            if (ImGui::MenuItem("Tile Paleti", nullptr, &m_showTiles) && m_showTiles)
                m_focusRequest = tr("Tile Paleti");
            if (ImGui::MenuItem("Geçmiş", nullptr, &m_showHistory) && m_showHistory)
                m_focusRequest = tr("Geçmiş");
            if (ImGui::MenuItem("Durum Makinesi", nullptr, &m_showAnimTree)) {
                if (m_showAnimTree) m_focusAnimTree = true;
                changed = true;
            }
            if (ImGui::MenuItem("Canlı Oyun (ayrı pencere)", nullptr, &m_showRemote) && m_showRemote)
                m_focusRequest = tr("Canlı Oyun");
            if (changed) m_prefsDirty = true;
            ImGui::Separator();
            drawThemeMenu();
            m_actions.menuItem("view.resetLayout");
            break;
        }
        case 3:   // Yardım
            m_actions.menuItem("help.guide");
            m_actions.menuItem("help.fileTypes");
            ImGui::Separator();
            m_actions.menuItem("palette.open");
            m_actions.menuItem("view.shortcuts");
            m_actions.menuItem("help.about");
            if (m_actions.find("scripts.installCompiler") && m_hotReload.enabled()) {
                ImGui::Separator();
                m_actions.menuItem("scripts.installCompiler");
            }
            break;
        default: break;
        }
    };

    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine(0.f, 2.f);
        const ImVec2 sz(ImGui::CalcTextSize(tr(menus[i].label)).x + 20.f, BTN.y);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(menus[i].button, sz);
        const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);
        const bool open = ImGui::IsPopupOpen(menus[i].popup);
        const bool requested = m_openHeaderMenu == i && ImGui::GetFrameCount() > 5;
        if (requested) m_openHeaderMenu = -1;
        if (!open && (clicked || requested || (hovered && anyMenuOpen)))
            ImGui::OpenPopup(menus[i].popup);

        const bool lit = ImGui::IsPopupOpen(menus[i].popup);
        if (lit || hovered)
            dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y),
                              EditorTheme::U32(lit ? pal.bg2 : pal.bg1), 6.f);
        const ImVec2 ts = ImGui::CalcTextSize(tr(menus[i].label));
        dl->AddText(ImVec2(pos.x + (sz.x - ts.x) * 0.5f, pos.y + (sz.y - ts.y) * 0.5f),
                    EditorTheme::U32(lit || hovered ? pal.text
                                                    : EditorTheme::mix(pal.text, pal.textDim, 0.3f)),
                    tr(menus[i].label));

        ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y + sz.y + 6.f));
        if (HeaderPopupStyle popupStyle; ImGui::BeginPopup(menus[i].popup)) {
            menuBody(i);
            ImGui::EndPopup();
        }
    }

    // ── Sağ grubun genişliği önce ölçülür: orta grup ikisinin arasına sığar ──
    std::string sceneLabel = std::filesystem::path(m_scenePath).stem().string();
    if (sceneLabel.empty()) sceneLabel = tr("Adsız");
    if (sceneLabel.size() > 22) sceneLabel = sceneLabel.substr(0, 21) + "…";
    const ImVec2 sceneText = ImGui::CalcTextSize(sceneLabel.c_str());
    const ImVec2 SAVE(92.f, BTN.y);
    const float leftAfterMenus = ImGui::GetCursorScreenPos().x;

    // Dar pencerede yazılar düşer, simgeler kalır.
    const bool roomy = barW >= 1360.f;
    const ImVec2 SCENE(std::clamp(sceneText.x + 62.f, roomy ? 130.f : 104.f, roomy ? 260.f : 180.f), BTN.y);
    const float rightW = SCENE.x + 12.f + BTN.x * 2.f + 4.f + 17.f + SAVE.x + 1.f + 16.f + 10.f + BTN.x;

    // ── Çalışma alanı seçici ─────────────────────────────────────────────
    EditorUI::VSep(18.f);
    {
        static const Icon icons[] = { Icon::Scene, Icon::Film, Icon::Code };
        static const char* labels[] = { "Sahne", "Animasyon", "Kod" };
        static const char* tips[] = { Workspace::tooltip(Workspace::Id::Scene),
                                      Workspace::tooltip(Workspace::Id::Animation),
                                      Workspace::tooltip(Workspace::Id::Code) };
        ImGui::SetCursorPosY(y);
        const int hit = EditorUI::IconSegmented("##workspaces", icons, labels, 3,
                                                static_cast<int>(m_workspace), BTN.y, roomy, tips);
        if (hit >= 0) setWorkspace(static_cast<Workspace::Id>(hit));
    }
    const float afterLeftX = ImGui::GetItemRectMax().x - wp.x;
    (void)leftAfterMenus;

    // ── ORTA: oynatma grubu ──────────────────────────────────────────────
    //  Düzenlerken yalnız "Oynat"; oynarken Durdur · Duraklat · Tek kare.
    {
        const ImVec2 PLAY(m_playing ? 100.f : 98.f, BTN.y);
        const float arrowW = 16.f;
        const float groupW = PLAY.x + 1.f + arrowW + (m_playing ? 4.f + BTN.x + 4.f + BTN.x : 0.f);
        const float rightStart = barW - rightW - 14.f;
        float cx = (barW - groupW) * 0.5f;
        cx = std::min(cx, rightStart - groupW - 20.f);
        cx = std::max(cx, afterLeftX + 20.f);
        if (m_playing)
            dl->AddRectFilled(ImVec2(wp.x + cx - 4.f, wp.y + y - 4.f),
                              ImVec2(wp.x + cx + groupW + 4.f, wp.y + y + BTN.y + 4.f),
                              EditorTheme::U32(pal.bg1), 11.f);

        ImGui::SetCursorPos(ImVec2(cx, y));
        const ImU32 STOP  = IM_COL32(222, 84, 64, 255);
        const ImU32 AMBER = EditorTheme::U32(pal.accent);
        if (EditorUI::FilledButton("tb_play", m_playing ? Icon::Stop : Icon::Play,
                                   m_playing ? tr("Durdur") : tr("Oynat"), m_playing ? STOP : AMBER, PLAY,
                                   m_playing ? tr("Durdur ve editöre dön  (F5)") : tr("Oynat  (F5)"),
                                   m_playing || !m_restricted)) {
            if (m_playing) stopPlay(); else startPlay();
        }
        ImGui::SameLine(0.f, 1.f);
        EditorUI::DropdownArrow("tb_play_more", "##play_opts", wp.x + cx,
                                ImVec2(arrowW, BTN.y), true, tr("Oynatma ayarları"));
        if (HeaderPopupStyle popupStyle; ImGui::BeginPopup("##play_opts")) {
            MenuSection(tr("Oynatma"));
            m_actions.menuItem("play.window");
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(tr("Oyunu editörsüz, dışa aktarılmış gibi kendi penceresinde açar\n"
                                  "(Ayarlar > Görüntü'deki pencere boyutu ve çizim arka ucuyla)."));
            ImGui::Separator();
            ImGui::MenuItem(tr("Oynarken müzik çal"), nullptr, &m_playMusic);
            {
                // GameData::save kayıtları (editörde projenin .crowengine/saves klasörü).
                const auto saves = gameSaveDirectory();
                std::error_code ec;
                const bool anySave = !saves.empty() && !std::filesystem::is_empty(saves, ec) && !ec;
                if (ImGui::MenuItem(tr("Oyun kayıtlarını ve ayarlarını sil..."), nullptr, false, edit && anySave))
                    m_confirmClearSaves = true;
            }
            drawLanguageMenu();
            ImGui::EndPopup();
        }
        if (m_playing) {
            ImGui::SameLine();
            if (ToolButton("tb_pause", Icon::Pause, m_paused, true,
                           tr("Duraklat  (F6)\nSimülasyon donar, çizim sürer."), BTN, AMBER)) {
                m_paused = !m_paused;
                if (!m_paused) m_stepOnce = false;
            }
            ImGui::SameLine();
            if (ToolButton("tb_step", Icon::Step, false, m_paused,
                           m_paused ? tr("Tek kare ilerlet  (F7)")
                                    : tr("Tek kare ilerlet  (F7)\nÖnce oyunu duraklatın."),
                           BTN))
                m_stepOnce = true;
        }
    }

    // ── SAĞ: sahne · geçmiş · kaydet · ayarlar ───────────────────────────
    ImGui::SameLine();
    ImGui::SetCursorPos(ImVec2(std::max(ImGui::GetCursorPosX() + 20.f, barW - rightW - 14.f), y));
    {
        // Sahne çipi: açık sahnenin adı; tıklayınca sahne listesi.
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##scene_chip", SCENE);
        const bool hovered = ImGui::IsItemHovered();
        const bool open = ImGui::IsPopupOpen("##scene_list");
        if ((ImGui::IsItemClicked(ImGuiMouseButton_Left) || m_openSceneList) && !open) {
            m_sceneListDirty = true;              // liste her açılışta tazelenir
            ImGui::OpenPopup("##scene_list");
        }
        m_openSceneList = false;                  // Ctrl/⌘+O isteği tüketildi
        const ImVec2 mx(pos.x + SCENE.x, pos.y + SCENE.y);
        dl->AddRectFilled(pos, mx, EditorTheme::U32(open || hovered ? pal.bg2 : pal.bg1), EditorTheme::kRadiusLg);
        const float cy = pos.y + SCENE.y * 0.5f;
        EditorUI::DrawIcon(dl, Icon::Scene, ImVec2(pos.x + 17.f, cy), 6.f,
                           EditorTheme::U32(pal.accent), 1.6f);
        ImGui::PushClipRect(ImVec2(pos.x + 30.f, pos.y), ImVec2(mx.x - 24.f, mx.y), true);
        dl->AddText(ImVec2(pos.x + 32.f, cy - sceneText.y * 0.5f), EditorTheme::U32(pal.text),
                    sceneLabel.c_str());
        ImGui::PopClipRect();
        if (m_dirty)   // kaydedilmemiş değişiklik: adın yanında ikinci renkte nokta
            dl->AddCircleFilled(ImVec2(std::min(pos.x + 32.f + sceneText.x + 9.f, mx.x - 26.f), cy), 3.5f,
                                EditorTheme::U32(pal.accent2));
        EditorUI::DrawChevron(dl, ImVec2(mx.x - 14.f, cy + 0.5f), 3.6f,
                              EditorTheme::U32(pal.textDim));
        if (hovered && !open && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip(tr("Sahne: %s%s\nTıkla: projedeki sahneler  (Ctrl/⌘+O)"),
                              relativeToProject(m_scenePath).c_str(),
                              m_dirty ? tr("\nKaydedilmemiş değişiklik var.") : "");

        ImGui::SetNextWindowPos(ImVec2(pos.x, mx.y + 6.f));
        if (HeaderPopupStyle popupStyle; ImGui::BeginPopup("##scene_list")) {
            if (m_sceneListDirty) refreshSceneList();
            MenuSection(tr("Projedeki sahneler"));
            sceneListItems();
            ImGui::Separator();
            m_actions.menuItem("scene.new");
            m_actions.menuItem("scene.saveAs");
            m_actions.menuItem("scene.makeStart", relativeToProject(m_scenePath) == m_startScene);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(tr("Oyun bu sahneyle açılır (dışa aktarılan oyun dahil)."));
            m_actions.menuItem("scene.settings");
            ImGui::EndPopup();
        }
    }
    ImGui::SameLine(0.f, 12.f);
    if (ToolButton("tb_undo", Icon::Undo, false,
                   edit && m_history.canUndo(), tr("Sahnede geri al  (Ctrl/⌘+Z)"), BTN))
        doUndo();
    ImGui::SameLine();
    if (ToolButton("tb_redo", Icon::Redo, false,
                   edit && m_history.canRedo(), tr("Sahnede yinele  (Ctrl/⌘+Y)"), BTN))
        doRedo();

    EditorUI::VSep(18.f);
    {
        // Kaydedilmemiş değişiklik varken düğme aksan rengiyle dolar.
        const float saveX = ImGui::GetCursorScreenPos().x;
        const bool table = m_translationTable.hasFocus(), code = codeDocumentFocused();
        const bool dirty = table ? m_translationTable.dirty() : code ? m_code.activeDirty() : m_dirty;
        const char* tip = table ? tr("Çeviri tablosunu kaydet  (Ctrl/⌘+S)")
                                : code ? tr("Açık kod dosyasını kaydet  (Ctrl/⌘+S)")
                                       : tr("Sahneyi kaydet  (Ctrl/⌘+S)");
        if (EditorUI::FilledButton("tb_save", Icon::Save, tr("Kaydet"),
                                   EditorTheme::U32(dirty ? pal.accent : pal.bg1), SAVE,
                                   tip, m_actions.enabled("scene.save")))
            m_actions.run("scene.save");
        ImGui::SameLine(0.f, 1.f);
        EditorUI::DropdownArrow("tb_save_more", "##save_opts", saveX,
                                ImVec2(16.f, BTN.y), edit, tr("Diğer kayıt seçenekleri"));
        if (HeaderPopupStyle popupStyle; ImGui::BeginPopup("##save_opts")) {
            m_actions.menuItem("scene.save");
            m_actions.menuItem("project.saveAll");
            if (ImGui::MenuItem(tr("Farklı kaydet..."))) m_openSaveAsPopup = true;
            if (ImGui::MenuItem(tr("Seçiliyi prefab olarak kaydet"), nullptr, false,
                                m_selected != entt::null))
                savePrefabOfSelected();
            ImGui::EndPopup();
        }
    }

    // ── ⚙ Ayarlar: tema galerisi, yerleşim, güncelleme, yardım ──────────
    ImGui::SameLine(0.f, 10.f);
    {
        const bool open = ImGui::IsPopupOpen("##settings");
        const bool requested = m_openSettings && ImGui::GetFrameCount() > 5;
        if (ToolButton("tb_settings", Icon::Gear, open, true, tr("Görünüm ve ayarlar\nTema, yerleşim, kısayollar"), BTN)
            || requested) {
            m_openSettings = false;
            const ImVec2 anchor(ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y + 6.f);
            ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(1.f, 0.f));
            ImGui::OpenPopup("##settings");
        }
        if (HeaderPopupStyle popupStyle; ImGui::BeginPopup("##settings")) {
            drawSettingsMenu();
            ImGui::EndPopup();
        }
    }

    // Oynarken başlığın alt kenarında sabit bir huzme: oyun modunu her
    // yerden belli eder (yanıp sönmez; duraklatınca söner).
    if (m_playing) {
        const ImVec4 lit = m_paused ? EditorTheme::alpha(pal.textDim, 0.6f) : (pal.light ? pal.accentLo : pal.accent);
        dl->AddRectFilled(ImVec2(wp.x, wp.y + kBarH - EditorTheme::kBeam), ImVec2(wp.x + barW, wp.y + kBarH),
                          EditorTheme::U32(lit));
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

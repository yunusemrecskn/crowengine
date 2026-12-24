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
//  EditorApp — Hakkında ve kısayollar (eylem kaydından).
//  (Faz B10c: EditorApp.cpp alanlarına bölündü; sınıf Editor/App/EditorApp.h.)
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;
using namespace Picking;

// ════════════════════════════════════════════════════════════════════════════
//  v3.5 — Hakkında / Kısayollar
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::drawAboutPopup() {
    if (m_openAboutPopup) {
        ImGui::OpenPopup(tr("Hakkında"));
        m_openAboutPopup = false;
    }
    ImVec2 cn = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(cn, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (!ImGui::BeginPopupModal(tr("Hakkında"), nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize))
        return;

    // Başlık: karga işareti, yanında ad ve sürüm.
    {
        const float logo = EditorUI::kBrandMarkSize;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        EditorUI::DrawBrandMark(ImGui::GetWindowDrawList(), p, logo);
        ImGui::SetCursorScreenPos(ImVec2(p.x + logo + 12.f, p.y + 5.f));
        ImGui::BeginGroup();
        ImGui::PushFont(EditorUI::StrongFont(), 19.f);
        ImGui::TextUnformatted("CrowEngine");
        ImGui::PopFont();
        ImGui::TextDisabled(tr("Sürüm %s  ·  2D ve 3D oyun motoru ve editörü"), ProjectSettings::engineVersion());
        ImGui::EndGroup();
        ImGui::SetCursorScreenPos(ImVec2(p.x, std::max(p.y + logo, ImGui::GetItemRectMax().y) + 8.f));
    }
    if (GraphicsDevice* device = m_window.getDevice()) {
        ImGui::TextDisabled(tr("SDL2 · %s · %s · EnTT · Box2D v3 · Dear ImGui"),
                            RHI::backendName(device->backend()),
                            device->deviceName());
    } else {
        ImGui::TextDisabled(tr("SDL2 · EnTT · Box2D v3 · Dear ImGui"));
    }
    ImGui::Separator();

    if (ImGui::BeginTable("##keys", 2,
            ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
        auto row = [](const char* k, const char* v) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(k);
            ImGui::TableNextColumn(); ImGui::TextDisabled("%s", v);
        };
        // Klavye kısayolları eylem kaydından (Editor/App/EditorAppActions.cpp).
        for (const EditorAction& action : m_actions.all()) {
            std::string keys;
            for (const Shortcut& shortcut : action.shortcuts)
                keys += (keys.empty() ? "" : " · ") + EditorActions::formatShortcut(shortcut);
            if (!keys.empty()) row(keys.c_str(), action.displayTitle());
        }
        row(tr("Ctrl (bas-tut)"),tr("Kenetlemeyi geçici tersine çevir"));
        row(tr("Sağ tık (sahne)"), tr("Buraya nesne ekle / nesne eylemleri"));
        row(tr("Tekerlek"),      tr("Yakınlaştır / uzaklaştır"));
        row(tr("Sağ / orta tuşla sürükle"), tr("Görünümü kaydır"));
        ImGui::EndTable();
    }

    ImGui::Spacing();
    // Tek düğme sağa yaslı (diğer pencerelerle aynı düzen).
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 120.f);
    if (ImGui::Button(tr("Kapat"), ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

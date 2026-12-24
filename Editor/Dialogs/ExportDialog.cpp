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
#include "Editor/Tools/Export/ExportTemplates.h"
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
//  EditorApp — Dışa aktarma penceresi.
//  (Faz B10c: EditorApp.cpp alanlarına bölündü; sınıf Editor/App/EditorApp.h.)
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;
using namespace Picking;

// ════════════════════════════════════════════════════════════════════════════
//  v3.5 — DIŞA AKTARMA diyaloğu
// ════════════════════════════════════════════════════════════════════════════
namespace {

const ImVec4 kExportError(0.96f, 0.42f, 0.38f, 1.f);

int targetIndex(RenderPlatform p) { return static_cast<int>(p); }

// Seçili bir hedefin dışa aktarılmasını engelleyen ya da uyarılması gereken
// durum (arayüz satırı). Boşsa sorun yok.
struct TargetNote { std::string text; bool blocking = false; };

TargetNote targetNote(RenderPlatform platform, const std::string& projectRoot) {
    TargetNote note;
    const char* name = ExportTemplates::displayName(platform);
    if (!ExportTemplates::find(platform).ok()) {
        note.text = std::string(name) + tr(": dışa aktarma şablonu kurulu değil (\"Şablonlar\").");
        note.blocking = true;
        return note;
    }
    if (platform == RHI::hostPlatform() || ScriptBuilder::findSources(projectRoot).empty()) return note;
    const GameExporter::ScriptPlan plan = GameExporter::scriptPlan(projectRoot, platform);
    if (plan == GameExporter::ScriptPlan::Prebuilt) {
        note.text = std::string(name) + tr(": script'ler o sistemde önceden derlenmiş modülden alınacak.");
    } else if (plan == GameExporter::ScriptPlan::Missing) {
        note.text = platform == RenderPlatform::MacOS
            ? std::string(name) + tr(": C++ script'ler yalnız bir Mac'te derlenebilir. Projeyi bir kez Mac'te "
                                     "açıp derleyin; modül proje klasöründe taşınır.")
            : std::string(name) + tr(": C++ script'ler yalnız Windows'ta derlenebilir. Projeyi bir kez Windows'ta "
                                     "açıp derleyin; modül proje klasöründe taşınır.");
        note.blocking = true;
    }
    return note;
}

void fieldInput(const char* id, std::string& text) {
    ImGui::InputText(id, text.data(), text.capacity() + 1, ImGuiInputTextFlags_CallbackResize,
        [](ImGuiInputTextCallbackData* data) -> int {
            auto& value = *static_cast<std::string*>(data->UserData);
            value.resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = value.data();
            return 0;
        }, &text);
}

// Çalıştırıcı kullanıcı ayarlarıyla açılsın. Editörün test komutları
// ve açık projesi dağıtılan oyunu veya ayrı pencereyi etkilememeli.
std::vector<std::string> gameEnvironment() {
    std::vector<std::string> env;
    for (auto& entry : Process::currentEnvironment()) {
        if (entry.rfind("CROWENGINE_", 0) == 0 && entry.rfind("CROWENGINE_USER_ROOT=", 0) != 0 &&
            entry.rfind("CROWENGINE_MUTE=", 0) != 0) continue;
        env.push_back(std::move(entry));
    }
    return env;
}
} // namespace

void EditorApp::drawExportPopup() {
    namespace fs = std::filesystem;
    const char* kTitle = tr("Oyunu Dışa Aktar");
    std::string& lastErr = m_exportError;
    if (m_openExportPopup && (!m_hasProject || m_playing || m_exportJob)) m_openExportPopup = false;
    if (m_openExportPopup && refuseRestricted(tr("Dışa aktarma"))) m_openExportPopup = false;   // script'leri derler
    if (m_openExportPopup) {
        ImGui::OpenPopup(kTitle);
        m_openExportPopup = false;
        m_exportFinished = false;
        lastErr.clear();
        // Ayarlar projenin kendisinden (project.json → game); her dışa aktarmada
        // aynı değerlerle başlanır.
        ProjectInfo info;
        m_expLoaded = ProjectSettings::load(m_projectRoot, info);
        if (!m_expLoaded) lastErr = tr("project.json okunamadı.");
        m_expScene = info.startScene.empty() ? relativeToProject(m_scenePath) : info.startScene;
        m_expDir = "export";
        m_expPublish = {};
        std::string appName;
        for (char c : info.name)
            if (std::string("/\\:*?\"<>|").find(c) == std::string::npos) appName += c;
        m_expName = appName.empty() ? tr("Oyun") : appName;
        m_expTitle = info.game.title.empty() ? info.name : info.game.title;
        m_expVersion = info.game.version.empty() ? "1.0.0" : info.game.version;
        m_expIcon = info.game.icon;
        m_expLanguage = info.game.language.empty() ? "auto" : info.game.language;
        m_expW = info.game.width;
        m_expH = info.game.height;
        m_expFull = info.game.fullscreen;
        // Hedefler projede saklıdır (Godot'nun dışa aktarma ön ayarları gibi).
        m_expTargets[0] = m_expTargets[1] = false;
        for (RenderPlatform p : info.game.exportTargets) m_expTargets[targetIndex(p)] = true;
        if (info.game.exportTargets.empty()) m_expTargets[targetIndex(RHI::hostPlatform())] = true;
        m_sceneListDirty = true;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    const auto area = ImGui::GetMainViewport()->WorkSize;
    const float frame = ImGui::GetFrameHeightWithSpacing();
    const float width = std::min(636.f, area.x - 24.f);
    const float height = std::min(area.y - 28.f, frame * 19.f + 150.f);
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    if (m_sceneListDirty) refreshSceneList();
    // Şablon durumu ve hedef notları dosya sistemine bakar: saniyede bir (ya da
    // şablon kurulup kaldırılınca hemen) yenilenir.
    static double s_targetsAt = -1e9;
    static ExportTemplates::Status s_status[2];
    static TargetNote s_notes[2];
    if (std::string status = m_templatesDialog.takeStatus(); !status.empty()) {
        m_status = status;
        s_targetsAt = -1e9;
    }
    if (ImGui::IsWindowAppearing() || ImGui::GetTime() - s_targetsAt > 1.0) {
        s_targetsAt = ImGui::GetTime();
        for (RenderPlatform platform : ExportTemplates::platforms()) {
            s_status[targetIndex(platform)] = ExportTemplates::find(platform);
            s_notes[targetIndex(platform)] = targetNote(platform, m_projectRoot);
        }
    }

    const auto& pal = EditorTheme::pal();
    const float panelWidth = ImGui::GetContentRegionAvail().x;
    const bool escapeHere = !m_templatesDialog.visible() && ImGui::IsKeyPressed(ImGuiKey_Escape);

    // İş bittiyse sonucu al.
    if (m_exportJob && m_exportJob->thread.joinable() && m_exportJob->done.load()) {
        m_exportJob->thread.join();
        if (m_exportJob->ok) {
            m_exportFinished = true;
            m_status = tr("Dışa aktarıldı: ") + m_exportJob->summary;
            LOG_INFO(m_status);
        } else {
            lastErr = m_exportJob->error;
            LOG_ERROR("Dışa aktarma başarısız: " << lastErr);
        }
    }

    const bool running = m_exportJob && m_exportJob->thread.joinable();
    auto accentButton = [&](const char* label, ImVec2 size, bool enabled = true) {
        if (!enabled) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accentHi);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accentLo);
        ImGui::PushStyleColor(ImGuiCol_Text, EditorTheme::onAccent());
        const bool clicked = ImGui::Button(label, size);
        ImGui::PopStyleColor(4);
        if (!enabled) ImGui::EndDisabled();
        return clicked;
    };

    // ── Sonuç görünümü ───────────────────────────────────────────────────
    if (m_exportFinished && m_exportJob) {
        const std::vector<ExportReport>& reports = m_exportJob->reports;
        ImGui::BeginChild("##export_result", ImVec2(0, -frame));
        const float W = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddCircleFilled(ImVec2(p.x + 22.f, p.y + 22.f), 22.f,
                            EditorTheme::U32(EditorTheme::alpha(pal.accent, 0.18f)));
        dl->AddLine(ImVec2(p.x + 12.f, p.y + 23.f), ImVec2(p.x + 19.f, p.y + 30.f),
                    EditorTheme::U32(pal.accent), 3.f);
        dl->AddLine(ImVec2(p.x + 19.f, p.y + 30.f), ImVec2(p.x + 33.f, p.y + 14.f),
                    EditorTheme::U32(pal.accent), 3.f);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 60.f, p.y + 2.f));
        ImGui::BeginGroup();
        ImGui::PushFont(nullptr, 18.f);
        ImGui::TextUnformatted(reports.size() > 1 ? tr("Oyunlar hazır") : tr("Oyun hazır"));
        ImGui::PopFont();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 60.f);
        if (reports.size() == 1) ImGui::TextDisabled("%s", m_exportJob->summary.c_str());
        else ImGui::TextDisabled("%s", m_expName.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(W, 8.f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
        bool mac = false, windowsFromHere = false;
        for (std::size_t i = 0; i < reports.size(); ++i) {
            const ExportReport& rep = reports[i];
            const char* platform = ExportTemplates::displayName(rep.platform);
            EditorUI::Caption(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), platform,
                              EditorTheme::U32(pal.text));
            ImGui::Dummy(ImVec2(W, 15.f));
            if (reports.size() > 1 && i < m_exportJob->summaries.size())
                ImGui::TextColored(pal.textDim, "%s", m_exportJob->summaries[i].c_str());
            const bool playable = rep.platform == RHI::hostPlatform();
            if (playable) ImGui::TextColored(pal.textDim, tr("Oynamak için: %s"), rep.app.u8string().c_str());
            else ImGui::TextColored(pal.textDim, tr("Çıktı: %s"), rep.app.u8string().c_str());
            if (!rep.zip.empty())
                ImGui::TextColored(pal.textDim, tr("Paylaşmak için: %s"), rep.zip.filename().u8string().c_str());
            if (!rep.steamDirectory.empty()) {
                ImGui::TextColored(pal.textDim, "%s", rep.steamDirectory.u8string().c_str());
                if (ImGui::Button(tr("SteamPipe dosyalarını göster")))
                    EditorUI::RevealInFileManager((rep.steamDirectory / "scripts").u8string());
            }
            if (rep.prebuiltScripts)
                ImGui::TextColored(pal.textDim, tr("Script'ler: o sistemde önceden derlenmiş modül"));
            ImGui::Spacing();
            mac = mac || rep.platform == RenderPlatform::MacOS;
            windowsFromHere = windowsFromHere || rep.platform == RenderPlatform::Windows;
        }
        if (mac)
            ImGui::TextColored(pal.accent2,
                tr("Mac uygulaması Apple'a kayıtlı (notarize) değil: indiren kişi ilk açılışta "
                "uygulamaya sağ tıklayıp \"Aç\"ı seçmeli (Sistem Ayarları > Gizlilik ve "
                "Güvenlik > \"Yine de Aç\")."));
        if (mac && RHI::hostPlatform() != RenderPlatform::MacOS)
            ImGui::TextColored(pal.accent2, tr("Mac'e .zip dosyasını gönderin: .app klasörü Windows'ta "
                                               "çalıştırma iznini taşıyamaz."));
        if (windowsFromHere)
            ImGui::TextColored(pal.accent2, tr("Windows imzasız .exe'yi ilk açılışta uyarabilir (SmartScreen): "
                                               "\"Ek bilgi\" > \"Yine de çalıştır\"."));
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        const ExportReport* hostReport = nullptr;
        for (const ExportReport& rep : reports)
            if (rep.platform == RHI::hostPlatform()) hostReport = &rep;
        if (!lastErr.empty()) ImGui::TextWrapped("%s", lastErr.c_str());
        ImGui::EndChild();
        const int buttons = hostReport ? 3 : 2;
        const float bw = std::min(156.f, (panelWidth - 8.f * (buttons - 1)) / buttons);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + panelWidth - bw * buttons - 8.f * (buttons - 1));
        const fs::path reveal = reports.empty() ? fs::path{}
                              : (reports.front().zip.empty() ? reports.front().app : reports.front().zip);
        if (ImGui::Button(tr("Klasörde göster"), ImVec2(bw, 0)) && !reveal.empty())
            EditorUI::RevealInFileManager(reveal.u8string());
        if (hostReport) {
            ImGui::SameLine(0.f, 8.f);
            if (ImGui::Button(tr("Oyunu aç"), ImVec2(bw, 0))) {
                lastErr.clear();
                std::error_code ec;
                const auto& app = hostReport->app;
                if (!fs::exists(app, ec)) lastErr = tr("Yayın çıktısı bulunamadı.");
#if defined(__APPLE__)
                else Process::launchDetached({"/usr/bin/open", app.u8string()}, &lastErr, gameEnvironment());
#else
                else Process::launchDetached({app.u8string()}, &lastErr, gameEnvironment());
#endif
            }
        }
        ImGui::SameLine(0.f, 8.f);
        if (accentButton(tr("Tamam"), ImVec2(bw, 0)) || escapeHere) {
            m_exportJob.reset();
            m_exportFinished = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return;
    }

    const float statusHeight = (running || !lastErr.empty()) ? frame * 2.3f : 0.f;
    ImGui::BeginChild("##export_form", ImVec2(0, -(frame + statusHeight)));
    const float W = ImGui::GetContentRegionAvail().x;
    if (running) ImGui::BeginDisabled();
    using Mode = Publisher::Mode;
    const char* modes[] = { tr("Standart"), tr("Mühürlü yayın"), tr("SteamPipe") };
    int choice = EditorUI::Segmented("##export_mode", modes, 3, static_cast<int>(m_expPublish.mode));
    if (choice >= 0 && choice != static_cast<int>(m_expPublish.mode)) {
        m_expPublish.mode = static_cast<Mode>(choice);
        m_expPublish.preview = true;
        if (m_expLoaded) lastErr.clear();
    }
    const bool standard = m_expPublish.mode == Mode::Standard;
    const bool steam = m_expPublish.mode == Mode::Steam;
    const bool available = standard || Publisher::available();
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    if (standard)
        ImGui::TextDisabled("%s", tr("Kurulu şablonlarla oynanabilir bir oyun ve isteğe bağlı ZIP oluşturur. Oyuncunun motoru kurması gerekmez."));
    else {
        ImGui::TextDisabled(tr("%s için kodu oyuna bağlar ve içerik bütünlüğünü doğrular. Python 3, CMake ve C++ derleyicisi gerekir."),
                            ExportTemplates::displayName(RHI::hostPlatform()));
        if (steam) ImGui::TextColored(pal.accent2, "%s", tr("Yerel SteamPipe dosyaları hazırlanır. Steam hesabına bağlanılmaz ve yükleme yapılmaz."));
        if (!available) ImGui::TextColored(kExportError, "%s", tr("Bu sistem için yayın araçları kurulu değil."));
    }
    if (anyDocumentDirty()) ImGui::TextColored(pal.accent2, "%s", tr("Açık belgelerdeki değişiklikler dışa aktarmadan önce kaydedilecek."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    if (standard) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 head = ImGui::GetCursorScreenPos();
        EditorUI::Caption(dl, ImVec2(head.x, head.y + 4.f), tr("Hedef"), EditorTheme::U32(pal.textDim));
        const char* manage = tr("Şablonlar...");
        const float manageW = ImGui::CalcTextSize(manage).x + ImGui::GetStyle().FramePadding.x * 2.f;
        ImGui::SetCursorScreenPos(ImVec2(head.x + W - manageW, head.y));
        if (ImGui::SmallButton(manage)) m_templatesDialog.open();
        ImGui::SetCursorScreenPos(ImVec2(head.x, head.y + ImGui::GetFrameHeight() + 4.f));

        const float gap = 8.f, cardW = (W - gap) * 0.5f, cardH = 56.f;
        const ImVec2 row = ImGui::GetCursorScreenPos();
        for (RenderPlatform platform : ExportTemplates::platforms()) {
            const int index = targetIndex(platform);
            const ImVec2 mn(row.x + index * (cardW + gap), row.y), mx(mn.x + cardW, mn.y + cardH);
            ImGui::SetCursorScreenPos(mn);
            ImGui::PushID(index);
            const bool clicked = ImGui::InvisibleButton("##target", ImVec2(cardW, cardH));
            const float hover = EditorAnim::itemHover();
            ImGui::PopID();
            bool& selected = m_expTargets[index];
            const int count = static_cast<int>(m_expTargets[0]) + static_cast<int>(m_expTargets[1]);
            if (clicked && !(selected && count == 1)) selected = !selected;   // en az bir hedef kalır
            const ExportTemplates::Status& status = s_status[index];
            const float on = EditorAnim::toggle(ImHashStr("export_target", 0, static_cast<ImGuiID>(index)), selected);
            const ImVec4 surface = EditorTheme::mix(pal.bg1, pal.bg2, std::max(on, hover * 0.6f));
            dl->AddRectFilled(mn, mx, EditorTheme::U32(surface), EditorTheme::kRadiusLg);
            dl->AddRect(mn, mx, EditorTheme::U32(EditorTheme::mix(pal.border, pal.edge, std::max(on, hover))),
                        EditorTheme::kRadiusLg);
            ImFont* strong = EditorUI::StrongFont();
            const float nameSize = ImGui::GetFontSize() + 2.f;
            dl->AddText(strong, nameSize, ImVec2(mn.x + 14.f, mn.y + 9.f),
                        EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.text, std::max(on, hover * 0.7f))),
                        ExportTemplates::displayName(platform));
            std::string line = platform == RenderPlatform::MacOS ? ".app" : ".exe";
            line += "  ·  ";
            if (!status.ok()) line += tr("şablon yok");
            else if (platform == RHI::hostPlatform()) line += tr("bu bilgisayar");
            else line += tr("şablon kurulu");
            dl->AddText(ImVec2(mn.x + 14.f, mn.y + 31.f),
                        EditorTheme::U32(status.ok() ? pal.textDim : kExportError), line.c_str());
            // Seçim işareti: sağda onay, altta kayan huzme (panel sekmeleriyle aynı dil).
            if (on > 0.01f) {
                const ImVec2 c(mx.x - 20.f, mn.y + 19.f);
                const ImU32 ink = EditorTheme::U32(EditorTheme::alpha(pal.text, on));
                const ImVec2 pts[] = { ImVec2(c.x - 4.5f, c.y + 0.5f), ImVec2(c.x - 1.5f, c.y + 3.5f),
                                       ImVec2(c.x + 4.5f, c.y - 3.5f) };
                dl->AddPolyline(pts, 3, ink, ImDrawFlags_None, 1.6f);
                const float bw = (cardW - 2.f * EditorTheme::kRadiusLg) * on;
                const float bx = mn.x + (cardW - bw) * 0.5f;
                dl->AddRectFilled(ImVec2(bx, mx.y - EditorTheme::kBeam), ImVec2(bx + bw, mx.y),
                                  EditorTheme::U32(pal.light ? pal.accentLo : pal.accent));
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(row.x, row.y + cardH + 6.f));
        // Seçili hedeflerin notları (şablon yok, script'ler başka sistemde derlenir...).
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
        for (RenderPlatform platform : ExportTemplates::platforms()) {
            if (!m_expTargets[targetIndex(platform)]) continue;
            const TargetNote& note = s_notes[targetIndex(platform)];
            if (!note.text.empty())
                ImGui::TextColored(note.blocking ? kExportError : pal.textDim, "%s", note.text.c_str());
        }
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
    }

    ImGui::PushItemWidth(-FLT_MIN);
    if (ImGui::BeginTable("##export_props", 2, ImGuiTableFlags_SizingFixedFit, ImVec2(W, 0.f))) {
        ImGui::TableSetupColumn("##l", ImGuiTableColumnFlags_WidthFixed, 150.f);
        ImGui::TableSetupColumn("##v", ImGuiTableColumnFlags_WidthStretch);
        auto label = [&](const char* text) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.textDim, "%s", text);
            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-FLT_MIN);
        };
        auto browseRow = [&](const char* id, std::string& value, const char* folderLabel) {
            const float browseW = ImGui::CalcTextSize(tr("Seç...")).x + 24.f;
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - browseW - 4.f);
            fieldInput(id, value);
            ImGui::SameLine(0.f, 4.f);
            ImGui::PushID(id);
            if (ImGui::Button(tr("Seç..."), ImVec2(browseW, 0.f))) {
                if (folderLabel) {
                    if (auto dir = NativeFileDialog::chooseFolder(folderLabel, m_projectRoot))
                        value = dir->u8string();
                } else if (auto file = NativeFileDialog::chooseFile(tr("Oyunun ikonu (PNG)"), m_projectRoot)) {
                    value = relativeToProject(file->u8string());
                }
            }
            ImGui::PopID();
        };

        label(tr("Uygulama adı"));
        fieldInput("##exp_name", m_expName);
        label(tr("Pencere başlığı"));
        fieldInput("##exp_title", m_expTitle);
        label(tr("Sürüm"));
        fieldInput("##exp_version", m_expVersion);
        label(tr("Başlangıç sahnesi"));
        if (EditorUI::BeginCombo("##exp_scene", m_expScene.empty() ? tr("Seç...") : m_expScene.c_str())) {
            for (const std::string& rel : m_sceneList)
                if (ImGui::Selectable(rel.c_str(), rel == m_expScene))
                    m_expScene = rel;
            ImGui::EndCombo();
        }
        label(tr("Pencere boyutu"));
        {
            const float half = (ImGui::GetContentRegionAvail().x - 4.f) * 0.5f;
            ImGui::SetNextItemWidth(half);
            ImGui::DragInt("##expw", &m_expW, 4, kMinGameSize, 7680, tr("Genişlik %d"));
            ImGui::SameLine(0.f, 4.f);
            ImGui::SetNextItemWidth(half);
            ImGui::DragInt("##exph", &m_expH, 4, kMinGameSize, 4320, tr("Yükseklik %d"));
        }
        label(tr("Tam ekran"));
        ImGui::Checkbox("##exp_full", &m_expFull);
        label(tr("İkon (PNG)"));
        browseRow("##exp_icon", m_expIcon, nullptr);
        if (const std::vector<std::string> langs = Localization::languages(); !langs.empty()) {
            label(tr("Dil"));
            const std::string current = m_expLanguage == "auto"
                ? std::string(tr("Otomatik (oyuncunun sistem dili)")) : languageLabel(m_expLanguage);
            if (EditorUI::BeginCombo("##exp_lang", current.c_str())) {
                if (ImGui::Selectable(tr("Otomatik (oyuncunun sistem dili)"), m_expLanguage == "auto"))
                    m_expLanguage = "auto";
                for (const std::string& code : langs)
                    if (ImGui::Selectable(languageLabel(code).c_str(), m_expLanguage == code))
                        m_expLanguage = code;
                ImGui::EndCombo();
            }
        }
        label(tr("Hedef klasör"));
        browseRow("##exp_dir", m_expDir, tr("Dışa aktarma klasörü"));
        if (standard) {
            label(tr("Sprite atlası"));
            ImGui::Checkbox(tr("Küçük görselleri birleştir##exp_atlas"), &m_expAtlas);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(tr("Yalnız Sprite dokusu olarak kullanılan küçük PNG'ler (en çok 512 px)\n"
                                  "atlas sayfalarına paketlenir; aynı katmanda çok farklı görsel olan\n"
                                  "sahnelerde çizim çağrısı azalır. Sahne dosyaları değişmez."));
            label(tr("Paylaşım dosyası"));
            ImGui::Checkbox(tr("Ayrıca .zip oluştur##exp_zip"), &m_expZip);
            if (ImGui::IsItemHovered()) {
                // Oyun birçok dosyadan oluşur (.app aslında bir klasördür; Windows'ta .exe'nin
                // yanında DLL'ler): göndermek ve yüklemek için tek dosya gerekir.
                std::string tip = tr("Oyunu başkasına göndermek için tek dosya. Oyun aslında bir klasördür\n"
                                     "(.app de öyledir; Windows'ta .exe'nin yanında DLL'ler durur) ve e-posta,\n"
                                     "Drive ya da itch.io gibi yerler klasör kabul etmez. Alan kişi zip'i açıp\n"
                                     "oyunu çalıştırır; Mac'teki çalıştırma izni de zip'in içinde korunur.");
                if (RHI::hostPlatform() != RenderPlatform::MacOS)
                    tip += tr("\n\nMac oyunu için .zip her zaman üretilir: .app klasörü Windows'ta\n"
                              "çalıştırma iznini taşıyamaz, Mac'e zip gönderilir.");
                ImGui::SetTooltip("%s", tip.c_str());
            }
        } else {
            label(tr("Steamworks SDK"));
            browseRow("##exp_sdk", m_expPublish.steamSdk, tr("Steamworks SDK klasörü"));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("İstemci API'sini kullanmıyorsanız boş bırakın. SteamPipe için SDK gerekmez."));
            if (steam || !m_expPublish.steamSdk.empty()) {
                label("AppID");
                fieldInput("##exp_appid", m_expPublish.appId);
            }
            if (steam) {
                label("DepotID");
                fieldInput("##exp_depotid", m_expPublish.depotId);
                label(tr("Yapılandırma"));
                ImGui::Checkbox(tr("Önizleme (Preview = 1)"), &m_expPublish.preview);
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopItemWidth();
    if (!standard) {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", tr("SDK isteğe bağlıdır. Kimlikler ve SDK yolu projeye kaydedilmez. Her yayın ayrı bir klasöre yazılır."));
        if (steam && !m_expPublish.preview) ImGui::TextWrapped("%s", tr("Preview = 0 seçildi. VDF daha sonra SteamCMD ile çalıştırılırsa yükleme yapabilir."));
    }
    if (running) ImGui::EndDisabled();
    ImGui::EndChild();

    if (statusHeight > 0.f) ImGui::BeginChild("##export_status", ImVec2(0, statusHeight - ImGui::GetStyle().ItemSpacing.y));
    if (running) {
        std::string progress;
        {
            std::lock_guard<std::mutex> lock(m_exportJob->mutex);
            progress = m_exportJob->progress;
        }
        ImGui::Spacing();
        const ImVec2 c = ImGui::GetCursorScreenPos();
        const float t = static_cast<float>(ImGui::GetTime());
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PathArcTo(ImVec2(c.x + 9.f, c.y + 9.f), 7.f, t * 6.f, t * 6.f + 4.2f, 20);
        dl->PathStroke(EditorTheme::U32(pal.accent), 0, 2.2f);
        ImGui::SetCursorScreenPos(ImVec2(c.x + 26.f, c.y));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + panelWidth - 42.f);
        ImGui::TextColored(pal.textDim, "%s", progress.empty() ? tr("Hazırlanıyor...") : progress.c_str());
        ImGui::PopTextWrapPos();
    } else if (!lastErr.empty()) {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + panelWidth - 12.f);
        ImGui::TextColored(kExportError, "%s", lastErr.c_str());
        ImGui::PopTextWrapPos();
    }
    if (statusHeight > 0.f) ImGui::EndChild();

    // Dışa aktarılamayan seçili hedef varsa ana eylem kapalı (nedeni kartın altında).
    std::vector<RenderPlatform> targets;
    bool blocked = !m_expLoaded || !available;
    if (!standard) targets.push_back(RHI::hostPlatform());
    else for (RenderPlatform platform : ExportTemplates::platforms())
        if (m_expTargets[targetIndex(platform)]) {
            targets.push_back(platform);
            blocked = blocked || s_notes[targetIndex(platform)].blocking;
        }

    // Düğmeler sağa yaslı: İptal · Dışa aktar (ana eylem aksan renginde)
    const float bw = std::min(148.f, (panelWidth - 8.f) / 2.f);
    const float left = ImGui::GetCursorPosX();
    if (m_exportJob && !running && !m_exportJob->ok && !m_exportJob->log.empty() && panelWidth > 480.f) {
        if (ImGui::Button(tr("Günlüğü kopyala"))) ImGui::SetClipboardText(m_exportJob->log.c_str());
        ImGui::SameLine();
    }
    ImGui::SetCursorPosX(left + panelWidth - bw * 2.f - 8.f);
    if (running) ImGui::BeginDisabled();
    if (ImGui::Button(tr("İptal"), ImVec2(bw, 0)) || (!running && escapeHere)) {
        lastErr.clear();
        m_exportJob.reset();
        ImGui::CloseCurrentPopup();
    }
    if (running) ImGui::EndDisabled();
    ImGui::SameLine(0.f, 8.f);
    const char* action = running ? tr("Çalışıyor...")
                       : targets.size() > 1 ? tr("İkisini de aktar") : tr("Dışa aktar");
    if (accentButton(action, ImVec2(bw, 0), !running && !blocked && !targets.empty())) {
        lastErr.clear();
        if (!startExport(lastErr)) m_status = lastErr;
    }
    m_templatesDialog.draw();
    ImGui::EndPopup();
}

bool EditorApp::startExport(std::string& error) {
    namespace fs = std::filesystem;
    using Mode = Publisher::Mode;
    error.clear();
    auto fail = [&](std::string message) { error = std::move(message); return false; };
    if (!m_hasProject || m_playing || m_restricted || (m_exportJob && m_exportJob->thread.joinable()))
        return fail(tr("Dışa aktarmak için oyunu durdurun ve güvenilir bir proje açın."));
    if (!GameExporter::validName(m_expName)) return fail(tr("Geçerli bir uygulama adı girin."));
    if (m_expDir.empty()) return fail(tr("Bir hedef klasör seçin."));
    if (m_expW < kMinGameSize || m_expH < kMinGameSize || m_expW > kMaxGameSize || m_expH > kMaxGameSize)
        return fail(tr("Pencere boyutu 64 ile 16384 piksel arasında olmalı."));
    const bool standard = m_expPublish.mode == Mode::Standard;
    if (standard && !m_expTargets[0] && !m_expTargets[1])
        return fail(tr("En az bir hedef platform seçin."));
    std::error_code ec;
    const auto root = fs::canonical(fs::u8path(m_projectRoot), ec);
    if (ec || root.empty()) return fail(tr("Proje klasörü bulunamadı."));
    const auto output = fs::weakly_canonical(root / fs::u8path(m_expDir), ec);
    if (ec || FileUtil::isInside(root, output) || (fs::exists(output, ec) && !fs::is_directory(output, ec)))
        return fail(tr("Hedef klasör geçersiz. Proje klasörünü veya üst klasörünü seçmeyin."));
    if (!m_expIcon.empty()) {
        const auto icon = fs::canonical(root / fs::u8path(m_expIcon), ec);
        if (ec || !fs::is_regular_file(icon, ec) || AssetTypes::lowerExtension(icon) != ".png" ||
            (!standard && !FileUtil::isInside(icon, root)))
            return fail(tr("Yayın için proje içinden geçerli bir PNG simgesi seçin."));
    }
    const auto scene = fs::weakly_canonical(root / fs::u8path(m_expScene), ec);
    if (m_expScene.empty() || ec || !FileUtil::isInside(scene, root))
        return fail(tr("Başlangıç sahnesi proje içinde bulunamadı."));

    ProjectInfo info;
    if (!ProjectSettings::load(m_projectRoot, info)) return fail(tr("project.json okunamadı."));
    if (info.formatVersion > ProjectSettings::kFormatVersion)
        return fail(tr("Proje daha yeni bir motor sürümüyle kaydedilmiş. Ayarları korumak için aktarım durduruldu."));
    for (const auto& path : m_code.dirtyList())
        if (fs::equivalent(fs::u8path(path), root / "project.json", ec))
            return fail(tr("Önce project.json değişikliklerini kaydedip dışa aktarma penceresini yeniden açın."));

    info.game.title = m_expTitle;
    info.game.version = m_expVersion.empty() ? "1.0.0" : m_expVersion;
    info.game.width = m_expW;
    info.game.height = m_expH;
    info.game.fullscreen = m_expFull;
    info.game.icon = m_expIcon;
    info.game.language = m_expLanguage;
    if (info.formatVersion == 0) info.formatVersion = ProjectSettings::kFormatVersion;
    if (standard) {
        info.game.exportTargets.clear();
        for (RenderPlatform p : ExportTemplates::platforms())
            if (m_expTargets[targetIndex(p)]) info.game.exportTargets.push_back(p);
    }
    const auto targets = standard ? info.game.exportTargets : std::vector<RenderPlatform>{RHI::hostPlatform()};
    std::vector<ExportOptions> runs;
    for (auto platform : targets) {
        auto options = GameExporter::optionsFromProject(m_projectRoot, info, platform);
        options.outDir = output.u8string();
        options.exeName = m_expName;
        options.scene = scene.lexically_relative(root).generic_u8string();
        options.zip = m_expZip;
        options.atlas = m_expAtlas;
        if (!Publisher::validate(options, m_expPublish, error)) return false;
        runs.push_back(std::move(options));
    }
    if (!saveAllDocuments(error)) return false;
    if (!AssetPanel::isSceneFile(scene.u8string()))
        return fail(tr("Başlangıç sahnesi proje içinde bulunamadı."));
    if (!ProjectSettings::save(m_projectRoot, info, &error))
        return fail(tr("project.json yazılamadı") + std::string(" — ") + error);
    UI::setReferenceSize({ static_cast<float>(m_expW), static_cast<float>(m_expH) });
    if (m_gameLanguage != m_expLanguage) {
        m_gameLanguage = m_expLanguage;
        Localization::setLanguage(m_gameLanguage);
    }

    m_exportJob = std::make_unique<ExportJob>();
    ExportJob* job = m_exportJob.get();
    try {
        job->thread = std::thread([job, runs = std::move(runs), settings = m_expPublish]() mutable {
            try {
                for (auto& options : runs) {
                    const std::string prefix = runs.size() > 1
                        ? std::string(ExportTemplates::displayName(options.platform)) + " · " : std::string();
                    options.onLine = [job, prefix](const std::string& line) {
                        if (line.empty()) return;
                        std::lock_guard<std::mutex> lock(job->mutex);
                        job->progress = prefix + line;
                        job->log += job->progress + '\n';
                        if (job->log.size() > 128 * 1024) {
                            const auto cut = job->log.find('\n', job->log.size() - 96 * 1024);
                            if (cut != std::string::npos) job->log.erase(0, cut + 1);
                        }
                    };
                    std::string summary;
                    ExportReport report;
                    if (!Publisher::run(options, settings, summary, job->error, report)) {
                        job->error = prefix + job->error;
                        break;
                    }
                    if (!job->summary.empty()) job->summary += "  ·  ";
                    job->summary += summary;
                    job->reports.push_back(std::move(report));
                    job->summaries.push_back(std::move(summary));
                }
                job->ok = job->reports.size() == runs.size() && !runs.empty();
            } catch (const std::exception& e) {
                job->error = e.what();
            } catch (...) {
                job->error = tr("Dışa aktarma beklenmeyen bir hatayla durdu.");
            }
            if (!job->ok) {
                if (!job->summary.empty()) job->error += "\n" + job->summary;
                job->log += job->error;
            }
            job->done.store(true);
        });
    } catch (const std::system_error& e) {
        m_exportJob.reset();
        return fail(e.what());
    }
    return true;
}

void EditorApp::playInSeparateWindow() {
    namespace fs = std::filesystem;
    if (!m_hasProject || m_playing || refuseRestricted(tr("Ayrı pencerede oynatma"))) return;
    std::string error;
    if (!saveAllDocuments(error)) { m_status = error; return; }
    fs::path player = GameExporter::playerTemplate();
#if defined(__APPLE__)
    if (!player.empty()) player = player / "Contents" / "MacOS" / "CrowEnginePlayer";
#endif
    if (player.empty()) player = PlatformPaths::executablePath();
    std::vector<std::string> args = { player.u8string(), "--project", m_projectRoot };
    const bool debug = m_debugClient.listen();
    if (debug) {
        args.push_back("--debug-port");
        args.push_back(std::to_string(m_debugClient.port()));
    }
    if (!Process::launchDetached(args, &error, gameEnvironment())) {
        m_status = tr("Oyun başlatılamadı. ") + error;
        LOG_ERROR(m_status);
        return;
    }
    if (debug) {
        m_showRemote = true;
        m_focusRequest = "Canlı Oyun";
    }
    m_status = tr("Oyun ayrı pencerede başlatıldı (dışa aktarılmış hali gibi)");
}

void EditorApp::attachDebugger(long long pid) {
    if (pid <= 0) return;
    const std::string id = std::to_string(pid);
    bool launched = false;
#if defined(__APPLE__)
    const std::string command = "lldb -p " + id;
    launched = Process::launchDetached({ "/usr/bin/osascript", "-e",
                                         "tell application \"Terminal\" to do script \"" + command + "\"", "-e",
                                         "tell application \"Terminal\" to activate" });
#else
    const std::string command = "vsjitdebugger.exe -p " + id;
    launched = Process::launchDetached({ "vsjitdebugger.exe", "-p", id });
#endif
    ImGui::SetClipboardText(command.c_str());
    m_status = launched ? tr("Hata ayıklayıcı açılıyor: ") + command + tr(" (komut panoda)")
                        : tr("Komut panoya kopyalandı: ") + command;
}

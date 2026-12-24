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
//  EditorApp — Proje: açma/değiştirme, proje yöneticisi, çeviri tabloları.
//  (Faz B10c: EditorApp.cpp alanlarına bölündü; sınıf Editor/App/EditorApp.h.)
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;
using namespace Picking;

// ════════════════════════════════════════════════════════════════════════════
//  Projeler
// ════════════════════════════════════════════════════════════════════════════
bool EditorApp::checkProjectRoot(const std::string& root, std::string& error,
                                 std::string& note) {
    namespace fs = std::filesystem;
    error.clear();
    note.clear();
    if (m_playing) {
        error = tr("Oynarken proje değiştirilemez; önce oyunu durdurun.");
        return false;
    }
    // Kaydedilmemiş SAHNE burada reddedilmez: geçiş isteği onu "Kaydet /
    // Kaydetme / Vazgeç" sorusuyla ele alır (eskiden bu satır soruyu hiç
    // göstermeden reddediyordu). Kod editörünün sekmeleri ayrıca kaydedilmeli.
    if (m_code.anyDirty()) {
        error = tr("Önce kod editöründeki değişiklikleri kaydedin.");
        return false;
    }
    if (m_translationTable.dirty()) {
        error = tr("Açık çeviri tablosunda kaydedilmemiş değişiklik var; önce kaydedin.");
        return false;
    }
    if (m_exportJob && m_exportJob->thread.joinable()) {
        error = tr("Proje değiştirmek için dışa aktarmanın bitmesini bekleyin.");
        return false;
    }
    std::error_code ec;
    const fs::path path = fs::weakly_canonical(fs::u8path(root), ec);
    if (ec || path.empty() || !fs::is_directory(path, ec)) {
        error = tr("Klasör bulunamadı: ") + root;
        return false;
    }
    // Paketlenmiş uygulamada şablonlar uygulamanın içindedir: düzenlemek
    // imzayı bozar ve güncellemede kaybolur. Kullanıcı kopyasıyla çalışır.
    const fs::path engine = PlatformPaths::engineDataDirectory();
    const fs::path resources = PlatformPaths::resourceDirectory();
    if (!engine.empty() && !resources.empty() && FileUtil::isInside(engine, resources) &&
        FileUtil::isInside(path, engine)) {
        error = tr("Bu bir şablon ve uygulamanın içinde durur, değiştirilemez. "
                "Proje Yöneticisi'nde bu şablonla yeni bir proje oluşturun.");
        return false;
    }
    // Güven sorusu ve script modülü yeni klasör adına bakar: önce taşınır.
    ProjectSettings::adoptLegacyStateFolder(path);
    if (!ProjectSettings::isProject(path.string())) {
        // project.json'u olmayan eski proje (v3: sahneler kök klasörde): projeye
        // çevrilir. Yalnız kökteki sahnelere bakılır — alt klasörlerinde sahne
        // olan her klasör (ör. motorun kaynak ağacı) proje sayılmasın.
        const std::vector<std::string> scenes = ProjectSettings::findSceneFiles(path.string());
        const bool rootScene = std::any_of(scenes.begin(), scenes.end(), [](const std::string& s) {
            return s.find('/') == std::string::npos;
        });
        if (!rootScene) {
            error = tr("Bu klasör bir CrowEngine projesi değil (project.json yok).");
            return false;
        }
        ProjectInfo info;
        ProjectSettings::load(path.string(), info);
        info.formatVersion = ProjectSettings::kFormatVersion;
        info.engineVersion = ProjectSettings::engineVersion();
        info.game.title = info.name;
        info.game.bundleId = "com.crowengine." + ProjectSettings::slug(info.name);
        std::string saveError;
        if (!ProjectSettings::save(path.string(), info, &saveError)) {
            error = tr("project.json oluşturulamadı: ") + saveError;
            return false;
        }
        note = tr("Klasör projeye çevrildi (project.json oluşturuldu).");
        return true;
    }
    std::string message;
    switch (ProjectSettings::prepareForOpen(path.string(), message)) {
        case ProjectSettings::OpenResult::Ok:
            return true;
        case ProjectSettings::OpenResult::Upgraded:
        case ProjectSettings::OpenResult::NewerFormat:
            note = message;
            return true;
        case ProjectSettings::OpenResult::Invalid:
            break;
    }
    error = message;
    return false;
}

bool EditorApp::openProject(const std::string& root, std::string& error) {
    namespace fs = std::filesystem;
    std::string note;
    if (!checkProjectRoot(root, error, note)) return false;
    std::error_code ec;
    const fs::path path = fs::weakly_canonical(fs::u8path(root), ec);
    m_assets.setRoot(path.string());
    // Kaydedilmemiş sahne ya da güven sorusu: pencere açıldı, geçiş yanıttan sonra.
    if (!m_pendingProjectRoot.empty() || !m_pendingTrustRoot.empty()) return true;
    const bool opened = m_hasProject && fs::weakly_canonical(m_projectRoot, ec) == path;
    if (!opened) {
        error = tr("Proje açılamadı.");
        return false;
    }
    m_showProjectManager = false;
    if (!note.empty()) m_status = note;
    markDirty(m_dirty);
    persistEditorPreferences();
    return true;
}

// ════════════════════════════════════════════════════════════════════════════
//  Proje güveni (C2.12)
//  Projenin C++ script'leri editörün içinde kullanıcının yetkisiyle çalışır.
//  Listede olmayan, kodlu bir proje açılırken sorulur; kısıtlı modda hiçbir
//  proje kodu derlenmez ya da yüklenmez (hazır derlenmiş modül dahil), Oynat
//  ve dışa aktarma kapalıdır.
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::answerTrust(TrustAnswer answer) {
    const std::string root = std::exchange(m_pendingTrustRoot, std::string{});
    if (root.empty() || answer == TrustAnswer::Cancel) return;
    if (answer == TrustAnswer::Trust) m_trust.trust(root);
    else m_trustDecision = ProjectTrust::key(root);
    std::string error;
    if (!openProject(root, error)) {
        m_trustDecision.clear();
        m_status = tr("Proje açılamadı: ") + error;
        m_projectManager.setMessage(m_status, true);
    }
}

void EditorApp::setProjectTrusted(bool trusted) {
    if (!m_hasProject || m_playing || trusted == !m_restricted) return;
    if (trusted) m_trust.trust(m_projectRoot);
    else m_trust.revoke(m_projectRoot);
    m_restricted = !trusted;
    switchScriptProject(m_projectRoot);
    m_status = trusted ? tr("Projeye güvenildi; script'ler derlenip yükleniyor.")
                       : tr("Projeye güven kaldırıldı: script'ler bırakıldı, kısıtlı moddasın.");
}

bool EditorApp::refuseRestricted(const char* what) {
    if (!m_restricted) return false;
    m_status = std::string(what) + tr(" kısıtlı modda kapalı: bu projenin script'leri çalıştırılmıyor. "
               "Projeye güveniyorsan üstteki şeritten güvenebilirsin.");
    return true;
}

void EditorApp::drawTrustPopup() {
    namespace fs = std::filesystem;
    const char* kTitle = tr("Bu projeye güveniyor musun?");
    static std::string name, where, detail;
    if (m_openTrustPopup && !m_pendingTrustRoot.empty()) {
        ImGui::OpenPopup(kTitle);
        m_openTrustPopup = false;
        const fs::path root = fs::u8path(m_pendingTrustRoot);
        ProjectInfo info;
        ProjectSettings::load(m_pendingTrustRoot, info);
        name = info.name.empty() ? root.filename().u8string() : info.name;
        where = root.u8string();
        const std::size_t sources = ScriptBuilder::findSources(root).size();
        std::error_code ec;
        const bool module = fs::is_directory(root / ".crowengine" / "build", ec);
        // Cümle bütün hâliyle çevrilir (EditorLang): parçalardan kurmak dile bağlı.
        char text[256];
        if (sources && module)
            std::snprintf(text, sizeof(text), tr("Scripts/ klasöründe %zu C++ kaynak dosyası ve hazır derlenmiş script modülü var."), sources);
        else if (sources)
            std::snprintf(text, sizeof(text), tr("Scripts/ klasöründe %zu C++ kaynak dosyası var."), sources);
        else
            std::snprintf(text, sizeof(text), "%s", tr("Hazır derlenmiş script modülü var."));
        detail = text;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const auto& pal = EditorTheme::pal();
    const float W = ImGui::GetFontSize() * 34.f;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    ImGui::Text(tr("\"%s\" bu bilgisayarda ilk kez açılıyor."), name.c_str());
    ImGui::TextColored(pal.textDim, "%s", where.c_str());
    ImGui::Spacing();
    ImGui::Text(tr("%s Güvenirsen editör bunları derleyip senin kullanıcı yetkinle çalıştırır; "
                "script'ler bilgisayarındaki dosyalara ve ağa erişebilir."), detail.c_str());
    ImGui::Spacing();
    ImGui::TextColored(pal.textDim, tr("Projeyi kendin oluşturmadıysan ya da güvendiğin bir kaynaktan "
                                    "almadıysan kısıtlı modda aç: sahneleri ve dosyaları inceleyip "
                                    "düzenleyebilirsin, ama script'ler derlenmez, oyun oynatılmaz ve "
                                    "dışa aktarılmaz. Sonra üstteki şeritten güvenebilirsin."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    ImGui::Spacing();

    const float bw = ImGui::GetFontSize() * 9.5f, gap = 8.f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + W - bw * 2.f - gap * 2.f - ImGui::GetFontSize() * 6.f);
    TrustAnswer answer = TrustAnswer::Cancel;
    bool answered = false;
    if (ImGui::Button(tr("Vazgeç"), ImVec2(ImGui::GetFontSize() * 6.f, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        answered = true;
    ImGui::SameLine(0.f, gap);
    if (ImGui::Button(tr("Kısıtlı modda aç"), ImVec2(bw, 0))) { answer = TrustAnswer::Restricted; answered = true; }
    ImGui::SameLine(0.f, gap);
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accentHi);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accentLo);
    ImGui::PushStyleColor(ImGuiCol_Text, EditorTheme::onAccent());
    if (ImGui::Button(tr("Güven ve aç"), ImVec2(bw, 0))) { answer = TrustAnswer::Trust; answered = true; }
    ImGui::PopStyleColor(4);
    // Görsel doğrulama: soruyu kendiliğinden yanıtla (trust|restricted|cancel).
    if (const char* auto_ = std::getenv("CROWENGINE_EDITOR_TRUST_ANSWER"); auto_ && !answered &&
        ImGui::GetFrameCount() % 60 == 0) {
        answered = true;
        answer = std::strcmp(auto_, "trust") == 0        ? TrustAnswer::Trust
                 : std::strcmp(auto_, "restricted") == 0 ? TrustAnswer::Restricted
                                                         : TrustAnswer::Cancel;
    }
    if (answered) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        answerTrust(answer);
        return;
    }
    ImGui::EndPopup();
}

void EditorApp::drawRestrictedBanner() {
    if (!m_hasProject || !m_restricted) return;
    const auto& pal = EditorTheme::pal();
    const ImVec4 amber = EditorTheme::rgba(236, 172, 52);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = ImGui::GetFrameHeight() + 10.f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), EditorTheme::U32(EditorTheme::mix(pal.bg1, amber, 0.22f)));
    dl->AddRectFilled(p, ImVec2(p.x + 4.f, p.y + h), EditorTheme::U32(amber));
    const float textY = p.y + (h - ImGui::GetTextLineHeight()) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(p.x + 16.f, textY));
    ImGui::TextUnformatted(tr("Kısıtlı mod"));
    ImGui::SameLine(0.f, 10.f);
    ImGui::TextColored(pal.textDim, tr("Bu projenin script'leri derlenmiyor ve çalıştırılmıyor; "
                                    "Oynat ve dışa aktarma kapalı."));
    const char* label = tr("Bu projeye güven");
    const float bw = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.f;
    ImGui::SetCursorScreenPos(ImVec2(std::max(ImGui::GetItemRectMax().x + 16.f, p.x + w - bw - 12.f),
                                     p.y + (h - ImGui::GetFrameHeight()) * 0.5f));
    if (ImGui::Button(label) && !m_playing) setProjectTrusted(true);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip(tr("Script'ler derlenip editörde senin kullanıcı yetkinle çalışır.\n"
                          "Yalnız kaynağını bildiğin projelere güven."));
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
}

void EditorApp::openUrl(const std::string& url) {
    if (url.empty()) return;
    if (SDL_OpenURL(url.c_str()) != 0) m_status = tr("Bağlantı açılamadı: ") + url;
}

std::filesystem::path EditorApp::autosavePath(const std::string& scenePath) const {
    namespace fs = std::filesystem;
    if (scenePath.empty() || m_projectRoot.empty()) return {};
    const auto relative = fs::u8path(relativeToProject(scenePath)).lexically_normal();
    if (relative.empty() || relative.has_root_path() || *relative.begin() == ".." ||
        relative.filename().empty() || relative.filename() == ".") return {};
    std::error_code ec;
    const auto root = fs::canonical(fs::u8path(m_projectRoot), ec);
    if (ec) return {};
    // Alt klasörleri koru. A/B.json ve A_B.json birbirinin kopyasını ezmesin.
    const auto target = root / ".crowengine" / "autosave" / relative;
    if (fs::weakly_canonical(target, ec) != target || ec) return {};
    auto part = root;
    for (const auto& entry : target.lexically_relative(root)) {
        part /= entry;
        auto type = fs::symlink_status(part, ec).type();
        if (type == fs::file_type::not_found) break;
        if (ec || (part == target ? type != fs::file_type::regular : type != fs::file_type::directory)) return {};
    }
    return target;
}

void EditorApp::autosaveTick() {
    using Clock = std::chrono::steady_clock;
    if (!m_hasProject || !m_dirty || m_playing || !m_editScene || m_scenePath.empty() || !m_recoverPath.empty()) {
        if (!m_dirty) m_lastAutosave = Clock::now();
        return;
    }
    if (Clock::now() - m_lastAutosave < std::chrono::seconds(60)) return;
    m_lastAutosave = Clock::now();
    AnimationPanel::Suspend noPreview(m_animation, m_editScene.get());
    if (writeAutosave(*m_editScene, m_scenePath)) m_status = tr("Otomatik kaydedildi (kurtarma kopyası)");
}

bool EditorApp::writeAutosave(Scene& scene, const std::string& scenePath) {
    const std::filesystem::path path = autosavePath(scenePath);
    std::string text;
    if (path.empty() || !SceneSerializer::serializeToString(scene, text)) return false;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    return !ec && path == autosavePath(scenePath) && FileUtil::writeFileAtomically(path, text);
}

EditorApp::RecoveryCopies EditorApp::writeRecoveryCopies() {
    RecoveryCopies out;
    auto note = [&](bool ok, const std::string& path) {
        if (ok) ++out.saved;
        else out.failed.push_back(path.empty() ? std::string(tr("adsız sahne")) : relativeToProject(path));
    };
    if (m_dirty && m_editScene) {
        AnimationPanel::Suspend noPreview(m_animation, m_editScene.get());
        note(writeAutosave(*m_editScene, m_scenePath), m_scenePath);
    }
    for (std::size_t i = 0; i < m_tabs.size(); ++i) {
        const SceneTab& tab = m_tabs[i];
        if (static_cast<int>(i) != m_activeTab && tab.dirty && tab.scene)
            note(writeAutosave(*tab.scene, tab.path), tab.path);
    }
    // Kod dosyaları: sahne kopyasıyla karışmasın diye ayrı uzantıyla.
    for (const auto& [path, text] : m_code.unsavedTexts()) {
        const auto copy = autosavePath(path + ".unsaved");
        std::error_code ec;
        if (!copy.empty()) std::filesystem::create_directories(copy.parent_path(), ec);
        note(!copy.empty() && !ec && copy == autosavePath(path + ".unsaved") &&
             FileUtil::writeFileAtomically(copy, text), path);
    }
    if (m_translationTable.dirty()) {
        namespace fs = std::filesystem;
        const auto& path = m_translationTable.path();
        const auto file = fs::u8path(path);
        const auto text = m_translationTable.draftCsv();
        bool saved = false;
        for (int i = 1; i <= 100; ++i) {
            const auto suffix = i == 1 ? ".unsaved.csv" : ".unsaved-" + std::to_string(i) + ".csv";
            auto draft = file;
            draft.replace_extension(suffix);
            const auto copy = autosavePath(draft.u8string());
            if (copy.empty()) break;
            std::error_code ec;
            if (fs::exists(copy, ec)) continue;
            fs::create_directories(copy.parent_path(), ec);
            if (ec || copy != autosavePath(draft.u8string())) break;
            saved = FileUtil::createFileAtomically(copy, text);
            break;
        }
        note(saved, path);
    }
    return out;
}

void EditorApp::onDeviceLost() {
    const RecoveryCopies copies = writeRecoveryCopies();
    m_sessionLock.clear();   // kilit kalır: sonraki açılış bu oturumun yarıda kesildiğini bilir
    std::string text = tr("Ekran kartı yanıt vermeyi bıraktı; editör kapanıyor.");
    if (copies.saved > 0)
        text += "\n\n" + std::to_string(copies.saved) + tr(" kaydedilmemiş belgenin kurtarma kopyası yazıldı: ") +
                (std::filesystem::u8path(m_projectRoot) / ".crowengine" / "autosave").u8string() + "\n" +
                tr("Sahne yeniden açılınca geri yükleme önerilir. Kod kopyaları .unsaved, çeviri kopyaları CSV olarak saklanır.");
    if (!copies.failed.empty()) {
        text += std::string("\n\n") + tr("Kopyası yazılamayanlar:");
        for (const std::string& path : copies.failed) text += "\n• " + path;
    }
    LOG_ERROR(text);
    if (!std::getenv("CROWENGINE_NO_ERROR_DIALOGS"))
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CrowEngine", text.c_str(), nullptr);
}

void EditorApp::clearAutosave() {
    const std::filesystem::path path = autosavePath(m_scenePath);
    std::error_code ec;
    if (!path.empty()) std::filesystem::remove(path, ec);
}

void EditorApp::checkAutosave() {
    namespace fs = std::filesystem;
    m_unreadableScene.clear();
    m_recoverPath.clear();
    m_openRecoverPopup = false;
    const fs::path path = autosavePath(m_scenePath);
    std::error_code ec;
    if (path.empty() || !fs::is_regular_file(path, ec)) return;
    const auto saved = fs::last_write_time(path, ec);
    if (ec) return;
    // Hiç kaydedilmemiş sahnenin dosyası yoktur: kopya her zaman daha yenidir
    // (eskiden zaman okunamayınca kopya siliniyordu).
    std::error_code sceneEc;
    const bool sceneExists = fs::is_regular_file(m_scenePath, sceneEc);
    const auto scene = sceneExists ? fs::last_write_time(m_scenePath, sceneEc)
                                   : fs::file_time_type::min();
    if (!sceneExists || (!sceneEc && saved > scene)) {
        m_recoverPath = path.u8string();
        m_openRecoverPopup = true;
    } else {
        fs::remove(path, ec);   // sahne daha yeni: kopya eskidi
    }
}

void EditorApp::recoverUnreadableScene(const std::string& path) {
    namespace fs = std::filesystem;
    const auto failed = path;
    const auto copy = autosavePath(failed);
    const auto reason = SceneSerializer::lastError();
    loadBlankScene();
    m_status = tr("Sahne dosyası okunamadı: ") + failed + " — " + reason;
    m_assets.setStatus(m_status, true);
    // Dosya bozuksa tarihinden bağımsız olarak kurtarma şansı ver.
    // Kullanıcı kayıt yaparsa bozuk asıl dosya yerine yeni bir yol kullanılır.
    std::error_code ec;
    if (!copy.empty() && fs::is_regular_file(fs::symlink_status(copy, ec))) {
        m_unreadableScene = failed;
        m_recoverPath = copy.u8string();
        m_openRecoverPopup = true;
    }
}

void EditorApp::drawRecoverPopup() {
    const char* kTitle = tr("Kaydedilmemiş değişiklikler");
    if (m_openRecoverPopup) {
        ImGui::OpenPopup(kTitle);
        m_openRecoverPopup = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const auto& pal = EditorTheme::pal();
    const float W = 460.f;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    if (m_unreadableScene.empty())
        ImGui::Text(tr("%s için otomatik kaydedilmiş, son kayıttan daha yeni bir kopya var."),
                    relativeToProject(m_scenePath).c_str());
    else
        ImGui::Text(tr("%s okunamadı. Kurtarma kopyası %s adıyla açılacak. Asıl dosya korunacak."),
                    relativeToProject(m_unreadableScene).c_str(), relativeToProject(m_scenePath).c_str());
    ImGui::TextColored(pal.textDim, tr("Editör beklenmedik şekilde kapanmış ya da değişiklikler "
                                    "kaydedilmeden çıkılmış olabilir."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    const float bw = 140.f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + W - bw * 2.f - 8.f);
    if (ImGui::Button(tr("Yok say"), ImVec2(bw, 0))) {
        std::error_code ec;
        if (m_unreadableScene.empty() && !m_sceneRevision.size && !m_dirty) m_openNewScenePopup = true;
        if (m_unreadableScene.empty() && autosavePath(m_scenePath) == std::filesystem::u8path(m_recoverPath))
            std::filesystem::remove(std::filesystem::u8path(m_recoverPath), ec);
        m_recoverPath.clear();
        m_unreadableScene.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine(0.f, 8.f);
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accentHi);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accentLo);
    ImGui::PushStyleColor(ImGuiCol_Text, EditorTheme::onAccent());
    if (ImGui::Button(tr("Geri yükle"), ImVec2(bw, 0))) {
        std::string text;
        auto scene = std::make_shared<Scene>("Editor");
        const auto recovery = autosavePath(m_unreadableScene.empty() ? m_scenePath : m_unreadableScene);
        if (!recovery.empty() && recovery == std::filesystem::u8path(m_recoverPath) &&
            FileUtil::readFile(recovery, text) &&
            SceneSerializer::deserializeFromString(*scene, text)) {
            m_animation.reset();   // eski sahnenin önizlemesi sahneyle birlikte gider
            m_editScene = scene;
            m_history.reset(*m_editScene, /*saved=*/false);
            resetSceneView();
            markDirty(true);   // diske yazılmadı: kullanıcı kaydedince kalıcı olur
            m_status = tr("Kurtarma kopyası geri yüklendi — kaydetmeyi unutmayın");
        } else {
            m_status = tr("Kurtarma kopyası okunamadı");
            if (m_unreadableScene.empty() && !m_sceneRevision.size && !m_dirty) m_openNewScenePopup = true;
        }
        m_recoverPath.clear();
        m_unreadableScene.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor(4);
    ImGui::EndPopup();
}

std::filesystem::path EditorApp::gameSaveDirectory() const {
    namespace fs = std::filesystem;
    if (!m_hasProject || m_playing || m_restricted || m_projectRoot.empty()) return {};
    std::error_code ec;
    const auto root = fs::canonical(fs::u8path(m_projectRoot), ec);
    if (ec || root.empty()) return {};
    const auto data = root / ".crowengine", saves = data / "saves";
    if (!fs::is_directory(fs::symlink_status(data, ec)) ||
        !fs::is_directory(fs::symlink_status(saves, ec)) || fs::canonical(saves, ec) != saves || ec) return {};
    return saves;
}

void EditorApp::drawClearSavesPopup() {
    const char* title = tr("Oyun kayıtları silinsin mi?");
    if (m_confirmClearSaves) {
        m_confirmClearSaves = false;
        ImGui::OpenPopup(title);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 410.f);
    ImGui::TextWrapped("%s", tr("Bu projede editörle oynarken kaydedilen ilerleme ve oyuncu ayarları silinecek. Bu işlem geri alınamaz."));
    ImGui::TextDisabled("%s", ".crowengine/saves/");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    if (ImGui::Button(tr("Vazgeç"), ImVec2(130.f, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::SetItemDefaultFocus();
    ImGui::SameLine();
    if (ImGui::Button(tr("Kayıtları sil"), ImVec2(150.f, 0))) {
        const auto saves = gameSaveDirectory();
        std::error_code ec;
        if (saves.empty()) m_status = tr("Kayıt klasörü doğrulanamadı.");
        else {
            std::filesystem::remove_all(saves, ec);
            m_status = ec ? tr("Oyun kayıtları silinemedi: ") + ec.message()
                          : tr("Oyun kayıtları ve oyuncu ayarları silindi; oyun ilk kez açılıyormuş gibi başlar.");
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorApp::showProjectManager() {
    m_projectManager.setMessage({}, false);
    m_showProjectManager = true;
}

std::string EditorApp::savedRenderer() {
    EditorPreferences preferences;
    if (!loadEditorPreferences(preferences)) return "auto";
    return preferences.renderer.empty() ? "auto" : preferences.renderer;
}

bool EditorApp::restartRequested() { return g_restartRequested; }

void EditorApp::setReopenLastProject(bool reopen) { g_reopenLastProject = reopen; }

void EditorApp::initialWindowSize(int& width, int& height) {
    // Son proje yeniden açılacaksa (yeniden başlatma) editörün kayıtlı boyutu,
    // değilse açılış ekranının derli toplu boyutu. Konum ve ekrana sığdırma
    // onInit'te (restoreWindowGeometry); burada SDL ekran bilgisi henüz yok.
    width = 1120;
    height = 720;
    EditorPreferences preferences;
    if (g_reopenLastProject && loadEditorPreferences(preferences) && preferences.windowValid &&
        !preferences.projectRoot.empty() && ProjectSettings::isProject(preferences.projectRoot)) {
        width = preferences.windowW;
        height = preferences.windowH;
    }
}

void EditorApp::applyProjectSettings(const ProjectInfo& info) {
    // Girdi eylemleri: projenin input.json'u, eksikler motorun varsayılanı.
    InputMap::clearAll();
    if (m_hasProject)
        InputMap::load((std::filesystem::u8path(m_projectRoot) / "input.json").u8string());
    InputMap::setupDefaults();
    m_inspector.setLayerNames(info.layers);
    PhysicsWorld::setScriptPixelUnits(info.layers.scriptUnits == "pixels");
    PhysicsWorld::setInterpolationEnabled(info.layers.interpolation);
    AudioEngine::applyMix(info.audio);   // editörün dinlemesi de projenin yollarından geçer
    Application::setScreenScaling(info.game.screenScaling());   // Oynat ve Oyun önizlemesi
    UI::setReferenceSize({ static_cast<float>(info.game.width), static_cast<float>(info.game.height) });
}

void EditorApp::openSettings(SettingsWindow::Page page) {
    m_settings.editorRenderer = m_editorRenderer;
    m_settings.runningRenderer = RHI::backendKey(m_window.getBackend());
    m_settings.rendererSource = m_window.backendSource();
    m_settings.rendererFallbackReason = m_window.backendFallbackReason();
    m_settings.open(m_hasProject ? m_projectRoot : std::string(), page);
}

void EditorApp::createScriptForSelected() {
    if (!m_editScene || !m_hasProject || m_selected == entt::null) return;
    auto& reg = m_editScene->getRegistry();
    if (!reg.valid(m_selected)) return;
    const auto* tag = reg.try_get<TagComponent>(m_selected);
    std::string registry, error;
    const std::filesystem::path file = ScriptTemplates::create(std::filesystem::u8path(m_projectRoot),
                                                               tag ? tag->name : "Yeni", registry, error);
    if (file.empty()) {
        m_status = tr("Script oluşturulamadı: ") + error;
        return;
    }
    // Ad hemen bağlanır: derleme bitince script kendiliğinden çalışır.
    ScriptRegistry::bindTo(reg, m_selected, registry);
    pushHistory();
    m_code.openFile(file.u8string());
    m_showCode = true;
    m_focusCodePanel = true;
    m_hotReload.requestBuild();
    m_status = tr("Script oluşturuldu: Scripts/") + file.filename().u8string() +
               (m_restricted ? tr(" — kısıtlı mod: projeye güvenene kadar derlenmez; nesneye \"")
                             : tr(" — kaydettikçe derlenir; nesneye \"")) + registry + tr("\" olarak bağlandı.");
}

void EditorApp::openScriptSource(const std::string& registryName) {
    const std::filesystem::path file =
        ScriptTemplates::findSource(std::filesystem::u8path(m_projectRoot), registryName);
    if (file.empty()) {
        m_status = "\"" + registryName + tr("\" script'inin kaynağı Scripts/ içinde bulunamadı.");
        return;
    }
    m_code.openFile(file.u8string());
    m_showCode = true;
    m_focusCodePanel = true;
}

void EditorApp::persistEditorPreferences() const {
    EditorPreferences preferences;
    preferences.layoutVersion = kLayoutVersion;
    // Açık proje yokken (açılış ekranı) son proje bilgisi silinmez.
    EditorPreferences previous;
    const bool hadPrevious = loadEditorPreferences(previous);
    preferences.projectRoot  = m_hasProject ? m_projectRoot : (hadPrevious ? previous.projectRoot : "");
    preferences.scenePath    = m_hasProject ? m_scenePath : (hadPrevious ? previous.scenePath : "");
    preferences.themeKey     = EditorTheme::key(m_theme);
    preferences.showConsole  = m_showConsole;
    preferences.showProfiler = m_showProfiler;
    preferences.showTiles    = m_showTiles;
    preferences.showHistory  = m_showHistory;
    preferences.showAnimTree = m_showAnimTree;
    preferences.snap         = m_snap;
    preferences.snapMove     = m_snapMove;
    preferences.snapAngle    = m_snapAngle;
    preferences.showGrid     = m_showGrid;
    preferences.showRulers   = m_showRulers;
    preferences.snapObjects  = m_snapObjects;
    preferences.showCode     = m_showCode;
    preferences.showGameView = m_showGameView;
    preferences.codeTheme    = static_cast<int>(m_code.theme());
    preferences.codeFontName = m_code.fontName();
    preferences.codeFontSize = EditorUI::CodeFontSize();
    preferences.checkUpdates = m_checkUpdates;
    preferences.renderer = m_editorRenderer;
    preferences.lastUpdateCheck = m_lastUpdateCheck;
    preferences.knownVersion = m_updates.latestVersion();
    preferences.knownPage = m_updates.releasePage();
    preferences.workspace = static_cast<int>(m_workspace);
    preferences.language = m_language;
    preferences.layouts = m_layouts;
    // Odak kipindeki gizli bölgeler kalıcı değildir: yeniden açılışta paneller görünür.
    for (int i = 0; i < Workspace::kCount; ++i)
        if (m_focusMode[static_cast<std::size_t>(i)]) {
            preferences.layouts[static_cast<std::size_t>(i)].showLeft = m_beforeFocusMode[static_cast<std::size_t>(i)].showLeft;
            preferences.layouts[static_cast<std::size_t>(i)].showRight = m_beforeFocusMode[static_cast<std::size_t>(i)].showRight;
            preferences.layouts[static_cast<std::size_t>(i)].showBottom = m_beforeFocusMode[static_cast<std::size_t>(i)].showBottom;
        }
    // Pencere geometrisi yalnız editör kipinde ölçülür; açılış ekranındayken
    // önceki editör boyutu korunur.
    const WindowGeometry& geometry = m_editorGeometry;
    if (geometry.valid) {
        preferences.windowValid = true;
        preferences.windowX = geometry.x;
        preferences.windowY = geometry.y;
        preferences.windowW = geometry.w;
        preferences.windowH = geometry.h;
        preferences.windowMaximized = geometry.maximized;
    } else if (hadPrevious && previous.windowValid) {
        preferences.windowValid = true;
        preferences.windowX = previous.windowX;
        preferences.windowY = previous.windowY;
        preferences.windowW = previous.windowW;
        preferences.windowH = previous.windowH;
        preferences.windowMaximized = previous.windowMaximized;
    }
    saveEditorPreferences(preferences);
}

void EditorApp::markDirty(bool dirty) {
    if(dirty && m_editScene) {
        auto& registry=m_editScene->getRegistry();
        for(auto entity:registry.view<RenderTrackingState>()) RenderChanges::mark(registry,entity);
    }
    m_dirty = dirty;
    if (!m_hasProject) {
        SDL_SetWindowTitle(m_window.getSDLWindow(), "CrowEngine");
        return;
    }
    const std::string scene = std::filesystem::u8path(m_scenePath).filename().u8string();
    const std::string project = std::filesystem::u8path(m_projectRoot).filename().u8string();
    std::string title = scene.empty() ? tr("Adsız Sahne") : scene;
    if (dirty) title += "  ●";
    if (!project.empty() && project != ".") title += " — " + project;
    title += tr(" — CrowEngine");
    SDL_SetWindowTitle(m_window.getSDLWindow(), title.c_str());
}

void EditorApp::savePrefabOfSelected() {
    if (m_selected == entt::null || !m_editScene) return;
    auto& reg = m_editScene->getRegistry();
    if (!reg.valid(m_selected)) return;

    // Dosya adı = nesnenin adı. Türkçe harfler korunur; yalnız dosya adında
    // sorun çıkaran karakterler "_" olur.
    std::string name = tr("Nesne");
    if (auto* tag = reg.try_get<TagComponent>(m_selected)) name = tag->name;
    std::string safe;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        safe += (u < 0x20 || std::strchr("/\\:*?\"<>| .", c)) ? '_' : c;
    }
    if (safe.empty()) safe = tr("Nesne");
    // Başka bir prefab'ın üstüne yazılmaz: ad çakışırsa sayı eklenir. Nesne
    // zaten bu dosyanın örneğiyse aynı dosya güncellenir.
    namespace fs = std::filesystem;
    std::string currentSource;
    if (const auto* inst = reg.try_get<PrefabInstanceComponent>(m_selected))
        currentSource = inst->source;
    // Yollar UTF-8'dir (u8path): Windows'ta string() yerel kod sayfasına
    // çevirir ve "Gölge" gibi adları bozardı.
    fs::path path = fs::u8path(m_projectRoot) / fs::u8path(safe + ".prefab.json");
    std::error_code ec;
    for (int n = 2; fs::exists(path, ec) && relativeToProject(path.u8string()) != currentSource; ++n)
        path = fs::u8path(m_projectRoot) / fs::u8path(safe + "_" + std::to_string(n) + ".prefab.json");

    if (SceneSerializer::saveEntityAsPrefab(*m_editScene, m_selected, path.u8string())) {
        pushHistory(/*force=*/true);   // nesne artık prefab örneği
        m_sceneListDirty = true;
        m_status = tr("Prefab kaydedildi: ") + relativeToProject(path.u8string()) +
                   tr(" — nesne artık onun örneği; Proje panelinden başka sahnelere sürükleyebilirsin");
    } else {
        m_status = tr("Prefab kaydedilemedi (Konsol'a bakın)");
    }
}

// ════════════════════════════════════════════════════════════════════════════
//  Çeviri tabloları
// ════════════════════════════════════════════════════════════════════════════
namespace EditorAppInternal {
// Menülerde dilin adı ("en" → "İngilizce (en)"); bilinmeyen kod olduğu gibi.
std::string languageLabel(const std::string& code) {
    static const std::unordered_map<std::string, const char*> names = {
        { "tr", "Türkçe" }, { "en", "İngilizce" }, { "de", "Almanca" }, { "fr", "Fransızca" },
        { "es", "İspanyolca" }, { "it", "İtalyanca" }, { "pt", "Portekizce" }, { "ru", "Rusça" },
        { "ja", "Japonca" }, { "zh", "Çince" }, { "ko", "Korece" }, { "ar", "Arapça" },
        { "pl", "Lehçe" }, { "nl", "Felemenkçe" }, { "az", "Azerbaycanca" }, { "uk", "Ukraynaca" },
    };
    const auto it = names.find(code.substr(0, code.find('_')));
    return it == names.end() ? code : std::string(tr(it->second)) + " (" + code + ")";
}
} // namespace EditorAppInternal

void EditorApp::refreshTranslations(bool force) {
    namespace fs = std::filesystem;
    const auto files = TranslationTablePanel::projectTables(m_hasProject ? m_projectRoot : std::string());
    std::string sig = m_hasProject ? m_projectRoot : std::string();
    for (const auto& name : files) {
        std::error_code ec;
        const auto f = fs::u8path(name);
        const auto stamp = static_cast<long long>(fs::last_write_time(f, ec).time_since_epoch().count());
        sig += "|" + name + ":" + std::to_string(stamp) + ":" + std::to_string(fs::file_size(f, ec));
    }
    if (!force && sig == m_translationSig) return;
    const bool first = m_translationSig.empty();
    m_translationSig = std::move(sig);
    if (!m_hasProject) { Localization::clear(); return; }
    ProjectInfo info;
    if (ProjectSettings::load(m_projectRoot, info)) {
        m_gameLanguage = info.game.language.empty() ? "auto" : info.game.language;
        UI::setReferenceSize({ static_cast<float>(info.game.width), static_cast<float>(info.game.height) });
    }
    std::string error;
    if (!Localization::reloadCsvFiles(files, &error)) {
        m_status = tr("Çeviriler yenilenemedi. ") + error;
        m_assets.setStatus(m_status, true);
        LOG_WARN(m_status);
        return;
    }
    if (!m_playing) Localization::setLanguage(m_gameLanguage);
    if (!files.empty() && !first)
        m_status = tr("Çeviriler yenilendi: ") + std::to_string(Localization::languages().size()) + tr(" dil");
}

void EditorApp::setGameLanguage(const std::string& code) {
    if (!m_hasProject || m_playing) return;
    ProjectInfo info;
    if (!ProjectSettings::load(m_projectRoot, info)) {
        m_status = tr("project.json okunamadı.");
        return;
    }
    info.game.language = code.empty() ? "auto" : code;
    if (info.formatVersion == 0) info.formatVersion = ProjectSettings::kFormatVersion;
    if (ProjectSettings::save(m_projectRoot, info)) {
        m_gameLanguage = info.game.language;
        Localization::setLanguage(m_gameLanguage);
        m_status = tr("Oyun dili: ") + (m_gameLanguage == "auto" ? std::string(tr("otomatik (sistem dili)"))
                                                             : languageLabel(m_gameLanguage));
    } else
        m_status = tr("project.json yazılamadı");
}

void EditorApp::drawLanguageMenu() {
    if (!ImGui::BeginMenu(tr("Oyun dili"), m_hasProject && !m_playing)) {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(tr("Metinler translations.csv tablosundan bu dilde gösterilir;\n"
                              "dışa aktarılan oyun da bu dille açılır."));
        return;
    }
    m_actions.menuItem("project.translations");
    const auto tables = TranslationTablePanel::projectTables(m_projectRoot);
    if (tables.size() > 1 && ImGui::BeginMenu(tr("Çeviri dosyaları"))) {
        for (const auto& path : tables) {
            const auto label = std::filesystem::u8path(path).lexically_relative(
                std::filesystem::u8path(m_projectRoot)).generic_u8string();
            if (ImGui::MenuItem(label.c_str()) && m_assets.onOpenTable) m_assets.onOpenTable(path);
        }
        ImGui::EndMenu();
    }
    ImGui::Separator();
    const std::string system = Localization::systemLanguage();
    const std::string autoLabel = tr("Otomatik (oyuncunun dili") +
        (system.empty() ? std::string(")") : ": " + system + ")");
    if (ImGui::MenuItem(autoLabel.c_str(), nullptr, m_gameLanguage == "auto"))
        setGameLanguage("auto");
    const std::vector<std::string> langs = Localization::languages();
    if (!langs.empty()) ImGui::Separator();
    for (const std::string& code : langs)
        if (ImGui::MenuItem(languageLabel(code).c_str(), nullptr, m_gameLanguage == code))
            setGameLanguage(code);
    if (langs.empty()) {
        ImGui::Separator();
        ImGui::TextDisabled("%s", tr("Çeviri tablosunu açıp ilk satırı kaydedin.\nDiller bu menüde görünecek."));
    }
    ImGui::EndMenu();
}

#include "Editor/Dialogs/ExportTemplatesDialog.h"
#include "Editor/Tools/Export/ExportTemplates.h"
#include "Editor/Tools/NativeFileDialog.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorWidgets.h"
#include "Platform/PlatformPaths.h"
#include "Scene/ProjectSettings.h"
#include <imgui.h>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace {

const ImVec4 kErrorColor(0.96f, 0.42f, 0.38f, 1.f);

const char* sourceLabel(ExportTemplates::Source source) {
    switch (source) {
    case ExportTemplates::Source::Bundled:     return tr("Kurulumla geldi");
    case ExportTemplates::Source::Installed:   return tr("Kuruldu");
    case ExportTemplates::Source::Development: return tr("Geliştirme derlemesinin çalıştırıcısı");
    case ExportTemplates::Source::Override:    return tr("CROWENGINE_PLAYER ile verildi");
    case ExportTemplates::Source::None:        break;
    }
    return tr("Kurulu değil");
}

// Uzun yolun başı kısaltılır: "…/export_templates/5.2.0/windows/CrowEnginePlayer.exe".
std::string ellipsizeLeft(const std::string& text, float maxWidth) {
    if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth) return text;
    const std::string dots = "…";
    std::size_t start = 0;
    while (start < text.size() && ImGui::CalcTextSize((dots + text.substr(start)).c_str()).x > maxWidth) {
        ++start;
        while (start < text.size() && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) ++start;
    }
    return dots + text.substr(start);
}

void spinner(ImDrawList* dl, ImVec2 c, ImU32 color) {
    const float t = static_cast<float>(ImGui::GetTime());
    dl->PathArcTo(ImVec2(c.x + 9.f, c.y + 9.f), 7.f, t * 6.f, t * 6.f + 4.2f, 20);
    dl->PathStroke(color, 0, 2.2f);
}

} // namespace

ExportTemplatesDialog::~ExportTemplatesDialog() {
    if (m_job && m_job->thread.joinable()) m_job->thread.join();
}

std::string ExportTemplatesDialog::takeStatus() {
    std::string s;
    s.swap(m_status);
    return s;
}

void ExportTemplatesDialog::start(Work work) {
    if (busy()) return;
    if (m_job && m_job->thread.joinable()) m_job->thread.join();
    m_error.clear();
    m_message.clear();
    m_job = std::make_unique<Job>();
    Job* job = m_job.get();
    job->thread = std::thread([job, work] {
        std::string message, error;
        const bool ok = work(message, error, [job](const std::string& line) {
            std::lock_guard<std::mutex> lock(job->mutex);
            job->progress = line;
        });
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            job->ok = ok;
            job->message = message;
            job->error = error;
        }
        job->done = true;
    });
}

void ExportTemplatesDialog::draw() {
    const std::string title = std::string(tr("Dışa Aktarma Şablonları")) + "###export_templates";
    if (m_openRequest) {
        ImGui::OpenPopup(title.c_str());
        m_openRequest = false;
        m_error.clear();
        m_message.clear();
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(580.f, 0.f), ImGuiCond_Appearing);
    m_visible = ImGui::BeginPopupModal(title.c_str(), nullptr,
                                       ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    if (!m_visible) return;

    if (m_job && m_job->done.load()) {
        if (m_job->thread.joinable()) m_job->thread.join();
        if (m_job->ok) { m_message = m_job->message; m_status = m_job->message; }
        else m_error = m_job->error;
        m_job.reset();
    }
    const auto& pal = EditorTheme::pal();
    const float W = 556.f;
    const bool running = busy();

    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
    ImGui::TextColored(pal.textDim, tr("Şablon, bir platformun hazır oyun çalıştırıcısıdır: dışa aktarırken "
                                       "oyununuz onun içine paketlenir, motor yeniden derlenmez. Bir platform "
                                       "için oyun çıkarmak o platformun şablonunu ister; Mac'te Windows oyunu "
                                       "da böyle çıkar. Kurulum şablonları kendisi getirir; eksik olanı buradan "
                                       "indirin ya da başka bir bilgisayarda Paylaş düğmesiyle kaydedilmiş zip'ten "
                                       "kurun. Şablon editörle aynı sürümde olmalı: %s."),
                       ProjectSettings::engineVersion());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(W, 6.f));

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 line = EditorTheme::U32(pal.light ? pal.border : EditorTheme::mix(pal.border, pal.edge, 0.25f));
    for (RenderPlatform platform : ExportTemplates::platforms()) {
        const ExportTemplates::Status status = ExportTemplates::find(platform);
        const bool host = platform == RHI::hostPlatform();
        const float rowH = 64.f;
        const ImVec2 o = ImGui::GetCursorScreenPos();
        dl->AddLine(o, ImVec2(o.x + W, o.y), line);

        // Sol: ad (+ "bu bilgisayar"), durum, yer.
        ImFont* strong = EditorUI::StrongFont();
        const float nameSize = ImGui::GetFontSize() + 2.f;
        const char* name = ExportTemplates::displayName(platform);
        dl->AddText(strong, nameSize, ImVec2(o.x, o.y + 10.f), EditorTheme::U32(pal.text), name);
        if (host) {
            const float nx = o.x + strong->CalcTextSizeA(nameSize, FLT_MAX, 0.f, name).x + 10.f;
            EditorUI::Caption(dl, ImVec2(nx, o.y + 14.f), tr("bu bilgisayar"), EditorTheme::U32(pal.textDim));
        }
        const ImVec4 statusColor = status.ok() ? pal.accent2 : pal.textDim;
        dl->AddText(ImVec2(o.x, o.y + 31.f), EditorTheme::U32(statusColor), sourceLabel(status.source));

        // Sağ: duruma uyan eylemler.
        std::vector<int> actions;   // 0 indir, 1 dosyadan kur, 2 kaldır, 3 paylaş
        const bool bundled = status.source == ExportTemplates::Source::Bundled;
        if (!host && !bundled && !ExportTemplates::downloadUrl(platform).empty()) actions.push_back(0);
        if (!bundled && (!host || !status.ok())) actions.push_back(1);
        if (status.source == ExportTemplates::Source::Installed) actions.push_back(2);
        if (status.ok()) actions.push_back(3);
        const char* labels[] = { tr("İndir"), tr("Dosyadan kur..."), tr("Kaldır"), tr("Paylaş...") };
        const ImGuiStyle& style = ImGui::GetStyle();
        float buttonsW = 0.f;
        for (int a : actions) buttonsW += ImGui::CalcTextSize(labels[a]).x + style.FramePadding.x * 2.f + 6.f;
        if (status.ok()) {
            ImGui::PushFont(nullptr, 11.5f);
            const std::string where = ellipsizeLeft(status.player.u8string(), W - buttonsW - 16.f);
            dl->AddText(ImVec2(o.x, o.y + 47.f), EditorTheme::U32(EditorTheme::alpha(pal.textDim, 0.8f)), where.c_str());
            ImGui::PopFont();
        }
        ImGui::SetCursorScreenPos(ImVec2(o.x + W - buttonsW + 6.f, o.y + (rowH - ImGui::GetFrameHeight()) * 0.5f));
        ImGui::PushID(static_cast<int>(platform));
        if (running) ImGui::BeginDisabled();
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (i) ImGui::SameLine(0.f, 6.f);
            if (!ImGui::Button(labels[actions[i]])) continue;
            switch (actions[i]) {
            case 0:
                start([platform](std::string& message, std::string& error, const Progress& progress) {
                    std::vector<RenderPlatform> installed;
                    if (!ExportTemplates::download(platform, installed, error, progress)) return false;
                    message = std::string(tr("İndirildi ve kuruldu: ")) + ExportTemplates::displayName(platform);
                    return true;
                });
                break;
            case 1:
                if (auto file = NativeFileDialog::chooseFile(tr("Şablon zip'i (CrowEngine-…-templates-….zip)"),
                                                             PlatformPaths::documentsDirectory())) {
                    const fs::path zip = *file;
                    start([zip](std::string& message, std::string& error, const Progress& progress) {
                        std::vector<RenderPlatform> installed;
                        if (!ExportTemplates::install(zip, installed, error, progress)) return false;
                        message = tr("Kuruldu:");
                        for (RenderPlatform p : installed) message += std::string(" ") + ExportTemplates::displayName(p);
                        return true;
                    });
                }
                break;
            case 2: {
                std::string error;
                if (ExportTemplates::uninstall(platform, error))
                    m_message = std::string(tr("Kaldırıldı: ")) + ExportTemplates::displayName(platform);
                else
                    m_error = error;
                break;
            }
            case 3:
                if (auto dir = NativeFileDialog::chooseFolder(tr("Şablonun kaydedileceği klasör"),
                                                              PlatformPaths::documentsDirectory())) {
                    const fs::path zip = *dir / fs::u8path(ExportTemplates::packFileName(platform));
                    start([platform, zip](std::string& message, std::string& error, const Progress& progress) {
                        progress(tr("Şablon paketleniyor..."));
                        if (!ExportTemplates::pack(platform, zip, error)) return false;
                        message = tr("Şablon kaydedildi: ") + zip.u8string();
                        return true;
                    });
                }
                break;
            }
        }
        if (running) ImGui::EndDisabled();
        ImGui::PopID();
        ImGui::SetCursorScreenPos(o);
        ImGui::Dummy(ImVec2(W, rowH));
    }
    {
        const ImVec2 o = ImGui::GetCursorScreenPos();
        dl->AddLine(o, ImVec2(o.x + W, o.y), line);
    }
    ImGui::Dummy(ImVec2(W, 4.f));

    // Durum: sürüyor / hata / tamam.
    if (running) {
        std::string progress;
        {
            std::lock_guard<std::mutex> lock(m_job->mutex);
            progress = m_job->progress;
        }
        const ImVec2 c = ImGui::GetCursorScreenPos();
        spinner(dl, c, EditorTheme::U32(pal.accent));
        ImGui::SetCursorScreenPos(ImVec2(c.x + 26.f, c.y));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - 30.f);
        ImGui::TextColored(pal.textDim, "%s", progress.empty() ? tr("Hazırlanıyor...") : progress.c_str());
        ImGui::PopTextWrapPos();
    } else if (!m_error.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
        ImGui::TextColored(kErrorColor, "%s", m_error.c_str());
        ImGui::PopTextWrapPos();
    } else if (!m_message.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W);
        ImGui::TextColored(pal.accent2, "%s", m_message.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();

    // Alt satır: şablon klasörü solda, Kapat sağda.
    if (ImGui::Button(tr("Şablon klasörü"))) {
        std::error_code ec;
        const fs::path root = ExportTemplates::root();
        fs::create_directories(root, ec);
        EditorUI::RevealInFileManager(root.u8string());
    }
    const float closeW = 120.f;
    ImGui::SameLine(0.f, 0.f);
    ImGui::SetCursorPosX(ImGui::GetCursorStartPos().x + W - closeW);
    if (running) ImGui::BeginDisabled();
    if (ImGui::Button(tr("Kapat"), ImVec2(closeW, 0.f)) || (!running && ImGui::IsKeyPressed(ImGuiKey_Escape)))
        ImGui::CloseCurrentPopup();
    if (running) ImGui::EndDisabled();
    ImGui::EndPopup();
}

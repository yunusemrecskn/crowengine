#include "Editor/Panels/TranslationTablePanel.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/Content/EditableText.h"
#include "Editor/Content/AssetTypes.h"
#include "Editor/UI/EditorWidgets.h"
#include <unordered_set>
#include <imgui_internal.h>
#include "Core/Utf8.h"
#include "Core/FileUtil.h"
#include "Core/Localization.h"
#include "Editor/UI/EditorTheme.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>

namespace {
constexpr std::size_t kMaxColumns = IMGUI_TABLE_MAX_COLUMNS - 1;
constexpr std::size_t kMaxCells = 1024u * 1024u;

std::string lower(const std::string& text) { return Utf8::searchKey(text); }

// std::string'i doğrudan düzenleyen hücre (yeniden boyutlanır).
bool cellInput(const char* id, std::string& text) {
    const auto resize = [](ImGuiInputTextCallbackData* data) -> int {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            auto* str = static_cast<std::string*>(data->UserData);
            str->resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = str->data();
        }
        return 0;
    };
    ImGui::SetNextItemWidth(-1.f);
    return ImGui::InputText(id, text.data(), text.capacity() + 1, ImGuiInputTextFlags_CallbackResize, resize, &text);
}

} // namespace

void TranslationTablePanel::focusTable() {
    m_open = m_focus = m_recount = true;
    m_askClose = m_messageError = m_scrollToNewKey = false;
    m_filter[0] = m_language[0] = '\0';
    m_message.clear();
}

std::vector<std::string> TranslationTablePanel::projectTables(const std::string& project) {
    namespace fs = std::filesystem;
    std::vector<std::string> tables;
    if (project.empty()) return tables;
    const auto root = fs::u8path(project);
    const auto main = root / "translations.csv", dir = root / "translations";
    std::error_code ec;
    if (fs::is_regular_file(fs::symlink_status(main, ec))) tables.push_back(main.generic_u8string());
    if (!fs::is_directory(fs::symlink_status(dir, ec))) return tables;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().u8string();
        if (name.empty() || name.front() == '.') { it.disable_recursion_pending(); continue; }
        std::error_code typeEc;
        if (fs::is_regular_file(it->symlink_status(typeEc)) && AssetTypes::lowerExtension(it->path()) == ".csv")
            tables.push_back(it->path().generic_u8string());
    }
    std::sort(tables.begin(), tables.end());
    return tables;
}

bool TranslationTablePanel::openOrCreate(const std::string& project, std::string* error) {
    namespace fs = std::filesystem;
    if (error) error->clear();
    if (m_open) { m_focus = true; return true; }
    std::error_code ec;
    const fs::path root = fs::canonical(fs::u8path(project), ec);
    if (ec || root.empty() || !fs::is_directory(root, ec)) {
        if (error) *error = tr("Proje klasörü bulunamadı.");
        return false;
    }
    const auto path = root / "translations.csv";
    if (fs::symlink_status(path, ec).type() != fs::file_type::not_found)
        return open(path.u8string(), error, root.u8string());
    const auto tables = projectTables(root.u8string());
    if (!tables.empty()) return open(tables.front(), error, root.u8string());
    m_path = path.u8string();
    m_project = root.u8string();
    m_rows = {{"anahtar", "tr", "en"}, {"MENU_START", "Başla", "Start"}};
    m_new = m_dirty = true;
    focusTable();
    return true;
}

bool TranslationTablePanel::open(const std::string& path, std::string* error, const std::string& project) {
    namespace fs = std::filesystem;
    if (error) error->clear();
    if (m_dirty) {
        if (fs::u8path(path).lexically_normal() != fs::u8path(m_path).lexically_normal()) {
            if (error) *error = tr("Açık çeviri tablosunda kaydedilmemiş değişiklik var; önce kaydedin.");
            return false;
        }
        m_open = m_focus = true;
        return true;
    }
    const auto file = fs::u8path(path);
    const auto root = fs::u8path(project);
    std::error_code ec;
    std::string text, why;
    if (!root.empty() && !AssetTypes::isTranslationTable(file.lexically_relative(root))) {
        if (error) *error = tr("Çeviriler için translations.csv veya translations/ altında bir CSV seçin.");
        return false;
    }
    if (AssetTypes::lowerExtension(file) != ".csv" || fs::is_symlink(file, ec) ||
        !EditableText::read(file, text, why, root)) {
        if (error) *error = why.empty() ? tr("Dosya okunamadı: ") + path : why;
        return false;
    }
    auto rows = Localization::parseCsv(text);
    if (rows.empty()) {
        if (!text.empty()) {
            if (error) *error = tr("CSV okunamadı. Tırnakları ve ayraçları metin olarak açıp denetleyin.");
            return false;
        }
        rows.push_back({"anahtar", "tr", "en"});
    }
    std::size_t columns = 2;
    for (const auto& row : rows) columns = std::max(columns, row.size());
    if (columns > kMaxColumns || rows.size() > kMaxCells / columns) {
        if (error) *error = tr("Tablo ızgara için çok büyük. Dosyayı metin olarak açın veya translations/ altında bölün.");
        return false;
    }
    for (auto& row : rows) row.resize(columns);
    m_rows = std::move(rows);
    m_path = path;
    m_project = project;
    m_dirty = text.empty();
    m_new = false;
    m_digest = Digest::sha256(text);
    focusTable();
    return true;
}

// Pano ve kurtarma kopyası, henüz doğrulanamayan hücreleri de korur.
std::string TranslationTablePanel::draftCsv() const {
    return Localization::writeCsv(m_rows);
}

bool TranslationTablePanel::save() {
    if (!m_dirty) return true;
    const auto fail = [&](const std::string& why) {
        m_message = why;
        m_messageError = true;
        return false;
    };
    auto rows = m_rows;
    while (rows.size() > 1 && std::all_of(rows.back().begin(), rows.back().end(),
          [](const auto& c) { return c.empty(); })) rows.pop_back();
    const auto issue = Localization::checkTable(rows);
    if (issue.code != Localization::TableIssue::Ok) return fail(EditableText::tableError(issue));

    const auto path = std::filesystem::u8path(m_path);
    std::error_code ec;
    std::string error;
    if (m_new) {
        if (std::filesystem::symlink_status(path, ec).type() != std::filesystem::file_type::not_found)
            return fail(tr("Bu isimde bir dosya zaten var."));
    } else if (std::filesystem::is_symlink(path, ec) ||
               !EditableText::unchanged(path, m_digest, error, std::filesystem::u8path(m_project))) {
        return fail(error.empty() ? tr("Dosya kaydedilemedi.") : error);
    }
    const std::string text = Localization::writeCsv(rows);
    if (!EditableText::validate(text, error)) return fail(error);
    const bool written = m_new ? FileUtil::createFileAtomically(path, text, &error)
                               : FileUtil::writeFileAtomically(path, text, &error);
    if (!written) return fail(error);
    m_digest = Digest::sha256(text);
    m_dirty = m_new = m_messageError = false;
    m_saved = m_recount = true;
    m_message = tr("Kaydedildi: ") + path.filename().u8string();
    return true;
}

void TranslationTablePanel::changed() {
    m_dirty = m_recount = true;
    m_message.clear();
    m_messageError = false;
}

void TranslationTablePanel::addLanguage() {
    const auto code = Localization::languageCode(m_language);
    auto issue = Localization::TableIssue::Ok;
    if (code.empty()) issue = Localization::TableIssue::Language;
    else for (std::size_t i = 1; i < m_rows.front().size(); ++i)
        if (Localization::languageCode(m_rows.front()[i]) == code) issue = Localization::TableIssue::RepeatedLanguage;
    if (issue != Localization::TableIssue::Ok) {
        m_message = tr(Localization::TableIssue{issue}.description());
        m_messageError = true;
        return;
    }
    if (m_rows.front().size() >= kMaxColumns || m_rows.size() > kMaxCells / (m_rows.front().size() + 1)) {
        m_message = tr("Tablo ızgara için çok büyük. Dosyayı metin olarak açın veya translations/ altında bölün.");
        m_messageError = true;
        return;
    }
    for (std::size_t r = 0; r < m_rows.size(); ++r) m_rows[r].push_back(r == 0 ? code : std::string());
    m_language[0] = '\0';
    changed();
}

void TranslationTablePanel::addKey() {
    if (m_rows.size() >= kMaxCells / m_rows.front().size()) {
        m_message = tr("Tablo ızgara için çok büyük. Dosyayı metin olarak açın veya translations/ altında bölün.");
        m_messageError = true;
        return;
    }
    std::unordered_set<std::string> existing;
    for (const auto& row : m_rows) existing.insert(row.front());
    std::string key = "KEY";
    for (int suffix = 2; existing.count(key); ++suffix) key = "KEY_" + std::to_string(suffix);
    m_rows.emplace_back(m_rows.front().size());
    m_rows.back().front() = key;
    m_filter[0] = '\0';
    m_scrollToNewKey = true;
    changed();
}

void TranslationTablePanel::draw(const std::string& language,
                                  const std::function<void(const std::string&)>& setLanguage) {
    m_focused = false;
    if (!m_open) return;
    const auto& pal = EditorTheme::pal();
    const std::string title = std::string(tr("Çeviri Tablosu — ")) + std::filesystem::u8path(m_path).filename().u8string() +
                              (m_dirty ? " ●" : "") + "###translation_table";
    const auto area = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(870.f, area.x - 40.f), std::min(565.f, area.y - 60.f)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(540.f, area.x), std::min(360.f, area.y)), area);
    if (m_focus) {
        ImGui::SetNextWindowFocus();
        ImGui::SetNextWindowCollapsed(false);
        m_focus = false;
    }
    bool keepOpen = true;
    const bool expanded = ImGui::Begin(title.c_str(), &keepOpen);
    if (!keepOpen) {
        if (m_dirty) { m_askClose = true; ImGui::SetWindowCollapsed(false); }
        else m_open = false;
    }
    if (!expanded) { ImGui::End(); return; }
    m_focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

    // ── Anahtarın oyuna nasıl bağlandığı pencerenin içinde anlatılır.
    ImGui::TextWrapped("%s", tr("Her satıra benzersiz bir anahtar yazın. Kaydedip Metin bileşeninin Yazı alanına bu anahtarı girin. Oyun dili seçimi projeye kaydedilir."));
    if (m_new) ImGui::TextColored(pal.accent2, "%s", tr("Yeni tablo. Kaydettiğinizde proje kökünde translations.csv oluşturulur."));
    ImGui::Spacing();
    ImGui::BeginDisabled(!m_dirty);
    if (ImGui::Button(tr("Kaydet"))) save();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(tr("+ Anahtar"))) addKey();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.f);
    const bool submitLanguage = ImGui::InputTextWithHint("##lang", tr("Örn. de"), m_language, sizeof(m_language),
                                                         ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button(tr("+ Dil")) || submitLanguage) addLanguage();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.f);
    ImGui::InputTextWithHint("##filter", tr("Anahtar veya çeviri ara"), m_filter, sizeof(m_filter));

    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", tr("Oyun dili"));
    ImGui::SameLine();
    const auto languages = Localization::languages();
    const auto active = Localization::language();
    std::string preview = language == "auto" ? std::string(tr("Otomatik")) + " (" + active + ")" : language;
    ImGui::BeginDisabled(m_dirty || !setLanguage || languages.empty());
    ImGui::SetNextItemWidth(145.f);
    if (EditorUI::BeginCombo("##table_preview", preview.c_str())) {
        if (ImGui::Selectable(tr("Otomatik"), language == "auto")) setLanguage("auto");
        for (const auto& code : languages)
            if (ImGui::Selectable(code.c_str(), language == code)) setLanguage(code);
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.f);
    if (!m_message.empty())
        ImGui::TextColored(m_messageError ? ImVec4(0.96f, 0.42f, 0.38f, 1.f) : pal.accent2, "%s", m_message.c_str());
    else if (m_dirty) ImGui::TextDisabled("%s", tr("Dilleri önizlemek için tabloyu kaydedin."));
    else ImGui::TextDisabled("%s", tr("Boş hücrelerde önce ana dil, sonra ilk dolu çeviri kullanılır."));
    ImGui::PopTextWrapPos();

    // ── Izgara ──────────────────────────────────────────────────────────
    const int columns = static_cast<int>(m_rows[0].size());
    const std::string needle = lower(m_filter);
    int removeRow = -1;
    const float footer = ImGui::GetFrameHeightWithSpacing() + 4.f;
    // İki dil ve satır işlemi dar bir pencerede de görünür. Yalnızca
    // çeviriler okunamayacak kadar daralırsa yatay kaydırmayı aç.
    const auto& style = ImGui::GetStyle();
    const float remaining = ImGui::GetContentRegionAvail().x - 175.f - 26.f - style.ScrollbarSize
        - (columns + 1) * (2.f * style.CellPadding.x + 1.f) - 2.f;
    const bool scrollX = remaining < (columns - 1) * 150.f;
    const auto flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoSavedSettings | (scrollX ? ImGuiTableFlags_ScrollX : 0);
    if (ImGui::BeginTable(scrollX ? "##table_wide" : "##table", columns + 1, flags,
                          ImVec2(0.f, -footer))) {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn(tr("Anahtar"), ImGuiTableColumnFlags_WidthFixed, 175.f);
        for (int c = 1; c < columns; ++c)
            ImGui::TableSetupColumn("", scrollX ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_WidthStretch,
                                    scrollX ? 200.f : 1.f);
        ImGui::TableSetupColumn("##del", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 26.f);
        // Başlık satırı da düzenlenir (dil kodları).
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        for (int c = 0; c < columns; ++c) {
            ImGui::TableSetColumnIndex(c);
            ImGui::PushID(c);
            if (c == 0) ImGui::TextDisabled("%s", tr("Anahtar"));
            else if (cellInput("##head", m_rows[0][static_cast<std::size_t>(c)])) changed();
            ImGui::PopID();
        }
        std::vector<std::size_t> matches;
        if (!needle.empty()) {
            for (std::size_t r = 1; r < m_rows.size(); ++r)
                if (std::any_of(m_rows[r].begin(), m_rows[r].end(), [&](const auto& cell) {
                    return lower(cell).find(needle) != std::string::npos;
                })) matches.push_back(r);
        }
        const auto visible = static_cast<int>(needle.empty() ? m_rows.size() - 1 : matches.size());
        ImGuiListClipper clipper;
        clipper.Begin(visible);
        if (m_scrollToNewKey && visible) clipper.IncludeItemByIndex(visible - 1);
        while (clipper.Step()) for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const std::size_t r = needle.empty() ? static_cast<std::size_t>(i + 1) : matches[static_cast<std::size_t>(i)];
            auto& row = m_rows[r];
            ImGui::TableNextRow();
            ImGui::PushID(static_cast<int>(r));
            for (int c = 0; c < columns; ++c) {
                if (!ImGui::TableSetColumnIndex(c)) continue;
                std::string& cell = row[static_cast<std::size_t>(c)];
                if (c > 0 && cell.empty())   // eksik çeviri
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg,
                                           ImGui::GetColorU32(ImVec4(0.96f, 0.42f, 0.38f, 0.16f)));
                ImGui::PushID(c);
                const bool newKey = m_scrollToNewKey && c == 0 && i == visible - 1;
                if (newKey) ImGui::SetKeyboardFocusHere();
                if (cellInput("##cell", cell)) changed();
                if (newKey) {
                    ImGui::SetScrollHereY(1.f);
                    m_scrollToNewKey = false;
                }
                ImGui::PopID();
            }
            ImGui::TableSetColumnIndex(columns);
            if (ImGui::SmallButton("×")) removeRow = static_cast<int>(r);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Bu anahtarı sil"));
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (removeRow > 0) {
        m_rows.erase(m_rows.begin() + removeRow);
        changed();
    }

    // ── Özet: her dilde eksik sayısı ────────────────────────────────────
    if (m_recount) {
        m_recount = false;
        std::vector<int> missing(m_rows.front().size());
        int keys = 0;
        for (std::size_t r = 1; r < m_rows.size(); ++r) {
            const auto& row = m_rows[r];
            const auto start = row.front().find_first_not_of(" \t\r\n");
            if (start == std::string::npos || row.front()[start] == '#') continue;
            ++keys;
            for (std::size_t c = 1; c < row.size(); ++c) if (row[c].empty()) ++missing[c];
        }
        m_summary = std::to_string(keys) + tr(" anahtar");
        for (std::size_t c = 1; c < missing.size(); ++c) {
            m_summary += "  ·  " + m_rows[0][c] + "  ";
            m_summary += missing[c] ? std::to_string(missing[c]) + tr(" eksik") : std::string(tr("tam"));
        }
    }
    if (m_messageError && m_dirty) {
        if (ImGui::Button(tr("CSV’yi kopyala")))
            ImGui::SetClipboardText(draftCsv().c_str());
        ImGui::SameLine();
    }
    ImGui::TextDisabled("%s", m_summary.c_str());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m_summary.c_str());

    if (m_askClose) {
        ImGui::OpenPopup(tr("Kaydedilmemiş çeviriler"));
        m_askClose = false;
    }
    if (ImGui::BeginPopupModal(tr("Kaydedilmemiş çeviriler"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("Tablodaki değişiklikler kaydedilsin mi?"));
        if (m_messageError) {
            ImGui::PushTextWrapPos(420.f);
            ImGui::TextUnformatted(m_message.c_str());
            ImGui::PopTextWrapPos();
            if (ImGui::Button(tr("CSV’yi kopyala")))
                ImGui::SetClipboardText(draftCsv().c_str());
        }
        if (ImGui::Button(tr("Kaydet ve kapat")) && save()) {
            m_open = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Kaydetmeden kapat"))) {
            m_open = false;
            m_dirty = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Vazgeç"))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}

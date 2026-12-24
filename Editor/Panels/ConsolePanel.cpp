#include "Editor/Panels/ConsolePanel.h"
#include "Editor/UI/EditorLang.h"
#include "Core/Utf8.h"
#include "Editor/UI/EditorWidgets.h"
#include "Editor/UI/EditorAnim.h"
#include "Editor/UI/EditorTheme.h"
#include <imgui.h>
#include <SDL2/SDL.h>
#include <algorithm>
#include <cstring>

// ════════════════════════════════════════════════════════════════════════════
void ConsolePanel::attach() {
    Log::setSink([this](Log::Level lvl, const std::string& msg) {
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pending.emplace_back(lvl, msg);
    });
    add(Log::Level::Info, tr("Konsol bağlı — motor logları burada görünür."));
}

void ConsolePanel::detach() { Log::setSink(nullptr); }

void ConsolePanel::drainPending() {
    std::vector<std::pair<Log::Level, std::string>> pending;
    {
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        pending.swap(m_pending);
    }
    for (auto& [lvl, msg] : pending) add(lvl, msg);
}

void ConsolePanel::clear() {
    m_items.clear();
    m_counts[0] = m_counts[1] = m_counts[2] = 0;
}

void ConsolePanel::add(Log::Level lvl, const std::string& msg) {
    m_counts[(int)lvl]++;
    if (!m_atBottom) ++m_unseen;
    // Art arda aynı satır (her karede tekrarlanan uyarı): sayaç artar, liste uzamaz.
    if (m_collapse && !m_items.empty() && m_items.back().lvl == lvl && m_items.back().msg == msg) {
        m_items.back().repeat++;
        m_items.back().timeMs = SDL_GetTicks();
        return;
    }
    m_items.push_back({ lvl, msg, SDL_GetTicks() });
    while (m_items.size() > MAX_ITEMS) {
        m_counts[(int)m_items.front().lvl] -= m_items.front().repeat;
        m_items.pop_front();
    }
}

namespace {

// Seviye renkleri: bilgi metnin kendisi, uyarı sıcak sarı, hata mercan.
ImVec4 levelColor(Log::Level lvl) {
    const auto& pal = EditorTheme::pal();
    switch (lvl) {
    case Log::Level::Warn:  return ImVec4(0.96f, 0.76f, 0.32f, 1.f);
    case Log::Level::Error: return ImVec4(0.95f, 0.43f, 0.38f, 1.f);
    default:                return EditorTheme::mix(pal.textDim, pal.text, 0.7f);
    }
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════
void ConsolePanel::draw(bool* open) {
    drainPending();
    if (open && !*open) return;
    const auto& pal = EditorTheme::pal();

    // ── Başlık: sayaçlar · ara · ⋯ ──────────────────────────────────────
    EditorUI::BeginPanel("Konsol", open, 0, [this](EditorUI::HeaderActions& a) {
        if (a.menu("##con_more", EditorUI::Icon::More, tr("Konsol seçenekleri"))) {
            if (ImGui::MenuItem(tr("Temizle"), nullptr, false, !m_items.empty())) clear();
            ImGui::Separator();
            ImGui::MenuItem(tr("Yeni satırları izle"), nullptr, &m_autoScroll);
            ImGui::MenuItem(tr("Tekrarları birleştir"), nullptr, &m_collapse);
            a.endMenu();
        }
        a.search("##con_search", m_filter, sizeof(m_filter), tr("Günlükte ara"));
        static const char* const kTips[3] = { "Bilgi satırları: göster/gizle", "Uyarılar: göster/gizle",
                                              "Hatalar: göster/gizle" };
        for (int i = 2; i >= 0; --i) {
            char id[16];
            std::snprintf(id, sizeof(id), "##lvl%d", i);
            if (a.counter(id, m_counts[i], EditorTheme::U32(levelColor(static_cast<Log::Level>(i))),
                          m_show[i], tr(kTips[i])))
                m_show[i] = !m_show[i];
        }
    });

    // ── Günlük ──────────────────────────────────────────────────────────
    ImGui::BeginChild("##conscroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    const bool filtering = m_filter[0] != '\0';
    const std::string needle = Utf8::searchKey(m_filter);
    auto visible = [&](const Entry& it) {
        if (!m_show[(int)it.lvl]) return false;
        if (!filtering) return true;
        return Utf8::searchKey(it.msg).find(needle) != std::string::npos;
    };

    int shown = 0;
    for (const auto& it : m_items) shown += visible(it) ? 1 : 0;
    if (shown == 0) {
        if (filtering) EditorUI::EmptyState(EditorUI::Icon::Search, tr("Eşleşen satır yok"), tr("Arama metnini değiştir ya da temizle."));
        else if (m_items.empty()) EditorUI::EmptyState(EditorUI::Icon::Terminal, tr("Konsol sessiz"),
                                             tr("Motorun ve oyunun mesajları burada akar."));
        else EditorUI::EmptyState(EditorUI::Icon::EyeOff, tr("Satırlar gizli"), tr("Başlıktaki sayaçlara tıklayıp göster."));
    }

    // Günlük kendi okunaklı, eşit genişlikli yüzüyle çizilir (varsayılan
    // JetBrains Mono): zaman sütunu hizalı kalır ve kod editöründe seçilen
    // yüz ya da punto konsolu etkilemez. Font yoksa arayüz fontuna düşer.
    ImFont* const logFont = EditorUI::ConsoleFont();
    ImGui::PushFont(logFont, 14.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.f));
    const ImVec4 timeCol = EditorTheme::mix(pal.bg2, pal.textDim, 0.75f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    const unsigned now = SDL_GetTicks();
    const float left = ImGui::GetCursorScreenPos().x;
    const float right = left + ImGui::GetContentRegionAvail().x;
    constexpr float kRowPad = 3.f;

    for (const auto& it : m_items) {
        if (!visible(it)) continue;
        const ImVec4 col = levelColor(it.lvl);
        const float y0 = ImGui::GetCursorScreenPos().y;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + kRowPad);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.f);
        // Sabit genişlikli dk:sn.salise; zaman soluk, mesaj seviye renginde.
        const unsigned int ms = it.timeMs;
        ImGui::TextColored(timeCol, "%02u:%02u.%02u", ms / 60000u, (ms / 1000u) % 60u, (ms / 10u) % 100u);
        ImGui::SameLine(0.f, 12.f);
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - (it.repeat > 1 ? 44.f : 8.f));
        ImGui::TextWrapped("%s", it.msg.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        const ImVec2 tmn = ImGui::GetItemRectMin(), tmx = ImGui::GetItemRectMax();
        // Derleyici hatası: tıklayınca kod editöründe o satır açılır.
        if (onLocation && ImGui::IsItemHovered() && onLocation(it.msg, false)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddLine(ImVec2(tmn.x, tmx.y), ImVec2(tmx.x, tmx.y), ImGui::GetColorU32(col), 1.0f);
            ImGui::SetTooltip(tr("Tıkla: dosyada bu satıra git"));
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) onLocation(it.msg, true);
        }
        ImGui::Dummy(ImVec2(0.f, kRowPad));
        const float y1 = ImGui::GetCursorScreenPos().y;

        // Zemin katmanı: hata/uyarı şeridi, yeni satırın sönen parıltısı.
        dl->ChannelsSetCurrent(0);
        if (it.lvl != Log::Level::Info) {
            dl->AddRectFilled(ImVec2(left, y0), ImVec2(right, y1),
                              EditorTheme::U32(EditorTheme::alpha(col, it.lvl == Log::Level::Error ? 0.07f : 0.04f)));
            dl->AddRectFilled(ImVec2(left, y0), ImVec2(left + EditorTheme::kBeam, y1), EditorTheme::U32(col));
        }
        const unsigned age = now - it.timeMs;
        if (age < 900u) {
            const float fade = 1.f - static_cast<float>(age) / 900.f;
            dl->AddRectFilled(ImVec2(left, y0), ImVec2(right, y1),
                              EditorTheme::U32(EditorTheme::alpha(pal.accent, 0.14f * fade * fade)));
        }
        dl->ChannelsSetCurrent(1);
        if (it.repeat > 1) {   // tekrar sayacı: satırın sağında
            char rep[16];
            std::snprintf(rep, sizeof(rep), "×%d", it.repeat);
            const ImVec2 ts = ImGui::CalcTextSize(rep);
            const ImVec2 pmn(right - ts.x - 18.f, y0 + kRowPad), pmx(right - 6.f, y0 + kRowPad + ts.y);
            dl->AddRectFilled(pmn, pmx, EditorTheme::U32(EditorTheme::alpha(col, 0.18f)), 2.f);
            dl->AddText(ImVec2(pmn.x + 6.f, pmn.y), EditorTheme::U32(col), rep);
        }
    }
    dl->ChannelsMerge();

    const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.f;
    if (m_jumpToBottom || (m_autoScroll && atBottom)) {
        ImGui::SetScrollHereY(1.0f);
        m_jumpToBottom = false;
        m_unseen = 0;
    }
    m_atBottom = atBottom || !m_autoScroll;
    if (m_atBottom) m_unseen = 0;

    ImGui::PopStyleVar();
    ImGui::PopFont();

    // Yukarıdayken gelen satırlar: altta tek tıkla en alta götüren etiket.
    const float pillT = EditorAnim::smoothstep(
        EditorAnim::toggle(ImGui::GetID("##newpill"), m_unseen > 0 && !atBottom, 14.f));
    if (pillT > 0.01f) {
        char text[48];
        std::snprintf(text, sizeof(text), tr("%d yeni satır"), std::max(1, m_unseen));
        const ImVec2 ts = ImGui::CalcTextSize(text);
        const ImVec2 wpos = ImGui::GetWindowPos(), wsize = ImGui::GetWindowSize();
        const ImVec2 size(ts.x + 40.f, 26.f);
        const ImVec2 pmn(wpos.x + (wsize.x - size.x) * 0.5f, wpos.y + wsize.y - size.y - 10.f + (1.f - pillT) * 12.f);
        ImGui::SetCursorScreenPos(pmn);
        if (ImGui::InvisibleButton("##newpill_btn", size)) m_jumpToBottom = true;
        const float hov = EditorAnim::itemHover();
        ImDrawList* fg = ImGui::GetWindowDrawList();
        const ImVec2 pmx(pmn.x + size.x, pmn.y + size.y);
        fg->AddRectFilled(pmn, pmx, EditorTheme::U32(EditorTheme::alpha(EditorTheme::mix(pal.bg2, pal.bg3, hov), pillT)),
                          EditorTheme::kRadius);
        fg->AddRectFilled(ImVec2(pmn.x, pmx.y - EditorTheme::kBeam), pmx,
                          EditorTheme::U32(EditorTheme::alpha(pal.light ? pal.accentLo : pal.accent, pillT)));
        EditorUI::DrawIcon(fg, EditorUI::Icon::ChevronDown, ImVec2(pmn.x + 16.f, pmn.y + size.y * 0.5f), 4.5f,
                           EditorTheme::U32(EditorTheme::alpha(pal.accent, pillT)), 1.6f);
        fg->AddText(ImVec2(pmn.x + 28.f, pmn.y + (size.y - ts.y) * 0.5f),
                    EditorTheme::U32(EditorTheme::alpha(pal.text, pillT)), text);
    }

    ImGui::EndChild();
    ImGui::End();
}

#include "Editor/Panels/SettingsWindow.h"
#include "Editor/UI/EditorLang.h"
#include "Core/Utf8.h"
#include "Editor/App/EditorActions.h"
#include "Editor/UI/EditorAnim.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorWidgets.h"
#include "Platform/Input.h"
#include "Core/Localization.h"
#include "RHI/GraphicsDevice.h"
#include "RHI/RenderCaps.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;
using EditorUI::Icon;
using EditorUI::Property;
using RHI::RenderFeature;

namespace {

// Bağlantının adı: motor (InputMap::describe) Türkçe ad verir, editör kendi
// diline çevirir. Eksenlerde yön işareti (+/-) çeviriden ayrı tutulur.
std::string bindingLabel(const InputMap::Binding& binding) {
    const std::string text = InputMap::describe(binding);
    if (binding.kind == InputMap::Binding::Kind::PadAxis && text.size() > 2)
        return tr(text.substr(0, text.size() - 2)) + text.substr(text.size() - 2);
    return tr(text);
}

constexpr float kNavWidth = 232.f;
constexpr float kFooterHeight = 56.f;

std::string languageName(const std::string& code) {
    if (code == "auto") return tr("Otomatik (oyuncunun sistem dili)");
    if (code == "tr") return "Türkçe";
    if (code == "en") return "English";
    if (code == "de") return "Deutsch";
    if (code == "fr") return "Français";
    if (code == "es") return "Español";
    std::string upper = code;
    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return upper;
}

bool inputString(const char* id, std::string& value, const char* hint = nullptr) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s", value.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool changed = hint ? ImGui::InputTextWithHint(id, hint, buf, sizeof(buf))
                              : ImGui::InputText(id, buf, sizeof(buf));
    if (changed) value = buf;
    return changed;
}

// Kart: sayfa zemininden bir kat yüksek, kenarlıklı yüzey (derinlik 2).
// Kart her zaman doldurulur ve endCard ile kapanır. BeginChild kart sayfanın
// kaydırma alanı dışındayken false döner; eskiden içerik ve endCard atlanıyor,
// EndChild eksik kalıyordu (küçük pencerede Görüntü sayfası ImGui doğrulamasıyla
// çöküyordu). Görünmeyen kartın öğelerini ImGui kendisi atlar.
bool beginCard(const char* id, const char* title, const char* hint = nullptr) {
    const auto& pal = EditorTheme::pal();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, EditorTheme::kRadiusLg);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.f, 16.f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.light ? pal.bg2 : pal.bg1);
    ImGui::PushStyleColor(ImGuiCol_Border, EditorTheme::mix(pal.bg3, pal.text, 0.08f));
    ImGui::BeginChild(id, ImVec2(-FLT_MIN, 0.f),
                      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    if (title) {
        ImGui::PushFont(EditorUI::StrongFont(), 15.f);
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
        if (hint) {
            ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextUnformatted(hint);
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        ImGui::Dummy(ImVec2(0.f, 6.f));
    }
    return true;
}

void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    ImGui::Dummy(ImVec2(0.f, 10.f));
}

bool accentButton(const char* label, ImVec2 size, bool enabled = true) {
    const auto& pal = EditorTheme::pal();
    if (!enabled) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accentHi);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accentLo);
    ImGui::PushStyleColor(ImGuiCol_Text, EditorTheme::onAccent());
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    if (!enabled) ImGui::EndDisabled();
    return clicked;
}

const char* bindingKindLabel(InputMap::Binding::Kind kind) {
    switch (kind) {
    case InputMap::Binding::Kind::Key:         return tr("Klavye");
    case InputMap::Binding::Kind::MouseButton: return tr("Fare");
    case InputMap::Binding::Kind::PadButton:   return tr("Oyun kolu");
    case InputMap::Binding::Kind::PadAxis:     return tr("Çubuk / tetik");
    }
    return "";
}

ImVec4 bindingColor(InputMap::Binding::Kind kind) {
    const auto& pal = EditorTheme::pal();
    switch (kind) {
    case InputMap::Binding::Kind::Key:         return pal.accent;
    case InputMap::Binding::Kind::MouseButton: return pal.accent2;
    case InputMap::Binding::Kind::PadButton:
    case InputMap::Binding::Kind::PadAxis:     return ImVec4(0.66f, 0.55f, 0.98f, 1.f);
    }
    return pal.accent;
}

bool validActionName(const std::string& name) {
    if (name.empty() || name.size() > 48) return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-' || c == '.';
    });
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════
void SettingsWindow::open(const std::string& projectRoot, Page page) {
    m_root = projectRoot;
    m_hasProject = !projectRoot.empty() && ProjectSettings::isProject(projectRoot);
    const bool editorPage = page == Page::EditorRendering || page == Page::Shortcuts;
    m_page = m_hasProject || editorPage ? page : Page::EditorRendering;
    m_platform = RHI::hostPlatform();   // Grafik sayfası bu bilgisayarın platformuyla açılır
    m_requestOpen = true;
    m_message.clear();
    m_captureAction = -1;
    loadProject();
}

void SettingsWindow::loadProject() {
    m_info = ProjectInfo{};
    if (m_hasProject) ProjectSettings::load(m_root, m_info);
    m_actions = currentActions();
    m_dirty = false;
    // Ses sayfası efektli ilk yolla açılır (yoksa Efekt yolu).
    m_audioBus = static_cast<int>(AudioBus::SFX);
    for (int i = 0; i < kAudioBusCount; ++i)
        if (m_info.audio[static_cast<std::size_t>(i)].lowPassHz > 0.f || m_info.audio[static_cast<std::size_t>(i)].echoAmount > 0.f) {
            m_audioBus = i;
            break;
        }
}

SettingsWindow::ActionList SettingsWindow::currentActions() {
    ActionList list;
    for (const std::string& name : InputMap::actionNames()) {
        const auto* bindings = InputMap::bindingsOf(name);
        list.emplace_back(name, bindings ? *bindings : std::vector<InputMap::Binding>{});
    }
    std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return list;
}

void SettingsWindow::applyActions(const ActionList& actions) {
    InputMap::clearAll();
    for (const auto& [name, bindings] : actions) {
        InputMap::addAction(name);
        for (const InputMap::Binding& b : bindings) {
            switch (b.kind) {
            case InputMap::Binding::Kind::Key:         InputMap::bindKey(name, static_cast<SDL_Keycode>(b.code)); break;
            case InputMap::Binding::Kind::MouseButton: InputMap::bindMouseButton(name, b.code); break;
            case InputMap::Binding::Kind::PadButton:   InputMap::bindPadButton(name, b.code); break;
            case InputMap::Binding::Kind::PadAxis:
                InputMap::bindPadAxis(name, b.code, b.axisDirection, b.deadZone);
                break;
            }
        }
    }
}

bool SettingsWindow::saveProject() {
    if (!m_hasProject) return false;
    if (m_info.formatVersion == 0) m_info.formatVersion = ProjectSettings::kFormatVersion;
    std::string error;
    if (!ProjectSettings::save(m_root, m_info, &error)) {
        m_message = tr("project.json yazılamadı: ") + error;
        m_messageError = true;
        return false;
    }
    applyActions(m_actions);
    const std::string inputPath = (fs::u8path(m_root) / "input.json").u8string();
    if (!InputMap::save(inputPath)) {
        m_message = tr("input.json yazılamadı.");
        m_messageError = true;
        return false;
    }
    if (onProjectSaved) onProjectSaved(m_info);
    m_dirty = false;
    m_message = tr("Proje ayarları kaydedildi.");
    m_messageError = false;
    return true;
}

// ════════════════════════════════════════════════════════════════════════════
void SettingsWindow::draw() {
    static const char* kPopup = "Ayarlar##settings_window";
    if (m_requestOpen) {
        ImGui::OpenPopup(kPopup);
        m_requestOpen = false;
        m_open = true;
    }
    if (!m_open) return;

    const auto& pal = EditorTheme::pal();
    const ImVec2 viewport = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(1000.f, viewport.x - 80.f), std::min(680.f, viewport.y - 80.f)),
                             ImGuiCond_Appearing);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, EditorTheme::kRadiusLg);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, pal.bg1);
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.f, 0.f, 0.f, 0.55f));
    const bool visible = ImGui::BeginPopupModal(kPopup, nullptr,
                                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings |
                                                    ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    if (!visible) {
        m_open = false;
        return;
    }

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    drawNavigation();
    ImGui::SameLine(0.f, 0.f);
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28.f, 22.f));
    ImGui::BeginChild("##settings_page", ImVec2(avail.x - kNavWidth, avail.y - kFooterHeight),
                      ImGuiChildFlags_AlwaysUseWindowPadding);
    drawPage();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    drawFooter();
    ImGui::EndGroup();

    // Tuş beklenirken pencere kapanır ya da sayfa değişirse kısayollar kilitli kalmasın.
    if (!m_captureShortcut.empty() && (!m_open || m_page != Page::Shortcuts)) stopShortcutCapture();
    if (!m_open) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void SettingsWindow::drawNavigation() {
    const auto& pal = EditorTheme::pal();
    struct Item { Page page; Icon icon; const char* title; const char* sub; bool project; };
    static const Item kItems[] = {
        { Page::General,         Icon::Gear,     "Genel",            "Ad, sürüm, başlangıç",  true },
        { Page::Display,         Icon::Monitor,  "Görüntü",          "Pencere ve ölçekleme",  true },
        { Page::Graphics,        Icon::Gpu,      "Grafik",           "API ve özellikler",     true },
        { Page::Input,           Icon::Keyboard, "Girdi",            "Eylemler ve tuşlar",    true },
        { Page::Physics,         Icon::Layers,   "Fizik katmanları", "Çarpışma katmanları",   true },
        { Page::Audio,           Icon::Sound,    "Ses",              "Veri yolları, efektler", true },
        { Page::EditorRendering, Icon::Chip,     "Çizim",            "Editörün API'si",       false },
        { Page::Shortcuts,       Icon::Keyboard, "Kısayollar",       "Editörün tuşları",      false },
    };

    // Kenar çubuğu: pencerenin en derin katmanı (bg0), sağında ince ayraç.
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.bg0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.f, 20.f));
    ImGui::BeginChild("##settings_nav", ImVec2(kNavWidth, 0.f), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wpos = ImGui::GetWindowPos();
    const ImVec2 wsize = ImGui::GetWindowSize();
    dl->AddLine(ImVec2(wpos.x + wsize.x - 0.5f, wpos.y), ImVec2(wpos.x + wsize.x - 0.5f, wpos.y + wsize.y),
                EditorTheme::U32(pal.border));

    ImGui::PushFont(EditorUI::StrongFont(), 19.f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 6.f);
    ImGui::TextUnformatted(tr("Ayarlar"));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.f, 10.f));

    auto section = [&](const char* text) {
        ImGui::Dummy(ImVec2(0.f, 6.f));
        const ImVec2 at = ImGui::GetCursorScreenPos();
        EditorUI::Caption(ImGui::GetWindowDrawList(), ImVec2(at.x + 8.f, at.y), text, EditorTheme::U32(pal.textDim));
        ImGui::Dummy(ImVec2(0.f, 18.f));
    };

    section("Proje");
    for (const Item& item : kItems) {
        if (!item.project && item.page == Page::EditorRendering) section(tr("EDİTÖR"));
        const bool enabled = !item.project || m_hasProject;
        const bool selected = m_page == item.page;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 size(ImGui::GetContentRegionAvail().x, 50.f);
        ImGui::PushID(item.title);
        if (!enabled) ImGui::BeginDisabled();
        const bool clicked = ImGui::InvisibleButton("##nav", size);
        const bool hovered = ImGui::IsItemHovered();
        if (!enabled) ImGui::EndDisabled();
        ImGui::PopID();
        if (clicked && enabled) m_page = item.page;

        const ImVec2 max(pos.x + size.x, pos.y + size.y);
        // Seçili sayfa: nötr yıkama + solda huzme (hiyerarşiyle aynı dil).
        if (selected) {
            dl->AddRectFilled(pos, max, EditorTheme::U32(EditorTheme::alpha(pal.text, pal.light ? 0.10f : 0.08f)), 2.f);
            dl->AddRectFilled(pos, ImVec2(pos.x + EditorTheme::kBeam, max.y),
                              EditorTheme::U32(pal.light ? pal.accentLo : pal.accent));
        } else if (hovered && enabled) {
            dl->AddRectFilled(pos, max, EditorTheme::U32(EditorTheme::alpha(pal.text, 0.045f)), 2.f);
        }
        const float alpha = enabled ? 1.f : 0.4f;
        const ImVec4 iconCol = selected ? (pal.light ? pal.accentLo : pal.accent) : pal.textDim;
        EditorUI::DrawIcon(dl, item.icon, ImVec2(pos.x + 26.f, pos.y + size.y * 0.5f), 7.f,
                           EditorTheme::U32(EditorTheme::alpha(iconCol, alpha)), 1.5f);
        dl->AddText(ImVec2(pos.x + 50.f, pos.y + 8.f),
                    EditorTheme::U32(EditorTheme::alpha(selected ? pal.text : EditorTheme::mix(pal.text, pal.textDim, 0.2f), alpha)),
                    tr(item.title));
        ImGui::PushFont(nullptr, 12.f);
        dl->AddText(ImVec2(pos.x + 50.f, pos.y + 28.f),
                    EditorTheme::U32(EditorTheme::alpha(pal.textDim, alpha)), tr(item.sub));
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.f, 2.f));
    }
    if (!m_hasProject) {
        ImGui::Dummy(ImVec2(0.f, 10.f));
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(pal.textDim, tr("Proje ayarları için önce bir proje açın."));
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void SettingsWindow::drawPage() {
    const auto& pal = EditorTheme::pal();
    struct Head { Icon icon; const char* title; const char* desc; };
    Head head{};
    switch (m_page) {
    case Page::General:
        head = { Icon::Gear, tr("Genel"), tr("Oyunun adı, sürümü ve hangi sahneyle başlayacağı.") };
        break;
    case Page::Display:
        head = { Icon::Monitor, tr("Görüntü"), tr("Oyun penceresinin boyutu ve pencereye nasıl oturduğu.") };
        break;
    case Page::Graphics:
        head = { Icon::Gpu, tr("Grafik"), tr("Oyunun her platformda hangi grafik API'siyle çizileceği. "
                                                "Seçim platform başına project.json'a yazılır.") };
        break;
    case Page::Input:
        head = { Icon::Keyboard, tr("Girdi"), tr("Oyun kodu tuşlara değil eylemlere bakar: tuşu buradan değiştirmek kodu değiştirmez.") };
        break;
    case Page::Physics:
        head = { Icon::Layers, tr("Fizik katmanları"), tr("Çarpıştırıcıların hangi katmanda olduğu ve hangileriyle çarpıştığı.") };
        break;
    case Page::Audio:
        head = { Icon::Sound, tr("Ses"), tr("Seslerin aktığı veri yolları, yolların ses düzeyi ve efektleri.") };
        break;
    case Page::EditorRendering:
        head = { Icon::Chip, tr("Çizim"), tr("Editörün kendi grafik API'si ve bu bilgisayarın ekran kartı. Oyunun ayarı Proje › Grafik sayfasındadır.") };
        break;
    case Page::Shortcuts:
        head = { Icon::Keyboard, tr("Kısayollar"), tr("Editör eylemlerinin tuşları. Menüler, komut paleti ve Hakkında'daki tablo da bunları gösterir.") };
        break;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(p, ImVec2(p.x + 40.f, p.y + 40.f), EditorTheme::U32(pal.light ? pal.bg2 : pal.bg1), EditorTheme::kRadius);
    EditorUI::DrawIcon(dl, head.icon, ImVec2(p.x + 20.f, p.y + 20.f), 9.f, EditorTheme::U32(pal.accent), 1.8f);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 54.f, p.y - 1.f));
    ImGui::BeginGroup();
    ImGui::PushFont(EditorUI::StrongFont(), 21.f);
    ImGui::TextUnformatted(head.title);
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted(head.desc);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0.f, 14.f));

    switch (m_page) {
    case Page::General:         drawGeneral(); break;
    case Page::Display:         drawDisplay(); break;
    case Page::Graphics:        drawGraphics(); break;
    case Page::Input:           drawInput(); break;
    case Page::Physics:         drawPhysics(); break;
    case Page::Audio:           drawAudio(); break;
    case Page::EditorRendering: drawEditorRendering(); break;
    case Page::Shortcuts:       drawShortcuts(); break;
    }
}

void SettingsWindow::drawFooter() {
    const auto& pal = EditorTheme::pal();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    dl->AddLine(p, ImVec2(p.x + width, p.y), EditorTheme::U32(pal.border));
    const float buttonH = 32.f;
    const float y = (kFooterHeight - buttonH) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(p.x + 24.f, p.y + y + (buttonH - ImGui::GetTextLineHeight()) * 0.5f));
    const bool projectPage = m_page != Page::EditorRendering && m_page != Page::Shortcuts;
    if (projectPage && m_dirty) {
        const ImVec2 dot = ImGui::GetCursorScreenPos();
        dl->AddCircleFilled(ImVec2(dot.x + 4.f, dot.y + ImGui::GetTextLineHeight() * 0.5f), 4.f,
                            EditorTheme::U32(pal.accent2));
        ImGui::SetCursorScreenPos(ImVec2(dot.x + 14.f, dot.y));
        ImGui::TextColored(pal.text, tr("Kaydedilmemiş değişiklikler"));
    } else if (!m_message.empty()) {
        ImGui::TextColored(m_messageError ? ImVec4(0.95f, 0.42f, 0.38f, 1.f) : pal.textDim, "%s",
                           m_message.c_str());
    } else {
        ImGui::TextColored(pal.textDim, "%s", projectPage ? tr("Değişiklikler Kaydet'e basınca project.json'a yazılır.")
                                                          : tr("Editör ayarları hemen kaydedilir."));
    }

    const float bw = 120.f;
    const bool dirty = m_dirty && m_hasProject;
    float x = p.x + width - 24.f - bw;
    ImGui::SetCursorScreenPos(ImVec2(x, p.y + y));
    if (dirty) {
        if (accentButton(tr("Kaydet"), ImVec2(bw, buttonH))) saveProject();
        x -= bw + 8.f;
        ImGui::SetCursorScreenPos(ImVec2(x, p.y + y));
        if (ImGui::Button(tr("Vazgeç"), ImVec2(bw, buttonH))) {
            loadProject();
            m_message = tr("Değişiklikler geri alındı.");
            m_messageError = false;
        }
        x -= bw + 8.f;
        ImGui::SetCursorScreenPos(ImVec2(x, p.y + y));
        if (ImGui::Button(tr("Kaydet ve kapat"), ImVec2(bw, buttonH)) && saveProject()) m_open = false;
    } else {
        if (accentButton(tr("Kapat"), ImVec2(bw, buttonH))) m_open = false;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape) && m_captureAction < 0 && m_captureShortcut.empty() &&
            m_captureShortcutEnd != ImGui::GetFrameCount())
            m_open = false;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(width, kFooterHeight));
}

// ── Genel ───────────────────────────────────────────────────────────────────
void SettingsWindow::drawGeneral() {
    if (beginCard("##gen_identity", tr("Kimlik"), tr("Dışa aktarılan oyunun adı ve sürümü."))) {
        if (EditorUI::BeginProperties("##gen_props")) {
            Property(tr("Proje adı"), tr("Proje Yöneticisi'nde ve editörün başlığında görünür."));
            m_dirty |= inputString("##name", m_info.name);
            Property(tr("Oyun başlığı"), tr("Oyun penceresinin başlığı. Boşsa proje adı kullanılır."));
            m_dirty |= inputString("##title", m_info.game.title, m_info.name.c_str());
            Property(tr("Sürüm"), tr("Oyununuzun sürümü (ör. 1.2.0)."));
            m_dirty |= inputString("##version", m_info.game.version, "1.0.0");
            Property(tr("Paket kimliği"), tr("macOS'ta uygulamayı tanıtır (com.şirket.oyun). Boşsa proje adından türetilir."));
            const std::string fallback = "com.crowengine." + ProjectSettings::slug(m_info.name);
            m_dirty |= inputString("##bundle", m_info.game.bundleId, fallback.c_str());
            Property(tr("Simge"), tr("Kare bir PNG (en az 256×256). Boşsa motorun simgesi kullanılır."));
            m_dirty |= EditorUI::AssetField("##icon", m_info.game.icon, EditorUI::AssetKind::Image,
                                            tr("Motorun simgesi"));
            EditorUI::EndProperties();
        }
        endCard();
    }

    if (beginCard("##gen_start", tr("Başlangıç"), tr("Oyun açıldığında ilk görünen sahne ve oyunun dili."))) {
        if (EditorUI::BeginProperties("##start_props")) {
            Property(tr("Başlangıç sahnesi"), tr("Dışa aktarılan oyun ve Oynat bu sahneyle başlar."));
            const std::vector<std::string> scenes = sceneList ? sceneList() : std::vector<std::string>{};
            if (EditorUI::BeginCombo("##start", m_info.startScene.empty() ? tr("İlk bulunan sahne")
                                                                           : m_info.startScene.c_str())) {
                if (ImGui::Selectable(tr("İlk bulunan sahne"), m_info.startScene.empty())) {
                    m_info.startScene.clear();
                    m_dirty = true;
                }
                for (const std::string& scene : scenes)
                    if (ImGui::Selectable(scene.c_str(), scene == m_info.startScene)) {
                        m_info.startScene = scene;
                        m_dirty = true;
                    }
                ImGui::EndCombo();
            }
            Property(tr("Oyun dili"), tr("translations.csv içindeki dillerden biri. Otomatik: oyuncunun sistem dili."));
            const std::string current = m_info.game.language.empty() ? "auto" : m_info.game.language;
            if (EditorUI::BeginCombo("##lang", languageName(current).c_str())) {
                std::vector<std::string> codes{ "auto" };
                for (const std::string& code : Localization::languages()) codes.push_back(code);
                for (const std::string& code : codes)
                    if (ImGui::Selectable(languageName(code).c_str(), code == current)) {
                        m_info.game.language = code;
                        m_dirty = true;
                    }
                ImGui::EndCombo();
            }
            EditorUI::EndProperties();
        }
        endCard();
    }
}

// ── Görüntü ─────────────────────────────────────────────────────────────────
void SettingsWindow::drawDisplay() {
    if (beginCard("##disp_window", tr("Oyun penceresi"),
                  tr("Taban çözünürlük: arayüz (UI) bu boyuta göre tasarlanır, oyun penceresi bu boyutta açılır. "
                  "Pencere farklı boyuttayken ne olacağı aşağıdaki Ekran ölçekleme kartında."))) {
        if (EditorUI::BeginProperties("##disp_props")) {
            Property(tr("Hazır boyutlar"));
            static const char* const kLabels[] = { "640×360", "1280×720", "1920×1080", "800×600" };
            static const int kSizes[][2] = { { 640, 360 }, { 1280, 720 }, { 1920, 1080 }, { 800, 600 } };
            int selected = -1;
            for (int i = 0; i < 4; ++i)
                if (m_info.game.width == kSizes[i][0] && m_info.game.height == kSizes[i][1]) selected = i;
            if (const int picked = EditorUI::Segmented("##sizes", kLabels, 4, selected); picked >= 0) {
                m_info.game.width = kSizes[picked][0];
                m_info.game.height = kSizes[picked][1];
                m_dirty = true;
            }
            Property(tr("Genişlik"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            m_dirty |= ImGui::DragInt("##w", &m_info.game.width, 4.f, kMinGameSize, 7680, tr("%d px"));
            Property(tr("Yükseklik"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            m_dirty |= ImGui::DragInt("##h", &m_info.game.height, 4.f, kMinGameSize, 4320, tr("%d px"));
            Property(tr("Tam ekran"), tr("Oyun ekranın tamamını kaplayarak açılır (masaüstü çözünürlüğü)."));
            m_dirty |= ImGui::Checkbox("##full", &m_info.game.fullscreen);
            EditorUI::EndProperties();
        }
        endCard();
    }
    drawScreenScaling();
}

// Ekran ölçekleme (C1.6): taban çözünürlük pencereye nasıl oturur.
void SettingsWindow::drawScreenScaling() {
    const auto& pal = EditorTheme::pal();
    if (!beginCard("##disp_scaling", tr("Ekran ölçekleme"),
                   tr("Pencere taban çözünürlükten (yukarıdaki genişlik × yükseklik) farklıyken oyun nasıl "
                   "görünsün. Kapalı: pencere büyüyünce dünyanın daha çoğu görünür. Tuval: her şey pencereye "
                   "ölçeklenir, keskin çizilir. Görüntü alanı: oyun taban çözünürlükte çizilip büyütülür "
                   "(pixel-art: pikseller kare kalır)."))) {
        endCard();
        return;
    }
    GameSettings& g = m_info.game;
    static const char* const kModes[] = { "Kapalı", "Tuval", "Görüntü alanı" };
    const int mode = static_cast<int>(g.stretch);
    if (const int picked = EditorUI::Segmented("##stretch", kModes, 3, mode); picked >= 0 && picked != mode) {
        g.stretch = static_cast<StretchMode>(picked);
        m_dirty = true;
    }
    if (g.stretch != StretchMode::Disabled) {
        ImGui::Dummy(ImVec2(0.f, 6.f));
        if (EditorUI::BeginProperties("##scale_props")) {
            Property(tr("En-boy oranı"), tr("Koru: oran korunur, artan yer siyah bant olur.\n"
                                     "Genişlet: kısa kenar tabana oturur, uzun kenarda daha çok dünya görünür.\n"
                                     "Ger: pencereye gerilir (oran bozulabilir)."));
            static const char* const kAspects[] = { "Koru", "Genişlet", "Ger" };
            const int aspect = static_cast<int>(g.aspect);
            if (const int picked = EditorUI::Segmented("##aspect", kAspects, 3, aspect); picked >= 0 && picked != aspect) {
                g.aspect = static_cast<StretchAspect>(picked);
                m_dirty = true;
            }
            Property(tr("Tam sayı ölçek"), tr("Yalnız 2×, 3×... büyütür: her oyun pikseli eşit boyda kalır\n"
                                       "(kenarda biraz daha geniş bant kalabilir)."));
            m_dirty |= ImGui::Checkbox("##intscale", &g.integerScale);
            Property(tr("Piksele oturt"), tr("Kamera konumu ekran pikseline yuvarlanır: yavaş kayan pixel-art\n"
                                      "sahnede titreşme olmaz."));
            m_dirty |= ImGui::Checkbox("##pixsnap", &g.pixelSnap);
            Property(tr("Açılış penceresi"), tr("Oyun penceresinin açılış boyutu. 0 = taban çözünürlük.\n"
                                         "Küçük bir pixel-art tabanını (ör. 320×180) büyük pencerede açmak için."));
            int win[2] = { g.windowWidth, g.windowHeight };
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::DragInt2("##winsize", win, 4.f, 0, 7680, tr("%d px"))) {
                g.windowWidth = win[0] > 0 ? std::max(win[0], kMinGameSize) : 0;
                g.windowHeight = win[1] > 0 ? std::max(win[1], kMinGameSize) : 0;
                m_dirty = true;
            }
            EditorUI::EndProperties();
        }
    }

    // Önizleme: 16:10 bir pencerede oyunun kapladığı alan ve görünen dünya.
    ImGui::Dummy(ImVec2(0.f, 8.f));
    const float boxW = 220.f, boxH = 137.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ScreenLayout L = ScreenFit::fit(g.screenScaling(), 1440.f, 900.f, 1.f);
    const float k = boxW / 1440.f;
    dl->AddRectFilled(p, ImVec2(p.x + boxW, p.y + boxH), IM_COL32(0, 0, 0, 255), EditorTheme::kRadius);
    const ImVec2 a(p.x + L.x * k, p.y + L.y * k), b(p.x + (L.x + L.w) * k, p.y + (L.y + L.h) * k);
    dl->AddRectFilled(a, b, EditorTheme::U32(EditorTheme::alpha(pal.accent, 0.35f)), 3.f);
    dl->AddRect(a, b, EditorTheme::U32(pal.accent), 3.f, 0, 1.5f);
    ImGui::Dummy(ImVec2(boxW, boxH));
    ImGui::SameLine(0.f, 14.f);
    ImGui::BeginGroup();
    ImGui::TextColored(pal.textDim, tr("1440 × 900 pencerede:"));
    ImGui::Text(tr("Görünen dünya: %.0f × %.0f"), L.viewW, L.viewH);
    if (g.stretch == StretchMode::Viewport)
        ImGui::Text(tr("Çizim: %d × %d, %.2f× büyütülür"), L.targetW, L.targetH, L.w / std::max(1.f, L.viewW));
    else if (g.stretch == StretchMode::Canvas)
        ImGui::Text(tr("Ölçek: %.2f×"), L.w / std::max(1.f, L.viewW));
    else
        ImGui::TextUnformatted(tr("Ölçek yok (1 dünya birimi = 1 nokta)"));
    ImGui::EndGroup();
    endCard();
}

// ── Grafik ──────────────────────────────────────────────────────────────────
//  Platform sekmeleri (macOS · Windows), seçilen platformda oyunun API'si ve
//  API'lerin farklı olduğu çizim yolları. Tablo RHI/RenderCaps.h'den gelir;
//  testler tablonun çalışan cihazla çelişmediğini denetler.
namespace {

const char* autoDescription(RenderPlatform platform) {
    return platform == RenderPlatform::MacOS ? tr("Metal ile açılır; açılamazsa OpenGL denenir.")
                                             : tr("Vulkan ile açılır; sürücü yoksa OpenGL denenir.");
}

const char* apiDescription(RenderPlatform platform, RenderBackend backend) {
    const bool mac = platform == RenderPlatform::MacOS;
    switch (backend) {
    case RenderBackend::Metal:
        return tr("Apple'ın yerel API'si. Motorun bütün hızlandırmaları açık.");
    case RenderBackend::OpenGL:
        return mac ? tr("Apple 4.1 sürümünde dondurdu. Uyumluluk ve karşılaştırma için.")
                   : tr("En geniş uyumluluk: eski ekran kartları ve sanal makineler. Hızlandırmaların çoğu yok.");
    case RenderBackend::Vulkan:
        return mac ? tr("MoltenVK katmanıyla Metal üzerinde çalışır. Taşınabilirlik denemeleri için.")
                   : tr("Modern, düşük işlemci yükü. Motorun bütün hızlandırmaları açık; güncel sürücü ister.");
    }
    return "";
}

const char* packageNote(RenderPlatform platform) {
    switch (platform) {
    case RenderPlatform::MacOS:
        return tr("Mac paketi (.app) Metal ve OpenGL içerir; Vulkan yalnız Vulkan'lı derlemelerde vardır.");
    case RenderPlatform::Windows:
        return tr("Windows paketi (.exe) Vulkan ve OpenGL içerir.");
    }
    return "";
}

const char* featureLabel(RenderFeature feature) {
    switch (feature) {
    case RenderFeature::TexturesPerDraw: return tr("Çizim başına doku");
    case RenderFeature::DirectSprites:   return tr("Doğrudan sprite akışı");
    case RenderFeature::TiledLights:     return tr("Bölgesel ışık listesi");
    case RenderFeature::GpuCulling:      return tr("GPU'da ayıklama");
    case RenderFeature::FrameQueue:      return tr("Kare kuyruğu");
    case RenderFeature::PipelineCache:   return tr("Shader önbelleği");
    case RenderFeature::COUNT: break;
    }
    return "";
}

const char* featureTip(RenderFeature feature) {
    switch (feature) {
    case RenderFeature::TexturesPerDraw:
        return tr("Tek çizim çağrısının okuyabildiği doku sayısı. Sahnede daha çok farklı doku varsa çizim "
                  "bölünür; çok dokulu sahnelerde fark büyüktür.");
    case RenderFeature::DirectSprites:
        return tr("Çok sprite'lı gruplarda konum ve görünüm GPU'daki kalıcı akışlardan okunur; çizim sırası "
                  "sprite başına küçük bir indeksle gönderilir. İşlemci sprite'ları her karede yeniden "
                  "paketlemez; hareketli sahneler belirgin hızlanır. CROWENGINE_GPU_ORDER=0 kapatır.");
    case RenderFeature::TiledLights:
        return tr("8 ve daha çok ışıkta dünya hücrelere bölünür; her piksel yalnız kendi hücresine değen "
                  "ışıkları hesaplar.");
    case RenderFeature::GpuCulling:
        return tr("Görünmeyen sprite'lar compute shader ile elenir. Ölçülen 2D sahnelerde ek maliyeti kazancından "
                  "fazla olduğu için kapalıdır; CROWENGINE_GPU_CULLING=1 açar. Ekran dışı sprite'lar her API'de "
                  "işlemcide elenir.");
    case RenderFeature::FrameQueue:
        return tr("İşlemcinin GPU'yu beklemeden önden hazırladığı kare sayısı. OpenGL'de sürücü belirler.");
    case RenderFeature::PipelineCache:
        return tr("Derlenen shader'lar ve pipeline'lar diske yazılır; sonraki açılışlar daha hızlı başlar. "
                  "OpenGL'de sürücü yönetir.");
    case RenderFeature::COUNT: break;
    }
    return "";
}

const char* presentationLabel(const std::string& mode) {
    if (mode == "display-synchronized" || mode == "fifo") return tr("Ekranla eşzamanlı (VSync)");
    if (mode == "mailbox") return tr("En yeni kare, yırtılmasız (mailbox)");
    if (mode == "immediate") return tr("Beklemeden (VSync kapalı)");
    return mode.c_str();
}

void wrappedTooltip(const char* text) {
    if (!ImGui::BeginTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// Platform sekmeleri: panel başlığındaki sekmelerle aynı dil — Medium yazı,
// seçilinin altında kayan huzme, satır boyunca ince çizgi; sağda soluk not.
RenderPlatform platformTabs(const std::vector<RenderPlatform>& platforms, RenderPlatform current,
                            const std::string& note) {
    const auto& pal = EditorTheme::pal();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = EditorUI::StrongFont();
    const float size = ImGui::GetFontSize() + 1.f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float h = 34.f;
    RenderPlatform picked = current;
    float x = origin.x + 2.f, activeX = 0.f, activeW = 0.f;
    for (RenderPlatform platform : platforms) {
        const char* label = RHI::platformName(platform);
        const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.f, label);
        ImGui::PushID(static_cast<int>(platform));
        ImGui::SetCursorScreenPos(ImVec2(x - 6.f, origin.y));
        if (ImGui::InvisibleButton("##platform", ImVec2(ts.x + 12.f, h))) picked = platform;
        const float hover = EditorAnim::itemHover();
        ImGui::PopID();
        const bool active = platform == current;
        const ImVec4 ink = active ? pal.text : EditorTheme::mix(pal.textDim, pal.text, hover * 0.7f);
        dl->AddText(font, size, ImVec2(x, origin.y + (h - ts.y) * 0.5f - 1.f), EditorTheme::U32(ink), label);
        if (active) {
            activeX = x - origin.x;
            activeW = ts.x;
        }
        x += ts.x + 26.f;
    }
    if (!note.empty()) {
        ImGui::PushFont(nullptr, 12.f);
        const ImVec2 ts = ImGui::CalcTextSize(note.c_str());
        if (origin.x + width - ts.x > x)
            dl->AddText(ImVec2(origin.x + width - ts.x, origin.y + (h - ts.y) * 0.5f - 1.f),
                        EditorTheme::U32(pal.textDim), note.c_str());
        ImGui::PopFont();
    }
    dl->AddLine(ImVec2(origin.x, origin.y + h - 0.5f), ImVec2(origin.x + width, origin.y + h - 0.5f),
                EditorTheme::U32(pal.light ? pal.border : EditorTheme::mix(pal.border, pal.edge, 0.25f)));
    const float lx = EditorAnim::glide(ImGui::GetID("##platform_beam_x"), activeX, 20.f);
    const float lw = EditorAnim::glide(ImGui::GetID("##platform_beam_w"), activeW, 20.f);
    dl->AddRectFilled(ImVec2(origin.x + lx, origin.y + h - EditorTheme::kBeam), ImVec2(origin.x + lx + lw, origin.y + h),
                      EditorTheme::U32(pal.light ? pal.accentLo : pal.accent));
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, h));
    return picked;
}

// Onay işareti: simgelerle aynı çizgi kalınlığında, yazı yerine.
void drawCheck(ImDrawList* dl, ImVec2 c, ImU32 col) {
    const ImVec2 pts[] = { ImVec2(c.x - 4.5f, c.y + 0.5f), ImVec2(c.x - 1.5f, c.y + 3.5f), ImVec2(c.x + 4.5f, c.y - 3.5f) };
    dl->AddPolyline(pts, 3, col, ImDrawFlags_None, 1.6f);
}

} // namespace

bool SettingsWindow::apiRows(const char* id, RenderPlatform platform, std::string& value, bool editor) {
    const auto& pal = EditorTheme::pal();
    const bool host = platform == RHI::hostPlatform();
    // Otomatik'in bu platformda açacağı: bu bilgisayarda derlemedekilerin ilki,
    // başka platformda o platformun paketinin ilki.
    const RenderBackend automatic = host ? RHI::defaultBackend() : RHI::platformDefault(platform);
    struct Row { std::string key, title, version, desc, status; bool enabled; };
    std::vector<Row> rows;
    rows.push_back({ "auto", tr("Otomatik"), "", autoDescription(platform),
                     std::string("→ ") + RHI::backendName(automatic), true });
    for (RenderBackend b : RHI::platformBackends(platform)) {
        const bool available = !host || RHI::isBackendAvailable(b);
        if (editor && !available) continue;
        const std::string key = RHI::backendKey(b);
        std::string status;
        if (editor && key == runningRenderer) status = tr("Çalışıyor");
        else if (!available) status = tr("Bu derlemede yok");
        else if (b == RHI::platformDefault(platform)) status = tr("Önerilen");
        rows.push_back({ key, RHI::backendName(b), RHI::backendVersion(platform, b), apiDescription(platform, b),
                         status, available });
    }
    if (value.empty()) value = "auto";
    int selected = -1;
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (rows[i].key == value) selected = static_cast<int>(i);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float width = ImGui::GetContentRegionAvail().x;
    constexpr float kSmall = 12.f, kLine = 34.f;
    ImFont* font = ImGui::GetFont();
    const float titleH = ImGui::GetTextLineHeight();
    const float descWrap = width - 32.f;
    bool changed = false;
    ImGui::PushID(id);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 2.f));

    // Satır tek satırdır (ad, sürüm, durum); seçili satır açıklamasını kayarak
    // açar, diğerlerinde açıklama üzerine gelince görünür. Önce yerleşim ve
    // tıklama, sonra çizim: seçim vurgusu satırlar arasında kayar.
    struct Laid { ImVec2 pos; float h, open, hover; };
    std::vector<Laid> laid;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        ImGui::PushID(r.key.c_str());
        const float open = EditorAnim::toggle(ImGui::GetID("##open"), static_cast<int>(i) == selected, 18.f);
        const float descH = font->CalcTextSizeA(kSmall, FLT_MAX, descWrap, r.desc.c_str()).y;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float h = kLine + (descH + 8.f) * open;
        if (!r.enabled) ImGui::BeginDisabled();
        if (ImGui::InvisibleButton("##api", ImVec2(width, h)) && r.enabled && value != r.key) {
            value = r.key;
            changed = true;
        }
        const float hover = r.enabled ? EditorAnim::itemHover() : 0.f;
        if (open < 0.5f && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayNormal))
            wrappedTooltip(r.desc.c_str());
        if (!r.enabled) ImGui::EndDisabled();
        ImGui::PopID();
        laid.push_back({ pos, h, open, hover });
    }
    ImGui::PopStyleVar();

    const float top = laid.front().pos.y;
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (static_cast<int>(i) != selected && laid[i].hover > 0.01f)
            dl->AddRectFilled(laid[i].pos, ImVec2(laid[i].pos.x + width, laid[i].pos.y + laid[i].h),
                              EditorTheme::U32(EditorTheme::alpha(pal.text, 0.045f * laid[i].hover)), EditorTheme::kRadius);
    if (selected >= 0) {
        // Seçili satır: nötr yıkama + solda huzme (gezinme listesiyle aynı dil).
        const Laid& s = laid[static_cast<std::size_t>(selected)];
        const float y = top + EditorAnim::glide(ImGui::GetID("##api_sel_y"), s.pos.y - top, 22.f);
        const float h = EditorAnim::glide(ImGui::GetID("##api_sel_h"), s.h, 22.f);
        const float x = s.pos.x;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + h),
                          EditorTheme::U32(EditorTheme::alpha(pal.text, pal.light ? 0.10f : 0.08f)), EditorTheme::kRadius);
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + EditorTheme::kBeam, y + h),
                          EditorTheme::U32(pal.light ? pal.accentLo : pal.accent));
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const Laid& l = laid[i];
        const float alpha = r.enabled ? 1.f : 0.45f;
        const bool on = static_cast<int>(i) == selected;
        const ImVec2 titlePos(l.pos.x + 16.f, l.pos.y + (kLine - titleH) * 0.5f);
        dl->AddText(titlePos, EditorTheme::U32(EditorTheme::alpha(on ? pal.text : EditorTheme::mix(pal.text, pal.textDim, 0.15f), alpha)),
                    r.title.c_str());
        const float titleW = ImGui::CalcTextSize(r.title.c_str()).x;
        ImGui::PushFont(nullptr, kSmall);
        // Küçük yazılar (sürüm, durum) başlıkla aynı taban çizgisine oturur.
        const float smallY = titlePos.y + (titleH - ImGui::GetTextLineHeight()) * 0.8f;
        if (!r.version.empty())
            dl->AddText(ImVec2(titlePos.x + titleW + 8.f, smallY),
                        EditorTheme::U32(EditorTheme::alpha(pal.textDim, alpha)), r.version.c_str());
        if (!r.status.empty()) {
            const float statusW = ImGui::CalcTextSize(r.status.c_str()).x;
            dl->AddText(ImVec2(l.pos.x + width - 16.f - statusW, smallY),
                        EditorTheme::U32(EditorTheme::alpha(on ? pal.text : pal.textDim, alpha * (on ? 0.8f : 1.f))),
                        r.status.c_str());
        }
        if (l.open > 0.01f) {
            dl->PushClipRect(l.pos, ImVec2(l.pos.x + width, l.pos.y + l.h), true);
            dl->AddText(nullptr, 0.f, ImVec2(titlePos.x, l.pos.y + kLine - 4.f),
                        EditorTheme::U32(EditorTheme::alpha(pal.textDim, alpha * l.open)), r.desc.c_str(), nullptr, descWrap);
            dl->PopClipRect();
        }
        ImGui::PopFont();
    }
    ImGui::PopID();
    return changed;
}

void SettingsWindow::featureTable(RenderPlatform platform, RenderBackend highlighted) {
    const auto& pal = EditorTheme::pal();
    const auto& apis = RHI::platformBackends(platform);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float labelW = std::max(170.f, width * 0.38f);
    const float colW = (width - labelW) / static_cast<float>(apis.size());
    constexpr float kHead = 28.f, kRow = 27.f;
    const int rows = static_cast<int>(RenderFeature::COUNT);

    // Kullanılacak API'nin sütunu: nötr yıkama, başlığın altında huzme. Seçim
    // değişince sütun kayarak yer değiştirir.
    int column = 0;
    for (std::size_t i = 0; i < apis.size(); ++i)
        if (apis[i] == highlighted) column = static_cast<int>(i);
    const float cx = EditorAnim::glide(ImGui::GetID("##feature_column"), labelW + colW * static_cast<float>(column), 20.f);
    dl->AddRectFilled(ImVec2(origin.x + cx, origin.y), ImVec2(origin.x + cx + colW, origin.y + kHead + kRow * rows),
                      EditorTheme::U32(EditorTheme::alpha(pal.text, pal.light ? 0.06f : 0.05f)), EditorTheme::kRadius);

    // Başlık: API adları.
    ImFont* strong = EditorUI::StrongFont();
    const float headSize = ImGui::GetFontSize();
    for (std::size_t i = 0; i < apis.size(); ++i) {
        const char* name = RHI::backendName(apis[i]);
        const ImVec2 ts = strong->CalcTextSizeA(headSize, FLT_MAX, 0.f, name);
        const float x = origin.x + labelW + colW * static_cast<float>(i) + (colW - ts.x) * 0.5f;
        const bool on = static_cast<int>(i) == column;
        dl->AddText(strong, headSize, ImVec2(x, origin.y + (kHead - ts.y) * 0.5f - 1.f),
                    EditorTheme::U32(on ? pal.text : pal.textDim), name);
    }
    dl->AddLine(ImVec2(origin.x, origin.y + kHead - 0.5f), ImVec2(origin.x + width, origin.y + kHead - 0.5f),
                EditorTheme::U32(EditorTheme::alpha(pal.text, 0.10f)));
    {
        const ImVec2 ts = strong->CalcTextSizeA(headSize, FLT_MAX, 0.f, RHI::backendName(apis[static_cast<std::size_t>(column)]));
        const float bx = origin.x + cx + (colW - ts.x) * 0.5f;
        dl->AddRectFilled(ImVec2(bx, origin.y + kHead - EditorTheme::kBeam), ImVec2(bx + ts.x, origin.y + kHead),
                          EditorTheme::U32(pal.light ? pal.accentLo : pal.accent));
    }

    // Satırlar: solda özellik (üzerine gelince açıklama), sütunlarda değer.
    for (int r = 0; r < rows; ++r) {
        const auto feature = static_cast<RenderFeature>(r);
        const float y = origin.y + kHead + kRow * static_cast<float>(r);
        if (r > 0)
            dl->AddLine(ImVec2(origin.x, y - 0.5f), ImVec2(origin.x + width, y - 0.5f),
                        EditorTheme::U32(EditorTheme::alpha(pal.text, 0.05f)));
        ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
        ImGui::PushID(r);
        ImGui::InvisibleButton("##feature", ImVec2(labelW - 8.f, kRow));
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort);
        ImGui::PopID();
        const char* label = featureLabel(feature);
        const float textY = y + (kRow - ImGui::GetTextLineHeight()) * 0.5f;
        dl->AddText(ImVec2(origin.x + 2.f, textY), EditorTheme::U32(EditorTheme::mix(pal.text, pal.textDim, 0.15f)), label);
        if (hovered) wrappedTooltip(featureTip(feature));
        for (std::size_t i = 0; i < apis.size(); ++i) {
            const RHI::FeatureCell cell = RHI::featureSupport(feature, apis[i]);
            const float mid = origin.x + labelW + colW * (static_cast<float>(i) + 0.5f);
            const bool on = static_cast<int>(i) == column;
            const ImU32 ink = EditorTheme::U32(on ? pal.text : EditorTheme::mix(pal.text, pal.textDim, 0.35f));
            const ImU32 dim = EditorTheme::U32(EditorTheme::alpha(pal.textDim, on ? 1.f : 0.8f));
            char text[32] = {};
            ImU32 col = ink;
            switch (cell.level) {
            case RHI::FeatureLevel::None:
                std::snprintf(text, sizeof(text), "—");
                col = EditorTheme::U32(EditorTheme::alpha(pal.textDim, 0.6f));
                break;
            case RHI::FeatureLevel::Yes:
                if (cell.value > 0 && feature == RenderFeature::FrameQueue)
                    std::snprintf(text, sizeof(text), tr("%d kare"), cell.value);
                else if (cell.value > 0)
                    std::snprintf(text, sizeof(text), "%d", cell.value);
                break;
            case RHI::FeatureLevel::Optional:
                std::snprintf(text, sizeof(text), "%s", tr("isteğe bağlı"));
                col = dim;
                break;
            case RHI::FeatureLevel::Driver:
                std::snprintf(text, sizeof(text), "%s", tr("sürücü"));
                col = dim;
                break;
            }
            const float cy = y + kRow * 0.5f;
            if (!text[0]) {
                drawCheck(dl, ImVec2(mid, cy), ink);
                continue;
            }
            const bool small = cell.level == RHI::FeatureLevel::Optional || cell.level == RHI::FeatureLevel::Driver;
            if (small) ImGui::PushFont(nullptr, 12.f);
            const ImVec2 ts = ImGui::CalcTextSize(text);
            dl->AddText(ImVec2(mid - ts.x * 0.5f, cy - ts.y * 0.5f), col, text);
            if (small) ImGui::PopFont();
        }
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, kHead + kRow * rows));
}

void SettingsWindow::drawGraphics() {
    const auto& pal = EditorTheme::pal();
    // Paketlenen platformlar; başka bir platformda çalışan editör kendininkini de gösterir.
    const RenderPlatform host = RHI::hostPlatform();
    std::vector<RenderPlatform> platforms{ RenderPlatform::MacOS, RenderPlatform::Windows };
    if (std::find(platforms.begin(), platforms.end(), host) == platforms.end()) platforms.push_back(host);
    if (std::find(platforms.begin(), platforms.end(), m_platform) == platforms.end()) m_platform = host;

    char note[96];
    std::snprintf(note, sizeof(note), tr("Bu bilgisayar: %s"), RHI::platformName(host));
    m_platform = platformTabs(platforms, m_platform, note);
    ImGui::Dummy(ImVec2(0.f, 8.f));

    std::string& choice = m_info.game.renderers[m_platform];
    std::string hint = packageNote(m_platform);
    if (m_platform != host) {
        char line[160];
        std::snprintf(line, sizeof(line), tr(" Bu seçim %s'taki editörde dışa aktarırken kullanılır."),
                      RHI::platformName(m_platform));
        hint += line;
    }
    // Seçim ve sonucu tek kartta: API satırları, altında API'ler arasında
    // farklı olan çizim yolları; vurgulu sütun oyunun kullanacağı API.
    if (beginCard("##gfx_api", tr("Oyunun grafik API'si"), hint.c_str())) {
        m_dirty |= apiRows("##gfx_rows", m_platform, choice, /*editor=*/false);
        RenderBackend used{};
        if (choice == "auto" || !RHI::parseBackend(choice, used))
            used = m_platform == host ? RHI::defaultBackend() : RHI::platformDefault(m_platform);
        ImGui::Dummy(ImVec2(0.f, 10.f));
        const ImVec2 at = ImGui::GetCursorScreenPos();
        EditorUI::Caption(ImGui::GetWindowDrawList(), ImVec2(at.x + 2.f, at.y), tr("Özellikler"),
                          EditorTheme::U32(pal.textDim));
        ImGui::Dummy(ImVec2(0.f, 14.f));
        featureTable(m_platform, used);
        ImGui::Dummy(ImVec2(0.f, 6.f));
        ImGui::PushFont(nullptr, 12.f);
        ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted(tr("Hepsinde ortak: kalıcı sprite paketleri, HDR ve bloom, gölgeli 2D ışık, "
                                  "özel shader'lar, asenkron ekran okuma."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::PopFont();
        if (m_platform == host) {
            ImGui::Dummy(ImVec2(0.f, 2.f));
            if (ImGui::TextLink(tr("Bu bilgisayarın ekran kartı ve editörün API'si: Editör › Çizim")))
                m_page = Page::EditorRendering;
        }
        endCard();
    }
}

// ── Girdi ───────────────────────────────────────────────────────────────────
void SettingsWindow::captureBinding() {
    if (m_captureAction < 0 || m_captureAction >= static_cast<int>(m_actions.size())) {
        m_captureAction = -1;
        return;
    }
    // Düğmeye basan tıklama/tuş bu karede sayılmasın.
    if (m_captureFrames++ < 2) return;
    InputMap::Binding b;
    if (m_captureKind == 1) {
        const SDL_Keycode key = Input::anyKeyPressed();
        if (key == SDLK_UNKNOWN) return;
        b.kind = InputMap::Binding::Kind::Key;
        b.code = static_cast<int>(key);
    } else {
        const int button = Input::anyPadButtonPressed();
        if (button < 0) return;
        b.kind = InputMap::Binding::Kind::PadButton;
        b.code = button;
    }
    auto& list = m_actions[static_cast<std::size_t>(m_captureAction)].second;
    const bool exists = std::any_of(list.begin(), list.end(), [&](const InputMap::Binding& x) {
        return x.kind == b.kind && x.code == b.code;
    });
    if (!exists) {
        list.push_back(b);
        m_dirty = true;
    }
    m_captureAction = -1;
}

void SettingsWindow::drawInput() {
    const auto& pal = EditorTheme::pal();
    captureBinding();

    if (beginCard("##input_help", nullptr)) {
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(pal.textDim, tr("Script'te kullanım:"));
        ImGui::SameLine();
        ImGui::TextColored(pal.accent, tr("if (action(\"jump\").pressed()) ..."));
        ImGui::TextColored(pal.textDim, tr("Yön için:"));
        ImGui::SameLine();
        ImGui::TextColored(pal.accent, tr("axis(\"move_left\", \"move_right\")"));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.f, 6.f));
        ImGui::SetNextItemWidth(260.f);
        const bool enter = ImGui::InputTextWithHint("##new_action", tr("yeni eylem adı (ör. ates_et)"), m_newAction,
                                                    sizeof(m_newAction), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button(tr("+ Eylem ekle")) || enter) {
            const std::string name = m_newAction;
            const bool taken = std::any_of(m_actions.begin(), m_actions.end(),
                                           [&](const auto& a) { return a.first == name; });
            if (!validActionName(name)) {
                m_message = tr("Eylem adı harf, rakam ve _ - . içerebilir (boşluksuz).");
                m_messageError = true;
            } else if (taken) {
                m_message = tr("Bu adda bir eylem zaten var.");
                m_messageError = true;
            } else {
                m_actions.emplace_back(name, std::vector<InputMap::Binding>{});
                m_newAction[0] = '\0';
                m_dirty = true;
                m_message = "\"" + name + tr("\" eklendi; şimdi ona bir tuş atayın.");
                m_messageError = false;
            }
        }
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, ImGui::GetContentRegionAvail().x - 170.f));
        if (ImGui::Button(tr("Varsayılanlara dön"), ImVec2(170.f, 0.f))) {
            InputMap::clearAll();
            InputMap::setupDefaults();
            m_actions = currentActions();
            m_dirty = true;
        }
        endCard();
    }

    if (m_captureAction >= 0) {
        // Atama bandı: hangi eylem için ne beklendiği açıkça yazılır.
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 46.f), EditorTheme::U32(EditorTheme::alpha(pal.accent2, 0.16f)), EditorTheme::kRadiusLg);
        dl->AddRect(p, ImVec2(p.x + w, p.y + 46.f), EditorTheme::U32(pal.accent2), EditorTheme::kRadiusLg);
        const std::string text = std::string(m_captureKind == 1 ? tr("Bir tuşa basın") : tr("Oyun kolunda bir düğmeye basın")) +
                                 " — \"" + m_actions[static_cast<std::size_t>(m_captureAction)].first + "\"";
        dl->AddText(ImVec2(p.x + 16.f, p.y + 14.f), EditorTheme::U32(pal.text), text.c_str());
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 110.f, p.y + 8.f));
        if (ImGui::Button(tr("Vazgeç"), ImVec2(96.f, 30.f))) m_captureAction = -1;
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, 56.f));
    }

    if (!beginCard("##input_actions", tr("Eylemler"))) { endCard(); return; }
    int removeAction = -1;
    if (ImGui::BeginTable("##actions", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                              ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn(tr("Eylem"), ImGuiTableColumnFlags_WidthFixed, 150.f);
        ImGui::TableSetupColumn(tr("Bağlantılar"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##ops", ImGuiTableColumnFlags_WidthFixed, 74.f);
        ImGui::TableHeadersRow();
        for (int i = 0; i < static_cast<int>(m_actions.size()); ++i) {
            auto& entry = m_actions[static_cast<std::size_t>(i)];
            const std::string& name = entry.first;
            std::vector<InputMap::Binding>& bindings = entry.second;
            ImGui::PushID(i);
            ImGui::TableNextRow(ImGuiTableRowFlags_None, 40.f);
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5.f);
            ImGui::TextUnformatted(name.c_str());

            ImGui::TableSetColumnIndex(1);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5.f);
            int removeBinding = -1;
            if (bindings.empty()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(EditorTheme::mix(pal.textDim, pal.accent2, 0.5f), tr("bağlı değil"));
            }
            for (int b = 0; b < static_cast<int>(bindings.size()); ++b) {
                const InputMap::Binding& binding = bindings[static_cast<std::size_t>(b)];
                const std::string label = bindingLabel(binding) + "  ×";
                const ImVec4 col = bindingColor(binding.kind);
                ImGui::PushID(b);
                ImGui::PushStyleColor(ImGuiCol_Button, EditorTheme::alpha(col, 0.16f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, EditorTheme::alpha(col, 0.30f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, EditorTheme::alpha(col, 0.42f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, EditorTheme::kRadius);
                const float chipW = ImGui::CalcTextSize(label.c_str()).x + 18.f;
                if (ImGui::GetContentRegionAvail().x < chipW && b > 0) ImGui::NewLine();
                if (ImGui::Button(label.c_str())) removeBinding = b;
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip(tr("%s — tıklayınca kaldırılır"), bindingKindLabel(binding.kind));
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(3);
                ImGui::PopID();
                ImGui::SameLine(0.f, 6.f);
            }
            if (removeBinding >= 0) {
                bindings.erase(bindings.begin() + removeBinding);
                m_dirty = true;
            }
            ImGui::NewLine();

            ImGui::TableSetColumnIndex(2);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5.f);
            const float h = ImGui::GetFrameHeight();
            if (EditorUI::ToolButton("##add", Icon::Plus, false, true, tr("Bağlantı ekle"), ImVec2(h, h)))
                ImGui::OpenPopup("##bind_menu");
            ImGui::SameLine(0.f, 6.f);
            if (EditorUI::ToolButton("##del", Icon::Trash, false, true, tr("Eylemi sil"), ImVec2(h, h)))
                removeAction = i;
            if (ImGui::BeginPopup("##bind_menu")) {
                ImGui::TextDisabled(tr("\"%s\" için"), name.c_str());
                ImGui::Separator();
                if (ImGui::MenuItem(tr("Tuşa basarak ata..."))) { m_captureAction = i; m_captureKind = 1; m_captureFrames = 0; }
                if (ImGui::MenuItem(tr("Oyun kolu düğmesine basarak ata..."))) {
                    m_captureAction = i; m_captureKind = 2; m_captureFrames = 0;
                }
                auto add = [&](InputMap::Binding::Kind kind, int code, float dir = 1.f) {
                    InputMap::Binding nb;
                    nb.kind = kind; nb.code = code; nb.axisDirection = dir;
                    bindings.push_back(nb);
                    m_dirty = true;
                };
                if (ImGui::BeginMenu(tr("Fare"))) {
                    if (ImGui::MenuItem(tr("Sol düğme")))  add(InputMap::Binding::Kind::MouseButton, SDL_BUTTON_LEFT);
                    if (ImGui::MenuItem(tr("Sağ düğme")))  add(InputMap::Binding::Kind::MouseButton, SDL_BUTTON_RIGHT);
                    if (ImGui::MenuItem(tr("Orta düğme"))) add(InputMap::Binding::Kind::MouseButton, SDL_BUTTON_MIDDLE);
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu(tr("Oyun kolu çubuğu / tetik"))) {
                    using K = InputMap::Binding::Kind;
                    if (ImGui::MenuItem(tr("Sol çubuk sola")))  add(K::PadAxis, SDL_CONTROLLER_AXIS_LEFTX, -1.f);
                    if (ImGui::MenuItem(tr("Sol çubuk sağa")))  add(K::PadAxis, SDL_CONTROLLER_AXIS_LEFTX, 1.f);
                    if (ImGui::MenuItem(tr("Sol çubuk yukarı"))) add(K::PadAxis, SDL_CONTROLLER_AXIS_LEFTY, -1.f);
                    if (ImGui::MenuItem(tr("Sol çubuk aşağı"))) add(K::PadAxis, SDL_CONTROLLER_AXIS_LEFTY, 1.f);
                    if (ImGui::MenuItem(tr("Sağ çubuk sola")))  add(K::PadAxis, SDL_CONTROLLER_AXIS_RIGHTX, -1.f);
                    if (ImGui::MenuItem(tr("Sağ çubuk sağa")))  add(K::PadAxis, SDL_CONTROLLER_AXIS_RIGHTX, 1.f);
                    if (ImGui::MenuItem(tr("Sağ çubuk yukarı"))) add(K::PadAxis, SDL_CONTROLLER_AXIS_RIGHTY, -1.f);
                    if (ImGui::MenuItem(tr("Sağ çubuk aşağı"))) add(K::PadAxis, SDL_CONTROLLER_AXIS_RIGHTY, 1.f);
                    if (ImGui::MenuItem(tr("Sol tetik")))       add(K::PadAxis, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1.f);
                    if (ImGui::MenuItem(tr("Sağ tetik")))       add(K::PadAxis, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1.f);
                    ImGui::EndMenu();
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (removeAction >= 0) {
        m_actions.erase(m_actions.begin() + removeAction);
        if (m_captureAction == removeAction) m_captureAction = -1;
        m_dirty = true;
    }
    endCard();
}

// ── Fizik katmanları ────────────────────────────────────────────────────────
void SettingsWindow::drawPhysics() {
    const auto& pal = EditorTheme::pal();
    if (beginCard("##units", tr("Script hız birimi"),
                  tr("setVelocity, velocity() ve applyImpulse'un birimi. Piksel, editördeki bütün alanlarla "
                  "(yerçekimi, hızlar) aynıdır. Metre, bu ayardan önce oluşturulmuş projelerin davranışını "
                  "korur (1 metre = 32 piksel); Karakter Gövdesi her zaman pikseldir."))) {
        static const char* const kUnits[] = { "Piksel / sn (önerilen)", "Metre / sn (eski projeler)" };
        const int current = m_info.layers.scriptUnits == "meters" ? 1 : 0;
        if (const int picked = EditorUI::Segmented("##units_seg", kUnits, 2, current); picked >= 0 && picked != current) {
            m_info.layers.scriptUnits = picked == 1 ? "meters" : "pixels";
            m_dirty = true;
        }
        if (current == 1) {
            ImGui::Dummy(ImVec2(0.f, 4.f));
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextColored(pal.accent2, tr("Piksele geçerken script'lerdeki hız ve itme sayılarını 32 ile çarpın "
                                            "(ör. setVelocityX(6) → setVelocityX(192))."));
            ImGui::PopTextWrapPos();
        }
        endCard();
    }
    if (beginCard("##interp", tr("Fizik interpolasyonu"),
                  tr("Fizik saniyede 60 sabit adım atar. Açıkken dinamik gövdeler çizimde son iki adımın "
                  "arasında gösterilir: 120/144 Hz ekranda hareket akıcı olur, takılma görünmez. "
                  "Oyun kodu her zaman gerçek fizik konumunu görür."))) {
        if (ImGui::Checkbox(tr("Dinamik gövdeleri aradeğerle (önerilen)"), &m_info.layers.interpolation)) m_dirty = true;
        endCard();
    }
    if (!beginCard("##layers", tr("Katman adları"),
                   tr("Her çarpıştırıcı bir katmandadır ve hangi katmanlarla çarpışacağını seçer "
                   "(Inspector > çarpıştırıcı > Çarpışma katmanları). Script'te bit olarak: 1 << (no - 1)."))) {
        endCard();
        return;
    }
    if (ImGui::BeginTable("##layer_table", 4, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("##n1", ImGuiTableColumnFlags_WidthFixed, 34.f);
        ImGui::TableSetupColumn("##v1", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##n2", ImGuiTableColumnFlags_WidthFixed, 44.f);
        ImGui::TableSetupColumn("##v2", ImGuiTableColumnFlags_WidthStretch);
        const int half = kCollisionLayerCount / 2;
        for (int row = 0; row < half; ++row) {
            ImGui::TableNextRow(ImGuiTableRowFlags_None, 34.f);
            for (int col = 0; col < 2; ++col) {
                const int index = row + col * half;
                ImGui::TableSetColumnIndex(col * 2);
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float h = ImGui::GetFrameHeight();
                char num[8];
                std::snprintf(num, sizeof(num), "%d", index + 1);
                const ImVec2 ts = ImGui::CalcTextSize(num);
                const float x = col == 0 ? p.x : p.x + 10.f;
                dl->AddRectFilled(ImVec2(x, p.y), ImVec2(x + 28.f, p.y + h),
                                  EditorTheme::U32(EditorTheme::alpha(pal.accent, index < 7 ? 0.20f : 0.10f)), 7.f);
                dl->AddText(ImVec2(x + (28.f - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), EditorTheme::U32(pal.text), num);
                ImGui::Dummy(ImVec2(28.f, h));
                ImGui::TableSetColumnIndex(col * 2 + 1);
                ImGui::PushID(index);
                std::string& name = m_info.layers.names[static_cast<std::size_t>(index)];
                const std::string hint = "Katman " + std::to_string(index + 1);
                m_dirty |= inputString("##layer", name, hint.c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    endCard();
}

// ── Ses ─────────────────────────────────────────────────────────────────────
void SettingsWindow::drawAudio() {
    const auto& pal = EditorTheme::pal();
    // Küçük aç/kapa düğmesi (M sessiz, S solo): açıkken renkli.
    auto toggle = [&](const char* id, const char* text, bool& value, const ImVec4& color, const char* tip) {
        const float h = ImGui::GetFrameHeight();
        if (value) {
            ImGui::PushStyleColor(ImGuiCol_Button, EditorTheme::alpha(color, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color);
            ImGui::PushStyleColor(ImGuiCol_Text, pal.bg0);
        }
        ImGui::PushID(id);
        const bool clicked = ImGui::Button(text, ImVec2(h * 1.2f, h));
        ImGui::PopID();
        if (value) ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        if (clicked) {
            value = !value;
            m_dirty = true;
        }
    };

    if (beginCard("##mixer", tr("Karıştırıcı"),
                  tr("Her ses bir yoldan geçer: müzik Müzik yolundan, playSound Efekt'ten, düğme tıklamaları "
                  "Arayüz'den; ses kaynağı Inspector'da seçilen yoldan. Bütün yollar Ana yola akar. "
                  "Solo (S) açık bir yol varken solo olmayan yollar susar."))) {
        if (ImGui::BeginTable("##mix_table", 4, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("##name", ImGuiTableColumnFlags_WidthFixed, 86.f);
            ImGui::TableSetupColumn("##vol", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("##mute", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight() * 1.2f);
            ImGui::TableSetupColumn("##solo", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight() * 1.2f);
            for (int i = 0; i < kAudioBusCount; ++i) {
                const AudioBus bus = static_cast<AudioBus>(i);
                AudioBusSettings& s = m_info.audio[static_cast<std::size_t>(i)];
                const bool audible = AudioBuses::effectiveVolume(m_info.audio, bus) > 0.f;
                ImGui::PushID(i);
                ImGui::TableNextRow(ImGuiTableRowFlags_None, 34.f);
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(audible ? pal.text : pal.textDim, "%s", AudioBuses::label(bus));
                if (s.lowPassHz > 0.f || s.echoAmount > 0.f) {
                    ImGui::SameLine(0.f, 4.f);
                    ImGui::TextColored(pal.accent, "%s", "fx");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Bu yolda efekt açık (aşağıdaki Efektler kartı)."));
                }
                ImGui::TableSetColumnIndex(1);
                float percent = s.volume * 100.f;
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (EditorUI::SliderFloat("##v", &percent, 0.f, 200.f, "%.0f %%")) {
                    s.volume = percent / 100.f;
                    m_dirty = true;
                }
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    s.volume = 1.f;   // çift tık: %100
                    m_dirty = true;
                }
                ImGui::TableSetColumnIndex(2);
                toggle("m", "M", s.muted, pal.accent2, tr("Sessiz"));
                ImGui::TableSetColumnIndex(3);
                if (bus != AudioBus::Master) toggle("s", "S", s.solo, pal.accent, tr("Solo: yalnız solo yollar duyulur"));
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        endCard();
    }

    if (beginCard("##bus_fx", tr("Efektler"),
                  "Seçilen yoldan geçen bütün seslere uygulanır. Alçak geçiren süzgeç tizleri keser "
                  "(su altı, duvar arkası); yankı sesi gecikmeyle tekrarlar (mağara, koridor). "
                  "Oyun içinde: AudioEngine::setBusLowPass / setBusEcho.")) {
        const char* labels[kAudioBusCount];
        for (int i = 0; i < kAudioBusCount; ++i) labels[i] = AudioBuses::label(static_cast<AudioBus>(i));
        if (const int picked = EditorUI::Segmented("##fx_bus", labels, kAudioBusCount, m_audioBus); picked >= 0)
            m_audioBus = picked;
        m_audioBus = std::clamp(m_audioBus, 0, kAudioBusCount - 1);
        AudioBusSettings& s = m_info.audio[static_cast<std::size_t>(m_audioBus)];
        ImGui::Dummy(ImVec2(0.f, 6.f));
        if (EditorUI::BeginProperties("##fx_props")) {
            bool lowPass = s.lowPassHz > 0.f;
            Property(tr("Alçak geçiren süzgeç"));
            if (ImGui::Checkbox("##lp_on", &lowPass)) {
                s.lowPassHz = lowPass ? 1000.f : 0.f;
                m_dirty = true;
            }
            if (lowPass) {
                Property(tr("Kesim frekansı"), tr("Bunun üstündeki frekanslar kısılır. 500–1000 Hz belirgin boğukluk verir."));
                m_dirty |= EditorUI::SliderFloat("##lp_hz", &s.lowPassHz, 100.f, 20000.f, tr("%.0f Hz"),
                                                 ImGuiSliderFlags_Logarithmic);
            }
            bool echo = s.echoAmount > 0.f;
            Property(tr("Yankı"));
            if (ImGui::Checkbox("##echo_on", &echo)) {
                s.echoAmount = echo ? 0.35f : 0.f;
                m_dirty = true;
            }
            if (echo) {
                Property(tr("Gecikme"), tr("Tekrarlar arasındaki süre."));
                m_dirty |= EditorUI::SliderFloat("##echo_delay", &s.echoDelay, 0.02f, 2.f, tr("%.2f sn"));
                Property(tr("Geri besleme"), tr("Her tekrarın bir öncekine göre gücü (büyüdükçe yankı uzar)."));
                m_dirty |= EditorUI::SliderFloat("##echo_amount", &s.echoAmount, 0.05f, 0.9f, "%.2f");
            }
            EditorUI::EndProperties();
        }
        s = AudioBuses::sanitized(s);
        endCard();
    }
}

// ── Editör: çizim ───────────────────────────────────────────────────────────
void SettingsWindow::drawEditorRendering() {
    const auto& pal = EditorTheme::pal();
    if (beginCard("##editor_gpu", tr("Bu bilgisayar"),
                  tr("Editörün şu an kullandığı cihaz; bu bilgisayarda açılan oyun da aynı yolları kullanır."))) {
        if (GraphicsDevice* dev = RHI::device()) {
            const RHI::DeviceSummary info = RHI::summarizeDevice(*dev);
            const RenderPlatform host = RHI::hostPlatform();
            if (EditorUI::BeginProperties("##gpu_props")) {
                Property(tr("Grafik API'si"));
                ImGui::TextUnformatted(RHI::backendName(info.backend));
                ImGui::SameLine(0.f, 8.f);
                ImGui::TextColored(pal.textDim, "%s", RHI::backendVersion(host, info.backend));
                Property(tr("Ekran kartı"));
                ImGui::TextUnformatted(info.device.empty() ? "—" : info.device.c_str());
                Property(tr("Sunum"), tr("Karenin ekrana nasıl verildiği. Editörde VSync ayarına bağlıdır."));
                ImGui::TextUnformatted(presentationLabel(info.presentation));
                Property(featureLabel(RenderFeature::FrameQueue), featureTip(RenderFeature::FrameQueue));
                if (info.framesInFlight) ImGui::Text(tr("%u kare"), info.framesInFlight);
                else ImGui::TextUnformatted(tr("Sürücü yönetir"));
                Property(featureLabel(RenderFeature::TexturesPerDraw), featureTip(RenderFeature::TexturesPerDraw));
                ImGui::Text("%d", RHI::liveFeature(RenderFeature::TexturesPerDraw, *dev).value);
                Property(featureLabel(RenderFeature::DirectSprites), featureTip(RenderFeature::DirectSprites));
                ImGui::TextUnformatted(RHI::liveFeature(RenderFeature::DirectSprites, *dev).level == RHI::FeatureLevel::Yes
                                           ? tr("Açık") : tr("Yok"));
                Property(featureLabel(RenderFeature::TiledLights), featureTip(RenderFeature::TiledLights));
                ImGui::TextUnformatted(RHI::liveFeature(RenderFeature::TiledLights, *dev).level == RHI::FeatureLevel::Yes
                                           ? tr("Açık") : tr("Yok"));
                Property(tr("En büyük doku"));
                ImGui::Text(tr("%u px"), info.maxTexture);
                EditorUI::EndProperties();
            }
        }
        ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
        ImGui::PushTextWrapPos(0.f);
        if (rendererSource == "--rhi" || rendererSource == "CROWENGINE_RHI") {
            ImGui::Dummy(ImVec2(0.f, 4.f));
            ImGui::Text(tr("%s seçimi etkin; kayıtlı tercih sonraki normal açılışta uygulanır."), rendererSource.c_str());
        }
        if (!rendererFallbackReason.empty()) {
            ImGui::Dummy(ImVec2(0.f, 4.f));
            ImGui::Text(tr("Seçilen API açılamadı, sıradaki kullanılıyor: %s"), rendererFallbackReason.c_str());
        }
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        endCard();
    }
    if (beginCard("##editor_renderer", tr("Editörün grafik API'si"),
                  tr("Editör yeniden başlatılınca geçerli olur; seçilen açılamazsa sıradaki denenir. "
                     "Oyunun API'si ayrıdır: Proje › Grafik."))) {
        std::string value = editorRenderer;
        if (apiRows("##editor_api", RHI::hostPlatform(), value, /*editor=*/true)) {
            editorRenderer = value;
            if (onEditorRendererChanged) onEditorRendererChanged(value);
            const std::string target = value == "auto" ? RHI::backendKey(RHI::defaultBackend()) : value;
            m_restartPending = target != runningRenderer;
        }
        if (m_restartPending) {
            // Düz bilgi satırı: ince çizginin altında soluk not, sağda eylem.
            ImGui::Dummy(ImVec2(0.f, 6.f));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            const float h = 44.f;
            dl->AddLine(ImVec2(p.x, p.y + 0.5f), ImVec2(p.x + w, p.y + 0.5f), EditorTheme::U32(EditorTheme::alpha(pal.text, 0.08f)));
            EditorUI::DrawIcon(dl, Icon::Info, ImVec2(p.x + 10.f, p.y + h * 0.5f + 1.f), 7.f, EditorTheme::U32(pal.textDim), 1.5f);
            dl->AddText(ImVec2(p.x + 28.f, p.y + (h - ImGui::GetTextLineHeight()) * 0.5f + 1.f), EditorTheme::U32(pal.text),
                        tr("Yeni API editör yeniden açılınca kullanılacak."));
            const float bw = 184.f;
            ImGui::SetCursorScreenPos(ImVec2(p.x + w - bw, p.y + (h - 32.f) * 0.5f + 1.f));
            if (accentButton(tr("Şimdi yeniden başlat"), ImVec2(bw, 32.f)) && onRestart) onRestart();
            ImGui::SetCursorScreenPos(p);
            ImGui::Dummy(ImVec2(w, h));
        }
        endCard();
    }
    if (m_hasProject && ImGui::TextLink(tr("Oyunun platform başına API'si: Proje › Grafik"))) m_page = Page::Graphics;
}

// ── Editör: kısayollar (C2.10) ──────────────────────────────────────────────
namespace {

const char* shortcutGroup(const std::string& id) {
    const std::string prefix = id.substr(0, id.find('.'));
    static const std::pair<const char*, const char*> kGroups[] = {
        { "play", "Oynatma" }, { "scene", "Sahne" }, { "edit", "Düzenleme" }, { "asset", "Dosyalar" },
        { "view", "Görünüm" }, { "project", "Proje" }, { "file", "Dosya" }, { "scripts", "Script'ler" },
        { "help", "Yardım" }, { "palette", "Yardım" }, { "gizmo", "Sahne araçları" }, { "game", "Proje" },
        { "app", "Uygulama" },
    };
    for (const auto& [key, title] : kGroups)
        if (prefix == key) return tr(title);
    return tr("Diğer");
}

std::string lowerText(const std::string& text) { return Utf8::searchKey(text); }

bool ignoredCaptureKey(ImGuiKey key) {
    switch (key) {
    case ImGuiKey_LeftCtrl: case ImGuiKey_RightCtrl: case ImGuiKey_LeftShift: case ImGuiKey_RightShift:
    case ImGuiKey_LeftAlt: case ImGuiKey_RightAlt: case ImGuiKey_LeftSuper: case ImGuiKey_RightSuper:
    case ImGuiKey_ReservedForModCtrl: case ImGuiKey_ReservedForModShift: case ImGuiKey_ReservedForModAlt:
    case ImGuiKey_ReservedForModSuper:
        return true;
    default:
        return (key >= ImGuiKey_GamepadStart && key <= ImGuiKey_GamepadRStickDown) ||
               (key >= ImGuiKey_MouseLeft && key <= ImGuiKey_MouseWheelY);
    }
}

} // namespace

void SettingsWindow::stopShortcutCapture() {
    m_captureShortcut.clear();
    m_captureShortcutEnd = ImGui::GetFrameCount();
    if (actions) actions->setCapturing(false);
}

void SettingsWindow::captureShortcut() {
    const ImGuiIO& io = ImGui::GetIO();
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
        const ImGuiKey key = static_cast<ImGuiKey>(k);
        if (ignoredCaptureKey(key) || !ImGui::IsKeyPressed(key, false)) continue;
        const bool primary = io.KeyCtrl || io.KeySuper;
        if (key == ImGuiKey_Escape && !primary && !io.KeyShift) {   // vazgeç
            stopShortcutCapture();
            return;
        }
        const std::string taken = actions->setShortcut(m_captureShortcut, Shortcut(key, primary, io.KeyShift));
        m_shortcutNote.clear();
        if (!taken.empty())
            if (const EditorAction* other = actions->find(taken))
                m_shortcutNote = std::string(tr("Bu kısayol \"")) + other->displayTitle() + tr("\" eyleminden alındı (o artık kısayolsuz).");
        stopShortcutCapture();
        if (onShortcutsChanged) onShortcutsChanged();
        return;
    }
}

void SettingsWindow::drawShortcuts() {
    const auto& pal = EditorTheme::pal();
    if (!actions) return;
    if (!m_captureShortcut.empty()) captureShortcut();

    ImGui::SetNextItemWidth(260.f);
    ImGui::InputTextWithHint("##shortcut_filter", tr("Eylem ya da tuş ara..."), m_shortcutFilter, sizeof(m_shortcutFilter));
    ImGui::SameLine();
    if (ImGui::Button(tr("Hepsini varsayılana döndür"))) {
        for (const EditorAction& action : actions->all()) actions->resetShortcuts(action.id);
        m_shortcutNote.clear();
        if (onShortcutsChanged) onShortcutsChanged();
    }
    if (!m_shortcutNote.empty()) ImGui::TextColored(pal.accent2, "%s", m_shortcutNote.c_str());
    ImGui::Dummy(ImVec2(0.f, 4.f));

    // Gruplara göre (önekten), grup içinde kayıt sırasıyla.
    const std::string needle = lowerText(m_shortcutFilter);
    std::vector<const EditorAction*> rows;
    for (const EditorAction& action : actions->all()) {
        const std::string keys = lowerText(EditorActions::formatShortcut(action.shortcuts.empty() ? Shortcut{} : action.shortcuts.front()));
        if (!needle.empty() && lowerText(action.searchText()).find(needle) == std::string::npos &&
            lowerText(action.keywords).find(needle) == std::string::npos && keys.find(needle) == std::string::npos)
            continue;
        rows.push_back(&action);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const EditorAction* a, const EditorAction* b) {
        return std::string(shortcutGroup(a->id)) < std::string(shortcutGroup(b->id));
    });

    if (!ImGui::BeginTable("##shortcuts", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn(tr("Eylem"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(tr("Kısayol"), ImGuiTableColumnFlags_WidthFixed, 190.f);
    ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, 190.f);
    const char* lastGroup = nullptr;
    for (const EditorAction* action : rows) {
        const char* group = shortcutGroup(action->id);
        if (!lastGroup || std::string(group) != lastGroup) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(pal.textDim, "%s", group);
            lastGroup = group;
        }
        ImGui::PushID(action->id.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(action->displayTitle());
        const bool changed = !actions->isDefault(*action);
        if (changed) {
            ImGui::SameLine();
            ImGui::TextColored(pal.accent2, "•");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Varsayılandan farklı"));
        }
        ImGui::TableNextColumn();
        if (m_captureShortcut == action->id) {
            ImGui::TextColored(pal.accent, tr("Tuşlara bas... (Esc: vazgeç)"));
        } else {
            std::string keys;
            for (const Shortcut& s : action->shortcuts) {
                if (!keys.empty()) keys += "  /  ";
                keys += EditorActions::formatShortcut(s);
            }
            if (keys.empty()) ImGui::TextDisabled("—");
            else ImGui::TextUnformatted(keys.c_str());
        }
        ImGui::TableNextColumn();
        if (!EditorActions::editable(*action)) {
            ImGui::TextDisabled(tr("oyun tuşu (sabit)"));
        } else {
            if (ImGui::SmallButton(tr("Değiştir"))) {
                m_captureShortcut = action->id;
                m_shortcutNote.clear();
                actions->setCapturing(true);
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(action->shortcuts.empty());
            if (ImGui::SmallButton(tr("Kaldır"))) {
                actions->clearShortcuts(action->id);
                if (onShortcutsChanged) onShortcutsChanged();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!changed);
            if (ImGui::SmallButton(tr("Sıfırla"))) {
                actions->resetShortcuts(action->id);
                if (onShortcutsChanged) onShortcutsChanged();
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip(tr("Varsayılan kısayola döndür"));
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
}

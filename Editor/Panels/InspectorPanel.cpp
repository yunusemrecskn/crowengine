#include "Editor/Panels/InspectorPanel.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/Tools/TextSearch.h"
#include "Editor/ImGuiBackend/ImGuiBackend.h"
#include "Editor/Content/EntityTemplates.h"
#include "Editor/Content/ShaderGallery.h"
#include "Systems/UITheme.h"
#include "Systems/SpriteAnimationSystem.h"
#include "Editor/Content/SpriteSheet.h"
#include "Core/FileUtil.h"
#include "Editor/UI/ComponentIcons.h"
#include "Scene/Reflection/ComponentRegistry.h"
#include "Editor/UI/EditorWidgets.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorAnim.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/Transform3D.h"
#include "Renderer3D/MeshLibrary.h"
#include "Physics/PhysicsWorld3D.h"
#include "Systems/Animation3D.h"
#include "Scene/PathMath.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Components/Components.h"
#include "Gameplay/ScriptRegistry.h"
#include "Platform/InputMap.h"
#include "Assets/AssetManager.h"
#include "Audio/AudioEngine.h"
#include "Core/Localization.h"
#include "Renderer/Renderer2D.h"
#include "Renderer/Font.h"
#include "Renderer/ShaderLibrary.h"
#include "Systems/ParticleSystem.h"
#include "Systems/Particles3D.h"
#include "Systems/AudioSources.h"
#include "SceneRender/SubViewports.h"
#include "Systems/Persist.h"
#include "Editor/App/Selection.h"
#include "Scene/Reflection/JsonFields.h"
#include <imgui_internal.h>   // ImGuiItemFlags_MixedValue (çoklu seçim)
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

using EditorUI::Icon;
using EditorUI::Property;

namespace {

bool InputTextStd(const char* label, std::string& s, size_t cap = 256) {
    static char buf[512];
    const size_t n = s.size() < cap - 1 ? s.size() : cap - 1;
    std::memcpy(buf, s.c_str(), n); buf[n] = '\0';
    if (ImGui::InputText(label, buf, cap)) { s = buf; return true; }
    return false;
}

bool InputTextMultilineStd(const char* label, std::string& s, ImVec2 size, size_t cap = 2048) {
    static char buf[2048];
    const size_t n = s.size() < cap - 1 ? s.size() : cap - 1;
    std::memcpy(buf, s.c_str(), n); buf[n] = '\0';
    if (ImGui::InputTextMultiline(label, buf, cap, size)) { s = buf; return true; }
    return false;
}

// Çizim katmanı maskesi (0..15): iki sıra küçük düğme; açık olan renkli.
bool layerMaskField(const char* id, std::uint16_t& mask) {
    bool changed = false;
    ImGui::PushID(id);
    const float w = (ImGui::GetContentRegionAvail().x - 7.f * 3.f) / 8.f;
    // Dar yongada iki basamaklı numara ("10".."15") yatay iç boşluğa kırpılıyordu.
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, ImGui::GetStyle().FramePadding.y));
    for (int i = 0; i < 16; ++i) {
        if (i % 8 != 0) ImGui::SameLine(0.f, 3.f);
        bool on = (mask >> i) & 1u;
        char label[8];
        std::snprintf(label, sizeof(label), "%d", i);
        ImGui::PushID(i);
        if (EditorUI::ToggleChip(label, &on, w)) {
            mask = static_cast<std::uint16_t>(on ? (mask | (1u << i)) : (mask & ~(1u << i)));
            changed = true;
        }
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}

void drawEmptyState(Icon icon, const char* title, const char* line1, const char* line2) {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x <= 1.f || avail.y <= 1.f) return;
    const auto& pal = EditorTheme::pal();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float top = origin.y + std::max(10.f, (avail.y - 116.f) * 0.40f);
    const ImVec2 center(origin.x + avail.x * 0.5f, top + 27.f);
    EditorUI::DrawIcon(dl, icon, center, 12.f, EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.bg0, 0.25f)), 1.4f);
    auto centered = [&](const char* text, float y, ImU32 color) {
        const ImVec2 size = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2(origin.x + std::max(0.f, (avail.x - size.x) * 0.5f), y), color, text);
    };
    centered(title, top + 61.f, EditorTheme::U32(pal.text));
    centered(line1, top + 83.f, EditorTheme::U32(pal.textDim));
    centered(line2, top + 101.f, EditorTheme::U32(pal.textDim));
}

// Görsel yolu değişince dokuyu yükler; yol boşsa (Yok) beyaz dokuya döner.
void reloadTexture(const std::string& path, unsigned int& texID, bool whiteWhenEmpty) {
    if (path.empty()) {
        texID = whiteWhenEmpty ? Renderer2D::getWhiteTextureID() : 0u;
        return;
    }
    const unsigned int id = AssetManager::hasTexture(path) ? AssetManager::getTexture(path)
                                                           : AssetManager::loadTexture(path);
    if (id) texID = id;
}

void reloadFont(TextComponent& tx) {
    if (tx.fontPath.empty()) { tx.font = nullptr; return; }
    Font* f = AssetManager::getFont(tx.fontPath, tx.fontSize);
    if (!f) f = AssetManager::loadFont(tx.fontPath, tx.fontSize);
    tx.font = f;
}

// ── Çarpışma katmanları ─────────────────────────────────────────────────────
// category = "ben hangi katmandayım", mask = "hangi katmanlarla çarpışırım".
// 16 katmanın hepsi, projenin verdiği adlarla (Ayarlar > Fizik katmanları).
void drawCollisionLayers(const PhysicsLayerSettings& names, std::uint16_t& category,
                         std::uint16_t& mask, const std::function<void()>& onEditLayers) {
    if (!ImGui::TreeNodeEx(tr("Çarpışma katmanları"), ImGuiTreeNodeFlags_SpanAvailWidth)) return;
    const auto& pal = EditorTheme::pal();
    auto grid = [&](const char* title, const char* hint, std::uint16_t& bits, int idBase) {
        ImGui::TextUnformatted(title);
        ImGui::SameLine();
        ImGui::TextColored(pal.textDim, "%s", hint);
        constexpr int kColumns = 4;
        const float gap = 4.f;
        const float cell = (ImGui::GetContentRegionAvail().x - gap * (kColumns - 1)) / kColumns;
        for (int i = 0; i < kCollisionLayerCount; ++i) {
            const std::uint16_t bit = static_cast<std::uint16_t>(1u << i);
            bool on = (bits & bit) != 0;
            ImGui::PushID(idBase + i);
            const std::string label = names.displayName(i);
            if (EditorUI::ToggleChip(label.c_str(), &on, cell))
                bits = on ? static_cast<std::uint16_t>(bits | bit)
                          : static_cast<std::uint16_t>(bits & ~bit);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(tr("Katman %d: %s"), i + 1, label.c_str());
            ImGui::PopID();
            if ((i % kColumns) != kColumns - 1) ImGui::SameLine(0.f, gap);
        }
    };
    grid(tr("Katmanı"), tr("(bu nesne hangi katmanda)"), category, 0);
    ImGui::Spacing();
    grid(tr("Çarpışır"), tr("(hangi katmanlara çarpar)"), mask, 100);
    ImGui::Spacing();
    const float third = (ImGui::GetContentRegionAvail().x - 8.f) / 3.f;
    if (ImGui::Button(tr("Hepsiyle"), ImVec2(third, 0.f))) mask = CollisionLayer::All;
    ImGui::SameLine(0.f, 4.f);
    if (ImGui::Button(tr("Hiçbiriyle"), ImVec2(third, 0.f))) mask = 0;
    ImGui::SameLine(0.f, 4.f);
    if (ImGui::Button(tr("Adlandır..."), ImVec2(third, 0.f)) && onEditLayers) onEditLayers();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip(tr("Katman adları projeye aittir: Ayarlar > Fizik katmanları."));
    ImGui::TreePop();
}

// ── Arayüz (UI) kart yardımcıları ───────────────────────────────────────────
bool alignCombo(const char* id, UIAlign& a, const char* begin, const char* center, const char* end) {
    const char* names[3] = { begin, center, end };
    bool changed = false;
    if (EditorUI::BeginCombo(id, names[static_cast<int>(a)])) {
        for (int i = 0; i < 3; ++i)
            if (ImGui::Selectable(names[i], static_cast<int>(a) == i)) {
                a = static_cast<UIAlign>(i);
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

void styleFields(const char* id, UIStyle& st) {
    ImGui::PushID(id);
    Property(tr("Renk"));          EditorUI::ColorField("##c", &st.color.x);
    Property(tr("Çerçeve rengi")); EditorUI::ColorField("##bc", &st.borderColor.x);
    Property(tr("Çerçeve"));       ImGui::DragFloat("##bw", &st.borderWidth, 0.1f, 0.f, 32.f, tr("%.1f px"));
    Property(tr("Köşe"));          ImGui::DragFloat("##cr", &st.cornerRadius, 0.25f, 0.f, 200.f, tr("%.0f px"));
    Property(tr("Resim"), tr("Seçilirse zemin bu resimdir (renkle çarpılır).\n"
                      "9 dilim payları köşelerin gerilmeden kalmasını sağlar."));
    if (EditorUI::AssetField("##tex", st.texturePath, EditorUI::AssetKind::Image, tr("Yok")))
        st.textureID = 0;   // çizici yeniden yükler
    if (!st.texturePath.empty()) {
        Property(tr("9 dilim"), tr("Paylar resim pikseli: sol, alt, sağ, üst."));
        ImGui::DragFloat4("##slice", &st.slice.x, 0.5f, 0.f, 4096.f, "%.0f");
    }
    ImGui::PopID();
}

void fontFields(std::string& path, float& size, glm::vec4& color) {
    Property(tr("Font"));
    EditorUI::AssetField("##font", path, EditorUI::AssetKind::Font, tr("Font seç"));
    Property(tr("Punto"));
    ImGui::DragFloat("##fsize", &size, 0.5f, 6.f, 256.f, "%.0f");
    Property(tr("Yazı rengi"));
    EditorUI::ColorField("##tcol", &color.x);
}

// Hazır yerleşim (Godot "Layout"): boyut korunur, kutu ekran kenarından 16 birim içeride.
// Konum seçici karosu: küçük bir ekran çerçevesi ve içinde kutunun yeri
// (area: 0..1, sol alt köken). Hazır konum listeleri bu karolardan ızgaradır.
bool anchorTile(const char* id, const glm::vec4& area, bool selected, const char* tip) {
    const auto& pal = EditorTheme::pal();
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(46.f, 34.f));
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(mn, mx, EditorTheme::U32(selected ? EditorTheme::alpha(pal.accent, 0.18f)
                                                        : (hovered ? pal.bg3 : pal.bg1)), 5.f);
    if (selected) dl->AddRect(mn, mx, EditorTheme::U32(pal.accent), EditorTheme::kRadius, 0, 1.5f);
    const ImVec2 a(mn.x + 8.f, mn.y + 7.f), b(mx.x - 8.f, mx.y - 7.f);
    dl->AddRect(a, b, EditorTheme::U32(hovered || selected ? pal.text : pal.textDim), 2.f);
    const float fw = b.x - a.x, fh = b.y - a.y;
    dl->AddRectFilled(ImVec2(a.x + area.x * fw, b.y - area.w * fh), ImVec2(a.x + area.z * fw, b.y - area.y * fh),
                      EditorTheme::U32(pal.accent), 1.5f);
    if (hovered) ImGui::SetTooltip("%s", tip);
    return clicked;
}

// Ekranın bir noktasına tutunan kutunun karodaki yeri.
glm::vec4 pointArea(glm::vec2 at) {
    constexpr float k = 0.38f;
    const glm::vec2 lo = at * (1.f - k);
    return { lo.x, lo.y, lo.x + k, lo.y + k };
}

void applyUIPreset(UIRectComponent& r, int preset) {
    glm::vec2 size = r.rectMax - r.rectMin;
    if (size.x <= 0.f || size.y <= 0.f) size = glm::max(r.offsetMax - r.offsetMin, glm::vec2(40.f));
    constexpr float m = 16.f;
    const glm::vec2 points[9] = { { 0.f, 1.f }, { 0.5f, 1.f }, { 1.f, 1.f },
                                  { 0.f, 0.5f }, { 0.5f, 0.5f }, { 1.f, 0.5f },
                                  { 0.f, 0.f }, { 0.5f, 0.f }, { 1.f, 0.f } };
    if (preset < 9) {
        const glm::vec2 a = points[preset];
        auto off = [&](float an, float half) { return an == 0.f ? m + half : (an == 1.f ? -m - half : 0.f); };
        r.setAnchored(a, size, { off(a.x, size.x * 0.5f), off(a.y, size.y * 0.5f) });
        return;
    }
    switch (preset) {
    case 9:  r.setFullRect(); break;
    case 10: r.anchorMin = { 0.f, 1.f }; r.anchorMax = { 1.f, 1.f };
             r.offsetMin = { 0.f, -size.y }; r.offsetMax = { 0.f, 0.f }; break;
    case 11: r.anchorMin = { 0.f, 0.f }; r.anchorMax = { 1.f, 0.f };
             r.offsetMin = { 0.f, 0.f }; r.offsetMax = { 0.f, size.y }; break;
    case 12: r.anchorMin = { 0.f, 0.f }; r.anchorMax = { 0.f, 1.f };
             r.offsetMin = { 0.f, 0.f }; r.offsetMax = { size.x, 0.f }; break;
    case 13: r.anchorMin = { 1.f, 0.f }; r.anchorMax = { 1.f, 1.f };
             r.offsetMin = { -size.x, 0.f }; r.offsetMax = { 0.f, 0.f }; break;
    default: break;
    }
}

// Arayüz bileşeni eklenince kutusu da olsun (yoksa verilen boyutta, ortada).
UIRectComponent& ensureUIRect(entt::registry& r, entt::entity x, glm::vec2 size,
                              UIMouseFilter filter = UIMouseFilter::Stop) {
    if (auto* existing = r.try_get<UIRectComponent>(x)) return *existing;
    auto& rect = r.emplace<UIRectComponent>(x);
    rect.setAnchored({ 0.5f, 0.5f }, size);
    rect.mouseFilter = filter;
    return rect;
}

// Bileşen kartı: başlık + (açıksa) özellik ızgarası. Kaldırma istenirse
// bileşen, kart çizildikten SONRA silinir.
struct NoFooter { template <typename T> void operator()(T&) const {} };

// footer: özellik ızgarasının ALTINDA, kartın tam genişliğinde çizilen ek
// içerik (ör. çarpışma katmanları).
template <typename T, typename Body, typename Footer = NoFooter>
void componentCard(entt::registry& reg, entt::entity e, const char* id, Icon icon,
                   const char* title, bool removable, Body&& body, Footer footer = {}) {
    if (!reg.all_of<T>(e)) return;
    // Görsel doğrulama: CROWENGINE_EDITOR_FOCUS=card-<id> (ör. card-joint3d) kartı görünür yapar.
    static const std::string focusCard = [] {
        const char* focus = std::getenv("CROWENGINE_EDITOR_FOCUS");
        const std::string f = focus ? focus : "";
        return f.rfind("card-", 0) == 0 ? f.substr(5) : std::string();
    }();
    static bool focusPending = true;
    if (focusPending && !focusCard.empty() && focusCard == id && ImGui::GetFrameCount() > 10) {
        ImGui::SetScrollHereY(0.f);
        focusPending = false;
    }
    bool remove = false;
    const bool open = EditorUI::ComponentHeader(id, icon, title, removable ? &remove : nullptr);
    ImGui::PushID(id);
    // Açılınca içerik birkaç piksel aşağıdan kayarak ve belirerek gelir.
    const float reveal = EditorAnim::smoothstep(EditorAnim::toggle(ImGui::GetID("##reveal"), open, 14.f));
    if (open) {
        if (reveal < 0.999f) ImGui::Dummy(ImVec2(0.f, (1.f - reveal) * 10.f));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (0.15f + 0.85f * reveal));
        if (EditorUI::BeginProperties("##props")) {
            body(reg.get<T>(e));
            EditorUI::EndProperties();
        }
        footer(reg.get<T>(e));
        ImGui::PopStyleVar();
        ImGui::Spacing();
    }
    ImGui::PopID();
    if (remove) reg.remove<T>(e);
}

// Kayıtlı bileşenin kartı: başlık ve simge bileşen kaydından (ComponentInfo).
template <typename T, typename Body, typename Footer = NoFooter>
void componentCard(entt::registry& reg, entt::entity e, const char* id, bool removable,
                   Body&& body, Footer footer = {}) {
    if (!reg.all_of<T>(e)) return;
    const ComponentInfo* info = ComponentRegistry::find<T>();
    componentCard<T>(reg, e, id, info ? ComponentIcons::of(*info) : Icon::Box,
                     info ? tr(info->name.c_str()) : id, removable, std::forward<Body>(body), footer);
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════

namespace {
// ── Sprite klipleri (C0-2): adlı kare dizileri ve ızgara üstünden kare seçici ──
// Karenin palet görselindeki UV'si: dokular dikey çevrik yüklenir, widget'ın
// üstünde görselin üstü görünsün diye v ters verilir (tilemap paleti gibi).
void frameImageUV(const SpriteAnimationComponent& an, int frame, ImVec2& uv0, ImVec2& uv1,
                  const SpriteComponent* sprite = nullptr) {
    glm::vec2 offset, size;
    // Izgaranın her hücresinde bütün klipleri kopyalama.
    SpriteAnimationComponent sized;
    sized.columns = an.columns;
    sized.rows = an.rows;
    sized.margin = an.margin;
    sized.spacing = an.spacing;
    sized.sheetSize = an.sheetSize;
    if (sprite) SpriteAnimationSystem::syncSheetSize(sized, *sprite);
    sized.frameUV(frame, offset, size);
    uv0 = ImVec2(offset.x, offset.y + size.y);
    uv1 = ImVec2(offset.x + size.x, offset.y);
}

std::string uniqueClipName(const SpriteAnimationComponent& an) {
    for (int i = 1;; ++i) {
        const std::string name = i == 1 ? "klip" : "klip" + std::to_string(i);
        if (!an.findClip(name)) return name;
    }
}

// Kartın altında: klip çipleri, seçili klibin ayarları, önizleme ve kare ızgarası.
// Tık kareyi ekler/çıkarır, Shift+tık son kareden tıklanana kadar aralık ekler.
void spriteClipsEditor(entt::registry& reg, entt::entity e, SpriteAnimationComponent& an) {
    static entt::entity s_entity = entt::null;
    static int s_selected = -1;
    if (s_entity != e) { s_entity = e; s_selected = an.clips.empty() ? -1 : 0; }
    if (s_selected >= static_cast<int>(an.clips.size())) s_selected = static_cast<int>(an.clips.size()) - 1;

    ImGui::Spacing();
    ImGui::TextDisabled(tr("Klipler"));
    for (int i = 0; i < static_cast<int>(an.clips.size()); ++i) {
        ImGui::PushID(i);
        bool on = i == s_selected;
        const std::string label = an.clips[i].name.empty() ? tr("(adsız)") : an.clips[i].name;
        if (i > 0) ImGui::SameLine(0.f, 4.f);
        if (EditorUI::ToggleChip(label.c_str(), &on, ImGui::CalcTextSize(label.c_str()).x + 24.f))
            s_selected = on ? i : -1;
        ImGui::PopID();
    }
    if (!an.clips.empty()) ImGui::SameLine(0.f, 4.f);
    if (ImGui::Button(tr("+ Klip"))) {
        SpriteClip clip;
        clip.name = uniqueClipName(an);
        clip.fps = an.fps;
        an.clips.push_back(clip);
        if (an.clip.empty()) an.clip = clip.name;   // ilk klip başlangıç klibi olur
        s_selected = static_cast<int>(an.clips.size()) - 1;
    }
    if (an.clips.empty()) {
        ImGui::TextWrapped(tr("Bekleme, koşu, zıplama gibi kare dizilerine ad verin; script'ten "
                           "playFrames(\"kos\") ile oynatılır."));
        return;
    }
    if (s_selected < 0) return;

    SpriteClip& clip = an.clips[static_cast<std::size_t>(s_selected)];
    bool removeClip = false;
    if (EditorUI::BeginProperties("##clipprops")) {
        EditorUI::Property(tr("Ad"));
        char name[64];
        std::snprintf(name, sizeof(name), "%s", clip.name.c_str());
        if (ImGui::InputText("##clipname", name, sizeof(name)) && name[0] && !an.findClip(name)) {
            if (an.clip == clip.name) an.clip = name;
            clip.name = name;
        }
        EditorUI::Property(tr("Hız"));
        ImGui::DragFloat("##clipfps", &clip.fps, 0.5f, 0.f, 120.f, tr("%.0f kare/sn"));
        EditorUI::Property(tr("Döngü"));
        ImGui::Checkbox("##cliploop", &clip.loop);
        EditorUI::Property(tr("Kareler"), tr("Aşağıdaki ızgarada tık: ekle/çıkar, Shift+tık: aralık ekle."));
        std::string list;
        for (std::size_t i = 0; i < clip.frames.size() && i < 12; ++i)
            list += (i ? ", " : "") + std::to_string(clip.frames[i]);
        if (clip.frames.size() > 12) list += ", …";
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(clip.frames.empty() ? tr("yok") : list.c_str());
        // Önizleme: klip editörde kendi hızıyla döner.
        const SpriteComponent* sprite = reg.try_get<SpriteComponent>(e);
        if (sprite && sprite->textureID && !clip.frames.empty()) {
            EditorUI::Property(tr("Önizleme"));
            const std::size_t n = clip.frames.size();
            const auto i = SpriteSheet::previewIndex(n, clip.fps, clip.loop, ImGui::GetTime());
            ImVec2 uv0, uv1;
            frameImageUV(an, clip.frames[i], uv0, uv1, sprite);
            ImGui::Image((ImTextureID)ImGuiBackend::textureId(sprite->textureID), ImVec2(56.f, 56.f), uv0, uv1);
        }
        EditorUI::Property("");
        if (ImGui::Button(tr("Kareleri temizle"))) clip.frames.clear();
        ImGui::SameLine();
        if (ImGui::Button(tr("Klibi sil"))) removeClip = true;
        EditorUI::EndProperties();
    }
    if (removeClip) {
        if (an.clip == clip.name) an.clip.clear();
        an.clips.erase(an.clips.begin() + s_selected);
        s_selected = an.clips.empty() ? -1 : 0;
        if (an.clip.empty() && !an.clips.empty()) an.clip = an.clips.front().name;
        return;
    }

    // ── Kare ızgarası ──
    const SpriteComponent* sprite = reg.try_get<SpriteComponent>(e);
    if (!sprite || !sprite->textureID) {
        ImGui::TextDisabled(tr("Kare seçmek için Sprite'a sayfa görseli verin."));
        return;
    }
    const int cols = std::max(1, an.columns), total = std::min(256, an.sheetFrameCount());
    const float gap = ImGui::GetStyle().ItemSpacing.x * 0.5f;
    const float avail = ImGui::GetContentRegionAvail().x;
    // Sayfanın sütunları sığıyorsa sayfa düzeni korunur, sığmıyorsa satır kayar.
    const float cell = std::clamp((avail - gap * (cols - 1)) / cols, 32.f, 72.f);
    const int perRow = std::max(1, std::min(cols, static_cast<int>((avail + gap) / (cell + gap))));
    const ImTextureID tex = (ImTextureID)ImGuiBackend::textureId(sprite->textureID);
    const auto& pal = EditorTheme::pal();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.f, 1.f));
    for (int f = 0; f < total; ++f) {
        if (f % perRow) ImGui::SameLine();
        ImGui::PushID(f);
        ImVec2 uv0, uv1;
        frameImageUV(an, f, uv0, uv1, sprite);
        const auto at = std::find(clip.frames.begin(), clip.frames.end(), f);
        const bool used = at != clip.frames.end();
        if (ImGui::ImageButton("##frame", tex, ImVec2(cell, cell), uv0, uv1)) {
            if (ImGui::GetIO().KeyShift && !clip.frames.empty()) {
                const int from = std::clamp(clip.frames.back(), 0, total - 1);
                for (int k = from; k != f;) {
                    k += f > from ? 1 : -1;
                    clip.frames.push_back(k);
                }
            } else if (used) {
                clip.frames.erase(std::remove(clip.frames.begin(), clip.frames.end(), f), clip.frames.end());
            } else {
                clip.frames.push_back(f);
            }
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Kare %d"), f);
        if (used) {
            // Sıra numarası (ilk geçtiği yer) ve vurgulu çerçeve.
            const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
            dl->AddRect(mn, mx, EditorTheme::U32(pal.accent), 3.f, 0, 2.f);
            char order[8];
            std::snprintf(order, sizeof(order), "%d", static_cast<int>(at - clip.frames.begin()) + 1);
            const ImVec2 ts = ImGui::CalcTextSize(order);
            dl->AddRectFilled(mn, ImVec2(mn.x + ts.x + 6.f, mn.y + ts.y + 2.f), EditorTheme::U32(pal.accent), 3.f);
            dl->AddText(ImVec2(mn.x + 3.f, mn.y + 1.f), EditorTheme::U32(pal.bg0), order);
        }
        ImGui::PopID();
    }
    ImGui::PopStyleVar(2);
}

// ── Malzeme alanları (Sprite, Parçacık, Tilemap ortak) ─────────────────────
void BlendField(const char* id, BlendMode& mode) {
    static const char* const kNames[] = { "Normal", "Toplama (ışık, ateş)", "Çıkarma (karartma)",
                                          "Çarpma (gölge, renk)" };
    const int current = std::clamp(static_cast<int>(mode), 0, 3);
    if (EditorUI::BeginCombo(id, tr(kNames[current]))) {
        for (int i = 0; i < 4; ++i)
            if (ImGui::Selectable(tr(kNames[i]), i == current))
                mode = static_cast<BlendMode>(i);
        ImGui::EndCombo();
    }
}

void FilterField(const char* id, SamplerFilter& filter) {
    static const char* const kNames[] = { "Doku", "Keskin", "Yumuşak" };
    const int picked = EditorUI::Segmented(id, kNames, 3, static_cast<int>(filter));
    if (picked >= 0) filter = static_cast<SamplerFilter>(picked);
}

// RGB renk (saydamlıksız) — ColorField RGBA çalışır; alfa 1'de tutulur.
void ColorField3(const char* id, glm::vec3& rgb) {
    float c[4] = { rgb.r, rgb.g, rgb.b, 1.f };
    if (EditorUI::ColorField(id, c)) rgb = { c[0], c[1], c[2] };
}

// Yerel nokta listesi (çokgen, çizgi, engelleyici): satır başına X/Y + sil;
// altta "Nokta ekle". minPoints'in altına inilemez.
void PointsField(std::vector<glm::vec2>& points, size_t minPoints) {
    int removeAt = -1;
    const float h = ImGui::GetFrameHeight();
    for (std::size_t i = 0; i < points.size(); ++i) {
        char label[24];
        std::snprintf(label, sizeof(label), tr("Nokta %zu"), i + 1);
        Property(label);
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x - h - 4.f);
        EditorUI::DragVec2("##pt", &points[i].x, 1.f);
        ImGui::PopItemWidth();
        ImGui::SameLine(0.f, 4.f);
        if (EditorUI::ToolButton("##del", Icon::Trash, false, points.size() > minPoints,
                                 tr("Noktayı sil"), ImVec2(h, h)))
            removeAt = static_cast<int>(i);
        ImGui::PopID();
    }
    if (removeAt >= 0) points.erase(points.begin() + removeAt);
    Property("");
    if (ImGui::Button(tr("+  Nokta ekle"), ImVec2(-FLT_MIN, 0.f))) {
        const glm::vec2 last = points.empty() ? glm::vec2(0.f) : points.back();
        points.push_back(last + glm::vec2(16.f, 0.f));
    }
}

// ── Shader materyali ───────────────────────────────────────────────────────
// "hiz_carpani" → "Hiz carpani": uniform adları etiket olarak okunur kalsın.
// "moveSpeed" → "Move speed", "hiz_carpani" → "Hiz carpani".
std::string paramLabel(const std::string& name) {
    std::string label;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if (c == '_') { label += ' '; continue; }
        const bool upper = c >= 'A' && c <= 'Z';
        if (upper && i > 0 && name[i - 1] >= 'a' && name[i - 1] <= 'z') {
            label += ' ';
            label += static_cast<char>(c - 'A' + 'a');
            continue;
        }
        label += c;
    }
    if (!label.empty() && label[0] >= 'a' && label[0] <= 'z')
        label[0] = static_cast<char>(label[0] - 'a' + 'A');
    return label;
}

const char* paramTypeName(ShaderParamType type) {
    switch (type) {
    case ShaderParamType::Vec2:    return "vec2";
    case ShaderParamType::Vec3:    return "vec3";
    case ShaderParamType::Vec4:    return "vec4";
    case ShaderParamType::Int:     return "int";
    case ShaderParamType::Bool:    return "bool";
    case ShaderParamType::Sampler: return "sampler2D";
    default:                       return "float";
    }
}

// Proje kökünde shaders/ altına şablondan yeni bir .shader yazar (ad çakışmaz).
std::string createShaderFile() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories("shaders", ec);
    for (int i = 1; i < 1000; ++i) {
        const std::string name = i == 1 ? "shaders/yeni_shader.shader"
                                        : "shaders/yeni_shader_" + std::to_string(i) + ".shader";
        if (fs::exists(name, ec)) continue;
        std::ofstream file(name, std::ios::binary);
        file << ShaderCompiler::newShaderTemplate();
        return file ? name : std::string();
    }
    return {};
}

// Uniform satırının sonundaki açıklama ("uniform float hiz = 2.0;  // sn başına")
// ipucunda gösterilir (C2.11). Shader yeniden derlendikçe dosyadan okunur.
const std::unordered_map<std::string, std::string>& uniformNotes(const ShaderLibrary::Shader& sh) {
    struct Cached { std::uint64_t version = ~0ull; std::unordered_map<std::string, std::string> notes; };
    static std::unordered_map<std::string, Cached> cache;
    Cached& entry = cache[sh.path];
    if (entry.version == sh.version) return entry.notes;
    entry.version = sh.version;
    entry.notes.clear();
    std::string text;
    if (!FileUtil::readFile(std::filesystem::u8path(sh.path), text)) return entry.notes;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(start, end - start);
        start = end + 1;
        const std::size_t first = line.find_first_not_of(" \t");
        const std::size_t comment = line.find("//");
        if (first == std::string::npos || line.compare(first, 8, "uniform ") != 0 || comment == std::string::npos) continue;
        // "uniform <tür> <ad> [: ipucu] [= değer];" → ad, türden sonraki ilk sözcük
        std::size_t p = line.find_first_not_of(' ', first + 8);
        p = line.find(' ', p);
        if (p == std::string::npos || p > comment) continue;
        p = line.find_first_not_of(' ', p);
        const std::size_t nameEnd = line.find_first_of(" :=;", p);
        if (nameEnd == std::string::npos || nameEnd > comment) continue;
        std::string note = line.substr(comment + 2);
        note.erase(0, note.find_first_not_of(' '));
        if (!note.empty()) entry.notes[line.substr(p, nameEnd - p)] = note;
    }
    return entry.notes;
}

// Hazır efekt galerisi (C2.11): kategoriler ve iki sütunlu kartlar. Seçilen
// efektin kimliği picked'e yazılır.
bool ShaderGalleryGrid(std::string& picked) {
    const auto& pal = EditorTheme::pal();
    const float width = 520.f;
    const float cardW = (width - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    const float lineH = ImGui::GetTextLineHeight();
    const float cardH = lineH * 2.f + 18.f;
    bool clicked = false;
    std::string category;
    int column = 0;
    for (const ShaderGallery::Effect& e : ShaderGallery::effects()) {
        if (category != e.category) {
            category = e.category;
            column = 0;
            ImGui::Dummy(ImVec2(0.f, 2.f));
            ImGui::TextColored(pal.textDim, "%s", tr(e.category));
        }
        if (column == 1) ImGui::SameLine();
        ImGui::PushID(e.id);
        if (ImGui::Selectable("##fx", false, 0, ImVec2(cardW, cardH))) {
            picked = e.id;
            clicked = true;
        }
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRect(mn, mx, EditorTheme::U32(ImGui::IsItemHovered() ? pal.accent : pal.border), EditorTheme::kRadius);
        dl->AddText(ImVec2(mn.x + 10.f, mn.y + 7.f), EditorTheme::U32(pal.text), tr(e.title));
        if (e.noise) {
            const char* tag = tr("gürültü");
            const ImVec2 ts = ImGui::CalcTextSize(tag);
            dl->AddText(ImVec2(mx.x - ts.x - 10.f, mn.y + 7.f), EditorTheme::U32(pal.textDim), tag);
        }
        dl->PushClipRect(ImVec2(mn.x + 10.f, mn.y), ImVec2(mx.x - 8.f, mx.y), true);
        dl->AddText(ImVec2(mn.x + 10.f, mn.y + 9.f + lineH), EditorTheme::U32(pal.textDim), tr(e.description));
        dl->PopClipRect();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", tr(e.description));
        ImGui::PopID();
        column = 1 - column;
    }
    return clicked;
}

// Seçilen hazır efekti projeye yazıp materyale bağlar.
void applyGalleryEffect(ShaderMaterialComponent& m, const std::string& id) {
    const ShaderGallery::Effect* effect = ShaderGallery::find(id);
    if (!effect) return;
    std::error_code ec;
    ShaderGallery::Installed installed;
    std::string error;
    if (!ShaderGallery::install(std::filesystem::current_path(ec), *effect, installed, &error)) {
        LOG_WARN("Hazır efekt eklenemedi: " << error);
        return;
    }
    m.setShader(installed.shaderPath);
    if (!installed.noisePath.empty()) m.setTexture("gurultu", installed.noisePath);
}

// Shader'ın uniform'larından otomatik alanlar: ipucuna göre kaydırıcı, renk
// seçici, onay kutusu ya da doku seçici. Sağdaki düğme varsayılana döndürür.
void ShaderParamsField(ShaderMaterialComponent& m, const ShaderLibrary::Shader& sh) {
    const float h = ImGui::GetFrameHeight();
    const auto& notes = uniformNotes(sh);
    bool anyOverridden = false;
    for (const ShaderParam& p : sh.info.params) {
        ImGui::PushID(p.name.c_str());
        const bool isTexture = p.type == ShaderParamType::Sampler;
        const auto it = m.params.find(p.name);
        const bool overridden = isTexture ? m.textures.count(p.name) > 0 : it != m.params.end();
        anyOverridden |= overridden;
        std::string tip;
        if (const auto note = notes.find(p.name); note != notes.end()) tip = note->second + "\n\n";
        tip += std::string(paramTypeName(p.type)) + " " + p.name;
        if (p.hint == ShaderParamHint::Range) {
            char range[64];
            std::snprintf(range, sizeof(range), tr("\naralık %g … %g"), p.rangeMin, p.rangeMax);
            tip += range;
        }
        const std::string label = paramLabel(p.name);
        EditorUI::Property(label.c_str(), tip.c_str());

        const float rowX = ImGui::GetCursorPosX();
        const float avail = ImGui::GetContentRegionAvail().x;
        const float fieldW = avail - h - 4.f;
        // Property() alanı satırın tamamına yayar; düğmeye yer bırak.
        ImGui::SetNextItemWidth(fieldW);
        glm::vec4 v = it != m.params.end() ? it->second : p.defaultValue;
        bool changed = false;
        switch (p.type) {
        case ShaderParamType::Float:
            if (p.hint == ShaderParamHint::Range) {
                changed = EditorUI::SliderFloat("##v", &v.x, p.rangeMin, p.rangeMax, "%.3f");
                if (changed && p.rangeStep > 0.f)
                    v.x = p.rangeMin + std::round((v.x - p.rangeMin) / p.rangeStep) * p.rangeStep;
            } else {
                changed = ImGui::DragFloat("##v", &v.x, 0.01f, 0.f, 0.f, "%.3f");
            }
            break;
        case ShaderParamType::Int: {
            int i = static_cast<int>(std::lround(v.x));
            changed = p.hint == ShaderParamHint::Range
                          ? EditorUI::SliderInt("##v", &i, static_cast<int>(p.rangeMin),
                                                static_cast<int>(p.rangeMax))
                          : ImGui::DragInt("##v", &i, 0.2f);
            v.x = static_cast<float>(i);
            break;
        }
        case ShaderParamType::Bool: {
            bool b = v.x > 0.5f;
            if (ImGui::Checkbox("##v", &b)) {
                v.x = b ? 1.f : 0.f;
                changed = true;
            }
            break;
        }
        case ShaderParamType::Vec2:
            changed = EditorUI::DragVec2("##v", &v.x, 0.01f, 0.f, 0.f, "%.2f");
            break;
        case ShaderParamType::Vec3:
            if (p.hint == ShaderParamHint::Color) {
                float c[4] = { v.x, v.y, v.z, 1.f };
                if (EditorUI::ColorField("##v", c, fieldW)) {
                    v = { c[0], c[1], c[2], 0.f };
                    changed = true;
                }
            } else {
                changed = ImGui::DragFloat3("##v", &v.x, 0.01f, 0.f, 0.f, "%.2f");
            }
            break;
        case ShaderParamType::Vec4:
            changed = p.hint == ShaderParamHint::Color
                          ? EditorUI::ColorField("##v", &v.x, fieldW)
                          : ImGui::DragFloat4("##v", &v.x, 0.01f, 0.f, 0.f, "%.2f");
            break;
        case ShaderParamType::Sampler: {
            if (p.screen) {   // hint_screen_texture: motor doldurur
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled(tr("Ekranın kopyası (otomatik)"));
                break;
            }
            const auto tex = m.textures.find(p.name);
            std::string path = tex != m.textures.end() ? tex->second : std::string();
            const char* empty = p.defaultTexel == glm::vec4(1.f) ? tr("Beyaz (varsayılan)")
                              : p.defaultTexel.a == 0.f          ? tr("Saydam (varsayılan)")
                              : p.defaultTexel.b > 0.9f          ? tr("Düz normal (varsayılan)")
                                                                 : tr("Siyah (varsayılan)");
            if (EditorUI::AssetField("##v", path, EditorUI::AssetKind::Image, empty))
                m.setTexture(p.name, path);
            break;
        }
        }
        const float itemH = ImGui::GetItemRectSize().y;
        ImGui::SameLine(0.f, 0.f);
        ImGui::SetCursorPosX(rowX + avail - h);
        if (itemH > h) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (itemH - h) * 0.5f);
        if (EditorUI::ToolButton("##reset", Icon::Undo, false, overridden, tr("Varsayılana döndür"),
                                 ImVec2(h, h)))
            m.resetParam(p.name);
        else if (changed)
            m.setParam(p.name, v);
        ImGui::PopID();
    }
    if (anyOverridden) {
        EditorUI::Property("");
        if (ImGui::SmallButton(tr("Tümünü varsayılana döndür")))
            for (const ShaderParam& p : sh.info.params) m.resetParam(p.name);
    }
}

void WrapField(const char* id, TextureWrap& wrap) {
    static const char* const kNames[] = { "Kapalı", "Tekrarla", "Aynala" };
    const int picked = EditorUI::Segmented(id, kNames, 3, static_cast<int>(wrap));
    if (picked >= 0) wrap = static_cast<TextureWrap>(picked);
}
} // namespace

void InspectorPanel::draw(Scene* scene, entt::entity& selected,
                          const SceneInspectorInfo* sceneInfo, const Selection* selection) {
    // ── Başlık: + (bileşen ekle) · ⋯ (nesnenin diğer eylemleri) ──────────
    const bool single = scene && selected != entt::null && scene->getRegistry().valid(selected) &&
                        !(selection && selection->multiple());
    EditorUI::BeginPanel("Inspector", nullptr, 0, [&](EditorUI::HeaderActions& a) {
        if (!single) return;
        auto& reg = scene->getRegistry();
        if (a.menu("##insp_more", Icon::More, tr("Nesnenin diğer eylemleri"))) {
            // İşleme modu (C1.1): oyun duraklatılınca (pauseGame) kim çalışır.
            static const char* const kModes[] = { "Ebeveyninki gibi", "Duraklayınca durur", "Her zaman çalışır",
                                                  "Yalnız duraklayınca", "Hiç işlemez (görünür)" };
            const auto* st = reg.try_get<EntityStateComponent>(selected);
            const int mode = st ? static_cast<int>(st->processMode) : 0;
            if (ImGui::BeginMenu(tr("Oyun duraklayınca"))) {
                for (int i = 0; i < 5; ++i)
                    if (ImGui::MenuItem(tr(kModes[i]), nullptr, i == mode))
                        scene->setProcessMode(selected, static_cast<ProcessMode>(i));
                ImGui::EndMenu();
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(tr("Oyun pauseGame() ile duraklatılınca bu nesne çalışsın mı:\n"
                                  "duraklatma menüsü \"Her zaman çalışır\" ya da \"Yalnız duraklayınca\" olur."));
            if (onEntityMenu) {
                ImGui::Separator();
                onEntityMenu();
            }
            a.endMenu();
        }
        const bool readOnly = [&] {
            const auto* inst = reg.try_get<PrefabInstanceComponent>(selected);
            return inst && inst->missing;
        }();
        if (!readOnly && a.icon("##insp_add", Icon::Plus, tr("Bileşen ekle"))) {
            m_openAddMenu = true;
            m_addAnchor = a.lastAnchor();
            m_addFromHeader = true;
        }
    });

    if (!scene) {
        drawEmptyState(Icon::Monitor, tr("Sahne hazır değil"),
                       tr("Bir sahne açıldığında seçimin"), tr("özellikleri burada görünecek."));
        ImGui::End();
        return;
    }
    auto& reg = scene->getRegistry();
    if (selected == entt::null || !reg.valid(selected)) {
        drawScene(*scene, sceneInfo);
        ImGui::End();
        return;
    }
    if (selection && selection->multiple()) {
        drawMulti(*scene, selected, selection->items());
        ImGui::End();
        return;
    }
    const entt::entity e = selected;
    const auto& pal = EditorTheme::pal();

    // ── Kimlik kartı ────────────────────────────────────────────────────
    //  [simge]  Ad ..............................  (anahtar) (göz)
    //           tür · bileşen sayısı
    //           grup çipleri  + grup
    //  Etkin anahtarı ve göz nesnenin iki ayrı hâlidir: kapalı nesne çalışmaz,
    //  gizli nesne yalnız çizilmez. Duraklatma davranışı ⋯ menüsündedir.
    if (auto* tag = reg.try_get<TagComponent>(e)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 cardMin = ImGui::GetCursorScreenPos();
        const float cardW = ImGui::GetContentRegionAvail().x;
        constexpr float pad = 2.f, tile = 38.f;
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);

        const bool enabled = !reg.all_of<EntityStateComponent>(e) || reg.get<EntityStateComponent>(e).enabled;
        const bool visibleSelf = !reg.all_of<EntityStateComponent>(e) || reg.get<EntityStateComponent>(e).visible;
        const float on = EditorAnim::toggle(ImGui::GetID("##id_enabled"), enabled, 14.f);

        // Simge karosu: nesnenin türü; kapalı nesnede soluk.
        const ImVec2 tmin(cardMin.x + pad, cardMin.y + pad);
        // Düz kare karo; etkin nesnenin simgesi ışık renginde.
        dl->AddRectFilled(tmin, ImVec2(tmin.x + tile, tmin.y + tile),
                          EditorTheme::U32(pal.light ? pal.bg2 : pal.bg1), EditorTheme::kRadius);
        EditorUI::DrawIcon(dl, ComponentIcons::forEntity(reg, e), ImVec2(tmin.x + tile * 0.5f, tmin.y + tile * 0.5f),
                           8.f, EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.light ? pal.accentLo : pal.accent, on)), 1.5f);

        // Sağda: etkin anahtarı + göz.
        const float h = ImGui::GetFrameHeight();
        const float rightW = 32.f + 6.f + h;
        const float textX = tmin.x + tile + 10.f;
        const float nameW = std::max(40.f, cardMin.x + cardW - pad - rightW - 8.f - textX);
        ImGui::SetCursorScreenPos(ImVec2(textX - 6.f, tmin.y - 2.f));
        // Ad: çerçevesiz; üzerine gelince ve yazarken alan belirir.
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, EditorTheme::alpha(pal.bg2, 0.8f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, pal.bg2);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f, 3.f));
        ImGui::SetNextItemWidth(nameW + 6.f);
        ImGui::PushFont(EditorUI::StrongFont(), 0.f);   // ad vurgu yüzüyle
        InputTextStd("##name", tag->name);
        ImGui::PopFont();
        const bool nameDone = ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsItemActive())
            ImGui::SetTooltip(tr("Nesnenin adı: script'ten find(\"%s\")"), tag->name.c_str());
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        // Yazma bitince: kardeşte aynı ad varsa numaralanır ("Coin" → "Coin 2").
        if (nameDone) Hierarchy::makeNameUnique(reg, e);

        ImGui::SetCursorScreenPos(ImVec2(cardMin.x + cardW - pad - rightW, tmin.y - 2.f));
        bool enabledEdit = enabled;
        if (EditorUI::Switch("##enabled", &enabledEdit,
                             enabled ? tr("Etkin — kapatınca nesne (ve çocukları) çizilmez, script'i ve\n"
                                       "fiziği durur. Script'ten setEnabled().")
                                     : tr("Kapalı — açmak için tıkla")))
            scene->setEnabled(e, enabledEdit);
        ImGui::SameLine(0.f, 6.f);
        if (EditorUI::ToolButton("##visible", visibleSelf ? Icon::Eye : Icon::EyeOff, !visibleSelf, true,
                                 visibleSelf ? tr("Gizle (yalnız çizim; çalışmaya devam eder)") : tr("Göster"),
                                 ImVec2(h, h)))
            scene->setVisible(e, !visibleSelf);

        // Alt satır: tür ve bileşen sayısı (ya da neden çalışmadığı).
        int components = 0;
        const char* kind = nullptr;
        int kindPriority = 0;
        if (reg.all_of<TransformComponent>(e) && !reg.all_of<UIRectComponent>(e)) ++components;   // Dönüşüm
        for (const ComponentInfo& info : ComponentRegistry::all()) {
            if (info.name.empty() || !info.has || !info.has(reg, e)) continue;
            ++components;
            if (info.iconPriority > kindPriority) { kindPriority = info.iconPriority; kind = info.name.c_str(); }
        }
        if (!kind) kind = components <= 1 ? tr("Boş nesne") : nullptr;
        char sub[160];
        if (!scene->isEnabledInTree(e) && enabled)
            std::snprintf(sub, sizeof(sub), tr("Bir atası kapalı: bu nesne de çalışmaz"));
        else
            std::snprintf(sub, sizeof(sub), tr("%s%s%d bileşen"), kind ? kind : "", kind ? "  ·  " : "", components);
        dl->AddText(ImVec2(textX, tmin.y + tile - ImGui::GetTextLineHeight() + 1.f),
                    EditorTheme::U32(!scene->isEnabledInTree(e) && enabled ? pal.accent2 : pal.textDim), sub);

        // Gruplar: çipler + "+ grup" (tıklayınca yazı alanına dönüşür).
        // Script'ten findAllInGroup("ad"); kamera takibi de grup kabul eder.
        float y = tmin.y + tile + 8.f;
        float x = textX;
        const float maxX = cardMin.x + cardW - pad;
        auto* groups = reg.try_get<GroupComponent>(e);
        std::string removeGroup;
        const float chipH = ImGui::GetTextLineHeight() + 8.f;
        auto place = [&](float w) {
            if (x + w > maxX && x > textX) { x = textX; y += chipH + 4.f; }
            const ImVec2 at(x, y);
            x += w + 4.f;
            return at;
        };
        if (groups) {
            for (const std::string& g : groups->groups) {
                const ImVec2 ts = ImGui::CalcTextSize(g.c_str());
                const float w = ts.x + 30.f;
                const ImVec2 at = place(w);
                ImGui::PushID(g.c_str());
                ImGui::SetCursorScreenPos(at);
                if (ImGui::InvisibleButton("##chip", ImVec2(w, chipH))) removeGroup = g;
                const float hv = EditorAnim::itemHover();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip(tr("Grup: findAllInGroup(\"%s\")\nTıkla: gruptan çıkar"), g.c_str());
                dl->AddRectFilled(at, ImVec2(at.x + w, at.y + chipH),
                                  EditorTheme::U32(EditorTheme::alpha(pal.accent2, 0.14f + 0.10f * hv)), 2.f);
                dl->AddText(ImVec2(at.x + 10.f, at.y + 4.f), EditorTheme::U32(EditorTheme::mix(pal.text, pal.accent2, 0.4f)),
                            g.c_str());
                EditorUI::DrawIcon(dl, Icon::Close, ImVec2(at.x + w - 11.f, at.y + chipH * 0.5f), 3.5f,
                                   EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.text, hv)), 1.4f);
                ImGui::PopID();
            }
        }
        if (!removeGroup.empty()) groups->remove(removeGroup);
        {
            const ImGuiID addKey = ImGui::GetID("##group_adding");
            ImGuiStorage* store = ImGui::GetStateStorage();
            const bool adding = store->GetBool(addKey, false);
            if (adding) {
                const ImVec2 at = place(std::min(160.f, maxX - textX));
                ImGui::SetCursorScreenPos(at);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.f, 4.f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, EditorTheme::kRadius);
                ImGui::SetNextItemWidth(std::min(160.f, maxX - at.x));
                if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
                const bool submit = ImGui::InputTextWithHint("##group", tr("grup adı"), m_newGroup, sizeof(m_newGroup),
                                                             ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopStyleVar(2);
                if (submit && m_newGroup[0] != '\0') {
                    reg.get_or_emplace<GroupComponent>(e).add(m_newGroup);
                    m_newGroup[0] = '\0';
                    store->SetBool(addKey, false);
                } else if (ImGui::IsItemDeactivated()) {
                    m_newGroup[0] = '\0';
                    store->SetBool(addKey, false);
                }
            } else {
                const char* label = tr("+ grup");
                const float w = ImGui::CalcTextSize(label).x + 12.f;
                const ImVec2 at = place(w);
                ImGui::SetCursorScreenPos(at);
                if (ImGui::InvisibleButton("##group_add", ImVec2(w, chipH))) store->SetBool(addKey, true);
                const float hv = EditorAnim::itemHover();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                    ImGui::SetTooltip(tr("Gruplar, script'lerin nesneleri kümeler hâlinde bulmasını\n"
                                      "sağlar: findAllInGroup(\"dusman\"). Kamera takibi de grup kabul eder."));
                // Çerçevesiz yazı-düğme: üzerine gelince zemin belirir.
                if (hv > 0.01f)
                    dl->AddRectFilled(at, ImVec2(at.x + w, at.y + chipH),
                                      EditorTheme::U32(EditorTheme::alpha(pal.light ? pal.bg2 : pal.bg1, hv)), 2.f);
                dl->AddText(ImVec2(at.x + 6.f, at.y + 4.f), EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.text, hv)),
                            label);
            }
        }
        const float cardBottom = y + chipH + pad;
        dl->ChannelsSetCurrent(0);
        dl->ChannelsMerge();
        ImGui::SetCursorScreenPos(ImVec2(cardMin.x, cardBottom + 10.f));
        ImGui::Dummy(ImVec2(cardW, 0.f));

        if (Hierarchy::hasDuplicateName(reg, e)) {
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextColored(pal.accent2, tr("Aynı ebeveynde bu adda başka nesne var: find(\"%s\") hangisini "
                                            "bulacağını bilemez. Hiyerarşi'deki bant tek tıkla numaralandırır."),
                               tag->name.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
        }
    }

    // ── Prefab örneği ───────────────────────────────────────────────────
    // Örneğin içi prefab dosyasından gelir. Kökün bileşenleri burada
    // değiştirilebilir (geçersiz kılma: sahneye yalnız fark yazılır); iç
    // nesneler prefab açılarak düzenlenir.
    const PrefabInstanceComponent* instance = reg.try_get<PrefabInstanceComponent>(e);
    if (instance) {
        const std::string source = instance->source;
        const bool missing = instance->missing;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        const float pad = 10.f;
        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + pad, ImGui::GetCursorPosY() + pad));
        ImGui::BeginGroup();
        const float inner = ImGui::GetContentRegionAvail().x - pad;
        const ImVec2 ic = ImGui::GetCursorScreenPos();
        EditorUI::DrawIcon(dl, Icon::Copy, ImVec2(ic.x + 8.f, ic.y + ImGui::GetTextLineHeight() * 0.5f),
                           6.5f, EditorTheme::U32(missing ? ImVec4(0.93f, 0.38f, 0.35f, 1.f) : pal.accent2),
                           1.6f);
        ImGui::SetCursorScreenPos(ImVec2(ic.x + 22.f, ic.y));
        ImGui::TextUnformatted(tr("Prefab örneği"));
        ImGui::PushStyleColor(ImGuiCol_Text, missing ? ImVec4(0.93f, 0.38f, 0.35f, 1.f) : pal.textDim);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
        ImGui::TextUnformatted(missing ? (tr("Kaynak dosya bulunamadı: ") + source).c_str() : source.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        const float half = (inner - 6.f) * 0.5f;
        if (missing) ImGui::BeginDisabled();
        if (ImGui::Button(tr("Prefab'ı aç"), ImVec2(half, 0.f)) && onOpenPrefab) onOpenPrefab(source);
        if (missing) ImGui::EndDisabled();
        ImGui::SameLine(0.f, 6.f);
        bool unpack = ImGui::Button(tr("Bağlantıyı kopar"), ImVec2(half, 0.f));
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip(tr("Örnek sıradan nesnelere döner: içi burada düzenlenebilir,\n"
                              "ama prefab'daki değişiklikler artık gelmez."));
        // Bu örnekte prefab'dan farklı bileşenler: çipe tık o bileşeni döndürür.
        const std::vector<std::string> overrides =
            missing ? std::vector<std::string>{} : SceneSerializer::prefabOverrides(*scene, e);
        if (overrides.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
            ImGui::TextUnformatted(missing ? "" : tr("Prefab ile aynı. Aşağıdaki bileşenlerde yapılan "
                                                  "değişiklik yalnız bu örneğe yazılır."));
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        } else {
            ImGui::TextDisabled(tr("Bu örnekte değişen:"));
            std::string revert;
            for (const std::string& key : overrides) {
                const ComponentInfo* info = ComponentRegistry::find(key);
                const std::string label = (info ? tr(info->name) : key) + "  ↺";
                ImGui::SameLine(0.f, 4.f);
                if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(label.c_str()).x + 16.f > inner + pad) ImGui::NewLine();
                ImGui::PushID(key.c_str());
                ImGui::PushStyleColor(ImGuiCol_Button, EditorTheme::alpha(pal.accent2, 0.22f));
                if (ImGui::SmallButton(label.c_str())) revert = key;
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Prefab'daki haline döndür"));
                ImGui::PopID();
            }
            if (ImGui::Button(tr("Tümünü prefab'a döndür"), ImVec2(inner, 0.f)))
                SceneSerializer::revertPrefabOverride(*scene, e);
            else if (!revert.empty())
                SceneSerializer::revertPrefabOverride(*scene, e, revert);
        }
        ImGui::EndGroup();
        const ImVec2 gmin = ImGui::GetItemRectMin(), gmax = ImGui::GetItemRectMax();
        const ImVec2 cmin(gmin.x - pad, gmin.y - pad), cmax(gmin.x + inner + pad, gmax.y + pad);
        dl->ChannelsSetCurrent(0);
        // Kutu yok: prefab bölümünü soldaki ikinci renk huzme işaretler.
        dl->AddRectFilled(cmin, ImVec2(cmin.x + EditorTheme::kBeam, cmax.y), EditorTheme::U32(pal.accent2));
        dl->ChannelsMerge();
        ImGui::SetCursorScreenPos(ImVec2(gmin.x - pad, cmax.y + 8.f));
        ImGui::Dummy(ImVec2(0.f, 0.f));
        if (unpack && onUnpackPrefab) {
            onUnpackPrefab(e);
            instance = reg.try_get<PrefabInstanceComponent>(e);
        }
    }

    // ── Dönüşüm ─────────────────────────────────────────────────────────
    // Ağaçtaki nesnede değerler ebeveyne göredir (Godot'taki gibi); kart bunu söyler.
    std::string parentName;
    if (const entt::entity parent = Hierarchy::parent(reg, e); parent != entt::null)
        if (const auto* pt = reg.try_get<TagComponent>(parent)) parentName = pt->name;
    // 3D nesnede (ya da sahne 3D görünümdeyken) üç eksen: metre ve derece.
    const bool transform3D = view3D || Transform3D::uses3D(reg, e);
    // Arayüz nesnesinin yeri Arayüz Yerleşimi'ndedir; dönüşüm kullanılmaz.
    if (!reg.all_of<UIRectComponent>(e))
    componentCard<TransformComponent>(reg, e, "tr", Icon::Move, tr("Dönüşüm"), false,
        [&parentName, transform3D](TransformComponent& t) {
            if (!parentName.empty()) {
                Property(tr("Göre"), tr("Konum, açı ve ölçek bu ebeveyne göredir; ebeveyn "
                                 "hareket edince nesne onunla birlikte gider."));
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled(tr("%s (ebeveyn)"), parentName.c_str());
            }
            if (transform3D) {
                Property(tr("Konum"), tr("Metre. +Y yukarı; nesnenin önü -Z yönüdür."));
                EditorUI::DragVec3("##pos3", &t.position.x, 0.02f, 0.f, 0.f, "%.2f");
                Property(tr("Açı"), tr("Derece: önce X, sonra Y, sonra Z ekseninde döner."));
                EditorUI::DragVec3("##rot3", &t.rotation.x, 0.5f, 0.f, 0.f, "%.1f°");
                Property(tr("Ölçek"));
                EditorUI::DragVec3("##scale3", &t.scale.x, 0.01f, 0.f, 0.f, "%.2f");
                return;
            }
            Property(tr("Konum"));  EditorUI::DragVec2("##pos", &t.position.x, 1.f);
            Property(tr("Açı"));    ImGui::DragFloat("##rot", &t.rotation.z, 0.5f, 0.f, 0.f, "%.1f°");
            Property(tr("Ölçek"));  EditorUI::DragVec2("##scale", &t.scale.x, 0.01f, 0.f, 0.f, "%.2f");
        });

    // Kaynağı bulunamayan örnekte bileşenler salt okunurdur (fark hesaplanamaz).
    const bool readOnly = instance != nullptr && instance->missing;
    if (readOnly) ImGui::BeginDisabled();

    // ── Sprite ──────────────────────────────────────────────────────────
    componentCard<SpriteComponent>(reg, e, "sp", true,
        [](SpriteComponent& s) {
            Property(tr("Görsel"), tr("Projeden bir resim seç ya da Proje panelinden sürükle."));
            if (EditorUI::AssetField("##tex", s.texturePath, EditorUI::AssetKind::Image,
                                     tr("Dokusuz (düz renk)")))
                reloadTexture(s.texturePath, s.textureID, /*whiteWhenEmpty=*/true);
            Property(tr("Renk"));
            EditorUI::ColorField("##color", &s.color.x);
            Property(tr("Boyut"));  EditorUI::DragVec2("##size", &s.size.x, 1.f, 1.f, 8192.f);
            int w = 0, h = 0;
            if (!s.texturePath.empty() && AssetManager::getTextureSize(s.textureID, w, h)) {
                Property("");
                char lbl[64];
                std::snprintf(lbl, sizeof(lbl), tr("Görsele eşitle  %d×%d"), w, h);
                if (ImGui::Button(lbl, ImVec2(-FLT_MIN, 0.f)))
                    s.size = { static_cast<float>(w) * s.uvSize.x, static_cast<float>(h) * s.uvSize.y };
            }
            Property(tr("Katman"), tr("Büyük katman üstte çizilir."));
            EditorUI::SliderInt("##layer", &s.layer, 0, 15);
            Property(tr("Sıralama noktası"), tr("Y sıralı katmanda (Sahne > Görüntü) önde/arkada olmayı belirleyen\n"
                                         "noktanın merkezden dikey kayması. Ör. ayaklar: -boy/2."));
            ImGui::DragFloat("##sortoff", &s.sortOffset, 0.5f, -4096.f, 4096.f, tr("%.0f px"));
            Property(tr("Aynala"));
            {
                const float half = (ImGui::GetContentRegionAvail().x - 4.f) * 0.5f;
                EditorUI::ToggleChip(tr("Yatay"), &s.flipX, half);
                ImGui::SameLine(0.f, 4.f);
                EditorUI::ToggleChip(tr("Dikey"), &s.flipY, half);
            }
            Property(tr("Sayfa parçası"), tr("Sprite sayfasında gösterilecek bölge (0..1)."));
            EditorUI::DragVec2("##uvoff", &s.uvOffset.x, 0.01f, 0.f, 1.f, "%.3f");
            Property(tr("Parça boyutu"));
            EditorUI::DragVec2("##uvsize", &s.uvSize.x, 0.01f, -1.f, 1.f, "%.3f");
            Property(tr("Karışım"), tr("Normal: saydamlık.\nToplama: ışık, ateş, parıltı (üst üste bindikçe parlar).\n"
                                "Çıkarma: altındakini karartır.\nÇarpma: gölge ve renklendirme."));
            BlendField("##blend", s.blend);
            Property(tr("Filtre"), tr("Doku: dokunun kendi ayarı.\nKeskin: pixel-art (büyütünce pikseller kare kalır).\n"
                               "Yumuşak: büyütünce de pürüzsüz (HD çizimler)."));
            FilterField("##filter", s.filter);
            Property(tr("Tekrar"), tr("Tekrarla/Aynala açıkken doku, Döşeme kadar tekrarlanır\n"
                               "(zemin, duvar, kayan arka plan)."));
            WrapField("##wrap", s.wrap);
            if (s.wrap != TextureWrap::Clamp) {
                Property(tr("Döşeme"), tr("Doku sprite üzerinde kaç kez tekrarlansın (x, y)."));
                EditorUI::DragVec2("##tiling", &s.tiling.x, 0.05f, 0.01f, 1000.f, "%.2f");
            }
            Property(tr("9 dilim"), tr("Köşeler boyutunu korur, kenarlar ve orta uzar\n"
                                "(panel, çerçeve, buton). Kenar payları doku pikseli."));
            ImGui::Checkbox("##nine", &s.nineSlice);
            if (s.nineSlice) {
                Property(tr("Pay: sol, sağ"));
                EditorUI::DragVec2("##nlr", &s.sliceMargins.x, 0.5f, 0.f, 4096.f, "%.0f");
                Property(tr("Pay: alt, üst"));
                EditorUI::DragVec2("##nbt", &s.sliceMargins.z, 0.5f, 0.f, 4096.f, "%.0f");
            }
            Property(tr("Normal map"), tr("Işıkların yüzeydeki girinti/çıkıntıları göstermesi için\n"
                                   "(mor-mavi tonlu normal haritası)."));
            if (EditorUI::AssetField("##nmap", s.normalMapPath, EditorUI::AssetKind::Image,
                                     tr("Yok (düz yüzey)")))
                reloadTexture(s.normalMapPath, s.normalMapID, /*whiteWhenEmpty=*/false);
            Property(tr("Işıktan etkilenmez"), tr("Ortam ışığı ve 2D ışıklar bu sprite'ı değiştirmez\n"
                                           "(arayüz, ateş, parlayan nesneler)."));
            ImGui::Checkbox("##unshaded", &s.unshaded);
        });

    // ── Metin ───────────────────────────────────────────────────────────
    componentCard<TextComponent>(reg, e, "tx", true,
        [](TextComponent& tx) {
            Property(tr("Yazı"), tr("Çeviri tablosundaki (translations.csv) bir anahtar\n"
                             "yazılırsa oyunda seçili dildeki karşılığı görünür."));
            InputTextStd("##text", tx.text, 512);
            if (Localization::has(tx.text)) {
                Property(tr("Çeviri"), tr("Etkin dildeki karşılık (Oynat > Oyun dili)."));
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextDisabled("%s: %s", Localization::language().c_str(),
                                    Localization::translate(tx.text).c_str());
                ImGui::PopTextWrapPos();
            }
            Property(tr("Font"));
            if (EditorUI::AssetField("##font", tx.fontPath, EditorUI::AssetKind::Font,
                                     tr("Font seç")))
                reloadFont(tx);
            Property(tr("Punto"));
            ImGui::DragFloat("##fsize", &tx.fontSize, 0.5f, 6.f, 256.f, tr("%.0f pt"));
            if (ImGui::IsItemDeactivatedAfterEdit()) reloadFont(tx);   // sürükleme bitince
            Property(tr("Renk"));   EditorUI::ColorField("##tcolor", &tx.color.x);
            Property(tr("Ölçek"));  ImGui::DragFloat("##tscale", &tx.scale, 0.01f, 0.05f, 10.f);
            Property(tr("Hizalama"));
            ImGui::Checkbox(tr("Ortala"), &tx.centered);
            Property(tr("Zengin metin"), tr("[color=#ffcc00]altın[/color], [color=red]…[/color]\n[b]kalın[/b]\n[img]ui/coin.png[/img] satır boyunda simge\nKöşeli parantezin kendisi: [["));
            ImGui::Checkbox("##trich", &tx.rich);
            Property(tr("Satır genişliği"), tr("Bu genişlikte (px) kelime sınırından alt satıra geçer. 0 = kapalı."));
            ImGui::DragFloat("##twrap", &tx.wrapWidth, 2.f, 0.f, 10000.f, tx.wrapWidth > 0.f ? tr("%.0f px") : tr("kapalı"));
            tx.wrapWidth = std::max(0.f, tx.wrapWidth);
            if (!tx.screenSpace) {
                Property(tr("Katman"), tr("Aynı katmandaki sprite'ların üstünde, daha yüksek katmanların\n"
                                   "altında çizilir (0-15)."));
                tx.layer = std::clamp(tx.layer, 0, 15);
                EditorUI::SliderInt("##tlayer", &tx.layer, 0, 15);
                Property(tr("Işıktan etkilenmez"), tr("Karanlık sahnede de kendi renginde görünür\n"
                                               "(başlık, tabela, ipucu)."));
                ImGui::Checkbox("##tunshaded", &tx.unshaded);
            }
            Property(tr("Ekrana sabit"), tr("Kamera hareket etse de ekranda aynı yerde durur\n"
                                     "(skor, can, süre). Konum, seçilen köşeden piksel kaymadır."));
            ImGui::Checkbox("##hud", &tx.screenSpace);
            if (tx.screenSpace) {
                struct Anchor { const char* name; glm::vec2 at; };
                static const Anchor kAnchors[] = {
                    { "Sol üst",  { 0.f, 1.f } },   { "Üst orta", { 0.5f, 1.f } },
                    { "Sağ üst",  { 1.f, 1.f } },   { "Sol orta", { 0.f, 0.5f } },
                    { "Orta",     { 0.5f, 0.5f } }, { "Sağ orta", { 1.f, 0.5f } },
                    { "Sol alt",  { 0.f, 0.f } },   { "Alt orta", { 0.5f, 0.f } },
                    { "Sağ alt",  { 1.f, 0.f } },
                };
                const char* current = tr("Özel");
                for (const Anchor& a : kAnchors) if (a.at == tx.anchor) current = tr(a.name);
                Property(tr("Ekran köşesi"));
                ImGui::SetNextWindowSizeConstraints(ImVec2(0.f, 0.f), ImVec2(FLT_MAX, FLT_MAX));   // ızgara sığsın
                if (EditorUI::BeginCombo("##anchor", current)) {
                    // 3 × 3 ızgara: karo, ekranın o noktasını gösterir.
                    for (int i = 0; i < 9; ++i) {
                        if (i % 3) ImGui::SameLine(0.f, 4.f);
                        if (anchorTile(tr(kAnchors[i].name), pointArea(kAnchors[i].at), kAnchors[i].at == tx.anchor,
                                       tr(kAnchors[i].name))) {
                            tx.anchor = kAnchors[i].at;
                            ImGui::CloseCurrentPopup();
                        }
                    }
                    ImGui::EndCombo();
                }
            }
        });

    componentCard<AnimationPlayerComponent>(reg, e, "animp", true,
        [](AnimationPlayerComponent& ap) {
            Property(tr("Animasyonlar"), tr("Zaman çizelgesinde (Animasyon paneli) düzenlenir."));
            std::string names;
            for (const AnimationClip& c : ap.animations) names += (names.empty() ? "" : ", ") + c.name;
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextDisabled("%s", names.empty() ? "yok" : names.c_str());
            ImGui::PopTextWrapPos();
            Property(tr("Açılışta çal"), tr("Sahne açılınca kendiliğinden başlayan animasyon."));
            if (EditorUI::BeginCombo("##autoplay", ap.autoplay.empty() ? tr("Yok") : ap.autoplay.c_str())) {
                if (ImGui::Selectable(tr("Yok"), ap.autoplay.empty())) ap.autoplay.clear();
                for (const AnimationClip& c : ap.animations)
                    if (ImGui::Selectable(c.name.c_str(), ap.autoplay == c.name)) ap.autoplay = c.name;
                ImGui::EndCombo();
            }
            Property(tr("Hız"), tr("1 = normal, 2 = iki kat hızlı, -1 = geriye."));
            ImGui::DragFloat("##aspeed", &ap.speed, 0.01f, -10.f, 10.f, "%.2f");
        },
        [this](AnimationPlayerComponent&) {
            if (ImGui::Button(tr("Zaman çizelgesini aç"), ImVec2(-FLT_MIN, 0.f)) && onOpenAnimation)
                onOpenAnimation();
        });

    // Animasyon durum makinesi (C3.2): ayrıntı Durum Makinesi panelinde.
    componentCard<AnimationTreeComponent>(reg, e, "animtree", true,
        [&](AnimationTreeComponent& tree) {
            Property(tr("Etkin"), tr("Kapalıyken durum makinesi animasyonlara karışmaz."));
            ImGui::Checkbox("##treeactive", &tree.active);
            Property(tr("Başlangıç"), tr("Sahne açılınca girilen durum."));
            if (EditorUI::BeginCombo("##treestart", tree.start.empty() ? tr("İlk durum") : tree.start.c_str())) {
                for (const AnimState& s : tree.states)
                    if (ImGui::Selectable(s.name.c_str(), tree.start == s.name)) tree.start = s.name;
                ImGui::EndCombo();
            }
            Property(tr("Durumlar"));
            std::string names;
            for (const AnimState& s : tree.states) names += (names.empty() ? "" : ", ") + s.name;
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextDisabled("%s", names.empty() ? "yok" : names.c_str());
            ImGui::PopTextWrapPos();
            if (!tree.params.empty()) {
                Property(tr("Parametreler"), tr("Script'ler yazar: setAnimParam, setAnimFlag, fireAnimTrigger."));
                std::string params;
                for (size_t i = 0; i < tree.params.size(); ++i) {
                    const float v = i < tree.values.size() ? tree.values[i] : tree.params[i].value;
                    char item[96];
                    if (tree.params[i].type == AnimParamType::Float)
                        std::snprintf(item, sizeof(item), "%s = %.2f", tree.params[i].name.c_str(), v);
                    else
                        std::snprintf(item, sizeof(item), "%s = %s", tree.params[i].name.c_str(), v > 0.5f ? tr("açık") : tr("kapalı"));
                    params += (params.empty() ? "" : ", ") + std::string(item);
                }
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextDisabled("%s", params.c_str());
                ImGui::PopTextWrapPos();
            }
            if (const AnimState* s = tree.currentState(); s && tree.started) {
                Property(tr("Şu an"));
                ImGui::TextUnformatted(s->name.c_str());
            }
        },
        [this](AnimationTreeComponent&) {
            if (ImGui::Button(tr("Durum makinesini aç"), ImVec2(-FLT_MIN, 0.f)) && onOpenAnimationTree)
                onOpenAnimationTree();
        });

    // ── Arayüz (UI) ─────────────────────────────────────────────────────
    componentCard<UIRectComponent>(reg, e, "uir", true,
        [&](UIRectComponent& r) {
            const entt::entity parent = Hierarchy::parent(reg, e);
            const bool managed = parent != entt::null && reg.all_of<UIContainerComponent>(parent);
            if (managed) {
                Property(tr("Konum"), tr("Kapsayıcının içindeki nesneyi kapsayıcı dizer;\n"
                                  "boyutu en küçük boyuttan ve Genişle'den gelir."));
                ImGui::TextDisabled(tr("Kapsayıcı yerleştiriyor"));
            } else {
                static const char* kPresets[] = {
                    "Sol üst", "Üst orta", "Sağ üst", "Sol orta", "Ortada", "Sağ orta",
                    "Sol alt", "Alt orta", "Sağ alt", "Tam ekran", "Üst şerit", "Alt şerit",
                    "Sol şerit", "Sağ şerit" };
                Property(tr("Hazır konum"), tr("Kutuyu ekranın (ya da ebeveyn kutunun) bir yerine\n"
                                        "tutturur; pencere büyüse de orada kalır."));
                ImGui::SetNextWindowSizeConstraints(ImVec2(0.f, 0.f), ImVec2(FLT_MAX, FLT_MAX));   // ızgara sığsın
                if (EditorUI::BeginCombo("##preset", tr("Seç..."))) {
                    // İki grup: ekranın dokuz noktası (3 × 3) ve kenar boyu şeritler.
                    static const glm::vec2 kPoints[9] = { { 0.f, 1.f }, { 0.5f, 1.f }, { 1.f, 1.f },
                                                          { 0.f, 0.5f }, { 0.5f, 0.5f }, { 1.f, 0.5f },
                                                          { 0.f, 0.f }, { 0.5f, 0.f }, { 1.f, 0.f } };
                    static const glm::vec4 kStrips[5] = { { 0.f, 0.f, 1.f, 1.f }, { 0.f, 0.7f, 1.f, 1.f },
                                                          { 0.f, 0.f, 1.f, 0.3f }, { 0.f, 0.f, 0.3f, 1.f },
                                                          { 0.7f, 0.f, 1.f, 1.f } };
                    auto tile = [&](int i, const glm::vec4& area) {
                        if (anchorTile(tr(kPresets[i]), area, false, tr(kPresets[i]))) {
                            applyUIPreset(r, i);
                            ImGui::CloseCurrentPopup();
                        }
                    };
                    ImGui::TextDisabled(tr("Nokta"));
                    for (int i = 0; i < 9; ++i) {
                        if (i % 3) ImGui::SameLine(0.f, 4.f);
                        tile(i, pointArea(kPoints[i]));
                    }
                    ImGui::Spacing();
                    ImGui::TextDisabled(tr("Şerit ve tam ekran"));
                    for (int i = 0; i < 5; ++i) {
                        if (i % 3) ImGui::SameLine(0.f, 4.f);
                        tile(9 + i, kStrips[i]);
                    }
                    ImGui::EndCombo();
                }
                Property(tr("Çapa (sol alt)"), tr("Ebeveyn kutusunda 0..1: (0,0) sol alt, (1,1) sağ üst."));
                ImGui::DragFloat2("##amin", &r.anchorMin.x, 0.01f, 0.f, 1.f, "%.2f");
                Property(tr("Çapa (sağ üst)"));
                ImGui::DragFloat2("##amax", &r.anchorMax.x, 0.01f, 0.f, 1.f, "%.2f");
                Property(tr("Sol alt kayma"), tr("Köşelerin çapa noktalarından uzaklığı (UI birimi)."));
                ImGui::DragFloat2("##omin", &r.offsetMin.x, 1.f, 0.f, 0.f, "%.0f");
                Property(tr("Sağ üst kayma"));
                ImGui::DragFloat2("##omax", &r.offsetMax.x, 1.f, 0.f, 0.f, "%.0f");
            }
            Property(tr("En küçük boyut"));
            ImGui::DragFloat2("##minsize", &r.minSize.x, 1.f, 0.f, 8192.f, "%.0f");
            Property(tr("Genişle"), tr("Kapsayıcıda artan yeri paylaşır (yatay / dikey)."));
            ImGui::Checkbox(tr("Yatay##ex"), &r.expandX);
            ImGui::SameLine();
            ImGui::Checkbox(tr("Dikey##ey"), &r.expandY);
            Property(tr("Görünür"), tr("Gizliyken kendisi ve içindekiler çizilmez, tıklanmaz."));
            ImGui::Checkbox("##visible", &r.visible);
            static const char* kFilters[] = { "Yakala", "Geçir", "Yok say" };
            Property(tr("Fare"), tr("Yakala: altındakiler (ve oyun) tıklamayı almaz.\n"
                             "Geçir: kendisi de alttakiler de alır.\n"
                             "Yok say: fareyi görmez (etiket, kapsayıcı)."));
            if (EditorUI::BeginCombo("##mfilter", tr(kFilters[static_cast<int>(r.mouseFilter)]))) {
                for (int i = 0; i < 3; ++i)
                    if (ImGui::Selectable(tr(kFilters[i]), static_cast<int>(r.mouseFilter) == i))
                        r.mouseFilter = static_cast<UIMouseFilter>(i);
                ImGui::EndCombo();
            }
            Property(tr("Açılınca odaklan"), tr("Görünür olunca klavye/gamepad odağını alır:\n"
                                         "menünün ilk düğmesi (ok tuşları + Enter hemen çalışır)."));
            ImGui::Checkbox("##autofocus", &r.autoFocus);
            Property(tr("İpucu"), tr("Fare üstünde yarım saniye bekleyince çıkan açıklama.\n"
                              "Çeviri anahtarı da olabilir. Boşsa yok."));
            InputTextStd("##tooltip", r.tooltip, 256);
        });

    componentCard<UILineEditComponent>(reg, e, "uiedit", true,
        [](UILineEditComponent& le) {
            Property(tr("Yazı"), tr("Başlangıç yazısı. Oyunda script uiText(\"ad\") ile okur."));
            InputTextStd("##etext", le.text, 512);
            Property(tr("Boşken"), tr("Yazı yokken soluk görünen ipucu (çeviri anahtarı olabilir)."));
            InputTextStd("##eph", le.placeholder, 256);
            fontFields(le.fontPath, le.fontSize, le.textColor);
            Property(tr("Boşken rengi")); EditorUI::ColorField("##ephc", &le.placeholderColor.x);
            Property(tr("Zemin"));        EditorUI::ColorField("##ebox", &le.boxColor.x);
            Property(tr("Çerçeve"));      EditorUI::ColorField("##eborder", &le.borderColor.x);
            Property(tr("Yazarken çerçeve")); EditorUI::ColorField("##efocus", &le.focusColor.x);
            Property(tr("Köşe yarıçapı")); ImGui::DragFloat("##erad", &le.cornerRadius, 0.25f, 0.f, 60.f, "%.1f");
            Property(tr("En çok harf"), tr("0 = sınırsız."));
            ImGui::DragInt("##emax", &le.maxLength, 1.f, 0, 10000);
            le.maxLength = std::max(0, le.maxLength);
            Property(tr("Parola"), tr("Harfler • olarak görünür (kopyalanamaz)."));
            ImGui::Checkbox("##esecret", &le.secret);
            Property(tr("Devre dışı")); ImGui::Checkbox("##edis", &le.disabled);
        });

    componentCard<UIThemeComponent>(reg, e, "uitheme", true,
        [](UIThemeComponent& tc) {
            Property(tr("Tema dosyası"), tr("Bu nesneye ve bütün alt arayüz nesnelerine uygulanır. Kontrolde\n"
                                     "değiştirilmiş alanlar temayı ezer; varsayılanda kalanlar temadan gelir."));
            if (EditorUI::AssetField("##theme", tc.themePath, EditorUI::AssetKind::Theme, tr("Tema seç")))
                UIThemes::forget(tc.themePath);
            Property("");
            if (ImGui::Button(tr("Yeni tema dosyası"))) {
                // Varsayılan görünümle doldurulmuş bir tema: alanları buradan değiştirilir.
                namespace fs = std::filesystem;
                std::string path = "arayuz.theme.json";
                for (int i = 2; fs::exists(fs::u8path(path)); ++i) path = "arayuz" + std::to_string(i) + ".theme.json";
                UITheme t;
                t.font = EntityTemplates::defaultFontPath();
                t.fontSize = 24.f;
                t.hasTextColor = t.hasAccent = t.hasPanel = t.hasButton = t.hasButtonText = t.hasField = true;
                t.panel = UIPanelComponent{}.style;
                const UIButtonComponent b;
                t.buttonNormal = b.normal;
                t.buttonHover = b.hover;
                t.buttonPressed = b.pressed;
                if (FileUtil::writeFileAtomically(fs::u8path(path), UIThemes::toJson(t))) tc.themePath = path;
            }
            const UITheme* loaded = UIThemes::load(tc.themePath);
            if (!loaded) return;
            // Temanın temel alanları yerinde düzenlenir; her değişiklik dosyaya yazılır.
            UITheme t = *loaded;
            bool changed = false;
            Property(tr("Yazı tipi"));
            changed |= EditorUI::AssetField("##thfont", t.font, EditorUI::AssetKind::Font, tr("Yok"));
            Property(tr("Punto"));
            changed |= ImGui::DragFloat("##thsize", &t.fontSize, 0.5f, 0.f, 200.f, t.fontSize > 0.f ? "%.0f" : tr("kontrolünki"));
            Property(tr("Yazı rengi"));   if (EditorUI::ColorField("##thtext", &t.textColor.x)) { t.hasTextColor = true; changed = true; }
            Property(tr("Vurgu"), tr("Odak çerçevesi, onay işareti, kaydırıcı dolgusu, seçili sekme."));
            if (EditorUI::ColorField("##thaccent", &t.accent.x)) { t.hasAccent = true; changed = true; }
            Property(tr("Panel"));        if (EditorUI::ColorField("##thpanel", &t.panel.color.x)) { t.hasPanel = true; changed = true; }
            Property(tr("Panel köşesi")); if (ImGui::DragFloat("##thprad", &t.panel.cornerRadius, 0.25f, 0.f, 60.f, "%.1f")) { t.hasPanel = true; changed = true; }
            Property(tr("Düğme"));        if (EditorUI::ColorField("##thbn", &t.buttonNormal.color.x)) { t.hasButton = true; changed = true; }
            Property(tr("Düğme (üzeri)")); if (EditorUI::ColorField("##thbh", &t.buttonHover.color.x)) { t.hasButton = true; changed = true; }
            Property(tr("Düğme (basılı)")); if (EditorUI::ColorField("##thbp", &t.buttonPressed.color.x)) { t.hasButton = true; changed = true; }
            Property(tr("Düğme köşesi"));
            if (ImGui::DragFloat("##thbrad", &t.buttonNormal.cornerRadius, 0.25f, 0.f, 60.f, "%.1f")) {
                t.buttonHover.cornerRadius = t.buttonPressed.cornerRadius = t.buttonNormal.cornerRadius;
                t.hasButton = true;
                changed = true;
            }
            Property(tr("Düğme yazısı")); if (EditorUI::ColorField("##thbt", &t.buttonText.x)) { t.hasButtonText = true; changed = true; }
            Property(tr("Kutu"), tr("Metin kutusu, onay kutusu ve kaydırıcı yolu, açık liste zemini."));
            if (EditorUI::ColorField("##thfield", &t.fieldColor.x)) { t.hasField = true; changed = true; }
            Property(tr("Kutu çerçevesi")); if (EditorUI::ColorField("##thfb", &t.fieldBorder.x)) { t.hasField = true; changed = true; }
            if (changed && FileUtil::writeFileAtomically(std::filesystem::u8path(tc.themePath), UIThemes::toJson(t)))
                UIThemes::forget(tc.themePath);
        });

    componentCard<UIDropdownComponent>(reg, e, "uidrop", true,
        [](UIDropdownComponent& d) {
            Property(tr("Seçenekler"), tr("Satır başına bir seçenek (çeviri anahtarı olabilir)."));
            InputTextMultilineStd("##ditems", d.items, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 5.f));
            const int count = static_cast<int>(d.itemList().size());
            Property(tr("Seçili"), tr("Başlangıçta seçili seçeneğin sırası (0'dan)."));
            ImGui::DragInt("##dsel", &d.selected, 0.1f, 0, std::max(0, count - 1));
            d.selected = std::clamp(d.selected, 0, std::max(0, count - 1));
            fontFields(d.fontPath, d.fontSize, d.textColor);
            Property(tr("Zemin"));          EditorUI::ColorField("##dbox", &d.boxColor.x);
            Property(tr("Üzerindeyken"));   EditorUI::ColorField("##dhover", &d.hoverColor.x);
            Property(tr("Liste zemini"));   EditorUI::ColorField("##dlist", &d.listColor.x);
            Property(tr("Vurgu"));          EditorUI::ColorField("##dhl", &d.highlightColor.x);
            Property(tr("Köşe yarıçapı"));  ImGui::DragFloat("##drad", &d.cornerRadius, 0.25f, 0.f, 60.f, "%.1f");
            Property(tr("Devre dışı"));     ImGui::Checkbox("##ddis", &d.disabled);
        });

    componentCard<UITabsComponent>(reg, e, "uitabs", true,
        [](UITabsComponent& t) {
            Property(tr("Sayfalar"), tr("Bu nesnenin arayüz çocuklarının her biri bir sayfadır;\n"
                                 "sekme başlığı çocuğun adıdır (çeviri anahtarı olabilir)."));
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled(tr("%d sayfa"), static_cast<int>(t.titles.size()));
            Property(tr("Seçili"), tr("Başlangıçta açık sayfanın sırası (0'dan)."));
            ImGui::DragInt("##tcur", &t.current, 0.1f, 0, std::max(0, static_cast<int>(t.titles.size()) - 1));
            t.current = std::max(0, t.current);
            fontFields(t.fontPath, t.fontSize, t.textColor);
            Property(tr("Sekme"));          EditorUI::ColorField("##ttab", &t.tabColor.x);
            Property(tr("Seçili sekme"));   EditorUI::ColorField("##tact", &t.activeColor.x);
            Property(tr("Üzerindeyken"));   EditorUI::ColorField("##thov", &t.hoverColor.x);
            Property(tr("Çubuk yüksekliği")); ImGui::DragFloat("##th", &t.tabHeight, 0.5f, 8.f, 200.f, "%.0f");
        });

    componentCard<UIScrollComponent>(reg, e, "uiscroll", true,
        [](UIScrollComponent& sc) {
            Property(tr("Yönler"), tr("İçerik bu yönde kutudan büyükse kaydırılır. İçine tam kaplayan\n"
                               "bir dikey kutu koyun; uzun listeler, ayar sayfaları, günlük."));
            ImGui::Checkbox(tr("Dikey##sv"), &sc.vertical);
            ImGui::SameLine();
            ImGui::Checkbox(tr("Yatay##sh"), &sc.horizontal);
            Property(tr("Tekerlek adımı"));
            ImGui::DragFloat("##swheel", &sc.wheelStep, 1.f, 1.f, 1000.f, "%.0f");
            Property(tr("Çubuk kalınlığı"), tr("0 = çubuk görünmez (tekerlek ve odak yine kaydırır)."));
            ImGui::DragFloat("##sbar", &sc.barWidth, 0.25f, 0.f, 40.f, "%.1f");
            Property(tr("Çubuk rengi")); EditorUI::ColorField("##sbarc", &sc.barColor.x);
            Property(tr("Odağı izle"), tr("Klavye/gamepad odağı görünmeyen bir kontrole geçince oraya kaydırır."));
            ImGui::Checkbox("##sfollow", &sc.followFocus);
        });

    componentCard<UIContainerComponent>(reg, e, "uic", true,
        [](UIContainerComponent& c) {
            static const char* kTypes[] = { "Dikey kutu", "Yatay kutu", "Izgara", "Ortala", "Kenar boşluğu" };
            Property(tr("Tür"), tr("İçine konan arayüz nesnelerini dizer."));
            if (EditorUI::BeginCombo("##ctype", tr(kTypes[static_cast<int>(c.type)]))) {
                for (int i = 0; i < 5; ++i)
                    if (ImGui::Selectable(tr(kTypes[i]), static_cast<int>(c.type) == i))
                        c.type = static_cast<UIContainerComponent::Type>(i);
                ImGui::EndCombo();
            }
            Property(tr("Aralık"));
            ImGui::DragFloat("##spacing", &c.spacing, 0.5f, 0.f, 512.f, "%.0f");
            Property(tr("İç boşluk"), tr("Sol, üst, sağ, alt."));
            ImGui::DragFloat4("##pad", &c.padding.x, 0.5f, 0.f, 1024.f, "%.0f");
            if (c.type == UIContainerComponent::Type::Grid) {
                Property(tr("Sütun"));
                ImGui::DragInt("##cols", &c.columns, 0.1f, 1, 64);
            }
            if (c.type == UIContainerComponent::Type::VBox)
                { Property(tr("Hizalama")); alignCombo("##calign", c.align, tr("Üstten"), tr("Ortadan"), tr("Alttan")); }
            else if (c.type == UIContainerComponent::Type::HBox)
                { Property(tr("Hizalama")); alignCombo("##calign", c.align, tr("Soldan"), tr("Ortadan"), tr("Sağdan")); }
        });

    componentCard<UIPanelComponent>(reg, e, "uip", true,
        [](UIPanelComponent& p) { styleFields("##panel", p.style); });

    componentCard<UILabelComponent>(reg, e, "uil", true,
        [](UILabelComponent& l) {
            Property(tr("Yazı"), tr("Çeviri anahtarı da olabilir (translations.csv)."));
            InputTextStd("##ltext", l.text, 512);
            if (Localization::has(l.text)) {
                Property(tr("Çeviri"));
                ImGui::TextDisabled("%s: %s", Localization::language().c_str(),
                                    Localization::translate(l.text).c_str());
            }
            fontFields(l.fontPath, l.fontSize, l.color);
            Property(tr("Yatay"));  alignCombo("##lh", l.hAlign, tr("Sol"), tr("Orta"), tr("Sağ"));
            Property(tr("Dikey"));  alignCombo("##lv", l.vAlign, tr("Alt"), tr("Orta"), tr("Üst"));
            Property(tr("Satır kaydır"), tr("Kutuya sığmayan yazı kelime sınırından alt satıra geçer."));
            ImGui::Checkbox("##wrap", &l.wrap);
            Property(tr("Kutuya sığdır"), tr("Sığmayan yazı küçültülür; kutu yazıya göre büyümez."));
            ImGui::Checkbox("##lfit", &l.fit);
            Property(tr("Zengin metin"), tr("[color=#ffcc00]altın[/color], [color=red]…[/color]\n[b]kalın[/b]\n[img]ui/coin.png[/img] satır boyunda simge\nKöşeli parantezin kendisi: [["));
            ImGui::Checkbox("##lrich", &l.rich);
        });

    componentCard<UIImageComponent>(reg, e, "uii", true,
        [](UIImageComponent& im) {
            Property(tr("Resim"));
            if (EditorUI::AssetField("##img", im.texturePath, EditorUI::AssetKind::Image, tr("Resim seç")))
                im.textureID = 0;
            Property(tr("Renk"));             EditorUI::ColorField("##icol", &im.color.x);
            Property(tr("En-boy oranını koru")); ImGui::Checkbox("##aspect", &im.keepAspect);
        });

    componentCard<UIButtonComponent>(reg, e, "uib", true,
        [](UIButtonComponent& b) {
            Property(tr("Yazı"), tr("Script: onClick(\"Nesne adı\", ...) ya da buttonPressed(...)."));
            InputTextStd("##btext", b.text, 256);
            fontFields(b.fontPath, b.fontSize, b.textColor);
            Property(tr("Devre dışı"));     ImGui::Checkbox("##bdis", &b.disabled);
            Property(tr("Aç / kapa"), tr("Basınca açık kalır, yeniden basınca kapanır."));
            ImGui::Checkbox("##btoggle", &b.toggleMode);
            if (b.toggleMode) { ImGui::SameLine(); ImGui::Checkbox(tr("Açık##btoggled"), &b.toggled); }
            Property(tr("Tıklama sesi"));
            EditorUI::AssetField("##bsound", b.clickSound, EditorUI::AssetKind::Audio, tr("Sessiz"));
            Property(tr("Girdi eylemi"), tr("Ekran düğmesi: fare ya da bir parmak üstündeyken bu eylem basılı\n"
                                     "sayılır (dokunmatik kontroller). Birden çok parmak birden çok düğmeye basar."));
            if (EditorUI::BeginCombo("##baction", b.action.empty() ? "(yok)" : b.action.c_str())) {
                if (ImGui::Selectable("(yok)", b.action.empty())) b.action.clear();
                // İki grup: oyunun eylemleri ve arayüz gezinme eylemleri (ui_*).
                const std::vector<std::string> names = InputMap::actionNames();
                for (const bool ui : { false, true }) {
                    bool header = false;
                    for (const std::string& name : names) {
                        if ((name.rfind("ui_", 0) == 0) != ui) continue;
                        if (!header) {
                            ImGui::SeparatorText(ui ? tr("Arayüz gezinme") : tr("Oyun"));
                            header = true;
                        }
                        if (ImGui::Selectable(name.c_str(), name == b.action)) b.action = name;
                    }
                }
                ImGui::EndCombo();
            }
            Property(tr("Odak çerçevesi"), tr("Klavye/gamepad ile seçiliyken çevresindeki çizgi."));
            EditorUI::ColorField("##bfocus", &b.focusColor.x);
            static int state = 0;
            static const char* kStates[] = { "Normal", "Üzerinde", "Basılı", "Devre dışı" };
            Property(tr("Görünüm"), tr("Düzenlenecek durum."));
            if (EditorUI::BeginCombo("##bstate", tr(kStates[state]))) {
                for (int i = 0; i < 4; ++i)
                    if (ImGui::Selectable(tr(kStates[i]), state == i)) state = i;
                ImGui::EndCombo();
            }
            UIStyle* styles[4] = { &b.normal, &b.hover, &b.pressed, &b.disabledStyle };
            styleFields("##bstyle", *styles[state]);
        });

    componentCard<UIProgressBarComponent>(reg, e, "uipb", true,
        [](UIProgressBarComponent& p) {
            Property(tr("Değer"));
            ImGui::SliderFloat("##pval", &p.value, std::min(p.minValue, p.maxValue),
                               std::max(p.minValue, p.maxValue), "%.1f");
            Property(tr("En az"));   ImGui::DragFloat("##pmin", &p.minValue, 0.5f);
            Property(tr("En çok"));  ImGui::DragFloat("##pmax", &p.maxValue, 0.5f);
            Property(tr("Dolgu rengi")); EditorUI::ColorField("##pfill", &p.fillColor.x);
            Property(tr("Dikey"));   ImGui::Checkbox("##pvert", &p.vertical);
            Property(tr("Yüzde yaz")); ImGui::Checkbox("##ppct", &p.showPercent);
            if (p.showPercent) fontFields(p.fontPath, p.fontSize, p.textColor);
            styleFields("##pbg", p.background);
        });

    componentCard<UISliderComponent>(reg, e, "uis", true,
        [](UISliderComponent& sl) {
            Property(tr("Değer"));
            ImGui::SliderFloat("##sval", &sl.value, std::min(sl.minValue, sl.maxValue),
                               std::max(sl.minValue, sl.maxValue), "%.2f");
            Property(tr("En az"));  ImGui::DragFloat("##smin", &sl.minValue, 0.5f);
            Property(tr("En çok")); ImGui::DragFloat("##smax", &sl.maxValue, 0.5f);
            Property(tr("Adım"), tr("0 = sürekli."));
            ImGui::DragFloat("##sstep", &sl.step, 0.05f, 0.f, 1000.f, "%.2f");
            Property(tr("Ray rengi"));      EditorUI::ColorField("##strack", &sl.trackColor.x);
            Property(tr("Dolgu rengi"));    EditorUI::ColorField("##sfill", &sl.fillColor.x);
            Property(tr("Tutamak rengi"));  EditorUI::ColorField("##sknob", &sl.knobColor.x);
            Property(tr("Devre dışı"));     ImGui::Checkbox("##sdis", &sl.disabled);
        });

    componentCard<UICheckBoxComponent>(reg, e, "uicb", true,
        [](UICheckBoxComponent& c) {
            Property(tr("Yazı"));        InputTextStd("##ctext", c.text, 256);
            fontFields(c.fontPath, c.fontSize, c.textColor);
            Property(tr("İşaretli"));    ImGui::Checkbox("##cchk", &c.checked);
            Property(tr("Devre dışı"));  ImGui::Checkbox("##cdis", &c.disabled);
            Property(tr("Kutu rengi"));  EditorUI::ColorField("##cbox", &c.boxColor.x);
            Property(tr("İşaret rengi")); EditorUI::ColorField("##cmark", &c.checkColor.x);
        });

    // ── Kamera ──────────────────────────────────────────────────────────
    componentCard<CameraComponent>(reg, e, "cam", true,
        [](CameraComponent& c) {
            Property(tr("Ana kamera"), tr("Oyun bu kameradan görünür."));
            ImGui::Checkbox("##primary", &c.primary);
            Property(tr("Yakınlaştırma")); ImGui::DragFloat("##zoom", &c.zoom, 0.01f, 0.05f, 16.f, "%.2f×");
            Property(tr("Takip et"), tr("Bir nesnenin ADI ya da GRUP adı. Boşsa kamera sabit durur."));
            InputTextStd("##follow", c.followTag);
            if (!c.followTag.empty()) {
                Property(tr("Takip kayması")); EditorUI::DragVec2("##foff", &c.followOffset.x, 1.f);
                Property(tr("Yumuşaklık"), tr("0 = anında. Büyüdükçe daha yumuşak (saniye)."));
                ImGui::DragFloat("##smooth", &c.followSmoothing, 0.01f, 0.f, 2.f, tr("%.2f sn"));
                Property(tr("Öne bakma"), tr("Hedefin gittiği yönde bu kadar ilerisi gösterilir (px; x ve y ayrı).\n"
                                      "Hızlı platform oyununda önünü görmek için. 0 = kapalı."));
                EditorUI::DragVec2("##look", &c.lookAhead.x, 1.f, 0.f, 2000.f);
                if (c.lookAhead.x != 0.f || c.lookAhead.y != 0.f) {
                    Property(tr("Bakış hızı"), tr("Hedef bu hıza varınca öne bakma tam değerine ulaşır."));
                    ImGui::DragFloat("##lookspd", &c.lookAheadSpeed, 1.f, 1.f, 5000.f, tr("%.0f px/sn"));
                    Property(tr("Bakış süresi"), tr("Öne bakmanın yeni yöne geçme süresi (yumuşatma)."));
                    ImGui::DragFloat("##looksm", &c.lookAheadSmoothing, 0.01f, 0.f, 3.f, tr("%.2f sn"));
                }
                Property(tr("Ölü bölge"), tr("Hedef kamera merkezinden bu yarı boyut içinde kaldıkça kamera\n"
                                      "kımıldamaz (px; x ve y ayrı). Küçük zıplamalarda ekran sallanmaz."));
                EditorUI::DragVec2("##dead", &c.deadZone.x, 1.f, 0.f, 2000.f);
            }
            Property(tr("Sınırlar"), tr("Seviyenin sınırları: kameranın gördüğü alan bu dikdörtgenin dışına taşmaz."));
            ImGui::Checkbox("##limits", &c.useLimits);
            if (c.useLimits) {
                Property(tr("En az (x, y)")); EditorUI::DragVec2("##lmin", &c.limits.x, 4.f);
                Property(tr("En çok (x, y)")); EditorUI::DragVec2("##lmax", &c.limits.z, 4.f);
            }
        });

    // ── Işık 2D ─────────────────────────────────────────────────────────
    componentCard<CanvasLayerComponent>(reg, e, "canvas", true,
        [](CanvasLayerComponent& c) {
            Property(tr("Sıra"), tr("Birden çok tuval katmanında küçük olan önce çizilir. Hepsi dünyanın\n"
                             "ve ekran efektlerinin üstünde, arayüzün altındadır."));
            ImGui::DragInt("##clorder", &c.layer, 0.1f, -100, 100);
            Property(tr("Kamerayla kay"), tr("Kapalı: çocuklar ekranın piksel uzayında (sol alt köken) sabit durur.\n"
                                      "Açık: dünyada kamerayla kayar ama dünyanın üstünde ayrı çizilir."));
            ImGui::Checkbox("##clfollow", &c.followCamera);
            ImGui::TextDisabled(tr("Çocuklar: Sprite, Çokgen, Çizgi, Metin (ışıksız)."));
        });

    // ── Alt görüntü ─────────────────────────────────────────────────────
    const std::string viewName = reg.all_of<TagComponent>(e) ? reg.get<TagComponent>(e).name : std::string();
    componentCard<SubViewportComponent>(reg, e, "subviewport", true,
        [&reg](SubViewportComponent& v) {
            Property(tr("Boyut (px)"), tr("Dokunun genişliği ve yüksekliği."));
            int size[2] = { v.width, v.height };
            if (ImGui::DragInt2("##svsize", size, 1.f, 1, 4096)) {
                v.width = std::clamp(size[0], 1, 4096);
                v.height = std::clamp(size[1], 1, 4096);
            }
            Property(tr("Kamera"), tr("Boş: bu nesnenin konumundan, aşağıdaki yakınlıkla bakar (nesneyi\n"
                               "oyuncunun çocuğu yaparsan onu izler). Bir kameranın adı: o kameranın gözünden."));
            if (EditorUI::BeginCombo("##svcam", v.camera.empty() ? tr("(bu nesne)") : v.camera.c_str())) {
                if (ImGui::Selectable(tr("(bu nesne)"), v.camera.empty())) v.camera.clear();
                reg.view<const CameraComponent, const TagComponent>().each(
                    [&](const CameraComponent&, const TagComponent& tag) {
                        if (ImGui::Selectable(tag.name.c_str(), tag.name == v.camera)) v.camera = tag.name;
                    });
                ImGui::EndCombo();
            }
            if (v.camera.empty()) {
                Property(tr("Yakınlık"), tr("Küçük değer daha geniş alan gösterir (mini harita ~0.2)."));
                ImGui::DragFloat("##svzoom", &v.zoom, 0.005f, 0.01f, 10.f, "%.3f");
            }
            static const char* kUpdates[] = { "Her kare", "Bir kez", "Kapalı" };
            Property(tr("Güncelleme"), tr("Bir kez: ilk karede çizilir, script refresh() ile yeniden çizdirir."));
            if (const int k = EditorUI::Segmented("##svupd", kUpdates, 3, static_cast<int>(v.update)); k >= 0) {
                v.update = static_cast<SubViewportComponent::Update>(k);
                v.refresh();
            }
            static const char* kBackgrounds[] = { "Sahne", "Saydam", "Renk" };
            Property(tr("Arka plan"));
            if (const int k = EditorUI::Segmented("##svbg", kBackgrounds, 3, static_cast<int>(v.background)); k >= 0)
                v.background = static_cast<SubViewportComponent::Background>(k);
            if (v.background == SubViewportComponent::Background::Color) {
                Property(tr("Renk"));
                ImGui::ColorEdit4("##svclear", &v.clearColor.x, ImGuiColorEditFlags_NoInputs);
            }
            Property(tr("Ekran efektleri"), tr("Sahnenin parlama, renk ayarı ve vinyeti bu görüntüye de uygulanır."));
            ImGui::Checkbox("##svpost", &v.postEffects);
            Property(tr("Arayüzü çiz"), tr("Sahnenin arayüzü bu görüntüye de çizilir (mini haritada kapalı)."));
            ImGui::Checkbox("##svui", &v.drawUI);
        },
        [&viewName](SubViewportComponent& v) {
            const std::string path = std::string(SubViewports::kPrefix) + viewName;
            if (const unsigned tex = AssetManager::loadTexture(path)) {
                const float w = ImGui::GetContentRegionAvail().x;
                const float h = w * static_cast<float>(v.height) / static_cast<float>(std::max(1, v.width));
                // Hedef dokular alt-sol kökenli: V ters.
                ImGui::Image((ImTextureID)ImGuiBackend::textureId(tex), ImVec2(w, std::min(h, w)), ImVec2(0, 1), ImVec2(1, 0));
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped(tr("Göstermek için sprite, çokgen, arayüz resmi ya da materyal dokusunun görseli:"));
            ImGui::PopStyleColor();
            ImGui::TextUnformatted(path.c_str());
            if (v.update == SubViewportComponent::Update::Once && ImGui::SmallButton(tr("Yeniden çiz"))) v.refresh();
        });

    componentCard<Light2DComponent>(reg, e, "light", true,
        [](Light2DComponent& l) {
            Property(tr("Açık"));     ImGui::Checkbox("##lon", &l.enabled);
            Property(tr("Renk"));     ColorField3("##lcol", l.color);
            Property(tr("Enerji"));   EditorUI::SliderFloat("##len", &l.energy, 0.f, 8.f, "%.2f");
            Property(tr("Yarıçap"), tr("Işığın ulaştığı uzaklık."));
            ImGui::DragFloat("##lrad", &l.radius, 2.f, 1.f, 8192.f, tr("%.0f px"));
            Property(tr("Zayıflama"), tr("1 = doğrusal; büyüdükçe ışık merkezde toplanır."));
            EditorUI::SliderFloat("##lfall", &l.falloff, 0.25f, 4.f, "%.2f");
            Property(tr("Yükseklik"), tr("Normal map'li yüzeylerde ışığın açısı:\n"
                                  "alçak ışık kabartmaları daha çok gösterir."));
            ImGui::DragFloat("##lh", &l.height, 1.f, 1.f, 2048.f, tr("%.0f px"));
            Property(tr("Gölge"), tr("Işık Engelleyici'ler ve gölge düşüren tilemap'ler gölge yapar."));
            ImGui::Checkbox("##lsh", &l.shadows);
            if (l.shadows) {
                Property(tr("Gölge yumuşaklığı"));
                EditorUI::SliderFloat("##lsoft", &l.shadowSoftness, 0.f, 8.f, "%.1f");
            }
            Property(tr("Aydınlattığı katmanlar"), tr("Yalnız işaretli çizim katmanları bu ışıktan etkilenir\n"
                                               "(ör. fener uzak arka planı aydınlatmasın)."));
            layerMaskField("##lmask", l.layerMask);
        });

    // ── 3D: mesh, kamera, ışık, sprite ──────────────────────────────────
    componentCard<MeshRendererComponent>(reg, e, "mesh3d", true,
        [&reg, e](MeshRendererComponent& m) {
            static const char* const kSources[] = { "Şekil", "Model dosyası" };
            Property(tr("Kaynak"), tr("Motorun hazır şekli ya da projedeki .gltf / .glb / .obj modeli."));
            if (const int k = EditorUI::Segmented("##msrc", kSources, 2, static_cast<int>(m.source)); k >= 0)
                m.source = static_cast<MeshSource>(k);
            if (m.source == MeshSource::Primitive) {
                static const char* const kShapes[kPrimitiveShapeCount] = {
                    "Küp", "Küre", "Düzlem", "Silindir", "Kapsül", "Koni", "Dörtgen", "Simit" };
                const int cur = std::clamp(static_cast<int>(m.primitive), 0, kPrimitiveShapeCount - 1);
                Property(tr("Şekil"), tr("1 metrelik birim şekil; boyutu Ölçek'ten ayarla."));
                if (EditorUI::BeginCombo("##mshape", tr(kShapes[cur]))) {
                    for (int i = 0; i < kPrimitiveShapeCount; ++i)
                        if (ImGui::Selectable(tr(kShapes[i]), i == cur)) m.primitive = static_cast<PrimitiveShape>(i);
                    ImGui::EndCombo();
                }
            } else {
                Property(tr("Model"), tr("Projeden bir model seç ya da Proje panelinden sahneye sürükle.\n"
                                  ".gltf / .glb (önerilen) ve .obj (+ .mtl) açılır."));
                if (EditorUI::AssetField("##mmodel", m.modelPath, EditorUI::AssetKind::Model, tr("Model yok")))
                    m.meshIndex = -1;
                if (!m.modelPath.empty()) {
                    const std::shared_ptr<const ModelData> data = MeshLibrary::modelData(m.modelPath);
                    if (!data) {
                        Property("");
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.38f, 0.35f, 1.f));
                        ImGui::TextWrapped("%s", MeshLibrary::error(m.modelPath).c_str());
                        ImGui::PopStyleColor();
                    } else {
                        if (data->meshes.size() > 1) {
                            Property(tr("Parça"), tr("Modelin tamamı (düğüm dönüşümleriyle) ya da tek bir mesh'i."));
                            const bool whole = m.meshIndex < 0 || static_cast<size_t>(m.meshIndex) >= data->meshes.size();
                            const std::string preview = whole ? tr("Tamamı") : data->meshes[static_cast<size_t>(m.meshIndex)].name;
                            if (EditorUI::BeginCombo("##mpart", preview.c_str())) {
                                if (ImGui::Selectable(tr("Tamamı"), whole)) m.meshIndex = -1;
                                for (size_t i = 0; i < data->meshes.size(); ++i) {
                                    ImGui::PushID(static_cast<int>(i));
                                    const std::string& n = data->meshes[i].name;
                                    if (ImGui::Selectable(n.empty() ? "#" : n.c_str(), static_cast<int>(i) == m.meshIndex))
                                        m.meshIndex = static_cast<int>(i);
                                    ImGui::PopID();
                                }
                                ImGui::EndCombo();
                            }
                        }
                        Property(tr("Modelin malzemeleri"), tr("Açık: dosyadaki renk ve dokular (aşağıdaki renk çarpan olur).\n"
                                                        "Kapalı: aşağıdaki malzeme bütün modele uygulanır."));
                        ImGui::Checkbox("##mmats", &m.modelMaterials);
                        Property("");
                        ImGui::TextDisabled(tr("%zu mesh · %zu köşe · %zu üçgen"), data->meshes.size(),
                                            data->vertices.size(), data->indices.size() / 3);
                        if (!data->animations.empty() || data->skinned()) {
                            size_t joints = 0;
                            for (const ModelSkin& sk : data->skins) joints += sk.joints.size();
                            Property("");
                            ImGui::TextDisabled(tr("%zu animasyon · %zu kemik"), data->animations.size(), joints);
                            if (!data->animations.empty() && !reg.all_of<Animator3DComponent>(e)) {
                                Property("");
                                if (ImGui::Button(tr("Animasyonlarını oynat"), ImVec2(-FLT_MIN, 0.f)))
                                    reg.emplace<Animator3DComponent>(e);
                            }
                        }
                    }
                }
            }
            const bool own = m.source == MeshSource::Primitive || !m.modelMaterials;
            Property(tr("Renk"), own ? tr("Taban renk; dokuyla çarpılır. Saydamlık (alfa) < 1 ise yarı saydam çizilir.")
                                     : tr("Modelin renkleriyle çarpılır (beyaz = olduğu gibi)."));
            EditorUI::ColorField("##mcol", &m.color.x);
            if (own) {
                Property(tr("Doku"), tr("Taban renk dokusu (albedo)."));
                EditorUI::AssetField("##malb", m.texturePath, EditorUI::AssetKind::Image, tr("Dokusuz"));
                Property(tr("Metaliklik"), tr("0 = plastik, taş, ahşap; 1 = metal."));
                EditorUI::SliderFloat("##mmet", &m.metallic, 0.f, 1.f, "%.2f");
                Property(tr("Pürüzlülük"), tr("0 = ayna gibi parlak; 1 = mat."));
                EditorUI::SliderFloat("##mrough", &m.roughness, 0.f, 1.f, "%.2f");
                if (!m.unlit) {
                    Property(tr("Su dalgaları"), tr("Yatay yüzeyin ışığını ve yansımalarını hareketlendirir. Geometri sabit kalır."));
                    bool waves = m.waterStrength > 0.f;
                    if (ImGui::Checkbox("##mwaves", &waves)) m.waterStrength = waves ? 0.045f : 0.f;
                    if (waves) {
                        Property(tr("Dalga eğimi"));
                        EditorUI::SliderFloat("##mwaveSlope", &m.waterStrength, 0.001f, 0.5f, "%.3f");
                        Property(tr("Dalga boyu"));
                        EditorUI::SliderFloat("##mwaveLength", &m.waterLength, 0.05f, 100.f, "%.2f m");
                        Property(tr("Dalga yönü"));
                        EditorUI::SliderFloat("##mwaveDirection", &m.waterDirection, -180.f, 180.f, "%.1f°");
                        Property(tr("Hız çarpanı"));
                        EditorUI::SliderFloat("##mwaveSpeed", &m.waterSpeed, 0.f, 4.f, "%.2f");
                    }
                }
                Property(tr("Normal haritası"), tr("Yüzeye kabartma görünümü verir (ışıkla)."));
                EditorUI::AssetField("##mnorm", m.normalMapPath, EditorUI::AssetKind::Image, tr("Yok"));
                if (!m.normalMapPath.empty()) {
                    Property(tr("Kabartma gücü"));
                    EditorUI::SliderFloat("##mnstr", &m.normalStrength, 0.f, 4.f, "%.2f");
                }
                Property(tr("Metal/pürüzlülük haritası"), tr("glTF düzeni: yeşil kanal pürüzlülük, mavi kanal metaliklik."));
                EditorUI::AssetField("##mmr", m.metallicRoughnessPath, EditorUI::AssetKind::Image, tr("Yok"));
                Property(tr("Işıma"), tr("Kendi ışığı (ekran, lav, neon). Karanlıkta da görünür."));
                ColorField3("##memi", m.emissive);
                if (m.emissive != glm::vec3(0.f) || !m.emissivePath.empty()) {
                    Property(tr("Işıma gücü"), tr("1'in üstü sahnenin Parlama efektini besler."));
                    EditorUI::SliderFloat("##memis", &m.emissiveStrength, 0.f, 16.f, "%.2f");
                    Property(tr("Işıma haritası"));
                    EditorUI::AssetField("##memap", m.emissivePath, EditorUI::AssetKind::Image, tr("Yok"));
                }
                static const char* const kAlpha[] = { "Opak", "Kesik (yaprak, çit)", "Saydam (cam, su)", "Toplama (ışık, ateş)" };
                const int am = std::clamp(static_cast<int>(m.alphaMode), 0, 3);
                Property(tr("Saydamlık"), tr("Kesik: dokunun alfası eşiğin altındaysa o nokta çizilmez.\n"
                                      "Saydam: arkası görünür (arkadan öne sıralanır)."));
                if (EditorUI::BeginCombo("##malpha", tr(kAlpha[am]))) {
                    for (int i = 0; i < 4; ++i)
                        if (ImGui::Selectable(tr(kAlpha[i]), i == am)) m.alphaMode = static_cast<AlphaMode3D>(i);
                    ImGui::EndCombo();
                }
                if (m.alphaMode == AlphaMode3D::Cutout) {
                    Property(tr("Alfa eşiği"));
                    EditorUI::SliderFloat("##mcut", &m.alphaCutoff, 0.f, 1.f, "%.2f");
                }
                Property(tr("İki yüzlü"), tr("Arka yüz de çizilir (yaprak, kumaş, ince duvar)."));
                ImGui::Checkbox("##m2s", &m.doubleSided);
                Property(tr("Işıksız"), tr("Işık ve gölgeden etkilenmez; renk olduğu gibi görünür."));
                ImGui::Checkbox("##munlit", &m.unlit);
                Property(tr("Doku tekrarı"), tr("Doku yüzeyde kaç kez tekrarlanır (zemin, duvar)."));
                EditorUI::DragVec2("##muvs", &m.uvScale.x, 0.01f, 0.f, 0.f, "%.2f");
                Property(tr("Doku kayması"), tr("Dokuyu kaydırır; animasyonla akan su, kayan bant."));
                EditorUI::DragVec2("##muvo", &m.uvOffset.x, 0.005f, 0.f, 0.f, "%.3f");
                Property(tr("Filtre")); FilterField("##mfilter", m.filter);
                Property(tr("Tekrar")); WrapField("##mwrap", m.wrap);
            }
            Property(tr("Gölge düşürür")); ImGui::Checkbox("##mcast", &m.castShadows);
            Property(tr("Gölge alır"));    ImGui::Checkbox("##mrecv", &m.receiveShadows);
        });

    componentCard<Camera3DComponent>(reg, e, "cam3d", true,
        [](Camera3DComponent& c) {
            Property(tr("Ana kamera"), tr("Oyun bu kameradan görünür. 3D kamera varken 2D kamera\n"
                                   "yalnız arayüz ve 2D katmanlar içindir."));
            ImGui::Checkbox("##c3primary", &c.primary);
            static const char* const kProj[] = { "Perspektif", "Ortografik" };
            Property(tr("İzdüşüm"), tr("Ortografik: uzaktaki nesne küçülmez (izometrik, 2.5D, strateji)."));
            if (const int k = EditorUI::Segmented("##c3proj", kProj, 2, static_cast<int>(c.projection)); k >= 0)
                c.projection = static_cast<Projection3D>(k);
            if (c.projection == Projection3D::Perspective) {
                Property(tr("Görüş açısı"), tr("Dikey görüş açısı (derece). Büyüdükçe daha geniş görünür."));
                EditorUI::SliderFloat("##c3fov", &c.fov, 10.f, 120.f, "%.0f°");
            } else {
                Property(tr("Görünen boy"), tr("Ekranın yüksekliğine sığan dünya (metre)."));
                ImGui::DragFloat("##c3ortho", &c.orthoSize, 0.05f, 0.01f, 10000.f, tr("%.2f m"));
            }
            Property(tr("Yakın / uzak"), tr("Bu uzaklıklar arası çizilir (metre). Yakını çok küçültmek\n"
                                     "uzakta titreşen yüzeylere yol açar."));
            float clip[2] = { c.nearPlane, c.farPlane };
            if (EditorUI::DragVec2("##c3clip", clip, 0.05f, 0.f, 0.f, "%.2f")) {
                c.nearPlane = std::max(clip[0], 0.001f);
                c.farPlane = std::max(clip[1], c.nearPlane + 0.01f);
            }
            Property(tr("Takip et"), tr("Bir nesnenin ADI ya da GRUP adı. Boşsa kamera sabit durur."));
            InputTextStd("##c3follow", c.followTag);
            if (!c.followTag.empty()) {
                Property(tr("Takip uzaklığı"), tr("Hedefe göre kameranın yeri (metre, dünya ekseninde)."));
                EditorUI::DragVec3("##c3off", &c.followOffset.x, 0.05f, 0.f, 0.f, "%.2f");
                Property(tr("Yumuşaklık"), tr("0 = anında. Büyüdükçe daha yumuşak (saniye)."));
                ImGui::DragFloat("##c3smooth", &c.followSmoothing, 0.01f, 0.f, 2.f, tr("%.2f sn"));
                Property(tr("Hedefe bak")); ImGui::Checkbox("##c3look", &c.lookAtTarget);
            }
        });

    componentCard<Light3DComponent>(reg, e, "light3d", true,
        [](Light3DComponent& l) {
            static const char* const kTypes[] = { "Güneş", "Nokta", "Spot" };
            Property(tr("Tür"), tr("Güneş: bütün sahne aynı yönden (konumu önemsiz).\n"
                            "Nokta: her yöne, menzile kadar. Spot: nesnenin önüne (-Z) koni."));
            if (const int k = EditorUI::Segmented("##l3type", kTypes, 3, static_cast<int>(l.type)); k >= 0)
                l.type = static_cast<LightType3D>(k);
            Property(tr("Açık"));  ImGui::Checkbox("##l3on", &l.enabled);
            Property(tr("Renk"));  ColorField3("##l3col", l.color);
            Property(tr("Güç"));   EditorUI::SliderFloat("##l3int", &l.intensity, 0.f, 16.f, "%.2f");
            if (l.type != LightType3D::Directional) {
                Property(tr("Menzil"), tr("Işığın sıfıra indiği uzaklık (metre)."));
                ImGui::DragFloat("##l3range", &l.range, 0.05f, 0.01f, 10000.f, tr("%.2f m"));
            }
            if (l.type == LightType3D::Spot) {
                Property(tr("Spot açısı"), tr("Koninin yarım açısı (derece)."));
                EditorUI::SliderFloat("##l3ang", &l.spotAngle, 1.f, 89.f, "%.0f°");
                Property(tr("Kenar yumuşaklığı"));
                EditorUI::SliderFloat("##l3blend", &l.spotBlend, 0.f, 1.f, "%.2f");
            }
            Property(tr("Gölge"), l.type == LightType3D::Directional
                ? tr("Gölgeyi ilk gölgeli güneş düşürür; ayarları sahnenin 3D ortamında.")
                : tr("Kameraya en yakın gölgeli nokta ve spot ışıklar ortak bir gölge\n"
                     "atlasını paylaşır (16 karo: spot 1, nokta 6). Sığmayan ışık\n"
                     "gölgesiz kalır; ayarları sahnenin 3D ortamında."));
            ImGui::Checkbox("##l3sh", &l.castShadows);
            if (l.castShadows && l.type != LightType3D::Directional) {
                Property(tr("Taşıyanı yok say"), tr("Işığı taşıyan nesne (ışığın ebeveyni ve onun altındakiler)\n"
                                                 "bu ışığın gölgesini düşürmez: elde tutulan fener,\n"
                                                 "içinde ışık olan lamba gövdesi."));
                ImGui::Checkbox("##l3shp", &l.shadowIgnoresParent);
            }
        });

    componentCard<Sprite3DComponent>(reg, e, "sprite3d", true,
        [&reg, e](Sprite3DComponent& s) {
            if (!reg.all_of<SpriteComponent>(e)) {
                Property("");
                ImGui::TextWrapped("%s", tr("Görseli Sprite bileşeninden alır: nesneye bir Sprite ekle."));
                Property("");
                if (ImGui::Button(tr("Sprite ekle"))) {
                    auto& sp = reg.emplace<SpriteComponent>(e);
                    sp.textureID = Renderer2D::getWhiteTextureID();
                    sp.size = { 100.f, 100.f };
                }
            }
            static const char* const kBill[] = { "Yok", "Tam", "Dikey" };
            Property(tr("Kameraya dön"), tr("Tam: hep kameraya bakar (parçacık, ikon).\n"
                                     "Dikey: yalnız dik eksende döner (karakter, ağaç).\n"
                                     "Yok: nesnenin kendi açısında durur (tabela, duvar resmi)."));
            if (const int k = EditorUI::Segmented("##s3bb", kBill, 3, static_cast<int>(s.billboard)); k >= 0)
                s.billboard = static_cast<Billboard3D>(k);
            Property(tr("Piksel boyu"), tr("Bir pikselin dünyadaki boyu (metre). 0.01: 100 px = 1 m."));
            ImGui::DragFloat("##s3px", &s.pixelSize, 0.0001f, 0.00001f, 10.f, tr("%.4f m"));
            Property(tr("Merkez kayması"), tr("Piksel. Ayakları zemine oturtmak için y = boyun yarısı."));
            EditorUI::DragVec2("##s3off", &s.offset.x, 1.f);
            Property(tr("Işıktan etkilenir")); ImGui::Checkbox("##s3shade", &s.shaded);
            static const char* const kAlpha[] = { "Opak", "Kesik (yaprak, çit)", "Saydam (cam, su)", "Toplama (ışık, ateş)" };
            const int am = std::clamp(static_cast<int>(s.alphaMode), 0, 3);
            Property(tr("Saydamlık"));
            if (EditorUI::BeginCombo("##s3alpha", tr(kAlpha[am]))) {
                for (int i = 0; i < 4; ++i)
                    if (ImGui::Selectable(tr(kAlpha[i]), i == am)) s.alphaMode = static_cast<AlphaMode3D>(i);
                ImGui::EndCombo();
            }
            if (s.alphaMode == AlphaMode3D::Cutout) {
                Property(tr("Alfa eşiği"));
                EditorUI::SliderFloat("##s3cut", &s.alphaCutoff, 0.f, 1.f, "%.2f");
            }
            Property(tr("İki yüzlü")); ImGui::Checkbox("##s32s", &s.doubleSided);
            Property(tr("Gölge düşürür")); ImGui::Checkbox("##s3cast", &s.castShadows);
        });

    componentCard<ParticleEmitter3DComponent>(reg, e, "pe3d", true,
        [&reg, e](ParticleEmitter3DComponent& p) {
            Property(tr("Yayıyor"), tr("Kapanınca yeni parçacık doğmaz, yaşayanlar ömrünü tamamlar."));
            ImGui::Checkbox("##p3emit", &p.emitting);
            Property(tr("Bitince sil"), tr("Oyunda yayma kapalıyken son parçacık da sönünce nesne\n"
                                    "silinir (tek seferlik patlama, toz bulutu)."));
            ImGui::Checkbox("##p3auto", &p.autoDestroy);
            Property(tr("Düzenlerken göster")); ImGui::Checkbox("##p3prev", &p.preview);
            Property(tr("Sıklık"));  ImGui::DragFloat("##p3rate", &p.rate, 0.5f, 0.f, 5000.f, tr("%.0f /sn"));
            Property(tr("En çok"));  ImGui::DragInt("##p3max", &p.maxParticles, 4, 1, 100000);
            Property(tr("Ömür"));
            ImGui::DragFloatRange2("##p3life", &p.lifeMin, &p.lifeMax, 0.02f, 0.05f, 60.f, tr("%.2f sn"), tr("%.2f sn"));
            static const char* const kShapes[] = { "Nokta", "Küre", "Kutu" };
            Property(tr("Çıkış şekli"), tr("Parçacıkların doğduğu yer: yayıcının noktası, bir küre ya da\n"
                                    "bir kutu (nesneyle birlikte döner ve ölçeklenir)."));
            if (const int k = EditorUI::Segmented("##p3shape", kShapes, 3, static_cast<int>(p.shape)); k >= 0)
                p.shape = static_cast<EmitShape3D>(k);
            if (p.shape == EmitShape3D::Sphere) {
                Property(tr("Yarıçap"));
                ImGui::DragFloat("##p3rad", &p.radius, 0.01f, 0.f, 1000.f, tr("%.2f m"));
            } else if (p.shape == EmitShape3D::Box) {
                Property(tr("Kutu boyutu"));
                EditorUI::DragVec3("##p3box", &p.boxSize.x, 0.01f, 0.f, 1e4f, "%.2f");
            }
            Property(tr("Yön"), tr("Nesneye göre. Saçılma bu yönün çevresindeki koninin yarım açısı."));
            EditorUI::DragVec3("##p3dir", &p.direction.x, 0.01f, 0.f, 0.f, "%.2f");
            Property(tr("Saçılma"), tr("0: hepsi aynı yöne. 180: her yöne."));
            EditorUI::SliderFloat("##p3spread", &p.spread, 0.f, 180.f, "%.0f°");
            Property(tr("Hız"));
            ImGui::DragFloatRange2("##p3speed", &p.speedMin, &p.speedMax, 0.02f, 0.f, 1000.f, tr("%.2f m/sn"),
                                   tr("%.2f m/sn"));
            Property(tr("Yerçekimi"), tr("Dünya yönünde ivme (m/sn²). Duman için hafif yukarı."));
            EditorUI::DragVec3("##p3grav", &p.gravity.x, 0.02f, 0.f, 0.f, "%.2f");
            Property(tr("Sönüm"), tr("Hız her saniye bu oranda azalır: duman, toz yavaşlar."));
            ImGui::DragFloat("##p3drag", &p.drag, 0.01f, 0.f, 50.f, "%.2f");
            Property(tr("Boyut"));
            ImGui::DragFloatRange2("##p3size", &p.sizeStart, &p.sizeEnd, 0.005f, 0.f, 100.f, tr("baş %.2f m"),
                                   tr("son %.2f m"));
            Property(tr("Renk (baş)")); EditorUI::ColorField("##p3c0", &p.colorStart.x);
            Property(tr("Renk (son)")); EditorUI::ColorField("##p3c1", &p.colorEnd.x);
            Property(tr("Görsel"));
            EditorUI::AssetField("##p3tex", p.texturePath, EditorUI::AssetKind::Image, tr("Yumuşak nokta"));
            static const char* const kBlend[] = { "Toplama", "Saydam" };
            Property(tr("Karışım"), tr("Toplama: ateş, kıvılcım, büyü (üst üste bindikçe parlar).\n"
                                "Saydam: duman, toz (arkadan öne sıralanır)."));
            if (const int k = EditorUI::Segmented("##p3blend", kBlend, 2, p.additive ? 0 : 1); k >= 0)
                p.additive = k == 0;
            Property(tr("Işıktan etkilenir"), tr("Duman ve toz sahnenin ışığıyla aydınlanır; kapalıyken\n"
                                          "kendi renginde parlar (ateş, büyü)."));
            ImGui::Checkbox("##p3lit", &p.lit);
            Property(tr("Dünyada kalır"), tr("Açık: yayıcı hareket edince parçacıklar yerinde kalır (iz).\n"
                                       "Kapalı: yayıcıyla birlikte taşınır (meşale alevi)."));
            ImGui::Checkbox("##p3world", &p.worldSpace);
            Property("");
            if (ImGui::Button(tr("Önizleme patlaması"), ImVec2(-FLT_MIN, 0.f)))
                Particles3D::burst(reg, e, 40);
        });

    // ── 3D fizik ────────────────────────────────────────────────────────
    componentCard<RigidBody3DComponent>(reg, e, "rb3d", true,
        [&reg, e](RigidBody3DComponent& rb) {
            using T = RigidBody3DComponent::BodyType;
            static const char* const kTypes[] = { "Sabit", "Dinamik", "Kinematik" };
            Property(tr("Tür"), tr("Sabit: hiç kıpırdamaz (zemin, duvar, kaya).\n"
                            "Dinamik: yerçekimi ve çarpışmalarla hareket eder (kutu, top, fıçı).\n"
                            "Kinematik: Transform'unu kod ya da animasyon sürer, önündekini\n"
                            "iter ve üstündekini taşır (asansör, kapı, hareketli platform)."));
            if (const int k = EditorUI::Segmented("##rb3type", kTypes, 3, std::clamp(static_cast<int>(rb.type), 0, 2)); k >= 0)
                rb.type = static_cast<T>(k);
            if (rb.type == T::Dynamic) {
                Property(tr("Kütle"), tr("Çarpışmada kimin kimi ittiğini belirler; düşme hızını değiştirmez."));
                ImGui::DragFloat("##rb3mass", &rb.mass, 0.05f, 0.001f, 1e6f, tr("%.2f kg"));
                Property(tr("Yerçekimi çarpanı"), tr("Sahnenin 3D yerçekimi × bu değer (0 = süzülür, eksi = yükselir)."));
                ImGui::DragFloat("##rb3gs", &rb.gravityScale, 0.05f, -10.f, 10.f, "%.2f×");
                Property(tr("Hava direnci"), tr("Hareketi yavaşlatır (0 = hiç)."));
                ImGui::DragFloat("##rb3ld", &rb.linearDamping, 0.01f, 0.f, 50.f, "%.2f");
                Property(tr("Dönme direnci"), tr("Dönüşü yavaşlatır: yuvarlanan nesne sonunda durur (0 = hiç)."));
                ImGui::DragFloat("##rb3ad", &rb.angularDamping, 0.01f, 0.f, 50.f, "%.2f");
                Property(tr("Dönmeyi kilitle"), tr("Seçili eksenler etrafında dönmez.\n"
                                            "X ve Z: devrilmeyen nesne (karakter, fıçı).\n"
                                            "Y: hep aynı yöne bakar."));
                ImGui::Checkbox("X##rb3lx", &rb.lockRotationX);
                ImGui::SameLine();
                ImGui::Checkbox("Y##rb3ly", &rb.lockRotationY);
                ImGui::SameLine();
                ImGui::Checkbox("Z##rb3lz", &rb.lockRotationZ);
                Property(tr("Hızlı nesne"), tr("Çok hızlı nesnelerin (mermi, top) ince duvarlardan geçmesini önler."));
                ImGui::Checkbox("##rb3ccd", &rb.continuous);
                Property(tr("Uyuyabilir"), tr("Duran gövde hesaplanmaz (büyük sahnelerde çok hızlandırır). "
                                       "Bir şey çarpınca kendiliğinden uyanır."));
                ImGui::Checkbox("##rb3sleep", &rb.canSleep);
            }
            // Gövdenin şekli kendi ya da alt nesnelerinin çarpıştırıcılarıdır.
            std::vector<entt::entity> subtree;
            Hierarchy::collectSubtree(reg, e, subtree);
            const bool shaped = std::any_of(subtree.begin(), subtree.end(), [&reg](entt::entity x) {
                return reg.all_of<Collider3DComponent>(x);
            });
            if (!shaped) {
                Property("");
                ImGui::TextWrapped("%s", tr("Şekli yok: gövde, nesnede ya da alt nesnelerinde bir Çarpıştırıcı 3D ister."));
                Property("");
                if (ImGui::Button(tr("Çarpıştırıcı ekle"), ImVec2(-FLT_MIN, 0.f)))
                    Physics3D::autoCollider(reg, e, reg.emplace<Collider3DComponent>(e));
            }
        });

    componentCard<Collider3DComponent>(reg, e, "col3d", true,
        [&reg, e](Collider3DComponent& c) {
            using S = Collider3DComponent::Shape;
            static const char* const kShapes[] = { "Kutu", "Küre", "Kapsül", "Silindir", "Dışbükey kabuk", "Mesh yüzeyi" };
            const bool hasMesh = reg.all_of<MeshRendererComponent>(e);
            const int si = std::clamp(static_cast<int>(c.shape), 0, 5);
            Property(tr("Şekil"), tr("Kutu, küre, kapsül, silindir: en hızlıları.\n"
                              "Dışbükey kabuk: mesh'i saran gergin kabuk (kaya, araç).\n"
                              "Mesh yüzeyi: mesh'in tam yüzeyi (arazi, bina, merdiven);\n"
                              "hareket eden gövdede dışbükey kabuğa döner."));
            if (EditorUI::BeginCombo("##c3shape", tr(kShapes[si]))) {
                for (int i = 0; i < 6; ++i) {
                    const bool needsMesh = i >= static_cast<int>(S::ConvexHull);
                    if (needsMesh && !hasMesh) continue;
                    if (ImGui::Selectable(tr(kShapes[i]), i == si) && i != si) {
                        c.shape = static_cast<S>(i);
                        Physics3D::fitToMesh(reg, e, c);
                    }
                }
                ImGui::EndCombo();
            }
            switch (c.shape) {
            case S::Box:
                Property(tr("Boyut"), tr("Metre; nesnenin ölçeğiyle çarpılır."));
                EditorUI::DragVec3("##c3size", &c.size.x, 0.01f, 0.f, 1e5f, "%.2f");
                break;
            case S::Sphere:
                Property(tr("Yarıçap"));
                ImGui::DragFloat("##c3rad", &c.radius, 0.01f, 0.001f, 1e5f, tr("%.2f m"));
                break;
            case S::Capsule:
            case S::Cylinder:
                Property(tr("Yarıçap"));
                ImGui::DragFloat("##c3rad", &c.radius, 0.01f, 0.001f, 1e5f, tr("%.2f m"));
                Property(tr("Boy"), c.shape == S::Capsule ? tr("Toplam boy (iki yarım küre dahil), Y ekseninde.")
                                                          : tr("Toplam boy, Y ekseninde."));
                ImGui::DragFloat("##c3h", &c.height, 0.01f, 0.001f, 1e5f, tr("%.2f m"));
                break;
            case S::ConvexHull:
            case S::Mesh:
                if (!hasMesh) {
                    Property("");
                    ImGui::TextWrapped("%s", tr("Nesnede Mesh yok: yerine 1 m kutu kullanılır."));
                }
                break;
            }
            if (c.shape != S::ConvexHull && c.shape != S::Mesh) {
                Property(tr("Kaydırma"), tr("Nesnenin merkezine göre (metre)."));
                EditorUI::DragVec3("##c3off", &c.offset.x, 0.01f, 0.f, 0.f, "%.2f");
                if (hasMesh) {
                    Property("");
                    if (ImGui::Button(tr("Mesh'e uydur"), ImVec2(-FLT_MIN, 0.f))) Physics3D::fitToMesh(reg, e, c);
                }
            }
            Property(tr("Tetik"), tr("İçinden geçilir; yalnız giriş ve çıkış algılanır\n"
                              "(onCollision / onCollisionEnd): kapı alanı, toplanan altın."));
            ImGui::Checkbox("##c3trig", &c.isTrigger);
            if (!c.isTrigger) {
                Property(tr("Sürtünme"));
                ImGui::DragFloat("##c3fr", &c.friction, 0.01f, 0.f, 5.f, "%.2f");
                Property(tr("Esneklik"), tr("0 = sekmez, 1 = tam seker."));
                ImGui::DragFloat("##c3rs", &c.restitution, 0.01f, 0.f, 1.f, "%.2f");
            }
            const bool body = reg.any_of<RigidBody3DComponent, CharacterBody3DComponent>(e);
            if (!body && !c.isTrigger) {
                Property("");
                ImGui::TextDisabled("%s", tr("Gövdesiz: sabit engel (zemin, duvar)."));
            }
        },
        [this](Collider3DComponent& c) { drawCollisionLayers(m_layers, c.categoryBits, c.maskBits, onEditLayers); });

    componentCard<CharacterBody3DComponent>(reg, e, "char3d", true,
        [&reg, e](CharacterBody3DComponent& c) {
            if (!reg.all_of<Collider3DComponent>(e)) {
                Property(tr("Şekil"));
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", tr("2 m boy, 0,5 m yarıçap kapsül"));
            }
            Property(tr("Yerçekimi çarpanı"), tr("Havadayken sahnenin 3D yerçekimi × bu değer."));
            ImGui::DragFloat("##ch3grav", &c.gravityScale, 0.05f, -10.f, 10.f, "%.2f×");
            Property(tr("En dik zemin"), tr("Bu açıdan dik yüzey duvar sayılır: üstünde durulmaz, kayılır."));
            ImGui::DragFloat("##ch3floor", &c.floorMaxAngle, 0.5f, 1.f, 89.f, "%.0f°");
            Property(tr("Basamak yüksekliği"), tr("Bu yüksekliğe kadar basamağa ve kaldırıma kendiliğinden çıkar."));
            ImGui::DragFloat("##ch3step", &c.stepHeight, 0.01f, 0.f, 2.f, tr("%.2f m"));
            Property(tr("Zemine yapışma"), tr("Yokuş ve merdiven inerken zeminden kopmama payı."));
            ImGui::DragFloat("##ch3snap", &c.floorSnap, 0.01f, 0.f, 2.f, tr("%.2f m"));
            Property(tr("Kütle"), tr("Durduğu platforma ve dinamik nesnelere bindirdiği ağırlık."));
            ImGui::DragFloat("##ch3mass", &c.mass, 0.5f, 0.f, 10000.f, tr("%.0f kg"));
            Property(tr("İtme gücü"), tr("Çarptığı dinamik nesneleri iter (0 = itemez)."));
            ImGui::DragFloat("##ch3push", &c.pushForce, 0.05f, 0.f, 20.f, "%.2f");
        });

    // ── 3D model animasyonu ve kemiğe bağlama ───────────────────────────
    if (animation3DPreview != entt::null && (!reg.valid(animation3DPreview) || playing ||
                                             !reg.all_of<Animator3DComponent>(animation3DPreview)))
        animation3DPreview = entt::null;
    componentCard<Joint3DComponent>(reg, e, "joint3d", true,
        [&reg, e](Joint3DComponent& j) {
            static const char* const kTypes[] = { "Menteşe", "Bilye", "Ray", "Kaynak", "Yay", "İp" };
            static const char* const kHelp[] = {
                "Eksen çevresinde döner (kapı, tekerlek, değirmen).",
                "Nokta çevresinde her yöne döner (sarkaç, zincir halkası).",
                "Yalnız eksen boyunca kayar (asansör, piston, çekmece).",
                "Birlikte hareket eder; kopma kuvvetiyle dağılan yapı.",
                "İki nokta arasındaki boya doğru çeker (amortisör).",
                "En çok boy kadar uzaklaşır, gevşeyebilir (sarkan lamba).",
            };
            using T = JointType3D;
            const int type = std::clamp(static_cast<int>(j.type), 0, 5);
            Property(tr("Tür"), tr(kHelp[type]));
            if (EditorUI::BeginCombo("##j3type", tr(kTypes[type]))) {
                for (int i = 0; i < 6; ++i)
                    if (ImGui::Selectable(tr(kTypes[i]), i == type)) j.type = static_cast<T>(i);
                ImGui::EndCombo();
            }
            if (!reg.any_of<RigidBody3DComponent>(e)) {
                Property("");
                ImGui::TextWrapped("%s", tr("Eklem bu nesnenin Fizik Gövdesi 3D'sini bağlar: nesneye bir gövde ekle."));
            }
            Property(tr("Bağlı nesne"), tr("Adı ya da grubu. Boş bırakılırsa dünyaya sabitlenir.\n"
                                    "Bağlı nesnede de Fizik Gövdesi 3D olmalı."));
            InputTextStd("##j3conn", j.connectedTo);
            Property(tr("Bağlantı noktası"), tr("Bu nesnede, yerel (m). Menteşe, bilye ve ray bu noktadan bağlanır."));
            EditorUI::DragVec3("##j3anc", &j.anchor.x, 0.01f, 0.f, 0.f, "%.2f");
            const bool distance = j.type == T::Spring || j.type == T::Rope;
            if (distance) {
                Property(tr("Öbür uç"), j.connectedTo.empty()
                    ? tr("Dünyada, bağlantı noktasına göre (m): (0, 2, 0) → 2 m yukarıdan sarkar.")
                    : tr("Bağlı nesnede, yerel (m)."));
                EditorUI::DragVec3("##j3canc", &j.connectedAnchor.x, 0.01f, 0.f, 0.f, "%.2f");
                Property(tr("Boy"), tr("0 = başlangıçtaki uzaklık."));
                ImGui::DragFloat("##j3len", &j.length, 0.01f, 0.f, 10000.f, tr("%.2f m"));
            }
            if (j.type == T::Spring) {
                Property(tr("Sertlik"), tr("Hz. Büyüdükçe yay sertleşir; 0 katı çubuk."));
                ImGui::DragFloat("##j3hz", &j.stiffness, 0.1f, 0.f, 60.f, tr("%.1f Hz"));
                Property(tr("Sönüm"), tr("0 = sürekli salınır, 1 = salınmadan durur."));
                ImGui::DragFloat("##j3damp", &j.damping, 0.01f, 0.f, 2.f, "%.2f");
            }
            if (j.type == T::Hinge || j.type == T::Slider || j.type == T::Ball) {
                Property(tr("Eksen"), j.type == T::Hinge  ? tr("Dönme ekseni (bu nesneye göre). Kapı için (0, 1, 0).")
                                    : j.type == T::Slider ? tr("Kayma yönü (bu nesneye göre). Asansör için (0, 1, 0).")
                                                          : tr("Koni sınırının ekseni (bu nesneye göre)."));
                EditorUI::DragVec3("##j3axis", &j.axis.x, 0.01f, -1.f, 1.f, "%.2f");
                Property(tr("Sınır"), j.type == T::Hinge  ? tr("Dönme açısı sınırı (derece; başlangıç duruşu 0).")
                                    : j.type == T::Slider ? tr("Kayma sınırı (m; başlangıç konumu 0).")
                                                          : tr("Eksenden en çok sapma (koni yarım açısı)."));
                ImGui::Checkbox("##j3lim", &j.useLimits);
                if (j.useLimits) {
                    if (j.type == T::Ball) {
                        Property(tr("Koni açısı"));
                        EditorUI::SliderFloat("##j3cone", &j.upper, 0.f, 180.f, "%.0f°");
                    } else {
                        Property(tr("Alt / üst"));
                        EditorUI::DragVec2("##j3limv", &j.lower, j.type == T::Hinge ? 1.f : 0.01f, -100000.f, 100000.f,
                                           j.type == T::Hinge ? "%.0f°" : tr("%.2f m"));
                    }
                }
            }
            if (j.type == T::Hinge || j.type == T::Slider) {
                Property(tr("Motor"), tr("Sabit hızla döndürür ya da kaydırır."));
                ImGui::Checkbox("##j3mot", &j.motor);
                if (j.motor) {
                    Property(tr("Hız"));
                    ImGui::DragFloat("##j3ms", &j.motorSpeed, j.type == T::Slider ? 0.01f : 1.f, -100000.f, 100000.f,
                                     j.type == T::Slider ? tr("%.2f m/sn") : tr("%.0f °/sn"));
                    Property(tr("Güç"), j.type == T::Slider ? tr("En büyük kuvvet (N).") : tr("En büyük tork (N·m)."));
                    ImGui::DragFloat("##j3mf", &j.maxMotorForce, 10.f, 0.f, 1e7f, "%.0f");
                }
            }
            if (!j.connectedTo.empty()) {
                Property(tr("Birbirine çarpsın")); ImGui::Checkbox("##j3coll", &j.collideConnected);
            }
            Property(tr("Kopma kuvveti"), tr("Eklem bu kuvveti (N) ya da torku (N·m) aşınca kopar. 0 = kopmaz."));
            ImGui::DragFloat("##j3break", &j.breakForce, 10.f, 0.f, 1e8f, j.breakForce > 0.f ? "%.0f" : tr("kopmaz"));
            if (j.broken) {
                Property("");
                ImGui::TextDisabled("%s", tr("Koptu."));
            }
        });

    componentCard<Animator3DComponent>(reg, e, "anim3d", true,
        [this, &reg, e](Animator3DComponent& a) {
            const std::shared_ptr<const ModelData> model = Animation3D::modelOf(reg, e);
            if (!model) {
                Property("");
                ImGui::TextWrapped("%s", tr("Bu nesnenin Mesh bileşeni bir model dosyası (.gltf / .glb) göstermeli."));
                return;
            }
            if (model->animations.empty()) {
                Property("");
                ImGui::TextWrapped("%s", tr("Modelde animasyon yok."));
                return;
            }
            const std::string shown = a.clip.empty() ? model->animations.front().name : a.clip;
            const int index = model->findAnimation(shown);
            Property(tr("Animasyon"), tr("Oyun başlayınca oynayan klip. Script'ten playAnimation3D(\"ad\")\n"
                                         "ya da Animasyon Ağacı'nın durumlarıyla değişir."));
            const std::string preview = index >= 0 ? shown : shown + tr(" (modelde yok)");
            if (EditorUI::BeginCombo("##a3clip", preview.c_str())) {
                for (size_t i = 0; i < model->animations.size(); ++i) {
                    const ModelAnimation& clip = model->animations[i];
                    ImGui::PushID(static_cast<int>(i));
                    char label[160];
                    std::snprintf(label, sizeof(label), tr("%s  ·  %.2f sn"), clip.name.c_str(), clip.duration);
                    if (ImGui::Selectable(label, static_cast<int>(i) == index)) a.clip = clip.name;
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
            Property(tr("Başlangıçta oynat"), tr("Kapalıyken klip ilk karesinde bekler; script playAnimation3D ile başlatır."));
            ImGui::Checkbox("##a3play", &a.playing);
            Property(tr("Döngü"), tr("Sona gelince başa döner. Kapalıyken son karede kalır\n"
                                     "ve onAnimationFinished3D çağrılır."));
            ImGui::Checkbox("##a3loop", &a.loop);
            Property(tr("Hız"), tr("1 = normal, 2 = iki kat, negatif = geriye."));
            ImGui::DragFloat("##a3speed", &a.speed, 0.01f, -4.f, 4.f, "%.2f×");
            Property(tr("Geçiş süresi"), tr("Klip değişince öncekinden bu sürede yumuşakça geçilir (0 = anında)."));
            ImGui::DragFloat("##a3blend", &a.blendTime, 0.01f, 0.f, 2.f, tr("%.2f sn"));
            if (!playing && index >= 0) {
                const float duration = model->animations[static_cast<size_t>(index)].duration;
                const bool previewing = animation3DPreview == e;
                Property(tr("Önizleme"), tr("Klibi sahne görünümünde oynatır (oyun dışında; sahneye kaydedilmez)."));
                if (ImGui::Button(previewing ? tr("Durdur") : tr("Önizle"), ImVec2(-FLT_MIN, 0.f)))
                    animation3DPreview = previewing ? entt::null : e;
                Property(tr("Zaman"));
                float t = std::clamp(a.time, 0.f, std::max(duration, 0.f));
                if (ImGui::SliderFloat("##a3time", &t, 0.f, std::max(duration, 1e-3f), tr("%.2f sn"))) {
                    a.time = t;
                    animation3DPreview = entt::null;   // elle konumlanınca önizleme durur
                }
            }
        });
    componentCard<BoneAttachment3DComponent>(reg, e, "bone3d", true,
        [&reg, e](BoneAttachment3DComponent& b) {
            const entt::entity owner = Hierarchy::parent(reg, e);
            const std::vector<std::string> names = owner != entt::null ? Animation3D::bones(reg, owner)
                                                                       : std::vector<std::string>{};
            if (names.empty()) {
                Property("");
                ImGui::TextWrapped("%s", tr("Ebeveyn nesne bir model göstermeli (Mesh: model dosyası); "
                                            "bu nesne onun seçilen kemiğini izler."));
                return;
            }
            Property(tr("Kemik"), tr("Bu nesne her kare kemiğin konumunu, açısını ve ölçeğini alır.\n"
                                     "Görünen eşya (kılıç, şapka) bunun çocuğu olur; kaydırma onda verilir."));
            if (EditorUI::BeginCombo("##b3bone", b.bone.empty() ? tr("Kemik seç") : b.bone.c_str())) {
                for (size_t i = 0; i < names.size(); ++i) {
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::Selectable(names[i].c_str(), names[i] == b.bone)) b.bone = names[i];
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        });

    // ── Işık engelleyici ────────────────────────────────────────────────
    {
        const SpriteComponent* sp = reg.try_get<SpriteComponent>(e);
        componentCard<LightOccluder2DComponent>(reg, e, "occ", true,
            [sp](LightOccluder2DComponent& o) {
                Property(tr("Kapalı"), tr("Son nokta ilkine bağlanır (çokgen)."));
                ImGui::Checkbox("##oclosed", &o.closed);
                Property(tr("Önü aydınlık"), tr("Işığa bakan yüz aydınlık kalır, gölge nesnenin\n"
                                         "ARKASINDAN başlar (kasa, duvar). Kapalıyken\n"
                                         "çokgenin içi de gölgede kalır."));
                ImGui::Checkbox("##ofront", &o.frontLit);
                if (sp) {
                    Property("");
                    if (ImGui::Button(tr("Görsele sığdır"), ImVec2(-FLT_MIN, 0.f))) {
                        const glm::vec2 h = sp->size * 0.5f;
                        o.points = { { -h.x, -h.y }, { h.x, -h.y }, { h.x, h.y }, { -h.x, h.y } };
                    }
                }
                PointsField(o.points, 2);
            });
    }

    // ── Shader materyali ────────────────────────────────────────────────
    componentCard<ShaderMaterialComponent>(reg, e, "shadermat", true,
        [this](ShaderMaterialComponent& m) {
            Property(tr("Shader"), tr("Godot benzeri .shader dosyası (Proje panelinden\n"
                               "sürükleyip bırakabilirsin). Kaydettiğinde motor\n"
                               "yeniden derler; sahnede hemen görünür."));
            std::string path = m.shaderPath;
            if (EditorUI::AssetField("##shpath", path, EditorUI::AssetKind::Shader, tr("Shader seç")))
                m.setShader(path);
            Property("");
            const float third = (ImGui::GetContentRegionAvail().x - 8.f) / 3.f;
            // Hazır efektler (C2.11): boş materyalde öne çıkar.
            const bool emptyMaterial = m.shaderPath.empty();
            if (emptyMaterial) {
                ImGui::PushStyleColor(ImGuiCol_Button, EditorTheme::pal().accentLo);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, EditorTheme::pal().accent);
            }
            if (ImGui::Button(tr("Hazır efekt..."), ImVec2(third, 0.f))) ImGui::OpenPopup("##shader_gallery");
            if (emptyMaterial) ImGui::PopStyleColor(2);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                ImGui::SetTooltip(tr("Dalga, kontur, çözülme, su, şok dalgası...: projeye kopyalanır,\n"
                                  "sonra istediğin gibi düzenleyebilirsin."));
            if (std::exchange(m_requestShaderGallery, false)) ImGui::OpenPopup("##shader_gallery");
            if (ImGui::BeginPopup("##shader_gallery")) {
                ImGui::TextUnformatted(tr("Hazır efektler"));
                ImGui::TextDisabled(tr("Seçilen efekt shaders/ klasörüne yazılır ve bu materyale bağlanır."));
                ImGui::Separator();
                std::string picked;
                if (ShaderGalleryGrid(picked)) {
                    applyGalleryEffect(m, picked);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine(0.f, 4.f);
            const float half = third;
            if (ImGui::Button(tr("Yeni shader"), ImVec2(half, 0.f))) {
                const std::string created = createShaderFile();
                if (!created.empty()) {
                    m.setShader(created);
                    if (onOpenText) onOpenText(created);
                }
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                ImGui::SetTooltip(tr("shaders/ klasörüne şablondan yeni bir shader yazar,\n"
                                  "bu materyale bağlar ve kod panelinde açar."));
            ImGui::SameLine(0.f, 4.f);
            ImGui::BeginDisabled(m.shaderPath.empty() || !onOpenText);
            if (ImGui::Button(tr("Düzenle"), ImVec2(-FLT_MIN, 0.f)) && onOpenText)
                onOpenText(m.shaderPath);
            ImGui::EndDisabled();
            if (const ShaderLibrary::Shader* sh = ShaderLibrary::load(m.shaderPath))
                if (sh->compiled) ShaderParamsField(m, *sh);
        },
        [](ShaderMaterialComponent& m) {
            const ShaderLibrary::Shader* sh = ShaderLibrary::load(m.shaderPath);
            if (!sh) return;
            const auto& pal = EditorTheme::pal();
            if (!sh->error.empty()) {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.38f, 0.35f, 1.f));
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextUnformatted(sh->compiled ? tr("Derleme hatası — son çalışan sürüm çiziliyor:")
                                                    : tr("Derleme hatası:"));
                ImGui::TextUnformatted(sh->error.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
                return;
            }
            std::string notes;
            if (sh->info.unshaded) notes += tr("Işıktan etkilenmez");
            if (sh->info.hasBlend) {
                static const char* const kBlend[] = { "Normal karışım", "Toplamalı", "Çıkarmalı",
                                                      "Çarpmalı" };
                if (!notes.empty()) notes += "  ·  ";
                notes += sh->info.premulAlpha ? tr("Ön-çarpılmış alfa")
                                              : tr(kBlend[static_cast<int>(sh->info.blend) & 3]);
            }
            if (sh->info.params.empty()) {
                if (!notes.empty()) notes += "  ·  ";
                notes += tr("Ayarlanabilir uniform yok");
            }
            if (notes.empty()) return;
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
            ImGui::TextUnformatted(notes.c_str());
            ImGui::PopStyleColor();
        });

    // ── Parallax ────────────────────────────────────────────────────────
    componentCard<ParallaxComponent>(reg, e, "parallax", true,
        [](ParallaxComponent& p) {
            Property(tr("Kaydırma oranı"), tr("0 = ekranda sabit (gökyüzü), 1 = dünyayla birlikte,\n"
                                       "0.5 = yarı hızda (uzak dağlar). Alt ağaç da kayar.\n"
                                       "Düzenleme görünümünde Görünüm ▾ > Parallax önizlemesi ile,\n"
                                       "Oyun panelinde ve oynarken görünür."));
            EditorUI::DragVec2("##pxs", &p.scrollScale.x, 0.01f, -4.f, 4.f, "%.2f");
            static const char* const kOrigins[] = { "Dünya kökeni", "Kendi konumu" };
            Property(tr("Kayma kökü"), tr("Kendi konumu: kamera bu nesnenin üstündeyken nesne editörde\n"
                                   "konduğu yerde görünür (önerilen). Dünya kökeni: kamera (0,0)'dayken."));
            if (const int k = EditorUI::Segmented("##pxo", kOrigins, 2, p.relative ? 1 : 0); k >= 0)
                p.relative = k == 1;
            Property(tr("Tekrar aralığı"), tr("0'dan büyük eksende nesne bu aralıkla sonsuz döşenir\n"
                                       "(genellikle görselin genişliği)."));
            EditorUI::DragVec2("##pxr", &p.repeatSize.x, 1.f, 0.f, 100000.f, "%.0f");
            Property(tr("Kendiliğinden kayma"), tr("px/sn (bulutlar, akan arka plan)."));
            EditorUI::DragVec2("##pxa", &p.autoScroll.x, 1.f, -10000.f, 10000.f, "%.0f");
        });

    // ── Çokgen ──────────────────────────────────────────────────────────
    componentCard<Polygon2DComponent>(reg, e, "poly", true,
        [](Polygon2DComponent& p) {
            Property(tr("Renk"));    EditorUI::ColorField("##pcol", &p.color.x);
            Property(tr("Görsel"), tr("Verilirse çokgenin içi bu dokuyla döşenir."));
            if (EditorUI::AssetField("##ptex2", p.texturePath, EditorUI::AssetKind::Image,
                                     tr("Dokusuz (düz renk)")))
                reloadTexture(p.texturePath, p.textureID, /*whiteWhenEmpty=*/false);
            if (!p.texturePath.empty()) {
                Property(tr("Doku kaydırma"), tr("Doku pikseli."));
                EditorUI::DragVec2("##poff", &p.textureOffset.x, 1.f);
                Property(tr("Doku ölçeği"));
                EditorUI::DragVec2("##pscale", &p.textureScale.x, 0.01f, 0.01f, 100.f, "%.2f");
                Property(tr("Doku açısı"));
                ImGui::DragFloat("##prot", &p.textureRotation, 0.5f, -360.f, 360.f, "%.1f°");
                Property(tr("Filtre")); FilterField("##pfilter", p.filter);
                Property(tr("Tekrar")); WrapField("##pwrap", p.wrap);
            }
            Property(tr("Katman"), tr("Büyük katman üstte çizilir."));
            EditorUI::SliderInt("##player2", &p.layer, 0, 15);
            Property(tr("Karışım")); BlendField("##pblend2", p.blend);
            Property(tr("Işıktan etkilenmez")); ImGui::Checkbox("##punsh", &p.unshaded);
            PointsField(p.points, 3);
        });

    // ── Çizgi ───────────────────────────────────────────────────────────
    componentCard<Line2DComponent>(reg, e, "line", true,
        [](Line2DComponent& l) {
            static const char* const kJoints[] = { "Sivri", "Kesik", "Yuvarlak" };
            static const char* const kCaps[]   = { "Yok", "Kare", "Yuvarlak" };
            Property(tr("Kalınlık"));
            ImGui::DragFloat("##lw", &l.width, 0.25f, 0.f, 1024.f, tr("%.1f px"));
            Property(tr("Renk"));   EditorUI::ColorField("##lc", &l.color.x);
            Property(tr("Renk geçişi"), tr("Başlangıçtan bitişe renk geçişi."));
            ImGui::Checkbox("##lgrad", &l.gradient);
            if (l.gradient) { Property(tr("Bitiş rengi")); EditorUI::ColorField("##lc2", &l.endColor.x); }
            Property(tr("Birleşim"), tr("Köşelerin biçimi."));
            if (const int k = EditorUI::Segmented("##ljoint", kJoints, 3, static_cast<int>(l.joint)); k >= 0)
                l.joint = static_cast<Line2DComponent::Joint>(k);
            if (l.joint == Line2DComponent::Joint::Sharp) {
                Property(tr("Sivrilik sınırı"), tr("Dar açılı köşe en çok kalınlığın bu katı kadar uzar;\n"
                                            "aşarsa kesik (eğik) çizilir."));
                ImGui::DragFloat("##lsharp", &l.sharpLimit, 0.05f, 1.f, 20.f, "%.1f×");
            }
            Property(tr("Başlangıç ucu"));
            if (const int k = EditorUI::Segmented("##lcap0", kCaps, 3, static_cast<int>(l.beginCap)); k >= 0)
                l.beginCap = static_cast<Line2DComponent::Cap>(k);
            Property(tr("Bitiş ucu"));
            if (const int k = EditorUI::Segmented("##lcap1", kCaps, 3, static_cast<int>(l.endCap)); k >= 0)
                l.endCap = static_cast<Line2DComponent::Cap>(k);
            Property(tr("Kapalı"), tr("Son nokta ilkine bağlanır."));
            ImGui::Checkbox("##lclosed", &l.closed);
            Property(tr("Görsel"));
            if (EditorUI::AssetField("##ltex", l.texturePath, EditorUI::AssetKind::Image, tr("Dokusuz")))
                reloadTexture(l.texturePath, l.textureID, /*whiteWhenEmpty=*/false);
            if (!l.texturePath.empty()) {
                static const char* const kModes[] = { "Ger", "Döşe" };
                Property(tr("Doku"), tr("Ger: çizgi boyunca bir kez. Döşe: kalınlığa göre tekrar."));
                if (const int k = EditorUI::Segmented("##lmode", kModes, 2, static_cast<int>(l.textureMode)); k >= 0)
                    l.textureMode = static_cast<Line2DComponent::TextureMode>(k);
            }
            Property(tr("Katman")); EditorUI::SliderInt("##llayer", &l.layer, 0, 15);
            Property(tr("Karışım")); BlendField("##lblend", l.blend);
            Property(tr("Işıktan etkilenmez")); ImGui::Checkbox("##lunsh", &l.unshaded);
            PointsField(l.points, 2);
        });

    // ── Fizik gövdesi ───────────────────────────────────────────────────
    componentCard<RigidBodyComponent>(reg, e, "rb", true,
        [](RigidBodyComponent& rb) {
            static const char* kTypes[] = { "Sabit (hareket etmez)", "Dinamik (fizikle hareket)",
                                            "Kinematik (kodla hareket)" };
            int ti = static_cast<int>(rb.type);
            Property(tr("Tür"));
            if (EditorUI::BeginCombo("##type", tr(kTypes[std::clamp(ti, 0, 2)]))) {
                for (int i = 0; i < 3; ++i)
                    if (ImGui::Selectable(tr(kTypes[i]), i == ti))
                        rb.type = static_cast<RigidBodyComponent::BodyType>(i);
                ImGui::EndCombo();
            }
            Property(tr("Yerçekimi çarpanı"));
            ImGui::DragFloat("##gs", &rb.gravityScale, 0.05f, -10.f, 10.f, "%.2f×");
            Property(tr("Dönmeyi kilitle"), tr("Karakterler için: çarpınca devrilmez."));
            ImGui::Checkbox("##fixrot", &rb.fixedRotation);
            Property(tr("Hava direnci"), tr("Hareketi yavaşlatır (0 = hiç)."));
            ImGui::DragFloat("##damp", &rb.linearDamping, 0.05f, 0.f, 50.f);
            if (!rb.fixedRotation) {
                Property(tr("Dönme direnci"), tr("Dönüşü yavaşlatır: yuvarlanan nesne sonunda durur (0 = hiç)."));
                ImGui::DragFloat("##adamp", &rb.angularDamping, 0.05f, 0.f, 50.f);
            }
            Property(tr("Hızlı nesne"), tr("Çok hızlı nesnelerin ince duvarlardan geçmesini önler."));
            ImGui::Checkbox("##bullet", &rb.bullet);
            Property(tr("Uyuyabilir"), tr("Duran gövde hesaplanmaz (büyük sahnelerde çok hızlandırır). "
                                   "Bir şey çarpınca kendiliğinden uyanır."));
            ImGui::Checkbox("##sleep", &rb.canSleep);
        });

    // ── Kutu çarpıştırıcı ───────────────────────────────────────────────
    {
        const SpriteComponent* sp = reg.try_get<SpriteComponent>(e);
        componentCard<BoxColliderComponent>(reg, e, "box", true,
            [sp](BoxColliderComponent& bc) {
                Property(tr("Boyut"));  EditorUI::DragVec2("##bsize", &bc.size.x, 1.f, 1.f, 8192.f);
                if (sp) {
                    Property("");
                    if (ImGui::Button(tr("Görsele sığdır"), ImVec2(-FLT_MIN, 0.f))) {
                        bc.size = sp->size;
                        bc.offset = { 0.f, 0.f };
                    }
                }
                Property(tr("Kaydırma")); EditorUI::DragVec2("##boff", &bc.offset.x, 1.f);
                Property(tr("Tetik"), tr("İçinden geçilir; yalnız temas algılanır."));
                ImGui::Checkbox("##bsensor", &bc.isSensor);
                Property(tr("Tek yönlü platform"), tr("Yalnız üstten çarpışır: alttan zıplayan\n"
                                               "geçer, üstüne düşen durur."));
                ImGui::Checkbox("##boneway", &bc.oneWay);
                Property(tr("Sürtünme"));  ImGui::DragFloat("##bfr", &bc.friction, 0.01f, 0.f, 5.f);
                Property(tr("Esneklik"), tr("0 = sekmez, 1 = tam seker."));
                ImGui::DragFloat("##brs", &bc.restitution, 0.01f, 0.f, 1.f);
                Property(tr("Yoğunluk"));  ImGui::DragFloat("##bde", &bc.density, 0.05f, 0.f, 100.f);
            },
            [this](BoxColliderComponent& bc) { drawCollisionLayers(m_layers, bc.categoryBits, bc.maskBits, onEditLayers); });
    }

    // ── Daire çarpıştırıcı ──────────────────────────────────────────────
    componentCard<CircleColliderComponent>(reg, e, "circle", true, [](CircleColliderComponent& cc) {
            Property(tr("Yarıçap"));  ImGui::DragFloat("##rad", &cc.radius, 1.f, 1.f, 4096.f);
            Property(tr("Kaydırma")); EditorUI::DragVec2("##coff", &cc.offset.x, 1.f);
            Property(tr("Tetik"));    ImGui::Checkbox("##csensor", &cc.isSensor);
            Property(tr("Sürtünme")); ImGui::DragFloat("##cfr", &cc.friction, 0.01f, 0.f, 5.f);
            Property(tr("Esneklik")); ImGui::DragFloat("##crs", &cc.restitution, 0.01f, 0.f, 1.f);
            Property(tr("Yoğunluk")); ImGui::DragFloat("##cde", &cc.density, 0.05f, 0.f, 100.f);
        },
        [this](CircleColliderComponent& cc) { drawCollisionLayers(m_layers, cc.categoryBits, cc.maskBits, onEditLayers); });

    // ── Kapsül çarpıştırıcı ─────────────────────────────────────────────
    componentCard<CapsuleColliderComponent>(reg, e, "capsule", true, [](CapsuleColliderComponent& c) {
            Property(tr("Yarıçap")); ImGui::DragFloat("##kr", &c.radius, 0.5f, 1.f, 4096.f, tr("%.0f px"));
            Property(tr("Boy"), tr("Toplam boy (iki yarım daire dahil)."));
            ImGui::DragFloat("##kh", &c.height, 0.5f, 1.f, 8192.f, tr("%.0f px"));
            Property(tr("Yön"));
            static const char* const kDirs[] = { "Dikey", "Yatay" };
            if (const int k = EditorUI::Segmented("##kdir", kDirs, 2, c.horizontal ? 1 : 0); k >= 0)
                c.horizontal = k == 1;
            Property(tr("Kaydırma")); EditorUI::DragVec2("##koff", &c.offset.x, 1.f);
            Property(tr("Tetik"));    ImGui::Checkbox("##ksensor", &c.isSensor);
            Property(tr("Sürtünme")); ImGui::DragFloat("##kfr", &c.friction, 0.01f, 0.f, 5.f);
            Property(tr("Esneklik")); ImGui::DragFloat("##krs", &c.restitution, 0.01f, 0.f, 1.f);
            Property(tr("Yoğunluk")); ImGui::DragFloat("##kde", &c.density, 0.05f, 0.f, 100.f);
        },
        [this](CapsuleColliderComponent& c) { drawCollisionLayers(m_layers, c.categoryBits, c.maskBits, onEditLayers); });

    // ── Çokgen çarpıştırıcı ─────────────────────────────────────────────
    {
        const Polygon2DComponent* visual = reg.try_get<Polygon2DComponent>(e);
        componentCard<PolygonColliderComponent>(reg, e, "polycol", true, [visual](PolygonColliderComponent& c) {
                if (visual) {
                    Property("");
                    if (ImGui::Button(tr("Çokgen görseli kopyala"), ImVec2(-FLT_MIN, 0.f)))
                        c.points = visual->points;
                }
                Property(tr("Tetik")); ImGui::Checkbox("##pcsensor", &c.isSensor);
                Property(tr("Tek yönlü platform"), tr("Yalnız üstten çarpışır."));
                ImGui::Checkbox("##pconeway", &c.oneWay);
                Property(tr("Sürtünme")); ImGui::DragFloat("##pcfr", &c.friction, 0.01f, 0.f, 5.f);
                Property(tr("Esneklik")); ImGui::DragFloat("##pcrs", &c.restitution, 0.01f, 0.f, 1.f);
                Property(tr("Yoğunluk")); ImGui::DragFloat("##pcde", &c.density, 0.05f, 0.f, 100.f);
                PointsField(c.points, 3);
            },
            [this](PolygonColliderComponent& c) { drawCollisionLayers(m_layers, c.categoryBits, c.maskBits, onEditLayers); });
    }

    // ── Kenar çarpıştırıcı ──────────────────────────────────────────────
    {
        const Line2DComponent* visual = reg.try_get<Line2DComponent>(e);
        componentCard<ChainColliderComponent>(reg, e, "chaincol", true, [visual](ChainColliderComponent& c) {
                if (visual) {
                    Property("");
                    if (ImGui::Button(tr("Çizgi görseli kopyala"), ImVec2(-FLT_MIN, 0.f))) {
                        c.points = visual->points;
                        c.closed = visual->closed;
                    }
                }
                Property(tr("Kapalı"), tr("Son nokta ilkine bağlanır."));
                ImGui::Checkbox("##chclosed", &c.closed);
                Property(tr("Tek yönlü platform"), tr("Yalnız üstten çarpışır."));
                ImGui::Checkbox("##choneway", &c.oneWay);
                Property(tr("Sürtünme")); ImGui::DragFloat("##chfr", &c.friction, 0.01f, 0.f, 5.f);
                Property(tr("Esneklik")); ImGui::DragFloat("##chrs", &c.restitution, 0.01f, 0.f, 1.f);
                PointsField(c.points, 2);
            },
            [this](ChainColliderComponent& c) { drawCollisionLayers(m_layers, c.categoryBits, c.maskBits, onEditLayers); });
    }

    // ── Yol bulma ajanı ─────────────────────────────────────────────────
    componentCard<NavigationAgentComponent>(reg, e, "navagent", true,
        [](NavigationAgentComponent& a) {
            Property(tr("Hız")); ImGui::DragFloat("##nspeed", &a.speed, 1.f, 0.f, 10000.f, tr("%.0f px/sn"));
            Property(tr("Takip et"), tr("Bu adlı ya da gruptaki nesneyi engellerin etrafından\n"
                                 "kovalar. Boşsa script navigateTo(hedef) ile yönlendirir."));
            InputTextStd("##nfollow", a.followTarget);
            Property(tr("Varış payı"), tr("Hedefe bu kadar yaklaşınca varılmış sayılır."));
            ImGui::DragFloat("##narrive", &a.arriveDistance, 0.5f, 0.f, 512.f, tr("%.0f px"));
            Property(tr("Yol tazeleme"), tr("Takip ederken yolun yeniden hesaplanma aralığı."));
            ImGui::DragFloat("##nrepath", &a.repathInterval, 0.05f, 0.05f, 10.f, tr("%.2f sn"));
            Property(tr("Kendisi yürüsün"), tr("Açıkken ajan nesneyi kendisi yürütür (Karakter Gövdesi\n"
                                        "varsa moveAndSlide ile). Kapalıyken script nextPoint'e yürür."));
            ImGui::Checkbox("##nauto", &a.autoMove);
            Property(tr("Kaçınma"), tr("Öteki ajanlara çarpmadan, onları dolanarak yürür (kalabalık,\n"
                                "sürü). Yerçekimli platform karakterinde kullanılmaz."));
            ImGui::Checkbox("##navoid", &a.avoidance);
            if (a.avoidance) {
                Property(tr("Gövde yarıçapı"), tr("Kaçınmada ajanın kapladığı daire."));
                ImGui::DragFloat("##nrad", &a.radius, 0.5f, 1.f, 512.f, tr("%.0f px"));
            }
        });

    componentCard<NavigationObstacleComponent>(reg, e, "navobstacle", true,
        [](NavigationObstacleComponent& o) {
            Property(tr("Etkin")); ImGui::Checkbox("##oen", &o.enabled);
            Property(tr("Daire yarıçapı"), tr("0 = dikdörtgen (aşağıdaki boyut)."));
            ImGui::DragFloat("##orad", &o.radius, 0.5f, 0.f, 4096.f, o.radius > 0.f ? tr("%.0f px") : tr("dikdörtgen"));
            if (o.radius <= 0.f) {
                Property(tr("Boyut"), tr("Nesnenin ölçeğiyle çarpılır."));
                EditorUI::DragVec2("##osize", &o.size.x, 1.f);
                o.size = glm::max(o.size, glm::vec2(0.f));
            }
        });

    // ── Yol ve yol takipçisi ────────────────────────────────────────────
    // ── Kalıcı nesne (kayıt) ────────────────────────────────────────────
    componentCard<PersistComponent>(reg, e, "persist", true,
        [&reg, e](PersistComponent& p) {
            Property(tr("Kimlik"), tr("Kayıttaki adı. Boş: sahne ağacındaki yolu. Aynı yolda iki nesne\n"
                               "varsa ya da nesne taşınacaksa elle ver."));
            const std::string path = Persist::entityId(reg, e);
            InputTextStd("##pid", p.id);
            if (p.id.empty()) ImGui::TextDisabled("%s", path.c_str());
            Property(tr("Konum"), tr("Konum, açı ve ölçek kayda girer (itilen sandık)."));
            ImGui::Checkbox("##ptr", &p.transform);
            Property(tr("Yok edilince"), tr("Oyunda yok edilirse kayıtta da yok kalır (toplanan altın)."));
            ImGui::Checkbox("##prm", &p.removal);
        },
        [&reg, e](PersistComponent& p) {
            // Ayrıca saklanacak bileşenler: nesnenin kayıtlı bileşenleri arasından.
            ImGui::TextDisabled(tr("Ayrıca kayda girenler:"));
            std::vector<std::string> chosen;
            {
                std::string item;
                for (char c : p.components + ",") {
                    if (c == ',') { if (!item.empty()) chosen.push_back(item); item.clear(); }
                    else if (c != ' ') item += c;
                }
            }
            bool changed = false;
            for (const ComponentInfo& info : ComponentRegistry::all()) {
                if (!info.has || !info.has(reg, e) || info.key == "Persist" || info.key == "State") continue;
                bool on = std::find(chosen.begin(), chosen.end(), info.key) != chosen.end();
                const std::string label = (info.name.empty() ? info.key : info.name) + "##pc" + info.key;
                if (ImGui::Checkbox(label.c_str(), &on)) {
                    if (on) chosen.push_back(info.key);
                    else chosen.erase(std::remove(chosen.begin(), chosen.end(), info.key), chosen.end());
                    changed = true;
                }
            }
            if (changed) {
                p.components.clear();
                for (const std::string& key : chosen) p.components += (p.components.empty() ? "" : ",") + key;
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped(tr("Script seçilirse ayarlarının oyundaki değerleri saklanır."));
            ImGui::PopStyleColor();
        });

    componentCard<Path2DComponent>(reg, e, "path", true,
        [](Path2DComponent& p) {
            Property(tr("Kapalı"), tr("Son nokta ilkine bağlanır: tur atan rota."));
            ImGui::Checkbox("##pclosed", &p.closed);
            Property(tr("Yumuşak"), tr("Noktalardan geçen yumuşak eğri (Catmull-Rom); kapalıyken düz çizgiler.\n"
                                "Bezier tutamaçları varken tutamaçlar geçerlidir."));
            ImGui::BeginDisabled(p.hasHandles());
            ImGui::Checkbox("##psmooth", &p.smooth);
            ImGui::EndDisabled();
            Property(tr("Tutamaçlar"), tr("Bezier tutamaçları: her noktanın giriş ve çıkış yönü.\n"
                                   "Sahnede noktayı Alt+sürükle ya da sağ tık > Yumuşat."));
            if (p.hasHandles()) {
                if (ImGui::SmallButton(tr("Hepsini yumuşat")))
                    for (int i = 0; i < static_cast<int>(p.points.size()); ++i) PathMath::smoothPoint(p, i);
                ImGui::SameLine();
                if (ImGui::SmallButton(tr("Kaldır"))) p.handles.clear();
            } else if (ImGui::SmallButton(tr("Ekle"))) {
                PathMath::ensureHandles(p);
            }
            Property(tr("Uzunluk"));
            ImGui::TextDisabled(tr("%.0f px"), PathMath::bake(p));
            const size_t before = p.points.size();
            PointsField(p.points, 2);
            if (!p.handles.empty() && p.points.size() != before)
                p.handles.resize(p.points.size(), glm::vec4(0.f));   // eklenen nokta köşe
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextDisabled(tr("Sahnede: noktayı sürükle, eğriye çift tık nokta ekler, sağ tık siler. "
                                "Yol Takipçisi olan çocuklar bu yolda ilerler."));
            ImGui::PopTextWrapPos();
        });

    componentCard<PathFollow2DComponent>(reg, e, "pathfollow", true,
        [](PathFollow2DComponent& f) {
            Property(tr("Yol"), tr("Boş: Yol bileşeni olan ebeveynin yolu (yerel uzay).\n"
                            "Bir yol nesnesinin adı: o yol (dünya uzayı)."));
            InputTextStd("##pfpath", f.path);
            Property(tr("İlerleme"), tr("Yolun başından uzaklık (px). Animasyonla da sürülebilir."));
            ImGui::DragFloat("##pfprog", &f.progress, 1.f, 0.f, 100000.f, tr("%.0f px"));
            Property(tr("Hız"), tr("px/sn. 0 = kendisi yürümez, script ya da animasyon ilerlemeyi yazar.\n"
                            "Kinematik gövdeli bir platform yolu izlerken üstündekini taşır."));
            ImGui::DragFloat("##pfspeed", &f.speed, 1.f, -10000.f, 10000.f, tr("%.0f px/sn"));
            static const char* kEnds[] = { "Başa dön", "Gidip gel", "Dur" };
            Property(tr("Sonda"), tr("Başa dön: tur atar. Gidip gel: uçlarda geri döner. Dur: sonda bekler."));
            if (const int k = EditorUI::Segmented("##pfend", kEnds, 3, static_cast<int>(f.endMode)); k >= 0)
                f.endMode = static_cast<PathFollow2DComponent::EndMode>(k);
            Property(tr("Yöne dön"), tr("Nesne gidiş yönüne döner."));
            ImGui::Checkbox("##pfrot", &f.rotate);
            Property(tr("Kayma (x, y)"), tr("x: yol boyunca ileri, y: yola dik (sol) kayma (px)."));
            EditorUI::DragVec2("##pfoff", &f.offset.x, 1.f);
            if (f.length > 0.f) ImGui::TextDisabled(tr("Yol uzunluğu: %.0f px"), f.length);
        });

    // ── Karakter gövdesi ────────────────────────────────────────────────
    componentCard<CharacterBodyComponent>(reg, e, "character", true,
        [](CharacterBodyComponent& c) {
            Property(tr("Yerçekimi çarpanı"), tr("Havadayken sahnenin yerçekimi × bu değer.\n0 = yerçekimi yok (kuşbakışı oyun)."));
            ImGui::DragFloat("##cgrav", &c.gravityScale, 0.05f, -10.f, 10.f, "%.2f");
            Property(tr("En dik zemin"), tr("Bu açıdan dik yüzey duvar sayılır."));
            ImGui::DragFloat("##cfloor", &c.floorMaxAngle, 0.5f, 0.f, 89.f, "%.0f°");
            Property(tr("Zemine yapışma"), tr("Yokuş aşağı inerken zeminden kopmama payı."));
            ImGui::DragFloat("##csnap", &c.floorSnap, 0.5f, 0.f, 64.f, tr("%.0f px"));
            Property(tr("Eğimde kayma"), tr("Kapalıyken eğimde duran karakter aşağı kaymaz."));
            bool slide = !c.stopOnSlope;
            if (ImGui::Checkbox("##cslide", &slide)) c.stopOnSlope = !slide;
            Property(tr("İtme gücü"), tr("Çarptığı dinamik nesneleri iter (0 = itemez)."));
            ImGui::DragFloat("##cpush", &c.pushForce, 0.05f, 0.f, 20.f, "%.2f");
        });

    // ── Eklem ───────────────────────────────────────────────────────────
    componentCard<JointComponent>(reg, e, "joint", true,
        [](JointComponent& j) {
            static const char* const kTypes[] = { "Menteşe", "Yay", "İp", "Ray", "Kaynak", "Tekerlek" };
            static const char* const kHelp[] = {
                "Bağlantı noktası etrafında döner (kapı, sarkaç).",
                "Dinlenme boyuna doğru çeker (amortisör, lastik).",
                "En çok boy kadar uzaklaşabilir, gevşeyebilir.",
                "Yalnız eksen boyunca kayar (asansör, piston).",
                "Birlikte hareket eder (birleşik parçalar).",
                "Yaylı süspansiyon ve dönme motoru (araç tekerleği).",
            };
            int type = static_cast<int>(j.type);
            Property(tr("Tür"), tr(kHelp[std::clamp(type, 0, 5)]));
            if (EditorUI::BeginCombo("##jtype", tr(kTypes[std::clamp(type, 0, 5)]))) {
                for (int i = 0; i < 6; ++i)
                    if (ImGui::Selectable(tr(kTypes[i]), i == type)) j.type = static_cast<JointComponent::Type>(i);
                ImGui::EndCombo();
            }
            Property(tr("Bağlı nesne"), tr("Adı ya da grubu. Boş bırakılırsa dünyaya sabitlenir.\n"
                                    "Bağlı nesnede de Fizik Gövdesi olmalı."));
            InputTextStd("##jconn", j.connectedTo);
            Property(tr("Bağlantı noktası"), tr("Bu nesnede, yerel piksel."));
            EditorUI::DragVec2("##janc", &j.anchor.x, 1.f);
            if (!j.connectedTo.empty()) {
                Property(tr("Karşı nokta"), tr("Bağlı nesnede, yerel piksel."));
                EditorUI::DragVec2("##jcanc", &j.connectedAnchor.x, 1.f);
                Property(tr("Birbirine çarpsın")); ImGui::Checkbox("##jcoll", &j.collideConnected);
            }
            using T = JointComponent::Type;
            if (j.type == T::Spring || j.type == T::Rope) {
                Property(tr("Boy"), tr("0 = başlangıçtaki uzaklık."));
                ImGui::DragFloat("##jlen", &j.length, 1.f, 0.f, 100000.f, tr("%.0f px"));
            }
            if (j.type == T::Spring || j.type == T::Wheel) {
                Property(tr("Sertlik"), tr("Hz. Büyüdükçe yay sertleşir."));
                ImGui::DragFloat("##jhz", &j.stiffness, 0.1f, 0.f, 60.f, tr("%.1f Hz"));
                Property(tr("Sönüm"), tr("0 = sürekli salınır, 1 = salınmadan durur."));
                ImGui::DragFloat("##jdamp", &j.damping, 0.01f, 0.f, 2.f, "%.2f");
            }
            if (j.type == T::Slider || j.type == T::Wheel) {
                Property(tr("Eksen"), tr("Kayma yönü (bu nesnenin yerel uzayında)."));
                EditorUI::DragVec2("##jaxis", &j.axis.x, 0.01f, -1.f, 1.f, "%.2f");
            }
            if (j.type == T::Pin || j.type == T::Slider || j.type == T::Wheel) {
                const bool angular = j.type == T::Pin;
                Property(tr("Sınır"), angular ? tr("Dönme açısı sınırı (derece).") : tr("Kayma sınırı (piksel)."));
                ImGui::Checkbox("##jlim", &j.useLimits);
                if (j.useLimits) {
                    Property(tr("Alt / üst"));
                    EditorUI::DragVec2("##jlimv", &j.lower, angular ? 1.f : 1.f, -100000.f, 100000.f,
                                       angular ? "%.0f°" : tr("%.0f px"));
                }
                Property(tr("Motor"), tr("Sabit hızla döndürür ya da kaydırır."));
                ImGui::Checkbox("##jmot", &j.motor);
                if (j.motor) {
                    Property(tr("Hız"));
                    ImGui::DragFloat("##jms", &j.motorSpeed, 1.f, -100000.f, 100000.f,
                                     j.type == T::Slider ? tr("%.0f px/sn") : tr("%.0f °/sn"));
                    Property(tr("Güç"), tr("En büyük tork ya da kuvvet."));
                    ImGui::DragFloat("##jmf", &j.maxMotorForce, 10.f, 0.f, 1e7f, "%.0f");
                }
            }
        });

    // ── Zincir / ip köprü ───────────────────────────────────────────────
    componentCard<JointChainComponent>(reg, e, "chain", true,
        [](JointChainComponent& c) {
            Property(tr("Bitiş"), tr("Bitiş noktası, bu nesneye göre (px). Nesnenin kendisi başlangıçtır;\n"
                              "sahnede zincirin önizlemesi görünür, halkalar oyun başlarken kurulur."));
            EditorUI::DragVec2("##cend", &c.end.x, 1.f);
            Property(tr("Halka sayısı")); ImGui::DragInt("##clinks", &c.links, 0.2f, 1, 200);
            Property(tr("Gevşeklik"), tr("Fazladan boy oranı: 0 gergin, 0,3 belirgin sarkık."));
            EditorUI::SliderFloat("##cslack", &c.slack, 0.f, 1.f, "%.2f");
            Property(tr("Kalınlık"), tr("Halkanın çarpışma ve görsel kalınlığı."));
            ImGui::DragFloat("##cthick", &c.thickness, 0.5f, 1.f, 256.f, tr("%.0f px"));
            Property(tr("Yoğunluk")); ImGui::DragFloat("##cdens", &c.density, 0.05f, 0.f, 100.f, "%.2f");
            Property(tr("Başlangıç bağlı"), tr("Boş: dünyaya sabit. Bir nesnenin adı ya da grubu: ona bağlı\n"
                                        "(hareketli platformla birlikte gider)."));
            InputTextStd("##cstart", c.startAttach);
            static const char* const kEnds[] = { "Sabit", "Serbest" };
            Property(tr("Bitiş ucu"), tr("Serbest: sarkan zincir, sallanan ip."));
            if (const int k = EditorUI::Segmented("##cendmode", kEnds, 2, c.endFree ? 1 : 0); k >= 0)
                c.endFree = k == 1;
            if (!c.endFree) {
                Property(tr("Bitiş bağlı"), tr("Boş: dünyaya sabit. Bir nesnenin adı ya da grubu: ona bağlı."));
                InputTextStd("##cendatt", c.endAttach);
            }
            Property(tr("Halka görseli"), tr("Her halkaya gerilir (tahta, halka). Boşsa halkalar görünmez."));
            EditorUI::AssetField("##ctex", c.linkTexture, EditorUI::AssetKind::Image, tr("Görünmez"));
            Property(tr("Halka prefab'ı"), tr("Görsel yerine her halka için kurulur (ör. prefabs/tahta.prefab.json).\n"
                                       "Fizik gövdesi ya da çarpıştırıcısı yoksa eklenir."));
            InputTextStd("##cprefab", c.linkPrefab);
            Property(tr("Çizgi"), tr("Halkalar boyunca ip çizgisi."));
            ImGui::Checkbox("##cline", &c.line);
            if (c.line) {
                Property(tr("Çizgi kalınlığı")); ImGui::DragFloat("##clw", &c.lineWidth, 0.2f, 0.f, 64.f, tr("%.1f px"));
                Property(tr("Çizgi rengi")); EditorUI::ColorField("##clc", &c.lineColor.x);
            }
            Property(tr("Katman")); ImGui::DragInt("##clayer", &c.layer, 0.1f, 0, 15);
        });

    // ── Animasyon ───────────────────────────────────────────────────────
    componentCard<SpriteAnimationComponent>(reg, e, "anim", true,
        [](SpriteAnimationComponent& an) {
            Property(tr("Sütun × satır"), tr("Sprite sayfasındaki kare ızgarası."));
            int grid[2] = { an.columns, an.rows };
            if (ImGui::DragInt2("##grid", grid, 1, 1, 64)) { an.columns = grid[0]; an.rows = grid[1]; }
            if (!an.clips.empty()) {
                Property(tr("Başlangıç klibi"), tr("Sahne açılınca oynayan klip. Klipsiz: 0'dan kare sayısına kadar."));
                if (EditorUI::BeginCombo("##startclip", an.clip.empty() ? tr("(klipsiz: tüm kareler)") : an.clip.c_str())) {
                    if (ImGui::Selectable(tr("(klipsiz: tüm kareler)"), an.clip.empty())) an.clip.clear();
                    for (const SpriteClip& c : an.clips)
                        if (ImGui::Selectable(c.name.c_str(), c.name == an.clip)) an.clip = c.name;
                    ImGui::EndCombo();
                }
            }
            if (!an.activeClip()) {
                Property(tr("Kare sayısı")); ImGui::DragInt("##frames", &an.frameCount, 1, 1, 256);
                if (an.frameCount > 1) {
                    Property(tr("Gösterilen kare"), tr("Başlangıç karesi; Oynat kapalıysa nesne bu kareyi gösterir."));
                    const int last = std::clamp(an.frameCount, 1, an.sheetFrameCount()) - 1;
                    an.currentFrame = std::clamp(an.currentFrame, 0, last);
                    EditorUI::SliderInt("##curframe", &an.currentFrame, 0, last);
                }
                Property(tr("Hız"));         ImGui::DragFloat("##fps", &an.fps, 0.5f, 0.f, 120.f, tr("%.0f kare/sn"));
                Property(tr("Döngü"));       ImGui::Checkbox("##loop", &an.loop);
            }
            Property(tr("Oynat"));       ImGui::Checkbox("##playing", &an.playing);
        },
        [&](SpriteAnimationComponent& an) {
            if (ImGui::Button(tr("Dilimleyici..."), ImVec2(-FLT_MIN, 0.f)) && onOpenSlicer) onOpenSlicer(e);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(tr("Sayfayı ızgaraya böl (kenar boşluğu, aralık, otomatik bul),\nkarelerden klip kur, her satırı klip yap."));
            spriteClipsEditor(reg, e, an);
        });

    // ── Ses kaynağı ─────────────────────────────────────────────────────
    // 3D'de çalan kaynağın uzaklıkları metre (bkz. AudioSource::is3D).
    const bool audio3D = reg.all_of<AudioSourceComponent>(e) && AudioSource::is3D(*scene, e);
    componentCard<AudioSourceComponent>(reg, e, "audio", true,
        [audio3D](AudioSourceComponent& a) {
            Property(tr("Ses"));        EditorUI::AssetField("##clip", a.filePath, EditorUI::AssetKind::Audio);
            if (!a.filePath.empty()) {
                // Dosya denetimi: süre ya da "çözülemiyor" (değişiklik zamanıyla önbellekte).
                struct Probe { std::filesystem::file_time_type stamp{}; float seconds = -1.f; };
                static std::unordered_map<std::string, Probe> probes;
                std::error_code ec;
                const auto stamp = std::filesystem::last_write_time(std::filesystem::u8path(a.filePath), ec);
                auto it = probes.find(a.filePath);
                if (it == probes.end() || it->second.stamp != stamp)
                    it = probes.insert_or_assign(a.filePath, Probe{ stamp, AudioEngine::duration(a.filePath) }).first;
                const float seconds = it->second.seconds;

                // Editörde dinleme: oyunu başlatmadan sesi duymak için.
                const bool playing = EditorUI::IsAudioPreviewPlaying(a.filePath);
                Property(tr("Dinle"));
                const float h = ImGui::GetFrameHeight();
                if (EditorUI::ToolButton("##aprev", playing ? Icon::Stop : Icon::Play, playing, seconds >= 0.f,
                                         playing ? tr("Durdur") : tr("Bu ses düzeyiyle bir kez çal"), ImVec2(h * 1.4f, h))) {
                    if (playing) EditorUI::StopAudioPreview();
                    else EditorUI::PlayAudioPreview(a.filePath, a.volume);
                }
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                if (seconds >= 0.f) {
                    ImGui::TextDisabled(tr("%.2f sn"), seconds);
                } else {
                    ImGui::TextColored(EditorTheme::pal().accent2, tr("Dosya açılamıyor"));
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip(tr("Dosya yok ya da çözülemiyor. Desteklenen biçimler: WAV, MP3, FLAC, OGG (Vorbis)."));
                }
            }
            Property(tr("Ses düzeyi")); EditorUI::SliderFloat("##vol", &a.volume, 0.f, 1.f, "%.2f");
            Property(tr("Döngü"));      ImGui::Checkbox("##aloop", &a.loop);
            Property(tr("Başta çal"), tr("Sahne açılınca kendiliğinden çalar."));
            ImGui::Checkbox("##auto", &a.playOnStart);
            Property(tr("Veri yolu"), tr("Sesin aktığı yol: ses düzeyi ve efektleri\nAyarlar > Ses'ten (ör. Ortam yoluna yankı)."));
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (EditorUI::BeginCombo("##abus", AudioBuses::label(a.bus))) {
                for (int i = 0; i < kAudioBusCount; ++i) {
                    const AudioBus bus = static_cast<AudioBus>(i);
                    if (ImGui::Selectable(AudioBuses::label(bus), bus == a.bus)) a.bus = bus;
                }
                ImGui::EndCombo();
            }
            Property(tr("Konumsal"), tr("Kameraya uzaklığına göre kısılır ve sağa/sola kayar\n(görüntü alanında duyulma çemberleri)."));
            ImGui::Checkbox("##apos", &a.positional);
            if (a.positional) {
                Property(tr("İç yarıçap"), tr("Bu uzaklığa kadar ses kısılmaz (tam düzey)."));
                ImGui::DragFloat("##amin", &a.minDistance, audio3D ? 0.05f : 2.f, 0.f, 100000.f, audio3D ? tr("%.1f m") : tr("%.0f px"));
                Property(tr("Duyulma uzaklığı"), tr("Bu uzaklıkta ve ötesinde ses duyulmaz."));
                ImGui::DragFloat("##amax", &a.maxDistance, audio3D ? 0.1f : 4.f, 0.f, 100000.f, audio3D ? tr("%.1f m") : tr("%.0f px"));
                a.minDistance = std::max(0.f, a.minDistance);
                a.maxDistance = std::max(a.minDistance, a.maxDistance);
            }
        });

    // ── Tilemap ─────────────────────────────────────────────────────────
    componentCard<TilemapComponent>(reg, e, "tm", true,
        [](TilemapComponent& tm) {
            Property(tr("Harita"));
            ImGui::AlignTextToFramePadding();
            ImGui::Text(tr("%d × %d hücre"), tm.width, tm.height);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Boyut ve boyama: Tile Paleti paneli"));
            Property(tr("Karo seti"));
            if (EditorUI::AssetField("##tileset", tm.tilesetPath, EditorUI::AssetKind::Image))
                reloadTexture(tm.tilesetPath, tm.tilesetTexture, /*whiteWhenEmpty=*/false);
            Property(tr("Set: sütun × satır"));
            int grid[2] = { tm.tilesetColumns, tm.tilesetRows };
            if (ImGui::DragInt2("##tsgrid", grid, 1, 1, 128)) {
                tm.tilesetColumns = grid[0]; tm.tilesetRows = grid[1];
            }
            Property(tr("Hücre boyutu")); ImGui::DragFloat("##cell", &tm.cellSize, 1.f, 4.f, 512.f, tr("%.0f px"));
            Property(tr("Katman"));       EditorUI::SliderInt("##tlayer", &tm.layer, 0, 15);
            Property(tr("Renk tonu"));    EditorUI::ColorField("##tint", &tm.tint.x);
            Property(tr("Filtre"), tr("Keskin: pixel-art karo setleri (karo kenarından komşu\n"
                               "karonun rengi de sızmaz). Yumuşak: HD karolar."));
            FilterField("##tfilter", tm.filter);
            Property(tr("Gölge düşürür"), tr("Dolu karoların dış kenarları gölgeli 2D ışıkları keser."));
            ImGui::Checkbox("##tshadow", &tm.castShadows);
            Property(tr("Çarpışma üret"), tr("Oynarken dolu hücreler az sayıda sabit kutuya dönüşür."));
            ImGui::Checkbox("##gencol", &tm.generateColliders);
        });

    // ── Parçacık yayıcı ─────────────────────────────────────────────────
    {
        const TransformComponent* xform = reg.try_get<TransformComponent>(e);
        componentCard<ParticleEmitterComponent>(reg, e, "pe", true,
            [xform](ParticleEmitterComponent& p) {
                Property(tr("Yayıyor"));         ImGui::Checkbox("##emit", &p.emitting);
                Property(tr("Bitince sil"), tr("Oyunda yayma kapalıyken son parçacık da sönünce nesne\n"
                                        "silinir (tek seferlik patlama, toz bulutu)."));
                ImGui::Checkbox("##pautod", &p.autoDestroy);
                Property(tr("Düzenlerken göster")); ImGui::Checkbox("##preview", &p.preview);
                Property(tr("Sıklık"));  ImGui::DragFloat("##rate", &p.emissionRate, 1.f, 0.f, 2000.f, tr("%.0f /sn"));
                Property(tr("En çok"));  ImGui::DragInt("##max", &p.maxParticles, 8, 8, 20000);
                Property(tr("Ömür"));
                ImGui::DragFloatRange2("##life", &p.lifeMin, &p.lifeMax, 0.02f, 0.05f, 20.f,
                                       tr("%.2f sn"), tr("%.2f sn"));
                Property(tr("Boyut"));
                ImGui::DragFloatRange2("##psize", &p.sizeStart, &p.sizeEnd, 0.5f, 0.f, 512.f,
                                       tr("baş %.0f"), tr("son %.0f"));
                Property(tr("Renk (baş)")); EditorUI::ColorField("##c0", &p.colorStart.x);
                Property(tr("Renk (son)")); EditorUI::ColorField("##c1", &p.colorEnd.x);
                Property(tr("Hız en az"));  EditorUI::DragVec2("##vmin", &p.velMin.x, 2.f);
                Property(tr("Hız en çok")); EditorUI::DragVec2("##vmax", &p.velMax.x, 2.f);
                Property(tr("Yerçekimi"));  ImGui::DragFloat("##pgrav", &p.gravity, 5.f);
                Property(tr("Çıkış yarıçapı")); ImGui::DragFloat("##spawn", &p.spawnRadius, 0.5f, 0.f, 256.f);
                Property(tr("Katman"));     EditorUI::SliderInt("##player", &p.layer, 0, 15);
                Property(tr("Karışım"), tr("Toplama: ateş, kıvılcım, büyü (üst üste bindikçe parlar)."));
                BlendField("##pblend", p.blend);
                Property(tr("Işıktan etkilenmez"), tr("Karanlık sahnede de kendi renginde parlar (ateş, büyü)."));
                ImGui::Checkbox("##punshaded", &p.unshaded);
                Property(tr("Görsel"));
                if (EditorUI::AssetField("##ptex", p.texturePath, EditorUI::AssetKind::Image,
                                         tr("Düz kare")))
                    reloadTexture(p.texturePath, p.textureID, /*whiteWhenEmpty=*/false);
                Property("");
                if (ImGui::Button(tr("Önizleme patlaması"), ImVec2(-FLT_MIN, 0.f)) && xform)
                    ParticleSystem::burstInto(p, { xform->position.x, xform->position.y }, 40);
            });
    }

    // ── GPU parçacıkları ────────────────────────────────────────────────
    componentCard<GPUParticlesComponent>(reg, e, "gpup", true,
        [](GPUParticlesComponent& p) {
            Property(tr("Yayıyor"), tr("Kapanınca yeni parçacık doğmaz, yaşayanlar ömrünü tamamlar."));
            ImGui::Checkbox("##gemit", &p.emitting);
            ImGui::SameLine();
            if (ImGui::SmallButton(tr("Baştan"))) p.restart();
            Property(tr("Düzenlerken göster"));  ImGui::Checkbox("##gprev", &p.preview);
            Property(tr("Adet"), tr("Aynı anda en çok parçacık (GPU'da; on binler sorun değil)."));
            ImGui::DragInt("##gamount", &p.amount, 10.f, 1, 200000);
            Property(tr("Ömür"));      ImGui::DragFloat("##glife", &p.lifetime, 0.02f, 0.05f, 60.f, tr("%.2f sn"));
            Property(tr("Patlama"), tr("0: sürekli akış · 1: hepsi aynı anda doğar."));
            ImGui::SliderFloat("##gexpl", &p.explosiveness, 0.f, 1.f, "%.2f");
            Property(tr("Tek tur"), tr("Bir kez yayar ve durur (patlama, toz bulutu)."));
            ImGui::Checkbox("##goneshot", &p.oneShot);
            Property(tr("Ön ısıtma"), tr("Açılışta bu kadar saniye ileri sarılır: dolu başlar (yağmur, kar)."));
            ImGui::DragFloat("##gpre", &p.preprocess, 0.05f, 0.f, 60.f, tr("%.2f sn"));
            static const char* kShapes[] = { "Nokta", "Daire", "Kutu" };
            Property(tr("Çıkış şekli"));
            if (EditorUI::BeginCombo("##gshape", tr(kShapes[static_cast<int>(p.shape)]))) {
                for (int i = 0; i < 3; ++i)
                    if (ImGui::Selectable(tr(kShapes[i]), static_cast<int>(p.shape) == i))
                        p.shape = static_cast<GPUParticlesComponent::Shape>(i);
                ImGui::EndCombo();
            }
            if (p.shape == GPUParticlesComponent::Shape::Circle) {
                Property(tr("Yarıçap")); ImGui::DragFloat("##grad", &p.extents.x, 0.5f, 0.f, 4096.f);
            } else if (p.shape == GPUParticlesComponent::Shape::Box) {
                Property(tr("Yarı boyut")); EditorUI::DragVec2("##gext", &p.extents.x, 0.5f);
            }
            Property(tr("Yön"), tr("Derece: 0 sağ, 90 yukarı."));
            ImGui::DragFloat("##gdir", &p.direction, 0.5f, -360.f, 360.f, "%.0f°");
            Property(tr("Yayılım"), tr("Yönün iki yanına ± derece (180: her yöne)."));
            ImGui::DragFloat("##gspread", &p.spread, 0.5f, 0.f, 180.f, "± %.0f°");
            Property(tr("Hız"));
            ImGui::DragFloatRange2("##gspeed", &p.speedMin, &p.speedMax, 1.f, 0.f, 10000.f,
                                   tr("en az %.0f"), tr("en çok %.0f"));
            Property(tr("Yerçekimi")); EditorUI::DragVec2("##ggrav", &p.gravity.x, 2.f);
            Property(tr("Sönüm"), tr("Hız zamanla azalır (duman, toz)."));
            ImGui::DragFloat("##gdamp", &p.damping, 0.02f, 0.f, 50.f, "%.2f");
            Property(tr("Dönüş"));
            ImGui::DragFloatRange2("##gspin", &p.spinMin, &p.spinMax, 2.f, -3600.f, 3600.f,
                                   "%.0f°/sn", "%.0f°/sn");
            Property(tr("Hıza hizala"), tr("Doku gidiş yönüne döner (kıvılcım, yağmur damlası)."));
            ImGui::Checkbox("##galign", &p.alignToVelocity);
            Property(tr("Boyut"));
            ImGui::DragFloatRange2("##gsize", &p.sizeStart, &p.sizeEnd, 0.2f, 0.f, 1024.f,
                                   tr("baş %.1f"), tr("son %.1f"));
            Property(tr("Boyut çeşitliliği")); ImGui::SliderFloat("##gsrand", &p.sizeRandom, 0.f, 1.f, "%.2f");
            Property("En-boy", tr("Genişlik / yükseklik. Hıza hizalıyken gidiş yönünde uzar\n"
                               "(yağmur çizgisi, kıvılcım izi)."));
            ImGui::DragFloat("##gaspect", &p.aspect, 0.05f, 0.05f, 50.f, "%.2f");
            Property(tr("Renk (baş)")); EditorUI::ColorField("##gc0", &p.colorStart.x);
            Property(tr("Renk (son)")); EditorUI::ColorField("##gc1", &p.colorEnd.x);
            Property(tr("Görsel"));
            if (EditorUI::AssetField("##gtex", p.texturePath, EditorUI::AssetKind::Image, tr("Yumuşak daire")))
                p.textureID = 0;
            Property(tr("Katman"));  EditorUI::SliderInt("##glayer", &p.layer, 0, 15);
            Property(tr("Karışım")); BlendField("##gblend", p.blend);
            Property(tr("Işıktan etkilenmez")); ImGui::Checkbox("##gunshaded", &p.unshaded);
            Property(tr("Hız çarpanı")); ImGui::DragFloat("##gscale", &p.speedScale, 0.01f, 0.f, 10.f, "%.2f");
            Property(tr("Tohum"), tr("Aynı ayarlarla farklı bir rastgele desen."));
            ImGui::DragInt("##gseed", &p.seed, 1.f, 0, 1000000);
        });

    // ── Script ──────────────────────────────────────────────────────────
    {
        std::string bindTo;
        componentCard<NativeScriptComponent>(reg, e, "script", true,
            [this, &bindTo](NativeScriptComponent& ns) {
                const std::vector<std::string> names = ScriptRegistry::getNames();
                const bool registered = !ns.scriptName.empty() && ScriptRegistry::has(ns.scriptName);
                Property(tr("Davranış"), tr("Scripts/ klasöründeki C++ script'leri. Kaydedince\n"
                                     "derlenir ve buradaki listeye gelir."));
                const std::string preview = !ns.scriptName.empty() ? ns.scriptName
                                          : names.empty()          ? tr("Henüz script yok")
                                                                   : tr("Seç...");
                if (EditorUI::BeginCombo("##script", preview.c_str())) {
                    if (names.empty())
                        ImGui::TextDisabled(tr("Kayıtlı script yok: \"Yeni script\" ile oluştur."));
                    for (const std::string& n : names)
                        if (ImGui::Selectable(n.c_str(), n == ns.scriptName)) bindTo = n;
                    ImGui::EndCombo();
                }
                if (!ns.scriptName.empty() && !registered) {
                    Property("");
                    ImGui::PushTextWrapPos(0.f);
                    ImGui::TextColored(EditorTheme::pal().accent2,
                                       tr("Derlenmeyi bekliyor ya da derleme hatası var (Konsol)."));
                    ImGui::PopTextWrapPos();
                }
                Property("");
                const float half = (ImGui::GetContentRegionAvail().x - 4.f) * 0.5f;
                ImGui::BeginDisabled(!onNewScript);
                if (ImGui::Button(tr("+  Yeni script"), ImVec2(half, 0.f)) && onNewScript) onNewScript();
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip(tr("Bu nesnenin adıyla Scripts/ altına yeni bir script\n"
                                      "yazar, nesneye bağlar ve kod panelinde açar."));
                ImGui::SameLine(0.f, 4.f);
                ImGui::BeginDisabled(ns.scriptName.empty() || !onOpenScript);
                if (ImGui::Button(tr("Kodu aç"), ImVec2(-FLT_MIN, 0.f)) && onOpenScript)
                    onOpenScript(ns.scriptName);
                ImGui::EndDisabled();
            },
            [this, &bindTo](NativeScriptComponent& ns) {
                if (bindTo.empty()) drawScriptProperties(ns);
            });
        if (!bindTo.empty() && reg.valid(e)) ScriptRegistry::bindTo(reg, e, bindTo);
    }

    if (readOnly) {
        ImGui::EndDisabled();
        ImGui::End();
        return;
    }
    ImGui::Spacing();
    if (const entt::entity next = drawAddComponent(*scene, e); next != entt::null) selected = next;
    // Görsel doğrulama (_FOCUS=inspector-end): son kartlar görünsün diye en alta kayar.
    static const bool scrollToEnd = [] {
        const char* focus = std::getenv("CROWENGINE_EDITOR_FOCUS");
        return focus && std::string(focus) == "inspector-end";
    }();
    if (scrollToEnd) ImGui::SetScrollY(ImGui::GetScrollMaxY());
    ImGui::End();
}

// ── Script ayarları ─────────────────────────────────────────────────────────
// Script'in properties() içinde bildirdiği değişkenler. Düzenlemede değer
// nesneye özel kaydedilir; oynarken çalışan script'in o anki değeri görünür
// ve değişiklik ona hemen uygulanır. Sağdaki düğme varsayılana döndürür.
// ════════════════════════════════════════════════════════════════════════════
//  Çoklu düzenleme (C2.1): yansımaya dayalı genel alan çizici
// ════════════════════════════════════════════════════════════════════════════
namespace {

// Alanın Inspector etiketi: animasyon adı, sık anahtarların Türkçesi ya da anahtar.
const char* fieldLabel(const FieldInfo& f) {
    if (f.animLabel) return tr(f.animLabel);
    static const std::pair<const char*, const char*> kNames[] = {
        { "texturePath", "Görsel" }, { "texture", "Görsel" }, { "size", "Boyut" }, { "layer", "Katman" },
        { "color", "Renk" }, { "offset", "Kayma" }, { "radius", "Yarıçap" }, { "speed", "Hız" },
        { "enabled", "Etkin" }, { "text", "Yazı" }, { "fontPath", "Font" }, { "fontSize", "Punto" },
        { "density", "Yoğunluk" }, { "friction", "Sürtünme" }, { "restitution", "Sekme" },
        { "isSensor", "Algılayıcı" }, { "gravityScale", "Yerçekimi çarpanı" }, { "volume", "Ses düzeyi" },
        { "loop", "Döngü" }, { "zoom", "Yakınlık" }, { "points", "Noktalar" }, { "width", "Genişlik" },
        { "height", "Yükseklik" }, { "mask", "Çarpışma maskesi" }, { "category", "Çarpışma katmanı" },
        { "type", "Tür" }, { "uvOffset", "Sayfa parçası" }, { "uvSize", "Parça boyutu" },
        { "flipX", "Yatay çevir" }, { "flipY", "Dikey çevir" }, { "blend", "Karışım" }, { "filter", "Filtre" },
        { "unshaded", "Işıktan etkilenmez" }, { "energy", "Güç" }, { "shadows", "Gölge" },
        { "closed", "Kapalı" }, { "smooth", "Yumuşak" }, { "progress", "İlerleme" }, { "rotate", "Yöne dön" },
        { "path", "Yol" }, { "fixedRotation", "Dönmesin" }, { "linearDamping", "Hız sönümü" },
        { "angularDamping", "Dönüş sönümü" }, { "bullet", "Hızlı nesne" }, { "canSleep", "Uyuyabilir" },
    };
    for (const auto& [key, name] : kNames)
        if (std::strcmp(f.key, key) == 0) return tr(name);
    return f.key;
}

// Farklı değerli alan "—" gösterir; sürüklenince birincilin değerinden başlar.
const char* mixedFormat(bool mixed, const char* format) { return mixed ? "—" : format; }

// Alanın düzenleyicisi; değişince true. Bilinmeyen/çok değerli alanlar salt okunur.
bool reflectedField(const FieldInfo& f, void* component, bool mixed) {
    void* p = f.access(component);
    const float lo = std::isfinite(f.loadMin) ? f.loadMin : 0.f;
    const float hi = std::isfinite(f.loadMax) ? f.loadMax : 0.f;
    const std::string key = f.key;
    switch (f.type) {
    case FieldType::Bool: {
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixed);
        const bool changed = ImGui::Checkbox("##v", static_cast<bool*>(p));
        ImGui::PopItemFlag();
        return changed;
    }
    case FieldType::Int:
        return ImGui::DragInt("##v", static_cast<int*>(p), 0.2f, static_cast<int>(lo), static_cast<int>(hi),
                              mixedFormat(mixed, "%d"));
    case FieldType::UInt16: {
        int v = *static_cast<std::uint16_t*>(p);
        if (!ImGui::DragInt("##v", &v, 1.f, 0, 65535, mixedFormat(mixed, "%d"))) return false;
        *static_cast<std::uint16_t*>(p) = static_cast<std::uint16_t>(std::clamp(v, 0, 65535));
        return true;
    }
    case FieldType::Float:
        return ImGui::DragFloat("##v", static_cast<float*>(p), 0.05f, lo, hi, mixedFormat(mixed, "%.3g"));
    case FieldType::Vec2:
        return ImGui::DragFloat2("##v", &static_cast<glm::vec2*>(p)->x, 0.1f, lo, hi, mixedFormat(mixed, "%.2f"));
    case FieldType::Vec3:
        return ImGui::DragFloat3("##v", &static_cast<glm::vec3*>(p)->x, 0.1f, lo, hi, mixedFormat(mixed, "%.2f"));
    case FieldType::Vec4: {
        const bool color = key.find("olor") != std::string::npos || key == "tint";
        if (color && !mixed) return EditorUI::ColorField("##v", &static_cast<glm::vec4*>(p)->x);
        return ImGui::DragFloat4("##v", &static_cast<glm::vec4*>(p)->x, 0.01f, lo, hi, mixedFormat(mixed, "%.2f"));
    }
    case FieldType::String:
        if (mixed) ImGui::TextDisabled(tr("— (farklı)"));
        return InputTextStd("##v", *static_cast<std::string*>(p));
    case FieldType::Enum: {
        const int current = f.getEnum(component);
        const char* preview = mixed ? "—" : "?";
        for (const EnumName& n : f.enums)
            if (!mixed && n.value == current) preview = n.name;
        bool changed = false;
        if (EditorUI::BeginCombo("##v", preview)) {
            for (const EnumName& n : f.enums)
                if (ImGui::Selectable(n.name, !mixed && n.value == current)) {
                    f.setEnum(component, n.value);
                    changed = true;
                }
            ImGui::EndCombo();
        }
        return changed;
    }
    case FieldType::Points:
        ImGui::TextDisabled(mixed ? tr("farklı noktalar") : tr("%zu nokta"), static_cast<const std::vector<glm::vec2>*>(p)->size());
        return false;
    }
    return false;
}

} // namespace

void InspectorPanel::drawMulti(Scene& scene, entt::entity primary, const std::vector<entt::entity>& items) {
    auto& reg = scene.getRegistry();
    const auto& pal = EditorTheme::pal();
    std::vector<entt::entity> others;
    for (const entt::entity e : items)
        if (e != primary && reg.valid(e)) others.push_back(e);

    // ── Başlık: kaç nesne, adları ───────────────────────────────────────
    ImGui::TextColored(pal.accent, tr("%zu nesne seçili"), others.size() + 1);
    {
        std::string names;
        int listed = 0;
        for (const entt::entity e : items) {
            if (!reg.valid(e)) continue;
            if (listed++ == 5) { names += ", …"; break; }
            if (!names.empty()) names += ", ";
            names += reg.all_of<TagComponent>(e) ? reg.get<TagComponent>(e).name : "?";
        }
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(pal.textDim, "%s", names.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.textDim, tr("Farklı değerler \"—\" görünür; değiştirilen alan hepsine yazılır."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    // ── Etkin / görünür ─────────────────────────────────────────────────
    auto state = [&](entt::entity e) {
        const auto* s = reg.try_get<EntityStateComponent>(e);
        return std::pair<bool, bool>(!s || s->enabled, !s || s->visible);
    };
    if (EditorUI::BeginProperties("##multi_state")) {
        const auto [en, vis] = state(primary);
        bool mixedEn = false, mixedVis = false;
        for (const entt::entity e : others) {
            mixedEn = mixedEn || state(e).first != en;
            mixedVis = mixedVis || state(e).second != vis;
        }
        Property(tr("Etkin"));
        bool enabled = en;
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixedEn);
        if (ImGui::Checkbox("##men", &enabled))
            for (const entt::entity e : items) scene.setEnabled(e, enabled);
        ImGui::PopItemFlag();
        Property(tr("Görünür"));
        bool visible = vis;
        ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, mixedVis);
        if (ImGui::Checkbox("##mvis", &visible))
            for (const entt::entity e : items) scene.setVisible(e, visible);
        ImGui::PopItemFlag();
        EditorUI::EndProperties();
    }

    // ── Dönüşüm (yerel): eksen başına; değişen eksen hepsine ────────────
    if (reg.all_of<TransformComponent>(primary) &&
        EditorUI::ComponentHeader("multi_transform", Icon::Move, tr("Dönüşüm"))) {
        if (EditorUI::BeginProperties("##multi_tr")) {
            auto axisRow = [&](const char* label, const char* id, auto member, int n, float speed, const char* fmt) {
                Property(label);
                float* pv = &(reg.get<TransformComponent>(primary).*member).x;
                bool mixed = false;
                for (const entt::entity e : others)
                    if (const auto* t = reg.try_get<TransformComponent>(e))
                        for (int i = 0; i < n; ++i) mixed = mixed || (&(t->*member).x)[i] != pv[i];
                // Yalnız alanın kendi bileşenleri okunur (iki bileşenli alanda
                // pv[2] vektörün dışına taşardı).
                float v[3] = { 0.f, 0.f, 0.f };
                for (int i = 0; i < n; ++i) v[i] = pv[i];
                if (ImGui::DragScalarN(id, ImGuiDataType_Float, v, n, speed, nullptr, nullptr, mixedFormat(mixed, fmt)))
                    for (int i = 0; i < n; ++i)
                        if (v[i] != pv[i])
                            for (const entt::entity e : items)
                                if (auto* t = reg.try_get<TransformComponent>(e)) (&(t->*member).x)[i] = v[i];
            };
            axisRow(tr("Konum"), "##mpos", &TransformComponent::position, 2, 1.f, "%.1f");
            // Açı: yalnız Z.
            Property(tr("Açı"));
            float& rz = reg.get<TransformComponent>(primary).rotation.z;
            bool mixedRot = false;
            for (const entt::entity e : others)
                if (const auto* t = reg.try_get<TransformComponent>(e)) mixedRot = mixedRot || t->rotation.z != rz;
            float angle = rz;
            if (ImGui::DragFloat("##mrot", &angle, 0.5f, 0.f, 0.f, mixedFormat(mixedRot, "%.1f°")))
                for (const entt::entity e : items)
                    if (auto* t = reg.try_get<TransformComponent>(e)) t->rotation.z = angle;
            axisRow(tr("Ölçek"), "##mscale", &TransformComponent::scale, 2, 0.01f, "%.2f");
            EditorUI::EndProperties();
        }
    }

    // ── Hepsinde olan bileşenler: yansıma alanları ──────────────────────
    std::string partial;
    for (const ComponentInfo& info : ComponentRegistry::all()) {
        if (!info.has || info.key == "State") continue;
        int count = 0;
        for (const entt::entity e : items) count += info.has(reg, e) ? 1 : 0;
        if (count == 0) continue;
        const std::string name = info.name.empty() ? info.key : info.name;
        if (count < static_cast<int>(items.size())) {
            partial += (partial.empty() ? "" : ", ") + name + " (" + std::to_string(count) + "/" +
                       std::to_string(items.size()) + ")";
            continue;
        }
        bool remove = false;
        const std::string id = "multi_" + info.key;
        if (!EditorUI::ComponentHeader(id.c_str(), ComponentIcons::of(info), name.c_str(), &remove)) {
            if (remove) for (const entt::entity e : items) info.remove(reg, e);
            continue;
        }
        if (info.fields.empty() || !info.find) {
            ImGui::TextDisabled(tr("Bu bileşen birlikte düzenlenemez; nesneleri tek tek seç."));
        } else if (EditorUI::BeginProperties(("##" + id).c_str())) {
            void* mine = info.find(reg, primary);
            for (const FieldInfo& f : info.fields) {
                ImGui::PushID(f.key);
                bool mixed = false;
                for (const entt::entity e : others)
                    if (const void* theirs = info.find(reg, e)) mixed = mixed || !SceneJson::fieldEquals(f, mine, theirs);
                Property(fieldLabel(f));
                if (reflectedField(f, mine, mixed))
                    for (const entt::entity e : others)
                        if (void* theirs = info.find(reg, e)) SceneJson::copyField(f, theirs, mine);
                ImGui::PopID();
            }
            EditorUI::EndProperties();
        }
        if (remove) for (const entt::entity e : items) info.remove(reg, e);
        ImGui::Spacing();
    }
    if (!partial.empty()) {
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(pal.textDim, tr("Yalnız bazılarında: %s"), partial.c_str());
        ImGui::PopTextWrapPos();
    }
}

void InspectorPanel::drawScriptProperties(NativeScriptComponent& ns) {
    if (ns.scriptName.empty() || !ScriptRegistry::has(ns.scriptName)) return;
    const auto& declared = ScriptRegistry::describe(ns.scriptName);
    const auto& pal = EditorTheme::pal();
    ImGui::Spacing();
    if (declared.empty()) {
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(pal.textDim, tr("Bu script Inspector'a ayar açmıyor. Değişkenlerini burada "
                                        "ayarlamak için script'e properties() ekle (şablonda örnek var)."));
        ImGui::PopTextWrapPos();
        return;
    }
    const bool live = ns.instance != nullptr;
    const std::vector<ScriptProperties::Info> current =
        live ? ScriptRegistry::readProperties(ns) : std::vector<ScriptProperties::Info>{};
    ImGui::TextColored(pal.textDim, "%s", live ? tr("AYARLAR  ·  oyundaki değerler") : "AYARLAR");
    if (!EditorUI::BeginProperties("##script_props")) return;
    const float h = ImGui::GetFrameHeight();
    for (std::size_t i = 0; i < declared.size(); ++i) {
        const ScriptProperties::Info& p = declared[i];
        ImGui::PushID(p.name.c_str());
        const auto stored = ns.propertyValues.find(p.name);
        const bool overridden = stored != ns.propertyValues.end();
        // Gösterilen değer: oyunda canlı değer, değilse kayıtlı ya da varsayılan.
        ScriptValue shown = p.value;
        if (live && i < current.size() && current[i].name == p.name) shown = current[i].value;
        else if (overridden && stored->second.kind == p.value.kind) shown = stored->second;
        else if (overridden && p.type == ScriptProperties::Type::Bool &&
                 stored->second.kind == ScriptValue::Kind::Number) shown.number.x = stored->second.number.x;
        std::string tip = p.tip;
        if (!tip.empty()) tip += "\n";
        tip += overridden ? tr("Bu nesneye özel değer.") : tr("Script'teki varsayılan.");
        const std::string label = paramLabel(p.name);
        Property(label.c_str(), tip.c_str());
        const float rowX = ImGui::GetCursorPosX();
        const float avail = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(avail - h - 4.f);
        bool changed = false;
        const bool ranged = p.max > p.min;
        switch (p.type) {
        case ScriptProperties::Type::Float:
            changed = ranged ? EditorUI::SliderFloat("##v", &shown.number.x, p.min, p.max, "%.2f")
                             : ImGui::DragFloat("##v", &shown.number.x, 0.1f, 0.f, 0.f, "%.2f");
            break;
        case ScriptProperties::Type::Int: {
            int v = static_cast<int>(std::lround(shown.number.x));
            changed = ranged ? EditorUI::SliderInt("##v", &v, static_cast<int>(p.min), static_cast<int>(p.max))
                             : ImGui::DragInt("##v", &v, 0.2f);
            shown.number.x = static_cast<float>(v);
            break;
        }
        case ScriptProperties::Type::Bool: {
            bool b = shown.number.x > 0.5f;
            if (ImGui::Checkbox("##v", &b)) { shown.number.x = b ? 1.f : 0.f; changed = true; }
            break;
        }
        case ScriptProperties::Type::String: {
            std::string text = shown.text;
            ImGui::SetNextItemWidth(avail - h - 4.f);
            if (InputTextStd("##v", text, 256)) { shown.text = text; changed = true; }
            break;
        }
        case ScriptProperties::Type::Vec2:
            changed = EditorUI::DragVec2("##v", &shown.number.x, 0.5f);
            break;
        case ScriptProperties::Type::Color:
            changed = EditorUI::ColorField("##v", &shown.number.x, avail - h - 4.f);
            break;
        }
        const float itemH = ImGui::GetItemRectSize().y;
        ImGui::SameLine(0.f, 0.f);
        ImGui::SetCursorPosX(rowX + avail - h);
        if (itemH > h) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (itemH - h) * 0.5f);
        if (EditorUI::ToolButton("##reset", Icon::Undo, false, overridden, tr("Varsayılana döndür"), ImVec2(h, h))) {
            ns.propertyValues.erase(p.name);
            if (live) {   // çalışan script'e varsayılanı geri yaz
                ScriptValueMap defaults{ { p.name, p.value } };
                std::swap(defaults, ns.propertyValues);
                ScriptRegistry::applyProperties(ns);
                std::swap(defaults, ns.propertyValues);
            }
        } else if (changed) {
            shown.kind = p.value.kind;
            ns.propertyValues[p.name] = shown;
            if (live) ScriptRegistry::applyProperties(ns);
        }
        ImGui::PopID();
    }
    EditorUI::EndProperties();
}

// ── Bileşen ekle ────────────────────────────────────────────────────────────
entt::entity InspectorPanel::drawAddComponent(Scene& scene, entt::entity e) {
    auto& reg = scene.getRegistry();
    const auto& pal = EditorTheme::pal();
    // Kartların sonunda ince kenarlı hayalet satır: başlıktaki + ile aynı liste.
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float rowW = ImGui::GetContentRegionAvail().x, rowH = 34.f;
    const bool rowClicked = ImGui::InvisibleButton("##addcomp_row", ImVec2(std::max(1.f, rowW), rowH));
    {
        const float hv = EditorAnim::itemHover();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 mx(pos.x + rowW, pos.y + rowH);
        if (hv > 0.01f) dl->AddRectFilled(pos, mx, EditorTheme::U32(EditorTheme::alpha(pal.accent, 0.08f * hv)), EditorTheme::kRadiusLg);
        dl->AddRect(pos, mx, EditorTheme::U32(EditorTheme::mix(pal.bg2, pal.accent, 0.55f * hv)), EditorTheme::kRadiusLg, 0, 1.f);
        const char* label = tr("Bileşen ekle");
        const ImVec2 ts = ImGui::CalcTextSize(label);
        const float cx = pos.x + rowW * 0.5f, cy = pos.y + rowH * 0.5f;
        const ImU32 fg = EditorTheme::U32(EditorTheme::mix(pal.textDim, pal.accentHi, hv));
        EditorUI::DrawIcon(dl, Icon::Plus, ImVec2(cx - ts.x * 0.5f - 6.f, cy), 5.f, fg, 1.6f);
        dl->AddText(ImVec2(cx - ts.x * 0.5f + 6.f, cy - ts.y * 0.5f), fg, label);
    }
    if (rowClicked || m_openAddMenu) {
        m_openAddMenu = false;
        std::snprintf(m_addFilter, sizeof(m_addFilter), "%s", m_openAddFilter.c_str());
        m_openAddFilter.clear();
        if (m_addFromHeader) ImGui::SetNextWindowPos(m_addAnchor, ImGuiCond_Always, ImVec2(1.f, 0.f));
        else ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y + rowH + 4.f));
        m_addFromHeader = false;
        ImGui::OpenPopup("##addcomp");
    }

    if (!ImGui::BeginPopup("##addcomp")) return entt::null;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(260.f);
    ImGui::InputTextWithHint("##filter", tr("Bileşen ara..."), m_addFilter, sizeof(m_addFilter));

    // Editörden eklenince ilk ayar (görsele sığdır, varsayılan font, arayüz kutusu).
    // Listede olmayan bileşen varsayılan değerleriyle eklenir.
    struct Setup { const char* key; void (*add)(entt::registry&, entt::entity); };
    static const Setup kSetups[] = {
        { "Sprite",
          [](entt::registry& r, entt::entity x) {
              auto& s = r.emplace<SpriteComponent>(x);
              s.textureID = Renderer2D::getWhiteTextureID(); s.size = { 64.f, 64.f }; } },
        { "Text",
          [](entt::registry& r, entt::entity x) {
              auto& t = r.emplace<TextComponent>(x);
              t.text = tr("Metin");
              t.fontPath = EntityTemplates::defaultFontPath();   // fontsuz metin görünmezdi
          } },
        { "AnimationPlayer",
          [](entt::registry& r, entt::entity x) {
              auto& ap = r.emplace<AnimationPlayerComponent>(x);
              AnimationClip clip;
              clip.name = "animasyon";
              ap.animations.push_back(clip); } },
        { "AnimationTree",
          [](entt::registry& r, entt::entity x) {
              // Nesnenin animasyonlarından birer durum (Oynatıcı'nınkiler, yoksa sprite klipleri).
              auto& tree = r.emplace<AnimationTreeComponent>(x);
              std::vector<std::string> names;
              if (const auto* ap = r.try_get<AnimationPlayerComponent>(x))
                  for (const AnimationClip& c : ap->animations) names.push_back(c.name);
              if (names.empty())
                  if (const auto* sa = r.try_get<SpriteAnimationComponent>(x))
                      for (const SpriteClip& c : sa->clips) names.push_back(c.name);
              if (names.empty()) names.push_back("");
              for (size_t i = 0; i < names.size(); ++i) {
                  AnimState s;
                  s.name = names[i].empty() ? tr("Bekle") : names[i];
                  s.name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s.name[0])));
                  if (tree.findState(s.name) >= 0) s.name += " " + std::to_string(i + 1);
                  s.animation = names[i];
                  s.position = { static_cast<float>(i % 3) * 220.f, static_cast<float>(i / 3) * 110.f };
                  tree.states.push_back(s);
              }
              tree.start = tree.states.front().name; } },
        { "BoxCollider",
          [](entt::registry& r, entt::entity x) {
              auto& b = r.emplace<BoxColliderComponent>(x);
              if (auto* s = r.try_get<SpriteComponent>(x)) b.size = s->size; else b.size = { 48.f, 48.f }; } },
        { "CircleCollider",
          [](entt::registry& r, entt::entity x) { r.emplace<CircleColliderComponent>(x).radius = 24.f; } },
        { "Collider3D",
          [](entt::registry& r, entt::entity x) { Physics3D::autoCollider(r, x, r.emplace<Collider3DComponent>(x)); } },
        { "RigidBody3D",
          [](entt::registry& r, entt::entity x) {
              r.emplace<RigidBody3DComponent>(x);
              // Gövde şekilsiz kurulmaz: nesnede de alt nesnelerinde de çarpıştırıcı yoksa eklenir.
              std::vector<entt::entity> subtree;
              Hierarchy::collectSubtree(r, x, subtree);
              if (std::none_of(subtree.begin(), subtree.end(),
                               [&r](entt::entity c) { return r.all_of<Collider3DComponent>(c); }))
                  Physics3D::autoCollider(r, x, r.emplace<Collider3DComponent>(x));
          } },
        { "CharacterBody3D",
          [](entt::registry& r, entt::entity x) {
              r.emplace<CharacterBody3DComponent>(x);
              // Mesh'li nesnede kapsül mesh'e uyar; mesh yoksa varsayılan 2 m kapsül.
              if (r.all_of<MeshRendererComponent>(x) && !r.all_of<Collider3DComponent>(x)) {
                  auto& c = r.emplace<Collider3DComponent>(x);
                  c.shape = Collider3DComponent::Shape::Capsule;
                  Physics3D::fitToMesh(r, x, c);
              }
          } },
        { "CapsuleCollider",
          [](entt::registry& r, entt::entity x) {
              auto& c = r.emplace<CapsuleColliderComponent>(x);
              if (const auto* s = r.try_get<SpriteComponent>(x)) {   // görsele sığdır
                  c.radius = std::max(1.f, std::abs(s->size.x) * 0.5f);
                  c.height = std::max(c.radius * 2.f, std::abs(s->size.y));
              } } },
        { "PolygonCollider",
          [](entt::registry& r, entt::entity x) {
              auto& c = r.emplace<PolygonColliderComponent>(x);
              if (const auto* p = r.try_get<Polygon2DComponent>(x)) c.points = p->points;
              else if (const auto* s = r.try_get<SpriteComponent>(x)) {
                  const glm::vec2 h = s->size * 0.5f;
                  c.points = { { -h.x, -h.y }, { h.x, -h.y }, { h.x, h.y }, { -h.x, h.y } };
              } } },
        { "ChainCollider",
          [](entt::registry& r, entt::entity x) {
              auto& c = r.emplace<ChainColliderComponent>(x);
              if (const auto* l = r.try_get<Line2DComponent>(x)) { c.points = l->points; c.closed = l->closed; }
          } },
        { "CharacterBody",
          [](entt::registry& r, entt::entity x) {
              r.emplace<CharacterBodyComponent>(x);
              // Karakter kinematik bir gövde ve bir şekil ister: yoksa eklenir.
              auto& rb = r.get_or_emplace<RigidBodyComponent>(x);
              rb.type = RigidBodyComponent::BodyType::Kinematic;
              rb.fixedRotation = true;
              if (!r.any_of<CapsuleColliderComponent, BoxColliderComponent, CircleColliderComponent>(x)) {
                  auto& c = r.emplace<CapsuleColliderComponent>(x);
                  if (const auto* s = r.try_get<SpriteComponent>(x)) {
                      c.radius = std::max(1.f, std::abs(s->size.x) * 0.4f);
                      c.height = std::max(c.radius * 2.f, std::abs(s->size.y) * 0.95f);
                  }
              } } },
        { "LightOccluder2D",
          [](entt::registry& r, entt::entity x) {
              auto& o = r.emplace<LightOccluder2DComponent>(x);
              if (auto* s = r.try_get<SpriteComponent>(x)) {   // görselin kenarlarına
                  const glm::vec2 h = s->size * 0.5f;
                  o.points = { { -h.x, -h.y }, { h.x, -h.y }, { h.x, h.y }, { -h.x, h.y } };
              } } },
        { "Parallax",
          [](entt::registry& r, entt::entity x) {
              auto& p = r.emplace<ParallaxComponent>(x);
              p.relative = true;   // editörde konduğu yerde görünür
              if (const auto* s = r.try_get<SpriteComponent>(x)) p.repeatSize = { std::abs(s->size.x), 0.f };
          } },
        { "Tilemap",
          [](entt::registry& r, entt::entity x) {
              auto& t = r.emplace<TilemapComponent>(x);
              t.width = 16; t.height = 8; t.cellSize = 32.f; t.ensureSize(); } },
        { "UIRect",
          [](entt::registry& r, entt::entity x) { ensureUIRect(r, x, { 200.f, 60.f }); } },
        { "UIPanel",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 360.f, 240.f }); r.emplace<UIPanelComponent>(x); } },
        { "UILabel",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 240.f, 40.f }, UIMouseFilter::Ignore);
              r.emplace<UILabelComponent>(x).fontPath = EntityTemplates::defaultFontPath(); } },
        { "UIImage",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 128.f, 128.f }, UIMouseFilter::Ignore); r.emplace<UIImageComponent>(x); } },
        { "UIButton",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 220.f, 52.f });
              r.emplace<UIButtonComponent>(x).fontPath = EntityTemplates::defaultFontPath(); } },
        { "UIProgressBar",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 280.f, 22.f }, UIMouseFilter::Ignore); r.emplace<UIProgressBarComponent>(x); } },
        { "UISlider",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 280.f, 30.f }); r.emplace<UISliderComponent>(x); } },
        { "UICheckBox",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 240.f, 34.f });
              r.emplace<UICheckBoxComponent>(x).fontPath = EntityTemplates::defaultFontPath(); } },
        { "UIContainer",
          [](entt::registry& r, entt::entity x) {
              ensureUIRect(r, x, { 260.f, 200.f }, UIMouseFilter::Ignore); r.emplace<UIContainerComponent>(x); } },
    };
    auto addComponent = [&](const ComponentInfo& info) {
        for (const Setup& setup : kSetups)
            if (info.key == setup.key) return setup.add(reg, e);
        info.emplace(reg, e);
    };

    // Menü kayıttan üretilir (ComponentInfo::name/category/icon/keywords);
    // kategoriler bu sırayla, bilinmeyenler sonda.
    static const char* const kCategories[] = { "Görünüm", "Fizik", "Işık", "Ses",
                                               "Efekt ve harita", "Davranış", "Arayüz" };
    auto rank = [](const std::string& category) {
        const auto it = std::find(std::begin(kCategories), std::end(kCategories), category);
        return static_cast<int>(it - std::begin(kCategories));
    };
    std::vector<const ComponentInfo*> entries;
    for (const ComponentInfo& info : ComponentRegistry::all())
        if (!info.name.empty() && info.has && info.emplace) entries.push_back(&info);
    std::stable_sort(entries.begin(), entries.end(), [&](const ComponentInfo* a, const ComponentInfo* b) {
        const int ra = rank(a->category), rb = rank(b->category);
        return ra != rb ? ra < rb : a->category < b->category;   // bilinmeyenler de kendi aralarında öbeklenir
    });

    entt::entity select = entt::null;
    // Nesne başına tek script (Godot gibi): ikinci davranış bir çocuk
    // nesnede çalışır. Script'i olan nesnede öğe gizlenmez, bunu önerir.
    auto secondScript = [&](const ComponentInfo* entry) { return entry->key == "Script" && entry->has(reg, e); };
    auto available = [&](const ComponentInfo* entry) { return !entry->has(reg, e) || secondScript(entry); };
    // Bileşen satırı: simge + ad; aramada kategorisi sağda soluk yazılır.
    auto row = [&](const ComponentInfo* entry, bool showCategory) {
        const bool second = secondScript(entry);
        ImGui::PushID(entry->key.c_str());
        if (ImGui::Selectable("##add", false, 0, ImVec2(260.f, 26.f))) {
            if (second) {
                const std::string owner = reg.all_of<TagComponent>(e) ? reg.get<TagComponent>(e).name : tr("Nesne");
                Entity child = scene.createChild(e, Hierarchy::uniqueName(reg, e, owner + tr(" Davranış")));
                child.addComponent<NativeScriptComponent>();
                select = child.getHandle();
            } else {
                addComponent(*entry);
            }
            ImGui::CloseCurrentPopup();
        }
        if (second && ImGui::IsItemHovered())
            ImGui::SetTooltip(tr("Bir nesnede tek script olur. İkinci davranış bu nesnenin altına\n"
                              "kurulan çocuk nesnede çalışır; çocuk ebeveyniyle birlikte hareket eder\n"
                              "ve script'i parent() ile ebeveyne ulaşır."));
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float cy = (mn.y + mx.y) * 0.5f;
        EditorUI::DrawIcon(dl, ComponentIcons::of(*entry), ImVec2(mn.x + 12.f, cy), 6.5f,
                           EditorTheme::U32(pal.accent), 1.6f);
        const std::string label = second ? tr(entry->name) + tr(" (çocuk nesneye)") : tr(entry->name);
        const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
        dl->AddText(ImVec2(mn.x + 28.f, cy - ts.y * 0.5f), EditorTheme::U32(pal.text), label.c_str());
        if (showCategory) {
            const char* category = tr(entry->category.c_str());
            const ImVec2 cs = ImGui::CalcTextSize(category);
            dl->AddText(ImVec2(mx.x - cs.x - 8.f, cy - cs.y * 0.5f), EditorTheme::U32(pal.textDim), category);
        }
        ImGui::PopID();
    };

    bool any = false;
    if (m_addFilter[0]) {
        // Arama: bütün kategorilerden düz liste (Türkçe harf duyarsız).
        for (const ComponentInfo* entry : entries) {
            if (!available(entry) ||
                !TextSearch::containsQuery(entry->name + " " + entry->keywords + " " + entry->category + " " +
                                               tr(entry->name) + " " + tr(entry->category), m_addFilter))
                continue;
            any = true;
            row(entry, true);
        }
        if (!any) ImGui::TextDisabled(tr("Eşleşen bileşen yok."));
    } else {
        // Kategoriler alt menüdür: üzerine gelince sağda kendi listesi açılır.
        auto categoryIcon = [](const std::string& category) {
            if (category == "Görünüm") return Icon::Scene;
            if (category == "Fizik") return Icon::Capsule;
            if (category == "Işık") return Icon::Light;
            if (category == "Ses") return Icon::Sound;
            if (category == "Efekt ve harita") return Icon::Spark;
            if (category == "Davranış") return Icon::Code;
            if (category == "Arayüz") return Icon::UIPanel;
            return Icon::Box;
        };
        for (std::size_t i = 0; i < entries.size();) {
            const std::string& category = entries[i]->category;
            std::size_t end = i;
            bool hasAny = false;
            while (end < entries.size() && entries[end]->category == category) hasAny |= available(entries[end++]);
            if (hasAny) {
                any = true;
                if (EditorUI::BeginIconMenu(tr(category.c_str()), categoryIcon(category))) {
                    for (std::size_t k = i; k < end; ++k)
                        if (available(entries[k])) row(entries[k], false);
                    ImGui::EndMenu();
                }
            }
            i = end;
        }
        if (!any) ImGui::TextDisabled(tr("Eklenecek bileşen yok."));
    }
    ImGui::EndPopup();
    return select;
}

// ── Seçim yokken: sahnenin kendisi ─────────────────────────────────────────
void InspectorPanel::drawScene(Scene& scene, const SceneInspectorInfo* info) {
    const auto& pal = EditorTheme::pal();
    auto& reg = scene.getRegistry();
    const std::string file = info ? info->file : std::string{};
    const std::string title = file.empty() ? scene.getName()
                                           : std::filesystem::u8path(file).stem().u8string();

    // Başlık kartı
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        // Nesne kimlik kartıyla aynı dil: düz kare karo, vurgu yüzüyle ad.
        const float h = 42.f, tile = 38.f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(p.x + 2.f, p.y + 2.f), ImVec2(p.x + 2.f + tile, p.y + 2.f + tile),
                          EditorTheme::U32(pal.light ? pal.bg2 : pal.bg1), EditorTheme::kRadius);
        EditorUI::DrawIcon(dl, Icon::Scene, ImVec2(p.x + 2.f + tile * 0.5f, p.y + 2.f + tile * 0.5f), 8.f,
                           EditorTheme::U32(pal.light ? pal.accentLo : pal.accent), 1.5f);
        dl->AddText(EditorUI::StrongFont(), ImGui::GetFontSize(), ImVec2(p.x + tile + 14.f, p.y + 1.f),
                    EditorTheme::U32(pal.text), title.c_str());
        std::string sub = file.empty() ? tr("kaydedilmemiş sahne") : file;
        if (info && info->dirty) sub += tr("  ·  kaydedilmedi");
        dl->AddText(ImVec2(p.x + tile + 14.f, p.y + tile - ImGui::GetTextLineHeight() + 3.f),
                    EditorTheme::U32(pal.textDim), sub.c_str());
        ImGui::Dummy(ImVec2(w, h));
    }
    ImGui::Spacing();

    if (info) {
        if (info->isStartScene) {
            ImGui::PushStyleColor(ImGuiCol_Text, pal.accent2);
            ImGui::TextUnformatted(tr("●  Oyun bu sahneyle başlar"));
            ImGui::PopStyleColor();
        } else if (info->makeStartScene) {
            if (!info->editable) ImGui::BeginDisabled();
            if (ImGui::Button(tr("Başlangıç sahnesi yap"), ImVec2(-FLT_MIN, 0.f)))
                info->makeStartScene();
            if (!info->editable) ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip(tr("Oyun (dışa aktarılan paket dahil) bu sahneyle açılır."));
        }
    }
    ImGui::Spacing();

    const bool editable = !info || info->editable;
    if (!editable) ImGui::BeginDisabled();
    SceneSettings& st = scene.settings();

    if (EditorUI::ComponentHeader("scene_physics", Icon::Box, tr("Fizik")) &&
        EditorUI::BeginProperties("##sphys")) {
        Property(tr("Yerçekimi"), tr("px/sn². Platform oyunları için aşağı doğru, kuşbakışı için 0."));
        EditorUI::DragVec2("##grav", &st.gravity.x, 5.f, -10000.f, 10000.f, "%.0f");
        // Hazır değerler: alanın genişliğini paylaşan parçalı düğme; geçerli
        // değere denk gelen parça vurgulanır.
        Property(tr("Hazır"), tr("Platform: -800 · Ay: -260 · Yok: kuşbakışı oyunlar"));
        static const char* kPresetNames[] = { "Platform", "Ay", "Yok" };
        static const float kPresetY[] = { -800.f, -260.f, 0.f };
        int current = -1;
        for (int i = 0; i < 3; ++i)
            if (st.gravity.x == 0.f && st.gravity.y == kPresetY[i]) current = i;
        if (const int picked = EditorUI::Segmented("##grav_presets", kPresetNames, 3, current);
            picked >= 0)
            st.gravity = { 0.f, kPresetY[picked] };
        Property(tr("3D yerçekimi"), tr("m/sn²; 3D gövdeler ve karakterler (Jolt).\n"
                                 "Dünya: -9,81 · Ay: -1,62 · Yok: uzay oyunları"));
        EditorUI::DragVec3("##grav3", &st.gravity3D.x, 0.05f, -1000.f, 1000.f, "%.2f");
        Property(tr("Hazır"));
        static const char* kPreset3Names[] = { "Dünya", "Ay", "Yok" };
        static const float kPreset3Y[] = { -9.81f, -1.62f, 0.f };
        int current3 = -1;
        for (int i = 0; i < 3; ++i)
            if (st.gravity3D.x == 0.f && st.gravity3D.z == 0.f && st.gravity3D.y == kPreset3Y[i]) current3 = i;
        if (const int picked = EditorUI::Segmented("##grav3_presets", kPreset3Names, 3, current3); picked >= 0)
            st.gravity3D = { 0.f, kPreset3Y[picked], 0.f };
        EditorUI::EndProperties();
    }
    ImGui::Spacing();
    if (EditorUI::ComponentHeader("scene_nav", Icon::Move, tr("Yol bulma")) &&
        EditorUI::BeginProperties("##snav")) {
        NavigationSettings& nav = st.navigation;
        Property(tr("Hücre boyu"), tr("Yol bulma ızgarasının hücresi. Küçük hücre dar\n"
                               "geçitleri bulur ama hesaplama yavaşlar."));
        ImGui::DragFloat("##ncell", &nav.cellSize, 0.5f, 4.f, 256.f, tr("%.0f px"));
        Property(tr("Ajan yarıçapı"), tr("Yollar engellerden en az bu kadar uzak geçer."));
        ImGui::DragFloat("##nrad", &nav.agentRadius, 0.5f, 0.f, 512.f, tr("%.0f px"));
        Property(tr("Çapraz yürüyüş")); ImGui::Checkbox("##ndiag", &nav.diagonal);
        EditorUI::EndProperties();
    }
    ImGui::Spacing();
    if (EditorUI::ComponentHeader("scene_music", Icon::Sound, tr("Müzik")) &&
        EditorUI::BeginProperties("##smusic")) {
        Property(tr("Parça"), tr("Sahne açılınca çalar. Boşsa açılınca müzik susar."));
        EditorUI::AssetField("##music", st.music, EditorUI::AssetKind::Audio, tr("Müzik yok"));
        Property(tr("Ses düzeyi"));
        EditorUI::SliderFloat("##mvol", &st.musicVolume, 0.f, 1.f, "%.2f");
        EditorUI::EndProperties();
    }
    ImGui::Spacing();
    // Görüntü ortamı (Godot'taki WorldEnvironment): arka plan ve ekran efektleri.
    if (EditorUI::ComponentHeader("scene_env", Icon::Monitor, tr("Görüntü")) &&
        EditorUI::BeginProperties("##senv")) {
        EnvironmentSettings& env = st.environment;
        Property(tr("Üst katman"), tr("Bu sahne başka bir sahnenin üstüne açılınca (pushScene) alttaki\n"
                               "sahne donuk olarak görünmeye devam eder: yarı saydam duraklatma\n"
                               "menüsü, envanter. Arka plan ve ekran efektleri alttakinden gelir."));
        ImGui::Checkbox("##overlay", &st.overlay);
        Property(tr("Y sıralı katmanlar"), tr("İşaretli çizim katmanlarında aşağıdaki (y'si küçük) nesne önde\n"
                                       "çizilir: kuşbakışı oyunda karakter ağacın önünden ve arkasından\n"
                                       "geçer. Sprite'ın Sıralama noktası ayakları gösterebilir."));
        layerMaskField("##ysort", st.ySortLayers);
        Property(tr("Arka plan"), tr("Ekranın temizlendiği renk (oyunda ve Oyun panelinde)."));
        if (EditorUI::ColorField("##bg", &env.background.x)) env.background.a = 1.f;
        Property(tr("Ortam ışığı"), tr("Işıksız yerlerin rengi (Godot CanvasModulate).\n"
                                "Beyaz = sahne olduğu gibi; koyulaştırınca 2D ışıklar öne çıkar."));
        ColorField3("##ambient", env.ambientLight);
        Property(tr("Parlama"), tr("Parlak yerler çevresine taşar (bloom).\n"
                            "Toplamalı (Add) çizilen ateş, ışık ve büyüler en çok parlar."));
        ImGui::Checkbox("##glow", &env.glow);
        if (env.glow) {
            Property(tr("Şiddet"));
            EditorUI::SliderFloat("##gint", &env.glowIntensity, 0.f, 4.f, "%.2f");
            Property(tr("Eşik"), tr("Bu parlaklığın üstü parlar (0 = her şey)."));
            EditorUI::SliderFloat("##gth", &env.glowThreshold, 0.f, 2.f, "%.2f");
            Property(tr("Yayılma"));
            EditorUI::SliderFloat("##gsp", &env.glowSpread, 0.5f, 2.f, "%.2f");
        }
        Property(tr("Renk ayarı"), tr("Parlaklık, kontrast, doygunluk ve renk tonu."));
        ImGui::Checkbox("##adj", &env.adjust);
        if (env.adjust) {
            Property(tr("Parlaklık"));
            EditorUI::SliderFloat("##bri", &env.brightness, 0.f, 2.f, "%.2f");
            Property(tr("Kontrast"));
            EditorUI::SliderFloat("##con", &env.contrast, 0.f, 2.f, "%.2f");
            Property(tr("Doygunluk"), tr("0 = siyah beyaz."));
            EditorUI::SliderFloat("##sat", &env.saturation, 0.f, 2.f, "%.2f");
            Property(tr("Renk tonu"));
            ColorField3("##tint", env.tint);
        }
        Property(tr("Vinyet"), tr("Ekranın kenarlarını karartır (ya da renklendirir)."));
        ImGui::Checkbox("##vig", &env.vignette);
        if (env.vignette) {
            Property(tr("Şiddet"));
            EditorUI::SliderFloat("##vint", &env.vignetteIntensity, 0.f, 1.f, "%.2f");
            Property(tr("Yumuşaklık"));
            EditorUI::SliderFloat("##vsm", &env.vignetteSmoothness, 0.f, 1.f, "%.2f");
            Property(tr("Renk"));
            ColorField3("##vcol", env.vignetteColor);
        }
        EditorUI::EndProperties();
    }
    ImGui::Spacing();
    // 3D ortam: gökyüzü, ortam ışığı, sis, pozlama, gölge ve 3D'nin 2D katmanlar arasındaki yeri.
    // Görsel doğrulama: CROWENGINE_EDITOR_FOCUS=scene-env3d kartı görünür yapar.
    static bool focusEnv3D = [] {
        const char* focus = std::getenv("CROWENGINE_EDITOR_FOCUS");
        return focus && std::string(focus) == "scene-env3d";
    }();
    if (focusEnv3D && ImGui::GetFrameCount() > 10) {
        ImGui::SetScrollHereY(0.f);
        focusEnv3D = false;
    }
    if (EditorUI::ComponentHeader("scene_env3d", Icon::Cube, tr("3D ortam")) &&
        EditorUI::BeginProperties("##senv3d")) {
        Environment3DSettings& e3 = st.environment3D;
        static const char* const kBg[] = { "Gökyüzü", "Düz renk", "Saydam" };
        Property(tr("Arka plan"), tr("Gökyüzü: renk geçişi ve güneş diski.\nDüz renk: Görüntü'deki arka plan rengi.\n"
                              "Saydam: 3D dünyanın arkasında 2D katmanlar görünür (2.5D)."));
        if (const int k = EditorUI::Segmented("##e3bg", kBg, 3, static_cast<int>(e3.background)); k >= 0)
            e3.background = static_cast<Background3D>(k);
        const bool sky = e3.background == Background3D::Sky;
        if (sky) {
            Property(tr("Fiziksel gök"), tr("Gök, ilk güneşin (yönlü ışık) yüksekliğine göre atmosferin\n"
                                         "saçtığı ışıktan hesaplanır: öğlen mavi, gün batımında turuncu,\n"
                                         "gece karanlık. Güneş ışığının rengi de atmosferden geçerek\n"
                                         "değişir; sis göğün rengini alır."));
            ImGui::Checkbox("##e3phys", &e3.physicalSky);
        }
        if (sky && e3.physicalSky) {
            Property(tr("Pus"), tr("Havadaki toz ve nem. Arttıkça gök beyazlaşır, güneşin\n"
                                "çevresi parlar, batan güneş daha kızıl olur. 1: açık hava."));
            EditorUI::SliderFloat("##e3haze", &e3.skyHaze, 0.f, 10.f, "%.1f");
            Property(tr("Parlaklık"), tr("Göğün güneşin şiddetine göre parlaklığı. 1: fiziksel."));
            EditorUI::SliderFloat("##e3bri", &e3.skyBrightness, 0.f, 4.f, "%.2f");
            Property(tr("Yer"), tr("Ufkun altındaki yerin rengi; göğe yansıyan ışığı da belirler."));
            ColorField3("##e3gnd", e3.skyGround);
            Property(tr("Güneş diski"), tr("İlk güneşin (yönlü ışık) yönünde gökte parlak disk."));
            ImGui::Checkbox("##e3sun", &e3.sunDisk);
            if (e3.sunDisk) {
                Property(tr("Disk boyu"));
                EditorUI::SliderFloat("##e3sunsz", &e3.sunSize, 0.2f, 8.f, "%.1f°");
            }
        } else if (sky) {
            Property(tr("Panorama"), tr("Eşdikdörtgen gök resmi (genişlik = 2 × yükseklik).\n"
                                     "Verilirse gök bu resimdir; renk geçişi ve güneş diski çizilmez."));
            EditorUI::AssetField("##e3pano", e3.skyTexture, EditorUI::AssetKind::Image, tr("Renk geçişi"));
            if (!e3.skyTexture.empty()) {
                Property(tr("Dönüş"), tr("Panoramayı dikey eksen çevresinde döndürür."));
                EditorUI::SliderFloat("##e3rot", &e3.skyRotation, -180.f, 180.f, "%.0f°");
                Property(tr("Parlaklık"));
                EditorUI::SliderFloat("##e3bri", &e3.skyBrightness, 0.f, 4.f, "%.2f");
            } else {
                Property(tr("Gök (tepe)"));   ColorField3("##e3top", e3.skyTop);
                Property(tr("Ufuk"));         ColorField3("##e3hor", e3.skyHorizon);
                Property(tr("Yer"));          ColorField3("##e3gnd", e3.skyGround);
                Property(tr("Güneş diski"), tr("İlk güneşin (yönlü ışık) yönünde gökte parlak disk."));
                ImGui::Checkbox("##e3sun", &e3.sunDisk);
                if (e3.sunDisk) {
                    Property(tr("Disk boyu"));
                    EditorUI::SliderFloat("##e3sunsz", &e3.sunSize, 0.2f, 8.f, "%.1f°");
                }
            }
        }
        if (sky) {
            Property(tr("Gökten ışık"), tr("Ortam ışığı ve yansımalar gökten gelir: yüzeyler göğün\n"
                                        "rengini alır, parlak ve metal yüzeyler göğü yansıtır.\n"
                                        "Kapalıyken aşağıdaki ortam renkleri kullanılır."));
            ImGui::Checkbox("##e3skyl", &e3.skyLighting);
        }
        if (!sky || !e3.skyLighting) {
            Property(tr("Ortam ışığı (üst)"), tr("Gölgede kalan yerlerin rengi: yukarı bakan yüzler bunu,\n"
                                          "aşağı bakanlar alttakini alır."));
            ColorField3("##e3asky", e3.ambientSky);
            Property(tr("Ortam ışığı (alt)")); ColorField3("##e3agnd", e3.ambientGround);
        }
        Property(tr("Ortam gücü"));
        EditorUI::SliderFloat("##e3aint", &e3.ambientIntensity, 0.f, 4.f, "%.2f");
        Property(tr("Sis"), tr("Uzaklık arttıkça renk sisin rengine karışır."));
        ImGui::Checkbox("##e3fog", &e3.fog);
        if (e3.fog) {
            if (!sky || !e3.physicalSky) {   // fiziksel gökte sis göğün rengini alır
                Property(tr("Sis rengi")); ColorField3("##e3fogc", e3.fogColor);
            }
            Property(tr("Yoğunluk"), tr("0: başlangıç ile bitiş arası doğrusal. 0'dan büyük: üstel sis."));
            EditorUI::SliderFloat("##e3fogd", &e3.fogDensity, 0.f, 0.3f, "%.3f");
            if (e3.fogDensity <= 0.f) {
                Property(tr("Başlangıç / bitiş"), tr("Metre."));
                float range[2] = { e3.fogStart, e3.fogEnd };
                if (EditorUI::DragVec2("##e3fogr", range, 0.5f, 0.f, 100000.f, "%.1f")) {
                    e3.fogStart = std::max(range[0], 0.f);
                    e3.fogEnd = std::max(range[1], e3.fogStart + 0.01f);
                }
            }
            Property(tr("Hacimsel ışık"), tr("Sis güneşin ışığını da saçar: cisimlerin gölgesi havada\n"
                                          "karanlık kalır, aradan sızan ışık huzme olarak görünür.\n"
                                          "Huzmeler için güneşin (yönlü ışık) gölgesi açık olmalı;\n"
                                          "gölgesiz güneşte yalnız parıltı olur."));
            ImGui::Checkbox("##e3vol", &e3.volumetricLight);
            if (e3.volumetricLight) {
                Property(tr("Huzme gücü"), tr("1: fiziksel (sisin yoğunluğuna göre). Büyüdükçe huzmeler\n"
                                           "daha parlak."));
                EditorUI::SliderFloat("##e3voli", &e3.volumetricIntensity, 0.f, 8.f, "%.2f");
                Property(tr("Yönlülük"), tr("0: ışık her yöne eşit saçılır. Büyüdükçe ileri saçılır:\n"
                                         "güneşe doğru bakınca huzmeler parlar (sis ve pus için\n"
                                         "0,5 – 0,8)."));
                EditorUI::SliderFloat("##e3vola", &e3.volumetricAnisotropy, 0.f, 0.9f, "%.2f");
                Property(tr("Huzme uzaklığı"), tr("Kameradan bu uzaklığa kadar (metre). Gölge uzaklığının\n"
                                               "ötesinde huzme yoktur, yalnız parıltı."));
                EditorUI::SliderFloat("##e3vold", &e3.volumetricDistance, 5.f, 500.f, "%.0f");
            }
        }
        static const char* const kTone[] = { "Doğrusal", "Sinematik" };
        Property(tr("Ton eşleme"), tr("Sinematik (ACES): parlak yerler yumuşakça doyar, renkler filmsi.\n"
                               "Doğrusal: renkler olduğu gibi (çizgi film görünümü)."));
        if (const int k = EditorUI::Segmented("##e3tone", kTone, 2, static_cast<int>(e3.toneMap)); k >= 0)
            e3.toneMap = static_cast<ToneMap3D>(k);
        Property(tr("Pozlama"), tr("Genel parlaklık (1 = olduğu gibi)."));
        EditorUI::SliderFloat("##e3exp", &e3.exposure, 0.1f, 4.f, "%.2f");
        Property(tr("Otomatik pozlama"), tr("Göz uyumu: görüntünün ortalama parlaklığı orta griye çekilir.\n"
                                     "Karanlıktan aydınlığa (ya da tersi) geçince göz gibi\n"
                                     "yavaşça uyum sağlar."));
        ImGui::Checkbox("##e3ae", &e3.autoExposure);
        if (e3.autoExposure) {
            Property(tr("En karanlıkta"), tr("Karanlık sahnede pozlamaya eklenebilecek en büyük değer\n"
                                      "(EV; 1 EV = iki kat parlaklık)."));
            if (EditorUI::SliderFloat("##e3aemax", &e3.exposureMax, -8.f, 8.f, tr("%.1f EV")))
                e3.exposureMin = std::min(e3.exposureMin, e3.exposureMax);
            Property(tr("En aydınlıkta"), tr("Aydınlık sahnede pozlamaya eklenebilecek en küçük değer\n"
                                      "(EV; eksi değer karartır)."));
            if (EditorUI::SliderFloat("##e3aemin", &e3.exposureMin, -8.f, 8.f, tr("%.1f EV")))
                e3.exposureMax = std::max(e3.exposureMax, e3.exposureMin);
            Property(tr("Pozlama telafisi"), tr("Otomatik pozlamanın sonucuna eklenir: artı daha aydınlık."));
            EditorUI::SliderFloat("##e3aec", &e3.exposureCompensation, -4.f, 4.f, tr("%.1f EV"));
            Property(tr("Uyum hızı"), tr("Büyüdükçe göz yeni parlaklığa daha çabuk uyum sağlar."));
            EditorUI::SliderFloat("##e3aes", &e3.adaptationSpeed, 0.1f, 10.f, "%.1f");
        }
        Property(tr("Bloom"), tr("Parlak yerlerden çevreye taşan ışık (merceğin ve gözün\n"
                          "saçtığı). Eşiksizdir: ışık ne kadar parlaksa halesi o kadar\n"
                          "güçlü; yayan malzemeler ve güneş belirgin parlar."));
        ImGui::Checkbox("##e3bloom", &e3.bloom);
        if (e3.bloom) {
            Property(tr("Bloom gücü"), tr("Bulanık ışığın görüntüye karışma oranı."));
            EditorUI::SliderFloat("##e3bli", &e3.bloomIntensity, 0.f, 0.3f, "%.3f");
            Property(tr("Yayılım"), tr("Büyüdükçe hale daha geniş ve yumuşak."));
            EditorUI::SliderFloat("##e3bls", &e3.bloomSpread, 0.f, 1.f, "%.2f");
        }
        static const int kSizes[] = { 1024, 2048, 4096 };
        static const char* const kSizeNames[] = { "1024", "2048", "4096" };
        int sizeIndex = 1;
        for (int i = 0; i < 3; ++i) if (e3.shadowSize == kSizes[i]) sizeIndex = i;
        Property(tr("Gölge kalitesi"), tr("Gölge haritasının boyu: büyüdükçe keskin ama daha yavaş."));
        if (const int k = EditorUI::Segmented("##e3shs", kSizeNames, 3, sizeIndex); k >= 0) e3.shadowSize = kSizes[k];
        Property(tr("Gölge uzaklığı"), tr("Kameradan bu uzaklığa kadar gölge çizilir (metre).\n"
                                   "Küçüldükçe gölgeler daha keskin."));
        ImGui::DragFloat("##e3shd", &e3.shadowDistance, 0.5f, 1.f, 2000.f, tr("%.0f m"));
        Property(tr("Gölge kayması"), tr("Yüzeyde çizgili gölge lekesi görünürse büyüt; gölge\n"
                                  "nesneden kopuyorsa küçült."));
        EditorUI::SliderFloat("##e3shb", &e3.shadowBias, 0.f, 8.f, "%.2f");
        Property(tr("Gölge kademeleri"), tr("Görüş uzaklığı dilimlere bölünür: yakındaki gölgeler\n"
                                     "haritanın kendi karosunda daha keskin. 1: tek harita."));
        EditorUI::SliderInt("##e3casc", &e3.shadowCascades, 1, 4);
        static const char* const kSoft[] = { "Keskin", "Yumuşak", "Çok yumuşak" };
        const int softIndex = e3.shadowFilter <= 3 ? 0 : e3.shadowFilter >= 7 ? 2 : 1;
        Property(tr("Gölge kenarı"), tr("Gölge kenarındaki geçiş: yumuşadıkça kenar daha doğal ve\n"
                                 "titremesiz, ince ayrıntı biraz azalır."));
        if (const int k = EditorUI::Segmented("##e3shf", kSoft, 3, softIndex); k >= 0) e3.shadowFilter = 3 + 2 * k;
        Property(tr("Işın izli güneş gölgeleri"), tr("Metal destekliyorsa ilk gölgeli yönlü ışığın görünürlüğünü üçgenlerle sınar.\n"
                                                  "TAA açıksa güneş diskinin boyutu gölge kenarlarını yumuşatır."));
        ImGui::Checkbox("##e3rtshadow", &e3.rayTracedShadows);
        static const int kLocalSizes[] = { 0, 1024, 2048, 4096 };
        static const char* const kLocalNames[] = { "Kapalı", "1024", "2048", "4096" };
        int localIndex = 2;
        for (int i = 0; i < 4; ++i) if (e3.localShadowSize == kLocalSizes[i]) localIndex = i;
        Property(tr("Nokta/spot gölgesi"), tr("Nokta ve spot ışık gölgelerinin atlası (16 karo: spot 1,\n"
                                       "nokta 6). Büyüdükçe keskin ama daha yavaş."));
        if (const int k = EditorUI::Segmented("##e3lsh", kLocalNames, 4, localIndex); k >= 0)
            e3.localShadowSize = kLocalSizes[k];
        Property(tr("Ortam gölgesi"), tr("Köşe, kıvrım ve temas noktalarında dolaylı (ortam) ışık\n"
                                  "azalır: nesneler zemine oturur, ayrıntı derinleşir.\n"
                                  "Doğrudan ışığı ve gölgeleri etkilemez."));
        ImGui::Checkbox("##e3ao", &e3.ambientOcclusion);
        if (e3.ambientOcclusion) {
            Property(tr("Gölge erimi"), tr("Ortam gölgesinin dünyadaki erimi (metre)."));
            EditorUI::SliderFloat("##e3aor", &e3.aoRadius, 0.1f, 4.f, tr("%.2f m"));
            Property(tr("Koyuluk"), tr("1: fiziksel. Büyüdükçe köşeler daha koyu."));
            EditorUI::SliderFloat("##e3aop", &e3.aoPower, 0.5f, 4.f, "%.2f");
        }
        Property(tr("Dolaylı ışık"), tr("Işık probları sahnedeki opak yüzeylerden seken ışığı örnekler.\n"
                                      "Sahne değiştiğinde arka planda yeniden hesaplanır."));
        ImGui::Checkbox("##e3gi", &e3.indirectLighting);
        if (e3.indirectLighting) {
            Property(tr("Prob merkezi"));
            ImGui::DragFloat3("##e3probeorigin", &e3.probeCenter.x, 0.1f, 0.f, 0.f, "%.2f");
            Property(tr("Prob aralığı"));
            ImGui::DragFloat("##e3probespace", &e3.probeSpacing, 0.05f, 0.1f, 100.f, tr("%.2f m"), ImGuiSliderFlags_AlwaysClamp);
            Property(tr("Yatay prob sayısı"), tr("X ve Z eksenlerindeki örnek sayısı. Y ekseninde yarısı kullanılır."));
            EditorUI::SliderInt("##e3probecount", &e3.probeResolution, 4, 24);
            Property(tr("Seken ışık gücü"));
            EditorUI::SliderFloat("##e3gipower", &e3.indirectIntensity, 0.f, 4.f, "%.2f");
        }
        Property(tr("Yansımalar"), tr("Parlak yüzeyler varsayılan olarak ekrandaki nesneleri yansıtır."));
        ImGui::Checkbox("##e3ssr", &e3.reflections);
        if (e3.reflections) {
            Property(tr("Işın izleme"), tr("Metal destekliyorsa ekran dışındaki opak nesneleri de yansıtır.\n"
                                          "Diğer aygıtlarda ekran yansımaları kullanılır."));
            ImGui::Checkbox("##e3rtr", &e3.rayTracedReflections);
            Property(tr("Yansıma uzaklığı"), tr("Yansıma ışınının en uzun yolu (metre). Sonuna doğru\n"
                                         "yansıma söner."));
            ImGui::DragFloat("##e3ssrd", &e3.reflectionDistance, 0.5f, 1.f, 1000.f, tr("%.0f m"));
            Property(tr("Yüzey kalınlığı"), tr("Işının arkasından geçtiği yüzeyin kalınlık payı (metre).\n"
                                         "Büyüdükçe ince nesnelerin yansıması kopmaz; çok\n"
                                         "büyükse cisimlerin arkası da yansıyabilir."));
            EditorUI::SliderFloat("##e3ssrt", &e3.reflectionThickness, 0.01f, 2.f, tr("%.2f m"));
            Property(tr("En pürüzlü yüzey"), tr("Bu pürüzlülüğe doğru ekran yansıması söner; daha\n"
                                          "pürüzlü yüzeylerde yalnız ortam yansıması kalır."));
            EditorUI::SliderFloat("##e3ssrr", &e3.reflectionRoughness, 0.f, 1.f, "%.2f");
        }
        static const char* const kAa[] = { "Kapalı", "FXAA", "TAA" };
        Property(tr("Kenar yumuşatma"), tr("Nesne kenarlarındaki merdiven görünümünü giderir.\n"
                                    "FXAA: tek karede kenar araması; ucuz, ince ayrıntıda titrer.\n"
                                    "TAA: kareler birikir; durağan görüntü çok örnekli kadar\n"
                                    "pürüzsüz, gürültü ve ince çizgiler de yatışır. Hareket\n"
                                    "eden nesneler hızlarıyla izlenir."));
        if (const int k = EditorUI::Segmented("##e3aa", kAa, 3, static_cast<int>(e3.antialias)); k >= 0)
            e3.antialias = static_cast<Antialias3D>(k);
        if (e3.antialias == Antialias3D::TAA) {
            Property(tr("3D çözünürlük"), tr("TAA, 3D dünyayı bu ölçekte çizer ve hareket verisiyle tam boyuta taşır.\n"
                                              "Arayüz tam çözünürlükte kalır. Düşük değerler ince ayrıntıları azaltabilir."));
            EditorUI::SliderInt("##e3taascale", &e3.temporalScale, 50, 100, "%d%%");
            Property(tr("TAA keskinliği"), tr("İnce ayrıntıların kontrastını artırır. Sıfırda devre dışıdır."));
            EditorUI::SliderFloat("##e3taasharp", &e3.temporalSharpness, 0.f, 1.f, "%.2f");
            bool adaptive = e3.temporalTargetFps > 0;
            Property(tr("Dinamik çözünürlük"), tr("GPU süresine göre 3D çözünürlüğü ayarlar. Hedef FPS garanti edilmez."));
            if (ImGui::Checkbox("##e3dynamic", &adaptive)) e3.temporalTargetFps = adaptive ? 60 : 0;
            if (adaptive) {
                Property(tr("Hedef FPS"));
                EditorUI::SliderInt("##e3fps", &e3.temporalTargetFps, 30, 240);
                Property(tr("En düşük ölçek"));
                int minimum = std::min(e3.temporalMinScale, e3.temporalScale);
                if (EditorUI::SliderInt("##e3minscale", &minimum, 50, e3.temporalScale, "%d%%"))
                    e3.temporalMinScale = minimum;
            }
        }
        Property(tr("2D katmanlar arasında"), tr("3D dünya bu numaralı 2D çizim katmanından ÖNCE çizilir.\n"
                                          "0: bütün 2D üstte (arayüz, HUD, 2D sprite'lar).\n"
                                          "16: 3D bütün 2D'nin üstünde. Arası: 2.5D katmanlama."));
        EditorUI::SliderInt("##e3layer", &e3.layer, 0, 16);
        EditorUI::EndProperties();
    }
    if (!editable) ImGui::EndDisabled();
    ImGui::Spacing();

    // İçerik özeti + kamera uyarısı
    const int count = static_cast<int>(reg.view<TagComponent>().size());
    ImGui::TextDisabled(tr("%d nesne"), count);
    if (!scene.hasCamera()) {
        ImGui::PushStyleColor(ImGuiCol_Text, pal.accent2);
        ImGui::TextWrapped(tr("Sahnede ana kamera yok: oynarken hiçbir şey görünmez."));
        ImGui::PopStyleColor();
        if (info && info->addCamera && editable &&
            ImGui::Button(tr("Kamera ekle"), ImVec2(-FLT_MIN, 0.f)))
            info->addCamera();
    }
    ImGui::Spacing();
    ImGui::TextDisabled(tr("Bir nesneyi düzenlemek için sahnede\nya da Hiyerarşi'de seç."));
}

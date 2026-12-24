#pragma once
#include <imgui.h>
#include "Editor/UI/EditorLang.h"
#include <cstring>

// ══════════════════════════════════════════════════════════════════════════════
//  EditorTheme — CrowEngine arayüz dili
//
//  Editörün kimliği CrowEngine'in karga işaretidir: mürekkep yüzeyler, kemik
//  rengi ışık (işaretin karosundaki #ece8de), bakır pası ikinci renk. Renkler
//  doğal pigmentlerden seçilir (doygun "ekran" renkleri yok); yüzeyler düzdür:
//  degrade, parıltı ve gölge kullanılmaz.
//
//  Şekil dili:
//    • Köşeler hafif kırık (kRadius = 3 px); hap ya da tam yuvarlak düğme yok.
//    • Paneller kartlar gibi yüzmez; ince bir derzle yan yana durur.
//    • Etkin olan her şey aynı işaretle gösterilir: 2 px'lik kemik "huzme"
//      (seçili sekmenin altı, seçili satırın solu, seçili aracın kenarı).
//    • Bölümler kutuyla değil, büyük harfli aralıklı başlık ve ince çizgiyle
//      ayrılır (harita lejantı gibi).
//
//  Katmanlar (koyudan açığa):
//    canvas — uygulamanın zemini: menü, durum çubuğu, paneller arası derz
//    bg0    — panel gövdesi
//    bg1    — kabarık yüzey: düğmeler, başlıklar
//    bg2    — üzerine gelinen yüzey
//    bg3    — basılı / aktif yüzey
//  accent  — temanın ışığı (seçim, etkin araç, odak): koyu temalarda kemik,
//            açık temada mürekkep
//  accent2 — ikinci renk (Oynat dışı canlı durumlar, grafikler)
//  scene   — sahne görünümünün düz zemini
//
//  Temalar tek bir ailedir, işaretin iki renginden türer:
//    Kemik   — mürekkep zemin, kemik ışık (varsayılan)
//    Kül     — aynı ışık, bir kat açık kül zemin: uzun oturumlarda daha yumuşak
//    Fildişi — işaretin karosu gibi: kemik zemin, mürekkep ışık (açık tema)
//    Özel    — kullanıcının renkleri (bir hazır temadan başlar)
// ══════════════════════════════════════════════════════════════════════════════
namespace EditorTheme {

// Şekil ölçüleri: elle çizilen bileşenler de bunları kullanır.
inline constexpr float kRadius   = 3.f;   // düğme, alan, çip, satır
inline constexpr float kRadiusLg = 4.f;   // açılır pencere, önizleme kartı
inline constexpr float kBeam     = 2.f;   // etkinlik işareti (huzme) kalınlığı

// Tercih dosyasına temanın ANAHTARI yazılır (key()); sıra serbestçe
// değişebilir. Galeri bu sırayı izler.
enum class Id { Kemik, Kul, Fildisi, Custom, COUNT };

inline constexpr Id kDefault = Id::Kemik;

inline const Id* galleryOrder(int& count) {
    static constexpr Id order[] = { Id::Kemik, Id::Kul, Id::Fildisi, Id::Custom };
    static_assert(sizeof(order) / sizeof(order[0]) == static_cast<std::size_t>(Id::COUNT));
    count = static_cast<int>(sizeof(order) / sizeof(order[0]));
    return order;
}

inline const char* name(Id t) {
    switch (t) {
        case Id::Kemik:   return tr("Kemik");
        case Id::Kul:     return tr("Kül");
        case Id::Fildisi: return tr("Fildişi");
        case Id::Custom:  return tr("Özel");
        default:          return "?";
    }
}

// Tercih dosyasındaki kalıcı ad (ASCII, değişmez).
inline const char* key(Id t) {
    switch (t) {
        case Id::Kemik:   return "kemik";
        case Id::Kul:     return "kul";
        case Id::Fildisi: return "fildisi";
        case Id::Custom:  return "custom";
        default:          return "kemik";
    }
}

// Anahtardan ya da görünen addan temayı bulur. 5.2 öncesi temaların adları
// ailenin en yakın üyesine düşer: açıklar Fildişi'ne, koyular Kemik'e.
inline Id fromKey(const char* k, Id fallback = kDefault) {
    if (!k || !k[0]) return fallback;
    for (int i = 0; i < static_cast<int>(Id::COUNT); ++i) {
        const Id id = static_cast<Id>(i);
        if (std::strcmp(k, key(id)) == 0 || std::strcmp(k, name(id)) == 0) return id;
    }
    static const char* const lightLegacy[] = { "gunduz", "light", "Gündüz", "Kireç" };
    for (const char* l : lightLegacy) if (std::strcmp(k, l) == 0) return Id::Fildisi;
    static const char* const darkLegacy[] = { "fener", "grafit", "midnight", "ocean", "forest",
                                              "neon", "sunset", "Fener", "Grafit", "Çivit",
                                              "Deniz Camı", "Yosun", "Mürdüm", "Kiremit" };
    for (const char* d : darkLegacy) if (std::strcmp(k, d) == 0) return Id::Kemik;
    return fallback;
}

// Eski tercih dosyalarında tema sıra numarasıyla yazılırdı:
// 0 Grafit, 1 Çivit, 2 Deniz Camı, 3 Yosun, 4 Mürdüm, 5 Kireç, 6 Kiremit,
// 7 Özel, 8 Fener, 9 Gündüz.
inline Id fromLegacyIndex(int index) {
    switch (index) {
        case 5: case 9: return Id::Fildisi;
        case 7:         return Id::Custom;
        default:        return Id::Kemik;
    }
}

inline ImVec4 rgba(int r, int g, int b, int a = 255) {
    return ImVec4(r / 255.f, g / 255.f, b / 255.f, a / 255.f);
}

struct Palette {
    ImVec4 canvas;
    ImVec4 bg0, bg1, bg2, bg3, border;
    // Türetilenler (palette() hesaplar; temalar elle vermez):
    ImVec4 well;   // metin/sayı alanlarının içe gömük zemini (panelden koyu)
    ImVec4 edge;   // kontrollerin görünür kenarı
    ImVec4 text, textDim;
    ImVec4 accent, accentHi, accentLo;
    ImVec4 accent2;
    bool   light = false;
    float  scene[3];       // sahne görünümünün düz zemini
};

// Özel temanın elle seçilen renkleri (C2.10c; Tema Renkleri penceresi düzenler,
// editör ayar klasöründeki custom_theme.json'da durur). Türetilen alanlar boş.
inline Palette g_customBase{};
inline bool    g_customBaseSet = false;   // false: özel tema henüz düzenlenmedi (varsayılan temadan başlar)

// Temanın elle verilen renkleri (türetme kurallarından önce). Her tema bir
// pigment ailesidir: zemin tonları da o aileye çalar, doygunluk düşük tutulur.
inline Palette basePalette(Id t) {
    if (t == Id::Custom) return g_customBaseSet ? g_customBase : basePalette(kDefault);
    Palette p{};
    auto scene = [&p](int r, int g, int b) {
        p.scene[0] = r / 255.f; p.scene[1] = g / 255.f; p.scene[2] = b / 255.f;
    };
    switch (t) {
        case Id::Kemik:      // mürekkep zemin + kemik ışık (işaretin iki rengi), bakır pası
            p.canvas = rgba(15, 15, 14);
            p.bg0 = rgba(22, 22, 21); p.bg1 = rgba(30, 30, 28); p.bg2 = rgba(40, 39, 37);
            p.bg3 = rgba(53, 52, 49); p.border = rgba(35, 35, 33);
            p.text = rgba(214, 212, 205); p.textDim = rgba(134, 132, 126);
            p.accent = rgba(236, 232, 222); p.accentHi = rgba(250, 248, 242); p.accentLo = rgba(196, 190, 176);
            p.accent2 = rgba(112, 164, 146);
            scene(19, 19, 18); break;
        case Id::Kul:        // kül zemin + kemik ışık: Kemik'in bir kat açık, daha yumuşak eşi
            p.canvas = rgba(31, 31, 30);
            p.bg0 = rgba(40, 40, 38); p.bg1 = rgba(49, 49, 47); p.bg2 = rgba(60, 59, 57);
            p.bg3 = rgba(74, 73, 70); p.border = rgba(54, 54, 51);
            p.text = rgba(208, 206, 199); p.textDim = rgba(142, 140, 134);
            p.accent = rgba(232, 228, 218); p.accentHi = rgba(248, 246, 240); p.accentLo = rgba(192, 186, 172);
            p.accent2 = rgba(120, 170, 152);
            scene(35, 35, 33); break;
        case Id::Fildisi:    // kemik zemin + mürekkep ışık: işaretin karosu, koyu bakır pası
            p.light = true;
            p.canvas = rgba(220, 215, 203);
            p.bg0 = rgba(236, 232, 222); p.bg1 = rgba(245, 242, 235); p.bg2 = rgba(226, 221, 210);
            p.bg3 = rgba(212, 206, 193); p.border = rgba(206, 200, 187);
            p.text = rgba(46, 45, 42); p.textDim = rgba(110, 107, 100);
            p.accent = rgba(17, 17, 19); p.accentHi = rgba(62, 61, 58); p.accentLo = rgba(6, 6, 7);
            p.accent2 = rgba(44, 110, 94);
            scene(212, 207, 196); break;
        default: break;
    }
    return p;
}

// Elle verilen renklerden türetilenleri hesaplar (bütün temalarda aynı kural).
inline Palette derive(Palette p) {
    // ── Derinlik kuralı (bütün temalarda aynı) ──────────────────────────
    //  tuval < metin alanı (gömük) < panel < düğme/başlık (kabarık) < açılır
    //  pencere. Kenar (edge) panelden belirgin açıktır: alanlar, düğmeler ve
    //  paneller zeminden ayrılır; soluk yazı da okunur kalır.
    auto blend = [](const ImVec4& a, const ImVec4& b, float t) {
        return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
    };
    p.well = p.light ? blend(p.bg1, rgba(255, 255, 255), 0.45f) : blend(p.canvas, p.bg0, 0.30f);
    p.edge = blend(p.bg0, p.text, p.light ? 0.24f : 0.17f);
    p.textDim = blend(p.textDim, p.text, 0.14f);
    if (!p.light) {   // kabarık yüzeyler panelden bir kat daha ayrışsın
        p.bg1 = blend(p.bg1, p.text, 0.035f);
        p.bg2 = blend(p.bg2, p.text, 0.05f);
    }
    return p;
}

inline Palette palette(Id t) { return derive(basePalette(t)); }

inline Id      g_currentId = kDefault;
inline Palette g_current   = palette(kDefault);
inline const Palette& pal()     { return g_current; }
inline Id             current() { return g_currentId; }
// ImGui'nin genel saydamlığı (BeginDisabled içinde DisabledAlpha) uygulanır:
// elle çizilen bileşenler de devre dışıyken soluklaşır.
inline ImU32 U32(const ImVec4& v) { return ImGui::GetColorU32(v); }
inline ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t, a.z+(b.z-a.z)*t, a.w+(b.w-a.w)*t);
}
inline ImVec4 alpha(ImVec4 c, float a) { c.w = a; return c; }
// Aksan dolgulu bir yüzeyin üstündeki metin/ikon rengi: parlak aksanda koyu,
// koyu aksanda beyaz.
inline ImVec4 onAccent(const ImVec4& accent) {
    const float lum = 0.299f * accent.x + 0.587f * accent.y + 0.114f * accent.z;
    return lum > 0.6f ? ImVec4(0.08f, 0.09f, 0.10f, 1.f) : ImVec4(1.f, 1.f, 1.f, 1.f);
}
inline ImVec4 onAccent() { return onAccent(g_current.accent); }

inline void Apply(Id t) {
    Palette p = palette(t);
    g_currentId = t; g_current = p;
    ImGuiStyle& s = ImGui::GetStyle();
    ImVec4* c = s.Colors;

    c[ImGuiCol_Text]         = p.text;
    c[ImGuiCol_TextDisabled] = p.textDim;
    // Panel gövdeleri "kart" rengindedir; uygulama zemini (canvas) kartların
    // arasındaki boşluklardan görünür.
    c[ImGuiCol_WindowBg]     = p.bg0;
    c[ImGuiCol_ChildBg]      = alpha(p.bg0, 0.f);
    // Listeler ve pencereler: koyu temalarda kart rengi (alanlar bg1 ile
    // üstünde seçilir), açık temada beyaz.
    // Açılır pencereler panelin bir kat üstündedir (kabarık zemin + kenar).
    c[ImGuiCol_PopupBg]      = p.light ? p.bg1 : mix(p.bg0, p.bg1, 0.6f);
    c[ImGuiCol_Border]       = p.light ? p.border : mix(p.border, p.edge, 0.5f);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);

    // Metin ve sayı alanları İÇE GÖMÜK: panelden koyu zemin + görünür kenar
    // (yazılacak bir yer olduğu ilk bakışta anlaşılır). Odakta aksana çalar.
    c[ImGuiCol_FrameBg]        = p.well;
    c[ImGuiCol_FrameBgHovered] = mix(p.well, p.bg1, 0.45f);
    c[ImGuiCol_FrameBgActive]  = mix(p.well, p.accent, p.light ? 0.06f : 0.10f);

    // Sekme şeridi panelden bir ton koyu; seçili sekme panelin rengindedir
    // (sekme panelin başlığı gibi okunur, paneller birbirinden ayrılır).
    c[ImGuiCol_TitleBg]          = mix(p.bg0, p.canvas, 0.45f);
    c[ImGuiCol_TitleBgActive]    = mix(p.bg0, p.canvas, 0.45f);
    c[ImGuiCol_TitleBgCollapsed] = p.canvas;
    c[ImGuiCol_MenuBarBg]        = p.canvas;

    c[ImGuiCol_ScrollbarBg]          = alpha(p.bg0, 0.f);
    c[ImGuiCol_ScrollbarGrab]        = p.bg2;
    c[ImGuiCol_ScrollbarGrabHovered] = p.bg3;
    c[ImGuiCol_ScrollbarGrabActive]  = p.accent;

    c[ImGuiCol_CheckMark]        = p.accent;
    c[ImGuiCol_CheckboxSelectedBg] = p.light ? p.bg1 : p.bg2;   // işaretli kutu: kabarık, vurgu renginde tik
    // ImGui 1.92'nin yeni renk anahtarları: atanmazsa varsayılan mavi kalır.
    c[ImGuiCol_InputTextCursor]  = p.text;
    c[ImGuiCol_TreeLines]        = p.border;
    c[ImGuiCol_TextLink]         = p.light ? p.accentLo : p.accent;
    c[ImGuiCol_DragDropTargetBg] = alpha(p.accent, 0.10f);
    c[ImGuiCol_UnsavedMarker]    = p.accent2;
    c[ImGuiCol_SliderGrab]       = p.accent;
    c[ImGuiCol_SliderGrabActive] = p.accentHi;

    // Düğmeler KABARIK: panelden açık + kenar; üstüne gelince aydınlanır,
    // basınca içe çöker (gömük alan rengine yaklaşır).
    // Açık temada alanlar beyazdır: düğmeler hafif gri, kabarık durur.
    c[ImGuiCol_Button]        = p.light ? mix(p.bg1, p.bg3, 0.45f) : p.bg1;
    c[ImGuiCol_ButtonHovered] = p.light ? mix(p.bg1, p.bg3, 0.75f) : p.bg2;
    c[ImGuiCol_ButtonActive]  = mix(p.bg1, p.well, 0.6f);

    // Seçim: temanın vurgusu, metni okunur bırakacak yumuşaklıkta.
    // Seçim: nötr bir yıkama; vurgu yalnız huzmede ve yazıda (yüzey boyanmaz).
    c[ImGuiCol_Header]        = alpha(p.text, p.light ? 0.10f : 0.09f);
    c[ImGuiCol_HeaderHovered] = alpha(p.text, p.light ? 0.06f : 0.05f);
    c[ImGuiCol_HeaderActive]  = alpha(p.text, p.light ? 0.14f : 0.13f);

    c[ImGuiCol_Separator]        = p.light ? p.border : mix(p.border, p.edge, 0.35f);
    c[ImGuiCol_SeparatorHovered] = p.accent;
    c[ImGuiCol_SeparatorActive]  = p.accentHi;
    c[ImGuiCol_ResizeGrip]        = alpha(p.accent, 0.f);
    c[ImGuiCol_ResizeGripHovered] = alpha(p.accent, 0.6f);
    c[ImGuiCol_ResizeGripActive]  = p.accent;

    c[ImGuiCol_Tab]          = alpha(p.bg0, 0.f);
    c[ImGuiCol_TabHovered]   = p.bg1;
#ifdef ImGuiCol_TabSelected
    c[ImGuiCol_TabSelected]         = p.bg0;
    c[ImGuiCol_TabDimmed]           = alpha(p.bg0, 0.f);
    c[ImGuiCol_TabDimmedSelected]   = p.bg0;
#else
    c[ImGuiCol_TabActive]           = p.bg0;
    c[ImGuiCol_TabUnfocused]        = alpha(p.bg0, 0.f);
    c[ImGuiCol_TabUnfocusedActive]  = p.bg0;
#endif
#if IMGUI_VERSION_NUM >= 19100
    c[ImGuiCol_TabSelectedOverline]       = p.accent;
    c[ImGuiCol_TabDimmedSelectedOverline] = alpha(p.accent, 0.35f);
#endif
    c[ImGuiCol_DockingPreview] = alpha(p.accent, 0.45f);
    c[ImGuiCol_DockingEmptyBg] = p.canvas;

    c[ImGuiCol_PlotLines]        = p.accent;
    c[ImGuiCol_PlotLinesHovered] = p.accent2;
    c[ImGuiCol_PlotHistogram]    = p.accent;
    c[ImGuiCol_TableHeaderBg]     = p.bg1;
    c[ImGuiCol_TableBorderStrong] = p.border;
    c[ImGuiCol_TableBorderLight]  = alpha(p.border, 0.6f);
    c[ImGuiCol_TableRowBg]        = alpha(p.bg0, 0.f);
    c[ImGuiCol_TableRowBgAlt]     = alpha(p.bg1, 0.35f);
    c[ImGuiCol_TextSelectedBg] = alpha(p.accent, 0.35f);
    c[ImGuiCol_NavHighlight]   = p.accent;
    c[ImGuiCol_ModalWindowDimBg] = p.light ? rgba(17, 17, 19, 90) : rgba(0, 0, 0, 150);

    // ── Geometri ve boşluk ───────────────────────────────────────────────
    //  Paneller yan yana, ince bir derzle ayrılır (kart gibi yüzmez); düz,
    //  kenarlıksız yüzeyler, hafif kırık köşeler. Alanlar zeminden tonla
    //  ayrılır (gömük), çizgiyle değil.
    s.WindowPadding     = ImVec2(12, 10);
    s.FramePadding      = ImVec2(8, 5);
    s.CellPadding       = ImVec2(8, 4);
    s.ItemSpacing       = ImVec2(8, 6);
    s.ItemInnerSpacing  = ImVec2(6, 5);
    s.TouchExtraPadding = ImVec2(0, 0);
    s.IndentSpacing     = 16.f;
    s.ScrollbarSize     = 7.f;
    s.GrabMinSize       = 10.f;

    s.WindowRounding    = 0.f;
    s.ChildRounding     = kRadius;
    s.FrameRounding     = kRadius;
    s.PopupRounding     = kRadiusLg;
    s.ScrollbarRounding = kRadius;
    s.GrabRounding      = 2.f;
    s.TabRounding       = 0.f;

    s.WindowBorderSize  = 0.f;   // paneller derzle ayrılır
    s.ChildBorderSize   = 0.f;
    s.PopupBorderSize   = 1.f;
    s.FrameBorderSize   = 0.f;   // alanlar tonla ayrılır
    s.TabBorderSize     = 0.f;
    s.TabBarBorderSize  = 0.f;
    s.SeparatorTextBorderSize = 1.f;
    s.DockingSeparatorSize    = 2.f;   // paneller arası derz

    s.WindowTitleAlign    = ImVec2(0.f, 0.5f);
    s.ButtonTextAlign     = ImVec2(0.5f, 0.5f);
    s.SelectableTextAlign = ImVec2(0.f, 0.5f);
    s.SeparatorTextAlign  = ImVec2(0.f, 0.5f);
    s.SeparatorTextPadding = ImVec2(12, 6);
    s.DisabledAlpha     = 0.42f;

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    s.HoverStationaryDelay = 0.30f;
    s.HoverDelayShort      = 0.15f;
    s.HoverDelayNormal     = 0.40f;
#if IMGUI_VERSION_NUM >= 19100
    s.TabBarOverlineSize = kBeam;
    // Kapatma çarpısı aktif sekmede görünür, diğerlerinde yalnız fare
    // üzerindeyken. Ana paneller zaten kapatılamaz.
    s.TabCloseButtonMinWidthSelected   = -1.f;
    s.TabCloseButtonMinWidthUnselected = 0.f;
#endif

    s.AntiAliasedLines       = true;
    s.AntiAliasedLinesUseTex = true;
    s.AntiAliasedFill        = true;
    s.CircleTessellationMaxError = 0.20f;
}

} // namespace EditorTheme

#pragma once
#include <imgui.h>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  EditorUI — Fonttan bağımsız VEKTÖR ikonlar + araç çubuğu düğmeleri
//
//  Profesyonel editörlerin "ikonlu araç çubuğu" hissi için: her ikon
//  ImDrawList primitifleriyle (üçgen/çember/yol) ANLIK çizilir — ikon fontu,
//  texture atlası ya da unicode glyph gereksinimi YOKTUR. Böylece ikonlar her
//  DPI'da keskin kalır ve tema aksan rengini otomatik alır.
//
//  ToolButton davranışı:
//    • pasif   → şeffaf zemin, ikon metin renginde
//    • hover   → yumuşak bg vurgusu (yuvarlatılmış)
//    • active  → AKSAN dolgusu + kontrast ikon (toggle'lar: seçili gizmo modu,
//                snap, grid...) — activeCol ile özel renk (örn. Stop = kırmızı)
//    • enabled=false → soluk ve tıklanamaz
//  Her düğme tooltip ister — sezgisellik pazarlık konusu değildir.
// ══════════════════════════════════════════════════════════════════════════════
namespace EditorUI {

enum class Icon {
    // Gizmo / seçim
    Cursor, Move, Rotate, Scale,
    // Görünüm / yardımcılar
    Magnet, Grid, Box, Camera, Monitor, Crosshair, Folder,
    // Oynatma
    Play, Pause, Stop, Step,
    // Düzen / dosya
    Undo, Redo, Save, Export, Copy, Trash,
    Back, Home, Refresh, Plus, Import, File, Code,
    // Etkinlik çubuğu (sol dikey gezinme)
    Scene, Terminal, Chart, Gear,
    // Bileşen türleri
    Text, Sound, Spark, Light, Polygon, Line, Shader, Capsule, Joint,
    // Arayüz (UI)
    UIButton, UIPanel, UISlider, UICheck, UILayout, UIImage, UIProgress,
    // Ayarlar
    Keyboard, Layers, Info, Chip, Gpu,
    // Görünürlük (C1.1)
    Eye, EyeOff,
    // Yerleşim: bölgeleri göster/gizle, çalışma alanları, odak kipi
    PanelLeft, PanelRight, PanelBottom, Film, Focus,
    // Panel başlıkları ve listeler
    Search, More, ChevronRight, ChevronDown, ListView, GridView, Warning, Error, Close,
    // Karo boyama araçları
    Brush, Eraser, LineTool, RectTool, Bucket,
    // 3D
    Cube,
};

// Araç çubuğu düğmesi. Dönen değer: bu frame tıklandı mı.
bool ToolButton(const char* id, Icon icon,
                bool active, bool enabled, const char* tooltip,
                ImVec2 size = ImVec2(34.f, 26.f),
                ImU32 activeColOverride = 0,
                const char* visibleLabel = nullptr);

// Dolgulu eylem düğmesi (Oynat, Durdur, Kaydet, Oluştur): zemin `fill`
// renginde, ikon ve yazı zemine göre koyu ya da beyaz. Dönen değer: tıklandı mı.
bool FilledButton(const char* id, Icon icon, const char* label, ImU32 fill,
                  ImVec2 size, const char* tooltip = nullptr, bool enabled = true);

// Sol dikey etkinlik çubuğunun kare düğmesi. Aktifken solunda aksan şeridi
// ve hafif zemin çıkar; ipucu sağda görünür. Dönen değer: tıklandı mı.
bool ActivityButton(const char* id, Icon icon, bool active, const char* tooltip,
                    float size = 44.f);

// Bir düğmenin hemen sağına yapışan "▾" oku: tıklanınca popupId açılır ve
// liste, anchorLeftX'ten (ana düğmenin sol kenarı) başlayarak okun altında
// konumlanır. Dönen değer: bu karede açıldı mı. Liste çağıranın
// ImGui::BeginPopup(popupId) … EndPopup() bloğunda çizilir.
bool DropdownArrow(const char* id, const char* popupId, float anchorLeftX,
                   ImVec2 size = ImVec2(16.f, 26.f), bool enabled = true,
                   const char* tooltip = nullptr);

// Aşağı bakan küçük ok (açılır liste işareti).
void DrawChevron(ImDrawList* dl, ImVec2 center, float half, ImU32 col);
// Özel çizilen alan/seçicinin kenarı (tema kuralı: edge, üstünde açık, odakta aksan).
void FrameEdge(ImDrawList* dl, ImVec2 mn, ImVec2 mx, bool hovered, bool active = false);

// İkonu verilen merkez/half-boyutla herhangi bir draw list'e çizer
// (durum çubuğu rozetleri, viewport overlay'i vb. yeniden kullanır).
//
// `col` OPAK olmalıdır. İkonlar yuvarlak uç ve köşe için çizgi + düğüm
// dairelerinin üst üste binmesiyle oluşur; yarı saydam bir renkte her örtüşme
// iki kez harmanlanır ve ikon lekeli görünür. Soluk bir ikon isteniyorsa
// alfayı düşürmek yerine rengi zemine doğru harmanlayın (bkz. ToolButton'un
// devre dışı durumu).
// Simge fontu (Lucide): verilirse DrawIcon simgeleri bu fonttan çizer.
void SetIconFont(ImFont* font);
void DrawIcon(ImDrawList* dl, Icon icon, ImVec2 center, float half,
              ImU32 col, float thickness = 1.8f);

// ── Kod fontları ────────────────────────────────────────────────────────────
//  Arayüz fontu oransaldır (Inter); kod için eşit genişlikli bir yüz gerekir,
//  yoksa girinti ve sütunlar hizalanmaz. Anahtar sözcükleri kalınlaştırmak için
//  ayrıca kalın yüz yüklenir. EditorApp yüklemeyi yapar, kod editörü buradan
//  okur. Yükleme başarısızsa nullptr döner ve çağıran arayüz fontuna düşer.
void    SetCodeFonts(ImFont* regular, ImFont* bold, float size);
ImFont* CodeFont();
ImFont* CodeFontBold();
float   CodeFontSize();

// Konsolun fontu kod editöründen BAĞIMSIZDIR: kullanıcı kod editöründe retro
// bir yüz seçse de günlük okunaklı, eşit genişlikli bir yüzle çizilir.
void    SetConsoleFont(ImFont* font);
ImFont* ConsoleFont();
// Arayüzün vurgu yüzü (Plex Sans Medium); yoksa arayüz fontu.
void    SetStrongFont(ImFont* font);
ImFont* StrongFont();
// Bölüm başlığı yazısı: Türkçe kurallarla BÜYÜK HARF, küçük punto, harf
// aralıklı (harita lejantı gibi). Çizilen genişliği döndürür; dl boşsa
// yalnız ölçer.
float Caption(ImDrawList* dl, ImVec2 pos, const char* text, ImU32 color, float size = 11.f);

// ── Kod fontu kataloğu ──────────────────────────────────────────────────────
//  Kullanıcı kod fontunu editörden seçer. Katalog iki kaynaktan doldurulur:
//    1. Sistemde kurulu yaygın kodlama fontları (yalnız gerçekten VAR olanlar),
//    2. Projenin Assets/fonts/ klasörüne atılan her .ttf/.otf.
//  İkinci madde "istediğim fontu nasıl eklerim" sorusunun cevabıdır: dosyayı
//  klasöre koymak yeterlidir, listede kendiliğinden çıkar.
struct CodeFontEntry {
    std::string name;         // listede görünen ad
    std::string regularPath;
    std::string boldPath;     // boş olabilir — o zaman kalın yüz yoktur
    unsigned    regularFace = 0;   // .ttc koleksiyonlarında yüz indeksi
    unsigned    boldFace = 0;
};

// Diski tarar; uygulama açılışında bir kez çağrılır.
void BuildCodeFontCatalog();
const std::vector<CodeFontEntry>& CodeFontCatalog();

// Editörün işareti: yuvarlak kare zemin üstünde dalda tünemiş karga
// (Editor/UI/CrowMark.h). Şekil her yerde aynıdır: CrowMark::rasterize ile
// fiziksel piksel boyunda bir kez dökülür, piksel ızgarasına oturtulup
// çizilir; aynı boyuttaki her çizim piksel piksel aynıdır ve uygulama simgesi
// (tools/make_icon.cpp) aynı kodla dökülür. Yalnız renkler çizene göre
// değişebilir; varsayılanı simgenin kemik zemini ve mürekkep kargasıdır.
inline constexpr ImU32 kBrandPaper = IM_COL32(236, 232, 222, 255);
inline constexpr ImU32 kBrandInk = IM_COL32(17, 17, 19, 255);
// Başlık çubuğu dışındaki bütün işaretlerin boyu (Proje Yöneticisi, Hakkında).
inline constexpr float kBrandMarkSize = 48.f;
void DrawBrandMark(ImDrawList* dl, ImVec2 min, float size, ImU32 paper = kBrandPaper, ImU32 ink = kBrandInk);
// İşaret dokularını bırakır (editör kapanırken, grafik cihazı kapanmadan).
void ReleaseBrandMarks();
// Parçalı seçim düğmesi (çalışma alanları): simge + isteğe bağlı yazı.
// Dönen değer: tıklanan parçanın indeksi ya da -1.
int IconSegmented(const char* id, const Icon* icons, const char* const* labels, int count,
                  int selected, float height, bool showLabels, const char* const* tooltips = nullptr);
// Boş panel durumu: ortada yuvarlak simge, başlık ve bir-iki açıklama satırı;
// panel açılınca hafifçe yukarı kayarak belirir. İmleci metnin altına
// bırakır (ardından bir düğme gelebilir).
void EmptyState(Icon icon, const char* title, const char* line, const char* line2 = nullptr);
// Araç şeridi: simgeli düğmeler tek bir hap içinde; seçili aracın zemini
// araçtan araca kayar (sahne araç rayı ve karo araçları aynı dili konuşur).
// Dönen değer: tıklanan aracın indeksi ya da -1.
int ToolStrip(const char* id, const Icon* icons, const char* const* tooltips, int count,
              int selected, float button = 30.f);
// Araç çubuğu grupları arasına ince dikey ayraç.
void VSep(float height = 18.f);

// Küçük renkli rozet (durum çubuğu: DÜZENLEME / OYNANIYOR / DURAKLATILDI).
// pulsing=true → rozet yumuşakça nefes alır (çalışan simülasyon göstergesi).
void Badge(const char* text, ImU32 bg, ImU32 fg, bool pulsing = false);

// ── Animasyonlu liste satırı ────────────────────────────────────────────────
//  ImGui::Selectable'ın yerine geçer. Farkı: üzerine gelme ve seçilme
//  YUMUŞAKÇA geçer, seçili satırın solunda büyüyen bir aksan çubuğu belirir.
//  Hiyerarşi, proje ağacı ve konsol gibi liste görünümleri bunu kullanır.
//
//      if (EditorUI::RowSelectable("##e0", "Player", isSelected)) select(e);
//
//  Dönen değer: bu kare tıklandı mı. `icon` verilirse metnin soluna çizilir.
// selectionBg=false: seçili satırın zeminini çağıran çizer (Hiyerarşi'nin
// satırdan satıra kayan seçim vurgusu); yazı yine seçili renginde olur.
bool RowSelectable(const char* id, const char* label, bool selected,
                   const Icon* icon = nullptr, ImU32 iconColor = 0,
                   float indent = 0.f, bool selectionBg = true);

// Sağa yaslı soluk yardımcı metin (tür etiketi, kısayol, sayaç).
// Satırın sağına soluk bilgi yazısı. minX verilirse yazı ondan önce başlayacaksa
// (dar panelde satırın kendi etiketine binecekse) çizilmez.
void RowTrailingText(const char* text, float minX = -1.f);

// ── Animasyonlu bölüm başlığı ───────────────────────────────────────────────
//  CollapsingHeader yerine: chevron yumuşakça döner, zemin hover'da belirir.
//  `open` çağıranın tuttuğu durumdur; fonksiyon onu günceller.
bool SectionHeader(const char* id, const char* label, bool* open);

// İnce ilerleme/doluluk çubuğu (yumuşak animasyonlu).
void SmoothBar(const char* id, float fraction, ImVec2 size, ImU32 color);

// ── Özellik ızgarası (Inspector) ────────────────────────────────────────────
//  Modern editörlerdeki gibi etiket SOLDA sabit bir sütunda, alan SAĞDA:
//
//      if (EditorUI::BeginProperties("##tr")) {
//          EditorUI::Property("Konum");  EditorUI::DragVec2("##pos", &p.x);
//          EditorUI::Property("Açı");    ImGui::DragFloat("##rot", &r);
//          EditorUI::EndProperties();
//      }
//
//  Property() yeni bir satır açar, etiketi yazar ve bir sonraki widget'ın alanın
//  tamamını kaplamasını sağlar.
bool BeginProperties(const char* id);
void Property(const char* label, const char* tooltip = nullptr);
void EndProperties();

// İki eksenli sayı alanı: eksen harfi alanın içinde ("X  12.0", "Y  40.0").
bool DragVec2(const char* id, float* v, float speed = 1.f,
              float vMin = 0.f, float vMax = 0.f, const char* fmt = "%.1f");
// Üç eksenli (X Y Z) sayı alanı: 3D konum, açı, ölçek.
bool DragVec3(const char* id, float* v, float speed = 0.05f,
              float vMin = 0.f, float vMax = 0.f, const char* fmt = "%.2f");

// Bileşen kartı başlığı: ikon + ad (+ sağda çöp kutusu). Kart açık/kapalı
// durumunu kendisi saklar. Dönen değer: kart açık mı. removeRequested !=
// nullptr ise çöp kutusu çizilir ve tıklanınca true yazılır.
bool ComponentHeader(const char* id, Icon icon, const char* title,
                     bool* removeRequested = nullptr);

// Renk alanı: alanın tamamını kaplayan renk çubuğu (saydamlık damalı zeminde
// görünür) ve üstünde onaltılık değer; tıklayınca renk seçici açılır.
// Dönen değer: renk değişti mi. col = RGBA (0..1).
bool ColorField(const char* id, float* col, float width = 0.f);   // width 0 → kalan genişlik

// Aç/kapa düğmesi: açıkken aksan tonunda dolar (Aynala: Yatay / Dikey gibi).
// width <= 0 → kalan genişlik. Dönen değer: değişti mi.
bool ToggleChip(const char* label, bool* value, float width = 0.f);

// Aç/kapa anahtarı: topuz kayarak yer değiştirir, açıkken aksan renginde.
// Dönen değer: değişti mi.
bool Switch(const char* id, bool* value, const char* tooltip = nullptr);

// Açılır liste: ImGui::BeginCombo gibi kullanılır (EndCombo ile kapanır) ama
// sağda editörün geri kalanıyla aynı ince ok çizilir; önizleme yazısı oka
// taşmaz. Dönen değer: liste açık mı.
bool BeginCombo(const char* id, const char* preview);

// Kategori alt menüsü: soldaki simge + ad + ›; üzerine gelince sağında kendi
// penceresini açar (ImGui::BeginMenu gibi; açıksa ImGui::EndMenu ile kapanır).
bool BeginIconMenu(const char* label, Icon icon, bool enabled = true);
// Menünün üstündeki arama kutusu: menü açılınca boşalır ve odaklanır.
// Dönen değer: arama metni var mı (sonuçlar düz liste olarak gösterilsin).
bool MenuSearchBox(const char* id, char* buffer, std::size_t size, const char* hint, float width);

// Parçalı seçim (ör. Platform · Ay · Yok): alan genişliği yazı uzunluklarıyla
// orantılı paylaşılır, böylece hiçbir yazı kırpılmaz; seçili parça vurgulanır.
// selected < 0 → hiçbiri. Dönen değer: tıklanan parçanın indeksi ya da -1.
int Segmented(const char* id, const char* const* labels, int count, int selected);

// Kaydırıcı: tutamaç yerine alan değerle orantılı dolar, değer ortada okunur
// (tutamaç değerin üstüne binmez). ImGui::SliderFloat/SliderInt yerine.
// flags: ImGuiSliderFlags (ör. Logarithmic — dolgu da logaritmik ölçeklenir).
bool SliderFloat(const char* id, float* v, float vMin, float vMax, const char* fmt = "%.2f", int flags = 0);
bool SliderInt(const char* id, int* v, int vMin, int vMax, const char* fmt = "%d");

// ── Panel ve panel başlığı ──────────────────────────────────────────────────
//  Her panelin üstünde içerikle kaymayan tek bir başlık satırı vardır
//  (ImGui'nin pencere menü çubuğu alanı): solda bölgenin panelleri (sekmeler,
//  etkin olanın altında kayan vurgu çizgisi), sağda yalnız o panelin birkaç
//  eylemi. Eylemler her panelde aynı dili konuşur:
//      ara (büyüteç → başlıkta açılan alan) · + (oluştur) · ⋯ (diğer her şey)
//  Panel içeriği kendi araç çubuğunu çizmez; bir şeye nereden ulaşılacağı
//  her panelde aynıdır.
class HeaderActions;
using HeaderActionsFn = std::function<void(HeaderActions&)>;

// Panel penceresi (ImGui::Begin gibi; End çağıran tarafta). actions verilirse
// başlığın sağına çizilir. Paneller sekmeye sağ tıklayınca ya da Görünüm
// menüsünden kapanır (ana paneller kapanmaz).
bool BeginPanel(const char* name, bool* open = nullptr, ImGuiWindowFlags flags = 0,
                const HeaderActionsFn& actions = {});
// Bu karede öne gelen panellerin içeriği zeminden belirerek gelir: panel
// çizimleri bittikten sonra bir kez çağrılır.
void FlushPanelFades();
// Başlığın sol tarafını (sekmeler) editör çizer; kancayı EditorApp kurar.
using PanelHeaderFn = std::function<void(const char* window, const HeaderActions& actions)>;
void SetPanelHeader(PanelHeaderFn fn);
inline constexpr float kPanelHeaderPadY = 8.f;

// Başlığın sağındaki eylemler sağdan sola dizilir; left() sekmelerin
// bitebileceği yerdir. Panelin başlık alanında (BeginPanel içinde) çalışır.
class HeaderActions {
public:
    HeaderActions();
    // Zeminsiz simge düğmesi: üzerine gelince yumuşak zemin, etkinken vurgu rengi.
    bool icon(const char* id, Icon icon, const char* tooltip, bool active = false);
    // Sayaçlı süzgeç: renkli nokta + sayı; kapalıyken soluk.
    bool counter(const char* id, int count, ImU32 color, bool on, const char* tooltip);
    // Büyüteç: tıklayınca (ya da panel odaktayken Ctrl/⌘+F) başlıkta sola doğru
    // açılan arama alanı; Esc temizler ve kapatır. Dönen değer: metin değişti mi.
    bool search(const char* id, char* buffer, std::size_t size, const char* hint);
    // Simgeye tıklayınca altında, sağa yaslı açılan liste (kayarak belirir).
    // true dönerse içerik çizilir ve endMenu() çağrılır. text verilirse simge
    // yerine yazılı bir çip çizilir (ör. yakınlaştırma "%100 ▾").
    bool menu(const char* id, Icon icon, const char* tooltip, const char* text = nullptr);
    void endMenu();
    // Başlıkta sabit metin (ör. seçili nesnenin türü); sağdan sola dizilir.
    void label(const char* text, ImU32 color = 0);
    float left() const { return m_x; }
    ImVec2 min() const { return m_min; }
    ImVec2 max() const { return m_max; }
    // Son düğmenin sağ alt köşesi: açılan liste oraya yerleşir.
    ImVec2 lastAnchor() const { return m_anchor; }
private:
    ImVec2 m_min, m_max, m_anchor;
    float  m_x = 0.f;
};

// ── Proje dosyası seçici ─────────────────────────────────────────────────────
//  Yol yazmak yerine: alan dosyanın küçük önizlemesini ve adını gösterir,
//  tıklayınca projedeki uygun dosyalar aranabilir bir listede açılır.
//  Proje panelinden sürükle-bırak da kabul eder. Yollar proje köküne
//  (çalışma dizini) görelidir. Dönen değer: yol değişti mi.
// Theme: *.theme.json (arayüz teması); Model: glTF/GLB/OBJ (3D).
enum class AssetKind { Image, Audio, Font, Shader, Theme, Model };
bool AssetField(const char* id, std::string& path, AssetKind kind,
                const char* emptyLabel = "Yok");

// Yazı tipi önizlemesi (C0-13): AssetField yazı tipi seçerken dosyayı kendi
// biçimiyle gösterir. Atlasa kare ortasında yazı tipi eklenemez: ilk
// soruşta istek bırakılır (nullptr), editör kare başında yükleyip verir.
ImFont* PreviewFont(const std::string& path);
std::vector<std::string> TakePendingPreviewFonts();
void SetPreviewFont(const std::string& path, ImFont* font);   // yüklenemediyse nullptr

// Projedeki bu türden dosyalar (köke göreli, alfabetik). Liste birkaç
// saniyelik önbellektir; yeni dosyalar kendiliğinden görünür.
const std::vector<std::string>& ProjectFiles(AssetKind kind);

// ── Ses önizlemesi ───────────────────────────────────────────────────────────
//  Proje paneli ve Inspector oyunu başlatmadan sesi dinletir. Aynı anda tek
//  önizleme çalar; yenisi eskisini keser.
void PlayAudioPreview(const std::string& path, float volume = 1.f);
void StopAudioPreview();
// path boşsa herhangi bir önizleme çalıyor mu.
bool IsAudioPreviewPlaying(const std::string& path = {});

// Dosyayı işletim sisteminin dosya yöneticisinde seçili gösterir.
bool RevealInFileManager(const std::string& path);
// Menü metni için: "Finder'da göster", "Gezgin'de göster"...
const char* RevealLabel();


} // namespace EditorUI

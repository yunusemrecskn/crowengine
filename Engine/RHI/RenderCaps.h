#pragma once
#include "RHI/RHITypes.h"
#include <cstdint>
#include <string>
#include <vector>

class GraphicsDevice;

// ══════════════════════════════════════════════════════════════════════════════
//  RenderCaps — platformlar, oradaki grafik API'leri ve API'lerin özellikleri
//
//  Tek kaynak: editörün Çizim sayfası, dışa aktarma, "Otomatik" seçimi ve
//  testler buradan okur. İki tür bilgi vardır:
//
//    • Statik tablo (platformBackends, featureSupport): bir platformun resmî
//      paketinde hangi API'lerin bulunduğu ve motorun her API'de hangi çizim
//      yollarını uyguladığı. Başka platformu (Mac'te çalışırken Windows'u)
//      göstermek için gerekir; cihaz açılmadan bilinir.
//    • Canlı durum (liveFeature): ÇALIŞAN cihazın gerçekten açtığı yol.
//      Cihaz desteklemiyorsa ya da tanı değişkeniyle kapatıldıysa statik
//      tablodan farklı olabilir; arayüz bu bilgisayar için onu gösterir.
//
//  Testler: tests/test_scene_correctness.cpp tabloyu ve platform sırasını,
//  tests/render_correctness.cpp (renderCapsChecks) tablonun çalışan cihazla
//  çelişmediğini denetler: arayüzde yazan, motorun yaptığıdır.
// ══════════════════════════════════════════════════════════════════════════════

// Motorun desteklediği platformlar (editör ve oyun): yalnız macOS ve Windows.
enum class RenderPlatform : std::uint8_t { MacOS, Windows };

namespace RHI {

// Bu derlemenin platformu.
RenderPlatform hostPlatform();
// Ayar dosyalarındaki ad: "macos" | "windows".
const char* platformKey(RenderPlatform platform);
// Arayüzdeki ad: "macOS" | "Windows".
const char* platformName(RenderPlatform platform);
bool parsePlatform(const std::string& text, RenderPlatform& out);

// Platformun resmî paketindeki API'ler, "Otomatik"in deneme sırasıyla:
//   macOS   Metal → OpenGL → Vulkan (MoltenVK; yalnız Vulkan'lı derlemelerde)
//   Windows Vulkan → OpenGL
// İlki o platformun en hızlısıdır; açılamazsa sıradaki denenir.
const std::vector<RenderBackend>& platformBackends(RenderPlatform platform);
bool platformSupports(RenderPlatform platform, RenderBackend backend);
RenderBackend platformDefault(RenderPlatform platform);

// Seçim değeri ("auto" | "metal" | "opengl" | "vulkan") bu platformda geçerli
// mi? Geçersiz değer (Windows'ta "metal", bilinmeyen ad) "auto" sayılır.
bool validRendererChoice(RenderPlatform platform, const std::string& choice);
std::string normalizedRendererChoice(RenderPlatform platform, const std::string& choice);

// Arayüzde gösterilen API sürümü ("4.1 Core", "1.3", ...); platforma göre değişir.
const char* backendVersion(RenderPlatform platform, RenderBackend backend);

// ── Özellikler ─────────────────────────────────────────────────────────────
// Yalnız API'ler arasında FARK eden çizim yolları tabloya girer. Hepsinde
// olanlar (kalıcı sprite paketleri, HDR efektler, gölgeli ışık, özel
// shader'lar, asenkron okuma, GPU zaman ölçümü) ayrıca tek satırda yazılır.
enum class RenderFeature : std::uint8_t {
    TexturesPerDraw,   // tek çizimde bağlanabilen doku sayısı
    DirectSprites,     // GPU sırası: kalıcı GPU akışı + indeksli sıra (RHI/SpriteOrder.h)
    TiledLights,       // 8+ ışıkta bölgesel (16×16 hücre) ışık listesi
    GpuCulling,        // compute ile sırası korunan görünürlük sıkıştırma (isteğe bağlı yol)
    FrameQueue,        // GPU'nun önden çalıştığı kare sayısı
    PipelineCache,     // derlenmiş shader/pipeline disk önbelleği
    COUNT
};

enum class FeatureLevel : std::uint8_t {
    None,       // bu API'de yok
    Yes,        // varsayılan olarak açık
    Optional,   // var, ama ölçümle kazanç kanıtlanmadığı için isteğe bağlı
    Driver,     // motor değil sürücü yönetir
};

struct FeatureCell {
    FeatureLevel level = FeatureLevel::None;
    int value = 0;          // sayı taşıyan özelliklerde (doku sayısı, kare sayısı); yoksa 0
};

FeatureCell featureSupport(RenderFeature feature, RenderBackend backend);
// Kararlı ad (testler ve kayıtlar için): "textures_per_draw", ...
const char* featureKey(RenderFeature feature);

// Çalışan cihazda gerçekten etkin olan durum. Statik tablodan yalnız
// cihazın gücü yetmediğinde ya da tanı değişkeniyle kapatıldığında aşağı düşer.
FeatureCell liveFeature(RenderFeature feature, const GraphicsDevice& device);

// Çalışan cihazın kısa durum satırları (arayüzün "Bu bilgisayar" kartı).
struct DeviceSummary {
    RenderBackend backend = RenderBackend::OpenGL;
    std::string device;          // GPU adı
    std::string presentation;    // sunum kipi (display-synchronized, mailbox, ...)
    std::uint32_t maxTexture = 0;
    unsigned framesInFlight = 0; // 0: sürücü yönetir
    bool gpuTimestamps = false;
    bool asyncReadback = false;
};
DeviceSummary summarizeDevice(const GraphicsDevice& device);

}  // namespace RHI

#pragma once
#include "RHI/RHI3D.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>

class Scene;
struct Camera3DComponent;
struct Sprite3DComponent;
struct SpriteComponent;

// ══════════════════════════════════════════════════════════════════════════════
//  Renderer3D — sahnenin 3D dünyasının bir karelik çizimi
//
//  Mesh çiziciler, 3D sprite'lar ve 3D ışıklar toplanır; görüş alanının
//  dışındakiler elenir; ilk gölgeli yönlü ışık için gölge haritası, gölgeli
//  nokta/spot ışıklar için ortak bir gölge atlası (16 karo) çizilir;
//  dünya kendi (renk + derinlik) hedefine çizilip o an bağlı hedefe aktarılır:
//  düz kopya (3D en altta) ya da saydam bindirme (2D katmanların üstünde,
//  üst katman sahnesi). SceneRenderer, 2D katmanlarını bunun üstüne çizer.
//
//  Kare: güneşin kademeli gölgesi (CSM, 2 × 2 karo) ve nokta/spot gölge
//  atlası → derinlik ön geçişi (TAA'da hızla) + ekran uzayı ortam gölgesi
//  (GTAO) → ana geçiş → TAA (zamansal birikim) → HDR ton eşleme → kenar
//  yumuşatmalı (FXAA) ya da düz aktarma. Ekran geçişleri desteklenmezse
//  ortam gölgesiz çizilip düz kopyalanır.
//
//  Ana geçişin sırası: gökyüzü → opak (mesh'e göre gruplu) → kesik → çizgiler
//  → saydam (arkadan öne) → üst çizgiler (editör gizmoları).
// ══════════════════════════════════════════════════════════════════════════════
namespace Renderer3D {

struct View {
    glm::mat4 view{ 1.f };
    glm::mat4 projection{ 1.f };
    glm::vec3 position{ 0.f };
    float     nearPlane = 0.1f;
    float     farPlane = 500.f;
    bool      orthographic = false;
    float     fovY = 1.0472f;      // radyan (perspektif)
    float     orthoHeight = 10.f;  // ortografik görünen yükseklik
    glm::mat4 viewProj() const { return projection * view; }
};

// Kamera nesnesinin dünya matrisinden (ölçek yok sayılır) görüntü.
View makeView(const glm::mat4& cameraWorld, const Camera3DComponent& camera, float aspect);
// Sahnenin birincil 3D kamerası (sarsıntı dahil). Kamera yoksa false.
bool cameraView(Scene& scene, float aspect, View& out);

// Nesnenin 3D dünya matrisi: ebeveyn zinciri boyunca tam 4×4 çarpım.
glm::mat4 worldMatrix(const entt::registry& reg, entt::entity e);

// Sahnede çizilecek 3D içerik var mı (mesh çizici, 3D sprite ya da 3D parçacık).
bool hasContent(Scene& scene);
// 3D sprite'ın birim dörtgeninden dünyaya matrisi (billboard, piksel boyu,
// kayma). Editörün ışınla seçimi de bunu kullanır.
glm::mat4 spriteMatrix(const View& view, const glm::mat4& world, const Sprite3DComponent& s3,
                       const SpriteComponent& sprite);

struct Options {
    const View* view = nullptr;        // nullptr: sahnenin 3D kamerası (yoksa çizilmez)
    bool  transparent = false;         // saydam arka plan + bindirme (2D'nin üstüne)
    bool  drawSky = true;              // kapalıysa gökyüzü yerine arka plan rengi
    float time = 0.f;                  // shader zamanı (cameraPos.w)
    // Ek çizgiler (editör ızgarası, gizmo, seçim kutusu).
    const LineVertex3D* lines = nullptr;         // derinlik testli
    std::size_t         lineCount = 0;
    const LineVertex3D* overlayLines = nullptr;  // her zaman üstte
    std::size_t         overlayLineCount = 0;
    int* culledOut = nullptr;          // elenen nesne sayısı eklenir
    bool cpuSkinning = false;          // GPU giydirme yerine işlemcide bük (karşılaştırma, test)
    bool waitForProbes = false;        // tek kare dışa aktarma ve belirlenimci testler
    // Göz uyumunun (otomatik pozlama) bu karedeki süresi, saniye. < 0: bu
    // görüşün bir önceki çiziminden beri geçen gerçek süre (en çok 0.5).
    float exposureDeltaTime = -1.f;
    // Göz uyumu ve TAA geçmişi görüş başınadır: aynı sahnenin aynı anahtarla
    // çizilen kareleri birbirinin devamıdır (göz uyumu hedefin boyu değişse
    // de sürer; TAA geçmişi yeni boyda yeniden başlar). 0: oyunun görüşü
    // (birincil kamera; kamera değişince de sürer). Aynı sahneyi başka bir
    // gözle çizen (editör kamerası, ikinci oyuncu) kendi anahtarını verir:
    // aynı boydaki iki görüş birbirinin pozlamasını ya da geçmişini çekmez.
    std::uint32_t exposureView = 0;
};

// 3D dünyayı çizer ve o an bağlı hedefe aktarır (bağlı hedef değişmez).
// false: 3D desteklenmiyor, kamera yok ya da hedef kurulamadı.
bool render(Scene& scene, const Options& options);

struct Stats {
    std::uint64_t frameNumber = 0;   // Aynı cihazda 2D'ye dönünce eski 3D verisini gösterme.
    int renderWidth = 0, renderHeight = 0;   // iç 3D çözünürlüğü
    int outputWidth = 0, outputHeight = 0;   // çıktı ve varsa TAA geçmişi
    int renderScale = 100;
    bool temporalUpscale = false;
    int draws = 0;          // ana geçişteki mesh/sprite çizimleri
    int culled = 0;
    int shadowDraws = 0;    // bu karede gölge atlaslarına gerçekten çizilen nesneler
    int cachedShadowDraws = 0;   // değişmeyen atlaslardan yeniden kullanılanlar
    bool sunShadowCached = false;
    bool localShadowsCached = false;
    int lights = 0;
    int skinned = 0;        // bu karede işlemcide bükülüp akıtılan modeller
    int gpuSkinned = 0;     // GPU'da giydirilen mesh'ler (eklem blokları)
    int localShadows = 0;   // atlasta gölgesi çizilen nokta/spot ışıklar
    int particles = 0;      // çizilen 3D parçacıklar
    int cascades = 0;       // güneş gölgesinin çizilen kademeleri
    int depthDraws = 0;     // derinlik ön geçişindeki çizimler
    // Bütün mesh geçişlerindeki (gölge, ön geçiş, ana) gerçek çizim çağrıları:
    // kopyalı çizim aynı mesh'in birçok nesnesini tek çağrıda çizer.
    int drawCalls = 0;
    bool occlusion = false;   // ortam gölgesi (GTAO) uygulandı
    int  lightProbes = 0;     // bu karede örneklenen atlasın prob sayısı
    bool probesUpdating = false;
    bool probesUploaded = false;
    float probeBakeMs = 0.f; // son tamamlanan ışık hesabı, normalde arka planda
    bool antialiased = false; // kenar yumuşatmayla aktarıldı (FXAA)
    // HDR hattı: sahne doğrusal HDR hedefe çizildi, ton eşleme Resolve
    // geçişinde (bloom ya da otomatik pozlama açık).
    bool hdr = false;
    int  bloomLevels = 0;       // bloom'un bulanıklık düzeyleri (0: bloom yok)
    bool autoExposure = false;  // göz uyumu bu karede güncellendi
    // Kümelenmiş bloğa yazılan (görüntüdeki) nokta/spot ışıklar; lights
    // görüş piramidindeki bütün ışıkları (yönlüler dahil) sayar.
    int  clusteredLights = 0;
    bool volumetric = false;    // hacimsel güneş ışığı sahneye eklendi
    // TAA: geçmiş bu kareye taşınıp karıştırıldı (ilk karede de: geçmişsiz).
    bool temporal = false;
    int  moving = 0;            // hız geçişinde önceki kareden farklı konumda çizilenler
    // Ekran uzayı yansımaları ana geçişte izlendi (görüşün önceki karesinin
    // rengiyle; görüşün ilk karesinde ve kamera kesmesinden sonra kaynak yok).
    bool reflections = false;
    bool rayTracedReflections = false;
    bool rayTracedShadows = false;
    RayTracingStats3D rayTracing;
};
const Stats& lastStats();

// Kopyalı çizim (instancing): aynı mesh, doku ve durumdaki opak nesneler
// (gölge ve derinlik geçişlerinde yalnız aynı mesh) tek çağrıda, en çok
// RHI::kMaxInstances3D kopya. Varsayılan açık; CROWENGINE_INSTANCING=0 ya da
// setInstancing(false) aynı sırayla tek tek çizer (görüntü birebir aynıdır).
void setInstancing(bool enabled);
bool instancing();

// Değişmeyen güneş ve yerel ışık atlaslarını korur. Kapatmak veya yeniden
// açmak eski içerikleri geçersiz kılar (görüntü karşılaştırması için).
void setShadowCache(bool enabled);
bool shadowCache();

// Kümelenmiş aydınlatma: yönlü ışıklar her pikselde (en çok RHI::kMaxLights3D),
// görüş piramidindeki nokta/spot ışıklar kümelenmiş blokta (en çok
// RHI::kMaxClusteredLights3D; kameraya yakın olan önce). Piksel yalnız kendi
// ekran karosuna ve derinlik kovasına düşen ışıkları değerlendirir.
// setClusteredLights(false) her ışığı her karoya ve kovaya koyar (aynı sıra:
// görüntü birebir aynıdır; test ve karşılaştırma için).
void setClusteredLights(bool enabled);
bool clusteredLights();

// TAA geçmişini ve ekran uzayı yansımalarının kaynağını (önceki kare) bütün
// görüşlerde sıfırlar: sonraki kare geçmişsiz (yansımasız) başlar, titreme
// dizisi baştan. Kamera kesmesinde (ışınlanma, sahne geçişi) eski görüntünün
// kısa süre sızmaması için; karşılaştırmalar için belirlenimci.
void resetTemporal();

// GPU kaynaklarını bırakır (Renderer2D::shutdown çağırır).
void shutdown();

}  // namespace Renderer3D

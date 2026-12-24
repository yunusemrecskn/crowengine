#pragma once
#include "RHI/RHITypes.h"
#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>

// ══════════════════════════════════════════════════════════════════════════════
//  RHI 3D — derinlik tamponlu üç boyutlu çizim (üç arka uçta aynı sözleşme)
//
//  3D dünya kendi hedefine çizilir: renk + derinlik eki olan bir render hedefi
//  (createDepthRenderTarget). Bir kare:
//
//      bindRenderTarget(golge); clear(...)     // isteğe bağlı: gölge haritası
//      begin3D(isikKaresi, 0); drawMesh3D(...)... end3D();
//      bindRenderTarget(atlas); clear(...)     // isteğe bağlı: nokta/spot gölge atlası
//      setViewport(karo); begin3D(yuzKaresi, 0); drawMesh3D(...)... end3D();   // karo başına
//      bindRenderTarget(onDerinlik); clear(...)  // isteğe bağlı: derinlik ön geçişi
//      begin3D(kare, 0); drawMesh3D(opaklar)... end3D();   // (createDepthTarget)
//      bindRenderTarget(ao); drawScreenPass3D(Occlusion / OcclusionBlur)
//      bindRenderTarget(hedef3D); clear(r,g,b,a) // renk + derinlik (1) temizlenir
//      begin3DPass(kare, {golge, atlas, panorama, ao})   // kamera, ışıklar, gölgeler, gök
//        drawSky3D / drawMesh3D / drawLines3D
//      end3D()
//
//  Hedefin rengi sonra drawFullscreen(Copy) ya da drawScreenPass3D(Antialias)
//  ile asıl hedefe aktarılır; 2D katmanı ve arayüz onun üstüne çizilir.
//
//  Kurallar (motor tarafı; arka uç kendi kuralına shader'da çevirir):
//    • Matrisler GL kuralındadır: sağ el, +Y yukarı, kırpma z ∈ [-w, w].
//    • Ön yüz köşe sırası saat yönünün tersidir (CCW).
//    • Renk girişleri doğrusaldır (Frame3D/Object3D); çıkış sRGB'dir.
//    • Gölge hedefinde (createShadowTarget) drawMesh3D yalnız derinlik yazar.
//    • Görüntü alanı (setViewport) 3D çizimlerde de geçerlidir; y'si hedefin
//      satır düzenindedir (satır 0 = kırpma y'si -1). Gölge atlasının karoları
//      böyle çizilir; dokuda v = satır / yükseklik.
// ══════════════════════════════════════════════════════════════════════════════

// GPU'da kalan köşe/indeks tamponu (bir mesh). 0 = yok.
using MeshHandle = unsigned int;
inline constexpr MeshHandle kInvalidMesh = 0;

struct Vertex3D {
    glm::vec3     position{ 0.f };        //  0
    glm::vec3     normal{ 0.f, 1.f, 0.f };//  12
    glm::vec2     uv{ 0.f };              //  24
    glm::vec4     tangent{ 1.f, 0.f, 0.f, 1.f };   // 32  xyz, w = bitanjant işareti
    std::uint32_t color = 0xffffffffu;    //  48  RGBA8 (doğrusal)
    std::uint32_t joints = 0;             //  52  4 × u8 kemik indeksi (iskelet)
    glm::vec4     weights{ 0.f };         //  56  kemik ağırlıkları
};
static_assert(sizeof(Vertex3D) == 72, "Vertex3D duzeni shader'larla uyusmuyor");
static_assert(offsetof(Vertex3D, normal) == 12 && offsetof(Vertex3D, uv) == 24 &&
              offsetof(Vertex3D, tangent) == 32 && offsetof(Vertex3D, color) == 48,
              "Vertex3D offsetleri degisti");

struct MeshDesc {
    const Vertex3D*      vertices = nullptr;
    std::size_t          vertexCount = 0;
    const std::uint32_t* indices = nullptr;   // üçgen listesi (3'erli)
    std::size_t          indexCount = 0;
    const char*          debugName = "";
};

// Çizgi köşesi (editör ızgarası, hata ayıklama çizgileri).
struct LineVertex3D {
    glm::vec3     position{ 0.f };
    std::uint32_t color = 0xffffffffu;   // RGBA8 (packRGBA8), ön-çarpılmamış
};
static_assert(sizeof(LineVertex3D) == 16, "LineVertex3D duzeni degisti");

namespace RHI {
// Frame3D'deki, her pikselde değerlendirilen ışıklar (yönlü ışıklar; az sayıda
// yerel ışık da olabilir).
inline constexpr std::size_t kMaxLights3D = 16;
// Kümelenmiş yerel ışıklar (Lights3DUniforms): bir geçişte en çok 128 nokta/spot
// ışık; ekran 24 × 16 karoya, görüş derinliği 64 logaritmik kovaya bölünür.
inline constexpr std::size_t kMaxClusteredLights3D = 128;
inline constexpr int kLightTilesX3D = 24, kLightTilesY3D = 16;
inline constexpr int kLightBins3D = 64;
// Nokta (6 karo, küpün yüzleri) ve spot (1 karo) ışık gölgelerinin atlas karoları.
inline constexpr std::size_t kMaxLocalShadowTiles = 16;
// Güneşin kademeli gölgesi (CSM): en çok 4 kademe, gölge haritasının 2 × 2 karosu.
inline constexpr std::size_t kMaxShadowCascades = 4;
// GPU giydirme: bir derinin en çok eklem sayısı (fazlası işlemcide bükülür).
inline constexpr std::size_t kMaxJoints3D = 128;
// Kopyalı çizimin (drawMesh3DInstanced) bir çağrıdaki en çok kopyası:
// shader'lardaki MAX_INSTANCES_3D; 64 × 192 bayt = 12 KB, UBO'nun garanti
// edilen 16 KB'ına sığar.
inline constexpr std::size_t kMaxInstances3D = 64;
// Çizim başına blokların hizası (Vulkan dinamik ofseti, GL UBO aralığı).
inline constexpr std::size_t kUniform3DAlign = 256;
// Gölge haritası boyutunun sınırları.
inline constexpr int kMinShadowSize = 256, kMaxShadowSize = 8192;
}

enum class LightType3D : std::uint8_t { Directional = 0, Point = 1, Spot = 2 };

struct Light3DGPU {
    glm::vec4 position{ 0.f };    // xyz dünya konumu, w = LightType3D
    glm::vec4 direction{ 0.f, -1.f, 0.f, 10.f };   // xyz bakış yönü (birim), w = menzil
    // rgb renk·şiddet (doğrusal). w: 0 gölgesiz, 1 → güneşin gölge haritası,
    // 2 + k → yerel gölge atlasının k. karosu (nokta ışıkta k..k+5: +X -X +Y -Y +Z -Z).
    glm::vec4 color{ 1.f };
    // x = cos(iç), y = cos(dış), z = gölge karosunun pikseli / metre (nokta/spot gölgesi)
    glm::vec4 spot{ 1.f, 0.f, 0.f, 0.f };
};
static_assert(sizeof(Light3DGPU) == 64, "Light3DGPU duzeni degisti");

// Shader'lardaki Frame3D bloğu (std140; yalnız vec4/mat4).
struct Frame3DUniforms {
    glm::mat4 viewProj{ 1.f };
    glm::mat4 view{ 1.f };
    glm::vec4 cameraPos{ 0.f };          // xyz, w = zaman (s)
    glm::vec4 ambientSky{ 0.2f, 0.22f, 0.26f, 1.f };   // rgb, w = pozlama
    glm::vec4 ambientGround{ 0.08f, 0.07f, 0.06f, 0.f };// rgb, w = 1 → ACES ton eşleme
    glm::vec4 fogColor{ 0.f };           // rgb, w = 1 → sis; w = 2 → sis rengi göğün o yöndeki rengi (fiziksel gök)
    glm::vec4 fogParams{ 0.f };          // x başlangıç, y bitiş, z yoğunluk, w = ışık sayısı
    glm::vec4 clipParams{ 1.f, 0.f, 0.f, 0.f };   // ARKA UÇ YAZAR: x flipY, y z dönüşümü
    glm::mat4 shadowMatrix{ 1.f };
    glm::vec4 shadowParams{ 0.f };       // x açık, y derinlik sapması, z 1/boyut, w normal kaydırma
    Light3DGPU lights[RHI::kMaxLights3D]{};
    // Nokta/spot gölgeleri: karo başına dünya → (atlas u, v, derinlik 0..1)
    // matrisi (w'ye bölünce) ve PCF örneklerinin taşmaması için karonun atlas
    // UV sınırı (u0, v0, u1, v1).
    glm::mat4 localShadowMatrix[RHI::kMaxLocalShadowTiles]{};
    glm::vec4 localShadowRect[RHI::kMaxLocalShadowTiles]{};
    // x 1 → atlas bağlı, y ışığa doğru kaydırma (uzaklık çarpanı), z 1 / atlas
    // boyu. Karo pikselinin 1 m uzaklıktaki dünya boyu ışıkta (spot.z).
    glm::vec4 localShadowParams{ 0.f };
    // Gökten yansıma (envParams.x = 1): renk geçişinin doğrusal renkleri.
    glm::vec4 skyTop{ 0.f }, skyHorizon{ 0.f }, skyGround{ 0.f };
    // x yansıma/ortam kaynağı: 0 ortam ışığı (yarım küre), 1 gök renk geçişi,
    // 2 gök panoraması, 3 fiziksel gök (doku ekran renkleri: pozlama ve ton
    // eşlemesi shader'da geri alınır; SH sahne biriminde). y panoramanın en
    // büyük mip düzeyi, z yansıma gücü, w = 1 → dağınık ortam ışığı gökten
    // (SH; panoramada) / geçişten.
    glm::vec4 envParams{ 0.f };
    glm::vec4 envRotation{ 1.f, 0.f, 1.f, 0.f };   // x cos(dönüş), y sin(dönüş), z panorama parlaklığı
    glm::vec4 irradiance[9]{};                     // panoramanın SH9 ışınımı (doğrusal rgb)
    // Kademeli güneş gölgesi (cascadeParams.x > 0 iken shadowMatrix yerine):
    // kademe başına dünya → (gölge atlası u, v, derinlik 0..1) matrisi (karo
    // dönüşümü dahil, ortografik: w = 1).
    glm::mat4 cascadeMatrix[RHI::kMaxShadowCascades]{};
    // Kademelerin görüş uzaklığındaki sonları (metre; kameranın bakış ekseni
    // boyunca). Sonuncusu gölge uzaklığıdır.
    glm::vec4 cascadeSplits{ 0.f };
    // Kademe başına x normal yönünde kaydırma (metre), y derinlik sapması (0..1),
    // zw kademe karosunun atlas UV sınırının alt köşesi (üst köşe zw + karo boyu).
    glm::vec4 cascadeTexel[RHI::kMaxShadowCascades]{};
    // x kademe sayısı (0: tek harita, shadowMatrix), y kademeler arası geçiş payı
    // (kademe boyunun oranı), z PCF çekirdeği (3, 5, 7 texel), w karonun atlas
    // UV boyu.
    glm::vec4 cascadeParams{ 0.f };
    // Ortam gölgesi (AO): x 1 → Pass3DDesc::occlusion dokusu örneklenir;
    // doku UV'si = (piksel konumu + w) · yz (AO seyrekse yz = 1 / (k · AO boyu),
    // w = (k - 1) / 2: AO texel'i i, derinlik pikseli k·i'nin değeridir).
    glm::vec4 occlusionParams{ 0.f };
    // Hız geçişi (GraphicsDevice::createVelocityTarget hedefine çizilen geçiş;
    // TAA): önceki karenin titremesiz viewProj'u ve bu karenin titremesi.
    // jitter xy, viewProj'a eklenmiş NDC kayması: titremesiz kırpma konumu
    // = kırpma − (jitter.x · w, jitter.y · w). Öteki geçişler okumaz.
    glm::mat4 previousViewProj{ 1.f };
    glm::vec4 jitter{ 0.f };
    // Ekran uzayı yansımaları (SSR; ana geçiş, Pass3DDesc::reflection ve
    // reflectionDepth bağlıyken). Yansıma ışını ön geçişin derinliğinde
    // ekranda yürür; çarptığı nokta önceki karenin rengine taşınıp okunur.
    // Bu geçişte previousViewProj, kaynağın çizildiği karenin titremesiz
    // viewProj'udur (dünya → kaynağın kırpma uzayı).
    //   reflectionParams     x 1 → açık (arka uç kaynak yoksa 0'lar), y en
    //                        uzun ışın (m), z yüzeylerin varsayılan kalınlığı
    //                        (m), w yansımanın söndüğü pürüzlülük
    //   reflectionTarget     xy hedefin boyu (piksel), zw 1 / boy
    //   reflectionProjection x P[2][2], y P[3][2] (izdüşümün z satırı: derinlik
    //                        → görüş uzaklığı), z 1 → ortografik (yansıma
    //                        kapalıyken de: ana geçişin bakış yönü; ortografikte
    //                        her pikselde görüş matrisinin z satırı), w kaynağın
    //                        en büyük mip düzeyi (arka uç kırpar)
    //   reflectionSource     x 1 / kaynağın pozlaması (sahne birimine), y adım
    //                        sayısı, z titreme kayması (kareye göre; 0 sabit),
    //                        w ekran kenarındaki sönme payı (UV)
    glm::vec4 reflectionParams{ 0.f };
    glm::vec4 reflectionTarget{ 0.f };
    glm::vec4 reflectionProjection{ 0.f };
    glm::vec4 reflectionSource{ 0.f };
    // Dünya uzayında dolaylı aydınlatma. İlk probun yeri ve 1 / aralık
    // (0 ise kapalı), eksenlerdeki örnek sayıları ve yansıyan ışık çarpanı.
    glm::vec4 probeOrigin{ 0.f };
    glm::vec4 probeGrid{ 0.f };
    glm::vec4 rayParams{ 0.f }; // x yansıma erimi (0 kapalı), y pürüz sınırı, z TAA örnek sırası, w güneş gölgesi
};
static_assert(sizeof(Frame3DUniforms) == 304 + 64 * RHI::kMaxLights3D + 80 * RHI::kMaxLocalShadowTiles + 96 + 144 +
                                             80 * RHI::kMaxShadowCascades + 48 + 80 + 64 + 48,
              "Frame3DUniforms duzeni shader'larla uyusmuyor");
static_assert(sizeof(Frame3DUniforms) <= 4096, "Metal setFragmentBytes 4 KB sınırı");

// Kümelenmiş yerel ışıklar (Pass3DDesc::lights; shader'larda Lights3D bloğu,
// std140). Drobot'un (2017) z-kovası + karo maskesi düzeni: ışıklar görüş
// derinliğine göre sıralıdır; her derinlik kovası örttüğü ışıkların [ilk, son]
// aralığını, her ekran karosu 128 bitlik ışık maskesini tutar. Piksel kendi
// karosunun maskesini kovasının aralığıyla keser, yalnız ondaki ışıkları
// değerlendirir (sırayla: sonuç bütün ışıkları dolaşmakla aynıdır).
struct Lights3DUniforms {
    // x ışık sayısı; z, w derinlik kovası: kova = floor(log2(derinlik) · z + w),
    // [0, kLightBins3D) aralığına kırpılır (derinlik: kameranın bakış ekseninde, m).
    glm::vec4 info{ 0.f };
    // Kova k: bins[k / 4][k % 4] = ilk | son << 16 (boş kovada ilk > son).
    glm::uvec4 bins[RHI::kLightBins3D / 4]{};
    // Karo (x, y): tiles[y · kLightTilesX3D + x], ışık i'nin biti (i / 32). sözcüğün
    // (i % 32). biti. Karolar NDC'de eşit (frame.viewProj; satır 0 = NDC y -1).
    glm::uvec4 tiles[RHI::kLightTilesX3D * RHI::kLightTilesY3D]{};
    // Sonda: arka uç yalnız kullanılan kısmı (usedBytes) yükler.
    Light3DGPU lights[RHI::kMaxClusteredLights3D]{};
    std::size_t usedBytes() const;
};
static_assert(sizeof(Lights3DUniforms) == 16 + 4 * RHI::kLightBins3D + 16 * RHI::kLightTilesX3D * RHI::kLightTilesY3D +
                                              64 * RHI::kMaxClusteredLights3D,
              "Lights3DUniforms duzeni shader'larla uyusmuyor");
// Işık sayısına göre yüklenecek bayt: başlık, kovalar, karolar ve ilk n ışık;
// ışık yoksa yalnız başlık (shader sayı 0 iken başka bir şey okumaz).
inline std::size_t Lights3DUniforms::usedBytes() const {
    const float n = info.x > 0.f ? info.x + 0.5f : 0.f;
    const std::size_t count = n < static_cast<float>(RHI::kMaxClusteredLights3D) ? static_cast<std::size_t>(n)
                                                                                 : RHI::kMaxClusteredLights3D;
    return count ? offsetof(Lights3DUniforms, lights) + count * sizeof(Light3DGPU) : sizeof(glm::vec4);
}
static_assert(sizeof(Lights3DUniforms) <= 16384, "UBO'nun garanti edilen 16 KB'ı");
static_assert(RHI::kMaxClusteredLights3D == 128, "karo maskesi bir uvec4 (128 bit)");

// Shader'lardaki Object3D bloğu.
struct Object3DUniforms {
    glm::mat4 model{ 1.f };
    glm::mat4 normalMatrix{ 1.f };
    glm::vec4 baseColor{ 1.f };          // doğrusal rgb, a
    glm::vec4 emissive{ 0.f, 0.f, 0.f, 1.f };   // rgb (doğrusal), w = normal map ölçeği
    glm::vec4 material{ 0.f, 0.5f, 0.5f, 0.f }; // x metalik, y pürüzlülük, z alfa eşiği, w bayraklar
    glm::vec4 uvTransform{ 1.f, 1.f, 0.f, 0.f };// xy ölçek, zw kaydırma
    glm::vec4 water{ 0.f };             // eğim, dalga vektörü (XZ), açısal hız
};
static_assert(sizeof(Object3DUniforms) == 208, "Object3DUniforms duzeni shader'larla uyusmuyor");
static_assert(sizeof(Object3DUniforms) * RHI::kMaxInstances3D <= 16384, "kopya blogu UBO sinirini asiyor");

// Işınların görüş dışındaki nesnelere de ulaşması için kamera elemesinden
// önce toplanır. Düğümler aynı mesh aralığının hızlandırma yapısını paylaşır.
struct RayInstance3D {
    MeshHandle mesh = kInvalidMesh;
    std::uint32_t firstIndex = 0, indexCount = 0;
    glm::mat4 model{ 1.f };
    glm::vec4 base{ 0.f };          // doğrusal rgb, w metalik
    glm::vec4 emission{ 0.f };      // doğrusal rgb, w malzeme bayrakları
    bool castShadow = true;

    bool operator==(const RayInstance3D& b) const {
        return mesh == b.mesh && firstIndex == b.firstIndex && indexCount == b.indexCount &&
               model == b.model && base == b.base && emission == b.emission && castShadow == b.castShadow;
    }
};
struct RayTracingStats3D {
    std::uint32_t instances = 0, geometries = 0, built = 0;
    bool sceneUpdated = false;
};

// Shader'lardaki Sky3D bloğu (gökyüzü çiziminde Object3D bağlamasında).
struct Sky3DUniforms {
    glm::mat4 invViewProj{ 1.f };
    // sRGB. w: HDR çıkışta (Frame3D::ambientGround.w ≥ 2) güneş diskinin
    // ışınım ölçeği; disk srgbToLinear(sunColor) · w olarak, pozlama
    // uygulanmış doğrusal sahne renginde yazılır. LDR'de kullanılmaz.
    glm::vec4 top{ 0.24f, 0.45f, 0.78f, 1.f };
    glm::vec4 horizon{ 0.70f, 0.80f, 0.90f, 1.f };
    glm::vec4 ground{ 0.30f, 0.29f, 0.27f, 1.f };
    glm::vec4 sunDir{ 0.f, 1.f, 0.f, 0.9995f };     // xyz güneşe doğru, w = cos(disk yarıçapı)
    glm::vec4 sunColor{ 1.f, 0.95f, 0.85f, 0.f };   // rgb, w = 1 → disk
    // x = 1 → gök panoraması (begin3DPass'in environment dokusu, eşdikdörtgen);
    // y cos(dönüş), z sin(dönüş), w parlaklık. Panoramada renk geçişi çizilmez;
    // sunColor.w = 1 ise (fiziksel gök) disk panoramanın üstüne, ufkun altında
    // değil, parlamasız çizilir.
    glm::vec4 panorama{ 0.f, 1.f, 0.f, 1.f };
};
static_assert(sizeof(Sky3DUniforms) == 160, "Sky3DUniforms duzeni degisti");

// GPU giydirme bloğu (uploadSkin3D doldurur): eklem matrisleri (eklem ×
// ters bağlanma) ve ağırlıksız köşelerin matrisi (joints[info.x]).
struct Skin3DUniforms {
    glm::vec4 info{ 0.f };                           // x = eklem sayısı
    glm::mat4 joints[RHI::kMaxJoints3D + 1]{};
};
static_assert(sizeof(Skin3DUniforms) == 16 + 64 * (RHI::kMaxJoints3D + 1), "Skin3DUniforms duzeni degisti");

// Ana geçişin örneklediği kaynaklar (begin3DPass).
struct Pass3DDesc {
    RenderTargetHandle shadowMap = kDefaultRenderTarget;       // güneşin gölge hedefi
    RenderTargetHandle localShadowMap = kDefaultRenderTarget;  // nokta/spot gölge atlası (gölge hedefi)
    TextureHandle      environment = 0;                        // gök panoraması (eşdikdörtgen, mipmap'li)
    // Ortam gölgesi (AO) dokusu: ana hedefle aynı boyda bir hedefin dokusu, r
    // kanalı görünürlük (1 = açık). 0 → yok (Frame3D::occlusionParams.x 0'lanır).
    TextureHandle      occlusion = 0;
    // Kümelenmiş yerel ışıklar (gölge geçişinde yok sayılır). nullptr → yok.
    // Yalnız begin3DPass sırasında okunur (arka uç kopyalar).
    const Lights3DUniforms* lights = nullptr;
    // Ekran uzayı yansımaları (Frame3DUniforms::reflectionParams): reflection
    // önceki karenin sahne rengi (mip zincirli hedefin dokusu, ön-çarpılmış
    // doğrusal; createMipRenderTarget), reflectionDepth ön geçişin derinlik
    // hedefi (createDepthTarget / createVelocityTarget; bağlı hedefle aynı
    // boyda). Biri yoksa ya da bağlı hedefin kendisiyse yansıma kapalı çizilir.
    TextureHandle      reflection = 0;
    RenderTargetHandle reflectionDepth = kDefaultRenderTarget;
    TextureHandle      probes = 0;       // RGBA8 ışınım ve uzaklık atlası, en yakın örnek
};

// ══════════════════════════════════════════════════════════════════════════════
//  Ekran uzayı 3D geçişleri (drawScreenPass3D)
//
//  Bağlı hedefi örten tek üçgen. Girişler: renk (source, bir hedefin dokusu)
//  ve derinlik (depth, createDepthTarget hedefi: ön geçişin derinliği, 0..1,
//  GL kuralı). UV'nin satır 0'ı alttır (hedef dokularıyla aynı düzen).
//
//      Occlusion      GTAO: derinlikten ortam gölgesi → r (1 = açık).
//                     params[0] x yarıçap (m), y üs, z en büyük yarıçap (UV),
//                     w düşüş başlangıcı (yarıçapın oranı); params[1] x dilim,
//                     y adım sayısı; params[2] x seyreklik k (çıktı pikseli
//                     derinliğin (k·x, k·y) pikseli; 1 ya da 2). texel xy
//                     1 / çıktı boyu, zw 1 / derinlik boyu. depth gerekir.
//      OcclusionBlur  derinliğe duyarlı 5 × 5 (4 × 4 desenini söndüren)
//                     bulanıklık: source = Occlusion çıktısı (aynı boy);
//                     uniform'lar Occlusion'ınkiyle aynı. depth gerekir.
//      Antialias      FXAA 3.11 (kalite): source = renk; params[0] x alt
//                     piksel gücü, y kenar eşiği, z en küçük eşik; texel zw
//                     1 / kaynak boyu.
//
//  HDR hattı (Renderer3D: bloom, otomatik pozlama, ton eşleme). Renkler
//  ön-çarpılmış ve doğrusaldır; RGBA birlikte süzülür (alfa örtüdür).
//      Copy           source olduğu gibi (aynı boy).
//      BloomDown      13 örnekli aşağı örnekleme (Jimenez 2014): beş 2 × 2
//                     kutunun ağırlıklı ortalaması. source bir üst düzey,
//                     texel zw 1 / kaynak boyu. params[0].x = 1 → ilk düzey:
//                     kutular Karis ortalamasıyla (tek parlak piksel titremez).
//      BloomUp        3 × 3 çadır büyütme: sonuç = mix(aux[0], çadır(source),
//                     params[0].x). source küçük düzey (bir önceki büyütme),
//                     aux[0] bu düzeyin aşağı örneklemesi; texel zw 1 / kaynak boyu.
//      Luminance      log2 parlaklık özeti: her çıktı texel'i kaynağın 4 × 4
//                     bloğu (dört çift doğrusal örnek). r = ort(ağırlık · log2 L),
//                     g = ort(ağırlık); ağırlık örtüdür (alfa). params[0].x = 1 →
//                     kaynak sahne rengi (log2 L, params[0].yz aralığına
//                     kırpılır); 0 → önceki düzey. texel zw 1 / kaynak boyu.
//      Adapt          göz uyumu (1 × 1 hedef): source Luminance'ın 1 × 1 sonucu,
//                     aux[0] önceki uyum (r = EV). r = yeni EV (log2 çarpan):
//                     hedef = clamp(params[0].x − r/g, params[0].y, params[0].z),
//                     önceki ile hedef arası params[0].w (1 → doğrudan hedef).
//      Resolve        ton eşleme: source sahne (HDR), aux[0] bloom (yarım boy,
//                     3 × 3 çadırla büyütülür; texel zw 1 / bloom boyu), aux[1]
//                     uyum (1 × 1). Renk = mix(sahne, bloom, params[0].x) ·
//                     params[0].y · (params[0].z = 1 ise 2^EV); params[0].w = 1 →
//                     ACES, değilse kırpmasız; sonra 2.2 üssü (ekran rengi).
//                     params[1].x çıkış keskinliği (0 kapalı, 1 en yüksek).
//                     Yüzey örtüsüne bölünüp eşlenir; örtülmeyen kısımdaki
//                     hale alfa 0 ile eklenir (saydam arka planda ışık gibi).
//
//  Hacimsel güneş ışığı (sisin saçtığı güneş ışığı, gölgeleriyle). Sis
//  çarpanı f(d) ana geçişteki sisle aynıdır (params[2].z = 1: 1 − e^(−yoğunluk·d),
//  0: doğrusal (d − başlangıç) / (bitiş − başlangıç)); saçılan ışık
//  L = güneş · HG(cos θ, g) · ∫ görünürlük df, ışın kameradan yüzeye (gökte
//  params[1].w uzaklığına), en çok params[1].w metre boyunca. Üç geçiş aynı
//  uniform'ları kullanır: texel xy 1 / seyrek boy, zw 1 / derinlik boyu,
//  params[2].x = k (Occlusion gibi). params[0] xyz güneşe doğru yön (görüş
//  uzayı, birim), w g; params[1] rgb güneş · pozlama · güç, w en büyük
//  uzaklık; params[2] y adım sayısı, z sis türü, w yoğunluk; params[3] x
//  başlangıç, y 1 / (bitiş − başlangıç), z kademe sayısı (0: gölgesiz), w
//  kademe karosunun kıstırma boyu (UV). shadowMatrix[c] görüş uzayı →
//  (atlas u, v, derinlik − sapma); shadowRect[c] xy karonun kıstırma köşesi,
//  z kademenin sonu (görüş uzaklığı, m).
//      Volumetric     ışın son kademenin sonuna kadar params[2].y adımla
//                     yürünür (4 × 4 titremeyle); görünürlük shadowMap'in
//                     kademelerinden (karşılaştırmalı tek örnek), ötesi ve
//                     gölgesiz güneş analitik. depth gerekir. Çıktı seyrek:
//                     (∫ görünürlük df, ışının sonundaki görünürlük, ışın
//                     uzunluğu, 0); renk ve faz yok.
//      VolumetricBlur 5 × 5 bulanıklık: uzunluğu yakın komşular, sonuçları bu
//                     ışının uzunluğuna taşınarak (I + v · ΔF) ortalanır.
//                     source = Volumetric çıktısı.
//      VolumetricApply tam boyda büyütme (uzunluğa duyarlı, taşıyarak), faz
//                     ve renk pikselin kendi yönüyle: source bulanık sonuç.
//                     depth gerekir. Çıktı (rgb, 0): addByCoverage ile
//                     sahneye eklenir (örtülmeyen yere ışık eklenmez;
//                     Resolve'un örtüye bölmesi onu büyütmez).
//
//  Zamansal kenar yumuşatma (TAA). Sahne her karede alt piksel titremesiyle
//  çizilir; geçmiş (önceki karelerin birikimi) bu kareye taşınır ve yeni
//  örnekle karıştırılır.
//      Temporal       source bu karenin HDR rengi (titremeli), depth ön
//                     geçişin derinliği, aux[0] geçmiş (önceki Temporal
//                     çıktısı, aynı boy), aux[1] hız (createVelocityTarget'ın
//                     dokusu: UV farkı). Hız 3 × 3'ün kameraya en yakın
//                     pikselinden; derinliği 1 olan (gök) pikselde hız
//                     invProjection'dan: bu karenin titremesiz NDC'si →
//                     önceki karenin kırpma uzayı (yalnız dönüş). Geçmiş
//                     Catmull-Rom ile örneklenir, 3 × 3 komşuluğun YCoCg
//                     ve örtü (4 boyutlu) ortalama ± γσ kutusuna kırpılır
//                     ve parlaklıkla ağırlıklı (ters Reinhard uzayında;
//                     ağırlık ön-çarpılmış renge ve örtüye) karıştırılır.
//                     Bu karenin örneği titremeye göre süzülür (Blackman-
//                     Harris yaklaşımı). params[0] xy titreme (piksel; bu
//                     karenin örnekleri piksel merkezinden bu kadar kaymış
//                     sahneyi görür), z yeni örneğin durağandaki payı (0..1),
//                     w = 1 → geçmiş geçerli (0: yalnız süzülmüş örnek);
//                     params[1] x kutunun genişliği γ, y yeni örneğin hızlı
//                     hareketteki payı, z 1 / o payın tam uygulandığı hız
//                     (piksel / kare; arada doğrusal, pay en az z'dir).
//                     params[1].w = 1 → zamansal büyütme, params[2].x
//                     yeniden oluşturma çekirdeğinin katsayısı. texel xy
//                     1 / çıktı boyu, zw 1 / iç boy. depth gerekir.
// ══════════════════════════════════════════════════════════════════════════════
enum class ScreenPass3D : std::uint8_t {
    Occlusion = 0, OcclusionBlur = 1, Antialias = 2,
    Copy = 3, BloomDown = 4, BloomUp = 5, Luminance = 6, Adapt = 7, Resolve = 8,
    Volumetric = 9, VolumetricBlur = 10, VolumetricApply = 11, Temporal = 12,
};

// Shader'lardaki Screen3D bloğu (std140).
struct Screen3DUniforms {
    glm::mat4 invProjection{ 1.f };   // kırpma → görüş uzayı (derinlikten konum)
    glm::vec4 projection{ 0.f };      // x P[0][0], y P[1][1], z 1 → ortografik
    glm::vec4 texel{ 0.f };           // xy 1 / çıkış boyu, zw 1 / kaynak boyu
    glm::vec4 params[4]{};            // geçişe özgü
    glm::vec4 info{ 0.f };            // x geçiş (ScreenPass3D), y ARKA UÇ YAZAR: flipY
    // Volumetric: kademe başına görüş uzayı → gölge atlası ve karo bilgisi.
    glm::mat4 shadowMatrix[RHI::kMaxShadowCascades]{};
    glm::vec4 shadowRect[RHI::kMaxShadowCascades]{};
};
static_assert(sizeof(Screen3DUniforms) == 176 + 80 * RHI::kMaxShadowCascades,
              "Screen3DUniforms duzeni shader'larla uyusmuyor");

struct ScreenPass3DDesc {
    ScreenPass3D       pass = ScreenPass3D::Antialias;
    TextureHandle      source = 0;                      // renk girişi (yoksa beyaz)
    TextureHandle      aux[2] = { 0, 0 };               // ek renk girişleri (geçişe göre; yoksa beyaz)
    RenderTargetHandle depth = kDefaultRenderTarget;    // derinlik girişi (Occlusion, OcclusionBlur, Volumetric, VolumetricApply, Temporal için şart)
    // Güneşin gölge atlası (createShadowTarget; karşılaştırmalı örneklenir).
    // Yalnız Volumetric okur; yoksa ya da gölge hedefi değilse görünürlük 1.
    RenderTargetHandle shadowMap = kDefaultRenderTarget;
    Screen3DUniforms   uniforms{};
    // true: sonuç hedefe ön-çarpılmış bindirilir (ONE, ONE_MINUS_SRC_ALPHA);
    // false: hedefin üzerine yazılır.
    bool               premultiplied = false;
    // true (premultiplied'ın yerine): rgb hedefin alfasıyla (örtü) çarpılıp
    // eklenir, alfa korunur (DST_ALPHA, ONE; ZERO, ONE).
    bool               addByCoverage = false;
};

// Object3DUniforms::material.w bayrakları (shader'larla aynı).
namespace Material3DFlags {
inline constexpr std::uint32_t Unlit         = 1u;
inline constexpr std::uint32_t BaseTexture   = 2u;
inline constexpr std::uint32_t NormalTexture = 4u;
inline constexpr std::uint32_t MetalRoughTex = 8u;
inline constexpr std::uint32_t EmissiveTex   = 16u;
inline constexpr std::uint32_t VertexColor   = 32u;
inline constexpr std::uint32_t ReceiveShadow = 64u;
inline constexpr std::uint32_t Cutout        = 128u;
inline constexpr std::uint32_t Blend         = 256u;
inline constexpr std::uint32_t DoubleSided   = 512u;
}

enum class CullMode3D : std::uint8_t { Back = 0, Front, None };
// Opak: karışım yok. Alpha: ön-çarpılmış saydamlık. Additive: toplama (ışık, ateş).
enum class Blend3D : std::uint8_t { Opaque = 0, Alpha, Additive };

// Doku yuvaları (0 = doku yok; shader bayrağı da kapalı olmalı).
enum class MaterialSlot3D : std::uint8_t { BaseColor = 0, Normal, MetallicRoughness, Emissive, Count };

struct Mesh3DDraw {
    MeshHandle    mesh = kInvalidMesh;
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;        // 0 → mesh'in bütün indeksleri
    // 0: mesh'in kendi köşeleri. Değilse GraphicsDevice::streamVertices3D'nin
    // bu karede verdiği köşeler (bükülmüş mesh), mesh'in indeksleriyle.
    std::uint32_t vertexStream = 0;
    // 0: giydirme yok. Değilse GraphicsDevice::uploadSkin3D'nin bu karede
    // verdiği eklemler: köşeler (bağlanma pozu; joints/weights) shader'da bükülür.
    std::uint32_t skin = 0;
    Object3DUniforms object{};
    TextureHandle textures[static_cast<int>(MaterialSlot3D::Count)]{};
    SamplerCode   sampler = 0;           // bütün materyal dokuları için
    CullMode3D    cull = CullMode3D::Back;
    Blend3D       blend = Blend3D::Opaque;
    bool          depthWrite = true;
    bool          depthTest = true;
};

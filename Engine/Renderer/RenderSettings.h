#pragma once
#include <string>
#include <glm/glm.hpp>
#include <cstdint>

// ══════════════════════════════════════════════════════════════════════════════
//  Çizim ayarları — sahne dosyasına yazılır (SceneSettings::environment), ama
//  türü çizim katmanındadır: PostProcess ve sahne çizimi sahneyi tanımadan okur.
// ══════════════════════════════════════════════════════════════════════════════
// ── Görüntü ortamı (Godot'taki WorldEnvironment'ın 2D karşılığı) ──────────
// Arka plan rengi ve sahnenin üstüne uygulanan ekran efektleri. Efektlerden
// biri açıksa sahne HDR bir ara hedefe çizilir ve tam ekran geçişlerle
// (Renderer/PostProcess) pencereye birleştirilir; ekrana sabit metinler (HUD)
// efektlerden SONRA çizilir, etkilenmez.
struct EnvironmentSettings {
    glm::vec4 background = { 0.10f, 0.10f, 0.15f, 1.f };   // ekranın temizlendiği renk
    // Ortam ışığı (Godot CanvasModulate): ışıksız yerlerin rengi. Beyaz ve
    // sahnede ışık yoksa aydınlatma tamamen kapalıdır (ek maliyet yok).
    glm::vec3 ambientLight = { 1.f, 1.f, 1.f };

    // Parlama (glow / bloom): eşiği aşan parlak yerler çevresine taşar.
    // HDR ara hedef sayesinde üst üste binen toplamalı (Add) çizimler 1'i
    // aşar — ateş, ışık, büyü efektleri en çok onlar parlar.
    bool  glow = false;
    float glowIntensity = 0.8f;
    float glowThreshold = 0.8f;
    float glowSpread    = 1.f;      // 0.5 dar .. 2 geniş

    // Renk ayarı
    bool      adjust = false;
    float     brightness = 1.f;
    float     contrast   = 1.f;
    float     saturation = 1.f;
    glm::vec3 tint = { 1.f, 1.f, 1.f };

    // Vinyet: kenarlar karartılır (ya da renklendirilir).
    bool      vignette = false;
    float     vignetteIntensity  = 0.45f;
    float     vignetteSmoothness = 0.6f;
    glm::vec3 vignetteColor = { 0.f, 0.f, 0.f };

    bool postEnabled() const { return glow || adjust || vignette; }

    bool operator==(const EnvironmentSettings& o) const {
        return background == o.background && ambientLight == o.ambientLight && glow == o.glow &&
               glowIntensity == o.glowIntensity && glowThreshold == o.glowThreshold &&
               glowSpread == o.glowSpread && adjust == o.adjust &&
               brightness == o.brightness && contrast == o.contrast &&
               saturation == o.saturation && tint == o.tint && vignette == o.vignette &&
               vignetteIntensity == o.vignetteIntensity &&
               vignetteSmoothness == o.vignetteSmoothness && vignetteColor == o.vignetteColor;
    }
    bool operator!=(const EnvironmentSettings& o) const { return !(*this == o); }
};

// ── 3D ortam (Godot WorldEnvironment'ın 3D tarafı) ────────────────────────
// Yalnız sahnede 3D içerik (mesh, 3D sprite) varsa kullanılır. Renkler
// ekranda görünecek (sRGB) değerlerdir.
enum class Background3D : std::uint8_t {
    Sky = 0,       // gökyüzü renk geçişi (+ güneş diski)
    Color,         // ortamın arka plan rengi (EnvironmentSettings::background)
    Transparent,   // saydam: altındaki 2D katmanları görünür
};
enum class ToneMap3D : std::uint8_t { Linear = 0, ACES };
// Kenar yumuşatma: FXAA (ekran uzayında, kenar boyunca arama; tek geçiş) ya
// da TAA (zamansal: her kare alt piksel kaydırılarak çizilir, kareler hızla
// taşınıp birikir; hareketsiz görüntüde çok örnekli kadar pürüzsüz).
enum class Antialias3D : std::uint8_t { None = 0, FXAA, TAA };

struct Environment3DSettings {
    Background3D background = Background3D::Sky;
    glm::vec3 skyTop     = { 0.24f, 0.45f, 0.78f };
    glm::vec3 skyHorizon = { 0.70f, 0.80f, 0.90f };
    glm::vec3 skyGround  = { 0.30f, 0.29f, 0.27f };
    bool      sunDisk = true;        // ilk yönlü ışığın yönünde güneş
    float     sunSize = 1.5f;        // derece (disk yarıçapı)
    // Gök panoraması (eşdikdörtgen png/jpg, 2:1): verilirse gökyüzü bu resimdir
    // (renk geçişi ve güneş diski yerine). Dönüş y ekseni çevresinde derece.
    std::string skyTexture;
    float     skyRotation = 0.f;
    float     skyBrightness = 1.f;
    // Ortam ışığı ve yansımalar gökten gelir (panorama ya da renk geçişi; arka
    // plan gökyüzüyse). Kapalıyken aşağıdaki ortam renkleri kullanılır.
    bool      skyLighting = false;
    // Fiziksel gök (PhysicalSky): gök, ilk güneşin (yönlü ışık) yüksekliğine
    // göre atmosferin saçtığı ışıktan hesaplanır; panorama ve renk geçişinin
    // yerine geçer. Güneş ışığının rengi atmosferden geçerek değişir (gün
    // batımında turuncu, ufkun altında söner); gökün parlaklığı güneşin
    // şiddetiyle orantılıdır (skyBrightness çarpanı, 1 = fiziksel). skyGround
    // zeminin rengidir. skyHaze: havadaki toz/nem (Mie) yoğunluğu, 1 = açık hava.
    bool      physicalSky = false;
    float     skyHaze = 1.f;

    // Ortam ışığı: yukarı bakan yüzler gök, aşağı bakanlar zemin rengini alır.
    glm::vec3 ambientSky    = { 0.48f, 0.50f, 0.55f };
    glm::vec3 ambientGround = { 0.32f, 0.30f, 0.28f };
    float     ambientIntensity = 1.f;

    // Sis: uzaklıkla renge karışır. Yoğunluk > 0 ise üstel, değilse
    // başlangıç..bitiş arasında doğrusal.
    bool      fog = false;
    glm::vec3 fogColor = { 0.70f, 0.80f, 0.90f };
    float     fogStart = 20.f;
    float     fogEnd = 120.f;
    float     fogDensity = 0.f;
    // Hacimsel ışık (sis açıkken): sis güneşin (gölgeli ilk yönlü ışık, yoksa
    // ilk yönlü ışık) ışığını da saçar; gölgedeki hava karanlık kalır, ışık
    // huzme olarak görünür. Saçılan ışık = güneş · faz · ∫ görünürlük d(sis
    // çarpanı): yoğun sis daha parlak. Güç 1 fizikseldir. Yönlülük Henyey–
    // Greenstein g'sidir (0 her yöne eşit, büyüdükçe ileri: güneşe bakınca
    // parlar). Işın kameradan en çok volumetricDistance metre yürünür; gölge
    // uzaklığının ötesi gölgesiz sayılır. Sahne HDR hattında çizilir.
    bool      volumetricLight = false;
    float     volumetricIntensity = 1.f;
    float     volumetricAnisotropy = 0.5f;
    float     volumetricDistance = 60.f;

    ToneMap3D toneMap = ToneMap3D::ACES;
    float     exposure = 1.f;

    // HDR hattı: bloom ya da otomatik pozlama açıksa sahne doğrusal HDR
    // hedefe çizilir; ton eşleme en sonda tek geçişte yapılır (ikisi de
    // kapalıyken sahne doğrudan ekran rengiyle çizilir).
    // Otomatik pozlama (göz uyumu): görüntünün ortalama (log) parlaklığı orta
    // griye (0.18) çekilir; pozlamaya en az exposureMin, en çok exposureMax EV
    // eklenir. Uyum EV uzayında üsteldir (hız 1/s); telafi sonuca eklenir (EV).
    bool  autoExposure = false;
    float exposureMin = -3.f;
    float exposureMax = 3.f;
    float exposureCompensation = 0.f;
    float adaptationSpeed = 1.5f;
    // Bloom: parlak yerlerden çevreye taşan ışık. Eşiksiz ve enerjiyi korur:
    // sonuç = karışım(sahne, bulanık sahne, bloomIntensity). Yayılım (0..1):
    // geniş halenin payı (bulanıklık düzeyleri arası karışım).
    bool  bloom = false;
    float bloomIntensity = 0.05f;
    float bloomSpread = 0.7f;

    // Gölge (yönlü ışık): harita boyutu (kademeliyse her kademenin karosu),
    // kameradan bu uzaklığa kadar gölge.
    int   shadowSize = 2048;
    float shadowDistance = 40.f;
    float shadowBias = 1.f;          // çarpan: gölge lekesi (acne) görünürse büyüt
    // Nokta ve spot ışık gölgeleri tek bir atlasta: 16 karo (spot 1, nokta 6
    // karo). 0: kapalı. Kameradan shadowDistance'tan uzak ışıklar gölgesiz.
    int   localShadowSize = 2048;
    // Güneş gölgesinin kademeleri (1..4): görüş uzaklığı dilimlere bölünür,
    // her dilim atlasın kendi karosunda (2 × 2, karo shadowSize boyunda);
    // yakın dilimler çok daha keskindir.
    int   shadowCascades = 4;
    // Gölge kenarının yumuşaklığı: PCF çekirdeği 3, 5 ya da 7 texel.
    int   shadowFilter = 5;
    bool  rayTracedShadows = false;  // ilk gölgeli yönlü ışık, desteklenmezse CSM

    // Ortam gölgesi (GTAO): köşe, kıvrım ve temas noktalarında dolaylı ışık
    // azalır. Yarıçap metre; güç görünürlüğün üssü (1 fiziksel, büyüdükçe koyu).
    bool  ambientOcclusion = true;
    float aoRadius = 0.6f;
    float aoPower = 1.5f;

    // Dünya uzayında ışık probları. Merkez ve aralık metre, yatay iki
    // eksende N, düşeyde yukarı yuvarlanmış N/2 örnek. Değişmeyen sahnede
    // kamera hareketi yeniden hesaplama gerektirmez.
    bool indirectLighting = false;
    glm::vec3 probeCenter{ 0.f };
    float probeSpacing = 2.f;
    int probeResolution = 10;
    float indirectIntensity = 1.f;

    Antialias3D antialias = Antialias3D::FXAA;
    // TAA açıkken iç 3D çözünürlüğü (ekranın her ekseninde yüzde).
    // Geçmiş ve çıktı tam boyda kalır. Keskinlik geçmişe geri beslenmez.
    int   temporalScale = 100;
    float temporalSharpness = 0.f;
    int   temporalTargetFps = 0;    // 0 sabit ölçek, 30..240 GPU kare bütçesi
    int   temporalMinScale = 60;    // dinamik alt sınır (temporalScale üst sınır)

    // Ekran uzayı yansımaları (SSR): parlak yüzeyler (pürüzlülüğü
    // reflectionRoughness'tan küçük) ekranda görünen cisimleri yansıtır. Yansıma
    // ışını derinlikte en çok reflectionDistance metre yürünür; yüzeylerin
    // arkası reflectionThickness metre dolu sayılır (büyüdükçe ince cisimlerin
    // ardından geçen ışın da çarpar). Çarpmayan ya da ekrandan çıkan ışında gök
    // ve ortamın yansıması kalır. Pürüzlü yüzeyde yansıma bulanıklaşır, sınıra
    // doğru söner. Sahne HDR hattında çizilir; önceki karenin rengini kullanır.
    bool  reflections = false;
    bool  rayTracedReflections = false; // desteklenmezse SSR
    float reflectionDistance = 50.f;
    float reflectionThickness = 0.25f;
    float reflectionRoughness = 0.6f;

    // 3D dünyanın 2D çizim katmanları arasındaki yeri: bu numaralı katmandan
    // ÖNCE çizilir (0: bütün 2D'nin altında; 16: bütün 2D'nin üstünde).
    int layer = 0;

    bool operator==(const Environment3DSettings& o) const {
        return background == o.background && skyTop == o.skyTop && skyHorizon == o.skyHorizon &&
               skyGround == o.skyGround && sunDisk == o.sunDisk && sunSize == o.sunSize &&
               skyTexture == o.skyTexture && skyRotation == o.skyRotation && skyBrightness == o.skyBrightness &&
               skyLighting == o.skyLighting && physicalSky == o.physicalSky && skyHaze == o.skyHaze &&
               localShadowSize == o.localShadowSize &&
               ambientSky == o.ambientSky && ambientGround == o.ambientGround &&
               ambientIntensity == o.ambientIntensity && fog == o.fog && fogColor == o.fogColor &&
               fogStart == o.fogStart && fogEnd == o.fogEnd && fogDensity == o.fogDensity &&
               volumetricLight == o.volumetricLight && volumetricIntensity == o.volumetricIntensity &&
               volumetricAnisotropy == o.volumetricAnisotropy && volumetricDistance == o.volumetricDistance &&
               toneMap == o.toneMap && exposure == o.exposure && shadowSize == o.shadowSize &&
               shadowDistance == o.shadowDistance && shadowBias == o.shadowBias && layer == o.layer &&
               shadowCascades == o.shadowCascades && shadowFilter == o.shadowFilter &&
               rayTracedShadows == o.rayTracedShadows &&
               ambientOcclusion == o.ambientOcclusion && aoRadius == o.aoRadius && aoPower == o.aoPower &&
               indirectLighting == o.indirectLighting && probeCenter == o.probeCenter &&
               probeSpacing == o.probeSpacing && probeResolution == o.probeResolution &&
               indirectIntensity == o.indirectIntensity &&
               antialias == o.antialias && temporalScale == o.temporalScale && temporalSharpness == o.temporalSharpness &&
               temporalTargetFps == o.temporalTargetFps && temporalMinScale == o.temporalMinScale &&
               autoExposure == o.autoExposure && exposureMin == o.exposureMin &&
               exposureMax == o.exposureMax && exposureCompensation == o.exposureCompensation &&
               adaptationSpeed == o.adaptationSpeed && bloom == o.bloom && bloomIntensity == o.bloomIntensity &&
               bloomSpread == o.bloomSpread && reflections == o.reflections && rayTracedReflections == o.rayTracedReflections &&
               reflectionDistance == o.reflectionDistance && reflectionThickness == o.reflectionThickness &&
               reflectionRoughness == o.reflectionRoughness;
    }
    bool operator!=(const Environment3DSettings& o) const { return !(*this == o); }
};

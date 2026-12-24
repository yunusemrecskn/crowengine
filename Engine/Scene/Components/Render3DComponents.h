#pragma once
// 3D çizim: mesh çizici, 3D kamera, 3D ışık ve 3D sprite (billboard) bileşenleri.
// Toplayıcı: Scene/Components/Components.h
//
// Birimler ve eksenler: 1 birim = 1 metre, +Y yukarı, sağ el kuralı. Bir
// nesnenin "ileri" yönü yerel -Z'dir (kamera ve ışık oraya bakar). Dönüşüm
// TransformComponent'tedir: konum, Euler açıları (derece; önce X, sonra Y,
// sonra Z uygulanır) ve ölçek. Ebeveynin dönüşümü 3D'de tam (4×4) uygulanır.
#include "RHI/RHITypes.h"          // SamplerFilter, TextureWrap
#include "RHI/RHI3D.h"             // LightType3D
#include "Renderer3D/MeshData.h"   // PrimitiveShape
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <string>
#include <vector>

// Mesh'in kaynağı: motorun ilkel şekli ya da model dosyası.
enum class MeshSource : std::uint8_t { Primitive = 0, Model };
// Saydamlık: Opak, Kesik (alfa eşiğinin altı çizilmez: yaprak, çit),
// Karışım (cam, su; arkadan öne sıralanır), Toplama (ışık, ateş).
enum class AlphaMode3D : std::uint8_t { Opaque = 0, Cutout, Blend, Additive };

// ─── Mesh çizici (Godot MeshInstance3D, Unity MeshFilter + MeshRenderer) ───
//  Bir ilkel şekli (küp, küre, düzlem...) ya da bir model dosyasını (.gltf,
//  .glb, .obj) çizer. Malzeme PBR metalik-pürüzlülüktür (glTF ile aynı):
//  renk × doku, metaliklik, pürüzlülük, normal haritası, ışıma. Model
//  dosyasının kendi malzemeleri varsa (modelMaterials) onlar kullanılır;
//  renk yine de çarpan olarak uygulanır (beyaz = değişiklik yok).
struct MeshRendererComponent {
    MeshSource     source = MeshSource::Primitive;
    PrimitiveShape primitive = PrimitiveShape::Cube;
    std::string    modelPath;             // proje köküne göre .gltf / .glb / .obj
    int            meshIndex = -1;        // -1: modelin tamamı (düğüm dönüşümleriyle)
    bool           modelMaterials = true; // modelin malzemeleri (kapalı: aşağıdaki malzeme)

    // ── Malzeme ──────────────────────────────────────────────────────────
    glm::vec4   color = { 1.f, 1.f, 1.f, 1.f };   // sRGB; a = saydamlık
    std::string texturePath;                      // taban renk (albedo)
    std::string normalMapPath;
    std::string metallicRoughnessPath;            // G = pürüzlülük, B = metalik (glTF düzeni)
    std::string emissivePath;
    float       metallic = 0.f;
    float       roughness = 0.6f;
    glm::vec3   emissive = { 0.f, 0.f, 0.f };     // sRGB
    float       emissiveStrength = 1.f;           // > 1: ekran efektlerindeki parlamayı besler
    float       normalStrength = 1.f;
    // Yatay su yüzeyinde yansıma ve ışık için dünya uzayında dalga normali.
    // Mesh ve çarpışma şekli sabit kalır. Sıfır eğim normal PBR malzemesidir.
    float       waterStrength = 0.f;      // ana dalganın en büyük eğimi
    float       waterLength = 2.8f;      // ana dalga boyu, metre
    float       waterSpeed = 1.f;         // fiziksel hız çarpanı, 0 = durağan
    float       waterDirection = 0.f;     // derece, +X'ten +Z'ye
    AlphaMode3D alphaMode = AlphaMode3D::Opaque;
    float       alphaCutoff = 0.5f;
    bool        doubleSided = false;              // arka yüzler de çizilir (yaprak, kumaş)
    bool        unlit = false;                    // ışıktan etkilenmez
    glm::vec2   uvScale = { 1.f, 1.f };           // doku tekrarı
    glm::vec2   uvOffset = { 0.f, 0.f };
    SamplerFilter filter = SamplerFilter::Linear;
    TextureWrap   wrap = TextureWrap::Repeat;
    bool        castShadows = true;
    bool        receiveShadows = true;

    // ── Çalışma zamanı (serileştirilmez): yüklenen dokular ───────────────
    // Çizici yolu değişen dokuyu kendisi yeniden yükler (script yolu
    // değiştirse de görünür).
    struct LoadedTexture { std::string path; unsigned int id = 0; };
    LoadedTexture loaded[4];   // MaterialSlot3D sırası
};

// ─── 3D kamera (Godot Camera3D) ────────────────────────────────────────────
//  Nesnenin yerel -Z yönüne bakar, +Y yukarıdır. Perspektif ya da ortografik
//  (izometrik ve 2.5D görünümler). Sahnede birden çok 3D kamera olabilir;
//  "primary" olan çizer. Takip: followTag verilirse o ad/gruptaki nesne
//  followOffset uzaklığından izlenir (ve istenirse ona bakılır).
enum class Projection3D : std::uint8_t { Perspective = 0, Orthographic };
struct Camera3DComponent {
    Projection3D projection = Projection3D::Perspective;
    float fov = 60.f;          // dikey görüş açısı (derece)
    float orthoSize = 10.f;    // ortografik: görünen yükseklik (metre)
    float nearPlane = 0.1f;
    float farPlane = 500.f;
    bool  primary = true;

    std::string followTag;                        // boş: takip yok
    glm::vec3   followOffset = { 0.f, 3.f, 6.f }; // hedefe göre (dünya ekseninde)
    float       followSmoothing = 0.15f;          // saniye; 0 = anında
    bool        lookAtTarget = true;              // takipte hedefe bak

    // ── Sarsıntı (çalışma zamanı; serileştirilmez) ───────────────────────
    float     shakeStrength = 0.f;   // metre genlik
    float     shakeTimer = 0.f;
    float     shakeDuration = 0.f;
    glm::vec3 shakeOffset = { 0.f, 0.f, 0.f };

    void shake(float strength, float duration) {
        if (strength <= 0.f || duration <= 0.f) return;
        if (strength >= shakeStrength || shakeTimer <= 0.f) {
            shakeStrength = strength;
            shakeDuration = duration;
            shakeTimer = duration;
        }
    }

    // GL kuralında izdüşüm (kırpma z ∈ [-w, w]); aspect = genişlik / yükseklik.
    glm::mat4 projectionMatrix(float aspect) const {
        const float a = aspect > 1e-6f ? aspect : 1.f;
        const float n = nearPlane > 1e-4f ? nearPlane : 1e-4f;
        const float f = farPlane > n + 1e-3f ? farPlane : n + 1e-3f;
        if (projection == Projection3D::Orthographic) {
            const float h = (orthoSize > 1e-4f ? orthoSize : 1e-4f) * 0.5f;
            return glm::ortho(-h * a, h * a, -h, h, n, f);
        }
        const float fovDeg = fov < 1.f ? 1.f : (fov > 179.f ? 179.f : fov);
        return glm::perspective(glm::radians(fovDeg), a, n, f);
    }
};

// ─── 3D ışık (Godot DirectionalLight3D / OmniLight3D / SpotLight3D) ────────
//  Yönlü ışık (güneş) nesnenin -Z yönünde parlar, konumu önemsizdir. Nokta
//  ışık her yöne range metreye kadar, spot ışık -Z yönünde spotAngle yarım
//  açılı bir koni içinde. Gölge: castShadows açık ilk yönlü ışık gölge
//  haritası kullanır (ayarları sahnenin 3D ortamında).
struct Light3DComponent {
    LightType3D type = LightType3D::Directional;
    glm::vec3   color = { 1.f, 1.f, 1.f };   // sRGB
    float       intensity = 1.f;
    float       range = 10.f;                // nokta/spot: etki uzaklığı (metre)
    float       spotAngle = 35.f;            // spot: dış yarım açı (derece)
    float       spotBlend = 0.2f;            // spot: kenar yumuşaklığı (0 keskin .. 1)
    bool        castShadows = false;
    // Nokta/spot: ışığı taşıyan nesne (ışığın ebeveyni ve onun altındakiler) bu
    // ışığın gölgesini düşürmez (elde tutulan fener, lamba gövdesi).
    bool        shadowIgnoresParent = false;
    bool        enabled = true;
};

// ─── 3D sprite (Godot Sprite3D) — 2.5D için ────────────────────────────────
//  Nesnedeki Sprite bileşenini (doku, renk, boyut, UV, çevirme ve sprite
//  animasyonu) 2D katmanında değil 3D dünyada, nesnenin dönüşümüyle çizer.
//  Boyut piksel × pixelSize metredir. Billboard: kameraya dönük (tam) ya da
//  yalnız dikey eksende dönen (karakterler, ağaçlar). offset piksel cinsinden
//  merkez kaymasıdır (ör. ayaklar zeminde dursun diye y = boy/2).
enum class Billboard3D : std::uint8_t { None = 0, Full, AxisY };
struct Sprite3DComponent {
    Billboard3D billboard = Billboard3D::None;
    float       pixelSize = 0.01f;
    glm::vec2   offset = { 0.f, 0.f };
    bool        shaded = false;              // ışıktan etkilenir
    AlphaMode3D alphaMode = AlphaMode3D::Cutout;
    float       alphaCutoff = 0.5f;
    bool        doubleSided = true;
    bool        castShadows = false;
};

// ─── 3D parçacık yayıcı (Godot CPUParticles3D) ──────────────────────────────
//  Parçacıklar işlemcide ilerler ve kameraya dönük dörtgenler olarak çizilir
//  (bir yayıcı bir çizim). Yön: yayıcının yerel `direction` ekseni çevresinde
//  `spread` derecelik koni (180: her yöne). Çıkış: nokta, küre (yarıçap) ya da
//  kutu (boyut); yayıcının dönüşümüyle. Boyut ve renk ömür boyunca baştan sona
//  doğrusal geçer. Görsel boşsa yumuşak kenarlı yuvarlak bir nokta çizilir.
//  Dünya uzayında (varsayılan) doğan parçacık yayıcı kaysa da yerinde kalır
//  (iz bırakır); kapalıysa yayıcının konumuyla birlikte taşınır.
enum class EmitShape3D : std::uint8_t { Point = 0, Sphere, Box };
struct ParticleEmitter3DComponent {
    bool        emitting = true;
    float       rate = 30.f;                  // parçacık / saniye
    int         maxParticles = 256;
    float       lifeMin = 0.8f, lifeMax = 1.6f;   // saniye
    EmitShape3D shape = EmitShape3D::Point;
    float       radius = 0.25f;               // küre (metre)
    glm::vec3   boxSize = { 1.f, 1.f, 1.f };  // kutu (metre)
    glm::vec3   direction = { 0.f, 1.f, 0.f };// yerel
    float       spread = 20.f;                // derece (0 tek yön .. 180 her yön)
    float       speedMin = 1.f, speedMax = 2.f;   // m/sn
    glm::vec3   gravity = { 0.f, -1.f, 0.f }; // m/sn² (dünya)
    float       drag = 0.f;                   // hız sönümü (1/sn)
    float       sizeStart = 0.2f, sizeEnd = 0.f;  // metre
    glm::vec4   colorStart = { 1.f, 0.8f, 0.3f, 1.f };   // sRGB + alfa
    glm::vec4   colorEnd = { 1.f, 0.3f, 0.1f, 0.f };
    std::string texturePath;                  // boş: yumuşak yuvarlak nokta
    bool        additive = true;              // toplama (ateş, kıvılcım); kapalıysa saydam karışım
    bool        lit = false;                  // ışıklardan etkilenir (duman, toz)
    bool        worldSpace = true;
    bool        preview = true;               // editörde düzenlerken canlı
    bool        autoDestroy = false;          // oyunda yayma kapalı ve havuz boşsa nesne silinir

    // ── Çalışma anı (kaydedilmez) ──
    struct Particle {
        glm::vec3 pos{ 0.f };      // worldSpace: dünya; değilse yayıcıya göre (dünya yönünde)
        glm::vec3 vel{ 0.f };
        float     life = 0.f, maxLife = 1.f;
    };
    std::vector<Particle> pool;
    float        emitAccum = 0.f;
    bool         hasEmitted = false;
    glm::vec3    origin{ 0.f };    // son karedeki yayıcı konumu (dünya)
    std::string  loadedPath;       // textureID'nin yolu
    unsigned int textureID = 0;
};

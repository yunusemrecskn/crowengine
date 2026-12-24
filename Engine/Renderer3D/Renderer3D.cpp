#include "Renderer3D/Renderer3D.h"
#include "Renderer3D/FrameBudget.h"
#include "Renderer3D/LightClusters.h"
#include "Renderer3D/LightProbes.h"
#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/ModelPose.h"
#include "Renderer3D/PhysicalSky.h"
#include "Renderer3D/SkyPanorama.h"
#include "Systems/Animation3D.h"
#include "Renderer/Renderer2D.h"
#include "Assets/AssetManager.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/Transform3D.h"
#include "RHI/GraphicsDevice.h"
#include "Core/Log.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace {

float srgbToLinear(float c) { return std::pow(std::max(c, 0.f), 2.2f); }
glm::vec3 srgbToLinear(const glm::vec3& c) { return { srgbToLinear(c.r), srgbToLinear(c.g), srgbToLinear(c.b) }; }

// ACES (Narkowicz) yaklaşımının tersi: ekranda D (sRGB) görünecek doğrusal değer.
// Sis rengi tonu eşlenmiş sahneyle aynı görünsün diye kullanılır.
float inverseAces(float y) {
    y = std::clamp(y, 0.f, 0.995f);
    const float a = 2.43f * y - 2.51f, b = 0.59f * y - 0.03f, c = 0.14f * y;
    const float disc = std::max(b * b - 4.f * a * c, 0.f);
    return std::max((-b - std::sqrt(disc)) / (2.f * a), 0.f);
}

glm::vec3 displayToScene(const glm::vec3& srgb, const Environment3DSettings& env) {
    const glm::vec3 lin = srgbToLinear(glm::clamp(srgb, 0.f, 1.f));
    const float exposure = std::max(env.exposure, 1e-3f);
    if (env.toneMap == ToneMap3D::ACES)
        return glm::vec3(inverseAces(lin.r), inverseAces(lin.g), inverseAces(lin.b)) / exposure;
    return lin / exposure;
}

// HDR çıkışında ekranda srgb görünecek değer (tone3d.glsl displayToHdr):
// arka plan rengi HDR hedefe bununla temizlenir.
glm::vec3 displayToHdr(const glm::vec3& srgb, const Environment3DSettings& env) {
    const glm::vec3 lin = srgbToLinear(srgb);
    if (env.toneMap != ToneMap3D::ACES) return lin;
    glm::vec3 out;
    for (int c = 0; c < 3; ++c) {
        const float y = std::clamp(lin[c], 0.f, 1.f);
        const float a = 2.43f * y - 2.51f, b = 0.59f * y - 0.03f;
        out[c] = (-b - std::sqrt(std::max(b * b - 4.f * a * (0.14f * y), 0.f))) / (2.f * a);
    }
    return out;
}

// ── Görüş alanı (GL kırpma kuralı) ─────────────────────────────────────────
struct Frustum {
    glm::vec4 planes[6];
    explicit Frustum(const glm::mat4& m) {
        const glm::vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]);
        const glm::vec4 r1(m[0][1], m[1][1], m[2][1], m[3][1]);
        const glm::vec4 r2(m[0][2], m[1][2], m[2][2], m[3][2]);
        const glm::vec4 r3(m[0][3], m[1][3], m[2][3], m[3][3]);
        planes[0] = r3 + r0; planes[1] = r3 - r0;
        planes[2] = r3 + r1; planes[3] = r3 - r1;
        planes[4] = r3 + r2; planes[5] = r3 - r2;
        for (glm::vec4& p : planes) {
            const float len = glm::length(glm::vec3(p));
            if (len > 1e-12f) p /= len;
        }
    }
    bool intersects(const Bounds3D& b) const {
        if (!b.valid()) return false;
        for (const glm::vec4& p : planes) {
            const glm::vec3 v(p.x >= 0.f ? b.max.x : b.min.x, p.y >= 0.f ? b.max.y : b.min.y,
                              p.z >= 0.f ? b.max.z : b.min.z);
            if (glm::dot(glm::vec3(p), v) + p.w < 0.f) return false;
        }
        return true;
    }
    bool intersectsSphere(const glm::vec3& c, float r) const {
        for (const glm::vec4& p : planes)
            if (glm::dot(glm::vec3(p), c) + p.w < -r) return false;
        return true;
    }
};

// ── Ebeveyn zinciri: dünya matrisleri (kare içinde önbellekli) ─────────────
entt::entity parentOf(const entt::registry& reg, entt::entity e) {
    const auto* rel = reg.try_get<RelationshipComponent>(e);
    return rel && rel->parent != entt::null && reg.valid(rel->parent) ? rel->parent : entt::null;
}

struct WorldCache {
    const entt::registry& reg;
    std::unordered_map<entt::entity, glm::mat4> cache;
    explicit WorldCache(const entt::registry& r) : reg(r) {}
    glm::mat4 local(entt::entity e) const {
        const auto* t = reg.try_get<TransformComponent>(e);
        return t ? t->getMatrix() : glm::mat4(1.f);
    }
    glm::mat4 get(entt::entity e, int depth = 0) {
        const entt::entity parent = parentOf(reg, e);
        if (parent == entt::null || depth > 256) return local(e);
        const auto it = cache.find(parent);
        const glm::mat4 parentWorld = it != cache.end() ? it->second : (cache[parent] = get(parent, depth + 1));
        return parentWorld * local(e);
    }
};

// ── Çizim listesi ─────────────────────────────────────────────────────────
struct DrawItem {
    Mesh3DDraw draw;
    entt::entity entity = entt::null;
    Bounds3D   bounds;      // dünya uzayında
    float      depth = 0.f; // kameraya uzaklık (sıralama)
    bool       visible = true;
    bool       transparent = false;
    bool       castShadow = false;
    bool       rayGeometry = false;
    // Kopyalı çizim grubu (sıralama anahtarları, çizimler toplandıktan sonra):
    // derinlik geçişleri yalnız mesh aralığına ve ayıklamaya, ana geçiş ayrıca
    // dokulara ve duruma bakar. Kova: uzaklığın log2'si (kaba önden arkaya).
    std::uint64_t depthKey = 0;
    std::uint64_t colorKey = 0;
    std::uint32_t bucket = 0;
};

// ── Kopyalı çizim (instancing) ───────────────────────────────────────────
//  Sıralı listede art arda gelen ve aynı gruba giren çizimler tek çağrıda
//  gönderilir (en çok RHI::kMaxInstances3D kopya); her kopyanın nesne bloğu
//  (dönüşüm, renk, materyal) kendinedir. Kapalıyken (CROWENGINE_INSTANCING=0
//  ya da setInstancing(false)) aynı sırayla tek tek çizilir: iki yolun
//  görüntüsü birebir aynıdır.
bool s_instancing = [] {
    const char* value = std::getenv("CROWENGINE_INSTANCING");
    return !(value && value[0] == '0');
}();

std::uint64_t mixKey(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
}

std::uint64_t batchKey(const Mesh3DDraw& d, bool depthOnly) {
    std::uint64_t h = mixKey(0, d.mesh);
    h = mixKey(h, (static_cast<std::uint64_t>(d.firstIndex) << 32) | d.indexCount);
    h = mixKey(h, static_cast<std::uint64_t>(d.cull));
    if (depthOnly) return h;
    for (TextureHandle t : d.textures) h = mixKey(h, t);
    return mixKey(h, static_cast<std::uint64_t>(d.sampler) | (static_cast<std::uint64_t>(d.blend) << 8) |
                         (d.depthWrite ? 1ull << 16 : 0ull) | (d.depthTest ? 1ull << 17 : 0ull));
}

// Anahtar yalnız sıralar; birleştirme kararı burada, alan alan verilir
// (anahtar çakışması yanlış çizime yol açamaz). Giydirmeli ve akıtılmış
// köşeli çizimler tek başına gider.
bool sameBatch(const Mesh3DDraw& a, const Mesh3DDraw& b, bool depthOnly) {
    if (a.skin || b.skin || a.vertexStream || b.vertexStream) return false;
    if (a.mesh != b.mesh || a.firstIndex != b.firstIndex || a.indexCount != b.indexCount || a.cull != b.cull)
        return false;
    if (depthOnly) return true;
    return a.blend == b.blend && a.depthWrite == b.depthWrite && a.depthTest == b.depthTest &&
           a.sampler == b.sampler && std::equal(std::begin(a.textures), std::end(a.textures), std::begin(b.textures));
}

// Geçişin sonunda, end3D'den önce flush() çağrılmalıdır (yıkıcı çizmez).
// Kopya blokları ortak dizidedir: aynı anda tek Batcher kullanılır.
class Batcher {
public:
    Batcher(GraphicsDevice& dev, bool depthOnly) : m_dev(dev), m_depthOnly(depthOnly) {}
    void add(const Mesh3DDraw& d) {
        if (m_count && (!s_instancing || m_count == RHI::kMaxInstances3D || !sameBatch(m_head, d, m_depthOnly)))
            flush();
        if (m_count == 0) m_head = d;
        s_objects[m_count++] = d.object;
    }
    void flush() {
        if (m_count == 0) return;
        if (m_count == 1) m_dev.drawMesh3D(m_head);
        else m_dev.drawMesh3DInstanced(m_head, s_objects, m_count);
        ++m_calls;
        m_count = 0;
    }
    int calls() const { return m_calls; }

private:
    static inline Object3DUniforms s_objects[RHI::kMaxInstances3D];
    GraphicsDevice& m_dev;
    Mesh3DDraw m_head;
    std::uint32_t m_count = 0;
    int m_calls = 0;
    bool m_depthOnly;
};

// HDR hattının ara hedefleri (hepsi RGBA16F).
struct HdrLevel {
    int width = 0, height = 0;
    RenderTargetHandle target = kDefaultRenderTarget;
    RenderTargetHandle up = kDefaultRenderTarget;   // bloom: büyütme (son düzeyde yok)
};
constexpr int kMaxBloomLevels = 6;

struct PooledTarget {
    int width = 0, height = 0;
    RenderTargetHandle handle = kDefaultRenderTarget;
    bool floatColor = false;          // renk RGBA16F (HDR hattı bunu ister)
    std::uint64_t lastUse = 0;
    // Ekran uzayı geçişleri (ilk gerektiğinde kurulur): derinlik ön geçişi,
    // ortam gölgesi (ham, bulanık) ve hacimsel ışık (yürüyüş, bulanık; RGBA16F).
    // Kurulamayan bu boyda yeniden denenmez.
    RenderTargetHandle depth = kDefaultRenderTarget;
    RenderTargetHandle occlusion[2] = { kDefaultRenderTarget, kDefaultRenderTarget };
    RenderTargetHandle volumetric[2] = { kDefaultRenderTarget, kDefaultRenderTarget };
    bool depthFailed = false, occlusionFailed = false, volumetricFailed = false;
    bool depthVelocity = false;    // depth hız ekli (createVelocityTarget; TAA)
    bool velocityFailed = false;
    // HDR hattı (ilk gerektiğinde kurulur): ton eşlenmiş renk, bloom düzeyleri
    // (1/2 … 1/64) ve parlaklık özeti (her düzey 1/4, 1 × 1'e kadar). Göz
    // uyumunun kendisi görüş başınadır (ViewState).
    RenderTargetHandle resolved = kDefaultRenderTarget;
    std::vector<HdrLevel> bloom;
    std::vector<HdrLevel> luminance;
    bool hdrFailed = false;
};

// Kamera oynadığında gölge haritası da hareket etmek zorunda değil. Önceki
// izdüşüm, yeni dilimin tamamını (karışım bandı dahil), filtreyi ve ışık
// yönündeki görünmeyen düşürenler için ayrılan mesafeyi kapsamalı. Ortografik
// bir kutuda sekiz köşeyi sınamak tüm dışbükey dilim için yeterli.
struct CascadeAnchor {
    glm::mat4 view{ 1.f }, vp{ 1.f };
    glm::vec3 center{ 0.f }, direction{ 0.f };
    float radius = 0.f;
    int size = 0;

    bool contains(const glm::vec3 (&corners)[8], const glm::vec3& next, float margin, float back) const {
        if (glm::length(next - center) > 0.1f * radius) return false;
        const float edge = 1.f - margin / radius;
        const float depth = 2.f / (2.f * radius + back);
        for (const auto& corner : corners) {
            const glm::vec4 p = vp * glm::vec4(corner, 1.f);
            if (!(std::abs(p.x) <= edge && std::abs(p.y) <= edge &&
                  p.z >= -1.f + (margin + back) * depth && p.z <= 1.f - margin * depth)) return false;
        }
        return true;
    }
};

// Görüş başına durum: göz uyumu (otomatik pozlama) ve TAA geçmişi. Hedefin
// boyuna değil görüşe (sahne + Options::exposureView) bağlıdır. Aynı boydaki
// iki görüş (editörün sahne ve oyun görünümü, bölünmüş ekran) birbirinin
// pozlamasını ya da geçmişini çekmez; panelin boyu değişince uyum sıfırlanmaz
// (geçmiş yeni boyda yeniden başlar).
struct ViewState {
    Renderer3D::FrameBudget budget;
    std::array<CascadeAnchor, RHI::kMaxShadowCascades> anchors{};
    int anchorCount = 0;
    std::uint64_t scene = 0;          // Scene::serial (adres yeniden kullanılabilir)
    std::uint32_t view = 0;
    // 1 × 1 uyum hedefleri: biri okunurken öteki yazılır (ilk gerektiğinde).
    RenderTargetHandle adapt[2] = { kDefaultRenderTarget, kDefaultRenderTarget };
    int  current = 0;                 // son yazılan uyum hedefi
    std::uint64_t lastSeen = 0;       // bu görüşün son çizimi (s_renderCount)
    std::uint64_t previousSeen = 0;   // ondan bir önceki
    std::uint64_t adaptRender = 0;    // uyumun son güncellendiği çizim (0: hiç)
    std::chrono::steady_clock::time_point adaptTime{};
    bool failed = false;
    // TAA geçmişi (RGBA16F, görüşün boyunda): biri okunurken öteki yazılır.
    // Geçmiş yalnız bu görüşün bir önceki çiziminde yazıldıysa kullanılır.
    RenderTargetHandle history[2] = { kDefaultRenderTarget, kDefaultRenderTarget };
    int  historyWidth = 0, historyHeight = 0;
    int  historyCurrent = 0;          // son yazılan geçmiş
    std::uint64_t historyRender = 0;  // geçmişin son yazıldığı çizim (0: hiç)
    std::uint32_t historyFrames = 0;  // geçmişte biriken kare sayısı
    bool historyFailed = false;       // bu boyda kurulamadı
    std::uint32_t jitterIndex = 0;    // titreme dizisindeki sıra
    // Geçmişin yazıldığı çizimin titremesiz viewProj'u ve yalnız dönüşlü
    // izdüşümü (P · R; gök piksellerinin taşınması).
    glm::mat4 previousViewProj{ 1.f };
    glm::mat4 previousRotation{ 1.f };
    // O çizimin model matrisleri (hız): anahtar nesne + nesnedeki çizim
    // sırası, çizim sırasıyla. Sıra tutmazsa anahtar dizini bir kez kurulur.
    std::vector<std::uint64_t> motionKeys;
    std::vector<glm::mat4> motionModels;
    std::unordered_map<std::uint64_t, std::uint32_t> motionIndex;
    bool motionIndexed = false;
    // Ekran uzayı yansımalarının kaynağı: görüşün son karesinin HDR sahne
    // rengi (TAA'dan sonra, ton eşlemeden önce; mip zincirli, görüşün
    // boyunda), o karenin titremesiz viewProj'u ve pozlaması. Yalnız bu
    // görüşün bir önceki çiziminde yazıldıysa okunur.
    RenderTargetHandle reflection = kDefaultRenderTarget;
    int  reflectionWidth = 0, reflectionHeight = 0;
    std::uint64_t reflectionRender = 0;   // kaynağın yazıldığı çizim (0: hiç)
    glm::mat4 reflectionViewProj{ 1.f };
    float reflectionExposure = 1.f;
    bool reflectionFailed = false;        // bu boyda kurulamadı
};

GraphicsDevice*            s_device = nullptr;
std::vector<PooledTarget>  s_targets;
std::vector<ViewState>     s_views;
RenderTargetHandle         s_shadowTarget = kDefaultRenderTarget;
int                        s_shadowSize = 0;
int                        s_shadowFailedSize = 0;   // kurulamayan en küçük güneş gölgesi boyu (bu ve büyüğü denenmez)
RenderTargetHandle         s_localShadowTarget = kDefaultRenderTarget;   // nokta/spot gölge atlası
int                        s_localShadowSize = 0;
std::uint64_t              s_renderCount = 0;
Renderer3D::Stats          s_stats;
bool                       s_clusteredLights = true;
Lights3DUniforms           s_clusters;      // ana geçişin kümelenmiş ışıkları
std::vector<Light3DGPU>    s_localLights;   // kümelenecek nokta/spot ışıklar
std::vector<DrawItem>      s_items;
std::vector<RayInstance3D> s_rayInstances;
LightProbes::Models        s_probeModels;
std::vector<Light3DGPU>    s_probeLights;
std::vector<std::uint32_t> s_order;
// TAA hızı: s_items'ın önceki karedeki model matrisleri (aynı sırayla) ve
// görüşe yazılacak bu karenin anahtarları/matrisleri.
std::vector<glm::mat4>     s_previousModels;
std::vector<std::uint64_t> s_motionKeys;
std::vector<glm::mat4>     s_motionModels;

// Çizimlerin önceki karedeki model matrisleri (s_previousModels) ve bu
// karenin kaydı (görüşe). Anahtar: nesne + nesnedeki çizim sırası. Çizimler
// genelde her karede aynı sırada toplanır: önce aynı sıradaki kayda bakılır,
// tutmazsa bir kerelik anahtar dizini kurulur. Bulunamayan (yeni) çizim ve
// süreksiz görüş (geçmiş yok) hareketsiz sayılır. Dönüş: görünen opak
// çizimlerden hareket edenlerin sayısı.
int previousModels(ViewState& v, bool continuous) {
    s_previousModels.resize(s_items.size());
    s_motionKeys.clear();
    s_motionModels.clear();
    int moving = 0;
    entt::entity last = entt::null;
    std::uint64_t ordinal = 0;
    for (std::size_t i = 0; i < s_items.size(); ++i) {
        const DrawItem& item = s_items[i];
        ordinal = item.entity == last ? ordinal + 1 : 0;
        last = item.entity;
        const std::uint64_t key = (static_cast<std::uint64_t>(entt::to_integral(item.entity)) << 24) | ordinal;
        const glm::mat4& model = item.draw.object.model;
        const glm::mat4* previous = &model;
        if (continuous) {
            if (i < v.motionKeys.size() && v.motionKeys[i] == key) {
                previous = &v.motionModels[i];
            } else {
                if (!v.motionIndexed) {
                    v.motionIndex.clear();
                    for (std::uint32_t k = 0; k < v.motionKeys.size(); ++k) v.motionIndex.emplace(v.motionKeys[k], k);
                    v.motionIndexed = true;
                }
                const auto it = v.motionIndex.find(key);
                if (it != v.motionIndex.end()) previous = &v.motionModels[it->second];
            }
        }
        s_previousModels[i] = *previous;
        if (item.visible && !item.transparent && *previous != model) ++moving;
        s_motionKeys.push_back(key);
        s_motionModels.push_back(model);
    }
    std::swap(v.motionKeys, s_motionKeys);
    std::swap(v.motionModels, s_motionModels);
    v.motionIndex.clear();
    v.motionIndexed = false;
    return moving;
}

// Sıralama: büyük DrawItem'lara dokunmadan sıkışık (anahtar, uzaklık, sıra)
// üçlüleri. Sıra numarası son ölçüttür: sonuç her karede aynıdır.
struct SortEntry {
    std::uint64_t key;
    std::uint32_t depth;   // sıralanabilir float bitleri
    std::uint32_t index;
    bool operator==(const SortEntry& o) const {
        return key == o.key && depth == o.depth && index == o.index;
    }
    bool operator<(const SortEntry& o) const {
        if (key != o.key) return key < o.key;
        if (depth != o.depth) return depth < o.depth;
        return index < o.index;
    }
};
std::vector<SortEntry> s_sort;

std::uint32_t depthBits(float d) {
    std::uint32_t u;
    std::memcpy(&u, &d, sizeof(u));
    return (u & 0x80000000u) ? ~u : (u | 0x80000000u);
}

// Durağan kamera ve malzemelerde üç kez O(n log n) sıralama yerine doğrusal
// karşılaştırma. Yalnız sıra saklanır, çizim verisi her zaman yeni kareden gelir.
struct DrawOrder {
    std::vector<SortEntry> input;
    std::vector<std::uint32_t> order;
    const std::vector<std::uint32_t>& sorted() {
        if (s_sort != input) {
            input = s_sort;
            std::sort(s_sort.begin(), s_sort.end());
            order.clear();
            for (const SortEntry& e : s_sort) order.push_back(e.index);
        }
        return order;
    }
};
DrawOrder s_shadowOrder, s_depthOrder, s_colorOrder;

// Gölge geçişi yalnız konum ve yüz ayıklama okur. Tampon tanıtıcıları
// yeniden kullanılmaz (ResourceSlots). Bir atlasın bütün karoları aynı
// temizliği paylaşır, bu yüzden tek değişiklikte o atlas tümüyle yenilenir.
// Güneş ve yerel ışık atlasları birbirinden bağımsızdır.
bool s_shadowCache = true;
class ShadowAtlas {
    struct Tile {
        glm::mat4 view, viewProj;
        std::size_t end;
    };
    struct Caster {
        glm::mat4 model;
        MeshHandle mesh;
        std::uint32_t first, count;
        CullMode3D cull;
        bool matches(const Mesh3DDraw& d) const {
            return mesh == d.mesh && first == d.firstIndex && count == d.indexCount && cull == d.cull &&
                   model == d.object.model;
        }
    };
    std::array<Tile, RHI::kMaxLocalShadowTiles> tiles{};
    std::vector<std::uint32_t> indices;
    std::vector<Caster> saved;
    RenderTargetHandle previous = kDefaultRenderTarget;
    int tileCount = 0, lastCount = 0, grid = 0, tileSize = 0;
    bool reusable = false, unchanged = false;

public:
    void invalidate() { previous = kDefaultRenderTarget; }

    void begin(RenderTargetHandle target, int columns, int size) {
        unchanged = s_shadowCache && target == previous && grid == columns && tileSize == size;
        invalidate();
        reusable = s_shadowCache;
        grid = columns;
        tileSize = size;
        tileCount = 0;
        indices.clear();
    }

    void addTile(const glm::mat4& view, const glm::mat4& vp, const std::vector<std::uint32_t>& casters,
                 const std::vector<char>* excluded = nullptr) {
        const Frustum frustum(vp);
        for (std::uint32_t i : casters) {
            const DrawItem& item = s_items[i];
            if ((excluded && (*excluded)[i]) || !frustum.intersects(item.bounds)) continue;
            // Dinamik tampon kimlikleri yalnız bu karede anlamlıdır. Giydirilmiş
            // ya da akıtılan tek bir geometri bile atlası değişken yapar.
            if (item.draw.skin || item.draw.vertexStream) reusable = false;
            indices.push_back(i);
        }
        Tile& tile = tiles[static_cast<size_t>(tileCount)];
        unchanged = unchanged && tileCount < lastCount && tile.viewProj == vp && tile.end == indices.size();
        tile = { view, vp, indices.size() };
        ++tileCount;
    }

    bool submit(GraphicsDevice& dev, RenderTargetHandle target) {
        // İçerik kesin eşitlikle sınanır. Kamera sabit olsa bile görüş alanı
        // dışındaki gölge düşürenler, hiyerarşi ve model değişimi hesaba katılır.
        if (reusable && unchanged && tileCount == lastCount && indices.size() == saved.size() &&
            std::equal(saved.begin(), saved.end(), indices.begin(), [](const Caster& a, std::uint32_t i) {
                return a.matches(s_items[i].draw);
            })) {
            previous = target;
            s_stats.cachedShadowDraws += static_cast<int>(indices.size());
            return true;
        }
        saved.clear();
        dev.bindRenderTarget(target);
        dev.clear(1.f, 1.f, 1.f, 1.f);
        std::size_t cursor = 0;
        for (int i = 0; i < tileCount; ++i) {
            const Tile& tile = tiles[static_cast<size_t>(i)];
            dev.setViewport((i % grid) * tileSize, (i / grid) * tileSize, tileSize, tileSize);
            Frame3DUniforms frame;
            frame.viewProj = tile.viewProj;
            frame.view = tile.view;
            dev.begin3D(frame, kDefaultRenderTarget);
            Batcher batch(dev, true);
            for (; cursor < tile.end; ++cursor) {
                Mesh3DDraw d = s_items[indices[cursor]].draw;
                d.blend = Blend3D::Opaque;
                d.depthWrite = d.depthTest = true;
                batch.add(d);
                if (reusable) saved.push_back({ d.object.model, d.mesh, d.firstIndex, d.indexCount, d.cull });
            }
            batch.flush();
            s_stats.drawCalls += batch.calls();
            dev.end3D();
        }
        s_stats.shadowDraws += static_cast<int>(indices.size());
        lastCount = tileCount;
        if (reusable && !dev.hasDeviceError()) previous = target;
        return false;
    }
};
ShadowAtlas s_sunAtlas, s_localAtlas;
// 3D parçacıklar: ortak indeks mesh'i (dörtgen başına 6 indeks; köşeler akıştan),
// varsayılan yumuşak nokta dokusu ve karenin köşe tamponu.
constexpr std::uint32_t    kParticleQuads = 4096;
MeshHandle                 s_particleQuads = kInvalidMesh;
TextureHandle              s_softDot = kInvalidTexture;
std::vector<Vertex3D>      s_particleVertices;
std::vector<std::pair<float, std::uint32_t>> s_particleOrder;

void releaseTargets(GraphicsDevice& dev, RenderTargetHandle* handles, int count) {
    for (int i = 0; i < count; ++i) {
        if (handles[i]) dev.destroyRenderTarget(handles[i]);
        handles[i] = kDefaultRenderTarget;
    }
}

void releaseScreenTargets(GraphicsDevice& dev, PooledTarget& t) {
    releaseTargets(dev, &t.depth, 1);
    releaseTargets(dev, t.occlusion, 2);
    releaseTargets(dev, t.volumetric, 2);
}

void releaseHdrTargets(GraphicsDevice& dev, PooledTarget& t) {
    auto drop = [&](RenderTargetHandle& h) {
        if (h) dev.destroyRenderTarget(h);
        h = kDefaultRenderTarget;
    };
    drop(t.resolved);
    for (HdrLevel& l : t.bloom) { drop(l.target); drop(l.up); }
    for (HdrLevel& l : t.luminance) drop(l.target);
    t.bloom.clear();
    t.luminance.clear();
}

void releaseView(GraphicsDevice& dev, ViewState& e) {
    for (RenderTargetHandle& h : e.adapt) {
        if (h) dev.destroyRenderTarget(h);
        h = kDefaultRenderTarget;
    }
    e.adaptRender = 0;
    for (RenderTargetHandle& h : e.history) {
        if (h) dev.destroyRenderTarget(h);
        h = kDefaultRenderTarget;
    }
    e.historyRender = 0;
    e.historyWidth = e.historyHeight = 0;
    if (e.reflection) dev.destroyRenderTarget(e.reflection);
    e.reflection = kDefaultRenderTarget;
    e.reflectionRender = 0;
    e.reflectionWidth = e.reflectionHeight = 0;
    e.motionKeys.clear();
    e.motionModels.clear();
    e.motionIndex.clear();
    e.motionIndexed = false;
}

// Görüşün uyum durumu (yoksa kurulur) ve bu çizimin kaydı. Uzun süredir
// çizilmeyen görüşler (kapanan sahne, geri alınan sahnenin eski kopyası, eski
// panel) her çizimde bırakılır: TAA geçmişi ve yansıma kaynağı tam boyda
// hedeflerdir, yeni bir görüşün gelmesini beklemez.
ViewState& touchView(GraphicsDevice& dev, const Scene& sceneRef, std::uint32_t view) {
    const std::uint64_t scene = sceneRef.serial();
    s_views.erase(std::remove_if(s_views.begin(), s_views.end(), [&](ViewState& e) {
        const bool stale = !(e.scene == scene && e.view == view) && s_renderCount - e.lastSeen > 240;
        if (stale) releaseView(dev, e);
        return stale;
    }), s_views.end());
    auto it = std::find_if(s_views.begin(), s_views.end(),
                           [&](const ViewState& e) { return e.scene == scene && e.view == view; });
    if (it == s_views.end()) {
        if (s_views.size() >= 8) {
            auto oldest = std::min_element(s_views.begin(), s_views.end(),
                                           [](const ViewState& a, const ViewState& b) { return a.lastSeen < b.lastSeen; });
            releaseView(dev, *oldest);
            s_views.erase(oldest);
        }
        ViewState e;
        e.scene = scene;
        e.view = view;
        s_views.push_back(e);
        it = s_views.end() - 1;
    }
    it->previousSeen = it->lastSeen;
    it->lastSeen = s_renderCount;
    return *it;
}

bool ensureExposureTargets(GraphicsDevice& dev, ViewState& e) {
    if (e.failed) return false;
    for (RenderTargetHandle& h : e.adapt)
        if (!h) h = dev.createRenderTarget(1, 1, RenderTargetFormat::RGBA16F);
    if (e.adapt[0] && e.adapt[1]) return true;
    releaseView(dev, e);
    e.failed = true;
    LOG_WARN("3D göz uyumu hedefleri kurulamadı: otomatik pozlama bu görüşte kapalı");
    return false;
}

void releaseTarget(GraphicsDevice& dev, PooledTarget& t) {
    if (t.handle) dev.destroyRenderTarget(t.handle);
    t.handle = kDefaultRenderTarget;
    releaseScreenTargets(dev, t);
    releaseHdrTargets(dev, t);
}

// Ortam gölgesi yarım çözünürlükte hesaplanır (her eksende 2 derinlik pikseline
// bir); ana geçiş onu çift doğrusal büyüterek okur.
constexpr int kOcclusionScale = 2;
// Hacimsel ışık da aynı seyreklikte; ışın başına adım (4 × 4 titreme ve
// bulanıklıkla düz bölgede 16 kat sık örneklenmiş gibi). 1080p'de adım başına
// ~0,04 ms (Apple M4).
constexpr int kVolumetricSteps = 16;
int occlusionExtent(int size) { return (size + kOcclusionScale - 1) / kOcclusionScale; }

// Ön geçişin derinlik hedefi (hedefle aynı boyda). velocity: hız ekli hedef
// (TAA). Hız ekli hedef düz derinlik için de kullanılır (hız yazılır ama
// okunmaz): aynı boyda TAA'lı ve TAA'sız görüşler hedefi her karede yeniden
// kurdurmaz.
bool ensureDepthTarget(GraphicsDevice& dev, PooledTarget& t, bool velocity) {
    if (t.depth && (t.depthVelocity || !velocity)) return true;
    bool& failed = velocity ? t.velocityFailed : t.depthFailed;
    if (failed) return false;
    releaseTargets(dev, &t.depth, 1);
    t.depth = velocity ? dev.createVelocityTarget(t.width, t.height) : dev.createDepthTarget(t.width, t.height);
    t.depthVelocity = velocity;
    if (t.depth) return true;
    failed = true;   // bu boyda: TAA FXAA'ya düşer; ortam gölgesi ve hacimsel ışık kapalı çizilir
    LOG_WARN("3D " << (velocity ? "hız" : "derinlik") << " ön geçişi hedefi kurulamadı (" << t.width << "x"
                   << t.height << ")");
    return false;
}

// ── TAA ──────────────────────────────────────────────────────────────────
// Titreme: Halton (2, 3) dizisinin 8 konumu (piksel içinde, merkeze göre
// −½..½). Yeni örneğin payı durağanda 0,04 (geçmiş ~25 karelik üstel
// ortalama; Unreal'ın varsayılanı): daha büyük pay kenarlarda titrer.
// Geçmiş sıfırdan başlayınca pay 1 / (n + 1): ilk kareler eşit ağırlıklı
// ortalamadır, görüntü 8 karede yakınsar. Hızlı harekette pay 0,2'ye çıkar
// (kare başına 32 piksel ve üstü): her karede yeniden örneklenen geçmiş
// bulanıklaşmaz. Kutu genişliği γ = 1 (Salvi 2016).
constexpr std::uint32_t kTaaSamples = 8;
constexpr float kTaaBlend = 0.04f;
constexpr float kTaaBlendMotion = 0.2f;
constexpr float kTaaMotionPixels = 32.f;
constexpr float kTaaClip = 1.f;

float halton(std::uint32_t index, std::uint32_t base) {
    float f = 1.f, r = 0.f;
    while (index > 0) {
        f /= static_cast<float>(base);
        r += f * static_cast<float>(index % base);
        index /= base;
    }
    return r;
}

// Görüşün geçmiş hedefleri (görüşün boyunda; boy değişince yeniden kurulur
// ve geçmiş sıfırlanır).
bool ensureHistory(GraphicsDevice& dev, ViewState& v, int width, int height) {
    if (v.historyWidth != width || v.historyHeight != height) {
        releaseTargets(dev, v.history, 2);
        v.historyWidth = width;
        v.historyHeight = height;
        v.historyRender = 0;
        v.historyFailed = false;
    }
    if (v.historyFailed) return false;
    for (RenderTargetHandle& h : v.history)
        if (!h) h = dev.createRenderTarget(width, height, RenderTargetFormat::RGBA16F);
    if (v.history[0] && v.history[1]) return true;
    releaseTargets(dev, v.history, 2);
    v.historyFailed = true;
    LOG_WARN("3D TAA geçmişi kurulamadı (" << width << "x" << height << "): bu görüşte FXAA");
    return false;
}

// ── Ekran uzayı yansımaları ──────────────────────────────────────────────
// Işın başına en çok adım (adım ekranda en az bir piksel; yüzey bulununca
// aralık 5 kez ikiye bölünür) ve ekranın kenarındaki sönme payı (UV).
constexpr float kReflectionSteps = 48.f;
constexpr float kReflectionEdge = 0.06f;

// Görüşün yansıma kaynağı (mip zincirli, görüşün boyunda; boy değişince
// yeniden kurulur, kaynak bir kare yok sayılır).
bool ensureReflection(GraphicsDevice& dev, ViewState& v, int width, int height) {
    if (v.reflectionWidth != width || v.reflectionHeight != height) {
        releaseTargets(dev, &v.reflection, 1);
        v.reflectionWidth = width;
        v.reflectionHeight = height;
        v.reflectionRender = 0;
        v.reflectionFailed = false;
    }
    if (v.reflectionFailed) return false;
    if (!v.reflection) v.reflection = dev.createMipRenderTarget(width, height, RenderTargetFormat::RGBA16F);
    if (v.reflection) return true;
    v.reflectionFailed = true;
    LOG_WARN("3D yansıma kaynağı kurulamadı (" << width << "x" << height << "): bu görüşte ekran uzayı yansıması yok");
    return false;
}

// İki seyrek hedef (ham ve bulanık sonuç); biri kurulamazsa ikisi de bırakılır.
bool ensurePair(GraphicsDevice& dev, PooledTarget& t, RenderTargetHandle (&pair)[2], bool& failed,
                RenderTargetFormat format, const char* what) {
    if (failed) return false;
    for (RenderTargetHandle& h : pair)
        if (!h) h = dev.createRenderTarget(occlusionExtent(t.width), occlusionExtent(t.height), format);
    if (pair[0] && pair[1]) return true;
    releaseTargets(dev, pair, 2);
    failed = true;
    LOG_WARN("3D " << what << " hedefleri kurulamadı (" << t.width << "x" << t.height << ")");
    return false;
}

// Bloom düzeyleri: yarım boydan başlayıp her biri bir öncekinin yarısı, en
// çok 6 (1/64); kısa kenarı 2 pikselden küçük düzey kurulmaz.
int bloomLevelCount(int width, int height) {
    int levels = 0;
    for (int w = width, h = height; levels < kMaxBloomLevels; ++levels) {
        w = (w + 1) / 2;
        h = (h + 1) / 2;
        if (std::min(w, h) < 2) break;
    }
    return levels;
}

// HDR hattının hedefleri (yalnız açık olan kısımlarınki). Biri kurulamazsa
// hepsi bırakılır ve bu boyda yeniden denenmez (sahne LDR çizilir).
bool ensureHdrTargets(GraphicsDevice& dev, PooledTarget& t, bool bloom, bool autoExposure) {
    if (!t.floatColor) {
        static bool warned = false;
        if (!warned) LOG_WARN("3D HDR hattı kapalı: kayan noktalı (RGBA16F) 3D hedefi kurulamadı");
        warned = true;
        return false;
    }
    if (t.hdrFailed) return false;
    bool ok = true;
    auto make = [&](RenderTargetHandle& h, int w, int hgt, RenderTargetFormat format = RenderTargetFormat::RGBA16F) {
        if (!h) h = dev.createRenderTarget(w, hgt, format);
        ok = ok && h;
    };
    // Çözülmüş görüntü ton eşlenmiş ve gamalıdır (çıkış gibi 8 bit yeter).
    make(t.resolved, t.width, t.height, RenderTargetFormat::RGBA8);
    if (bloom && t.bloom.empty()) {
        const int levels = bloomLevelCount(t.width, t.height);
        int w = t.width, h = t.height;
        for (int i = 0; i < levels; ++i) {
            HdrLevel level;
            level.width = w = (w + 1) / 2;
            level.height = h = (h + 1) / 2;
            make(level.target, w, h);
            if (i + 1 < levels) make(level.up, w, h);
            t.bloom.push_back(level);
        }
    }
    if (autoExposure && t.luminance.empty()) {
        int w = t.width, h = t.height;
        do {
            HdrLevel level;
            level.width = w = (w + 3) / 4;
            level.height = h = (h + 3) / 4;
            make(level.target, w, h);
            t.luminance.push_back(level);
        } while (w > 1 || h > 1);
    }
    if (ok) return true;
    releaseHdrTargets(dev, t);
    t.hdrFailed = true;
    LOG_WARN("3D HDR hattının hedefleri kurulamadı (" << t.width << "x" << t.height << "): bloom ve otomatik pozlama kapalı");
    return false;
}

glm::vec2 texelOf(int width, int height) {
    return { 1.f / static_cast<float>(width), 1.f / static_cast<float>(height) };
}

// HDR sahnesini (scene: doğrusal, pozlanmış, ön-çarpılmış; sahne hedefi ya da
// TAA'nın sonucu) ton eşleyip dest'e yazar:
//   1. Göz uyumu: log2 parlaklığın örtü ağırlıklı ortalaması 1 × 1'e indirilir;
//      hedef EV = log2(0.18) − ortalama, [en küçük, en büyük] aralığında; önceki
//      değerden ona EV uzayında üstel yaklaşılır (ilk çizimde doğrudan).
//   2. Bloom: 13 örnekli aşağı örnekleme zinciri (ilki Karis ortalamasıyla),
//      sonra küçükten büyüğe çadır büyütme, her düzey kendisiyle karışarak.
//   3. Resolve: karışım(sahne, bloom), 2^EV · telafi, ton eşleme, 2.2 üssü.
// premultiplied: dest'e bindirilir (saydam arka plan), değilse üzerine yazılır.
bool resolveHdr(GraphicsDevice& dev, PooledTarget& t, ViewState& ex, const Environment3DSettings& env,
                float deltaTime, TextureHandle scene, RenderTargetHandle dest, bool premultiplied) {
    bool ok = true;

    TextureHandle adapted = kInvalidTexture;
    if (env.autoExposure && !t.luminance.empty()) {
        const float key = std::log2(0.18f);
        const float evMin = std::min(env.exposureMin, env.exposureMax);
        const float evMax = std::max(env.exposureMin, env.exposureMax);
        ScreenPass3DDesc lum;
        lum.pass = ScreenPass3D::Luminance;
        TextureHandle source = scene;
        int sw = t.width, sh = t.height;
        for (std::size_t i = 0; ok && i < t.luminance.size(); ++i) {
            const HdrLevel& l = t.luminance[i];
            lum.source = source;
            lum.uniforms.texel = glm::vec4(texelOf(l.width, l.height), texelOf(sw, sh));
            // İlk düzey sahne renginden. log2 L, aralığın 1 EV dışında kırpılır:
            // siyah arka plan ya da güneş diski ortalamayı sınırsız çekmez.
            lum.uniforms.params[0] = glm::vec4(i == 0 ? 1.f : 0.f, key - evMax - 1.f, key - evMin + 1.f, 0.f);
            dev.bindRenderTarget(l.target);
            ok = dev.drawScreenPass3D(lum);
            source = dev.renderTargetTexture(l.target);
            sw = l.width;
            sh = l.height;
        }
        // Uyum yalnız bu görüşün bir önceki çiziminde de güncellendiyse sürer;
        // yoksa (ilk çizim, yeni açıldı) doğrudan hedefe atlanır.
        const auto now = std::chrono::steady_clock::now();
        const bool continuous = ex.adaptRender != 0 && ex.adaptRender == ex.previousSeen;
        float dt = deltaTime;
        if (dt < 0.f) dt = continuous ? std::min(std::chrono::duration<float>(now - ex.adaptTime).count(), 0.5f) : 0.f;
        const float rate = continuous ? 1.f - std::exp(-std::max(dt, 0.f) * std::max(env.adaptationSpeed, 0.f)) : 1.f;
        const int next = 1 - ex.current;
        ScreenPass3DDesc ad;
        ad.pass = ScreenPass3D::Adapt;
        ad.source = source;
        ad.aux[0] = continuous ? dev.renderTargetTexture(ex.adapt[ex.current]) : kInvalidTexture;
        ad.uniforms.params[0] = glm::vec4(key, evMin, evMax, rate);
        if (ok) {
            dev.bindRenderTarget(ex.adapt[next]);
            ok = dev.drawScreenPass3D(ad);
        }
        if (ok) {
            ex.current = next;
            ex.adaptRender = s_renderCount;
            ex.adaptTime = now;
            adapted = dev.renderTargetTexture(ex.adapt[next]);
            s_stats.autoExposure = true;
        }
    }

    TextureHandle bloom = kInvalidTexture;
    glm::vec2 bloomTexel(0.f);
    const float intensity = std::clamp(env.bloomIntensity, 0.f, 1.f);
    if (ok && env.bloom && intensity > 0.f && !t.bloom.empty()) {
        ScreenPass3DDesc down;
        down.pass = ScreenPass3D::BloomDown;
        TextureHandle source = scene;
        int sw = t.width, sh = t.height;
        for (std::size_t i = 0; ok && i < t.bloom.size(); ++i) {
            const HdrLevel& l = t.bloom[i];
            down.source = source;
            down.uniforms.texel = glm::vec4(texelOf(l.width, l.height), texelOf(sw, sh));
            down.uniforms.params[0] = glm::vec4(i == 0 ? 1.f : 0.f, 0.f, 0.f, 0.f);
            dev.bindRenderTarget(l.target);
            ok = dev.drawScreenPass3D(down);
            source = dev.renderTargetTexture(l.target);
            sw = l.width;
            sh = l.height;
        }
        ScreenPass3DDesc up;
        up.pass = ScreenPass3D::BloomUp;
        up.uniforms.params[0] = glm::vec4(std::clamp(env.bloomSpread, 0.f, 1.f), 0.f, 0.f, 0.f);
        for (std::size_t i = t.bloom.size() - 1; ok && i-- > 0;) {
            const HdrLevel& l = t.bloom[i];
            up.source = source;
            up.aux[0] = dev.renderTargetTexture(l.target);
            up.uniforms.texel = glm::vec4(texelOf(l.width, l.height), texelOf(sw, sh));
            dev.bindRenderTarget(l.up);
            ok = dev.drawScreenPass3D(up);
            source = dev.renderTargetTexture(l.up);
            sw = l.width;
            sh = l.height;
        }
        if (ok) {
            bloom = source;
            bloomTexel = texelOf(sw, sh);
            s_stats.bloomLevels = static_cast<int>(t.bloom.size());
        }
    }
    if (!ok) return false;

    ScreenPass3DDesc rs;
    rs.pass = ScreenPass3D::Resolve;
    rs.source = scene;
    rs.aux[0] = bloom;
    rs.aux[1] = adapted;
    rs.premultiplied = premultiplied;
    rs.uniforms.texel = glm::vec4(texelOf(t.width, t.height), bloomTexel);
    const float compensation = adapted ? std::exp2(std::clamp(env.exposureCompensation, -8.f, 8.f)) : 1.f;
    rs.uniforms.params[0] = glm::vec4(bloom ? intensity : 0.f, compensation, adapted ? 1.f : 0.f,
                                      env.toneMap == ToneMap3D::ACES ? 1.f : 0.f);
    if (s_stats.temporal && env.temporalSharpness > 0.f)
        rs.uniforms.params[1].x = std::min(env.temporalSharpness, 1.f);
    dev.bindRenderTarget(dest);
    return dev.drawScreenPass3D(rs);
}

void dropResources(GraphicsDevice* dev) {
    LightProbes::shutdown(dev == s_device ? dev : nullptr);
    s_probeModels.clear();
    s_probeLights.clear();
    if (dev && dev == s_device) {
        for (PooledTarget& t : s_targets) releaseTarget(*dev, t);
        for (ViewState& e : s_views) releaseView(*dev, e);
        if (s_shadowTarget) dev->destroyRenderTarget(s_shadowTarget);
        if (s_localShadowTarget) dev->destroyRenderTarget(s_localShadowTarget);
        if (s_particleQuads) dev->destroyMesh(s_particleQuads);
        if (s_softDot) dev->destroyTexture(s_softDot);
    }
    s_particleQuads = kInvalidMesh;
    s_softDot = kInvalidTexture;
    s_sunAtlas = {};
    s_localAtlas = {};
    s_shadowOrder = {};
    s_depthOrder = {};
    s_colorOrder = {};
    s_targets.clear();
    s_views.clear();
    s_rayInstances.clear();
    s_shadowTarget = kDefaultRenderTarget;
    s_shadowSize = 0;
    s_shadowFailedSize = 0;
    s_localShadowTarget = kDefaultRenderTarget;
    s_localShadowSize = 0;
    s_device = nullptr;
}

// Hedef (renk + derinlik), boyuna göre havuzdan. Gösterge yalnız bu render
// çağrısı boyunca geçerlidir (havuz büyüyüp küçülür).
void beginRender(GraphicsDevice& dev) {
    if (s_device != &dev) {
        dropResources(s_device == RHI::device() ? s_device : nullptr);
        s_device = &dev;
    }
    ++s_renderCount;
}

PooledTarget* acquireTarget(GraphicsDevice& dev, int width, int height) {
    for (PooledTarget& t : s_targets)
        if (t.width == width && t.height == height) {
            t.lastUse = s_renderCount;
            return &t;
        }
    // Uzun süredir kullanılmayan boyutlar bırakılır (editör paneli yeniden boyutlanır).
    s_targets.erase(std::remove_if(s_targets.begin(), s_targets.end(), [&](PooledTarget& t) {
        const bool stale = s_renderCount - t.lastUse > 240;
        if (stale) releaseTarget(dev, t);
        return stale;
    }), s_targets.end());
    if (s_targets.size() >= 4) {
        auto oldest = std::min_element(s_targets.begin(), s_targets.end(),
                                       [](const PooledTarget& a, const PooledTarget& b) { return a.lastUse < b.lastUse; });
        releaseTarget(dev, *oldest);
        s_targets.erase(oldest);
    }
    PooledTarget t;
    t.width = width;
    t.height = height;
    t.handle = dev.createDepthRenderTarget(width, height, RenderTargetFormat::RGBA16F);
    t.floatColor = t.handle != kDefaultRenderTarget;
    if (!t.handle) t.handle = dev.createDepthRenderTarget(width, height, RenderTargetFormat::RGBA8);
    if (!t.handle) {
        static bool warned = false;
        if (!warned) LOG_ERROR("3D hedefi kurulamadı (" << width << "x" << height << ")");
        warned = true;
        return nullptr;
    }
    t.lastUse = s_renderCount;
    s_targets.push_back(t);
    return &s_targets.back();
}

RenderTargetHandle acquireShadow(GraphicsDevice& dev, int size) {
    size = std::clamp(size, RHI::kMinShadowSize, RHI::kMaxShadowSize);
    if (s_shadowTarget && s_shadowSize == size) return s_shadowTarget;
    if (s_shadowFailedSize > 0 && size >= s_shadowFailedSize) return kDefaultRenderTarget;   // çağıran küçüğünü dener
    if (s_shadowTarget) dev.destroyRenderTarget(s_shadowTarget);
    s_shadowTarget = dev.createShadowTarget(size);
    s_shadowSize = s_shadowTarget ? size : 0;
    if (!s_shadowTarget) s_shadowFailedSize = size;   // her başarısızlık daha küçük boydadır
    return s_shadowTarget;
}

RenderTargetHandle acquireLocalShadow(GraphicsDevice& dev, int size) {
    size = std::clamp(size, RHI::kMinShadowSize, RHI::kMaxShadowSize);
    if (s_localShadowTarget && s_localShadowSize == size) return s_localShadowTarget;
    if (s_localShadowTarget) dev.destroyRenderTarget(s_localShadowTarget);
    s_localShadowTarget = dev.createShadowTarget(size);
    s_localShadowSize = s_localShadowTarget ? size : 0;
    return s_localShadowTarget;
}

MeshHandle particleQuads(GraphicsDevice& dev) {
    if (s_particleQuads) return s_particleQuads;
    std::vector<Vertex3D> vertices(kParticleQuads * 4);
    std::vector<std::uint32_t> indices(kParticleQuads * 6);
    for (std::uint32_t q = 0; q < kParticleQuads; ++q) {
        const std::uint32_t v = q * 4, i = q * 6;
        indices[i + 0] = v; indices[i + 1] = v + 1; indices[i + 2] = v + 2;
        indices[i + 3] = v + 2; indices[i + 4] = v + 3; indices[i + 5] = v;
    }
    MeshDesc desc;
    desc.vertices = vertices.data();
    desc.vertexCount = vertices.size();
    desc.indices = indices.data();
    desc.indexCount = indices.size();
    desc.debugName = "particles3d";
    s_particleQuads = dev.createMesh(desc);
    return s_particleQuads;
}

// Varsayılan parçacık görseli: kenara doğru yumuşakça sönen beyaz yuvarlak.
TextureHandle softDot(GraphicsDevice& dev) {
    if (s_softDot) return s_softDot;
    constexpr int n = 64;
    std::vector<unsigned char> pixels(n * n * 4, 255);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float dx = (x + 0.5f) / n * 2.f - 1.f, dy = (y + 0.5f) / n * 2.f - 1.f;
            const float r = std::min(std::sqrt(dx * dx + dy * dy), 1.f);
            const float a = (1.f - r) * (1.f - r) * (3.f - 2.f * (1.f - r)) ;   // kenarda 0, ortada 1
            pixels[static_cast<size_t>(y * n + x) * 4 + 3] = static_cast<unsigned char>(std::clamp(a, 0.f, 1.f) * 255.f + 0.5f);
        }
    TextureDesc desc;
    desc.pixels = pixels.data();
    desc.width = desc.height = n;
    desc.channels = 4;
    desc.filter = TextureFilter::LinearMipmap;
    desc.generateMipmaps = true;
    desc.debugName = "particles3d-dot";
    s_softDot = dev.createTexture(desc);
    return s_softDot;
}

std::uint32_t packColor(const glm::vec4& linear) {
    const auto byte = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    return byte(linear.r) | (byte(linear.g) << 8) | (byte(linear.b) << 16) | (byte(linear.a) << 24);
}

// Atlas 4 × 4 karodur; karo k'nın sütunu k % 4, satırı k / 4.
constexpr int kAtlasGrid = 4;
static_assert(kAtlasGrid * kAtlasGrid == RHI::kMaxLocalShadowTiles, "atlas ızgarası karo sayısıyla uyuşmuyor");

// Karonun kırpma uzayından atlasa: w'ye bölünce xy atlas UV'si, z derinlik (0..1).
glm::mat4 tileMatrix(int tile) {
    const float scale = 1.f / kAtlasGrid;
    const glm::vec2 origin(static_cast<float>(tile % kAtlasGrid) * scale, static_cast<float>(tile / kAtlasGrid) * scale);
    glm::mat4 m(1.f);
    m[0][0] = 0.5f * scale;
    m[1][1] = 0.5f * scale;
    m[2][2] = 0.5f;
    m[3] = glm::vec4(origin + glm::vec2(0.5f * scale), 0.5f, 1.f);
    return m;
}

// Bileşendeki doku yolunu yükler (yol değişince yeniden).
TextureHandle loadedTexture(MeshRendererComponent::LoadedTexture& slot, const std::string& path) {
    if (slot.path != path) {
        slot.path = path;
        slot.id = path.empty() ? 0u : AssetManager::loadTexture(path);
    } else if (!path.empty() && slot.id == 0) {
        slot.id = AssetManager::getTexture(path);   // önceki deneme başarısızdı: önbellekte mi
    }
    return slot.id;
}

// glTF UV uzayındaki dönüşüm → GPU (dokular satır 0 = resmin altı düzeninde).
glm::vec4 flippedUV(const glm::vec4& t) { return { t.x, -t.y, t.z, 1.f - t.w }; }

struct MaterialInput {
    glm::vec4   baseColor{ 1.f };       // doğrusal
    float       metallic = 0.f, roughness = 0.6f;
    glm::vec3   emissive{ 0.f };        // doğrusal
    float       normalScale = 1.f;
    AlphaMode3D alphaMode = AlphaMode3D::Opaque;
    float       alphaCutoff = 0.5f;
    bool        doubleSided = false, unlit = false, vertexColors = true, receiveShadows = true;
    glm::vec4   uvTransform{ 1.f, 1.f, 0.f, 0.f };   // GPU'ya hazır
    glm::vec4   water{ 0.f };
    SamplerCode sampler = 0;
    TextureHandle textures[4]{};
};

void applyMaterial(DrawItem& item, const MaterialInput& m, const glm::mat4& model) {
    Object3DUniforms& o = item.draw.object;
    o.model = model;
    o.normalMatrix = glm::mat4(glm::inverseTranspose(glm::mat3(model)));
    o.baseColor = m.baseColor;
    o.emissive = glm::vec4(m.emissive, m.normalScale);
    std::uint32_t flags = 0;
    if (m.unlit) flags |= Material3DFlags::Unlit;
    if (m.textures[0]) flags |= Material3DFlags::BaseTexture;
    if (m.textures[1]) flags |= Material3DFlags::NormalTexture;
    if (m.textures[2]) flags |= Material3DFlags::MetalRoughTex;
    if (m.textures[3]) flags |= Material3DFlags::EmissiveTex;
    if (m.vertexColors) flags |= Material3DFlags::VertexColor;
    if (m.receiveShadows) flags |= Material3DFlags::ReceiveShadow;
    if (m.doubleSided) flags |= Material3DFlags::DoubleSided;
    AlphaMode3D mode = m.alphaMode;
    // Opak malzemenin rengi saydamlaştırılmışsa (solma efekti) karışıma geçilir.
    if (mode == AlphaMode3D::Opaque && m.baseColor.a < 0.999f) mode = AlphaMode3D::Blend;
    if (mode == AlphaMode3D::Cutout) flags |= Material3DFlags::Cutout;
    if (mode == AlphaMode3D::Blend || mode == AlphaMode3D::Additive) flags |= Material3DFlags::Blend;
    o.material = glm::vec4(m.metallic, m.roughness, m.alphaCutoff, static_cast<float>(flags));
    o.uvTransform = m.uvTransform;
    o.water = m.water;
    for (int i = 0; i < 4; ++i) item.draw.textures[i] = m.textures[i];
    item.draw.sampler = m.sampler;
    const bool mirrored = glm::determinant(glm::mat3(model)) < 0.f;
    item.draw.cull = m.doubleSided ? CullMode3D::None : (mirrored ? CullMode3D::Front : CullMode3D::Back);
    item.draw.blend = mode == AlphaMode3D::Blend ? Blend3D::Alpha
                    : mode == AlphaMode3D::Additive ? Blend3D::Additive : Blend3D::Opaque;
    item.draw.depthWrite = mode == AlphaMode3D::Opaque || mode == AlphaMode3D::Cutout;
    item.draw.depthTest = true;
    item.transparent = mode == AlphaMode3D::Blend || mode == AlphaMode3D::Additive;
}

MaterialInput componentMaterial(MeshRendererComponent& mr) {
    MaterialInput m;
    m.baseColor = glm::vec4(srgbToLinear(glm::vec3(mr.color)), mr.color.a);
    m.metallic = mr.metallic;
    m.roughness = mr.roughness;
    m.emissive = srgbToLinear(mr.emissive) * std::max(mr.emissiveStrength, 0.f);
    m.normalScale = mr.normalStrength;
    if (mr.waterStrength > 0.f && !mr.unlit) {
        const float k = glm::two_pi<float>() / std::clamp(mr.waterLength, 0.05f, 100.f);
        const float omega = std::sqrt(9.81f * k) * std::clamp(mr.waterSpeed, 0.f, 4.f);
        const float angle = glm::radians(std::clamp(mr.waterDirection, -180.f, 180.f));
        m.water = { std::min(mr.waterStrength, 0.5f), k * std::cos(angle), k * std::sin(angle), omega };
    }
    m.alphaMode = mr.alphaMode;
    m.alphaCutoff = mr.alphaCutoff;
    m.doubleSided = mr.doubleSided;
    m.unlit = mr.unlit;
    m.receiveShadows = mr.receiveShadows;
    m.uvTransform = flippedUV({ mr.uvScale.x, mr.uvScale.y, mr.uvOffset.x, mr.uvOffset.y });
    m.sampler = makeSamplerCode(mr.filter, mr.wrap);
    const std::string* paths[4] = { &mr.texturePath, &mr.normalMapPath, &mr.metallicRoughnessPath, &mr.emissivePath };
    for (int i = 0; i < 4; ++i) m.textures[i] = loadedTexture(mr.loaded[i], *paths[i]);
    return m;
}

MaterialInput modelMaterial(const MeshRendererComponent& mr, const ModelMaterial& mm,
                            const std::array<TextureHandle, 4>& textures) {
    MaterialInput m;
    m.baseColor = mm.baseColor * glm::vec4(srgbToLinear(glm::vec3(mr.color)), mr.color.a);
    m.metallic = mm.metallic;
    m.roughness = mm.roughness;
    m.emissive = mm.emissive;
    m.normalScale = mm.normalScale;
    m.alphaMode = mm.alphaMode;
    m.alphaCutoff = mm.alphaCutoff;
    m.doubleSided = mm.doubleSided;
    m.unlit = mm.unlit;
    m.vertexColors = mm.vertexColors;
    m.receiveShadows = mr.receiveShadows;
    m.uvTransform = flippedUV(mm.uvTransform);
    m.sampler = mm.sampler;
    for (int i = 0; i < 4; ++i) m.textures[i] = textures[static_cast<size_t>(i)];
    return m;
}

void drawItems(GraphicsDevice& dev, const std::vector<DrawItem>& items, const std::vector<std::uint32_t>& order) {
    for (std::uint32_t i : order) dev.drawMesh3D(items[i].draw);
}

}  // namespace

namespace Renderer3D {

void setInstancing(bool enabled) {
    if (s_instancing != enabled) {
        s_sunAtlas.invalidate();
        s_localAtlas.invalidate();
    }
    s_instancing = enabled;
}
bool instancing() { return s_instancing; }
void setShadowCache(bool enabled) {
    s_shadowCache = enabled;
    s_sunAtlas.invalidate();
    s_localAtlas.invalidate();
    for (auto& v : s_views) v.anchorCount = 0;
}
bool shadowCache() { return s_shadowCache; }
void setClusteredLights(bool enabled) { s_clusteredLights = enabled; }
bool clusteredLights() { return s_clusteredLights; }

glm::mat4 worldMatrix(const entt::registry& reg, entt::entity e) { return Transform3D::world(reg, e); }

View makeView(const glm::mat4& world, const Camera3DComponent& cam, float aspect) {
    View v;
    glm::vec3 z = glm::vec3(world[2]);
    glm::vec3 y = glm::vec3(world[1]);
    if (glm::length(z) < 1e-8f) z = { 0.f, 0.f, 1.f };
    z = glm::normalize(z);
    glm::vec3 x = glm::cross(y, z);
    if (glm::length(x) < 1e-8f) x = std::abs(z.y) < 0.99f ? glm::cross(glm::vec3(0.f, 1.f, 0.f), z)
                                                           : glm::cross(glm::vec3(1.f, 0.f, 0.f), z);
    x = glm::normalize(x);
    y = glm::cross(z, x);
    glm::mat4 rigid(1.f);
    rigid[0] = glm::vec4(x, 0.f);
    rigid[1] = glm::vec4(y, 0.f);
    rigid[2] = glm::vec4(z, 0.f);
    rigid[3] = glm::vec4(glm::vec3(world[3]), 1.f);
    v.view = glm::inverse(rigid);
    v.projection = cam.projectionMatrix(aspect);
    v.position = glm::vec3(world[3]);
    v.nearPlane = cam.nearPlane;
    v.farPlane = cam.farPlane;
    v.orthographic = cam.projection == Projection3D::Orthographic;
    v.fovY = glm::radians(std::clamp(cam.fov, 1.f, 179.f));
    v.orthoHeight = std::max(cam.orthoSize, 1e-4f);
    return v;
}

bool cameraView(Scene& scene, float aspect, View& out) {
    const entt::entity cam = scene.getPrimaryCamera3D();
    if (cam == entt::null) return false;
    auto& reg = scene.getRegistry();
    glm::mat4 world = worldMatrix(reg, cam);
    const auto& c = reg.get<Camera3DComponent>(cam);
    world[3] += glm::vec4(c.shakeOffset, 0.f);
    out = makeView(world, c, aspect);
    return true;
}

glm::mat4 spriteMatrix(const View& view, const glm::mat4& world, const Sprite3DComponent& s3,
                       const SpriteComponent& sp) {
    const float px = std::max(s3.pixelSize, 1e-6f);
    const glm::vec3 size(sp.size.x * px, sp.size.y * px, 1.f);
    glm::mat4 basis = world;
    if (s3.billboard != Billboard3D::None) {
        const glm::mat4 camWorld = glm::inverse(view.view);
        const glm::vec3 camForward = -glm::vec3(camWorld[2]);
        const glm::vec3 scale(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])),
                              glm::length(glm::vec3(world[2])));
        const glm::vec3 pos(world[3]);
        glm::mat3 rot;
        if (s3.billboard == Billboard3D::Full) {
            rot = glm::mat3(camWorld);
            rot[0] = glm::normalize(rot[0]);
            rot[1] = glm::normalize(rot[1]);
            rot[2] = glm::normalize(rot[2]);
        } else {   // dikey eksende döner (ağaç, karakter): yalnız Y etrafında kameraya döner
            glm::vec3 toCam = view.orthographic ? -camForward : view.position - pos;
            toCam.y = 0.f;
            if (glm::length(toCam) < 1e-6f) toCam = glm::vec3(-camForward.x, 0.f, -camForward.z);
            if (glm::length(toCam) < 1e-6f) toCam = { 0.f, 0.f, 1.f };
            const glm::vec3 zAxis = glm::normalize(toCam);
            const glm::vec3 yAxis(0.f, 1.f, 0.f);
            rot = glm::mat3(glm::cross(yAxis, zAxis), yAxis, zAxis);
        }
        basis = glm::mat4(1.f);
        basis[0] = glm::vec4(rot[0] * scale.x, 0.f);
        basis[1] = glm::vec4(rot[1] * scale.y, 0.f);
        basis[2] = glm::vec4(rot[2] * scale.z, 0.f);
        basis[3] = glm::vec4(pos, 1.f);
    }
    return basis * glm::translate(glm::mat4(1.f), glm::vec3(s3.offset * px, 0.f)) * glm::scale(glm::mat4(1.f), size);
}

bool hasContent(Scene& scene) {
    auto& reg = scene.getRegistry();
    return !reg.storage<MeshRendererComponent>().empty() || !reg.storage<Sprite3DComponent>().empty() ||
           !reg.storage<ParticleEmitter3DComponent>().empty();
}

const Stats& lastStats() { return s_stats; }

void resetTemporal() {
    for (ViewState& v : s_views) {
        v.anchorCount = 0;
        v.historyRender = 0;
        v.reflectionRender = 0;
        v.jitterIndex = 0;
        v.motionKeys.clear();
        v.motionModels.clear();
        v.motionIndex.clear();
        v.motionIndexed = false;
    }
}

void shutdown() {
    dropResources(RHI::device());
    MeshLibrary::shutdown();
    SkyPanorama::shutdown();
}

bool render(Scene& scene, const Options& opt) {
    GraphicsDevice* dev = RHI::device();
    if (!dev || !dev->supports3D()) return false;
    const RenderTargetHandle output = dev->currentRenderTarget();
    int outputWidth = 0, outputHeight = 0;
    if (!dev->targetSize(output, outputWidth, outputHeight) || outputWidth <= 0 || outputHeight <= 0) return false;
    auto& reg = scene.getRegistry();
    const Environment3DSettings& env = scene.settings().environment3D;
    const float aspect = static_cast<float>(outputWidth) / static_cast<float>(outputHeight);
    View view;
    if (opt.view) view = *opt.view;
    else if (!cameraView(scene, aspect, view)) return false;
    beginRender(*dev);
    // Otomatik pozlama ya da TAA kapalı çizimler de kaydedilir: yeniden
    // açılınca uyum ve geçmiş sürmez, doğrudan hedefe geçilir.
    ViewState& viewState = touchView(*dev, scene, opt.exposureView);

    // TAAU: geometri, gölgeleme, derinlik ve hız iç boyda, geçmiş ve
    // yeniden oluşturulan görüntü çıktı boyunda. Arayüz 3D'den bağımsızdır.
    // Çizgiler aynı derinliği kullanır, bu yüzden editör tutamaçları ve
    // fizik çizgileri her zaman tam boyda kalır.
    const bool hasLines = opt.lines && opt.lineCount >= 2;
    const bool hasOverlayLines = opt.overlayLines && opt.overlayLineCount >= 2;
    const bool taaWanted = env.antialias == Antialias3D::TAA;
    const bool scalable = taaWanted && dev->supportsScreenPasses3D() && !hasLines && !hasOverlayLines;
    const int fps = scalable && dev->gpuTimestampsEnabled() ? env.temporalTargetFps : 0;
    const auto sample = fps ? dev->lastGpuFrameNumber() : 0;
    const int scale = viewState.budget.update(outputWidth, outputHeight, scalable ? env.temporalScale : 100,
                                              env.temporalMinScale, fps, sample, fps ? dev->lastGpuFrameMs() : -1.f);
    const int width = std::max(1, (outputWidth * scale + 50) / 100);
    const int height = std::max(1, (outputHeight * scale + 50) / 100);
    const bool upscaling = width != outputWidth || height != outputHeight;
    PooledTarget* pooled = acquireTarget(*dev, width, height);
    if (!pooled) return false;
    const RenderTargetHandle target = pooled->handle;
    s_stats = {};
    s_stats.frameNumber = dev->frameNumber();
    s_stats.renderScale = scale;
    s_stats.renderWidth = width;
    s_stats.renderHeight = height;
    s_stats.outputWidth = outputWidth;
    s_stats.outputHeight = outputHeight;
    const glm::mat4 viewProj = view.viewProj();
    const Frustum frustum(viewProj);
    const glm::vec3 camForward = -glm::vec3(glm::inverse(view.view)[2]);
    auto viewDepth = [&](const glm::vec3& p) { return glm::dot(p - view.position, camForward); };
    const auto& hiddenPool = reg.storage<HiddenTag>();
    auto hidden = [&](entt::entity e) { return !hiddenPool.empty() && hiddenPool.contains(e); };
    WorldCache worlds(reg);

    // ── Işıklar ─────────────────────────────────────────────────────────
    s_probeLights.clear();
    s_probeModels.clear();
    struct LightRef {
        Light3DGPU gpu;
        float score;
        bool shadow;
        glm::vec3 dir;
        LightType3D type;
        float range, outer;
        int tile = -1;   // nokta/spot gölgesinin ilk atlas karosu
        entt::entity carrier = entt::null;   // gölgesi yok sayılan taşıyıcı (ışığın ebeveyni)
    };
    std::vector<LightRef> lights;
    reg.view<Light3DComponent>().each([&](entt::entity e, const Light3DComponent& l) {
        if (!l.enabled || l.intensity <= 0.f || hidden(e)) return;
        const glm::mat4 w = worlds.get(e);
        glm::vec3 dir = -glm::vec3(w[2]);
        dir = glm::length(dir) > 1e-8f ? glm::normalize(dir) : glm::vec3(0.f, -1.f, 0.f);
        LightRef ref;
        ref.dir = dir;
        ref.shadow = l.castShadows;
        ref.type = l.type;
        ref.range = std::max(l.range, 0.01f);
        if (l.shadowIgnoresParent) ref.carrier = parentOf(reg, e);
        ref.gpu.position = glm::vec4(glm::vec3(w[3]), static_cast<float>(l.type));
        ref.gpu.direction = glm::vec4(dir, std::max(l.range, 0.01f));
        ref.gpu.color = glm::vec4(srgbToLinear(l.color) * l.intensity, 0.f);
        const float outer = glm::radians(std::clamp(l.spotAngle, 0.1f, 89.f));
        const float inner = outer * (1.f - std::clamp(l.spotBlend, 0.f, 1.f));
        ref.gpu.spot = glm::vec4(std::cos(inner), std::cos(outer), 0.f, 0.f);
        ref.outer = outer;
        if (l.type == LightType3D::Directional) {
            ref.score = l.castShadows ? -2.f : -1.f;   // yönlüler önce, gölgeli en önde
        } else {
            const glm::vec3 p(w[3]);
            // Görüş dışında kalan ışık açık bir duvarı aydınlatabilir.
            if (env.indirectLighting && s_probeLights.size() < RHI::kMaxClusteredLights3D)
                s_probeLights.push_back(ref.gpu);
            if (!frustum.intersectsSphere(p, l.range)) return;
            ref.score = std::max(glm::length(p - view.position) - l.range, 0.f);
        }
        lights.push_back(ref);
    });
    std::stable_sort(lights.begin(), lights.end(), [](const LightRef& a, const LightRef& b) { return a.score < b.score; });
    // Yönlü ışıklar her pikselde (Frame3D, en çok 16); nokta/spot ışıklar
    // kümelenmiş blokta (en çok 128). İkisinde de öncelikliler kalır.
    {
        size_t directional = 0, local = 0, kept = 0;
        for (size_t i = 0; i < lights.size(); ++i) {
            const bool isDirectional = lights[i].type == LightType3D::Directional;
            if (isDirectional ? directional++ >= RHI::kMaxLights3D : local++ >= RHI::kMaxClusteredLights3D) continue;
            if (kept != i) lights[kept] = lights[i];
            ++kept;
        }
        lights.resize(kept);
    }
    const LightRef* shadowLight = nullptr;
    const LightRef* sun = nullptr;
    // Nokta/spot gölgeleri: kameraya en yakın gölgeli ışıklar atlası paylaşır
    // (spot 1, nokta 6 karo); sığmayan ya da gölge uzaklığının ötesindeki ışık gölgesiz.
    const bool localWanted = env.localShadowSize > 0 && env.shadowDistance > 0.f;
    // Fiziksel gök: güneşin ışığı atmosferden geçer (gün batımında turuncu,
    // ufkun altında söner); gök, güneşin tepedeki şiddetiyle orantılı parlar.
    const bool physicalSky = env.physicalSky && env.background == Background3D::Sky;
    float sunLuminance = 1.f;   // güneş yoksa varsayılan
    int localTiles = 0;
    for (LightRef& l : lights) {
        if (l.type == LightType3D::Directional) {
            if (!sun) {
                sun = &l;
                if (physicalSky) {
                    const glm::vec3 c(l.gpu.color);
                    sunLuminance = glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f));
                    const glm::vec3 tint = PhysicalSky::sunTint(std::asin(std::clamp(-l.dir.y, -1.f, 1.f)), env.skyHaze);
                    l.gpu.color = glm::vec4(c * tint, l.gpu.color.w);
                    if (std::max({ tint.r, tint.g, tint.b }) < 1e-4f) l.shadow = false;   // ufkun altında
                }
            }
            if (l.shadow && !shadowLight) shadowLight = &l;
            else l.shadow = false;
            if (env.indirectLighting) s_probeLights.push_back(l.gpu);
            continue;
        }
        const int need = l.type == LightType3D::Point ? 6 : 1;
        if (!l.shadow || !localWanted || l.score > env.shadowDistance ||
            localTiles + need > static_cast<int>(RHI::kMaxLocalShadowTiles)) {
            l.shadow = false;
            continue;
        }
        l.tile = localTiles;
        localTiles += need;
    }
    s_stats.lights = static_cast<int>(lights.size());

    // ── Çizimler ────────────────────────────────────────────────────────
    s_items.clear();
    s_rayInstances.clear();
    const bool traceReflections = env.reflections && env.rayTracedReflections && env.reflectionDistance > 0.f &&
                                  env.reflectionRoughness > 0.f && dev->supportsRayTracingFromRender3D();
    const bool sunShadow = shadowLight != nullptr && env.shadowDistance > 0.f;
    const bool traceSun = sunShadow && env.rayTracedShadows && dev->supportsRayTracingFromRender3D();
    const bool shadowsWanted = sunShadow || localTiles > 0;   // gölge düşürenler toplanır
    // GPU giydirme: eklem matrisleri her kare yüklenir, bağlanma pozundaki mesh
    // çizilir. Desteklenmezse (eklem sayısı, arka uç) işlemcide bükülüp akıtılır.
    const bool gpuSkinning = !opt.cpuSkinning;
    reg.view<MeshRendererComponent, TransformComponent>().each(
        [&](entt::entity e, MeshRendererComponent& mr, const TransformComponent&) {
            if (hidden(e)) return;
            const GpuModel* gm = mr.source == MeshSource::Primitive ? MeshLibrary::primitive(mr.primitive)
                                                                    : MeshLibrary::model(mr.modelPath);
            if (!gm || !gm->mesh || !gm->data) return;
            const ModelData& data = *gm->data;
            const glm::mat4 world = worlds.get(e);
            const bool useModel = mr.source == MeshSource::Model && mr.modelMaterials;
            MaterialInput own;
            if (!useModel) own = componentMaterial(mr);
            // Animasyonlu model: düğümler pozun matrisleriyle; bükülen mesh'ler bu
            // karede işlemcide bükülüp bir kez akıtılır (gölge ve ana geçiş ortak).
            const Animator3DRuntime* pose = mr.source == MeshSource::Model ? Animation3D::pose(reg, e) : nullptr;
            if (pose && pose->model != gm->data) pose = nullptr;
            Bounds3D skinBounds = Bounds3D::empty();
            if (pose && !data.bindVertices.empty()) skinBounds = ModelPose::skinnedBounds(data, pose->world).transformed(world);
            std::uint32_t stream = 0;
            bool streamed = false;
            // Mesh başına GPU eklem bloğu (işlemci yolu gibi: mesh'i kullanan ilk düğümün derisi).
            std::vector<std::uint32_t> meshSkins;
            auto gpuSkin = [&](int nodeIndex, int meshIndex) -> std::uint32_t {
                if (!gpuSkinning || !gm->bindMesh || nodeIndex < 0) return 0;
                if (meshSkins.empty()) meshSkins.assign(data.meshes.size(), 0u);
                std::uint32_t& slot = meshSkins[static_cast<size_t>(meshIndex)];
                if (slot) return slot == UINT32_MAX ? 0u : slot;
                const ModelNode& node = data.nodes[static_cast<size_t>(nodeIndex)];
                if (node.skin < 0 || static_cast<size_t>(node.skin) >= data.skins.size()) return 0;
                const ModelSkin& sk = data.skins[static_cast<size_t>(node.skin)];
                if (sk.joints.empty() || sk.joints.size() > RHI::kMaxJoints3D ||
                    pose->world.size() != data.nodes.size()) {
                    slot = UINT32_MAX;
                    return 0;
                }
                glm::mat4 joints[RHI::kMaxJoints3D];
                for (size_t j = 0; j < sk.joints.size(); ++j) {
                    const int jn = sk.joints[j];
                    const glm::mat4 jw = jn >= 0 && static_cast<size_t>(jn) < pose->world.size()
                                             ? pose->world[static_cast<size_t>(jn)] : glm::mat4(1.f);
                    joints[j] = jw * sk.inverseBind[j];
                }
                slot = dev->uploadSkin3D(joints, sk.joints.size(), pose->world[static_cast<size_t>(nodeIndex)]);
                if (!slot) {
                    slot = UINT32_MAX;
                    return 0;
                }
                ++s_stats.gpuSkinned;
                return slot;
            };
            auto skinnedStream = [&]() {
                if (streamed) return stream;
                streamed = true;
                if (pose->skinnedVersion != pose->poseVersion) {
                    ModelPose::skin(data, data.bindVertices, pose->world, pose->skinned);
                    pose->skinnedVersion = pose->poseVersion;
                }
                stream = dev->streamVertices3D(pose->skinned.data(), pose->skinned.size());
                ++s_stats.skinned;
                return stream;
            };
            auto emit = [&](const glm::mat4& model, int meshIndex, int skinnedNode) {
                if (meshIndex < 0 || static_cast<size_t>(meshIndex) >= data.meshes.size()) return;
                const bool bend = skinnedNode >= 0 && pose && skinBounds.valid();
                const ModelMesh& mesh = data.meshes[static_cast<size_t>(meshIndex)];
                for (const ModelPrimitive& prim : mesh.primitives) {
                    DrawItem item;
                    item.entity = e;
                    item.bounds = bend ? skinBounds : prim.bounds.transformed(model);
                    item.visible = frustum.intersects(item.bounds);
                    item.castShadow = shadowsWanted && mr.castShadows;
                    const bool traceMesh = (traceReflections || traceSun || env.indirectLighting) && !bend;
                    if (!item.visible && !item.castShadow && !traceMesh) {
                        ++s_stats.culled;
                        continue;
                    }
                    if (!item.visible) ++s_stats.culled;
                    item.draw.mesh = gm->mesh;
                    if (bend) {
                        if (const std::uint32_t skin = gpuSkin(skinnedNode, meshIndex)) {
                            item.draw.mesh = gm->bindMesh;
                            item.draw.skin = skin;
                        } else {
                            item.draw.vertexStream = skinnedStream();   // 0: dinlenme pozu (akış yok)
                        }
                    }
                    item.draw.firstIndex = prim.firstIndex;
                    item.draw.indexCount = prim.indexCount;
                    if (useModel && prim.material >= 0 && static_cast<size_t>(prim.material) < data.materials.size())
                        applyMaterial(item, modelMaterial(mr, data.materials[static_cast<size_t>(prim.material)],
                                                          gm->materialTextures[static_cast<size_t>(prim.material)]), model);
                    else if (useModel) {
                        MaterialInput m;   // malzemesiz primitif: nötr varsayılan × bileşen rengi
                        m.baseColor = glm::vec4(srgbToLinear(glm::vec3(mr.color)), mr.color.a);
                        m.receiveShadows = mr.receiveShadows;
                        m.sampler = makeSamplerCode(SamplerFilter::Linear, TextureWrap::Repeat);
                        applyMaterial(item, m, model);
                    } else {
                        applyMaterial(item, own, model);
                    }
                    if (traceMesh && !item.transparent) {
                        const Object3DUniforms& o = item.draw.object;
                        const auto flags = static_cast<std::uint32_t>(o.material.w);
                        const float det = glm::determinant(glm::mat3(model));
                        if (!(flags & Material3DFlags::Cutout) && std::isfinite(det) && std::abs(det) > 1e-12f &&
                            std::isfinite(model[3].x) && std::isfinite(model[3].y) && std::isfinite(model[3].z)) {
                            s_rayInstances.push_back({item.draw.mesh, prim.firstIndex, prim.indexCount, model,
                                                      glm::vec4(glm::vec3(o.baseColor), o.material.x),
                                                      glm::vec4(glm::vec3(o.emissive), o.material.w), mr.castShadows});
                            item.rayGeometry = true;
                            if (env.indirectLighting) s_probeModels.push_back(gm->data);
                        }
                    }
                    if (!item.visible && !item.castShadow) continue;
                    item.depth = viewDepth(item.bounds.center());
                    s_items.push_back(item);
                }
            };
            if (mr.source == MeshSource::Model && mr.meshIndex < 0) {
                for (size_t i = 0; i < data.nodes.size(); ++i) {
                    const ModelNode& node = data.nodes[i];
                    if (node.mesh < 0) continue;
                    const glm::mat4& nodeWorld = pose ? pose->world[i] : node.world;
                    emit(world * ModelPose::meshMatrix(node, nodeWorld), node.mesh,
                         node.skin >= 0 ? static_cast<int>(i) : -1);
                }
            } else {
                emit(world, mr.source == MeshSource::Model ? mr.meshIndex : 0, -1);
            }
        });

    const auto probes = LightProbes::update(*dev, scene.serial(), env, s_rayInstances, s_probeModels, s_probeLights,
                                           opt.waitForProbes);
    s_probeModels.clear();
    s_stats.probesUpdating = probes.updating;
    s_stats.probesUploaded = probes.uploaded;
    s_stats.probeBakeMs = probes.milliseconds;
    s_stats.lightProbes = static_cast<int>(probes.grid.x * probes.grid.y * probes.grid.z);
    if ((traceReflections || traceSun) && !s_rayInstances.empty() &&
        dev->prepareRayTracing3D(s_rayInstances.data(), s_rayInstances.size(), s_stats.rayTracing)) {
        s_stats.rayTracedReflections = traceReflections;
        s_stats.rayTracedShadows = traceSun;
    }

    // 3D sprite'lar: Sprite bileşenini birim dörtgende çizer.
    if (!reg.storage<Sprite3DComponent>().empty()) {
        const GpuModel* quad = MeshLibrary::primitive(PrimitiveShape::Quad);
        reg.view<Sprite3DComponent, SpriteComponent, TransformComponent>().each(
            [&](entt::entity e, const Sprite3DComponent& s3, const SpriteComponent& sp, const TransformComponent&) {
                if (hidden(e) || !quad || !quad->mesh) return;
                const glm::mat4 model = spriteMatrix(view, worlds.get(e), s3, sp);
                DrawItem item;
                item.entity = e;
                item.bounds = quad->data->bounds.transformed(model);
                item.visible = frustum.intersects(item.bounds);
                item.castShadow = shadowsWanted && s3.castShadows;
                if (!item.visible) {
                    ++s_stats.culled;
                    if (!item.castShadow) return;
                }
                MaterialInput m;
                m.baseColor = glm::vec4(srgbToLinear(glm::vec3(sp.color)), sp.color.a);
                m.unlit = !s3.shaded;
                m.alphaMode = s3.alphaMode;
                m.alphaCutoff = s3.alphaCutoff;
                m.doubleSided = s3.doubleSided;
                m.metallic = 0.f;
                m.roughness = 1.f;
                TextureHandle texture = sp.textureID;
                glm::vec2 uvOff = sp.uvOffset;
                glm::vec2 uvSz = sp.wrap != TextureWrap::Clamp ? sp.uvSize * sp.tiling : sp.uvSize;
                if (sp.flipX) { uvOff.x += uvSz.x; uvSz.x = -uvSz.x; }
                if (sp.flipY) { uvOff.y += uvSz.y; uvSz.y = -uvSz.y; }
                if (texture) Renderer2D::resolveSpriteTexture(texture, uvOff, uvSz);
                // Dörtgenin glTF UV'si (sol alt = (0,1)) → sprite'ın 2D UV'si (sol alt = uvOffset).
                m.uvTransform = { uvSz.x, -uvSz.y, uvOff.x, uvOff.y + uvSz.y };
                m.sampler = sp.samplerCode();
                m.textures[0] = texture;
                item.draw.mesh = quad->mesh;
                item.draw.indexCount = 0;   // bütün dörtgen
                applyMaterial(item, m, model);
                item.depth = viewDepth(glm::vec3(model[3]));
                s_items.push_back(item);
            });
    }

    // 3D parçacıklar: yayıcı başına bir saydam çizim; köşeler bu karede akıtılır.
    if (!reg.storage<ParticleEmitter3DComponent>().empty() && particleQuads(*dev)) {
        const glm::mat4 camWorld = glm::inverse(view.view);
        const glm::vec3 right = glm::normalize(glm::vec3(camWorld[0]));
        const glm::vec3 up = glm::normalize(glm::vec3(camWorld[1]));
        const glm::vec3 facing = glm::normalize(glm::vec3(camWorld[2]));   // kameraya doğru
        reg.view<ParticleEmitter3DComponent>().each([&](entt::entity e, ParticleEmitter3DComponent& em) {
            if (hidden(e) || em.pool.empty()) return;
            const glm::vec3 offset = em.worldSpace ? glm::vec3(0.f) : em.origin;
            const float maxSize = std::max(std::max(em.sizeStart, em.sizeEnd), 0.f);
            Bounds3D bounds = Bounds3D::empty();
            for (const auto& p : em.pool) bounds.expand(p.pos + offset);
            bounds.min -= glm::vec3(maxSize * 0.71f);
            bounds.max += glm::vec3(maxSize * 0.71f);
            if (!frustum.intersects(bounds)) {
                ++s_stats.culled;
                return;
            }
            // Saydam karışımda arkadan öne; toplamada sıra fark etmez (doğum sırası).
            s_particleOrder.clear();
            for (std::uint32_t i = 0; i < em.pool.size(); ++i)
                s_particleOrder.emplace_back(em.additive ? 0.f : -viewDepth(em.pool[i].pos + offset), i);
            if (!em.additive)
                std::stable_sort(s_particleOrder.begin(), s_particleOrder.end(),
                                 [](const auto& a, const auto& b) { return a.first < b.first; });
            const glm::vec4 c0(srgbToLinear(glm::vec3(em.colorStart)), em.colorStart.a);
            const glm::vec4 c1(srgbToLinear(glm::vec3(em.colorEnd)), em.colorEnd.a);
            s_particleVertices.clear();
            for (const auto& [depth, index] : s_particleOrder) {
                const auto& p = em.pool[index];
                const float t = 1.f - p.life / std::max(p.maxLife, 1e-4f);   // 0 doğum, 1 ölüm
                const float half = 0.5f * (em.sizeStart + (em.sizeEnd - em.sizeStart) * t);
                if (half <= 1e-4f) continue;
                const std::uint32_t color = packColor(c0 + (c1 - c0) * t);
                const glm::vec3 c = p.pos + offset;
                const glm::vec3 corners[4] = { c - right * half - up * half, c + right * half - up * half,
                                               c + right * half + up * half, c - right * half + up * half };
                static const glm::vec2 uvs[4] = { { 0.f, 0.f }, { 1.f, 0.f }, { 1.f, 1.f }, { 0.f, 1.f } };
                for (int k = 0; k < 4; ++k) {
                    Vertex3D v;
                    v.position = corners[k];
                    v.normal = facing;
                    v.uv = uvs[k];
                    v.tangent = glm::vec4(right, 1.f);
                    v.color = color;
                    s_particleVertices.push_back(v);
                }
            }
            if (s_particleVertices.empty()) return;
            if (em.loadedPath != em.texturePath) {
                em.loadedPath = em.texturePath;
                em.textureID = em.texturePath.empty() ? 0u : AssetManager::loadTexture(em.texturePath);
            } else if (!em.texturePath.empty() && em.textureID == 0) {
                em.textureID = AssetManager::getTexture(em.texturePath);   // önceki deneme başarısızdı
            }
            MaterialInput m;
            m.baseColor = glm::vec4(1.f);
            m.roughness = 1.f;
            m.unlit = !em.lit;
            m.receiveShadows = em.lit;
            m.doubleSided = true;
            m.vertexColors = true;
            m.alphaMode = em.additive ? AlphaMode3D::Additive : AlphaMode3D::Blend;
            m.sampler = makeSamplerCode(SamplerFilter::Linear, TextureWrap::Clamp);
            m.textures[0] = em.textureID ? em.textureID : softDot(*dev);
            const std::uint32_t quads = static_cast<std::uint32_t>(s_particleVertices.size() / 4);
            for (std::uint32_t first = 0; first < quads; first += kParticleQuads) {
                const std::uint32_t n = std::min(kParticleQuads, quads - first);
                const std::uint32_t stream = dev->streamVertices3D(&s_particleVertices[first * 4], n * 4);
                if (!stream) break;
                DrawItem item;
                item.entity = e;
                item.bounds = bounds;
                applyMaterial(item, m, glm::mat4(1.f));
                item.draw.mesh = s_particleQuads;
                item.draw.vertexStream = stream;
                item.draw.firstIndex = 0;
                item.draw.indexCount = n * 6;
                item.depth = viewDepth(bounds.center());
                s_items.push_back(item);
            }
            s_stats.particles += static_cast<int>(quads);
        });
    }

    // ── Kopyalı çizim anahtarları ───────────────────────────────────────
    s_sort.clear();
    for (std::uint32_t i = 0; i < s_items.size(); ++i) {
        DrawItem& item = s_items[i];
        item.depthKey = batchKey(item.draw, true);
        item.colorKey = batchKey(item.draw, false);
        item.bucket = item.depth > 1.f ? std::min(31u, static_cast<std::uint32_t>(std::log2(item.depth)) + 1u) : 0u;
        if (item.castShadow && !item.transparent) s_sort.push_back({ item.depthKey, 0u, i });
    }
    const auto& casters = s_shadowOrder.sorted();
    // Derisi bükülen, alfa kesmeli ve sprite gölge vericileri haritada
    // kalır. Sis kendi derinlik örneklerini istediğinden tam harita kullanır.
    std::vector<std::uint32_t> rasterCasters;
    if (s_stats.rayTracedShadows)
        for (auto index : casters)
            if (!s_items[index].rayGeometry) rasterCasters.push_back(index);
    const bool fogShadow = env.fog && env.volumetricLight && env.volumetricIntensity > 0.f &&
                           env.volumetricDistance > 0.f && dev->supportsScreenPasses3D();
    const bool useShadowMap = !s_stats.rayTracedShadows || fogShadow;
    const auto& sunCasters = useShadowMap ? casters : rasterCasters;

    // ── Güneş gölgesi: kademeler (CSM) ──────────────────────────────────
    //  Görüş uzaklığı (gölge uzaklığına kadar) dilimlere bölünür; her dilim
    //  gölge atlasının bir karosunda (2 × 2), kendi sınır küresine oturan
    //  ortografik izdüşümle çizilir. Karo, gölge kalitesindeki boydadır: en
    //  uzak kademe bile tek haritalı gölgeden kaba olmaz, yakındakiler çok
    //  daha keskindir. Küre dönüşte değişmez ve doku pikseline oturtulur:
    //  kamera dönerken gölge kenarı titremez. Kademe sonunda bir bant boyunca
    //  sonrakine karışılır (dilim geriye doğru bandı da kapsar).
    Frame3DUniforms frame;
    RenderTargetHandle shadowMap = kDefaultRenderTarget;
    if (sunShadow && (useShadowMap || !sunCasters.empty())) {
        const int cascades = std::clamp(env.shadowCascades, 1, static_cast<int>(RHI::kMaxShadowCascades));
        const int grid = cascades > 1 ? 2 : 1;
        int tileSize = std::clamp(env.shadowSize, RHI::kMinShadowSize, RHI::kMaxShadowSize / grid);
        // Atlas kurulamazsa (bellek, aygıt sınırı) karo küçültülerek denenir.
        shadowMap = acquireShadow(*dev, tileSize * grid);
        while (!shadowMap && tileSize / 2 >= RHI::kMinShadowSize) {
            tileSize /= 2;
            shadowMap = acquireShadow(*dev, tileSize * grid);
        }
        const int size = tileSize * grid;
        const float tileUV = 1.f / static_cast<float>(grid);
        const int taps = env.shadowFilter <= 3 ? 3 : env.shadowFilter >= 7 ? 7 : 5;
        // Normal yönünde kaydırma (texel): çekirdek genişledikçe biraz artar.
        // Fazlası küçük çıkıntıların gölgesini siler (nesne gölgeden kopar).
        const float normalTexels = taps >= 7 ? 2.f : 1.5f;
        constexpr float kSplitLambda = 0.75f;   // logaritmik ↔ eşit bölme karışımı
        constexpr float kCascadeBlend = 0.1f;   // kademe boyunun karışma bandı
        const float nearZ = std::max(view.nearPlane, 0.01f);
        const float farZ = std::min(view.farPlane, std::max(env.shadowDistance, nearZ + 0.1f));
        float splits[RHI::kMaxShadowCascades];
        for (int c = 0; c < cascades; ++c) {
            const float f = static_cast<float>(c + 1) / static_cast<float>(cascades);
            splits[c] = kSplitLambda * nearZ * std::pow(farZ / nearZ, f) + (1.f - kSplitLambda) * (nearZ + (farZ - nearZ) * f);
        }
        splits[cascades - 1] = farZ;
        if (shadowMap) {
            const glm::mat4 camWorld = glm::inverse(view.view);
            const glm::vec3 right(camWorld[0]), up(camWorld[1]);
            const glm::vec3 dir = shadowLight->dir;
            const glm::vec3 lightUp = std::abs(dir.y) > 0.99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);
            const float bias = std::max(env.shadowBias, 0.f);
            s_sunAtlas.begin(shadowMap, grid, tileSize);
            bool anchored = s_shadowCache && viewState.anchorCount == cascades;
            viewState.anchorCount = s_shadowCache ? cascades : 0;
            for (int c = 0; c < cascades; ++c) {
                // Önceki kademenin karışma bandı bu kademede de bulunmalı.
                float z0 = nearZ;
                if (c > 0) {
                    const float previousBegin = c > 1 ? splits[c - 2] : 0.f;
                    z0 = std::max(nearZ, splits[c - 1] - kCascadeBlend * (splits[c - 1] - previousBegin));
                }
                const float z1 = splits[c];
                glm::vec3 corners[8];
                for (int i = 0; i < 2; ++i) {
                    const float z = i == 0 ? z0 : z1;
                    const float halfH = view.orthographic ? view.orthoHeight * 0.5f : z * std::tan(view.fovY * 0.5f);
                    const float halfW = halfH * aspect;
                    const glm::vec3 cc = view.position + camForward * z;
                    corners[i * 4 + 0] = cc - right * halfW - up * halfH;
                    corners[i * 4 + 1] = cc + right * halfW - up * halfH;
                    corners[i * 4 + 2] = cc + right * halfW + up * halfH;
                    corners[i * 4 + 3] = cc - right * halfW + up * halfH;
                }
                glm::vec3 center(0.f);
                for (const glm::vec3& corner : corners) center += corner;
                center /= 8.f;
                float radius = 0.f;
                for (const glm::vec3& corner : corners) radius = std::max(radius, glm::length(corner - center));
                radius = std::ceil(radius * 16.f) / 16.f;   // kare kare titremesin
                // Kenardaki alıcının PCF çekirdeği de karoda kalsın.
                radius *= 1.f + static_cast<float>(taps + 2) / static_cast<float>(tileSize);
                const float back = std::max(50.f, radius * 2.f);   // ışık tarafındaki gölge düşürenler
                const float depthRange = radius * 2.f + back;
                const float texelWorld = 2.f * radius / static_cast<float>(tileSize);
                const float margin = texelWorld * (0.5f * taps + 1.f + bias * normalTexels) +
                                     (taaWanted ? 2.f * radius / std::min(width, height) : 0.f);
                CascadeAnchor& a = viewState.anchors[static_cast<size_t>(c)];
                anchored = anchored && a.direction == dir && a.radius == radius && a.size == tileSize &&
                           a.contains(corners, center, margin, back);
                if (!anchored) {
                    const glm::mat4 lightView = glm::lookAt(center - dir * (radius + back), center, lightUp);
                    glm::mat4 proj = glm::ortho(-radius, radius, -radius, radius, 0.f, depthRange);
                    // Doku pikseline oturtma: kamera döndükçe gölge kenarları kaymaz.
                    glm::vec4 origin = proj * lightView * glm::vec4(0.f, 0.f, 0.f, 1.f);
                    origin *= static_cast<float>(tileSize) * 0.5f;
                    const glm::vec2 offset = (glm::round(glm::vec2(origin)) - glm::vec2(origin)) *
                                             (2.f / static_cast<float>(tileSize));
                    proj[3][0] += offset.x;
                    proj[3][1] += offset.y;
                    a = { lightView, proj * lightView, center, dir, radius, tileSize };
                }
                const int tx = c % grid, ty = c / grid;
                s_sunAtlas.addTile(a.view, a.vp, sunCasters);
                // Kırpma uzayından atlasa: xy karonun UV'si, z derinlik (0..1).
                const glm::vec2 originUV(static_cast<float>(tx) * tileUV, static_cast<float>(ty) * tileUV);
                glm::mat4 tile(1.f);
                tile[0][0] = 0.5f * tileUV;
                tile[1][1] = 0.5f * tileUV;
                tile[2][2] = 0.5f;
                tile[3] = glm::vec4(originUV + glm::vec2(0.5f * tileUV), 0.5f, 1.f);
                frame.cascadeMatrix[c] = tile * a.vp;
                frame.cascadeTexel[c] = glm::vec4(texelWorld * bias * normalTexels, texelWorld * bias / depthRange, originUV);
                frame.cascadeSplits[c] = splits[c];
            }
            for (int c = cascades; c < static_cast<int>(RHI::kMaxShadowCascades); ++c) frame.cascadeSplits[c] = farZ;
            frame.cascadeParams = glm::vec4(static_cast<float>(cascades), kCascadeBlend, static_cast<float>(taps), tileUV);
            frame.shadowMatrix = frame.cascadeMatrix[0];
            frame.shadowParams = glm::vec4(1.f, 0.f, 1.f / static_cast<float>(size), 0.f);
            s_stats.sunShadowCached = s_sunAtlas.submit(*dev, shadowMap);
            s_stats.cascades = cascades;
        }
    }

    // ── Nokta/spot gölge atlası ─────────────────────────────────────────
    //  Spot ışık bir karoda, koninin (biraz genişletilmiş) perspektifiyle;
    //  nokta ışık altı karoda, küpün yüzleriyle. Yüzlerin görüş açısı 90°'den
    //  iki karo pikseli geniştir: PCF örnekleri yüz kenarında karodan taşmaz.
    RenderTargetHandle localShadowMap = kDefaultRenderTarget;
    if (localTiles > 0) {
        const int atlasSize = std::clamp(env.localShadowSize, RHI::kMinShadowSize, RHI::kMaxShadowSize);
        localShadowMap = acquireLocalShadow(*dev, atlasSize);
        if (localShadowMap) {
            const int tileSize = atlasSize / kAtlasGrid;
            const float margin = 1.f / (1.f - 4.f / static_cast<float>(tileSize));
            const float halfTexel = 0.5f / static_cast<float>(atlasSize);
            s_localAtlas.begin(localShadowMap, kAtlasGrid, tileSize);
            std::vector<char> carried;
            for (LightRef& l : lights) {
                if (l.tile < 0) continue;
                const glm::vec3 p(l.gpu.position);
                // Taşıyıcının altındaki çizimler bu ışığın gölgesine girmez.
                if (l.carrier != entt::null) {
                    carried.assign(s_items.size(), 0);
                    for (size_t i = 0; i < s_items.size(); ++i) {
                        entt::entity a = s_items[i].entity;
                        for (int depth = 0; a != entt::null && depth < 256; ++depth, a = parentOf(reg, a))
                            if (a == l.carrier) {
                                carried[i] = 1;
                                break;
                            }
                    }
                }
                const float nearPlane = std::clamp(l.range * 0.005f, 0.02f, 0.5f);
                const bool point = l.type == LightType3D::Point;
                // Koni 80°'den genişse gölge 80°'ye kadar (dışı gölgesiz).
                const float tanHalf = point ? margin : std::tan(std::min(l.outer, glm::radians(80.f))) * margin;
                const glm::mat4 proj = glm::perspective(2.f * std::atan(tanHalf), 1.f, nearPlane, l.range);
                l.gpu.spot.z = 2.f * tanHalf / static_cast<float>(tileSize);
                static const glm::vec3 axes[6] = { { 1.f, 0.f, 0.f }, { -1.f, 0.f, 0.f }, { 0.f, 1.f, 0.f },
                                                   { 0.f, -1.f, 0.f }, { 0.f, 0.f, 1.f }, { 0.f, 0.f, -1.f } };
                for (int face = 0; face < (point ? 6 : 1); ++face) {
                    const glm::vec3 forward = point ? axes[face] : l.dir;
                    const glm::vec3 up = std::abs(forward.y) > 0.99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);
                    const glm::mat4 faceView = glm::lookAt(p, p + forward, up);
                    const glm::mat4 faceVP = proj * faceView;
                    const int tile = l.tile + face;
                    s_localAtlas.addTile(faceView, faceVP, casters, l.carrier != entt::null ? &carried : nullptr);
                    frame.localShadowMatrix[tile] = tileMatrix(tile) * faceVP;
                    const float scale = 1.f / kAtlasGrid;
                    const glm::vec2 origin(static_cast<float>(tile % kAtlasGrid) * scale,
                                           static_cast<float>(tile / kAtlasGrid) * scale);
                    frame.localShadowRect[tile] = glm::vec4(origin + halfTexel, origin + scale - halfTexel);
                }
                ++s_stats.localShadows;
            }
            s_stats.localShadowsCached = s_localAtlas.submit(*dev, localShadowMap);
            const float bias = std::max(env.shadowBias, 0.f);
            frame.localShadowParams = glm::vec4(1.f, 0.003f * bias, 1.f / static_cast<float>(atlasSize), 0.f);
        }
    }

    // ── HDR hattı ───────────────────────────────────────────────────────
    //  Bloom ya da otomatik pozlama açıksa sahne pozlanmış doğrusal renkle
    //  (ton eşlemesiz) çizilir; sonunda resolveHdr. Kayan noktalı hedef ya da
    //  ekran geçişleri yoksa sahne her zamanki gibi (LDR) çizilir.
    const bool bloomOn = env.bloom && env.bloomIntensity > 0.f;
    // Hacimsel ışık sis ve bir güneş ister; saçılan ışık HDR sahneye eklenir.
    const LightRef* volumetricSun = shadowLight ? shadowLight : sun;
    const bool volumetricWanted = env.fog && env.volumetricLight && env.volumetricIntensity > 0.f &&
                                  env.volumetricDistance > 0.f && volumetricSun && dev->supportsScreenPasses3D();
    // Ekran uzayı yansımaları önceki karenin HDR rengini okur: sahne HDR çizilir.
    const bool reflectionsWanted = env.reflections && env.reflectionDistance > 0.f;
    const bool hdr = (bloomOn || env.autoExposure || volumetricWanted || taaWanted || reflectionsWanted) &&
                     dev->supportsScreenPasses3D() &&
                     ensureHdrTargets(*dev, *pooled, bloomOn, env.autoExposure) &&
                     (!env.autoExposure || ensureExposureTargets(*dev, viewState));

    // ── TAA: alt piksel titremesi ───────────────────────────────────────
    //  Ön geçiş, ana geçiş ve gök titremeli izdüşümle çizilir (kırpma
    //  uzayında piksel altı kayma); eleme, gölgeler ve çizgiler titremesiz.
    //  Ön geçiş hızı da yazar; ana geçişten sonra geçmiş bu kareye taşınıp
    //  yeni örnekle karışır (HDR, ton eşlemeden önce). Hız hedefi ya da
    //  geçmiş kurulamazsa FXAA'ya düşülür.
    const bool taa = taaWanted && hdr && ensureDepthTarget(*dev, *pooled, true) &&
                     ensureHistory(*dev, viewState, outputWidth, outputHeight);
    // Geçmiş yalnız bu görüşün bir önceki çiziminde yazıldıysa geçerlidir.
    const bool continuous = taa && viewState.historyRender != 0 && viewState.historyRender == viewState.previousSeen;
    // Titreme kırpma uzayında: x' = x + j.x · w (NDC'de j kadar, pikselde
    // j · boy / 2 kadar kayma; perspektifte de ortografikte de aynı).
    glm::mat4 projection = view.projection;
    glm::vec2 jitterPixels(0.f), jitterNdc(0.f);
    if (taa) {
        // Aynı çıktı alanı daha az örnek aldığında Halton dizisini uzat.
        const auto samples = (kTaaSamples * 10000u + scale * scale - 1) / (scale * scale);
        const std::uint32_t k = viewState.jitterIndex++ % samples + 1;
        jitterPixels = glm::vec2(halton(k, 2) - 0.5f, halton(k, 3) - 0.5f);
        jitterNdc = 2.f * jitterPixels / glm::vec2(static_cast<float>(width), static_cast<float>(height));
        glm::mat4 shift(1.f);
        shift[3][0] = jitterNdc.x;
        shift[3][1] = jitterNdc.y;
        projection = shift * view.projection;
    }
    const glm::mat4 renderViewProj = projection * view.view;

    // ── Kare bilgileri ──────────────────────────────────────────────────
    frame.viewProj = renderViewProj;
    frame.view = view.view;
    frame.cameraPos = glm::vec4(view.position, opt.time);
    // İzdüşümün z satırı ve türü (titreme yalnız x, y'yi kaydırır): ortografikte
    // bakış yönü her pikselde aynıdır; yansıma ışını da derinliği bununla çözer.
    // En büyük mip'i (w) arka uç yansıma kaynağına göre kırpar.
    frame.reflectionProjection = glm::vec4(projection[2][2], projection[3][2], view.orthographic ? 1.f : 0.f, 16.f);
    const float ambient = std::max(env.ambientIntensity, 0.f);
    frame.ambientSky = glm::vec4(srgbToLinear(env.ambientSky) * ambient, std::max(env.exposure, 1e-3f));
    // w: ton eşleme kipi (tone3d.glsl): 0 doğrusal, 1 ACES; +2 HDR çıkışı.
    frame.ambientGround = glm::vec4(srgbToLinear(env.ambientGround) * ambient,
                                    (env.toneMap == ToneMap3D::ACES ? 1.f : 0.f) + (hdr ? 2.f : 0.f));
    if (env.fog) {
        frame.fogColor = glm::vec4(displayToScene(env.fogColor, env), 1.f);
        frame.fogParams = glm::vec4(env.fogStart, std::max(env.fogEnd, env.fogStart + 1e-3f), env.fogDensity, 0.f);
    }
    // Yönlü ışıklar Frame3D'ye, nokta/spot ışıklar kümelenmiş bloğa
    // (color.w: 0 gölgesiz, 1 güneşin gölgesi, 2 + atlasın ilk karosu).
    s_localLights.clear();
    size_t directionalCount = 0;
    for (const LightRef& l : lights) {
        Light3DGPU gpu = l.gpu;
        float shadow = 0.f;
        if (l.type == LightType3D::Directional) {
            shadow = l.shadow && (shadowMap || s_stats.rayTracedShadows) ? 1.f : 0.f;
            if (l.shadow && s_stats.rayTracedShadows) {
                gpu.spot.z = rasterCasters.empty() ? 0.f : 1.f;
                gpu.spot.w = std::tan(glm::radians(std::clamp(env.sunSize, 0.f, 5.f)));
            }
        } else if (l.tile >= 0 && localShadowMap) shadow = 2.f + static_cast<float>(l.tile);
        gpu.color.w = shadow;
        if (l.type == LightType3D::Directional) frame.lights[directionalCount++] = gpu;
        else s_localLights.push_back(gpu);
    }
    frame.fogParams.w = static_cast<float>(directionalCount);
    s_stats.clusteredLights = static_cast<int>(LightClusters::build(
        s_localLights.data(), s_localLights.size(), view.view, projection, s_clusters, !s_clusteredLights));

    // Gök: panorama, ortam ışığı ve yansımaların kaynağı.
    const SkyPanorama::Info* panorama = nullptr;
    const float skyBrightness = std::max(env.skyBrightness, 0.f);
    const float skyAngle = glm::radians(env.skyRotation);
    frame.envRotation = glm::vec4(std::cos(skyAngle), std::sin(skyAngle), skyBrightness, 0.f);
    if (physicalSky) {
        // Güneş yoksa 40° yükseklikte, -Z yönünde varsayılır (ışık vermez).
        const glm::vec3 toSun = sun ? -sun->dir : glm::vec3(0.f, std::sin(0.7f), -std::cos(0.7f));
        PhysicalSky::Settings ps;
        ps.sunElevation = std::asin(std::clamp(toSun.y, -1.f, 1.f));
        ps.haze = env.skyHaze;
        ps.groundAlbedo = srgbToLinear(env.skyGround);
        ps.radiance = PhysicalSky::radianceForSun(sunLuminance, env.skyHaze) * skyBrightness;
        ps.exposure = std::max(env.exposure, 1e-3f);
        ps.aces = env.toneMap == ToneMap3D::ACES;
        panorama = SkyPanorama::physical(ps);
        // Panorama güneşi -Z'de üretilir: güneşin yatay yönüne döndürülür
        // (panoramaDir(güneş) = -Z). Parlaklık dokuda; çarpan 1.
        const glm::vec2 h(toSun.x, toSun.z);
        const float len = glm::length(h);
        const glm::vec2 n = len > 1e-6f ? h / len : glm::vec2(0.f, -1.f);
        frame.envRotation = glm::vec4(-n.y, -n.x, 1.f, 0.f);
    } else if (!env.skyTexture.empty()) {
        panorama = SkyPanorama::get(env.skyTexture);
    }
    if (env.skyLighting && env.background == Background3D::Sky) {   // görünen gökten
        frame.skyTop = glm::vec4(srgbToLinear(env.skyTop), 1.f);
        frame.skyHorizon = glm::vec4(srgbToLinear(env.skyHorizon), 1.f);
        frame.skyGround = glm::vec4(srgbToLinear(env.skyGround), 1.f);
        // 1: renk geçişi, 2: panorama resmi, 3: fiziksel gök (doku ekran renkleri; ışınımı sahne biriminde).
        const float mode = panorama ? (physicalSky ? 3.f : 2.f) : 1.f;
        frame.envParams = glm::vec4(mode, panorama ? static_cast<float>(panorama->mipLevels - 1) : 0.f, ambient, 1.f);
        if (panorama) {
            const float gain = physicalSky ? 1.f : std::pow(skyBrightness, 2.2f);
            for (int k = 0; k < 9; ++k)
                frame.irradiance[k] = glm::vec4(panorama->irradiance[static_cast<size_t>(k)] * gain, 0.f);
        }
    }
    // Fiziksel gökte sisin rengi göğün o yöndeki rengidir (shader dokudan okur).
    if (env.fog && physicalSky && panorama) frame.fogColor.w = 2.f;

    // ── Derinlik ön geçişi ve ortam gölgesi (GTAO) ──────────────────────
    //  Görünen opak (kesik olmayan) çizimlerin derinliği ayrı bir hedefe
    //  (ortam gölgesi, hacimsel ışık, TAA ya da ekran uzayı yansımaları
    //  açıksa); ondan görüş uzayı konumu ve normali kurulup ortam gölgesi
    //  hesaplanır, derinliğe duyarlı bulanıklıkla gürültüsü söndürülür. Ana
    //  geçiş onu yalnız dolaylı ışığa uygular.
    TextureHandle occlusion = kInvalidTexture;
    TextureHandle volumetricLight = kInvalidTexture;
    Screen3DUniforms volumetricUniforms;   // yürüyüş, bulanıklık ve büyütme ortak
    const bool occlusionWanted = env.ambientOcclusion && env.aoRadius > 0.f;
    const bool volumetricOn = volumetricWanted && hdr;
    const bool reflectionsHdr = reflectionsWanted && hdr && !s_stats.rayTracedReflections;
    const bool prepass = (occlusionWanted || volumetricOn || taa || reflectionsHdr) && dev->supportsScreenPasses3D() &&
                         ensureDepthTarget(*dev, *pooled, taa);
    const bool reflectionsOn = reflectionsHdr && prepass;
    if (taa) s_stats.moving = previousModels(viewState, continuous);
    if (prepass) {
        Frame3DUniforms depthFrame;
        depthFrame.viewProj = renderViewProj;
        depthFrame.view = view.view;
        depthFrame.cameraPos = glm::vec4(view.position, opt.time);
        if (taa) {   // hız: önceki karenin titremesiz VP'si ve bu karenin titremesi
            depthFrame.previousViewProj = continuous ? viewState.previousViewProj : viewProj;
            depthFrame.jitter = glm::vec4(jitterNdc, 0.f, 0.f);
        }
        dev->bindRenderTarget(pooled->depth);
        dev->clear(1.f, 1.f, 1.f, 1.f);
        dev->begin3D(depthFrame, kDefaultRenderTarget);
        // Yalnız derinlik: kopya grubuna göre, grup içinde önden arkaya.
        s_sort.clear();
        for (std::uint32_t i = 0; i < s_items.size(); ++i) {
            const DrawItem& item = s_items[i];
            const auto flags = static_cast<std::uint32_t>(std::max(item.draw.object.material.w, 0.f));
            if (item.visible && !item.transparent && !(flags & Material3DFlags::Cutout))
                s_sort.push_back({ item.depthKey, depthBits(item.depth), i });
        }
        const auto& depthOrder = s_depthOrder.sorted();
        Batcher batch(*dev, true);
        for (std::uint32_t i : depthOrder) {
            Mesh3DDraw d = s_items[i].draw;
            d.blend = Blend3D::Opaque;
            d.depthWrite = true;
            d.depthTest = true;
            if (taa) d.object.normalMatrix = s_previousModels[i];   // hız geçişinde önceki model
            batch.add(d);
        }
        batch.flush();
        s_stats.drawCalls += batch.calls();
        s_stats.depthDraws = static_cast<int>(depthOrder.size());
        dev->end3D();
    }
    const int ow = occlusionExtent(width), oh = occlusionExtent(height);
    const glm::vec4 sparseTexel(1.f / static_cast<float>(ow), 1.f / static_cast<float>(oh), 1.f / static_cast<float>(width),
                                1.f / static_cast<float>(height));
    if (occlusionWanted && prepass &&
        ensurePair(*dev, *pooled, pooled->occlusion, pooled->occlusionFailed, RenderTargetFormat::RGBA8, "ortam gölgesi")) {
        ScreenPass3DDesc ao;
        ao.pass = ScreenPass3D::Occlusion;
        ao.depth = pooled->depth;
        Screen3DUniforms& u = ao.uniforms;
        u.invProjection = glm::inverse(projection);   // derinlik titremeli izdüşümle çizildi
        u.projection = glm::vec4(projection[0][0], projection[1][1], view.orthographic ? 1.f : 0.f, 0.f);
        // xy: çıktının (ortam gölgesi) texel'i, zw: derinliğin texel'i.
        u.texel = sparseTexel;
        // Yarıçap, üs, en büyük yarıçap (ekran yüksekliğinin oranı), sönme başlangıcı.
        u.params[0] = glm::vec4(env.aoRadius, std::clamp(env.aoPower, 0.f, 8.f), 0.15f, 0.615f);
        u.params[1] = glm::vec4(3.f, 4.f, 0.f, 0.f);   // dilim × adım
        u.params[2] = glm::vec4(static_cast<float>(kOcclusionScale), 0.f, 0.f, 0.f);
        dev->bindRenderTarget(pooled->occlusion[0]);
        bool ok = dev->drawScreenPass3D(ao);
        if (ok) {
            ScreenPass3DDesc blur = ao;
            blur.pass = ScreenPass3D::OcclusionBlur;
            blur.source = dev->renderTargetTexture(pooled->occlusion[0]);
            dev->bindRenderTarget(pooled->occlusion[1]);
            ok = dev->drawScreenPass3D(blur);
        }
        if (ok) {
            occlusion = dev->renderTargetTexture(pooled->occlusion[1]);
            // Ana geçişin pikseli → ortam gölgesi UV'si (yarım boy, çift doğrusal).
            // AO texel'i i derinlik pikseli k·i'nin değeridir: piksel p, AO'da p / k
            // konumunu okusun diye (k - 1) / 2 piksel kaydırılır.
            frame.occlusionParams = glm::vec4(1.f, 1.f / static_cast<float>(ow * kOcclusionScale),
                                              1.f / static_cast<float>(oh * kOcclusionScale),
                                              0.5f * static_cast<float>(kOcclusionScale - 1));
            s_stats.occlusion = true;
        }
    }

    // ── Hacimsel güneş ışığı ────────────────────────────────────────────
    //  Ön geçişin derinliğinden her (seyrek) piksel için ışın kurulur ve
    //  güneşin gölge kademeleri içinden yürünür; sis çarpanının adım başına
    //  artışı adımdaki noktanın görünürlüğüyle toplanır. 4 × 4 titreme
    //  bulanıklıkla söner (komşunun sonucu bu ışının uzunluğuna taşınarak);
    //  sonuç ana geçişten sonra tam boya büyütülür, pikselin kendi yönünün
    //  fazıyla sahneye eklenir.
    if (volumetricOn && prepass &&
        ensurePair(*dev, *pooled, pooled->volumetric, pooled->volumetricFailed, RenderTargetFormat::RGBA16F,
                   "hacimsel ışık")) {
        Screen3DUniforms& u = volumetricUniforms;
        u.invProjection = glm::inverse(projection);
        u.projection = glm::vec4(projection[0][0], projection[1][1], view.orthographic ? 1.f : 0.f, 0.f);
        u.texel = sparseTexel;
        const glm::vec3 toSun = glm::normalize(glm::mat3(view.view) * -volumetricSun->dir);
        const float g = std::clamp(env.volumetricAnisotropy, -0.9f, 0.9f);
        u.params[0] = glm::vec4(toSun, g);
        const glm::vec3 sunLight = glm::max(glm::vec3(volumetricSun->gpu.color), glm::vec3(0.f));
        const float distance = std::min(env.volumetricDistance, std::max(view.farPlane, 1.f));
        u.params[1] = glm::vec4(sunLight * (frame.ambientSky.w * std::min(env.volumetricIntensity, 16.f)), distance);
        const bool exponential = env.fogDensity > 0.f;
        u.params[2] = glm::vec4(static_cast<float>(kOcclusionScale), static_cast<float>(kVolumetricSteps),
                                exponential ? 1.f : 0.f, env.fogDensity);
        const float fogEnd = std::max(env.fogEnd, env.fogStart + 1e-3f);
        int cascades = 0;
        float clampExtent = 0.f;
        if (shadowMap && volumetricSun == shadowLight && frame.cascadeParams.x > 0.5f) {
            // Kademe matrisleri görüş uzayından (kameranın tersiyle), derinlik
            // sapması z'ye katılır; kıstırma payı yarım atlas texel'i.
            const glm::mat4 invView = glm::inverse(view.view);
            const float margin = 0.5f * frame.shadowParams.z;
            cascades = static_cast<int>(frame.cascadeParams.x + 0.5f);
            clampExtent = frame.cascadeParams.w - 2.f * margin;
            for (int c = 0; c < cascades; ++c) {
                glm::mat4 bias(1.f);
                bias[3][2] = -frame.cascadeTexel[c].y;
                u.shadowMatrix[c] = bias * frame.cascadeMatrix[c] * invView;
                u.shadowRect[c] = glm::vec4(glm::vec2(frame.cascadeTexel[c].z, frame.cascadeTexel[c].w) + margin,
                                            frame.cascadeSplits[c], 0.f);
            }
        }
        u.params[3] = glm::vec4(env.fogStart, 1.f / std::max(fogEnd - env.fogStart, 1e-4f), static_cast<float>(cascades),
                                clampExtent);
        ScreenPass3DDesc march;
        march.pass = ScreenPass3D::Volumetric;
        march.depth = pooled->depth;
        march.shadowMap = shadowMap;
        march.uniforms = u;
        dev->bindRenderTarget(pooled->volumetric[0]);
        bool ok = dev->drawScreenPass3D(march);
        if (ok) {
            ScreenPass3DDesc blur;   // ışın uzunluğu yürüyüşün sonucunda
            blur.pass = ScreenPass3D::VolumetricBlur;
            blur.source = dev->renderTargetTexture(pooled->volumetric[0]);
            blur.uniforms = u;
            dev->bindRenderTarget(pooled->volumetric[1]);
            ok = dev->drawScreenPass3D(blur);
        }
        if (ok) volumetricLight = dev->renderTargetTexture(pooled->volumetric[1]);
    }

    // ── Ana geçiş ───────────────────────────────────────────────────────
    const bool sky = env.background == Background3D::Sky && opt.drawSky && !opt.transparent;
    const bool transparentBg = opt.transparent || env.background == Background3D::Transparent;
    dev->bindRenderTarget(target);
    if (transparentBg) {
        dev->clear(0.f, 0.f, 0.f, 0.f);
    } else {
        const glm::vec4 bg = scene.settings().environment.background;
        // HDR'de ton eşlemeden sonra aynı renk görünsün diye tersiyle.
        const glm::vec3 c = hdr ? displayToHdr(glm::vec3(bg), env) : glm::vec3(bg);
        dev->clear(c.r, c.g, c.b, 1.f);
    }
    Pass3DDesc pass;
    pass.shadowMap = shadowMap;
    pass.localShadowMap = localShadowMap;
    pass.environment = panorama ? panorama->texture : kInvalidTexture;
    pass.occlusion = occlusion;
    pass.lights = &s_clusters;
    pass.probes = probes.texture;
    frame.probeOrigin = probes.origin;
    frame.probeGrid = probes.grid;
    if (s_stats.rayTracedReflections || s_stats.rayTracedShadows) {
        frame.rayParams = glm::vec4(s_stats.rayTracedReflections ? std::min(env.reflectionDistance, 10000.f) : 0.f,
                                    s_stats.rayTracedReflections ? std::clamp(env.reflectionRoughness, 0.f, 1.f) : 0.f,
                                    taa ? static_cast<float>(viewState.jitterIndex % 64u + 1u) : 0.f,
                                    s_stats.rayTracedShadows ? std::min(env.shadowDistance, 10000.f) : 0.f);
        s_stats.reflections = s_stats.rayTracedReflections;
    }
    // ── Ekran uzayı yansımaları ─────────────────────────────────────────
    //  Ana geçiş yansıma ışınlarını ön geçişin derinliğinde ekranda yürür;
    //  çarpan ışının rengi görüşün önceki karesinden (o karenin viewProj'uyla
    //  taşınarak) okunur. Kaynak her karenin sonunda yazılır (aşağıda); bu
    //  görüşün önceki çiziminde aynı boyda yazılmadıysa yansıma bu karede yok.
    if (reflectionsOn && viewState.reflection && viewState.reflectionRender != 0 &&
        viewState.reflectionRender == viewState.previousSeen && viewState.reflectionWidth == width &&
        viewState.reflectionHeight == height) {
        pass.reflection = dev->renderTargetTexture(viewState.reflection);
        pass.reflectionDepth = pooled->depth;
        frame.previousViewProj = viewState.reflectionViewProj;
        frame.reflectionParams = glm::vec4(1.f, env.reflectionDistance, std::max(env.reflectionThickness, 1e-3f),
                                           std::clamp(env.reflectionRoughness, 0.f, 1.f));
        const glm::vec2 texel = texelOf(width, height);
        frame.reflectionTarget = glm::vec4(static_cast<float>(width), static_cast<float>(height), texel);
        // TAA'da adımların titremesi kareyle değişir (geçmiş biriktirir).
        const float noise = taa ? 5.588238f * static_cast<float>(viewState.jitterIndex % 64u) : 0.f;
        frame.reflectionSource = glm::vec4(1.f / std::max(viewState.reflectionExposure, 1e-6f), kReflectionSteps, noise,
                                           kReflectionEdge);
        s_stats.reflections = true;
    }
    dev->begin3DPass(frame, pass);
    if (sky) {
        Sky3DUniforms s;
        s.invViewProj = glm::inverse(renderViewProj);
        s.top = glm::vec4(env.skyTop, 1.f);
        s.horizon = glm::vec4(env.skyHorizon, 1.f);
        s.ground = glm::vec4(env.skyGround, 1.f);
        if (panorama) s.panorama = glm::vec4(1.f, frame.envRotation.x, frame.envRotation.y, physicalSky ? 1.f : skyBrightness);
        // Disk: renk geçişinde ve fiziksel gökte (panorama resminde güneş resimdedir).
        // Fiziksel gökte rengi atmosferden geçmiş ışığın rengi; ufkun altında çizilmez.
        const glm::vec3 sunLight = sun ? glm::vec3(sun->gpu.color) : glm::vec3(0.f);
        const float peak = std::max({ sunLight.r, sunLight.g, sunLight.b });
        if (sun && env.sunDisk && (!panorama || physicalSky) && peak > 1e-6f) {
            const float radius = glm::radians(std::clamp(env.sunSize, 0.05f, 30.f));
            s.sunDir = glm::vec4(-glm::vec3(sun->dir), std::cos(radius));
            s.sunColor = glm::vec4(glm::pow(sunLight / peak, glm::vec3(1.f / 2.2f)), 1.f);
            if (hdr) {
                // HDR'de disk gerçek ışınımıyla: ışığın rengi güneşe dik yüzeyin
                // ışınımı / π'dir (E = π · renk); disk Ω katı açısını örttüğünden
                // L = E / Ω. Pozlanır; half float'ın sınırı aşılmasın diye kırpılır.
                const float solidAngle = 2.f * glm::pi<float>() * (1.f - std::cos(radius));
                s.top.w = std::min(peak * glm::pi<float>() / std::max(solidAngle, 1e-9f) * frame.ambientSky.w, 30000.f);
            }
        } else {
            s.sunColor.w = 0.f;
        }
        dev->drawSky3D(s);
    }
    // Opak (kesikliler sonda): uzaklık kovası önden arkaya (erken derinlik
    // testi), kova içinde kopya grubu art arda, grup içinde yine önden arkaya.
    // Anahtar: 1 bit kesikli, 5 bit kova, grubun 58 biti (kalan bitlerin
    // çakışması yalnız sırayı etkiler; birleştirmeye sameBatch karar verir).
    s_sort.clear();
    for (std::uint32_t i = 0; i < s_items.size(); ++i) {
        const DrawItem& item = s_items[i];
        if (!item.visible || item.transparent) continue;
        const bool cut = item.draw.object.material.w >= 0.f &&
                         (static_cast<std::uint32_t>(item.draw.object.material.w) & Material3DFlags::Cutout);
        const std::uint64_t key = (cut ? 1ull << 63 : 0ull) | (static_cast<std::uint64_t>(item.bucket) << 58) |
                                  (item.colorKey >> 6);
        s_sort.push_back({ key, depthBits(item.depth), i });
    }
    const auto& colorOrder = s_colorOrder.sorted();
    {
        Batcher batch(*dev, false);
        for (std::uint32_t i : colorOrder) batch.add(s_items[i].draw);
        batch.flush();
        s_stats.drawCalls += batch.calls();
    }
    s_stats.draws += static_cast<int>(colorOrder.size());
    // HDR'de çizgiler (editör ızgarası, gizmo) ton eşlemeden sonra ekran
    // renginde çizilir: pozlama ölçümünü etkilemez, parlamaz.
    if (hasLines && !hdr) dev->drawLines3D(opt.lines, opt.lineCount, true);
    s_order.clear();
    for (std::uint32_t i = 0; i < s_items.size(); ++i)
        if (s_items[i].visible && s_items[i].transparent) s_order.push_back(i);
    std::sort(s_order.begin(), s_order.end(),
              [](std::uint32_t a, std::uint32_t b) { return s_items[a].depth > s_items[b].depth; });
    drawItems(*dev, s_items, s_order);
    s_stats.draws += static_cast<int>(s_order.size());
    s_stats.drawCalls += static_cast<int>(s_order.size());
    if (hasOverlayLines && !hdr) dev->drawLines3D(opt.overlayLines, opt.overlayLineCount, false);
    dev->end3D();
    if (volumetricLight) {
        // Saçılan ışık tam boya büyütülüp sahneye örtüsüyle çarpılarak eklenir
        // (saydam arka plana ışık eklenmez; örtü değişmez).
        ScreenPass3DDesc apply;
        apply.pass = ScreenPass3D::VolumetricApply;
        apply.depth = pooled->depth;
        apply.source = volumetricLight;
        apply.addByCoverage = true;
        apply.uniforms = volumetricUniforms;
        s_stats.volumetric = dev->drawScreenPass3D(apply);
    }
    if (opt.culledOut) *opt.culledOut += s_stats.culled;
    Renderer2D::addDrawCalls(static_cast<unsigned int>(s_stats.drawCalls));

    // ── TAA: geçmiş bu kareye taşınıp yeni örnekle karışır ──────────────
    //  Sonuç görüşün yeni geçmişidir; bloom, göz uyumu ve ton eşleme onu okur.
    TextureHandle sceneColor = dev->renderTargetTexture(target);
    if (taa && prepass) {
        const int next = 1 - viewState.historyCurrent;
        // Gök pikselleri yalnız kameranın dönüşüyle taşınır (sonsuzdaki
        // nokta): bu karenin NDC'si → önceki karenin kırpma uzayı.
        const glm::mat4 rotation = view.projection * glm::mat4(glm::mat3(view.view));
        ScreenPass3DDesc resolve;
        resolve.pass = ScreenPass3D::Temporal;
        resolve.source = sceneColor;
        resolve.depth = pooled->depth;
        resolve.aux[0] = continuous ? dev->renderTargetTexture(viewState.history[viewState.historyCurrent])
                                    : kInvalidTexture;
        resolve.aux[1] = dev->renderTargetTexture(pooled->depth);   // hız
        resolve.uniforms.invProjection = (continuous ? viewState.previousRotation : rotation) * glm::inverse(rotation);
        resolve.uniforms.texel = glm::vec4(texelOf(outputWidth, outputHeight), texelOf(width, height));
        const float blend = continuous ? std::max(kTaaBlend, 1.f / static_cast<float>(viewState.historyFrames + 1)) : 1.f;
        resolve.uniforms.params[0] = glm::vec4(jitterPixels, blend, continuous ? 1.f : 0.f);
        resolve.uniforms.params[1] = glm::vec4(kTaaClip, kTaaBlendMotion, 1.f / kTaaMotionPixels,
                                               upscaling ? 1.f : 0.f);
        // Kaynak örnek başına daha dar bir çekirdek ve alt piksel yakınlığına
        // göre güven. Ayarlar yalnız iç çözünürlük düşükken etkindir.
        resolve.uniforms.params[2].x = 2.29f * 100.f / static_cast<float>(scale);
        dev->bindRenderTarget(viewState.history[next]);
        if (dev->drawScreenPass3D(resolve)) {
            viewState.historyCurrent = next;
            viewState.historyRender = s_renderCount;
            viewState.historyFrames = continuous ? std::min(viewState.historyFrames + 1, 1u << 20) : 1u;
            viewState.previousViewProj = viewProj;
            viewState.previousRotation = rotation;
            sceneColor = dev->renderTargetTexture(viewState.history[next]);
            s_stats.temporal = true;
            s_stats.temporalUpscale = upscaling;
        }
    }
    // ── Ekran uzayı yansımalarının kaynağı: bu karenin HDR sahnesi ─────
    //  (TAA'dan sonra, ton eşleme ve çizgilerden önce) mip zincirine kopyalanır;
    //  pürüzlü yüzeyler yansımayı koninin izine uygun düzeyden okur.
    if (reflectionsOn && ensureReflection(*dev, viewState, width, height)) {
        ScreenPass3DDesc copy;
        copy.pass = ScreenPass3D::Copy;
        copy.source = sceneColor;
        dev->bindRenderTarget(viewState.reflection);
        if (dev->drawScreenPass3D(copy) && dev->generateTargetMips(viewState.reflection)) {
            viewState.reflectionRender = s_renderCount;
            viewState.reflectionViewProj = viewProj;
            viewState.reflectionExposure = frame.ambientSky.w;
        } else {
            viewState.reflectionRender = 0;
        }
    }
    // TAA istenip uygulanamadıysa (hedef kurulamadı) FXAA.
    const bool fxaa = env.antialias == Antialias3D::FXAA || (taaWanted && !s_stats.temporal);

    // ── HDR: ton eşleme (ardından çizgiler ekran renginde) ──────────────
    TextureHandle finalSource = sceneColor;
    if (hdr) {
        if (!hasLines && !hasOverlayLines && !fxaa) {   // ara hedefsiz: doğrudan bağlı hedefe
            s_stats.hdr = resolveHdr(*dev, *pooled, viewState, env, opt.exposureDeltaTime, sceneColor, output,
                                     transparentBg);
            if (s_stats.hdr) return true;
        } else if ((s_stats.hdr = resolveHdr(*dev, *pooled, viewState, env, opt.exposureDeltaTime, sceneColor,
                                             pooled->resolved, false))) {
            finalSource = dev->renderTargetTexture(pooled->resolved);
            if (hasLines || hasOverlayLines) {
                // Ton eşlenmiş renk sahne hedefine geri yazılır (derinliği
                // korunur); çizgiler onun üstüne derinlik testiyle. Saydam
                // nesnelerden sonra çizildiklerinden camın ardında kısılmazlar.
                ScreenPass3DDesc copy;
                copy.pass = ScreenPass3D::Copy;
                copy.source = finalSource;
                dev->bindRenderTarget(target);
                if (dev->drawScreenPass3D(copy)) {
                    Frame3DUniforms lineFrame = frame;
                    lineFrame.viewProj = viewProj;   // çizgiler titremesiz (TAA'dan sonra)
                    lineFrame.ambientGround.w -= 2.f;
                    dev->begin3D(lineFrame, kDefaultRenderTarget);
                    if (hasLines) dev->drawLines3D(opt.lines, opt.lineCount, true);
                    if (hasOverlayLines) dev->drawLines3D(opt.overlayLines, opt.overlayLineCount, false);
                    dev->end3D();
                    finalSource = dev->renderTargetTexture(target);
                }
            }
        }
        if (!s_stats.hdr) {
            static bool warned = false;
            if (!warned) LOG_ERROR("3D HDR hattı çizilemedi: sahne ton eşlemesiz aktarılıyor");
            warned = true;
            finalSource = dev->renderTargetTexture(target);
        }
    }

    // ── Bağlı hedefe aktarma (kenar yumuşatmayla ya da düz kopya) ───────
    dev->bindRenderTarget(output);
    if (fxaa && dev->supportsScreenPasses3D()) {
        ScreenPass3DDesc aa;
        aa.pass = ScreenPass3D::Antialias;
        aa.source = finalSource;
        aa.premultiplied = transparentBg;
        const glm::vec2 texel(1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
        aa.uniforms.texel = glm::vec4(texel, texel);
        // Alt piksel gücü, kenar eşiği, en küçük eşik (FXAA 3.11 "yüksek").
        aa.uniforms.params[0] = glm::vec4(0.75f, 0.125f, 0.0625f, 0.f);
        s_stats.antialiased = dev->drawScreenPass3D(aa);
    }
    if (!s_stats.antialiased) {
        FullscreenDesc copy;
        copy.pass = PostPass::Copy;
        copy.textures[0] = finalSource;
        copy.premultiplied = transparentBg;
        copy.overwritesTarget = !transparentBg;
        dev->drawFullscreen(copy);
    }
    return true;
}

}  // namespace Renderer3D

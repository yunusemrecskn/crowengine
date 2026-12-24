// ══════════════════════════════════════════════════════════════════════════════
//  test_light_clusters — kümelenmiş yerel ışıkların (Renderer3D/LightClusters)
//  işlemci testleri. Asıl özellik tutuculuk: bir ışığın katkı verdiği, görüntüde
//  olan her nokta o ışığın karosunda ve derinlik kovasında olmalı (yoksa ışık o
//  pikselde kaybolur). Rastgele kameralar (perspektif, kaydırılmış, ortografik)
//  ve ışıklar (nokta, 1°–89° spot, kamerayı içeren, kameranın düzlemini kesen)
//  örneklenir; sınırlayıcı küreler, NDC dikdörtgenleri, sıralama, kümelemesiz
//  kip, sınırlar ve geçersiz girdiler ayrıca denetlenir.
// ══════════════════════════════════════════════════════════════════════════════
#include "Renderer3D/LightClusters.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

long long s_checks = 0;

void require(bool ok, const std::string& why) {
    ++s_checks;
    if (!ok) throw std::runtime_error(why);
}

std::mt19937 s_rng(20261214);
float uniform(float a, float b) { return std::uniform_real_distribution<float>(a, b)(s_rng); }

glm::vec3 randomUnit() {
    for (;;) {
        const glm::vec3 v(uniform(-1.f, 1.f), uniform(-1.f, 1.f), uniform(-1.f, 1.f));
        const float l = glm::length(v);
        if (l > 1e-3f && l <= 1.f) return v / l;
    }
}

glm::vec3 randomInBall(const glm::vec3& c, float r) {
    for (;;) {
        const glm::vec3 v(uniform(-1.f, 1.f), uniform(-1.f, 1.f), uniform(-1.f, 1.f));
        if (glm::dot(v, v) <= 1.f) return c + v * r;
    }
}

// spot.w: testin etiketi (shader okumaz); bloktaki yeri bulmak için.
Light3DGPU pointLight(const glm::vec3& p, float range, int tag) {
    Light3DGPU l;
    l.position = glm::vec4(p, 1.f);
    l.direction = glm::vec4(0.f, 0.f, -1.f, range);
    l.color = glm::vec4(1.f, 1.f, 1.f, 0.f);
    l.spot = glm::vec4(0.f, 0.f, 0.f, static_cast<float>(tag));
    return l;
}

Light3DGPU spotLight(const glm::vec3& p, const glm::vec3& dir, float range, float outer, int tag) {
    Light3DGPU l = pointLight(p, range, tag);
    l.position.w = 2.f;
    l.direction = glm::vec4(glm::normalize(dir), range);
    l.spot = glm::vec4(std::cos(outer * 0.8f), std::cos(outer), 0.f, static_cast<float>(tag));
    return l;
}

// Shader'ın katkı koşulu (mesh3d.frag shadeLight): menzil içinde ve spotta dış
// koninin içinde. NoL'ye bakılmaz (her yöndeki yüzey için tutucu).
bool affects(const Light3DGPU& l, const glm::vec3& p) {
    const glm::vec3 d = glm::vec3(l.position) - p;
    const float dist = glm::length(d);
    if (dist >= std::max(l.direction.w, 1e-4f)) return false;
    if (static_cast<int>(l.position.w + 0.5f) == 2) {
        const glm::vec3 L = d / std::max(dist, 1e-4f);
        if (glm::dot(-L, glm::normalize(glm::vec3(l.direction))) <= l.spot.y) return false;
    }
    return true;
}

int indexOf(const Lights3DUniforms& b, int tag) {
    const int n = static_cast<int>(b.info.x + 0.5f);
    for (int k = 0; k < n; ++k)
        if (static_cast<int>(b.lights[k].spot.w + 0.5f) == tag) return k;
    return -1;
}

struct Camera {
    glm::mat4 view{ 1.f }, proj{ 1.f };
    float nearPlane = 0.1f, farPlane = 100.f;
    bool ortho = false;
    glm::mat4 viewProj() const { return proj * view; }
};

Camera randomCamera(int kind) {
    Camera c;
    const glm::vec3 eye(uniform(-20.f, 20.f), uniform(-5.f, 15.f), uniform(-20.f, 20.f));
    glm::vec3 forward = randomUnit();
    const glm::vec3 up = std::abs(forward.y) > 0.98f ? glm::vec3(1.f, 0.f, 0.f) : glm::vec3(0.f, 1.f, 0.f);
    c.view = glm::lookAt(eye, eye + forward, up);
    c.nearPlane = uniform(0.03f, 1.f);
    c.farPlane = uniform(30.f, 200.f);
    const float aspect = uniform(0.5f, 2.5f);
    if (kind == 2) {   // ortografik (yakın düzlem kameranın arkasında da olabilir)
        c.ortho = true;
        const float h = uniform(2.f, 40.f);
        c.nearPlane = uniform(-10.f, 0.5f);
        c.proj = glm::ortho(-h * aspect * 0.5f, h * aspect * 0.5f, -h * 0.5f, h * 0.5f, c.nearPlane, c.farPlane);
        return c;
    }
    c.proj = glm::perspective(glm::radians(uniform(20.f, 120.f)), aspect, c.nearPlane, c.farPlane);
    if (kind == 1) {   // TAA titreşimi ya da kaydırılmış (asimetrik) görüş
        c.proj[2][0] += uniform(-0.3f, 0.3f);
        c.proj[2][1] += uniform(-0.3f, 0.3f);
    }
    return c;
}

// Görüntüde mi (NDC -1..1, derinlik yakın..uzak düzlem arasında).
bool visible(const Camera& c, const glm::vec3& p) {
    const glm::vec4 clip = c.viewProj() * glm::vec4(p, 1.f);
    if (!(clip.w > 1e-6f)) return false;
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    if (std::abs(ndc.x) > 1.f || std::abs(ndc.y) > 1.f) return false;
    const float depth = -(c.view * glm::vec4(p, 1.f)).z;
    return depth >= c.nearPlane && depth <= c.farPlane;
}

float viewDepth(const Camera& c, const glm::vec3& p) { return -(c.view * glm::vec4(p, 1.f)).z; }

// ── Sınırlayıcı küreler ─────────────────────────────────────────────────────
void boundsChecks() {
    const Light3DGPU point = pointLight({ 1.f, 2.f, 3.f }, 4.f, 0);
    const LightClusters::Sphere ps = LightClusters::bounds(point);
    require(ps.center == glm::vec3(1.f, 2.f, 3.f) && ps.radius == 4.f, "nokta ışığın küresi (konum, menzil)");
    long long samples = 0;
    for (int degrees = 1; degrees <= 89; ++degrees) {
        const float outer = glm::radians(static_cast<float>(degrees));
        const glm::vec3 apex(uniform(-5.f, 5.f), uniform(-5.f, 5.f), uniform(-5.f, 5.f));
        const glm::vec3 dir = randomUnit();
        const float range = uniform(0.2f, 20.f);
        const Light3DGPU spot = spotLight(apex, dir, range, outer, 0);
        const LightClusters::Sphere s = LightClusters::bounds(spot);
        require(s.radius <= range * 1.0001f, "spot küresi menzilden büyük değil (" + std::to_string(degrees) + "°)");
        const float slack = s.radius * 1e-5f + 1e-5f;
        // Tepe, kapağın ucu ve taban çemberi ile koninin içinden rastgele noktalar.
        const glm::vec3 side = glm::normalize(glm::cross(dir, std::abs(dir.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
        const glm::vec3 side2 = glm::cross(dir, side);
        std::vector<glm::vec3> pts{ apex, apex + dir * range };
        for (int k = 0; k < 64; ++k) {
            const float a = 6.2831853f * static_cast<float>(k) / 64.f;
            const glm::vec3 radial = side * std::cos(a) + side2 * std::sin(a);
            pts.push_back(apex + (dir * std::cos(outer) + radial * std::sin(outer)) * range);
        }
        for (int k = 0; k < 2000; ++k) {
            const glm::vec3 p = randomInBall(apex, range);
            if (affects(spot, p)) pts.push_back(p);
        }
        for (const glm::vec3& p : pts) {
            ++samples;
            require(glm::length(p - s.center) <= s.radius + slack,
                    "spot bölgesi küresinin içinde (" + std::to_string(degrees) + "°)");
        }
    }
    // Koni 90° ve ötesi ya da yönsüz: nokta ışık gibi.
    Light3DGPU wide = spotLight({ 0.f, 0.f, 0.f }, { 0.f, -1.f, 0.f }, 3.f, 0.5f, 0);
    wide.spot.y = -0.2f;
    require(LightClusters::bounds(wide).radius == 3.f && LightClusters::bounds(wide).center == glm::vec3(0.f),
            "90°'den geniş spot: nokta ışığın küresi");
    wide.spot.y = 0.5f;
    wide.direction = glm::vec4(0.f, 0.f, 0.f, 3.f);
    require(LightClusters::bounds(wide).radius == 3.f, "yönsüz spot: nokta ışığın küresi");
    std::printf("  sınırlayıcı küreler: 1°–89° spot, %lld nokta içeride\n", samples);
}

// ── NDC dikdörtgenleri ──────────────────────────────────────────────────────
void rectChecks() {
    long long inside = 0;
    double tightness = 0.0;
    int tightCases = 0;
    for (int test = 0; test < 3000; ++test) {
        const int kind = test % 3;
        Camera c = randomCamera(kind);
        LightClusters::Sphere s;   // görüş uzayında
        s.center = glm::vec3(uniform(-20.f, 20.f), uniform(-20.f, 20.f), uniform(-60.f, 8.f));
        s.radius = uniform(0.01f, 12.f);
        glm::vec4 rect;
        const bool shown = LightClusters::screenRect(s, c.proj, rect);
        if (!c.ortho && -s.center.z + s.radius <= 0.f) require(!shown, "kameranın arkasındaki küre görünmez");
        for (int k = 0; k < 300; ++k) {
            const glm::vec3 v = randomInBall(s.center, s.radius);
            const glm::vec4 clip = c.proj * glm::vec4(v, 1.f);
            if (!(clip.w > 1e-4f)) continue;
            const glm::vec2 ndc = glm::vec2(clip) / clip.w;
            if (std::abs(ndc.x) > 1e4f || std::abs(ndc.y) > 1e4f) continue;
            require(shown, "görünen noktası olan küre görünür");
            const float tx = 1e-4f * std::max(1.f, std::abs(ndc.x)), ty = 1e-4f * std::max(1.f, std::abs(ndc.y));
            require(ndc.x >= rect.x - tx && ndc.x <= rect.z + tx && ndc.y >= rect.y - ty && ndc.y <= rect.w + ty,
                    "kürenin noktası NDC dikdörtgeninde (test " + std::to_string(test) + ")");
            ++inside;
        }
        // Darlık: kameranın tümüyle önündeki kürede dikdörtgenin x kenarları
        // gerçek uç değerlerdir. x/d y'ye bağlı olmadığından uç noktalar
        // merkezden geçen y = sabit düzlemindeki çemberdedir: o çember yoğun örneklenir.
        if (shown && (c.ortho || -s.center.z - s.radius > 1e-3f)) {
            auto ndcX = [&](float t) {
                const glm::vec3 v = s.center + glm::vec3(std::cos(t), 0.f, std::sin(t)) * s.radius;
                const glm::vec4 clip = c.proj * glm::vec4(v, 1.f);
                return clip.x / clip.w;
            };
            // Kaba örnek, sonra uç noktanın çevresinde üçlü arama.
            constexpr int kSteps = 720;
            constexpr float kStep = 6.2831853f / kSteps;
            int best = 0, worst = 0;
            for (int k = 1; k < kSteps; ++k) {
                if (ndcX(kStep * k) > ndcX(kStep * best)) best = k;
                if (ndcX(kStep * k) < ndcX(kStep * worst)) worst = k;
            }
            auto refine = [&](int k, float sign) {
                float a = kStep * (k - 1), b = kStep * (k + 1);
                for (int i = 0; i < 80; ++i) {
                    const float m1 = a + (b - a) / 3.f, m2 = b - (b - a) / 3.f;
                    if (sign * ndcX(m1) < sign * ndcX(m2)) a = m1;
                    else b = m2;
                }
                return ndcX(0.5f * (a + b));
            };
            const float maxX = refine(best, 1.f), minX = refine(worst, -1.f);
            const float tolerance = 2e-3f * (1.f + std::max(std::abs(rect.x), std::abs(rect.z)));
            if (std::abs(maxX - rect.z) > tolerance || std::abs(minX - rect.x) > tolerance)
                std::printf("    darlık: test %d tür %d merkez (%g %g %g) r %g → [%g %g] uç [%g %g]\n", test, kind,
                            s.center.x, s.center.y, s.center.z, s.radius, rect.x, rect.z, minX, maxX);
            require(std::abs(maxX - rect.z) <= tolerance && std::abs(minX - rect.x) <= tolerance,
                    "dikdörtgenin x kenarları kürenin gerçek uç değerleri");
            ++tightCases;
            tightness = std::max<double>(tightness, std::max(std::abs(maxX - rect.z), std::abs(minX - rect.x)) /
                                                       (1.0 + std::max(std::abs(rect.x), std::abs(rect.z))));
        }
    }
    // Bilinmeyen izdüşüm (eğik): bütün ekran.
    glm::mat4 skew = glm::perspective(1.f, 1.f, 0.1f, 10.f);
    skew[1][0] = 0.3f;
    glm::vec4 rect;
    require(LightClusters::screenRect({ glm::vec3(0.f, 0.f, -5.f), 1.f }, skew, rect) && std::isinf(rect.x) &&
                std::isinf(rect.z) && rect.x < 0.f && rect.z > 0.f,
            "bilinmeyen izdüşümde bütün ekran");
    // Kamera kürenin içinde: sınırsız.
    require(LightClusters::screenRect({ glm::vec3(0.5f, 0.f, -0.5f), 2.f }, glm::perspective(1.f, 1.f, 0.1f, 10.f), rect) &&
                std::isinf(rect.x) && std::isinf(rect.w),
            "kamera kürenin içindeyken bütün ekran");
    std::printf("  NDC dikdörtgenleri: 3000 küre, %lld nokta içeride; %d kürede kenarlar uç değerlerde (en büyük göreli fark %.2g)\n",
                inside, tightCases, tightness);
}

// ── Blok: tutuculuk, sıra, kümelemesiz kip ──────────────────────────────────
void buildChecks() {
    auto block = std::make_unique<Lights3DUniforms>();
    auto plain = std::make_unique<Lights3DUniforms>();
    long long positives = 0;
    int scenes = 0, culledTotal = 0;
    for (int scene = 0; scene < 250; ++scene) {
        const Camera c = randomCamera(scene % 3);
        const glm::vec3 eye = glm::vec3(glm::inverse(c.view)[3]);
        const int count = 1 + static_cast<int>(uniform(0.f, 127.99f));
        std::vector<Light3DGPU> lights;
        for (int i = 0; i < count; ++i) {
            glm::vec3 p = eye + glm::vec3(uniform(-30.f, 30.f), uniform(-15.f, 15.f), uniform(-30.f, 30.f));
            float range = uniform(0.1f, 15.f);
            if (i % 17 == 0) {   // kamerayı içeren ya da kameranın düzlemini kesen ışık
                p = eye + randomUnit() * uniform(0.f, 3.f);
                range = uniform(0.5f, 5.f);
            }
            if (i % 3 == 0)
                lights.push_back(spotLight(p, randomUnit(), range, glm::radians(uniform(1.f, 89.f)), i));
            else
                lights.push_back(pointLight(p, range, i));
        }
        Light3DGPU sun = pointLight({ 0.f, 100.f, 0.f }, 1.f, 999);
        sun.position.w = 0.f;   // yönlü ışık bloğa girmez
        lights.insert(lights.begin() + static_cast<std::ptrdiff_t>(lights.size() / 2), sun);

        const std::size_t n = LightClusters::build(lights.data(), lights.size(), c.view, c.proj, *block);
        const std::size_t all = LightClusters::build(lights.data(), lights.size(), c.view, c.proj, *plain, true);
        require(n <= static_cast<std::size_t>(count) && static_cast<int>(block->info.x + 0.5f) == static_cast<int>(n),
                "blokta en çok girdi kadar ışık; info.x sayıyı tutar");
        require(all == static_cast<std::size_t>(count), "kümelemesiz kipte bütün yerel ışıklar");
        require(indexOf(*block, 999) < 0 && indexOf(*plain, 999) < 0, "yönlü ışık bloğa girmez");
        culledTotal += count - static_cast<int>(n);
        ++scenes;
        // Sıra: sınırlayıcı kürenin görüş derinliği artan; kümelemeli sıra
        // kümelemesizin alt dizisi (katkı sırası aynı).
        for (std::size_t k = 1; k < n; ++k) {
            const float a = viewDepth(c, LightClusters::bounds(block->lights[k - 1]).center);
            const float b = viewDepth(c, LightClusters::bounds(block->lights[k]).center);
            require(a <= b + 1e-3f * std::max(1.f, std::abs(b)), "ışıklar görüş derinliğine göre sıralı");
        }
        {
            std::size_t j = 0;
            for (std::size_t k = 0; k < all && j < n; ++k)
                if (plain->lights[k].spot.w == block->lights[j].spot.w) ++j;
            require(j == n, "kümelemeli sıra kümelemesiz sıranın alt dizisi");
        }
        for (int b = 0; b < RHI::kLightBins3D; ++b) {
            const std::uint32_t r = plain->bins[b >> 2][b & 3];
            require((r & 0xFFFFu) == 0u && (r >> 16) == all - 1, "kümelemesiz kipte her kova bütün ışıklar");
        }
        for (const glm::uvec4& t : plain->tiles)
            for (std::size_t i = 0; i < all; ++i)
                require(((t[i >> 5] >> (i & 31u)) & 1u) != 0u, "kümelemesiz kipte her karo bütün ışıklar");
        // Tutuculuk: ışıkların bölgesinden ve görüntünün her yerinden noktalar.
        const glm::mat4 viewProj = c.viewProj();
        auto verify = [&](const glm::vec3& p) {
            if (!visible(c, p)) return;
            const int bin = LightClusters::binOf(*block, viewDepth(c, p));
            const glm::ivec2 tile = LightClusters::tileOf(viewProj, p);
            for (const Light3DGPU& l : lights) {
                if (static_cast<int>(l.position.w + 0.5f) == 0 || !affects(l, p)) continue;
                const int index = indexOf(*block, static_cast<int>(l.spot.w + 0.5f));
                require(index >= 0, "görüntüde katkı veren ışık ayıklanmadı (sahne " + std::to_string(scene) + ")");
                require(LightClusters::contains(*block, bin, tile, static_cast<std::size_t>(index)),
                        "katkı veren ışık pikselin karosunda ve kovasında (sahne " + std::to_string(scene) + ")");
                ++positives;
            }
        };
        for (const Light3DGPU& l : lights) {
            if (static_cast<int>(l.position.w + 0.5f) == 0) continue;
            const LightClusters::Sphere s = LightClusters::bounds(l);
            for (int k = 0; k < 24; ++k) verify(randomInBall(s.center, s.radius));
            for (int k = 0; k < 6; ++k) verify(s.center + randomUnit() * s.radius * 0.9999f);   // sınıra yakın
        }
        const glm::mat4 invViewProj = glm::inverse(viewProj);
        for (int k = 0; k < 300; ++k) {
            const glm::vec4 h = invViewProj * glm::vec4(uniform(-1.f, 1.f), uniform(-1.f, 1.f), uniform(-1.f, 1.f), 1.f);
            if (std::abs(h.w) > 1e-8f) verify(glm::vec3(h) / h.w);
        }
    }
    require(positives > 100000, "yeterince katkı örneği denendi");
    require(culledTotal > 0, "görüntü dışındaki ışıklar ayıklandı");
    std::printf("  blok: %d sahne, %lld katkı örneği karosunda/kovasında, %d ışık görüntü dışında ayıklandı\n", scenes,
                positives, culledTotal);
}

// ── Sınırlar ve geçersiz girdiler ───────────────────────────────────────────
void edgeChecks() {
    auto block = std::make_unique<Lights3DUniforms>();
    const glm::mat4 view = glm::lookAt(glm::vec3(0.f, 2.f, 10.f), glm::vec3(0.f), glm::vec3(0.f, 1.f, 0.f));
    const glm::mat4 proj = glm::perspective(glm::radians(60.f), 16.f / 9.f, 0.1f, 200.f);
    require(LightClusters::build(nullptr, 0, view, proj, *block) == 0 && block->info.x == 0.f &&
                block->usedBytes() == sizeof(glm::vec4),
            "boş girdi: sayı 0, yalnız başlık yüklenir");
    std::vector<Light3DGPU> lights;
    for (int i = 0; i < 200; ++i)
        lights.push_back(pointLight({ static_cast<float>(i % 20) - 10.f, 0.f, -static_cast<float>(i / 20) * 2.f }, 1.f, i));
    const std::size_t n = LightClusters::build(lights.data(), lights.size(), view, proj, *block);
    require(n == RHI::kMaxClusteredLights3D, "128'den çok ışıkta ilk 128 görünen ışık");
    for (int k = 0; k < 128; ++k) require(indexOf(*block, k) >= 0, "girdi sırasındaki ilk 128 ışık blokta");
    require(block->usedBytes() == offsetof(Lights3DUniforms, lights) + 128 * sizeof(Light3DGPU),
            "yüklenen bayt: başlık, kovalar, karolar ve 128 ışık");
    const std::size_t three = LightClusters::build(lights.data(), 3, view, proj, *block);
    require(three == 3 && block->usedBytes() == offsetof(Lights3DUniforms, lights) + 3 * sizeof(Light3DGPU),
            "yüklenen bayt ışık sayısıyla büyür");
    // Geçersiz konum atlanır; kameranın arkasındaki ışık ayıklanır.
    std::vector<Light3DGPU> odd{ pointLight({ std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f }, 2.f, 1),
                                 pointLight({ 0.f, 2.f, 30.f }, 3.f, 2), pointLight({ 0.f, 0.f, 0.f }, 1.f, 3) };
    require(LightClusters::build(odd.data(), odd.size(), view, proj, *block) == 1 && indexOf(*block, 3) == 0,
            "geçersiz ve kameranın arkasındaki ışıklar atlanır");
    // Kamerayı içeren ışık bütün karolarda.
    const Light3DGPU around = pointLight({ 0.2f, 2.f, 10.5f }, 2.f, 7);
    require(LightClusters::build(&around, 1, view, proj, *block) == 1, "kamerayı içeren ışık blokta");
    bool everywhere = true;
    for (int b = 0; b < RHI::kLightBins3D; ++b)
        for (int y = 0; y < RHI::kLightTilesY3D; ++y)
            for (int x = 0; x < RHI::kLightTilesX3D; ++x)
                everywhere = everywhere && LightClusters::contains(*block, b, { x, y }, 0);
    require(everywhere, "kamerayı içeren ışık bütün karolarda ve kovalarda");
    // Kova sayısı derinlikle azalmaz; ışıkların aralığına oturur.
    LightClusters::build(lights.data(), 40, view, proj, *block);
    int last = 0;
    for (float d = 0.01f; d < 400.f; d *= 1.05f) {
        const int b = LightClusters::binOf(*block, d);
        require(b >= last && b >= 0 && b < RHI::kLightBins3D, "kova derinlikle azalmaz ve aralıktadır");
        last = b;
    }
    require(last == RHI::kLightBins3D - 1, "en uzak ışığın ötesi son kova");
    std::printf("  sınırlar: boş girdi, 128 sınırı, yüklenen bayt, NaN, arka, kamerayı içeren ışık\n");
}

// ── Verim: dağınık küçük ışıklarda piksel başına aday ışık ──────────────────
void efficiencyChecks() {
    auto block = std::make_unique<Lights3DUniforms>();
    std::vector<Light3DGPU> lights;
    for (int i = 0; i < 128; ++i)
        lights.push_back(pointLight({ uniform(-50.f, 50.f), uniform(0.5f, 3.f), uniform(-100.f, 0.f) }, uniform(2.f, 5.f), i));
    Camera c;
    c.view = glm::lookAt(glm::vec3(0.f, 6.f, 8.f), glm::vec3(0.f, 0.f, -30.f), glm::vec3(0.f, 1.f, 0.f));
    c.proj = glm::perspective(glm::radians(60.f), 16.f / 9.f, 0.1f, 300.f);
    const std::size_t n = LightClusters::build(lights.data(), lights.size(), c.view, c.proj, *block);
    const glm::mat4 viewProj = c.viewProj();
    double candidates = 0.0, contributing = 0.0;
    int points = 0;
    for (int k = 0; k < 20000; ++k) {
        const glm::vec3 p(uniform(-50.f, 50.f), 0.f, uniform(-100.f, 0.f));   // zemin
        if (!visible(c, p)) continue;
        const int bin = LightClusters::binOf(*block, viewDepth(c, p));
        const glm::ivec2 tile = LightClusters::tileOf(viewProj, p);
        for (std::size_t i = 0; i < n; ++i) {
            candidates += LightClusters::contains(*block, bin, tile, i);
            contributing += affects(block->lights[i], p);
        }
        ++points;
    }
    const double perPixel = candidates / std::max(points, 1), useful = contributing / std::max(points, 1);
    std::printf("  verim: %zu ışık, piksel başına aday %.2f, katkı veren %.2f (%d zemin noktası)\n", n, perPixel, useful,
                points);
    require(points > 1000, "zemin görüntüde");
    require(perPixel < 12.0, "piksel başına aday ışık 128'in çok altında");
}

}  // namespace

int main() {
    try {
        boundsChecks();
        rectChecks();
        buildChecks();
        edgeChecks();
        efficiencyChecks();
        std::printf("PASS light clusters: %lld denetim\n", s_checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL %s\n", e.what());
        return 1;
    }
}

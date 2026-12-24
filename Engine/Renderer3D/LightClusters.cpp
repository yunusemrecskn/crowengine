#include "Renderer3D/LightClusters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace LightClusters {
namespace {

using RHI::kLightBins3D;
using RHI::kLightTilesX3D;
using RHI::kLightTilesY3D;
using RHI::kMaxClusteredLights3D;

constexpr float kHalfPi = 1.57079632679f;
constexpr float kInf = std::numeric_limits<float>::infinity();
// Karo sınırlarına NDC payı: kayan nokta farkları (bir karonun ~1/400'ü).
constexpr float kRectPad = 1e-4f;
// Boş kova: ilk (0xFFFF) > son (0).
constexpr std::uint32_t kEmptyBin = 0xFFFFu;

// Diskin (merkez (u, d), yarıçap r; d > 0 kameranın önü) başlangıçtan görünen
// u/d aralığı: teğet doğruları θ0 ± α, θ0 = atan2(u, d), α = asin(r / |c|).
// Kamera diskteyse sınırsız; disk kameranın arkasındaysa false. Kameranın
// önündeki (-90°, 90°) açılar dışına taşan yan sınırsızdır.
bool slopeRange(float u, float d, float r, float& lo, float& hi) {
    const float dist2 = u * u + d * d;
    if (dist2 <= r * r) {
        lo = -kInf;
        hi = kInf;
        return true;
    }
    if (d + r <= 0.f) return false;
    const float theta = std::atan2(u, d);
    const float alpha = std::asin(std::min(r / std::sqrt(dist2), 1.f));
    const float a0 = theta - alpha, a1 = theta + alpha;
    if (a0 >= kHalfPi || a1 <= -kHalfPi) return false;   // bütünüyle arkada (yuvarlama sınırı)
    lo = a0 <= -kHalfPi ? -kInf : std::tan(a0);
    hi = a1 >= kHalfPi ? kInf : std::tan(a1);
    return true;
}

// NDC değerinin karo numarası (sonsuzlar kenara).
int tileIndex(float ndc, int tiles) {
    if (!(ndc > -1.f)) return 0;
    if (!(ndc < 1.f)) return tiles - 1;
    const int t = static_cast<int>(std::floor((ndc * 0.5f + 0.5f) * static_cast<float>(tiles)));
    return std::clamp(t, 0, tiles - 1);
}

float maxColumnLength(const glm::mat4& m) {
    return std::max({ glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])) });
}

bool finite(const glm::vec4& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
}

}  // namespace

Sphere bounds(const Light3DGPU& light) {
    const glm::vec3 p(light.position);
    const float range = std::max(light.direction.w, 1e-4f);   // shader'ın menzili
    const int type = static_cast<int>(light.position.w + 0.5f);
    const glm::vec3 axis(light.direction);
    const float axisLength = glm::length(axis);
    const float cosOuter = std::min(light.spot.y, 1.f);
    if (type != 2 || axisLength <= 1e-8f || !(cosOuter > 0.f)) return { p, range };
    const glm::vec3 dir = axis / axisLength;
    if (cosOuter >= 0.70710678f) {   // ≤ 45°: tepe ve taban çemberi kürenin üstünde
        const float r = range / (2.f * cosOuter);
        return { p + dir * r, r };
    }
    const float sinOuter = std::sqrt(std::max(1.f - cosOuter * cosOuter, 0.f));
    return { p + dir * (range * cosOuter), range * sinOuter };
}

bool screenRect(const Sphere& s, const glm::mat4& P, glm::vec4& rect) {
    const glm::vec4 full(-kInf, -kInf, kInf, kInf);
    const float eps = 1e-6f;
    const bool noXY = std::abs(P[0][3]) <= eps && std::abs(P[1][3]) <= eps;
    // Perspektif: w = -k·z (k > 0), x ve y satırlarında yalnız kendi ekseni ve
    // z (kaydırılmış/titreşimli izdüşüm) olabilir.
    if (noXY && P[2][3] < -eps && std::abs(P[3][3]) <= eps) {
        if (std::abs(P[1][0]) > eps || std::abs(P[3][0]) > eps || std::abs(P[0][1]) > eps ||
            std::abs(P[3][1]) > eps || std::abs(P[0][0]) <= eps || std::abs(P[1][1]) <= eps) {
            rect = full;
            return true;
        }
        const float k = -P[2][3];
        const float d = -s.center.z;
        float x0, x1, y0, y1;
        if (!slopeRange(s.center.x, d, s.radius, x0, x1) || !slopeRange(s.center.y, d, s.radius, y0, y1))
            return false;
        // ndc = (P00 / k) · (x / d) - P20 / k
        const float ax = P[0][0] / k, bx = -P[2][0] / k;
        const float ay = P[1][1] / k, by = -P[2][1] / k;
        float nx0 = ax * x0 + bx, nx1 = ax * x1 + bx;
        float ny0 = ay * y0 + by, ny1 = ay * y1 + by;
        if (nx0 > nx1) std::swap(nx0, nx1);
        if (ny0 > ny1) std::swap(ny0, ny1);
        rect = glm::vec4(nx0, ny0, nx1, ny1);
        if (std::isnan(rect.x) || std::isnan(rect.y) || std::isnan(rect.z) || std::isnan(rect.w)) rect = full;
        return true;
    }
    // Ortografik: w sabit; x ve y satırları herhangi bir afin dönüşüm.
    if (noXY && std::abs(P[2][3]) <= eps && P[3][3] > eps) {
        const float w = P[3][3];
        const glm::vec3 rowX(P[0][0], P[1][0], P[2][0]);
        const glm::vec3 rowY(P[0][1], P[1][1], P[2][1]);
        const float cx = (glm::dot(rowX, s.center) + P[3][0]) / w;
        const float cy = (glm::dot(rowY, s.center) + P[3][1]) / w;
        const float ex = s.radius * glm::length(rowX) / w;
        const float ey = s.radius * glm::length(rowY) / w;
        rect = glm::vec4(cx - ex, cy - ey, cx + ex, cy + ey);
        if (!finite(rect)) rect = full;
        return true;
    }
    rect = full;   // bilinmeyen izdüşüm: bütün ekran
    return true;
}

std::size_t build(const Light3DGPU* lights, std::size_t count, const glm::mat4& view,
                  const glm::mat4& projection, Lights3DUniforms& out, bool exhaustive) {
    out.info = glm::vec4(0.f);
    for (glm::uvec4& b : out.bins) b = glm::uvec4(kEmptyBin);
    for (glm::uvec4& t : out.tiles) t = glm::uvec4(0u);
    if (!lights) return 0;

    struct Entry {
        float depth, radius;
        glm::vec4 rect;
        std::uint32_t source;
    };
    std::array<Entry, kMaxClusteredLights3D> entries;
    std::size_t n = 0;
    const float viewScale = maxColumnLength(view);
    for (std::size_t i = 0; i < count && n < kMaxClusteredLights3D; ++i) {
        const Light3DGPU& l = lights[i];
        const int type = static_cast<int>(l.position.w + 0.5f);
        if (type != 1 && type != 2) continue;
        if (!finite(l.position) || !finite(l.direction) || !finite(l.spot)) continue;
        Sphere world = bounds(l);
        // Kayan nokta payı: shader uzaklığı ve izdüşümü başka yuvarlar.
        const float magnitude = std::max({ std::abs(world.center.x), std::abs(world.center.y), std::abs(world.center.z) });
        world.radius += world.radius * 1e-3f + (1.f + magnitude) * 1e-5f;
        Sphere v;
        v.center = glm::vec3(view * glm::vec4(world.center, 1.f));
        v.radius = world.radius * viewScale;
        glm::vec4 rect(-kInf, -kInf, kInf, kInf);
        if (!exhaustive) {
            if (!screenRect(v, projection, rect)) continue;
            if (rect.z < -1.f - kRectPad || rect.x > 1.f + kRectPad || rect.w < -1.f - kRectPad ||
                rect.y > 1.f + kRectPad)
                continue;   // görüntünün dışında
        }
        entries[n++] = { -v.center.z, v.radius, rect, static_cast<std::uint32_t>(i) };
    }
    if (n == 0) return 0;
    // Görüş derinliğine göre (eşitlikte girdi sırası): kovaların aralıkları kısa kalır.
    std::sort(entries.begin(), entries.begin() + static_cast<std::ptrdiff_t>(n), [](const Entry& a, const Entry& b) {
        return a.depth != b.depth ? a.depth < b.depth : a.source < b.source;
    });

    // Kovalar ışıkların derinlik aralığına oturtulur (logaritmik).
    float zMin = kInf, zMax = 0.f;
    for (std::size_t k = 0; k < n; ++k) {
        zMin = std::min(zMin, entries[k].depth - entries[k].radius);
        zMax = std::max(zMax, entries[k].depth + entries[k].radius);
    }
    zMin = std::max(zMin, 0.01f);
    zMax = std::max(zMax, zMin * 2.f);
    const float scale = static_cast<float>(kLightBins3D) / std::log2(zMax / zMin);
    out.info = glm::vec4(static_cast<float>(n), 0.f, scale, -std::log2(zMin) * scale);

    std::array<std::uint32_t, kLightBins3D> first, last;
    first.fill(kEmptyBin);
    last.fill(0u);
    for (std::size_t k = 0; k < n; ++k) {
        const Entry& e = entries[k];
        out.lights[k] = lights[e.source];
        int b0 = 0, b1 = kLightBins3D - 1;
        int tx0 = 0, tx1 = kLightTilesX3D - 1, ty0 = 0, ty1 = kLightTilesY3D - 1;
        if (!exhaustive) {
            b0 = std::max(binOf(out, e.depth - e.radius) - 1, 0);
            b1 = std::min(binOf(out, e.depth + e.radius) + 1, kLightBins3D - 1);
            tx0 = tileIndex(e.rect.x - kRectPad, kLightTilesX3D);
            tx1 = tileIndex(e.rect.z + kRectPad, kLightTilesX3D);
            ty0 = tileIndex(e.rect.y - kRectPad, kLightTilesY3D);
            ty1 = tileIndex(e.rect.w + kRectPad, kLightTilesY3D);
        }
        const auto index = static_cast<std::uint32_t>(k);
        for (int b = b0; b <= b1; ++b) {
            first[b] = std::min(first[b], index);
            last[b] = std::max(last[b], index);
        }
        const std::uint32_t bit = 1u << (index & 31u);
        for (int y = ty0; y <= ty1; ++y)
            for (int x = tx0; x <= tx1; ++x) out.tiles[y * kLightTilesX3D + x][index >> 5] |= bit;
    }
    for (int b = 0; b < kLightBins3D; ++b)
        out.bins[b >> 2][b & 3] = first[b] <= last[b] ? (first[b] | (last[b] << 16)) : kEmptyBin;
    return n;
}

int binOf(const Lights3DUniforms& block, float viewDepth) {
    const float v = std::floor(std::log2(std::max(viewDepth, 1e-6f)) * block.info.z + block.info.w);
    if (!(v > 0.f)) return 0;
    if (v >= static_cast<float>(kLightBins3D - 1)) return kLightBins3D - 1;
    return static_cast<int>(v);
}

glm::ivec2 tileOf(const glm::mat4& viewProj, const glm::vec3& worldPos) {
    const glm::vec4 clip = viewProj * glm::vec4(worldPos, 1.f);
    const float w = std::max(clip.w, 1e-6f);
    return { tileIndex(clip.x / w, kLightTilesX3D), tileIndex(clip.y / w, kLightTilesY3D) };
}

bool contains(const Lights3DUniforms& block, int bin, glm::ivec2 tile, std::size_t index) {
    if (bin < 0 || bin >= kLightBins3D || tile.x < 0 || tile.x >= kLightTilesX3D || tile.y < 0 ||
        tile.y >= kLightTilesY3D || index >= kMaxClusteredLights3D)
        return false;
    const std::uint32_t range = block.bins[bin >> 2][bin & 3];
    const std::uint32_t first = range & 0xFFFFu, last = range >> 16;
    if (index < first || index > last) return false;
    return ((block.tiles[tile.y * kLightTilesX3D + tile.x][index >> 5] >> (index & 31u)) & 1u) != 0u;
}

}  // namespace LightClusters

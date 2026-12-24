#include "Renderer3D/MeshData.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace {
constexpr float kPi = 3.14159265358979f;

Vertex3D vertex(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv) {
    Vertex3D v;
    v.position = p;
    v.normal = n;
    v.uv = uv;
    return v;
}

// Dörtgen yüz: merkez c, yarı eksenler t (u yönü) ve b (resmin yukarısı);
// t × b dışa bakan normaldir. Köşeler sol alt, sağ alt, sağ üst, sol üst.
void addFace(MeshData& m, const glm::vec3& c, const glm::vec3& t, const glm::vec3& b) {
    const glm::vec3 n = glm::normalize(glm::cross(t, b));
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    m.vertices.push_back(vertex(c - t - b, n, { 0.f, 1.f }));
    m.vertices.push_back(vertex(c + t - b, n, { 1.f, 1.f }));
    m.vertices.push_back(vertex(c + t + b, n, { 1.f, 0.f }));
    m.vertices.push_back(vertex(c - t + b, n, { 0.f, 0.f }));
    for (std::uint32_t i : { 0u, 1u, 2u, 2u, 3u, 0u }) m.indices.push_back(base + i);
}

void finish(MeshData& m) {
    m.computeTangents();
    m.computeBounds();
}
}  // namespace

// ── Bounds3D ─────────────────────────────────────────────────────────────────
Bounds3D Bounds3D::empty() {
    constexpr float inf = std::numeric_limits<float>::infinity();
    return { glm::vec3(inf), glm::vec3(-inf) };
}

void Bounds3D::expand(const glm::vec3& p) {
    min = glm::min(min, p);
    max = glm::max(max, p);
}

Bounds3D Bounds3D::transformed(const glm::mat4& m) const {
    if (!valid()) return *this;
    // Arvo: merkez dönüştürülür, yarı boyut mutlak eksen matrisiyle büyütülür.
    const glm::vec3 c = glm::vec3(m * glm::vec4(center(), 1.f));
    const glm::vec3 e = extent();
    glm::vec3 r(0.f);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r[i] += std::abs(m[j][i]) * e[j];
    return { c - r, c + r };
}

// ── MeshData ─────────────────────────────────────────────────────────────────
void MeshData::computeBounds() {
    bounds = Bounds3D::empty();
    for (const Vertex3D& v : vertices) bounds.expand(v.position);
}

bool MeshData::valid() const {
    if (vertices.empty() || indices.empty() || indices.size() % 3 != 0) return false;
    const auto n = vertices.size();
    return std::all_of(indices.begin(), indices.end(), [n](std::uint32_t i) { return i < n; });
}

void MeshData::computeNormals() {
    for (Vertex3D& v : vertices) v.normal = glm::vec3(0.f);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        Vertex3D& a = vertices[indices[i]];
        Vertex3D& b = vertices[indices[i + 1]];
        Vertex3D& c = vertices[indices[i + 2]];
        const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        a.normal += n;
        b.normal += n;
        c.normal += n;
    }
    for (Vertex3D& v : vertices) {
        const float len = glm::length(v.normal);
        v.normal = len > 1e-12f ? v.normal / len : glm::vec3(0.f, 1.f, 0.f);
    }
}

void MeshData::computeTangents() {
    std::vector<glm::vec3> tan(vertices.size(), glm::vec3(0.f));
    std::vector<glm::vec3> up(vertices.size(), glm::vec3(0.f));   // resmin yukarısı (-dP/dv)
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const std::uint32_t ia = indices[i], ib = indices[i + 1], ic = indices[i + 2];
        const Vertex3D& a = vertices[ia];
        const Vertex3D& b = vertices[ib];
        const Vertex3D& c = vertices[ic];
        const glm::vec3 e1 = b.position - a.position, e2 = c.position - a.position;
        const glm::vec2 d1 = b.uv - a.uv, d2 = c.uv - a.uv;
        const float det = d1.x * d2.y - d2.x * d1.y;
        if (std::abs(det) < 1e-12f) continue;
        const float r = 1.f / det;
        const glm::vec3 t = (e1 * d2.y - e2 * d1.y) * r;   // dP/du
        const glm::vec3 v = (e2 * d1.x - e1 * d2.x) * r;   // dP/dv
        for (std::uint32_t k : { ia, ib, ic }) {
            tan[k] += t;
            up[k] -= v;
        }
    }
    for (size_t k = 0; k < vertices.size(); ++k) {
        Vertex3D& vx = vertices[k];
        const glm::vec3 n = vx.normal;
        glm::vec3 t = tan[k] - n * glm::dot(n, tan[k]);
        float len = glm::length(t);
        if (len < 1e-8f) {
            // UV'siz yüzey: normale dik herhangi bir eksen.
            t = std::abs(n.x) < 0.9f ? glm::cross(n, glm::vec3(1.f, 0.f, 0.f)) : glm::cross(n, glm::vec3(0.f, 1.f, 0.f));
            len = glm::length(t);
            if (len < 1e-8f) t = glm::vec3(1.f, 0.f, 0.f), len = 1.f;
        }
        t /= len;
        const float w = glm::dot(glm::cross(n, t), up[k]) < 0.f ? -1.f : 1.f;
        vx.tangent = glm::vec4(t, w);
    }
}

// ── Yerleşik şekiller ────────────────────────────────────────────────────────
namespace Primitives {

MeshData cube() {
    MeshData m;
    const float h = 0.5f;
    addFace(m, { h, 0, 0 }, { 0, 0, -h }, { 0, h, 0 });    // +X
    addFace(m, { -h, 0, 0 }, { 0, 0, h }, { 0, h, 0 });    // -X
    addFace(m, { 0, h, 0 }, { h, 0, 0 }, { 0, 0, -h });    // +Y
    addFace(m, { 0, -h, 0 }, { h, 0, 0 }, { 0, 0, h });    // -Y
    addFace(m, { 0, 0, h }, { h, 0, 0 }, { 0, h, 0 });     // +Z
    addFace(m, { 0, 0, -h }, { -h, 0, 0 }, { 0, h, 0 });   // -Z
    finish(m);
    return m;
}

MeshData sphere(int segments, int rings) {
    segments = std::max(3, segments);
    rings = std::max(2, rings);
    MeshData m;
    const float r = 0.5f;
    for (int y = 0; y <= rings; ++y) {
        const float phi = -kPi * 0.5f + kPi * static_cast<float>(y) / static_cast<float>(rings);
        for (int x = 0; x <= segments; ++x) {
            const float theta = 2.f * kPi * static_cast<float>(x) / static_cast<float>(segments);
            const glm::vec3 n(std::cos(phi) * std::cos(theta), std::sin(phi), std::cos(phi) * std::sin(theta));
            // u, +Y'den bakınca saat yönünde artar: dışarıdan bakan için resim aynalanmaz.
            m.vertices.push_back(vertex(n * r, n, { 1.f - static_cast<float>(x) / static_cast<float>(segments),
                                                    1.f - static_cast<float>(y) / static_cast<float>(rings) }));
        }
    }
    const int row = segments + 1;
    for (int y = 0; y < rings; ++y)
        for (int x = 0; x < segments; ++x) {
            const auto a = static_cast<std::uint32_t>(y * row + x), b = a + 1;
            const auto d = static_cast<std::uint32_t>((y + 1) * row + x), c = d + 1;
            if (y != 0) for (std::uint32_t i : { a, c, b }) m.indices.push_back(i);
            if (y != rings - 1) for (std::uint32_t i : { a, d, c }) m.indices.push_back(i);
        }
    finish(m);
    return m;
}

MeshData plane(int subdivisions) {
    subdivisions = std::clamp(subdivisions, 1, 256);
    MeshData m;
    const int n = subdivisions;
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(n);
            const float v = static_cast<float>(z) / static_cast<float>(n);
            // v = 0 (resmin üstü) uzak kenarda (-Z): yukarıdan bakınca resim dik durur.
            m.vertices.push_back(vertex({ u - 0.5f, 0.f, v - 0.5f }, { 0.f, 1.f, 0.f }, { u, v }));
        }
    const int row = n + 1;
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const auto a = static_cast<std::uint32_t>(z * row + x), b = a + 1;
            const auto d = static_cast<std::uint32_t>((z + 1) * row + x), c = d + 1;
            for (std::uint32_t i : { a, d, c, c, b, a }) m.indices.push_back(i);
        }
    finish(m);
    return m;
}

namespace {
// Y ekseni etrafında halka: yükseklik y, yarıçap r, normal n(θ), v sabit.
void ring(MeshData& m, int segments, float y, float r, float v, float normalY, float normalScale) {
    for (int x = 0; x <= segments; ++x) {
        const float theta = 2.f * kPi * static_cast<float>(x) / static_cast<float>(segments);
        const glm::vec3 dir(std::cos(theta), 0.f, std::sin(theta));
        const glm::vec3 n = glm::normalize(dir * normalScale + glm::vec3(0.f, normalY, 0.f));
        m.vertices.push_back(vertex(dir * r + glm::vec3(0.f, y, 0.f), n,
                                    { 1.f - static_cast<float>(x) / static_cast<float>(segments), v }));
    }
}

// Ardışık iki halkayı (alt: first, üst: first + segments + 1) dışa bakan üçgenlerle bağlar.
void stitch(MeshData& m, std::uint32_t first, int segments) {
    const auto row = static_cast<std::uint32_t>(segments + 1);
    for (int x = 0; x < segments; ++x) {
        const std::uint32_t a = first + static_cast<std::uint32_t>(x), b = a + 1, d = a + row, c = d + 1;
        for (std::uint32_t i : { a, c, b, a, d, c }) m.indices.push_back(i);
    }
}

// Düz kapak (y yüksekliğinde, up: +Y'ye mi bakıyor).
void cap(MeshData& m, int segments, float y, float r, bool up) {
    const auto center = static_cast<std::uint32_t>(m.vertices.size());
    const glm::vec3 n(0.f, up ? 1.f : -1.f, 0.f);
    m.vertices.push_back(vertex({ 0.f, y, 0.f }, n, { 0.5f, 0.5f }));
    for (int x = 0; x <= segments; ++x) {
        const float theta = 2.f * kPi * static_cast<float>(x) / static_cast<float>(segments);
        const float c = std::cos(theta), s = std::sin(theta);
        m.vertices.push_back(vertex({ c * r, y, s * r }, n, { 0.5f + c * 0.5f, 0.5f + (up ? s : -s) * 0.5f }));
    }
    for (int x = 0; x < segments; ++x) {
        const std::uint32_t a = center + 1 + static_cast<std::uint32_t>(x), b = a + 1;
        if (up) for (std::uint32_t i : { center, b, a }) m.indices.push_back(i);
        else    for (std::uint32_t i : { center, a, b }) m.indices.push_back(i);
    }
}
}  // namespace

MeshData cylinder(int segments) {
    segments = std::max(3, segments);
    MeshData m;
    const auto first = static_cast<std::uint32_t>(m.vertices.size());
    ring(m, segments, -0.5f, 0.5f, 1.f, 0.f, 1.f);
    ring(m, segments, 0.5f, 0.5f, 0.f, 0.f, 1.f);
    stitch(m, first, segments);
    cap(m, segments, 0.5f, 0.5f, true);
    cap(m, segments, -0.5f, 0.5f, false);
    finish(m);
    return m;
}

MeshData capsule(int segments, int rings) {
    segments = std::max(3, segments);
    rings = std::max(2, rings);
    MeshData m;
    // Unity ve Godot'taki gibi: yarıçap 0.5, toplam yükseklik 2 (karakter boyu).
    const float r = 0.5f, half = 0.5f;
    const int total = rings * 2 + 1;   // alt yarım küre, gövde, üst yarım küre
    const auto first = static_cast<std::uint32_t>(m.vertices.size());
    for (int y = 0; y <= total; ++y) {
        float phi, centerY;
        if (y <= rings) {
            phi = -kPi * 0.5f + kPi * 0.5f * static_cast<float>(y) / static_cast<float>(rings);
            centerY = -half;
        } else {
            phi = kPi * 0.5f * static_cast<float>(y - rings - 1) / static_cast<float>(rings);
            centerY = half;
        }
        const float ringR = r * std::cos(phi);
        const float py = centerY + r * std::sin(phi);
        const float v = 1.f - (py + 1.f) * 0.5f;
        const auto start = m.vertices.size();
        ring(m, segments, py, ringR, v, std::sin(phi), std::cos(phi));
        // Kutuplarda halka bir noktaya iner: normal tam yukarı/aşağı.
        if (y == 0 || y == total)
            for (size_t k = start; k < m.vertices.size(); ++k) m.vertices[k].normal = { 0.f, y == 0 ? -1.f : 1.f, 0.f };
    }
    for (int y = 0; y < total; ++y) stitch(m, first + static_cast<std::uint32_t>(y * (segments + 1)), segments);
    finish(m);
    return m;
}

MeshData cone(int segments) {
    segments = std::max(3, segments);
    MeshData m;
    // Yan yüz: tabandan tepeye; normal eğimi atan(r / h).
    const float r = 0.5f, h = 1.f;
    const float slope = r / h;
    const auto first = static_cast<std::uint32_t>(m.vertices.size());
    ring(m, segments, -0.5f, r, 1.f, slope, 1.f);
    ring(m, segments, 0.5f, 0.f, 0.f, slope, 1.f);
    stitch(m, first, segments);
    cap(m, segments, -0.5f, r, false);
    finish(m);
    return m;
}

MeshData quad() {
    MeshData m;
    addFace(m, { 0.f, 0.f, 0.f }, { 0.5f, 0.f, 0.f }, { 0.f, 0.5f, 0.f });
    finish(m);
    return m;
}

MeshData torus(int segments, int sides) {
    segments = std::max(3, segments);
    sides = std::max(3, sides);
    MeshData m;
    const float R = 0.375f, r = 0.125f;
    for (int i = 0; i <= segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float theta = 2.f * kPi * u;
        const glm::vec3 dir(std::cos(theta), 0.f, std::sin(theta));
        for (int j = 0; j <= sides; ++j) {
            const float v = static_cast<float>(j) / static_cast<float>(sides);
            const float phi = 2.f * kPi * v;
            const glm::vec3 n = dir * std::cos(phi) + glm::vec3(0.f, std::sin(phi), 0.f);
            m.vertices.push_back(vertex(dir * R + n * r, n, { 1.f - u, 1.f - v }));
        }
    }
    const int row = sides + 1;
    for (int i = 0; i < segments; ++i)
        for (int j = 0; j < sides; ++j) {
            const auto a = static_cast<std::uint32_t>(i * row + j), b = a + 1;   // b: phi yönünde
            const auto d = static_cast<std::uint32_t>((i + 1) * row + j), c = d + 1;
            for (std::uint32_t k : { a, b, c, a, c, d }) m.indices.push_back(k);
        }
    finish(m);
    return m;
}

MeshData make(PrimitiveShape shape) {
    switch (shape) {
    case PrimitiveShape::Cube:     return cube();
    case PrimitiveShape::Sphere:   return sphere();
    case PrimitiveShape::Plane:    return plane();
    case PrimitiveShape::Cylinder: return cylinder();
    case PrimitiveShape::Capsule:  return capsule();
    case PrimitiveShape::Cone:     return cone();
    case PrimitiveShape::Quad:     return quad();
    case PrimitiveShape::Torus:    return torus();
    }
    return cube();
}

const char* key(PrimitiveShape shape) {
    static const char* const names[kPrimitiveShapeCount] = { "cube", "sphere", "plane", "cylinder",
                                                             "capsule", "cone", "quad", "torus" };
    const auto i = static_cast<int>(shape);
    return i >= 0 && i < kPrimitiveShapeCount ? names[i] : "cube";
}

bool parse(const std::string& text, PrimitiveShape& out) {
    for (int i = 0; i < kPrimitiveShapeCount; ++i)
        if (text == key(static_cast<PrimitiveShape>(i))) {
            out = static_cast<PrimitiveShape>(i);
            return true;
        }
    return false;
}

}  // namespace Primitives

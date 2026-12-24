#include "Renderer3D/LightProbes.h"
#include "Renderer3D/Model.h"
#include "Renderer/RenderSettings.h"
#include "RHI/GraphicsDevice.h"
#include "Core/Log.h"
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <list>
#include <numeric>
#include <unordered_map>

namespace LightProbes {
namespace {
using namespace std::chrono;
using Index = std::uint32_t;
using Vec = glm::vec3;
using Pixel = std::array<std::uint8_t, 4>;

struct Grid {
    Vec origin;
    float step;
    glm::ivec3 n;
    int size() const { return n.x * n.y * n.z; }
    bool operator==(const Grid& b) const { return origin == b.origin && step == b.step && n == b.n; }
};

struct Snapshot {
    Grid grid;
    std::vector<RayInstance3D> instances;
    Models models;
    std::vector<Light3DGPU> lights;
};

bool sameLight(const Light3DGPU& a, const Light3DGPU& b) {
    return a.position == b.position && a.direction == b.direction && a.color == b.color && a.spot == b.spot;
}

struct Ray {
    Vec p, d, inv;
    Ray(Vec p_, Vec d_) : p(p_), d(d_) {
        for (int k = 0; k < 3; ++k) inv[k] = std::abs(d[k]) > 1e-20f ? 1.f / d[k] : std::copysign(1e20f, d[k]);
    }
    bool box(const Bounds3D& bounds, float limit) const {
        const Vec a = (bounds.min - p) * inv;
        const Vec b = (bounds.max - p) * inv;
        const Vec lo = glm::min(a, b), hi = glm::max(a, b);
        return std::max(std::max(lo.x, lo.y), std::max(lo.z, 0.f)) <=
               std::min(std::min(hi.x, hi.y), std::min(hi.z, limit));
    }
};

// Aynı ağaç hem nesne kutularını hem bir mesh'in yerel üçgenlerini böler.
// Ortancadan bölme, özdeş merkezlerde bile derinliği logaritmik tutar.
struct Tree {
    struct Node {
        Bounds3D bounds;
        Index first, count, right;
        int axis;
    };
    std::vector<Node> nodes;
    std::vector<Index> order;

    void build(const std::vector<Bounds3D>& boxes) {
        order.resize(boxes.size());
        std::iota(order.begin(), order.end(), 0u);
        nodes.reserve(boxes.size() / 2 + 1);
        if (!boxes.empty()) split(boxes, 0, static_cast<Index>(boxes.size()));
    }
    Index split(const std::vector<Bounds3D>& boxes, Index first, Index count) {
        Bounds3D box = Bounds3D::empty(), centers = Bounds3D::empty();
        for (Index i = first; i < first + count; ++i) {
            const auto& b = boxes[order[i]];
            box.expand(b.min);
            box.expand(b.max);
            centers.expand(b.center());
        }
        const Index id = static_cast<Index>(nodes.size());
        const Vec span = centers.max - centers.min;
        const int axis = span.x > span.y ? (span.x > span.z ? 0 : 2) : (span.y > span.z ? 1 : 2);
        nodes.push_back({box, first, count, 0, axis});
        if (count > 4) {
            const Index mid = first + count / 2;
            std::nth_element(order.begin() + first, order.begin() + mid, order.begin() + first + count,
                             [&](Index a, Index b) { return boxes[a].center()[axis] < boxes[b].center()[axis]; });
            split(boxes, first, mid - first);
            const Index right = split(boxes, mid, first + count - mid);
            nodes[id].count = 0;
            nodes[id].right = right;
        }
        return id;
    }
    template<typename Test>
    bool visit(const Ray& ray, float& limit, Test&& test) const {
        // Her seviyede en fazla bir uzak dal bekler. Girdi üst sınırı 2^22.
        Index stack[32], used = 0;
        if (!nodes.empty()) stack[used++] = 0;
        while (used) {
            const Index i = stack[--used];
            const Node& node = nodes[i];
            if (!ray.box(node.bounds, limit)) continue;
            if (node.count) {
                for (Index j = node.first; j < node.first + node.count; ++j)
                    if (test(order[j])) return true;
            } else {
                const bool reverse = ray.d[node.axis] < 0.f;
                stack[used++] = reverse ? i + 1 : node.right;
                stack[used++] = reverse ? node.right : i + 1;
            }
        }
        return false;
    }
};

struct Shape {
    const ModelData* model;
    Index first;
    Tree triangles;
    const Vertex3D& vertex(Index tri, Index corner) const {
        return model->vertices[model->indices[first + 3 * tri + corner]];
    }
};
struct Placed { glm::mat4 inverse; Index shape; bool castShadow; };

struct Hit {
    float distance;
    Index object = UINT32_MAX, triangle = 0;
    float u = 0.f, v = 0.f;
};

struct Geometry {
    Tree objects;
    std::vector<Shape> shapes;
    std::vector<Placed> placed;
    float bias;

    bool build(const Snapshot& scene, const std::atomic<bool>& cancelled) {
        struct Key {
            MeshHandle mesh;
            Index first, count;
            bool operator==(const Key& b) const { return mesh == b.mesh && first == b.first && count == b.count; }
        };
        struct Hash {
            std::size_t operator()(const Key& k) const {
                return (std::size_t(k.mesh) * 16777619u ^ k.first) * 16777619u ^ k.count;
            }
        };
        std::unordered_map<Key, Index, Hash> indices;
        std::vector<Bounds3D> boxes;
        bias = std::max(0.00005f, scene.grid.step * 0.0001f);
        size_t total = 0;
        for (size_t i = 0; i < scene.instances.size(); ++i) {
            if (cancelled.load(std::memory_order_relaxed)) return false;
            const auto& inst = scene.instances[i];
            const Key key{inst.mesh, inst.firstIndex, inst.indexCount};
            auto [it, added] = indices.try_emplace(key, static_cast<Index>(shapes.size()));
            if (added) {
                const ModelData* model = scene.models[i].get();
                if (!model || !key.count || key.count % 3 || key.first > model->indices.size() ||
                    key.count > model->indices.size() - key.first) return false;
                total += key.count / 3;
                if (total > 4194304) return false;
                Shape shape{model, key.first, {}};
                std::vector<Bounds3D> local(key.count / 3, Bounds3D::empty());
                for (Index t = 0; t < key.count / 3; ++t)
                    for (Index k = 0; k < 3; ++k) local[t].expand(shape.vertex(t,k).position);
                shape.triangles.build(local);
                shapes.push_back(std::move(shape));
            }
            placed.push_back({glm::inverse(inst.model), it->second, inst.castShadow});
            boxes.push_back(shapes[it->second].triangles.nodes.front().bounds.transformed(inst.model));
        }
        objects.build(boxes);
        return true;
    }

    bool trace(const Ray& ray, Hit& hit, bool any) const {
        // Yerel ışın normalize edilmez. Orantısız ölçek altında da kesişim
        // parametresi dünya uzayındaki uzaklık olarak kalır.
        objects.visit(ray, hit.distance, [&](Index i) {
            const auto& m = placed[i];
            if (any && !m.castShadow) return false;
            const auto& shape = shapes[m.shape];
            const Ray local(Vec(m.inverse * glm::vec4(ray.p, 1.f)), glm::mat3(m.inverse) * ray.d);
            return shape.triangles.visit(local, hit.distance, [&](Index t) {
                const Vec a = shape.vertex(t,0).position;
                const Vec e = shape.vertex(t,1).position - a;
                const Vec f = shape.vertex(t,2).position - a;
                const Vec p = glm::cross(local.d, f);
                const float det = glm::dot(e,p);
                if (std::abs(det) < 1e-12f) return false;
                const Vec s = local.p - a;
                const float inv = 1.f / det, u = glm::dot(s, p) * inv;
                if (u < 0.f || u > 1.f) return false;
                const Vec q = glm::cross(s, e);
                const float v = glm::dot(local.d, q) * inv;
                if (v < 0.f || u + v > 1.f) return false;
                const float d = glm::dot(f, q) * inv;
                if (!(d > bias && d < hit.distance)) return false;
                hit = {d, i, t, u, v};
                return any;
            });
        });
        return hit.object != UINT32_MAX;
    }

    Vec shade(const Snapshot& scene, const Ray& ray, const Hit& hit) const {
        const auto& m = placed[hit.object];
        const auto& shape = shapes[m.shape];
        const auto& instance = scene.instances[hit.object];
        const auto flags = static_cast<Index>(instance.emission.w);
        const auto& a = shape.vertex(hit.triangle,0);
        const auto& b = shape.vertex(hit.triangle,1);
        const auto& c = shape.vertex(hit.triangle,2);
        Vec normal = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::dot(normal, a.normal + b.normal + c.normal) < 0.f) normal = -normal;
        normal = glm::normalize(glm::transpose(glm::mat3(m.inverse)) * normal);
        if (glm::dot(normal, ray.d) > 0.f) {
            if (!(flags & Material3DFlags::DoubleSided)) return Vec(0.f);
            normal = -normal;
        }
        Vec color = glm::max(Vec(instance.emission), Vec(0.f));
        if ((flags & Material3DFlags::Unlit) || instance.base.w >= 1.f) return color;
        Vec base = Vec(instance.base) * (1.f - std::clamp(instance.base.w, 0.f, 1.f));
        if (flags & Material3DFlags::VertexColor)
            base *= Vec(glm::unpackUnorm4x8(a.color) * (1.f - hit.u - hit.v) +
                        glm::unpackUnorm4x8(b.color) * hit.u + glm::unpackUnorm4x8(c.color) * hit.v);
        base = glm::clamp(base, Vec(0.f), Vec(1.f)) * 0.96f;
        const Vec point = ray.p + ray.d * hit.distance + normal * (bias * 2.f);
        for (const auto& light : scene.lights) {
            Vec l = -Vec(light.direction);
            float attenuation = 1.f, distance = 1e6f;
            if (light.position.w > 0.5f) {
                l = Vec(light.position) - point;
                distance = glm::length(l);
                if (distance >= light.direction.w || distance <= bias) continue;
                l /= distance;
                const float t = distance / light.direction.w;
                attenuation = (1.f - t * t) * (1.f - t * t);
                if (light.position.w > 1.5f) {
                    const float cosine = -glm::dot(l, Vec(light.direction));
                    if (cosine <= light.spot.y) continue;
                    if (light.spot.x > light.spot.y)
                        attenuation *= glm::smoothstep(light.spot.y, light.spot.x, cosine);
                }
            }
            const float cosine = glm::dot(normal, l);
            if (cosine <= 0.f) continue;
            Hit shadow{distance - bias};
            if (!trace(Ray(point,l), shadow, true)) color += base * Vec(light.color) * (attenuation * cosine);
        }
        return color;
    }
};

// Her prob 8×8 texel. İlk altı renk ±X, ±Y, ±Z için kosinüs ağırlıklı
// ışınım ve açık gök oranı. 8..61 arası altı yüzde 3×3 yönün uzaklık
// ortalaması ve standart sapması, prob aralığının iki katına kadar.
struct Sample { Vec direction; float weight; };
const auto& directions() {
    static const auto samples = [] {
        std::array<Sample, 216> out{};
        for (int face = 0; face < 6; ++face) {
            const int axis = face / 2;
            for (int j = 0; j < 9; ++j) {
                for (int r = 0; r < 4; ++r) {
                    Vec d(0.f);
                    d[axis] = (face & 1) ? -1.f : 1.f;
                    d[(axis + 1) % 3] = (2 * (j % 3) + (r & 1) + 0.5f) / 3.f - 1.f;
                    d[(axis + 2) % 3] = (2 * (j / 3) + (r >> 1) + 0.5f) / 3.f - 1.f;
                    const float inv = 1.f / glm::length(d);
                    out[static_cast<size_t>((9 * face + j) * 4 + r)] = {d * inv, inv * inv * inv};
                }
            }
        }
        return out;
    }();
    return samples;
}

std::uint8_t unorm(float v) {
    return std::isfinite(v) ? static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f) : 0;
}

struct Atlas {
    static constexpr int width = 512;
    std::vector<Pixel> pixels;
    float milliseconds = 0.f;
    int height() const { return static_cast<int>(pixels.size() / width); }
};

Atlas bake(const Snapshot& scene, const std::atomic<bool>& cancelled) {
    const auto start = steady_clock::now();
    Geometry geometry;
    if (!geometry.build(scene, cancelled)) return {};
    const auto& grid = scene.grid;
    const auto& samples = directions();
    Atlas result;
    result.pixels.resize(static_cast<size_t>((grid.size() + 63) / 64) * 8 * Atlas::width);
    for (int probe = 0; probe < grid.size(); ++probe) {
        if (cancelled.load(std::memory_order_relaxed)) return {};
        const Vec position = grid.origin + grid.step * Vec(probe % grid.n.x, (probe / grid.n.x) % grid.n.y,
                                                           probe / (grid.n.x * grid.n.y));
        const int offset = (probe / 64) * 8 * Atlas::width + (probe % 64) * 8;
        auto texel = [&](int i) -> Pixel& {
            return result.pixels[static_cast<size_t>(offset + (i / 8) * Atlas::width + i % 8)];
        };
        std::array<glm::vec4,6> sum{};
        sum.fill(glm::vec4(0.f));
        std::array<float,6> weight{};
        for (int cell = 0; cell < 54; ++cell) {
            float mean = 0.f, squared = 0.f;
            for (int i = 0; i < 4; ++i) {
                const auto& sample = samples[static_cast<size_t>(cell * 4 + i)];
                const Ray ray(position, sample.direction);
                Hit hit{grid.step * 16.f};
                glm::vec4 energy(0.f, 0.f, 0.f, 1.f);
                if (geometry.trace(ray, hit, false)) energy = glm::vec4(geometry.shade(scene, ray, hit), 0.f);
                const float d = std::min(hit.distance / (grid.step * 2.f), 1.f);
                mean += d * 0.25f;
                squared += d * d * 0.25f;
                for (int a = 0; a < 3; ++a) {
                    const size_t face = static_cast<size_t>(2 * a + (ray.d[a] < 0.f));
                    const float w = std::abs(ray.d[a]) * sample.weight;
                    sum[face] += energy * w;
                    weight[face] += w;
                }
            }
            texel(8 + cell) = {unorm(mean), unorm(std::sqrt(std::max(0.f, squared - mean * mean))), 0, 255};
        }
        for (int face = 0; face < 6; ++face) {
            const auto combined = sum[static_cast<size_t>(face)] / weight[static_cast<size_t>(face)];
            const Vec encoded = glm::sqrt(glm::max(Vec(combined) / 16.f, Vec(0.f)));
            texel(face) = {unorm(encoded.r), unorm(encoded.g), unorm(encoded.b), unorm(combined.w)};
        }
    }
    result.milliseconds = duration<float, std::milli>(steady_clock::now() - start).count();
    return result;
}

struct Entry {
    std::uint64_t serial;
    TextureHandle texture = kInvalidTexture;
    float milliseconds = 0.f;
    std::shared_ptr<const Snapshot> ready, pending;
    std::atomic<bool> cancelled{false};
    std::future<Atlas> job;

    explicit Entry(std::uint64_t id) : serial(id) {}
    // Girdiler ve iptal bayrağı, iş tamamlanana kadar bu düğümde kalır.
    void close(GraphicsDevice* device) {
        cancelled.store(true);
        if (job.valid()) job.wait();
        if (texture && device) device->destroyTexture(texture);
        texture = kInvalidTexture;
    }
    bool finish(GraphicsDevice& device, bool wait) {
        if (!job.valid() || (!wait && job.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)) return false;
        auto atlas = job.get();
        if (atlas.pixels.empty()) return false;
        TextureDesc desc;
        desc.pixels = atlas.pixels.data();
        desc.width = Atlas::width;
        desc.height = atlas.height();
        desc.filter = TextureFilter::Nearest;
        desc.generateMipmaps = false;
        desc.debugName = "Light probes";
        const auto next = device.createTexture(desc);
        if (!next) return false;
        if (texture) device.destroyTexture(texture);
        texture = next;
        milliseconds = atlas.milliseconds;
        ready = pending;
        return true;
    }
};
std::list<Entry> cache;
} // namespace

Result update(GraphicsDevice& device, std::uint64_t serial, const Environment3DSettings& env,
              const std::vector<RayInstance3D>& instances, const Models& models,
              const std::vector<Light3DGPU>& lights, bool wait) {
    auto it = std::find_if(cache.begin(), cache.end(), [&](const Entry& entry) { return entry.serial == serial; });
    if (!env.indirectLighting || instances.empty() || instances.size() > 262144 || instances.size() != models.size() ||
        !std::isfinite(env.probeSpacing) || !std::isfinite(env.indirectIntensity) ||
        !std::isfinite(env.probeCenter.x) || !std::isfinite(env.probeCenter.y) || !std::isfinite(env.probeCenter.z)) {
        if (it != cache.end()) {
            it->close(&device);
            cache.erase(it);
        }
        return {};
    }
    if (it != cache.end()) {
        cache.splice(cache.begin(), cache, it);
    } else {
        if (cache.size() >= 4) {
            cache.back().close(&device);
            cache.pop_back();
        }
        cache.emplace_front(serial);
    }
    auto& entry = cache.front();
    const int n = std::clamp(env.probeResolution, 4, 24);
    const float spacing = std::clamp(env.probeSpacing, 0.1f, 100.f);
    const glm::ivec3 count(n, (n + 1) / 2, n);
    const Grid grid{env.probeCenter - (Vec(count) - 1.f) * (spacing * 0.5f), spacing, count};
    auto matches = [&](const std::shared_ptr<const Snapshot>& s) {
        return s && s->grid == grid && s->instances == instances && s->models == models &&
               s->lights.size() == lights.size() && std::equal(s->lights.begin(), s->lights.end(), lights.begin(), sameLight);
    };
    Result result;
    try {
        // Bir sahne için bir iş. Hesap sürerken gelen değişiklikler birikmez,
        // bittiğinde doğrudan en güncel geometriye geçilir.
        result.uploaded = entry.finish(device, wait);
        if (!entry.job.valid() && !matches(entry.ready) && !matches(entry.pending)) {
            auto input = std::make_shared<Snapshot>(Snapshot{grid,instances,models,lights});
            auto* cancel = &entry.cancelled;
            entry.pending = input;
            entry.job = std::async(std::launch::async, [input,cancel] { return bake(*input, *cancel); });
            if (wait) result.uploaded = entry.finish(device, true);
        }
    } catch (const std::exception& e) {
        LOG_WARN("Işık probları hesaplanamadı: " << e.what());
    }
    result.updating = entry.job.valid();
    if (entry.ready && entry.ready->grid == grid && (result.updating || matches(entry.ready))) {
        result.texture = entry.texture;
        result.origin = glm::vec4(grid.origin, 1.f / grid.step);
        result.grid = glm::vec4(Vec(grid.n), std::clamp(env.indirectIntensity, 0.f, 4.f));
        result.milliseconds = entry.milliseconds;
    }
    return result;
}

void shutdown(GraphicsDevice* device) {
    for (auto& entry : cache) entry.close(device);
    cache.clear();
}
} // namespace LightProbes

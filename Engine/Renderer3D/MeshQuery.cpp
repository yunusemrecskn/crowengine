#include "Renderer3D/MeshQuery.h"
#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/ModelPose.h"
#include "Scene/Components/Components.h"
#include "Scene/Hierarchy.h"
#include "Scene/Transform3D.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace MeshQuery {

namespace {

const ModelData* modelOf(const MeshRendererComponent& mr, std::shared_ptr<const ModelData>& keep) {
    if (mr.source == MeshSource::Primitive) return &MeshLibrary::primitiveData(mr.primitive);
    if (mr.modelPath.empty()) return nullptr;
    keep = MeshLibrary::modelData(mr.modelPath);
    return keep.get();
}

bool invertible(const glm::mat4& m) { return std::abs(glm::determinant(glm::mat3(m))) > 1e-12f; }

}  // namespace

bool rayBox(const glm::vec3& o, const glm::vec3& d, const Bounds3D& b, float& tEnter) {
    if (!b.valid()) return false;
    float t0 = 0.f, t1 = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-12f) {
            if (o[i] < b.min[i] || o[i] > b.max[i]) return false;
            continue;
        }
        float a = (b.min[i] - o[i]) / d[i], c = (b.max[i] - o[i]) / d[i];
        if (a > c) std::swap(a, c);
        t0 = std::max(t0, a);
        t1 = std::min(t1, c);
        if (t0 > t1) return false;
    }
    tEnter = t0;
    return true;
}

bool rayTriangle(const glm::vec3& o, const glm::vec3& d, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                 float& t) {
    const glm::vec3 e1 = b - a, e2 = c - a;
    const glm::vec3 p = glm::cross(d, e2);
    const float det = glm::dot(e1, p);
    if (std::abs(det) < 1e-12f) return false;
    const float inv = 1.f / det;
    const glm::vec3 s = o - a;
    const float u = glm::dot(s, p) * inv;
    if (u < 0.f || u > 1.f) return false;
    const glm::vec3 q = glm::cross(s, e1);
    const float v = glm::dot(d, q) * inv;
    if (v < 0.f || u + v > 1.f) return false;
    t = glm::dot(e2, q) * inv;
    return t > 0.f;
}

bool rayModel(const ModelData& data, const glm::mat4& world, int meshIndex, bool precise, const glm::vec3& o,
              const glm::vec3& d, float& best, glm::vec3* normal) {
    bool hit = false;
    auto testMesh = [&](const glm::mat4& m, int index) {
        if (index < 0 || static_cast<size_t>(index) >= data.meshes.size() || !invertible(m)) return;
        // Yerel uzayda ışın: aynı t (afin dönüşüm parametreyi korur).
        const glm::mat4 inv = glm::inverse(m);
        const glm::vec3 lo(inv * glm::vec4(o, 1.f)), ld(inv * glm::vec4(d, 0.f));
        const ModelMesh& mesh = data.meshes[static_cast<size_t>(index)];
        float tBox;
        if (!rayBox(lo, ld, mesh.bounds, tBox) || tBox >= best) return;
        if (!precise) {
            best = tBox;
            hit = true;
            if (normal) {
                // Kutunun giriş yüzü: giriş noktasının en yakın olduğu yüz.
                const glm::vec3 p = lo + ld * tBox, c = mesh.bounds.center(), e = mesh.bounds.extent();
                glm::vec3 n(0.f);
                float bestAxis = -1.f;
                for (int i = 0; i < 3; ++i) {
                    const float r = e[i] > 1e-9f ? std::abs(p[i] - c[i]) / e[i] : 0.f;
                    if (r > bestAxis) { bestAxis = r; n = glm::vec3(0.f); n[i] = p[i] >= c[i] ? 1.f : -1.f; }
                }
                *normal = glm::normalize(glm::transpose(glm::mat3(inv)) * n);
            }
            return;
        }
        for (const ModelPrimitive& prim : mesh.primitives) {
            float tp;
            if (!rayBox(lo, ld, prim.bounds, tp) || tp >= best) continue;
            const std::uint32_t end = prim.firstIndex + prim.indexCount;
            for (std::uint32_t i = prim.firstIndex; i + 3 <= end && i + 2 < data.indices.size(); i += 3) {
                const std::uint32_t ia = data.indices[i], ib = data.indices[i + 1], ic = data.indices[i + 2];
                if (ia >= data.vertices.size() || ib >= data.vertices.size() || ic >= data.vertices.size()) continue;
                const glm::vec3& a = data.vertices[ia].position;
                const glm::vec3& b = data.vertices[ib].position;
                const glm::vec3& c = data.vertices[ic].position;
                float t;
                if (rayTriangle(lo, ld, a, b, c, t) && t < best) {
                    best = t;
                    hit = true;
                    if (normal) {
                        // Normal dünya uzayına ters-devrik ile; ışına bakan yüz.
                        glm::vec3 n = glm::transpose(glm::mat3(inv)) * glm::cross(b - a, c - a);
                        const float len = glm::length(n);
                        n = len > 1e-12f ? n / len : glm::vec3(0.f, 1.f, 0.f);
                        *normal = glm::dot(n, d) > 0.f ? -n : n;
                    }
                }
            }
        }
    };
    if (meshIndex < 0) {
        for (const ModelNode& node : data.nodes)
            if (node.mesh >= 0) testMesh(world * ModelPose::meshMatrix(node, node.world), node.mesh);
    } else {
        testMesh(world, meshIndex);
    }
    return hit;
}

bool worldBounds(const entt::registry& reg, entt::entity e, Bounds3D& out, const Renderer3D::View* view) {
    if (!reg.valid(e)) return false;
    const glm::mat4 world = Transform3D::world(reg, e);
    if (const auto* mr = reg.try_get<MeshRendererComponent>(e)) {
        std::shared_ptr<const ModelData> keep;
        const ModelData* data = modelOf(*mr, keep);
        if (!data) return false;
        out = Bounds3D::empty();
        if (mr->source == MeshSource::Model && mr->meshIndex < 0) {
            for (const ModelNode& node : data->nodes)
                if (node.mesh >= 0 && static_cast<size_t>(node.mesh) < data->meshes.size()) {
                    const Bounds3D b = data->meshes[static_cast<size_t>(node.mesh)].bounds.transformed(world * ModelPose::meshMatrix(node, node.world));
                    if (b.valid()) { out.expand(b.min); out.expand(b.max); }
                }
        } else {
            const int index = mr->source == MeshSource::Model ? mr->meshIndex : 0;
            if (index >= 0 && static_cast<size_t>(index) < data->meshes.size())
                out = data->meshes[static_cast<size_t>(index)].bounds.transformed(world);
        }
        return out.valid();
    }
    if (view) {
        const auto* s3 = reg.try_get<Sprite3DComponent>(e);
        const auto* sp = reg.try_get<SpriteComponent>(e);
        if (s3 && sp) {
            Bounds3D quad = Bounds3D::empty();
            quad.expand({ -0.5f, -0.5f, 0.f });
            quad.expand({ 0.5f, 0.5f, 0.f });
            out = quad.transformed(Renderer3D::spriteMatrix(*view, world, *s3, *sp));
            return out.valid();
        }
    }
    return false;
}

bool raycast(const entt::registry& reg, const glm::vec3& origin, const glm::vec3& direction, Hit& out,
             const Options& options) {
    const float len = glm::length(direction);
    if (len < 1e-12f || options.maxDistance <= 0.f) return false;
    const glm::vec3 dir = direction / len;
    auto skipped = [&](entt::entity e) {
        return reg.all_of<HiddenTag>(e) ||
               (options.ignore != entt::null && reg.valid(options.ignore) &&
                Hierarchy::isAncestorOrSelf(reg, options.ignore, e));
    };
    float best = options.maxDistance;
    entt::entity hitEntity = entt::null;
    glm::vec3 normal(0.f, 1.f, 0.f);
    for (const entt::entity e : reg.view<const MeshRendererComponent>()) {
        if (skipped(e)) continue;
        const auto& mr = reg.get<MeshRendererComponent>(e);
        std::shared_ptr<const ModelData> keep;
        const ModelData* data = modelOf(mr, keep);
        if (!data) continue;
        const int index = mr.source == MeshSource::Model ? mr.meshIndex : 0;
        glm::vec3 n;
        if (rayModel(*data, Transform3D::world(reg, e), index, options.precise, origin, dir, best, &n)) {
            hitEntity = e;
            normal = n;
        }
    }
    if (options.sprites && options.view) {
        for (const entt::entity e : reg.view<const Sprite3DComponent, const SpriteComponent>()) {
            if (skipped(e)) continue;
            const glm::mat4 m = Renderer3D::spriteMatrix(*options.view, Transform3D::world(reg, e),
                                                         reg.get<Sprite3DComponent>(e), reg.get<SpriteComponent>(e));
            if (!invertible(m)) continue;
            const glm::mat4 inv = glm::inverse(m);
            const glm::vec3 lo(inv * glm::vec4(origin, 1.f)), ld(inv * glm::vec4(dir, 0.f));
            if (std::abs(ld.z) < 1e-9f) continue;
            const float t = -lo.z / ld.z;
            const glm::vec3 p = lo + ld * t;
            if (t > 0.f && t < best && std::abs(p.x) <= 0.5f && std::abs(p.y) <= 0.5f) {
                best = t;
                hitEntity = e;
                const glm::vec3 n = glm::normalize(glm::transpose(glm::mat3(inv)) * glm::vec3(0.f, 0.f, 1.f));
                normal = glm::dot(n, dir) > 0.f ? -n : n;
            }
        }
    }
    if (hitEntity == entt::null) return false;
    out.entity = hitEntity;
    out.distance = best;
    out.point = origin + dir * best;
    out.normal = normal;
    return true;
}

}  // namespace MeshQuery

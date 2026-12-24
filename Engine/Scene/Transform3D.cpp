#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include "Scene/RenderChanges.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace Transform3D {
namespace {

constexpr int kMaxDepth = 256;   // bozuk veride sonsuz döngüye karşı

entt::entity parentOf(const entt::registry& reg, entt::entity e) {
    const auto* rel = reg.try_get<RelationshipComponent>(e);
    return rel && rel->parent != entt::null && reg.valid(rel->parent) ? rel->parent : entt::null;
}

bool invertible(const glm::mat4& m) { return std::abs(glm::determinant(glm::mat3(m))) > 1e-12f; }

// X ve Y eksenlerinden Gram-Schmidt ile dik, sağ elli dönüş (eğilmeli
// ebeveynlerde yaklaşık). Aynalamanın işareti ölçekte tutulur.
glm::mat3 orthonormal(glm::vec3 x, glm::vec3 y) {
    const float lx = glm::length(x);
    x = lx > 1e-12f ? x / lx : glm::vec3(1.f, 0.f, 0.f);
    y -= x * glm::dot(x, y);
    const float ly = glm::length(y);
    y = ly > 1e-12f ? y / ly : (std::abs(x.y) < 0.9f ? glm::normalize(glm::cross(glm::vec3(0.f, 0.f, 1.f), x))
                                                     : glm::normalize(glm::cross(glm::vec3(1.f, 0.f, 0.f), x)));
    return glm::mat3(x, y, glm::cross(x, y));
}

}  // namespace

// ── Açılar ─────────────────────────────────────────────────────────────────
glm::mat3 rotationMatrix(const glm::vec3& d) {
    glm::mat4 m(1.f);
    m = glm::rotate(m, glm::radians(d.z), { 0.f, 0.f, 1.f });
    m = glm::rotate(m, glm::radians(d.y), { 0.f, 1.f, 0.f });
    m = glm::rotate(m, glm::radians(d.x), { 1.f, 0.f, 0.f });
    return glm::mat3(m);
}

glm::vec3 eulerDegrees(const glm::mat3& m) {
    // R = Rz(c) · Ry(b) · Rx(a); m[sütun][satır].
    const float r20 = std::clamp(m[0][2], -1.f, 1.f);
    float a, b, c;
    if (std::abs(r20) < 0.99999f) {
        b = std::asin(-r20);
        a = std::atan2(m[1][2], m[2][2]);
        c = std::atan2(m[0][1], m[0][0]);
    } else if (r20 < 0.f) {   // b = +90°
        b = glm::half_pi<float>();
        c = 0.f;
        a = std::atan2(m[1][0], m[1][1]);
    } else {                  // b = -90°
        b = -glm::half_pi<float>();
        c = 0.f;
        a = std::atan2(-m[1][0], m[1][1]);
    }
    glm::vec3 out = glm::degrees(glm::vec3(a, b, c));
    for (int i = 0; i < 3; ++i)
        if (std::abs(out[i]) < 1e-4f) out[i] = 0.f;   // -0 ve gürültü yazılmasın
    return out;
}

glm::quat toQuat(const glm::vec3& eulerDeg) { return glm::normalize(glm::quat_cast(rotationMatrix(eulerDeg))); }
glm::vec3 toEuler(const glm::quat& q) { return eulerDegrees(glm::mat3_cast(glm::normalize(q))); }

glm::quat lookRotation(const glm::vec3& forwardDir, const glm::vec3& upDir) {
    const float len = glm::length(forwardDir);
    if (len < 1e-8f) return glm::quat(1.f, 0.f, 0.f, 0.f);
    const glm::vec3 z = -forwardDir / len;   // nesnenin +Z ekseni geriye bakar
    glm::vec3 u = upDir;
    if (glm::length(glm::cross(u, z)) < 1e-4f) u = std::abs(z.y) < 0.9f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(0.f, 0.f, -1.f);
    const glm::vec3 x = glm::normalize(glm::cross(u, z));
    const glm::vec3 y = glm::cross(z, x);
    return glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
}

void decompose(const glm::mat4& m, glm::vec3& position, glm::vec3& eulerDeg, glm::vec3& scale) {
    position = glm::vec3(m[3]);
    const glm::vec3 x(m[0]), y(m[1]), z(m[2]);   // sütunlar: ölçekli eksenler
    scale = { glm::length(x), glm::length(y), glm::length(z) };
    if (glm::determinant(glm::mat3(m)) < 0.f) scale.x = -scale.x;
    const glm::mat3 r = orthonormal(scale.x < 0.f ? -x : x, y);
    eulerDeg = eulerDegrees(r);
}

// ── Dünya dönüşümü ─────────────────────────────────────────────────────────
glm::mat4 local(const entt::registry& reg, entt::entity e) {
    const auto* t = reg.try_get<TransformComponent>(e);
    return t ? t->getMatrix() : glm::mat4(1.f);
}

glm::mat4 world(const entt::registry& reg, entt::entity e) {
    if (!reg.valid(e)) return glm::mat4(1.f);
    glm::mat4 m = local(reg, e);
    entt::entity p = parentOf(reg, e);
    for (int depth = 0; p != entt::null && depth < kMaxDepth; ++depth) {
        m = local(reg, p) * m;
        p = parentOf(reg, p);
    }
    return m;
}

glm::mat4 parentWorld(const entt::registry& reg, entt::entity e) {
    const entt::entity p = reg.valid(e) ? parentOf(reg, e) : entt::null;
    return p == entt::null ? glm::mat4(1.f) : world(reg, p);
}

glm::vec3 worldPosition(const entt::registry& reg, entt::entity e) { return glm::vec3(world(reg, e)[3]); }

glm::quat worldRotation(const entt::registry& reg, entt::entity e) {
    glm::vec3 p, r, s;
    decompose(world(reg, e), p, r, s);
    return toQuat(r);
}

glm::vec3 worldScale(const entt::registry& reg, entt::entity e) {
    glm::vec3 p, r, s;
    decompose(world(reg, e), p, r, s);
    return s;
}

namespace {
glm::vec3 axis(const entt::registry& reg, entt::entity e, int column, float sign) {
    const glm::vec3 v = glm::vec3(world(reg, e)[column]) * sign;
    const float len = glm::length(v);
    if (len > 1e-8f) return v / len;
    glm::vec3 fallback(0.f);
    fallback[column] = sign;
    return fallback;
}
}  // namespace

glm::vec3 forward(const entt::registry& reg, entt::entity e) { return axis(reg, e, 2, -1.f); }
glm::vec3 right(const entt::registry& reg, entt::entity e) { return axis(reg, e, 0, 1.f); }
glm::vec3 up(const entt::registry& reg, entt::entity e) { return axis(reg, e, 1, 1.f); }

// ── Ayarlama ───────────────────────────────────────────────────────────────
void setWorldPosition(entt::registry& reg, entt::entity e, const glm::vec3& position) {
    auto* t = reg.try_get<TransformComponent>(e);
    if (!t) return;
    const glm::mat4 pw = parentWorld(reg, e);
    if (!invertible(pw)) return;
    RenderChanges::mark(reg, e, RenderDirty::Transform);
    t->position = glm::vec3(glm::inverse(pw) * glm::vec4(position, 1.f));
}

void setWorldMatrix(entt::registry& reg, entt::entity e, const glm::mat4& worldMatrix) {
    auto* t = reg.try_get<TransformComponent>(e);
    if (!t) return;
    const glm::mat4 pw = parentWorld(reg, e);
    if (!invertible(pw)) return;
    RenderChanges::mark(reg, e, RenderDirty::Transform);
    decompose(glm::inverse(pw) * worldMatrix, t->position, t->rotation, t->scale);
}

void setWorldPose(entt::registry& reg, entt::entity e, const glm::vec3& position, const glm::quat& rotation) {
    auto* t = reg.try_get<TransformComponent>(e);
    if (!t) return;
    const glm::mat4 pw = parentWorld(reg, e);
    if (!invertible(pw)) return;
    RenderChanges::mark(reg, e, RenderDirty::Transform);
    // Ölçek yerelde korunur: yalnız konum ve dönüş dünya değerine çekilir.
    const glm::mat4 inv = glm::inverse(pw);
    t->position = glm::vec3(inv * glm::vec4(position, 1.f));
    const glm::mat3 localRot = glm::mat3(inv) * glm::mat3_cast(glm::normalize(rotation));
    // decompose dünya yansımasını X'te tutar. Yerel ölçeği değiştirmediğimiz
    // için o işareti ve yerel eksen işaretlerini dönüşten geri çıkart.
    const float signY = t->scale.y < 0.f ? -1.f : 1.f;
    const float signZ = t->scale.z < 0.f ? -1.f : 1.f;
    const float parentSign = glm::determinant(glm::mat3(pw)) < 0.f ? -1.f : 1.f;
    t->rotation = eulerDegrees(orthonormal(localRot[0] * (parentSign * signY * signZ), localRot[1] * signY));
}

void setWorldRotation(entt::registry& reg, entt::entity e, const glm::quat& rotation) {
    setWorldPose(reg, e, worldPosition(reg, e), rotation);
}

void lookAt(entt::registry& reg, entt::entity e, const glm::vec3& target, const glm::vec3& upDir) {
    const glm::vec3 from = worldPosition(reg, e);
    if (glm::length(target - from) < 1e-6f) return;
    setWorldPose(reg, e, from, lookRotation(target - from, upDir));
}

namespace {
bool local3D(const entt::registry& reg, entt::entity e) {
    if (reg.any_of<MeshRendererComponent, Camera3DComponent, Light3DComponent, Sprite3DComponent,
                   ParticleEmitter3DComponent, Animator3DComponent, BoneAttachment3DComponent>(e) ||
        reg.any_of<RigidBody3DComponent, Collider3DComponent, CharacterBody3DComponent, Joint3DComponent>(e))
        return true;
    const auto* t = reg.try_get<TransformComponent>(e);
    return t && (t->rotation.x != 0.f || t->rotation.y != 0.f);
}

bool has3DChild(const entt::registry& reg, entt::entity e, int depth) {
    const auto* rel = reg.try_get<RelationshipComponent>(e);
    if (!rel || depth >= kMaxDepth) return false;
    for (const auto child : rel->children)
        if (reg.valid(child) && (local3D(reg, child) || has3DChild(reg, child, depth + 1))) return true;
    return false;
}
} // namespace

bool uses3D(const entt::registry& reg, entt::entity e, bool includeChildren) {
    if (!reg.valid(e)) return false;
    int depth = 0;
    for (auto p = e; p != entt::null && depth < kMaxDepth; p = parentOf(reg, p), ++depth)
        if (local3D(reg, p)) return true;
    return includeChildren && has3DChild(reg, e, 0);
}

}  // namespace Transform3D

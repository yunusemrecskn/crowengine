#pragma once
// ══════════════════════════════════════════════════════════════════════════════
//  Transform3D — ebeveyn zinciri boyunca tam 3D dönüşüm
//
//  Hierarchy::World 2D içindir (düzlemde konum, iki eksen, z sırası). 3D
//  nesnelerin (mesh, 3D kamera, 3D ışık, 3D fizik) dünya dönüşümü 4×4 matristir:
//  dünya = ebeveynDünya · yerel, yerel = T · Rz · Ry · Rx · S
//  (TransformComponent::getMatrix ile aynı; açılar derece).
//
//  Eksenler: sağ +X, yukarı +Y, ileri -Z (glTF ve Godot gibi sağ el kuralı).
// ══════════════════════════════════════════════════════════════════════════════
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Transform3D {

// ── Açılar ─────────────────────────────────────────────────────────────────
// Euler (derece; R = Rz · Ry · Rx) ↔ dönüş. eulerDegrees ölçeksiz (dik) dönüş
// matrisi bekler; kilitlenmede (Y = ±90°) Z açısı 0 seçilir.
glm::mat3 rotationMatrix(const glm::vec3& eulerDegrees);
glm::vec3 eulerDegrees(const glm::mat3& rotation);
glm::quat toQuat(const glm::vec3& eulerDegrees);
glm::vec3 toEuler(const glm::quat& rotation);
// İleri yönü (-Z) `forward` olan dönüş; up yukarıya en yakın eksen.
glm::quat lookRotation(const glm::vec3& forward, const glm::vec3& up = { 0.f, 1.f, 0.f });

// Matrisi konum, Euler açısı (derece) ve ölçeğe ayırır (eğilme yok sayılır;
// aynalı matriste X ölçeği eksi olur).
void decompose(const glm::mat4& m, glm::vec3& position, glm::vec3& eulerDeg, glm::vec3& scale);

// ── Dünya dönüşümü ─────────────────────────────────────────────────────────
glm::mat4 local(const entt::registry& reg, entt::entity e);
glm::mat4 world(const entt::registry& reg, entt::entity e);
glm::mat4 parentWorld(const entt::registry& reg, entt::entity e);
glm::vec3 worldPosition(const entt::registry& reg, entt::entity e);
glm::quat worldRotation(const entt::registry& reg, entt::entity e);
glm::vec3 worldScale(const entt::registry& reg, entt::entity e);
// Dünya ekseninde birim yönler.
glm::vec3 forward(const entt::registry& reg, entt::entity e);   // -Z
glm::vec3 right(const entt::registry& reg, entt::entity e);     // +X
glm::vec3 up(const entt::registry& reg, entt::entity e);        // +Y

// ── Ayarlama (yerel değerler ebeveyne göre hesaplanır) ─────────────────────
// Sıfır ölçekli ebeveynde dünya pozu kurulamaz: yerel değerler korunur.
void setWorldPosition(entt::registry& reg, entt::entity e, const glm::vec3& position);
void setWorldRotation(entt::registry& reg, entt::entity e, const glm::quat& rotation);
void setWorldPose(entt::registry& reg, entt::entity e, const glm::vec3& position, const glm::quat& rotation);
void setWorldMatrix(entt::registry& reg, entt::entity e, const glm::mat4& world);
// Nesnenin -Z yönünü hedefe çevirir (konum değişmez).
void lookAt(entt::registry& reg, entt::entity e, const glm::vec3& target, const glm::vec3& up = { 0.f, 1.f, 0.f });

// Nesne ya da atalarından biri 3D mi (3D bileşeni: mesh, kamera, ışık, sprite,
// parçacık, animasyon, 3D fizik ya da eklem; ya da X/Y açısı var)? 2D hiyerarşi
// hesabı (Hierarchy::World) bu nesnelerde yetmez. includeChildren: 3D nesneleri
// toplayan boş grup da 3D sayılır (Z konumu ve ölçeği çocukları taşır).
bool uses3D(const entt::registry& reg, entt::entity e, bool includeChildren = true);

}  // namespace Transform3D

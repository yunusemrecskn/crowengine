#pragma once
#include "Renderer3D/Model.h"
#include "Renderer3D/Renderer3D.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>

// ══════════════════════════════════════════════════════════════════════════════
//  MeshQuery — 3D çizim geometrisine ışın testleri (fizik gerektirmez)
//
//  Mesh çizicilerin üçgenlerine (istenirse 3D sprite dörtgenlerine de) ışın
//  atar: nişan alma, fareyle nesne seçme, zemin yüksekliği, görüş hattı.
//  Çarpıştırıcısı olmayan nesnelerde de çalışır. Önce kutularla eler, sonra
//  yalnız kutusuna değilen mesh'in üçgenlerine bakar; yine de çok sayıda
//  büyük mesh'e her kare çok ışın atılacaksa fizik sorgusu daha hızlıdır.
//
//      MeshQuery::Hit hit;
//      if (MeshQuery::raycast(reg, origin, direction, hit)) { hit.entity, hit.point, hit.normal }
// ══════════════════════════════════════════════════════════════════════════════
namespace MeshQuery {

struct Hit {
    entt::entity entity = entt::null;
    float        distance = 0.f;            // ışının başından (yön birim ise metre)
    glm::vec3    point{ 0.f };
    glm::vec3    normal{ 0.f, 1.f, 0.f };   // dünya uzayında, ışına bakan yüz
};

struct Options {
    float        maxDistance = 1000.f;
    entt::entity ignore = entt::null;        // bu nesne ve alt ağacı atlanır (ör. ışını atan)
    bool         precise = true;             // false: yalnız kutular (hızlı, kaba)
    bool         sprites = false;            // 3D sprite dörtgenleri de
    const Renderer3D::View* view = nullptr;  // kameraya dönen sprite'ların yönü için (sprites)
};

// Işının ilk değdiği görünür (HiddenTag'siz) mesh ya da 3D sprite.
bool raycast(const entt::registry& reg, const glm::vec3& origin, const glm::vec3& direction, Hit& out,
             const Options& options = {});

// Nesnenin mesh'inin dünyadaki kutusu (modelin bütün düğümleri). view verilirse
// 3D sprite'ın dörtgeni de. İkisi de yoksa false.
bool worldBounds(const entt::registry& reg, entt::entity e, Bounds3D& out, const Renderer3D::View* view = nullptr);

// ── Alt düzey ───────────────────────────────────────────────────────────────
// Kutuya ışın: girişin ışın parametresi (başlangıç kutunun içindeyse 0).
bool rayBox(const glm::vec3& origin, const glm::vec3& dir, const Bounds3D& box, float& tEnter);
// Üçgene ışın (iki yüzlü, Möller–Trumbore).
bool rayTriangle(const glm::vec3& origin, const glm::vec3& dir, const glm::vec3& a, const glm::vec3& b,
                 const glm::vec3& c, float& t);
// Modele (meshIndex < 0: bütün düğümler) ışın. best'ten yakın bir kesişim
// bulunursa best (dünya ışınının parametresi) ve normal güncellenir.
bool rayModel(const ModelData& data, const glm::mat4& world, int meshIndex, bool precise,
              const glm::vec3& origin, const glm::vec3& dir, float& best, glm::vec3* normal = nullptr);

}  // namespace MeshQuery

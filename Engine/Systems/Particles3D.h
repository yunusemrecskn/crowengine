#pragma once
#include <entt/entt.hpp>

class Scene;
struct ParticleEmitter3DComponent;

// ══════════════════════════════════════════════════════════════════════════════
//  Particles3D — 3D parçacık yayıcılarının işlemcideki benzetimi
//
//  update(): yayıcıları ilerletir (yayma, yerçekimi, sönüm, ölüm). Düzenleme
//  modunda editör onlyPreview=true ile çağırır: yalnız "preview" işaretli
//  yayıcılar canlanır. Çizim Renderer3D'dedir (kameraya dönük dörtgenler).
//  Havuz yayıcının içindedir; ölen parçacıklar doğum sırası korunarak sıkıştırılır.
// ══════════════════════════════════════════════════════════════════════════════
namespace Particles3D {

void update(Scene& scene, float dt, bool onlyPreview = false);

// Yayıcıya anında count parçacık doğurur (count < 0: havuzun boş yeri kadar).
// Doğan parçacık sayısı.
int burst(entt::registry& reg, entt::entity emitter, int count = -1);

// Sahnedeki canlı 3D parçacık sayısı.
int aliveCount(const entt::registry& reg);

}  // namespace Particles3D

#pragma once
#include "Scene/Components/Animation3DComponents.h"
#include "Renderer3D/ModelPose.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class Scene;

// ══════════════════════════════════════════════════════════════════════════════
//  Animation3D — model animasyonlarının oynatılması (Animator3DComponent)
//
//  Scene::onUpdate'te script'lerden ve Animasyon Ağacı'ndan SONRA çalışır:
//  klibi ilerletir, geçişi ve 1D karışımı uygular, düğüm matrislerini kurar
//  ve kemiğe bağlı nesneleri taşır. Köşeleri çizici büker (yalnız çizilen
//  karede, bir kez). Döngüsüz klip bitince AnimationFinished yayılır
//  (Script::onAnimationFinished).
// ══════════════════════════════════════════════════════════════════════════════
struct Animator3DRuntime {
    std::shared_ptr<const ModelData> model;   // pozun kurulduğu model (değişince yeniden kurulur)
    std::vector<NodePose>  local, scratch;
    std::vector<glm::mat4> world;             // düğümlerin model uzayındaki matrisleri
    std::uint64_t          poseVersion = 0;   // poz her değiştiğinde artar
    // Çizicinin önbelleği: bu pozdan bükülmüş köşeler (yalnız çizilen karede).
    mutable std::vector<Vertex3D> skinned;
    mutable std::uint64_t         skinnedVersion = ~std::uint64_t(0);
};

namespace Animation3D {

// Nesnenin Mesh bileşenindeki modelin verisi (model değilse ya da okunamadıysa nullptr).
std::shared_ptr<const ModelData> modelOf(const entt::registry& reg, entt::entity e);

// Modelin animasyon adları (dosyadaki sırayla).
std::vector<std::string> clips(const entt::registry& reg, entt::entity e);
// Animasyonun süresi (sn); yoksa 0.
float length(const entt::registry& reg, entt::entity e, const std::string& name);

// Oynatma. fade < 0: bileşenin blendTime'ı. Aynı klip oynuyorsa restart
// olmadıkça baştan başlamaz; bitmiş (döngüsüz) klip yeniden oynar, 2D
// Animation::play gibi. Klip modelde yoksa da ad yazılır (model sonradan
// yüklenebilir); dönüş: klip modelde var mı.
bool play(entt::registry& reg, entt::entity e, const std::string& name, float fade = -1.f, bool restart = false);
void stop(Animator3DComponent& animator);

// Bütün animatörleri dt kadar ilerletir ve pozları kurar; kemiğe bağlı
// nesneleri taşır, biten klipleri yayar.
void update(Scene& scene, float dt);
// Editör: oyun dışında pozları kurar (dt = 0 ilerletmez; önizlenen nesne için
// dt verilir). Olay yaymaz.
void refresh(entt::registry& reg, float dt = 0.f, entt::entity advance = entt::null);

// Nesnenin güncel pozu (model değiştiyse ya da kurulmadıysa nullptr).
const Animator3DRuntime* pose(const entt::registry& reg, entt::entity e);
// Kemiğin (düğümün) dünya matrisi: nesnenin dünya matrisi × düğümün poz
// matrisi (animatör yoksa dinlenme pozu). Kemik yoksa false.
bool boneWorld(const entt::registry& reg, entt::entity e, const std::string& bone, glm::mat4& out);
// Modeldeki kemik/düğüm adları (Inspector'ın kemik seçimi): önce eklemler.
std::vector<std::string> bones(const entt::registry& reg, entt::entity e);

}  // namespace Animation3D

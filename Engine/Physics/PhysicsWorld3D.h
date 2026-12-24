#pragma once
#include "Core/Export.h"
#include "Scene/SceneService.h"
#include <glm/glm.hpp>
#include <entt/entt.hpp>
#include <cstdint>
#include <memory>
#include <vector>

class Scene;
struct Collider3DComponent;

// ══════════════════════════════════════════════════════════════════════════════
//  PhysicsWorld3D — 3D fizik dünyası (Jolt Physics 5.7, ThirdParty/JoltPhysics)
//
//  Sahnenin servisidir (Scene::enablePhysics3D kurar). Oyun sahnesinde 3D
//  fizik bileşeni (RigidBody3D, Collider3D, CharacterBody3D) varsa ya da oyun
//  sırasında ilk kez eklenirse kendiliğinden kurulur. Jolt yalnız bu modülün
//  .cpp dosyasındadır; bu başlık ve script API'si Jolt türü taşımaz.
//
//  Adım: 2D fizikle aynı sabit adım (60 Hz). Sahnede 2D fizik dünyası varsa
//  onun döngüsü her onFixedUpdate'ten sonra iki dünyayı birlikte ilerletir.
//  2D dünyası yoksa kendi biriktiricisiyle adımlar ve
//  onFixedUpdate'i kendisi çağırır.
//
//  Eşitleme: oyun kodu Transform'u değiştirirse gövde oraya taşınır
//  (kinematik gövde hızla sürülür, üstündekini taşır; diğerleri ışınlanır).
//  Dinamik gövdelerin pozu her adımdan sonra Transform'a yazılır; çizimde son
//  iki adımın arasında oranlanır (fizik interpolasyonu, 2D ile aynı ayar).
//
//  Eklemler (Joint3D): Jolt kısıtları; gövdeler kurulunca bağlanır, gövde
//  yeniden kurulunca yeniden bağlanır, kopma kuvveti aşılınca kalkar.
//
//  Temaslar (katı temas, tetik alanına giriş/çıkış) 2D ile aynı yoldan
//  yayınlanır: Script::onCollision / onCollisionEnd, CollisionStarted /
//  CollisionEnded olayları. Bir nesne çifti için temas başına bir kez.
// ══════════════════════════════════════════════════════════════════════════════

// 3D ışın testinin sonucu. Değmediyse entity boştur (if (hit) ...).
struct RayHit3D {
    entt::entity entity = entt::null;
    glm::vec3    point = { 0.f, 0.f, 0.f };
    glm::vec3    normal = { 0.f, 1.f, 0.f };
    float        distance = 0.f;
    explicit operator bool() const { return entity != entt::null; }
};

class CROWENGINE_API PhysicsWorld3D : public SceneService {
public:
    PhysicsWorld3D();
    ~PhysicsWorld3D() override;
    PhysicsWorld3D(const PhysicsWorld3D&) = delete;
    PhysicsWorld3D& operator=(const PhysicsWorld3D&) = delete;

    // Sahne nesneyi yok etmeden hemen önce: gövdesi dünyada "hayalet" kalmasın.
    void onEntityDestroying(entt::entity e) override { destroyBody(e); }

    void   bindScene(Scene* scene);
    Scene* getScene() const;
    void      setGravity(const glm::vec3& gravity);   // m/sn²
    glm::vec3 gravity() const;

    // Tek başına 3D sahne. 2D de varsa PhysicsWorld::step ikisini ilerletir,
    // bu çağrı ikinci kez adım atmaz.
    void step(float dt);
    // Gövdesi henüz kurulmamış nesnelerin gövdelerini kurar (spawn sonrası
    // aynı karede hız verilebilsin diye script de çağırabilir).
    void createPendingBodies();
    void destroyBody(entt::entity e);
    bool hasBody(entt::entity e) const;
    int  bodyCount() const;          // gövdeler + karakterler
    float lastStepMs() const;        // son karenin adımlarının süresi

    // ── Gövde ──────────────────────────────────────────────────────────
    // Hızlar m/sn; açısal hız derece/sn. Kuvvet N (bu karenin her adımında
    // uygulanır; onFixedUpdate'te verilen o adıma); itme N·sn (anlık).
    glm::vec3 linearVelocity(entt::entity e) const;
    void      setLinearVelocity(entt::entity e, const glm::vec3& velocity);
    glm::vec3 angularVelocity(entt::entity e) const;
    void      setAngularVelocity(entt::entity e, const glm::vec3& degreesPerSecond);
    void      addForce(entt::entity e, const glm::vec3& force);
    void      addTorque(entt::entity e, const glm::vec3& torque);
    void      addImpulse(entt::entity e, const glm::vec3& impulse);
    void      addImpulseAt(entt::entity e, const glm::vec3& impulse, const glm::vec3& worldPoint);
    bool      isSleeping(entt::entity e) const;
    void      wake(entt::entity e);

    // ── Eklem (Joint3D) ────────────────────────────────────────────────
    // Nesnenin eklemi kurulu mu (bağlanacak gövde yoksa ya da koptuysa false).
    bool  hasJoint(entt::entity e) const;
    // Menteşenin açısı (derece) ya da rayın konumu (m), kurulduğu duruştan;
    // öteki eklemlerde ve eklemsiz nesnede 0.
    float jointPosition(entt::entity e) const;

    // ── Karakter ───────────────────────────────────────────────────────
    // CharacterBody3DComponent::velocity ile bir karelik hareket (bkz.
    // Physics3DComponents.h). Bir şeye değdiyse true.
    bool moveAndSlide(entt::entity e, float dt);

    // ── Sorgular ───────────────────────────────────────────────────────
    // İlk değilen çarpıştırıcı. mask: hangi katmanlar (CollisionLayer);
    // ignore: bu nesne ve gövdesi sayılmaz; triggers: tetik alanları da.
    RayHit3D raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                     std::uint16_t mask = 0xFFFF, entt::entity ignore = entt::null,
                     bool triggers = false) const;
    // Kürenin değdiği nesneler (patlama alanı, yakındaki düşmanlar).
    std::vector<entt::entity> overlapSphere(const glm::vec3& center, float radius,
                                            std::uint16_t mask = 0xFFFF, bool triggers = false) const;

    // ── Fizik interpolasyonu (2D ile aynı proje ayarı) ──────────────────
    float interpolationAlpha() const;
    // Kök gövdenin çizimdeki konumu; interpolasyon uygulanmıyorsa false.
    bool  renderPose(entt::entity e, glm::vec3& position) const;
    // Çizimden önce dönüşümlere oranlı pozu yazar, sonra geri alır.
    void  beginRenderInterpolation();
    void  endRenderInterpolation();

    struct Impl;

private:
    friend class PhysicsWorld;
    void beginFrame(int steps);
    void stepFixed(int index, int steps);
    std::unique_ptr<Impl> m;
};

namespace Physics3D {

// Çarpıştırıcıyı nesnenin Mesh'ine uydurur (boyut, yarıçap, boy, merkez;
// nesnenin kendi ölçeği hariç). Mesh yoksa ya da okunamadıysa false.
// Editör bileşen eklenince ve "Mesh'e uydur" ile çağırır.
CROWENGINE_API bool fitToMesh(const entt::registry& reg, entt::entity e, Collider3DComponent& collider);

// Yeni çarpıştırıcıya görünüşe uygun şekil seçip uydurur: küre mesh'e küre,
// kapsüle kapsül, silindire silindir, koni/simit/modele dışbükey kabuk değil
// kutu (hızlı; istenirse sonradan değiştirilir), 3D sprite'a görsel boyunda
// kutu. Ne mesh ne sprite varsa 1 m kutu kalır.
CROWENGINE_API void autoCollider(const entt::registry& reg, entt::entity e, Collider3DComponent& collider);

}  // namespace Physics3D

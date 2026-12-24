// ══════════════════════════════════════════════════════════════════════════════
//  3D fizik (Jolt) — pencere gerektirmez
//
//  Düşen gövde zemine oturur, temas ve tetik olayları nesne başına bir kez
//  gelir, ışın/küre sorguları katman ve hariç tutma kurallarına uyar,
//  kinematik gövde Transform'dan sürülür ve üstündekini taşır, karakter
//  gövdesi yürür/duvarda durur/basamağa çıkar, bileşenler oyun sırasında
//  eklenip kaldırılabilir, ayarlar kaydedilir, 2D dünyayla aynı adımda gider.
// ══════════════════════════════════════════════════════════════════════════════
#include "TestHarness.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Hierarchy.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include "Physics/PhysicsWorld.h"
#include "Physics/PhysicsWorld3D.h"
#include "Renderer3D/MeshLibrary.h"
#include <cmath>
#include <string>

namespace {

constexpr float kDt = 1.f / 60.f;

bool near(float a, float b, float eps) { return std::abs(a - b) <= eps; }

Entity ground(Scene& scene, std::uint16_t category = CollisionLayer::Ground) {
    Entity g = scene.createEntity("Zemin");
    g.getComponent<TransformComponent>().position = { 0.f, -0.5f, 0.f };
    auto& c = g.addComponent<Collider3DComponent>();
    c.size = { 40.f, 1.f, 40.f };
    c.categoryBits = category;
    return g;
}

Entity box(Scene& scene, const char* name, const glm::vec3& at, float size = 1.f) {
    Entity b = scene.createEntity(name);
    b.getComponent<TransformComponent>().position = at;
    b.addComponent<RigidBody3DComponent>();
    b.addComponent<Collider3DComponent>().size = glm::vec3(size);
    return b;
}

void run(PhysicsWorld3D& world, float seconds) {
    for (int i = 0, n = static_cast<int>(seconds / kDt + 0.5f); i < n; ++i) world.step(kDt);
}

glm::vec3 pos(Scene& scene, Entity e) { return Transform3D::worldPosition(scene.getRegistry(), e.getHandle()); }

}  // namespace

int main() {
    TestHarness::Init init("Physics3D");

    TestHarness::section("[1] Düşme, oturma, temas olayları");
    {
        Scene scene("dusme");
        ground(scene);
        Entity b = box(scene, "Kutu", { 0.f, 5.f, 0.f });
        int began = 0, ended = 0;
        entt::entity other = entt::null;
        scene.listenCollisions(b.getHandle(), true, [&](entt::entity o) { ++began; other = o; });
        scene.listenCollisions(b.getHandle(), false, [&](entt::entity) { ++ended; });
        scene.enablePhysics3D();
        PhysicsWorld3D* world = scene.getPhysicsWorld3D();
        CHECK(world && world->bodyCount() == 2, "zemin (gövdesiz çarpıştırıcı) ve kutu gövde alır");
        run(*world, 0.5f);
        CHECK(pos(scene, b).y < 4.f && pos(scene, b).y > 2.f, "kutu yerçekimiyle düşer (yarım saniyede ~1,2 m)");
        run(*world, 2.5f);
        // Jolt gövdeleri 2 cm'ye dek iç içe bırakır (PhysicsSettings::mPenetrationSlop).
        CHECK(near(pos(scene, b).y, 0.49f, 0.015f), "kutu zemine oturur (merkez ~0,5 m)");
        CHECK(glm::length(world->linearVelocity(b.getHandle())) < 0.05f, "oturan kutu durur");
        CHECK(began == 1 && ended == 0, "temas başlangıcı bir kez gelir, bitiş gelmez");
        CHECK(other != entt::null && scene.getRegistry().get<TagComponent>(other).name == "Zemin", "temasın öteki nesnesi zemin");
        run(*world, 3.f);
        CHECK(world->isSleeping(b.getHandle()), "duran gövde uyur");
        world->addImpulse(b.getHandle(), { 0.f, 8.f, 0.f });
        CHECK(near(world->linearVelocity(b.getHandle()).y, 8.f, 1e-3f), "1 kg kutuya 8 N·sn itme: 8 m/sn (kütle korunur)");
        CHECK(!world->isSleeping(b.getHandle()), "itme gövdeyi uyandırır");
        run(*world, 0.2f);
        CHECK(ended == 1 && pos(scene, b).y > 0.6f, "zıplayan kutunun teması biter");
    }

    TestHarness::section("[2] Tetik alanı");
    {
        Scene scene("tetik");
        ground(scene);
        Entity zone = scene.createEntity("Alan");
        zone.getComponent<TransformComponent>().position = { 0.f, 3.f, 0.f };
        auto& zc = zone.addComponent<Collider3DComponent>();
        zc.size = { 4.f, 1.f, 4.f };
        zc.isTrigger = true;
        Entity ball = scene.createEntity("Top");
        ball.getComponent<TransformComponent>().position = { 0.f, 6.f, 0.f };
        ball.addComponent<RigidBody3DComponent>();
        auto& bc = ball.addComponent<Collider3DComponent>();
        bc.shape = Collider3DComponent::Shape::Sphere;
        bc.radius = 0.25f;
        int entered = 0, left = 0;
        scene.listenCollisions(zone.getHandle(), true, [&](entt::entity o) { entered += o == ball.getHandle(); });
        scene.listenCollisions(zone.getHandle(), false, [&](entt::entity o) { left += o == ball.getHandle(); });
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        run(world, 3.f);
        CHECK(entered == 1 && left == 1, "düşen top alana bir kez girer, bir kez çıkar");
        CHECK(near(pos(scene, ball).y, 0.25f, 0.02f), "tetik topu durdurmaz: zemine iner");
        const RayHit3D through = world.raycast({ 1.5f, 10.f, 1.5f }, { 0.f, -1.f, 0.f }, 20.f);
        CHECK(through && through.entity != zone.getHandle() && near(through.point.y, 0.f, 1e-3f),
              "ışın tetiği atlar (zemine değer)");
        const RayHit3D toZone = world.raycast({ 1.5f, 10.f, 1.5f }, { 0.f, -1.f, 0.f }, 20.f, 0xFFFF, entt::null, true);
        CHECK(toZone.entity == zone.getHandle() && near(toZone.distance, 6.5f, 0.01f), "istenirse ışın tetiğe değer");
    }

    TestHarness::section("[3] Işın ve küre sorguları");
    {
        Scene scene("sorgu");
        Entity g = ground(scene);
        Entity b = box(scene, "Kutu", { 0.f, 0.5f, 0.f });
        b.getComponent<RigidBody3DComponent>().type = RigidBody3DComponent::BodyType::Static;
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        RayHit3D hit = world.raycast({ 0.f, 10.f, 0.f }, { 0.f, -2.f, 0.f }, 50.f);
        CHECK(hit && hit.entity == b.getHandle() && near(hit.distance, 9.f, 1e-3f) &&
                  near(hit.point.y, 1.f, 1e-3f) && near(hit.normal.y, 1.f, 1e-3f),
              "ışın kutunun üst yüzüne 9 m'de, yukarı normalle değer");
        hit = world.raycast({ 0.f, 10.f, 0.f }, { 0.f, -1.f, 0.f }, 50.f, 0xFFFF, b.getHandle());
        CHECK(hit.entity == g.getHandle() && near(hit.point.y, 0.f, 1e-3f), "hariç tutulan nesnenin ardındaki zemin");
        hit = world.raycast({ 0.f, 10.f, 0.f }, { 0.f, -1.f, 0.f }, 50.f, CollisionLayer::Ground);
        CHECK(hit.entity == g.getHandle(), "maske yalnız Zemin katmanını görür");
        CHECK(!world.raycast({ 0.f, 10.f, 0.f }, { 0.f, -1.f, 0.f }, 5.f), "menzil dışında değmez");
        hit = world.raycast({ -5.f, 0.5f, 0.f }, { 1.f, 0.f, 0.f }, 50.f);
        CHECK(hit.entity == b.getHandle() && near(hit.normal.x, -1.f, 1e-3f), "yandan atılan ışının normali");
        const auto around = world.overlapSphere({ 0.f, 1.5f, 0.f }, 0.75f);
        CHECK(around.size() == 1 && around[0] == b.getHandle(), "küre yalnız değdiği kutuyu bulur");
        CHECK(world.overlapSphere({ 0.f, 0.f, 0.f }, 1.f).size() == 2, "zemine de değen küre ikisini bulur");
    }

    TestHarness::section("[4] Kinematik gövde Transform'dan sürülür");
    {
        Scene scene("kinematik");
        Entity platform = scene.createEntity("Platform");
        platform.getComponent<TransformComponent>().position = { 0.f, 0.f, 0.f };
        platform.addComponent<RigidBody3DComponent>().type = RigidBody3DComponent::BodyType::Kinematic;
        platform.addComponent<Collider3DComponent>().size = { 6.f, 0.5f, 6.f };
        Entity rider = box(scene, "Yolcu", { 0.f, 0.75f, 0.f }, 0.5f);
        rider.getComponent<Collider3DComponent>().friction = 1.f;
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        run(world, 0.5f);
        auto& t = platform.getComponent<TransformComponent>();
        for (int i = 0; i < 60; ++i) {   // 1 m/sn sağa, oyun kodu gibi Transform'a yazarak
            t.position.x += kDt;
            world.step(kDt);
        }
        CHECK(near(pos(scene, platform).x, 1.f, 1e-4f), "platformun Transform'u oyun kodunda kalır");
        CHECK(pos(scene, rider).x > 0.8f && pos(scene, rider).y > 0.4f, "üstündeki kutu sürtünmeyle taşınır");
        run(world, 0.5f);
        const float settled = pos(scene, rider).x;
        run(world, 1.f);
        CHECK(near(pos(scene, rider).x, settled, 0.01f) && near(world.raycast({ 3.9f, 5.f, 0.f }, { 0.f, -1.f, 0.f }, 10.f).point.y, 0.25f, 1e-3f),
              "platform durunca kaymaz (sürüş hızı sıfırlanır, gövdesi yerinde)");
    }

    TestHarness::section("[5] Karakter gövdesi");
    {
        Scene scene("karakter");
        ground(scene);
        Entity wall = scene.createEntity("Duvar");
        wall.getComponent<TransformComponent>().position = { 4.f, 1.f, 0.f };
        wall.addComponent<Collider3DComponent>().size = { 1.f, 2.f, 10.f };
        Entity step = scene.createEntity("Basamak");
        step.getComponent<TransformComponent>().position = { 0.f, 0.1f, 4.f };
        step.addComponent<Collider3DComponent>().size = { 4.f, 0.2f, 2.f };
        Entity hero = scene.createEntity("Oyuncu");
        hero.getComponent<TransformComponent>().position = { 0.f, 3.f, 0.f };
        auto& cb = hero.addComponent<CharacterBody3DComponent>();
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        CHECK(world.hasBody(hero.getHandle()), "karakter kurulur (çarpıştırıcısız: 2 m kapsül)");
        auto walk = [&](const glm::vec3& v, float seconds) {
            for (int i = 0, n = static_cast<int>(seconds / kDt + 0.5f); i < n; ++i) {
                cb.velocity.x = v.x;
                cb.velocity.z = v.z;
                world.moveAndSlide(hero.getHandle(), kDt);
                world.step(kDt);
            }
        };
        walk({ 0.f, 0.f, 0.f }, 1.5f);
        CHECK(cb.onFloor && near(pos(scene, hero).y, 1.f, 0.05f), "düşen karakter zemine basar (merkez 1 m)");
        walk({ 2.f, 0.f, 0.f }, 1.f);
        CHECK(near(pos(scene, hero).x, 2.f, 0.1f) && cb.onFloor, "saniyede 2 m yürür, zeminde kalır");
        walk({ 3.f, 0.f, 0.f }, 1.f);
        CHECK(near(pos(scene, hero).x, 3.f, 0.08f) && cb.onWall && near(cb.wallNormal.x, -1.f, 0.05f),
              "duvarda durur (yarıçap 0,5 m), duvar normali");
        CHECK(near(cb.velocity.x, 0.f, 0.05f), "duvara giren hız kırpılır");
        CHECK(world.raycast({ 0.f, 1.f, 0.f }, { 1.f, 0.f, 0.f }, 10.f).entity == hero.getHandle(),
              "ışın karaktere değer (iç gövde)");
        hero.getComponent<TransformComponent>().position = { 0.f, 1.f, 1.5f };   // oyun kodu ışınlar
        walk({ 0.f, 0.f, 2.f }, 1.5f);
        CHECK(pos(scene, hero).z > 3.5f && near(pos(scene, hero).y, 1.2f, 0.06f), "ışınlanıp 20 cm basamağa çıkar");
        cb.velocity.y = 5.f;
        walk({ 0.f, 0.f, 0.f }, 0.2f);
        CHECK(!cb.onFloor && pos(scene, hero).y > 1.8f, "zıplar (yukarı hız)");
        walk({ 0.f, 0.f, 0.f }, 1.5f);
        CHECK(cb.onFloor && near(cb.velocity.y, 0.f, 1e-3f), "geri iner, dikey hız sıfırlanır");
    }

    TestHarness::section("[6] Oyun sırasında ekleme, kaldırma, silme");
    {
        Scene scene("degisim");
        ground(scene);
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        Entity late = scene.createEntity("Sonradan");
        late.getComponent<TransformComponent>().position = { 2.f, 3.f, 0.f };
        late.addComponent<Collider3DComponent>();
        world.step(kDt);
        CHECK(world.hasBody(late.getHandle()), "sonradan eklenen çarpıştırıcı statik gövde alır");
        late.addComponent<RigidBody3DComponent>();
        run(world, 2.f);
        CHECK(near(pos(scene, late).y, 0.49f, 0.015f), "gövde eklenince dinamikleşir ve düşer");
        late.getComponent<Collider3DComponent>().size = { 2.f, 2.f, 2.f };
        run(world, 1.f);
        CHECK(near(pos(scene, late).y, 0.99f, 0.015f), "boyut değişince şekil yenilenir (2 m kutu)");
        late.getComponent<TransformComponent>().position = { -3.f, 4.f, 0.f };
        world.step(kDt);
        CHECK(pos(scene, late).x < -2.9f, "dinamik gövde Transform'a yazılınca ışınlanır");
        late.removeComponent<RigidBody3DComponent>();
        world.step(kDt);
        CHECK(world.hasBody(late.getHandle()) && world.bodyCount() == 2, "gövde kaldırılınca statik çarpıştırıcı kalır");
        const float y = pos(scene, late).y;
        run(world, 0.5f);
        CHECK(near(pos(scene, late).y, y, 1e-4f), "statik kalan nesne düşmez");
        scene.destroyEntity(late);
        world.step(kDt);
        CHECK(world.bodyCount() == 1, "silinen nesnenin gövdesi kalmaz");
    }

    TestHarness::section("[7] Bileşik şekil, mesh çarpıştırıcısı, uydurma");
    {
        Scene scene("sekil");
        // Ölçeklenmiş düzlem mesh'i zemin olur (mesh çarpıştırıcısı).
        Entity floor = scene.createEntity("Düzlem");
        floor.getComponent<TransformComponent>().scale = { 20.f, 1.f, 20.f };
        floor.addComponent<MeshRendererComponent>().primitive = PrimitiveShape::Plane;
        floor.addComponent<Collider3DComponent>().shape = Collider3DComponent::Shape::Mesh;
        // Gövde + gövdesiz alt nesnenin çarpıştırıcısı = bileşik şekil (dambıl).
        Entity bar = box(scene, "Gövde", { 0.f, 3.f, 0.f }, 0.5f);
        Entity knob = scene.createEntity("Uç");
        knob.getComponent<TransformComponent>().position = { 1.5f, 0.f, 0.f };
        auto& kc = knob.addComponent<Collider3DComponent>();
        kc.shape = Collider3DComponent::Shape::Sphere;
        kc.radius = 0.5f;
        Hierarchy::setParent(scene.getRegistry(), knob.getHandle(), bar.getHandle(), /*keepWorld=*/false);
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        CHECK(world.bodyCount() == 2 && !world.hasBody(knob.getHandle()), "alt nesnenin çarpıştırıcısı gövdeye eklenir");
        run(world, 3.f);
        CHECK(pos(scene, bar).y > 0.2f && pos(scene, bar).y < 0.6f, "dambıl mesh zemine iner, içinden geçmez");
        CHECK(pos(scene, knob).y > 0.3f, "uç da zeminin üstünde (birlikte hareket)");

        Collider3DComponent fit;
        auto& reg = scene.getRegistry();
        Entity sphere = scene.createEntity("Küre");
        sphere.addComponent<MeshRendererComponent>().primitive = PrimitiveShape::Sphere;
        fit.shape = Collider3DComponent::Shape::Sphere;
        CHECK(Physics3D::fitToMesh(reg, sphere.getHandle(), fit) && near(fit.radius, 0.5f, 1e-3f), "küreye uydurma");
        fit.shape = Collider3DComponent::Shape::Box;
        CHECK(Physics3D::fitToMesh(reg, floor.getHandle(), fit) && near(fit.size.y, 0.1f, 1e-4f) &&
                  near(fit.offset.y, -0.05f, 1e-4f) && near(fit.size.x, 1.f, 1e-3f),
              "düzleme uydurma: ince kutu, üst yüzü düzlemde (ölçek hariç)");
        CHECK(!Physics3D::fitToMesh(reg, bar.getHandle(), fit), "mesh'siz nesneye uydurulamaz");
    }

    TestHarness::section("[8] Kuvvet, hız ve 2D dünyayla aynı adım");
    {
        Scene scene("kuvvet");
        scene.enablePhysics();   // 2D dünya: adım sayısını o belirler
        Entity b = box(scene, "Balon", { 0.f, 5.f, 0.f });
        b.getComponent<RigidBody3DComponent>().mass = 2.f;
        b.getComponent<RigidBody3DComponent>().linearDamping = 0.f;
        scene.enablePhysics3D();
        PhysicsWorld* world2D = scene.getPhysicsWorld();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        for (int i = 0; i < 60; ++i) {
            world.addForce(b.getHandle(), { 0.f, 2.f * 9.81f, 0.f });   // yerçekimini dengeler
            world2D->step(kDt);
            world.step(kDt);
        }
        CHECK(near(pos(scene, b).y, 5.f, 0.01f), "yerçekimine eşit kuvvetle süzülür");
        world.setLinearVelocity(b.getHandle(), { 3.f, 0.f, 0.f });
        b.getComponent<RigidBody3DComponent>().gravityScale = 0.f;
        for (int i = 0; i < 60; ++i) {
            world2D->step(kDt);
            world.step(kDt);
        }
        CHECK(near(pos(scene, b).x, 3.f, 0.06f) && near(world.linearVelocity(b.getHandle()).x, 3.f, 1e-3f),
              "ayar değişse de hız korunur (yerçekimsiz 1 sn'de 3 m)");
        world.setAngularVelocity(b.getHandle(), { 0.f, 90.f, 0.f });
        CHECK(near(world.angularVelocity(b.getHandle()).y, 90.f, 0.01f), "açısal hız derece/sn");
        glm::vec3 drawn;
        CHECK(world.renderPose(b.getHandle(), drawn) == PhysicsWorld::interpolationEnabled(),
              "kök gövdenin çizim pozu interpolasyon ayarına uyar");
        scene.settings().gravity3D = { 0.f, -1.62f, 0.f };   // oyun sırasında script değiştirir
        world2D->step(kDt);
        world.step(kDt);
        CHECK(world.gravity() == glm::vec3(0.f, -1.62f, 0.f), "sahne ayarındaki 3D yerçekimi değişikliği uygulanır");
    }

    {
        // İkinci sabit adımın komutu ilk adımın hareketini etkileyemez.
        static int ticks;
        static entt::entity target;
        static float beforeSecond;
        PhysicsWorld::setSubstepHook([](Scene& s, float) {
            auto& w = *s.getPhysicsWorld3D();
            if (++ticks == 1) w.addForce(target, { 0.f, 60.f, 0.f });
            if (ticks == 2) {
                beforeSecond = w.linearVelocity(target).y;
                w.addImpulse(target, { 6.f, 0.f, 0.f });
            }
        });
        for (int frames : {1, 2, 4}) {
            Scene scene("ortak-adim");
            scene.enablePhysics();
            Entity body = box(scene, "Kutu", glm::vec3(0.f));
            body.getComponent<RigidBody3DComponent>().linearDamping = 0.f;
            scene.enablePhysics3D(glm::vec3(0.f));
            ticks = 0;
            beforeSecond = 0.f;
            target = body.getHandle();
            for (int i = 0; i < frames; ++i) scene.getPhysicsWorld()->step(2.f * kDt / frames);
            CHECK(ticks == 2 && near(beforeSecond, 1.f, 1e-4f) && near(pos(scene, body).x, 0.1f, 1e-4f) &&
                      near(pos(scene, body).y, 2.f * kDt, 1e-4f),
                  "30, 60 ve 120 FPS'de itme ve kuvvet kendi adımlarında, kanca adım başına bir kez");
        }
        PhysicsWorld::setSubstepHook(nullptr);
    }
    for (bool reverse : {false, true}) {
        Scene scene("govde-sirasi");
        Entity a = box(scene, "A", glm::vec3(0.f));
        Entity b = box(scene, "B", glm::vec3(0.f));
        Entity parent = reverse ? b : a, child = reverse ? a : b;
        Entity group = scene.createEntity("Grup");
        parent.getComponent<RigidBody3DComponent>().linearDamping = 0.f;
        child.getComponent<TransformComponent>().position.y = 3.f;
        Hierarchy::setParent(scene.getRegistry(), group.getHandle(), parent.getHandle(), false);
        Hierarchy::setParent(scene.getRegistry(), child.getHandle(), group.getHandle(), false);
        scene.enablePhysics3D(glm::vec3(0.f));
        auto& world = *scene.getPhysicsWorld3D();
        world.setLinearVelocity(parent.getHandle(), { 3.f, 0.f, 0.f });
        run(world, 1.f);
        CHECK(near(pos(scene, parent).x, 3.f, 1e-3f) && near(pos(scene, child).x, 0.f, 1e-3f),
              "dinamik ebeveyn hareketi durağan çocuğa ikinci kez yansımaz, oluşturma sırası önemsizdir");
    }
    TestHarness::section("[9] Kaydet / aç");
    {
        Scene scene("kayit");
        scene.settings().gravity3D = { 0.f, -3.7f, 0.f };
        Entity e = scene.createEntity("Fıçı");
        auto& rb = e.addComponent<RigidBody3DComponent>();
        rb.type = RigidBody3DComponent::BodyType::Kinematic;
        rb.mass = 40.f;
        rb.lockRotationX = rb.lockRotationZ = true;
        rb.continuous = true;
        auto& c = e.addComponent<Collider3DComponent>();
        c.shape = Collider3DComponent::Shape::Cylinder;
        c.radius = 0.4f;
        c.height = 1.2f;
        c.offset = { 0.f, 0.6f, 0.f };
        c.isTrigger = true;
        c.categoryBits = CollisionLayer::Pickup;
        c.maskBits = CollisionLayer::Player;
        Entity p = scene.createEntity("Oyuncu");
        auto& cb = p.addComponent<CharacterBody3DComponent>();
        cb.stepHeight = 0.45f;
        cb.floorMaxAngle = 30.f;
        std::string text;
        CHECK(SceneSerializer::serializeToString(scene, text), "yazılır");
        Scene back("geri");
        CHECK(SceneSerializer::deserializeFromString(back, text), "okunur");
        CHECK(back.settings().gravity3D == glm::vec3(0.f, -3.7f, 0.f), "3D yerçekimi korunur");
        bool rbOk = false, cOk = false, cbOk = false;
        back.getRegistry().view<RigidBody3DComponent>().each([&](const RigidBody3DComponent& r) {
            rbOk = r.type == RigidBody3DComponent::BodyType::Kinematic && r.mass == 40.f && r.lockRotationX &&
                   !r.lockRotationY && r.lockRotationZ && r.continuous;
        });
        back.getRegistry().view<Collider3DComponent>().each([&](const Collider3DComponent& k) {
            cOk = k.shape == Collider3DComponent::Shape::Cylinder && k.radius == 0.4f && k.height == 1.2f &&
                  k.offset == glm::vec3(0.f, 0.6f, 0.f) && k.isTrigger && k.categoryBits == CollisionLayer::Pickup &&
                  k.maskBits == CollisionLayer::Player;
        });
        back.getRegistry().view<CharacterBody3DComponent>().each([&](const CharacterBody3DComponent& k) {
            cbOk = k.stepHeight == 0.45f && k.floorMaxAngle == 30.f;
        });
        CHECK(rbOk && cOk && cbOk, "gövde, çarpıştırıcı ve karakter ayarları korunur");
        std::string defaults;
        Scene plain("duz");
        plain.createEntity("Boş");
        SceneSerializer::serializeToString(plain, defaults);
        CHECK(defaults.find("gravity3D") == std::string::npos, "varsayılan 3D yerçekimi yazılmaz (eski dosyalar değişmez)");
    }

    TestHarness::section("[10] Karakter: tetik alanı, itme, temas olayları");
    {
        Scene scene("karakter-tetik");
        ground(scene);
        Entity coin = scene.createEntity("Kristal");
        coin.getComponent<TransformComponent>().position = { 3.f, 1.f, 0.f };
        auto& cc = coin.addComponent<Collider3DComponent>();
        cc.shape = Collider3DComponent::Shape::Sphere;
        cc.radius = 0.4f;
        cc.isTrigger = true;
        Entity crate = box(scene, "Sandık", { 0.f, 0.f, 3.f }, 0.8f);
        crate.getComponent<RigidBody3DComponent>().mass = 5.f;
        Entity hero = scene.createEntity("Oyuncu");
        hero.getComponent<TransformComponent>().position = { 0.f, 1.f, 0.f };
        auto& cb = hero.addComponent<CharacterBody3DComponent>();
        int coinIn = 0, coinOut = 0, heroHits = 0;
        entt::entity coinOther = entt::null;
        scene.listenCollisions(coin.getHandle(), true, [&](entt::entity o) { ++coinIn; coinOther = o; });
        scene.listenCollisions(coin.getHandle(), false, [&](entt::entity) { ++coinOut; });
        scene.listenCollisions(hero.getHandle(), true, [&](entt::entity o) { heroHits += o == crate.getHandle(); });
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        auto walk = [&](const glm::vec3& v, float seconds) {
            for (int i = 0, n = static_cast<int>(seconds / kDt + 0.5f); i < n; ++i) {
                cb.velocity.x = v.x;
                cb.velocity.z = v.z;
                world.moveAndSlide(hero.getHandle(), kDt);
                world.step(kDt);
            }
        };
        walk({ 0.f, 0.f, 0.f }, 0.5f);
        walk({ 3.f, 0.f, 0.f }, 1.f);    // kristalin içinden geçer
        CHECK(coinIn == 1 && coinOther == hero.getHandle(), "karakter tetik alanına girer (bir kez, öteki nesne karakter)");
        CHECK(pos(scene, hero).x > 2.8f, "tetik karakteri durdurmaz");
        walk({ 3.f, 0.f, 0.f }, 1.f);
        CHECK(coinOut == 1, "karakter tetik alanından çıkar");
        hero.getComponent<TransformComponent>().position = { 0.f, 1.f, 0.f };
        walk({ 0.f, 0.f, 2.f }, 2.f);    // sandığa doğru yürür ve iter
        CHECK(heroHits >= 1, "karakterin sandığa çarpması olay üretir");
        CHECK(pos(scene, crate).z > 3.3f, "karakter dinamik sandığı iter");

        // Script'ler karakteri yürüdüğü yöne döndürür (Transform'un açısı her
        // kare değişir): bu yürüyüşü, zemin durumunu ve hızı bozmamalı.
        hero.getComponent<TransformComponent>().position = { -6.f, 1.f, -6.f };
        auto& rot = hero.getComponent<TransformComponent>().rotation;
        const float x0 = -6.f;
        bool alwaysOnFloor = true;
        walk({ 0.f, 0.f, 0.f }, 0.3f);
        for (int i = 0; i < 60; ++i) {
            rot.y += 7.f;
            cb.velocity.x = 2.f;
            cb.velocity.z = 0.f;
            world.moveAndSlide(hero.getHandle(), kDt);
            world.step(kDt);
            alwaysOnFloor = alwaysOnFloor && cb.onFloor;
        }
        CHECK(alwaysOnFloor && near(pos(scene, hero).x - x0, 2.f, 0.1f) && near(pos(scene, hero).y, 1.f, 0.05f),
              "her kare döndürülen karakter zeminde kalır ve hızınca yürür");
        CHECK(near(rot.y, 420.f, 1e-3f), "karakterin açısı oyun kodunda kalır");

        // Asansör: kinematik platform yükselirken üstündeki karakteri taşır.
        Entity lift = scene.createEntity("Asansör");
        lift.getComponent<TransformComponent>().position = { 8.f, 0.1f, 8.f };
        lift.getComponent<TransformComponent>().scale = { 3.f, 0.3f, 3.f };
        lift.addComponent<RigidBody3DComponent>().type = RigidBody3DComponent::BodyType::Kinematic;
        lift.addComponent<Collider3DComponent>();
        hero.getComponent<TransformComponent>().position = { 8.f, 1.3f, 8.f };
        walk({ 0.f, 0.f, 0.f }, 0.5f);
        const float standY = pos(scene, hero).y;
        bool rodeOnFloor = true;
        for (int i = 0; i < 120; ++i) {   // 2 sn'de 2 m yükselir
            lift.getComponent<TransformComponent>().position.y += 1.f / 60.f;
            cb.velocity.x = cb.velocity.z = 0.f;
            world.moveAndSlide(hero.getHandle(), kDt);
            world.step(kDt);
            rodeOnFloor = rodeOnFloor && cb.onFloor;
        }
        walk({ 0.f, 0.f, 0.f }, 0.2f);
        CHECK(near(standY, 1.25f, 0.05f) && near(pos(scene, hero).y - standY, 2.f, 0.1f),
              "asansör üstündeki karakteri taşır (2 m)");
        CHECK(rodeOnFloor, "yükselirken karakter zeminde sayılır");
    }

    TestHarness::section("[11] Eklemler (Joint3D)");
    {
        // Yerçekimsiz dünyada menteşeli kapı: menteşe çizgisi yerinde kalır.
        Scene scene("eklem");
        auto& reg = scene.getRegistry();
        Entity door = scene.createEntity("Kapı");
        door.getComponent<TransformComponent>().position = { 0.f, 2.f, 0.f };
        door.addComponent<RigidBody3DComponent>();
        door.addComponent<Collider3DComponent>().size = { 1.f, 2.f, 0.1f };
        auto& hinge = door.addComponent<Joint3DComponent>();
        hinge.anchor = { -0.5f, 0.f, 0.f };   // sol kenar
        scene.enablePhysics3D({ 0.f, 0.f, 0.f });
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        world.step(kDt);
        CHECK(world.hasJoint(door.getHandle()), "menteşe dünyaya kurulur");
        world.addImpulseAt(door.getHandle(), { 0.f, 0.f, -0.5f }, { 0.5f, 2.f, 0.f });
        run(world, 0.5f);
        const glm::mat4 w = Transform3D::world(reg, door.getHandle());
        const glm::vec3 hingePoint = glm::vec3(w * glm::vec4(-0.5f, 0.f, 0.f, 1.f));
        CHECK(glm::length(hingePoint - glm::vec3(-0.5f, 2.f, 0.f)) < 0.01f, "kapı menteşe çizgisi çevresinde döner");
        const float angle = world.jointPosition(door.getHandle());
        std::printf("      kapının açısı %.1f°\n", angle);
        CHECK(angle > 10.f && near(pos(scene, door).y, 2.f, 0.01f), "itilen kapı açılır, yüksekliği değişmez");

        // Sınır ve motor: motor 90°/sn döndürür, sınırda durur; ters yönde öbür sınır.
        hinge.useLimits = true;
        hinge.lower = -30.f;
        hinge.upper = 45.f;
        hinge.motor = true;
        hinge.motorSpeed = 90.f;
        run(world, 2.f);
        std::printf("      motorlu menteşe %.1f°\n", world.jointPosition(door.getHandle()));
        CHECK(near(world.jointPosition(door.getHandle()), 45.f, 2.f), "motor üst sınırda durur");
        hinge.motorSpeed = -90.f;   // motor ayarı yerinde güncellenir
        run(world, 2.f);
        CHECK(near(world.jointPosition(door.getHandle()), -30.f, 2.f), "ters motor alt sınırda durur");

        // Eksen değişince eklem yeniden kurulur (yeni duruş sıfırdır).
        hinge.axis = { 1.f, 0.f, 0.f };
        hinge.useLimits = hinge.motor = false;
        world.step(kDt);
        CHECK(world.hasJoint(door.getHandle()) && std::abs(world.jointPosition(door.getHandle())) < 1.f,
              "eksen değişince eklem yeni duruştan yeniden kurulur");
    }
    {
        // Koni sınırı zor durumlarda: uzun kollu küçük gövde çok hızlı, iki dinamik
        // gövde (yerçekimsiz, momentum korunur), sınıra yaslanıp duran gövde,
        // merkezinden bağlı dönen gövde ve üç halkalı zincir.
        auto angleOf = [](const glm::vec3& a, const glm::vec3& b) {
            return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.f, 1.f)));
        };
        auto cone = [](Entity e, const glm::vec3& anchor, const glm::vec3& axis, float limit) -> Joint3DComponent& {
            auto& j = e.addComponent<Joint3DComponent>();
            j.type = JointType3D::Ball;
            j.anchor = anchor;
            j.axis = axis;
            j.useLimits = true;
            j.upper = limit;
            return j;
        };
        Scene scene("koni");
        auto& reg = scene.getRegistry();
        Entity fast = box(scene, "Hızlı", { 0.f, 0.f, 0.f }, 0.2f);
        cone(fast, { 0.f, 2.f, 0.f }, { 0.f, -1.f, 0.f }, 30.f);
        Entity heavy = box(scene, "Ağır", { 4.f, 2.f, 0.f }, 0.4f);
        Entity light = box(scene, "Hafif", { 4.f, 1.f, 0.f }, 0.2f);
        heavy.getComponent<RigidBody3DComponent>().mass = 3.f;
        for (Entity e : { heavy, light }) {
            auto& rb = e.getComponent<RigidBody3DComponent>();
            rb.gravityScale = 0.f;
            rb.linearDamping = rb.angularDamping = 0.f;
        }
        cone(light, { 0.f, 1.f, 0.f }, { 0.f, -1.f, 0.f }, 25.f).connectedTo = "Ağır";
        Entity lean = box(scene, "Yaslanan", { 8.f, 0.f, 0.f }, 0.3f);
        cone(lean, { -1.5f, 0.f, 0.f }, { 1.f, 0.f, 0.f }, 20.f);   // yatay: yerçekimi kenara yaslar
        Entity spin = box(scene, "Fırıldak", { 12.f, 0.f, 0.f }, 0.5f);
        spin.getComponent<RigidBody3DComponent>().gravityScale = 0.f;
        cone(spin, { 0.f, 0.f, 0.f }, { 0.f, 1.f, 0.f }, 15.f);
        std::vector<Entity> links;
        for (int k = 0; k < 3; ++k) {
            const std::string name = "Halka" + std::to_string(k);
            Entity l = box(scene, name.c_str(), { 16.f, -0.6f * (k + 1), 0.f }, 0.1f);
            l.getComponent<Collider3DComponent>().size = { 0.1f, 0.5f, 0.1f };
            auto& j = cone(l, { 0.f, 0.3f, 0.f }, { 0.f, -1.f, 0.f }, 20.f);
            if (k > 0) j.connectedTo = "Halka" + std::to_string(k - 1);
            links.push_back(l);
        }
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        world.step(kDt);
        world.setLinearVelocity(fast.getHandle(), { 20.f, 0.f, 6.f });
        world.setLinearVelocity(light.getHandle(), { 12.f, 0.f, 4.f });
        world.setAngularVelocity(spin.getHandle(), { 900.f, 0.f, 300.f });
        world.setLinearVelocity(links[2].getHandle(), { 15.f, 0.f, 0.f });
        auto momentum = [&] { return 3.f * world.linearVelocity(heavy.getHandle()) + world.linearVelocity(light.getHandle()); };
        const glm::vec3 p0 = momentum();
        float fastMax = 0.f, fastStretch = 0.f, pairMax = 0.f, momentumErr = 0.f, spinMax = 0.f, chainMax = 0.f;
        float leanLo = 180.f, leanHi = 0.f;
        for (int i = 0; i < 300; ++i) {
            world.step(kDt);
            const glm::vec3 arm = pos(scene, fast) - glm::vec3(0.f, 2.f, 0.f);
            fastMax = std::max(fastMax, angleOf(glm::vec3(0.f, -1.f, 0.f), arm));
            fastStretch = std::max(fastStretch, std::abs(glm::length(arm) - 2.f));
            const glm::vec3 heavyDown = Transform3D::worldRotation(reg, heavy.getHandle()) * glm::vec3(0.f, -1.f, 0.f);
            pairMax = std::max(pairMax, angleOf(heavyDown, pos(scene, light) - pos(scene, heavy)));
            momentumErr = std::max(momentumErr, glm::length(momentum() - p0));
            if (i >= 240) {
                const float a = angleOf(glm::vec3(1.f, 0.f, 0.f), pos(scene, lean) - glm::vec3(6.5f, 0.f, 0.f));
                leanLo = std::min(leanLo, a);
                leanHi = std::max(leanHi, a);
            }
            spinMax = std::max(spinMax, angleOf(glm::vec3(0.f, 1.f, 0.f), Transform3D::worldRotation(reg, spin.getHandle()) * glm::vec3(0.f, 1.f, 0.f)));
            for (int k = 0; k < 3; ++k) {
                const glm::vec3 up = k == 0 ? glm::vec3(0.f, -1.f, 0.f)
                                            : Transform3D::worldRotation(reg, links[k - 1].getHandle()) * glm::vec3(0.f, -1.f, 0.f);
                chainMax = std::max(chainMax, angleOf(up, Transform3D::worldRotation(reg, links[k].getHandle()) * glm::vec3(0.f, -1.f, 0.f)));
            }
        }
        std::printf("      koni: hızlı %.2f° (boy %.3f m), iki gövde %.2f° (momentum %.4f), yaslanan %.3f-%.3f°, "
                    "fırıldak %.2f°, zincir %.1f°\n", fastMax, fastStretch, pairMax, momentumErr, leanLo, leanHi, spinMax, chainMax);
        CHECK(fastMax < 30.3f && fastStretch < 0.02f, "koni: 20 m/sn'lik küçük gövde 30°'yi aşmaz, kol uzamaz");
        CHECK(pairMax < 25.3f && momentumErr < 1e-3f, "koni: iki dinamik gövdede sınır tutar, momentum korunur");
        CHECK(leanLo > 19.9f && leanHi < 20.1f && world.isSleeping(lean.getHandle()), "koni: sınıra yaslanan gövde titremez, uyur");
        CHECK(spinMax < 15.5f, "koni: merkezinden bağlı hızlı dönen gövde sınırda kalır");
        CHECK(chainMax < 26.f, "koni: kırbaçlanan zincir sınırdan az taşar (sırayla çözülen eklemler)");
    }
    {
        // Yerçekimli sahneler: sarkaç (bilye + koni), ray, ip, yay.
        Scene scene("sarkac");
        auto& reg = scene.getRegistry();
        Entity bob = box(scene, "Top", { 0.f, 0.f, 0.f }, 0.5f);
        auto& ball = bob.addComponent<Joint3DComponent>();
        ball.type = JointType3D::Ball;
        ball.anchor = { 0.f, 2.f, 0.f };   // 2 m yukarıdan sarkar
        ball.axis = { 0.f, -1.f, 0.f };
        ball.useLimits = true;
        ball.upper = 30.f;
        Entity lift = box(scene, "Asansör", { 3.f, 0.f, 0.f });
        auto& rail = lift.addComponent<Joint3DComponent>();
        rail.type = JointType3D::Slider;
        rail.useLimits = true;
        rail.lower = 0.f;
        rail.upper = 2.f;
        rail.motor = true;
        rail.motorSpeed = 1.f;
        rail.maxMotorForce = 1000.f;
        Entity lamp = box(scene, "Lamba", { 6.f, 0.f, 0.f }, 0.2f);
        auto& rope = lamp.addComponent<Joint3DComponent>();
        rope.type = JointType3D::Rope;
        rope.connectedAnchor = { 0.f, 1.f, 0.f };   // tavan noktası (6, 1, 0)
        rope.length = 2.f;
        Entity weight = box(scene, "Ağırlık", { 9.f, 0.f, 0.f }, 0.2f);
        auto& spring = weight.addComponent<Joint3DComponent>();
        spring.type = JointType3D::Spring;
        spring.connectedAnchor = { 0.f, 2.f, 0.f };   // boy 0: başlangıçtaki 2 m
        spring.stiffness = 2.f;
        spring.damping = 1.f;
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        world.step(kDt);
        world.setLinearVelocity(bob.getHandle(), { 3.f, 0.f, 0.f });   // serbestken ~38°e çıkar
        float widest = 0.f, radius = 0.f;
        for (int i = 0; i < 180; ++i) {
            world.step(kDt);
            const glm::vec3 arm = pos(scene, bob) - glm::vec3(0.f, 2.f, 0.f);
            radius = std::max(radius, std::abs(glm::length(arm) - 2.f));
            widest = std::max(widest, glm::degrees(std::acos(std::clamp(-arm.y / glm::length(arm), -1.f, 1.f))));
        }
        std::printf("      sarkaç: en geniş açı %.1f°, boy sapması %.3f m\n", widest, radius);
        CHECK(radius < 0.01f, "bilye: sarkaç boyu değişmez");
        CHECK(widest > 29.f && widest < 30.3f, "koni sınırı salınımı 30°'de keser");

        const glm::vec3 lp = pos(scene, lift);
        std::printf("      ray: asansör y %.2f, ray konumu %.2f\n", lp.y, world.jointPosition(lift.getHandle()));
        CHECK(near(lp.y, 2.f, 0.05f) && near(lp.x, 3.f, 0.01f) && near(lp.z, 0.f, 0.01f),
              "ray motoru yerçekimine karşı üst sınıra kaldırır, yana kaymaz");
        CHECK(near(world.jointPosition(lift.getHandle()), 2.f, 0.05f), "ray konumu okunur");
        CHECK(glm::length(Transform3D::forward(reg, lift.getHandle()) - glm::vec3(0.f, 0.f, -1.f)) < 0.01f,
              "ray dönmeye izin vermez");

        const float ropeLength = glm::distance(pos(scene, lamp), glm::vec3(6.f, 1.f, 0.f));
        std::printf("      ip: lamba y %.2f, uzaklık %.3f\n", pos(scene, lamp).y, ropeLength);
        CHECK(ropeLength < 2.03f && near(pos(scene, lamp).y, -1.f, 0.05f), "ip gevşekken düşer, boyunda tutar");

        run(world, 4.f);
        const float stretch = glm::distance(pos(scene, weight), glm::vec3(9.f, 2.f, 0.f)) - 2.f;
        const float expected = 9.81f / std::pow(2.f * 3.14159265f * 2.f, 2.f);
        std::printf("      yay: uzama %.3f m (beklenen ~%.3f)\n", stretch, expected);
        CHECK(stretch > expected * 0.5f && stretch < expected * 1.6f, "yay ağırlıkla biraz uzar (2 Hz)");
    }
    {
        // Kaynak: iki kutu birlikte düşer; kopma kuvveti; bağlı nesne silinince eklem kalkar.
        Scene scene("kaynak");
        ground(scene);
        Entity a = box(scene, "A", { 0.f, 4.f, 0.f });
        Entity b = box(scene, "B", { 1.f, 4.f, 0.f });
        auto& weld = b.addComponent<Joint3DComponent>();
        weld.type = JointType3D::Fixed;
        weld.connectedTo = "A";
        Entity weak = box(scene, "Zayıf", { -4.f, 3.f, 0.f });
        auto& fragile = weak.addComponent<Joint3DComponent>();
        fragile.type = JointType3D::Fixed;
        fragile.breakForce = 5.f;   // 1 kg'ın ağırlığı ~9,8 N
        Entity strong = box(scene, "Sağlam", { -7.f, 3.f, 0.f });
        auto& sturdy = strong.addComponent<Joint3DComponent>();
        sturdy.type = JointType3D::Fixed;
        sturdy.breakForce = 50.f;
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        world.setAngularVelocity(a.getHandle(), { 0.f, 0.f, 90.f });   // düşerken döner
        run(world, 3.f);
        const glm::mat4 wa = Transform3D::world(scene.getRegistry(), a.getHandle());
        const glm::vec3 expectedB = glm::vec3(wa * glm::vec4(1.f, 0.f, 0.f, 1.f));
        CHECK(glm::length(pos(scene, b) - expectedB) < 0.02f, "kaynaklı kutu öbürüyle birlikte döner ve düşer");
        CHECK(weak.getComponent<Joint3DComponent>().broken && !world.hasJoint(weak.getHandle()) && pos(scene, weak).y < 1.f,
              "kopma kuvvetini aşan kaynak kopar, kutu düşer");
        CHECK(!strong.getComponent<Joint3DComponent>().broken && world.hasJoint(strong.getHandle()) &&
                  near(pos(scene, strong).y, 3.f, 0.01f),
              "dayanan kaynak tutar");
        CHECK(world.hasJoint(b.getHandle()), "kaynak kurulu");
        scene.destroyEntity(a);
        world.step(kDt);
        CHECK(!world.hasJoint(b.getHandle()), "bağlı nesne silinince eklem kalkar");
        Entity again = box(scene, "A", { 1.f, 6.f, 0.f });
        run(world, 0.2f);
        CHECK(!world.hasJoint(b.getHandle()), "aynı adlı yeni nesneye kendiliğinden bağlanmaz");
        (void)again;
    }
    {
        // Bağlı gövdeler birbirine çarpmaz (varsayılan): ipli kutu zeminin içinden geçer.
        Scene scene("carpisma");
        ground(scene);
        Entity through = box(scene, "Geçen", { 0.f, 0.5f, 0.f });
        auto& r1 = through.addComponent<Joint3DComponent>();
        r1.type = JointType3D::Rope;
        r1.connectedTo = "Zemin";
        r1.length = 3.f;   // zeminin merkezinden (0, -0.5, 0) 3 m
        Entity stays = box(scene, "Duran", { 5.f, 0.5f, 0.f });
        auto& r2 = stays.addComponent<Joint3DComponent>();
        r2.type = JointType3D::Rope;
        r2.connectedTo = "Zemin";
        r2.length = 3.f;
        r2.collideConnected = true;
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        run(world, 2.f);
        std::printf("      çarpışmasız y %.2f, çarpışmalı y %.2f\n", pos(scene, through).y, pos(scene, stays).y);
        CHECK(world.hasJoint(through.getHandle()) && near(pos(scene, through).y, -3.5f, 0.1f),
              "bağlı gövdeye çarpmayan kutu zeminden geçip ipte asılı kalır");
        CHECK(near(pos(scene, stays).y, 0.49f, 0.03f), "\"birbirine çarpsın\" açıkken zeminde durur");

        // Kaydet / aç: alanlar korunur, durum kaydedilmez.
        r2.type = JointType3D::Slider;
        r2.anchor = { 0.1f, 0.2f, 0.3f };
        r2.axis = { 1.f, 0.f, 0.f };
        r2.breakForce = 120.f;
        r2.broken = true;
        std::string json;
        CHECK(SceneSerializer::serializeToString(scene, json), "eklemli sahne kaydedilir");
        Scene back("geri");
        CHECK(SceneSerializer::deserializeFromString(back, json), "eklemli sahne açılır");
        bool same = false;
        back.getRegistry().view<TagComponent, Joint3DComponent>().each(
            [&](const TagComponent& tag, const Joint3DComponent& j) {
                if (tag.name != "Duran") return;
                same = j.type == JointType3D::Slider && j.connectedTo == "Zemin" && j.collideConnected &&
                       glm::length(j.anchor - glm::vec3(0.1f, 0.2f, 0.3f)) < 1e-6f && j.axis == glm::vec3(1.f, 0.f, 0.f) &&
                       j.breakForce == 120.f && !j.broken && near(j.length, 3.f, 1e-6f);
            });
        CHECK(same, "eklem alanları kaydedilip açılır (kopma durumu değil)");
    }

    TestHarness::section("[12] Yeniden kurulan gövde, biten temas, aynalı ölçek");
    {
        // Çok parçalı gövde: dönerek düşer, zemine bir kez değer ve uyur.
        Scene scene("bilesik");
        ground(scene);
        Entity bar = box(scene, "Gövde", { 0.f, 3.f, 0.f }, 0.5f);
        bar.getComponent<TransformComponent>().rotation = { 13.f, 37.f, 21.f };
        Entity knob = scene.createEntity("Uç");
        knob.getComponent<TransformComponent>().position = { 0.7f, 0.1f, 0.f };
        knob.getComponent<TransformComponent>().rotation = { 0.f, 30.f, 10.f };
        knob.addComponent<Collider3DComponent>().size = glm::vec3(0.4f);
        Hierarchy::setParent(scene.getRegistry(), knob.getHandle(), bar.getHandle(), /*keepWorld=*/false);
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        world.setAngularVelocity(bar.getHandle(), { 40.f, 70.f, 20.f });
        run(world, 6.f);
        CHECK(world.isSleeping(bar.getHandle()), "çok parçalı gövde durulunca uyur (her karede yeniden kurulmaz)");
    }
    {
        // Ayarı değişen gövdenin teması sürer; kapanan gövdeninki biter.
        Scene scene("temas-bitis");
        ground(scene);
        Entity plate = scene.createEntity("Basınç plakası");
        plate.getComponent<TransformComponent>().position = { 0.f, 0.5f, 0.f };
        auto& pc = plate.addComponent<Collider3DComponent>();
        pc.size = { 2.f, 1.f, 2.f };
        pc.isTrigger = true;
        Entity crate = box(scene, "Sandık", { 0.f, 0.5f, 0.f });
        int groundIn = 0, groundOut = 0, plateIn = 0, plateOut = 0;
        scene.listenCollisions(crate.getHandle(), true, [&](entt::entity o) { groundIn += o != plate.getHandle(); });
        scene.listenCollisions(crate.getHandle(), false, [&](entt::entity o) { groundOut += o != plate.getHandle(); });
        scene.listenCollisions(plate.getHandle(), true, [&](entt::entity) { ++plateIn; });
        scene.listenCollisions(plate.getHandle(), false, [&](entt::entity) { ++plateOut; });
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        run(world, 0.5f);
        CHECK(groundIn == 1 && plateIn == 1 && groundOut == 0 && plateOut == 0, "sandık zemine ve plakaya değer");
        crate.getComponent<RigidBody3DComponent>().mass = 4.f;          // dinamik gövde yeniden kurulur
        run(world, 0.2f);
        pc.friction = 0.9f;                                              // tetik gövdesi yeniden kurulur
        run(world, 0.2f);
        CHECK(groundIn == 1 && plateIn == 1 && groundOut == 0 && plateOut == 0,
              "gövdenin ayarı değişince süren temas bitip yeniden başlamaz");
        scene.getRegistry().emplace<DisabledTag>(crate.getHandle());
        run(world, 0.1f);
        CHECK(groundOut == 1 && plateOut == 1, "kapatılan nesnenin temasları biter (zemin ve tetik)");
        crate.removeComponent<DisabledTag>();
        run(world, 0.2f);
        CHECK(groundIn == 2 && plateIn == 2, "yeniden açılınca temas yeniden başlar");
        crate.getComponent<TransformComponent>().position = { 8.f, 0.5f, 0.f };
        run(world, 0.2f);
        CHECK(plateOut == 2, "ışınlanan sandık plakadan çıkar (sayaç şaşmaz)");
    }
    {
        // Karakter tetik alanındayken ayarı değişir, sonra alan kapanır.
        Scene scene("karakter-bitis");
        ground(scene);
        Entity zone = scene.createEntity("Alan");
        zone.getComponent<TransformComponent>().position = { 0.f, 1.f, 0.f };
        auto& zc = zone.addComponent<Collider3DComponent>();
        zc.size = { 3.f, 2.f, 3.f };
        zc.isTrigger = true;
        Entity hero = scene.createEntity("Oyuncu");
        hero.getComponent<TransformComponent>().position = { 0.f, 1.f, 0.f };
        auto& cb = hero.addComponent<CharacterBody3DComponent>();
        int in = 0, out = 0;
        scene.listenCollisions(zone.getHandle(), true, [&](entt::entity) { ++in; });
        scene.listenCollisions(zone.getHandle(), false, [&](entt::entity) { ++out; });
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        auto walk = [&](float x, int frames) {
            for (int i = 0; i < frames; ++i) {
                cb.velocity.x = x;
                world.moveAndSlide(hero.getHandle(), kDt);
                world.step(kDt);
            }
        };
        walk(0.f, 20);
        CHECK(in == 1 && out == 0, "karakter alana girer");
        cb.pushForce = 2.f;   // karakter yeniden kurulur
        walk(0.f, 20);
        CHECK(in == 1 && out == 0, "karakterin ayarı değişince alandan çıkıp girmiş sayılmaz");
        walk(4.f, 60);
        CHECK(in == 1 && out == 1, "yürüyüp çıkınca bir kez biter");
        walk(-4.f, 60);
        CHECK(in == 2, "geri döner");
        scene.getRegistry().emplace<DisabledTag>(zone.getHandle());
        walk(0.f, 5);
        CHECK(out == 2, "kapanan alanın içindeki karakterin teması biter");
    }
    for (int change : {0, 1, 2}) {
        // Üstünde uyuyan kutu varken kaldırılan, taşınan veya daralan platform.
        Scene scene("platform");
        ground(scene);
        Entity shelf = scene.createEntity("Raf");
        shelf.getComponent<TransformComponent>().position = { 0.f, 2.f, 0.f };
        shelf.addComponent<Collider3DComponent>().size = { 6.f, 0.2f, 2.f };
        Entity b = box(scene, "Kutu", { 2.f, 2.6f, 0.f });
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        run(world, 3.f);
        CHECK(world.isSleeping(b.getHandle()) && pos(scene, b).y > 2.4f, "kutu rafta uyur");
        if (change == 0) scene.getRegistry().emplace<DisabledTag>(shelf.getHandle());
        if (change == 1) shelf.getComponent<TransformComponent>().position.x -= 6.f;
        if (change == 2) shelf.getComponent<Collider3DComponent>().size.x = 1.f;
        run(world, 2.f);
        CHECK(near(pos(scene, b).y, 0.49f, 0.02f), "raf kalkınca uyuyan kutu uyanır ve düşer");
    }
    {
        // Aynalı ölçek: kaydırılmış kutu doğru yanda, mesh zeminin üstü katı.
        Scene scene("ayna");
        Entity plain = scene.createEntity("Düz");
        plain.getComponent<TransformComponent>().position = { 0.f, 0.f, 0.f };
        plain.addComponent<Collider3DComponent>().offset = { 2.f, 0.f, 0.f };
        Entity mirror = scene.createEntity("Aynalı");
        mirror.getComponent<TransformComponent>().position = { 0.f, 0.f, 20.f };
        mirror.getComponent<TransformComponent>().scale = { -1.f, 1.f, 1.f };
        mirror.addComponent<Collider3DComponent>().offset = { 2.f, 0.f, 0.f };
        Entity floor = scene.createEntity("Aynalı zemin");
        floor.getComponent<TransformComponent>().position = { 40.f, 0.f, 0.f };
        floor.getComponent<TransformComponent>().scale = { -10.f, 1.f, 10.f };
        floor.addComponent<MeshRendererComponent>().primitive = PrimitiveShape::Plane;
        floor.addComponent<Collider3DComponent>().shape = Collider3DComponent::Shape::Mesh;
        Entity b = box(scene, "Kutu", { 40.f, 2.f, 0.f });
        scene.enablePhysics3D();
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        auto hit = [&](float x, float z) { return world.raycast({ x, 5.f, z }, { 0.f, -1.f, 0.f }, 10.f).entity; };
        CHECK(hit(2.f, 0.f) == plain.getHandle() && hit(-2.f, 0.f) == entt::null, "düz nesnenin kaydırması +x'te");
        CHECK(hit(-2.f, 20.f) == mirror.getHandle() && hit(2.f, 20.f) == entt::null, "aynalı nesnenin kaydırması -x'te");
        run(world, 2.f);
        CHECK(near(pos(scene, b).y, 0.49f, 0.02f), "aynalı mesh zemin kutuyu tutar");
    }
    for (int signs = 0; signs < 8; ++signs) {
        Scene scene("aynalı-gövde");
        auto& r = scene.getRegistry();
        Entity body = box(scene, "Kutu", { 1.f, 2.f, 3.f });
        const auto e = body.getHandle();
        const glm::vec3 scale(signs & 1 ? -2.f : 2.f, signs & 2 ? -3.f : 3.f, signs & 4 ? -4.f : 4.f);
        body.getComponent<TransformComponent>().scale = scale;
        body.getComponent<TransformComponent>().rotation = { 17.f, -23.f, 42.f };
        const auto original = Transform3D::world(r, e);
        auto unchanged = [&] {
            const auto now = Transform3D::world(r, e);
            for (int i = 0; i < 4; ++i)
                if (glm::length(now[i] - original[i]) > 1e-4f) return false;
            return body.getComponent<TransformComponent>().scale == scale;
        };
        Transform3D::setWorldRotation(r, e, Transform3D::worldRotation(r, e));
        CHECK(unchanged(), "kendi dünya dönüşü yerel ölçek işaretlerini ve pozu korur");
        scene.enablePhysics3D(glm::vec3(0.f));
        auto& world = *scene.getPhysicsWorld3D();
        world.step(kDt);
        world.beginRenderInterpolation();
        CHECK(unchanged(), "aynalı gövde çizim sırasında ters dönmez");
        world.endRenderInterpolation();
        CHECK(unchanged(), "aynalı gövde ilk fizik adımında ters dönmez");
    }
    {
        Scene scene("eklem-hedefi");
        Entity first = box(scene, "İlk", { -3.f, 0.f, 0.f });
        Entity second = box(scene, "Son", { 5.f, 0.f, 0.f });
        Entity body = box(scene, "Bağlı", glm::vec3(0.f));
        auto& joint = body.addComponent<Joint3DComponent>();
        joint.type = JointType3D::Rope;
        joint.connectedTo = "İlk";
        scene.enablePhysics3D(glm::vec3(0.f));
        auto& world = *scene.getPhysicsWorld3D();
        world.step(kDt);
        CHECK(joint.runtimeConnected == first.getHandle() && near(joint.runtimeRestLength, 3.f, 0.01f), "ilk hedef bağlandı");
        joint.connectedTo = "Son";
        body.getComponent<RigidBody3DComponent>().mass = 2.f;
        world.step(kDt);
        CHECK(world.hasJoint(body.getHandle()) && joint.runtimeConnected == second.getHandle() &&
              near(joint.runtimeRestLength, 5.f, 0.01f), "aynı adımda değişen kütle eklemin yeni hedefini ve boyunu korur");
    }
    {
        // Eklemin sıfırı gövde yeniden kurulunca ve sınır değişince kaymaz.
        Scene scene("eklem-sifir");
        Entity door = scene.createEntity("Kapı");
        door.getComponent<TransformComponent>().position = { 0.f, 2.f, 0.f };
        door.addComponent<RigidBody3DComponent>();
        door.addComponent<Collider3DComponent>().size = { 1.f, 2.f, 0.1f };
        auto& hinge = door.addComponent<Joint3DComponent>();
        hinge.anchor = { -0.5f, 0.f, 0.f };
        hinge.useLimits = true;
        hinge.lower = -10.f;
        hinge.upper = 60.f;
        hinge.motor = true;
        hinge.motorSpeed = 90.f;
        Entity drawer = box(scene, "Çekmece", { 5.f, 0.f, 0.f }, 0.5f);
        auto& rail = drawer.addComponent<Joint3DComponent>();
        rail.type = JointType3D::Slider;
        rail.axis = { 1.f, 0.f, 0.f };
        rail.useLimits = rail.motor = true;
        rail.lower = 0.f;
        rail.upper = 1.f;
        rail.motorSpeed = 1.f;
        Entity lamp = box(scene, "Lamba", { 10.f, 0.f, 0.f }, 0.2f);
        auto& rope = lamp.addComponent<Joint3DComponent>();
        rope.type = JointType3D::Rope;
        rope.connectedAnchor = { 0.f, 2.f, 0.f };   // (10, 2, 0)'a asılı
        scene.enablePhysics3D({ 0.f, 0.f, 0.f });
        PhysicsWorld3D& world = *scene.getPhysicsWorld3D();
        // Kapının dünyadaki gerçek açısı (eklemin kendi sayacı değil).
        auto doorAngle = [&] {
            const glm::vec3 right = Transform3D::right(scene.getRegistry(), door.getHandle());
            return glm::degrees(std::atan2(-right.z, right.x));
        };
        run(world, 2.f);
        CHECK(near(doorAngle(), 60.f, 2.f) && near(pos(scene, drawer).x, 6.f, 0.03f),
              "kapı ve çekmece üst sınırda");
        world.setLinearVelocity(lamp.getHandle(), { 0.f, 1.f, 0.f });
        run(world, 1.f);
        door.getComponent<RigidBody3DComponent>().mass = 3.f;     // üç gövde de yeniden kurulur
        drawer.getComponent<RigidBody3DComponent>().mass = 3.f;
        lamp.getComponent<RigidBody3DComponent>().linearDamping = 0.f;
        run(world, 2.f);
        std::printf("      yeniden kurulunca: kapı %.1f°, çekmece x %.3f\n", doorAngle(), pos(scene, drawer).x);
        CHECK(near(doorAngle(), 60.f, 2.f) && near(world.jointPosition(door.getHandle()), 60.f, 2.f), "kapı yeniden kurulunca sınırını aşmaz");
        CHECK(near(pos(scene, drawer).x, 6.f, 0.03f), "çekmece yeniden kurulunca ikinci kez uzamaz");
        hinge.upper = 30.f;   // sınır aynı sıfırdan ölçülür
        run(world, 2.f);
        CHECK(near(doorAngle(), 30.f, 2.f), "yeni sınır ilk duruştan ölçülür");
        world.setGravity({ 0.f, -9.81f, 0.f });
        world.wake(lamp.getHandle());   // boşlukta durulup uyumuştu
        run(world, 8.f);
        CHECK(pos(scene, lamp).y > -0.1f && pos(scene, lamp).y < 0.1f, "ipin dünyadaki ucu yerinde kalır");
    }

    MeshLibrary::shutdown();
    return TestHarness::finish("Physics3D");
}

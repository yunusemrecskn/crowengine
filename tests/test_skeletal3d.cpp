// ══════════════════════════════════════════════════════════════════════════════
//  İskelet ve model animasyonu (GPU gerektirmez)
//
//  Bellekte kurulan iki kemikli bir glTF: dikey bir çubuk, alt satırı "Kök"
//  kemiğine, üst satırı "Uç" kemiğine, ortası ikisine yarı yarıya bağlı. Üç
//  klip: "Bük" (Uç'u Z çevresinde 90° döndürür, doğrusal), "Kay" (Kök'ü 2 m
//  kaydırır, basamak), "Eğri" (Kök'ü kübik eğriyle yükseltir).
//
//  Denetlenenler: okuyucunun deri ve animasyonları, örnekleme (doğrusal,
//  basamak, kübik, kısa yoldan dönüş), karıştırma, işlemcide bükme ve sınırlar,
//  Model Animasyonu bileşeni (döngü, bitiş olayı, geçiş, hız, geri oynatma),
//  Animasyon Ağacı'nın 3D klipleri sürmesi (geçiş ve 1D karışım), kemiğe
//  bağlama ve kaydet / aç.
// ══════════════════════════════════════════════════════════════════════════════
#include "TestHarness.h"
#include "SkinnedBarModel.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/ModelLoader.h"
#include "Renderer3D/ModelPose.h"
#include "Systems/Animation3D.h"
#include "Systems/AnimationSystem.h"
#include "Systems/AnimationTree.h"
#include "Gameplay/Script.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

bool near(float a, float b, float eps = 1e-4f) { return std::abs(a - b) <= eps; }
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) {
    return near(a.x, b.x, eps) && near(a.y, b.y, eps) && near(a.z, b.z, eps);
}

float angleZ(const glm::quat& q) { return glm::degrees(2.f * std::atan2(q.z, q.w)); }

}  // namespace

int main() {
    const std::string gltf = SkinnedBar::gltf();

    TestHarness::section("[1] Okuyucu: deri, kemikler, animasyonlar");
    ModelData model;
    std::string error;
    const bool ok = ModelLoader::loadGLTF("bellek/cubuk.gltf", gltf, model, error);
    CHECK(ok, "iskeletli glTF okunur");
    if (!ok) std::printf("  hata: %s\n", error.c_str());
    CHECK(ok && model.skins.size() == 1 && model.skins[0].joints.size() == 2 && model.skinned(),
          "bir deri, iki eklem");
    CHECK(ok && model.nodes.size() == 3 && model.nodes[2].skin == 0 && near(model.nodes[1].translation, { 0.f, 1.f, 0.f }),
          "düğümlerin kaydırma/dönüş/ölçeği ve derisi okunur");
    CHECK(ok && near(glm::vec3(model.skins[0].inverseBind[1][3]), { 0.f, -1.f, 0.f }),
          "bağlanma matrislerinin tersi okunur");
    CHECK(ok && model.animations.size() == 3 && model.findAnimation("Kay") == 1 && model.findAnimation("Yok") < 0,
          "üç animasyon adıyla bulunur");
    CHECK(ok && near(model.animations[0].duration, 1.f) &&
              model.animations[1].channels[0].interp == AnimInterp3D::Step &&
              model.animations[2].channels[0].interp == AnimInterp3D::CubicSpline &&
              model.animations[2].channels[0].values.size() == 6,
          "süreler, ara değerleme türleri, kübik eğrinin teğetleri");
    CHECK(ok && model.bindVertices.size() == model.vertices.size() && model.findNode("Uç") == 1,
          "bağlanma pozundaki köşeler saklanır, düğüm adıyla bulunur");
    // Bükülen mesh'in düğüm kaydırması (x = 5) yok sayılır (glTF kuralı).
    CHECK(ok && model.bounds.valid() && near(model.bounds.min, { -0.1f, 0.f, 0.f }, 1e-3f) &&
              near(model.bounds.max, { 0.1f, 2.f, 0.f }, 1e-3f),
          "sınırlar dinlenme pozundan; bükülen mesh'in düğüm kaydırması yok sayılır");
    CHECK(ok && model.skins[0].reach > 0.09f && model.skins[0].reach < 1.2f, "derinin kemiklere uzaklığı (eleme payı)");

    TestHarness::section("[2] Örnekleme ve karıştırma");
    if (ok) {
        std::vector<NodePose> pose;
        ModelPose::rest(model, pose);
        ModelPose::sample(model, model.animations[0], 0.5f, pose);
        CHECK(near(angleZ(pose[1].r), 45.f, 0.05f), "doğrusal dönüş: yarı yolda 45°");
        ModelPose::sample(model, model.animations[0], 5.f, pose);
        CHECK(near(angleZ(pose[1].r), 90.f, 0.05f), "son anahtarın ötesi son değerde kalır");
        ModelPose::rest(model, pose);
        ModelPose::sample(model, model.animations[1], 0.99f, pose);
        const bool stepBefore = near(pose[0].t, { 0.f, 0.f, 0.f });
        ModelPose::sample(model, model.animations[1], 1.f, pose);
        CHECK(stepBefore && near(pose[0].t, { 2.f, 0.f, 0.f }), "basamak: bir sonraki anahtara dek ilk değer");
        ModelPose::sample(model, model.animations[2], 0.5f, pose);
        CHECK(near(pose[0].t, { -0.5f, 2.f, 0.f }, 1e-3f), "kübik eğri: değerler ve teğetlerle Hermite");

        // Kısa yoldan dönüş: q ile -q aynı dönüştür, karışım ters yöne dolanmaz.
        ModelChannel ch;
        ch.node = 0;
        ch.path = AnimPath3D::Rotation;
        ch.interp = AnimInterp3D::Linear;
        ch.times = { 0.f, 1.f };
        const float s = std::sin(glm::radians(10.f)), c = std::cos(glm::radians(10.f));
        ch.values = { { 0.f, 0.f, -s, c }, { 0.f, 0.f, -s, -c } };   // −20° ve −(+20°)
        const glm::vec4 mid = ch.values.empty() ? glm::vec4(0.f) : ModelPose::sampleChannel(ch, 0.5f);
        CHECK(near(std::abs(mid.w), 1.f, 1e-3f), "dönüş kısa yoldan: −20° ile +20°'nin ortası 0°");

        std::vector<NodePose> a, bPose;
        ModelPose::rest(model, a);
        ModelPose::rest(model, bPose);
        bPose[0].t = { 2.f, 0.f, 0.f };
        ModelPose::sample(model, model.animations[0], 1.f, bPose);
        ModelPose::blend(a, bPose, 0.5f);
        CHECK(near(a[0].t, { 1.f, 0.f, 0.f }) && near(angleZ(a[1].r), 45.f, 0.05f), "iki poz ağırlıkla karışır");
    }

    TestHarness::section("[3] İşlemcide bükme");
    if (ok) {
        std::vector<NodePose> pose;
        std::vector<glm::mat4> world;
        std::vector<Vertex3D> out;
        ModelPose::rest(model, pose);
        ModelPose::worldMatrices(model, pose, world);
        ModelPose::skin(model, model.bindVertices, world, out);
        bool same = out.size() == model.vertices.size();
        for (size_t i = 0; same && i < out.size(); ++i) same = near(out[i].position, model.bindVertices[i].position);
        CHECK(same, "dinlenme pozunda köşeler yerinde");

        ModelPose::sample(model, model.animations[0], 1.f, pose);
        ModelPose::worldMatrices(model, pose, world);
        Bounds3D bent;
        ModelPose::skin(model, model.bindVertices, world, out, &bent);
        CHECK(out.size() == 6 && near(out[5].position, { -1.f, 1.1f, 0.f }, 1e-4f) &&
                  near(out[4].position, { -1.f, 0.9f, 0.f }, 1e-4f),
              "Uç'a bağlı üst satır 90° döner");
        CHECK(out.size() == 6 && near(out[3].position, { 0.05f, 1.05f, 0.f }, 1e-4f), "orta satır iki kemiğin karışımı");
        CHECK(out.size() == 6 && near(out[0].position, { -0.1f, 0.f, 0.f }) && near(out[1].position, { 0.1f, 0.f, 0.f }),
              "Kök'e bağlı alt satır yerinde");
        CHECK(out.size() == 6 && near(glm::length(out[4].normal), 1.f, 1e-3f), "normaller birim kalır");
        const Bounds3D cull = ModelPose::skinnedBounds(model, world);
        bool inside = bent.valid() && cull.valid();
        for (const Vertex3D& v : out)
            inside = inside && glm::all(glm::greaterThanEqual(v.position, cull.min - 1e-4f)) &&
                     glm::all(glm::lessThanEqual(v.position, cull.max + 1e-4f));
        CHECK(inside, "eleme kutusu bükülmüş köşeleri örter");
        CHECK(near(ModelPose::meshMatrix(model.nodes[2], world[2])[3].x, 0.f), "bükülen mesh model uzayında çizilir");
    }

    TestHarness::section("[4] Model Animasyonu bileşeni");
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "crowengine_skeletal3d_test";
    fs::create_directories(dir);
    const std::string path = (dir / "cubuk.gltf").generic_string();
    { std::FILE* f = std::fopen(path.c_str(), "wb"); if (f) { std::fwrite(gltf.data(), 1, gltf.size(), f); std::fclose(f); } }
    {
        Scene scene("anim");
        auto& reg = scene.getRegistry();
        Entity body = scene.createEntity("Gövde");
        body.getComponent<TransformComponent>().position = { 10.f, 0.f, 0.f };
        auto& mr = body.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        auto& a = body.addComponent<Animator3DComponent>();
        const entt::entity e = body.getHandle();
        std::vector<std::string> finished;
        scene.events().on<AnimationFinished>([&](const AnimationFinished& ev) {
            if (ev.player == e) finished.push_back(ev.animation);
        });

        CHECK(Animation3D::clips(reg, e).size() == 3 && near(Animation3D::length(reg, e, "Kay"), 1.f),
              "bileşen modelin kliplerini görür");
        Animation3D::update(scene, 0.f);
        const Animator3DRuntime* rt = Animation3D::pose(reg, e);
        CHECK(rt && a.current == "Bük" && rt->world.size() == 3, "klip boşsa modelin ilk animasyonu oynar");
        const std::uint64_t v0 = rt ? rt->poseVersion : 0;
        Animation3D::update(scene, 0.5f);
        rt = Animation3D::pose(reg, e);
        CHECK(rt && rt->poseVersion > v0 && near(a.time, 0.5f), "her güncellemede poz yenilenir");
        glm::mat4 tip;
        CHECK(Animation3D::boneWorld(reg, e, "Uç", tip) && near(glm::vec3(tip[3]), { 10.f, 1.f, 0.f }, 1e-4f),
              "kemiğin dünya matrisi nesnenin dönüşümünü içerir");
        Animation3D::update(scene, 0.8f);
        CHECK(near(a.time, 0.3f, 1e-4f) && !a.finished && finished.empty(), "döngülü klip başa sarar, bitmez");

        // Kemiğe bağlı çocuk, kemiğin pozunu alır.
        Entity hand = scene.createEntity("El");
        Hierarchy::setParent(reg, hand.getHandle(), e, /*keepWorld=*/false);
        hand.addComponent<BoneAttachment3DComponent>().bone = "Uç";
        a.time = 1.f;
        a.playing = false;
        Animation3D::update(scene, 0.f);
        const auto& ht = hand.getComponent<TransformComponent>();
        CHECK(near(ht.position, { 0.f, 1.f, 0.f }, 1e-4f) && near(ht.rotation.z, 90.f, 0.05f),
              "kemiğe bağlı nesne kemiğin konumunu ve açısını alır");
        CHECK(near(Transform3D::worldPosition(reg, hand.getHandle()), { 10.f, 1.f, 0.f }, 1e-4f),
              "kemiğe bağlı nesne dünyada da kemikle birlikte");
        const std::vector<std::string> bones = Animation3D::bones(reg, e);
        CHECK(bones.size() == 3 && bones[0] == "Kök" && bones[1] == "Uç", "kemik listesi: önce eklemler");

        // Geçiş: Bük'ten Kay'a 0,25 sn'de.
        a.playing = true;
        CHECK(Animation3D::play(reg, e, "Kay", 0.25f) && !Animation3D::play(reg, e, "Yok"),
              "play: modeldeki klip true, olmayan false");
        Animation3D::update(scene, 0.1f);
        CHECK(a.current == "Yok" && Animation3D::pose(reg, e) != nullptr,
              "son istenen klip geçerli; modelde yoksa dinlenme pozu");
        Animation3D::play(reg, e, "Kay", 0.25f);
        Animation3D::update(scene, 0.1f);
        CHECK(a.current == "Kay" && a.fadingFrom.empty(), "olmayan klipten geçiş yapılmaz");
        Animation3D::play(reg, e, "Bük", 0.f);
        Animation3D::update(scene, 0.f);
        Animation3D::play(reg, e, "Kay", 0.25f);
        Animation3D::update(scene, 0.1f);
        CHECK(a.current == "Kay" && a.fadingFrom == "Bük" && a.fadeLength > 0.f, "klip değişince önceki klipten geçiş başlar");
        const auto frozen = Animation3D::pose(reg, e)->world;
        Animation3D::stop(a);
        Animation3D::update(scene, 1.f);
        CHECK(near(a.time, 0.1f) && near(a.fadeTime, 0.1f) && a.fadingFrom == "Bük" &&
                  frozen == Animation3D::pose(reg, e)->world,
              "geçiş sırasında durdurma iki klibi, geçiş süresini ve kemik pozunu dondurur");
        a.playing = true;
        Animation3D::update(scene, 0.2f);
        CHECK(a.fadingFrom.empty() && a.fadeLength == 0.f, "geçiş süresi dolunca biter");

        // Döngüsüz klip: sona gelince durur ve bir kez olay yayar.
        a.loop = false;
        Animation3D::play(reg, e, "Kay", 0.25f, /*restart=*/true);
        Animation3D::update(scene, 0.6f);
        Animation3D::update(scene, 0.6f);
        Animation3D::update(scene, 0.6f);
        CHECK(a.finished && near(a.time, 1.f) && finished.size() == 1 && finished[0] == "Kay",
              "döngüsüz klip son karede kalır, AnimationFinished bir kez gelir");
        rt = Animation3D::pose(reg, e);
        CHECK(rt && near(glm::vec3(rt->world[0][3]), { 2.f, 0.f, 0.f }), "son karenin pozu (basamak: 2 m)");

        // Bitmiş klip yeniden istenince baştan oynar; oynayan klip baştan başlamaz.
        CHECK(Animation3D::play(reg, e, "Kay", 0.f) && !a.finished && near(a.time, 0.f),
              "bitmiş döngüsüz klip yeniden oynar (restart gerekmez)");
        Animation3D::update(scene, 0.3f);
        Animation3D::play(reg, e, "Kay", 0.f);
        CHECK(near(a.time, 0.3f, 1e-4f), "oynayan klip yeniden istenince baştan başlamaz");
        Animation3D::update(scene, 2.f);
        CHECK(a.finished && finished.size() == 2, "ikinci oynatma da biter ve olay yayar");
        a.loop = true;
        Animation3D::update(scene, 0.25f);
        CHECK(!a.finished && near(a.time, 0.25f, 1e-4f), "bittikten sonra döngü açılırsa klip sürer");

        // Hız ve geri oynatma.
        a.loop = true;
        a.speed = 2.f;
        Animation3D::play(reg, e, "Eğri", 0.f);
        Animation3D::update(scene, 0.f);
        Animation3D::update(scene, 0.2f);
        CHECK(near(a.time, 0.4f, 1e-4f), "hız 2: iki kat ilerler");
        a.speed = -1.f;
        Animation3D::play(reg, e, "Bük", 0.f);
        Animation3D::update(scene, 0.f);
        Animation3D::update(scene, 0.25f);
        CHECK(near(a.time, 0.75f, 1e-4f), "negatif hız: sondan geriye");
        a.speed = 1.f;

        // Kopyalanan bileşen pozu paylaşmaz.
        Animator3DComponent copy = a;
        CHECK(copy.runtime.ptr == nullptr && copy.clip == a.clip, "kopya kendi pozunu kurar (paylaşmaz)");

        // Model değişince eski poz kullanılmaz.
        mr.modelPath = (dir / "yok.gltf").generic_string();
        CHECK(Animation3D::pose(reg, e) == nullptr, "model değişince eski poz geçersiz");
        mr.modelPath = path;
    }
    {
        // Klip boş (modelin ilk animasyonu "Bük", 1 sn), döngüsüz: script bitişi
        // görür ve aynı klibi adıyla baştan başlatabilir.
        Scene scene("ilk-klip");
        auto& reg = scene.getRegistry();
        Entity body = scene.createEntity("Gövde");
        auto& mr = body.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        auto& a = body.addComponent<Animator3DComponent>();
        a.loop = false;
        Script probe;
        probe.registry = &reg;
        probe.entity = body.getHandle();
        probe.scene = &scene;
        Animation3D::update(scene, 0.f);
        CHECK(a.clip.empty() && a.current == "Bük" && !probe.isAnimationFinished3D(), "ilk klip oynuyor, bitmedi");
        Animation3D::update(scene, 0.6f);
        Animation3D::update(scene, 0.6f);
        CHECK(a.finished && probe.isAnimationFinished3D(), "script ilk klibin bittiğini görür (klip alanı boşken)");
        CHECK(probe.playAnimation3D("Bük", 0.f, /*restart=*/true) && !a.finished && near(a.time, 0.f),
              "ilk klip adıyla ilk çağrıda baştan başlar");
        Animation3D::update(scene, 0.25f);
        CHECK(near(a.time, 0.25f, 1e-4f) && !probe.isAnimationFinished3D() && a.nextFade < 0.f,
              "baştan başlayan klip ilerler, bekleyen geçiş kalmaz");
    }

    TestHarness::section("[5] Animasyon Ağacı 3D klipleri sürer");
    {
        Scene scene("agac");
        auto& reg = scene.getRegistry();
        Entity body = scene.createEntity("Karakter");
        auto& mr = body.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        auto& a = body.addComponent<Animator3DComponent>();
        auto& tree = body.addComponent<AnimationTreeComponent>();
        tree.params = { { "kos", AnimParamType::Bool, 0.f }, { "hiz", AnimParamType::Float, 0.f } };
        AnimState dur;
        dur.name = "Dur";
        dur.animation = "Bük";
        AnimState kos;
        kos.name = "Koş";
        kos.animation = "Kay";
        kos.speed = 1.5f;
        AnimState karisim;
        karisim.name = "Karışım";
        karisim.blendParam = "hiz";
        karisim.points = { { 0.f, "Bük" }, { 1.f, "Eğri" } };
        tree.states = { dur, kos, karisim };
        AnimTransition toKos;
        toKos.from = 0;
        toKos.to = 1;
        toKos.conditions = { { "kos", AnimCompare::IsTrue, 0.f } };
        toKos.fade = 0.3f;
        AnimTransition toMix;
        toMix.from = 1;
        toMix.to = 2;
        toMix.conditions = { { "kos", AnimCompare::IsFalse, 0.f } };
        toMix.fade = 0.f;
        tree.transitions = { toKos, toMix };
        auto frame = [&](float dt) {
            AnimationTree::update(scene, dt);
            AnimationTree::blend(scene, dt);
            Animation3D::update(scene, dt);
        };
        frame(0.f);
        frame(0.1f);
        CHECK(a.current == "Bük" && AnimationTree::currentState(tree) == "Dur", "başlangıç durumu modelin klibini oynatır");
        CHECK(near(AnimationTree::param(tree, "kos"), 0.f) && near(a.speed, 1.f), "durumun hızı animatöre geçer");
        AnimationTree::setParam(tree, "kos", 1.f);
        frame(0.1f);
        CHECK(a.current == "Kay" && a.fadingFrom == "Bük" && near(a.fadeLength, 0.3f) && near(a.speed, 1.5f),
              "geçiş klibi değiştirir, ağacın geçiş süresiyle karışır");
        AnimationTree::setParam(tree, "kos", 0.f);
        AnimationTree::setParam(tree, "hiz", 0.25f);
        frame(0.f);
        frame(0.1f);
        CHECK(AnimationTree::currentState(tree) == "Karışım" && a.current == "Bük" && a.mixClip == "Eğri" &&
                  near(a.mixWeight, 0.25f),
              "1D karışım: alttaki nokta asıl klip, üstteki ağırlığıyla");
        const float phaseBefore = a.time;
        AnimationTree::setParam(tree, "hiz", 1.f);
        frame(0.f);
        frame(0.f);
        CHECK(a.current == "Eğri" && a.mixClip.empty() && near(a.time, phaseBefore, 1e-4f),
              "karışımın asıl noktası değişince aynı orandan sürer");
    }

    TestHarness::section("[6] Kaydet / aç");
    {
        Scene scene("kayit");
        Entity body = scene.createEntity("Robot");
        auto& mr = body.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        auto& a = body.addComponent<Animator3DComponent>();
        a.clip = "Kay";
        a.playing = false;
        a.loop = false;
        a.speed = 1.5f;
        a.blendTime = 0.4f;
        Entity hand = scene.createEntity("El");
        Hierarchy::setParent(scene.getRegistry(), hand.getHandle(), body.getHandle(), false);
        hand.addComponent<BoneAttachment3DComponent>().bone = "Uç";
        std::string text;
        CHECK(SceneSerializer::serializeToString(scene, text), "animasyonlu sahne yazılır");
        Scene back("geri");
        CHECK(SceneSerializer::deserializeFromString(back, text), "animasyonlu sahne okunur");
        bool animOk = false, boneOk = false;
        back.getRegistry().view<Animator3DComponent>().each([&](const Animator3DComponent& b) {
            animOk = b.clip == "Kay" && !b.playing && !b.loop && near(b.speed, 1.5f) && near(b.blendTime, 0.4f);
        });
        back.getRegistry().view<BoneAttachment3DComponent>().each([&](const BoneAttachment3DComponent& b) {
            boneOk = b.bone == "Uç";
        });
        CHECK(animOk, "Model Animasyonu'nun alanları korunur");
        CHECK(boneOk, "kemiğe bağlamanın kemik adı korunur");
    }
    TestHarness::section("[7] Model önbelleği, bağımlılıklar ve proje geçişi");
    {
        const auto previous = fs::current_path();
        for (int i : {1, 2}) {
            const auto project = dir / std::to_string(i);
            fs::create_directories(project);
            fs::current_path(project);
            MeshLibrary::shutdown();   // editör proje değiştirirken de böyle boşaltır
            std::ofstream("m.mtl") << "newmtl Renk\nKd 1 0 0\n";
            std::ofstream("m.obj") << "mtllib m.mtl\nv 0 0 0\nv " << i << " 0 0\nv 0 1 0\nusemtl Renk\nf 1 2 3\n";
            for (const auto* file : {"m.obj", "m.mtl"})
                fs::last_write_time(file, fs::last_write_time(dir / "1" / file));
            const auto data = MeshLibrary::modelData("m.obj");
            CHECK(data && near(data->bounds.max.x, static_cast<float>(i)) && data->dependencies.size() == 1,
                  "aynı adlı ve tarihli OBJ ve MTL kendi projesinden okunur");
        }
        std::ofstream("tri.gltf") << R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36,"uri":"tri.bin"}],
            "bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,
            "count":3,"type":"VEC3"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"nodes":[{"mesh":0}]})";
        fs::remove("tri.bin");
        CHECK(!MeshLibrary::modelData("tri.gltf") && !MeshLibrary::error("tri.gltf").empty() &&
              MeshLibrary::reloadChanged() == 0, "eksik buffer beklenirken sürekli yeniden denenmez");
        const float tri[] = {0,0,0, 1,0,0, 0,1,0};
        std::ofstream("tri.bin", std::ios::binary).write(reinterpret_cast<const char*>(tri), sizeof(tri));
        CHECK(MeshLibrary::reloadChanged() == 1 && MeshLibrary::modelData("tri.gltf") &&
              MeshLibrary::error("tri.gltf").empty(), "yalnızca eksik .bin eklendiğinde model yenilenir");
        fs::current_path(previous);
    }
    fs::remove_all(dir);
    MeshLibrary::shutdown();
    return TestHarness::finish("Skeletal3D");
}

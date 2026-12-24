// ══════════════════════════════════════════════════════════════════════════════
//  3D dünyanın GPU gerektirmeyen parçaları
//
//  Transform3D (Euler ↔ matris, ebeveyn zinciri, dünya konumu yazma, ebeveyn
//  değişiminde dünya pozunun korunması), MeshQuery (mesh'lere ışın), model
//  okuyucular (glTF / OBJ, bellekten), 3D bileşenlerin ve 3D ortamın
//  kaydedilip geri okunması, 3D kamera takibi.
// ══════════════════════════════════════════════════════════════════════════════
#include "TestHarness.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include "Renderer3D/MeshQuery.h"
#include "Renderer3D/FrameBudget.h"
#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/ModelLoader.h"
#include "Renderer3D/SkyPanorama.h"
#include "Renderer3D/PhysicalSky.h"
#include "Systems/Particles3D.h"
#include "Systems/AudioSources.h"
#include <vector>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>

namespace {

bool near(float a, float b, float eps = 1e-4f) { return std::abs(a - b) <= eps; }
bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) {
    return near(a.x, b.x, eps) && near(a.y, b.y, eps) && near(a.z, b.z, eps);
}
bool nearMat(const glm::mat4& a, const glm::mat4& b, float eps = 1e-4f) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!near(a[c][r], b[c][r], eps)) return false;
    return true;
}

Entity cube(Scene& scene, const char* name, const glm::vec3& at, const glm::vec3& scale = glm::vec3(1.f)) {
    Entity e = scene.createEntity(name);
    auto& t = e.getComponent<TransformComponent>();
    t.position = at;
    t.scale = scale;
    e.addComponent<MeshRendererComponent>().primitive = PrimitiveShape::Cube;
    return e;
}

std::string base64(const std::string& bin) {
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string enc;
    for (size_t i = 0; i < bin.size(); i += 3) {
        const unsigned v = (static_cast<unsigned char>(bin[i]) << 16) |
                           (i + 1 < bin.size() ? static_cast<unsigned char>(bin[i + 1]) << 8 : 0) |
                           (i + 2 < bin.size() ? static_cast<unsigned char>(bin[i + 2]) : 0);
        enc += b64[(v >> 18) & 63];
        enc += b64[(v >> 12) & 63];
        enc += i + 1 < bin.size() ? b64[(v >> 6) & 63] : '=';
        enc += i + 2 < bin.size() ? b64[v & 63] : '=';
    }
    return enc;
}

}  // namespace

int main() {
    TestHarness::Init init("World3D");
    TestHarness::section("Dinamik çözünürlük");
    {
        Renderer3D::FrameBudget budget;
        auto scale = [&](std::uint64_t id, float ms) { return budget.update(1920, 1080, 100, 60, 60, id, ms); };
        CHECK(scale(0, -1.f) == 100, "GPU zamanı yokken doğal çözünürlük");
        for (int i = 1; i <= 20; ++i) scale(i, 15.f);
        CHECK(scale(21, 100.f) == 100, "tek bir yavaş kare ölçeği düşürmez");
        for (int i = 0; i < 100; ++i) scale(21, 40.f);
        CHECK(scale(21, 40.f) == 100, "aynı GPU örneği tekrar sayılmaz");
        for (int i = 22; i < 100; ++i) scale(i, 32.f);
        CHECK(scale(100, 30.f) == 60, "sürekli yükte alt sınır");
        for (int i = 101; i <= 126; ++i) scale(i, 4.f);
        CHECK(scale(127, 4.f) == 60, "kısa rahatlama ölçeği zıplatmaz");
        for (int i = 128; i < 360; ++i) scale(i, 4.f);
        CHECK(scale(360, 4.f) == 100, "boşluk varsa doğal çözünürlüğe döner");
        CHECK(budget.update(1920, 1080, 78, 60, 0, 361, 50.f) == 78, "hedef kapalıyken sabit ölçek");
        CHECK(budget.update(320, 241, 90, 50, 60, 362, 35.f) == 90, "yeni boyda bütçe sıfırlanır");
    }

    TestHarness::section("[1] Transform3D: Euler, quaternion, yönler");
    {
        bool roundTrip = true;
        const glm::vec3 samples[] = { { 0.f, 0.f, 0.f },     { 30.f, 0.f, 0.f },   { 0.f, 45.f, 0.f },
                                      { 0.f, 0.f, 60.f },    { 10.f, 20.f, 30.f }, { -35.f, 135.f, 10.f },
                                      { 80.f, -170.f, 5.f }, { -60.f, 0.f, 0.f } };
        for (const glm::vec3& e : samples) {
            const glm::mat3 m = Transform3D::rotationMatrix(e);
            const glm::mat3 back = Transform3D::rotationMatrix(Transform3D::eulerDegrees(m));
            for (int c = 0; c < 3; ++c)
                roundTrip &= near(m[c], back[c]);
            const glm::quat q = Transform3D::toQuat(e);
            roundTrip &= near(glm::mat3_cast(q)[0], m[0]) && near(glm::mat3_cast(q)[2], m[2]);
            roundTrip &= near(Transform3D::rotationMatrix(Transform3D::toEuler(q))[1], m[1]);
        }
        CHECK(roundTrip, "Euler -> matris -> Euler ve quaternion aynı dönüşü verir");
        // Uygulama sırası: önce X, sonra Y, sonra Z (R = Rz·Ry·Rx).
        const glm::mat3 r = Transform3D::rotationMatrix({ 90.f, 90.f, 0.f });
        CHECK(near(r * glm::vec3(0.f, 1.f, 0.f), glm::vec3(1.f, 0.f, 0.f)),
              "önce X sonra Y: +Y önce +Z'ye, sonra +X'e döner");

        Scene scene("t");
        Entity a = scene.createEntity("A");
        a.getComponent<TransformComponent>().rotation = { 0.f, 90.f, 0.f };
        auto& reg = scene.getRegistry();
        CHECK(near(Transform3D::forward(reg, a.getHandle()), glm::vec3(-1.f, 0.f, 0.f)),
              "Y'de 90° dönen nesnenin önü (-Z) -X'e bakar");
        CHECK(near(Transform3D::right(reg, a.getHandle()), glm::vec3(0.f, 0.f, -1.f)), "sağı -Z'dir");

        Transform3D::lookAt(reg, a.getHandle(), { 3.f, 4.f, 0.f });
        CHECK(near(Transform3D::forward(reg, a.getHandle()), glm::normalize(glm::vec3(3.f, 4.f, 0.f))),
              "lookAt önü hedefe çevirir");
        Transform3D::lookAt(reg, a.getHandle(), { 0.f, 10.f, 0.f });   // tam yukarı: yukarı ipucu geçersiz
        CHECK(near(Transform3D::forward(reg, a.getHandle()), glm::vec3(0.f, 1.f, 0.f)),
              "lookAt dik yukarıya da bakabilir (yedek yukarı ekseni)");
    }

    TestHarness::section("[2] Transform3D: ebeveyn zinciri ve dünya pozu");
    {
        Scene scene("t");
        auto& reg = scene.getRegistry();
        Entity parent = scene.createEntity("Ebeveyn");
        auto& pt = parent.getComponent<TransformComponent>();
        pt.position = { 0.f, 0.f, -5.f };
        pt.rotation = { 0.f, 90.f, 0.f };
        pt.scale = { 2.f, 2.f, 2.f };
        parent.addComponent<MeshRendererComponent>();
        Entity child = scene.createEntity("Çocuk");
        child.getComponent<TransformComponent>().position = { 0.f, 0.f, -1.f };
        Hierarchy::setParent(reg, child.getHandle(), parent.getHandle(), /*keepWorld=*/false);
        CHECK(near(Transform3D::worldPosition(reg, child.getHandle()), glm::vec3(-2.f, 0.f, -5.f)),
              "çocuğun dünya konumu ebeveynin döndürme ve ölçeğiyle hesaplanır");
        CHECK(Transform3D::uses3D(reg, child.getHandle()), "3D ebeveynin çocuğu 3D sayılır");

        Transform3D::setWorldPosition(reg, child.getHandle(), { 1.f, 2.f, 3.f });
        CHECK(near(Transform3D::worldPosition(reg, child.getHandle()), glm::vec3(1.f, 2.f, 3.f)),
              "dünya konumu yazılınca yerel konum ebeveyne göre çözülür");

        Transform3D::setWorldRotation(reg, child.getHandle(), Transform3D::toQuat({ 0.f, 0.f, 0.f }));
        CHECK(near(Transform3D::forward(reg, child.getHandle()), glm::vec3(0.f, 0.f, -1.f)),
              "dünya dönüşü yazılınca ebeveynin dönüşü yerelden çıkarılır");

        // Ebeveyn değişince (keepWorld) dünya matrisi aynı kalır: 3D eksenlerde de.
        Entity other = scene.createEntity("Diğer");
        auto& ot = other.getComponent<TransformComponent>();
        ot.position = { 4.f, -1.f, 2.f };
        ot.rotation = { 30.f, -45.f, 10.f };
        ot.scale = { 1.5f, 1.5f, 1.5f };
        other.addComponent<Light3DComponent>();
        child.getComponent<TransformComponent>().rotation = { 15.f, 25.f, -5.f };
        const glm::mat4 before = Transform3D::world(reg, child.getHandle());
        Hierarchy::setParent(reg, child.getHandle(), other.getHandle(), /*keepWorld=*/true);
        CHECK(nearMat(Transform3D::world(reg, child.getHandle()), before, 1e-3f),
              "3D ebeveyn değişiminde dünya pozu korunur (keepWorld)");
        Hierarchy::setParent(reg, child.getHandle(), entt::null, /*keepWorld=*/true);
        CHECK(nearMat(Transform3D::world(reg, child.getHandle()), before, 1e-3f), "köke taşınınca da korunur");

        Entity flat = scene.createEntity("Düz");
        flat.addComponent<SpriteComponent>();
        CHECK(!Transform3D::uses3D(reg, flat.getHandle()), "yalnız sprite'lı nesne 3D sayılmaz");
    }

    {
        Scene scene("gruplar");
        auto& reg = scene.getRegistry();
        auto root = scene.createEntity("Ölçek").getHandle();
        auto group = scene.createEntity("Boş grup").getHandle();
        auto inner = scene.createChild(group, "İç grup").getHandle();
        auto mesh = scene.createChild(inner, "Küp").getHandle();
        reg.emplace<MeshRendererComponent>(mesh);
        reg.get<TransformComponent>(mesh).position.z = 6.f;
        reg.get<TransformComponent>(root).scale.z = 2.f;
        CHECK(Transform3D::uses3D(reg, group) && !Transform3D::uses3D(reg, group, false) && !Transform3D::uses3D(reg, root),
              "3D torunu olan boş grup 3D sayılır, yalnız Z ölçeği olan nesne sayılmaz");
        CHECK(!AudioSource::is3D(scene, group), "3D nesneleri toplayan gruptaki ses 2D kalır");
        {
            // Z ölçeği 0 olan 2D ebeveyn: 2D poz yine korunur.
            auto flat = scene.createEntity("2D ebeveyn").getHandle();
            auto sprite = scene.createEntity("2D çocuk").getHandle();
            reg.get<TransformComponent>(flat).position = { 10.f, 4.f, 0.f };
            reg.get<TransformComponent>(flat).scale = { 2.f, 2.f, 0.f };
            reg.get<TransformComponent>(sprite).position = { 14.f, 8.f, 0.f };
            Hierarchy::setParent(reg, sprite, flat, true);
            const auto p = reg.get<TransformComponent>(sprite).position;
            CHECK(near(p.x, 2.f) && near(p.y, 2.f) && near(Hierarchy::world(reg, sprite).position.x, 14.f),
                  "Z ölçeği 0 olan 2D ebeveyne bağlanan nesne yerinde kalır");
        }
        const auto before = Transform3D::world(reg, mesh);
        Hierarchy::setParent(reg, group, root, true);
        CHECK(nearMat(Transform3D::world(reg, mesh), before), "grup taşınırken torunun dünya Z konumu ve ölçeği korunur");
        reg.get<TransformComponent>(root).scale = { 3.f, 3.f, -3.f };
        reg.get<TransformComponent>(root).rotation = { 23.f, -17.f, 8.f };
        reg.get<TransformComponent>(group).scale = { 1.f, -1.f, 1.f };
        const auto mirrored = Transform3D::world(reg, group);
        Transform3D::setWorldRotation(reg, group, Transform3D::worldRotation(reg, group));
        CHECK(nearMat(Transform3D::world(reg, group), mirrored), "aynalı ebeveyn altındaki aynalı dönüş değişmez");
        const auto clipboard = SceneSerializer::copyEntities(scene, {group});
        const auto pasted = SceneSerializer::pasteEntities(scene, clipboard, entt::null);
        CHECK(pasted.size() == 1 && nearMat(Transform3D::world(reg, pasted.front()), mirrored, 1e-3f),
              "3D alt ağaç panoya yansıma, dönüş ve tam dünya ölçeğiyle kopyalanır");
        reg.get<TransformComponent>(root).rotation = glm::vec3(0.f);
        reg.get<TransformComponent>(root).position.z = 6.f;
        reg.get<TransformComponent>(root).scale = glm::vec3(3.f);
        reg.get<TransformComponent>(group).position.z = 2.f;
        const auto copied = SceneSerializer::copyEntities(scene, {group});
        const auto other = scene.createEntity("Hedef").getHandle();
        reg.get<TransformComponent>(other).scale = glm::vec3(2.f);
        const auto result = SceneSerializer::pasteEntities(scene, copied, other);
        CHECK(result.size() == 1 && near(Transform3D::worldPosition(reg, result.front()).z, 12.f) &&
              near(Transform3D::worldScale(reg, result.front()).z, 3.f),
              "başka ebeveyn altında yapıştırınca dünya Z konumu 12 ve Z ölçeği 3 kalır");
    }
    {
        Scene scene("kamera-kopyası");
        const auto group = scene.createEntity("Grup").getHandle();
        const auto camera = scene.createChild(group, "Kamera").getHandle();
        scene.getRegistry().emplace<Camera3DComponent>(camera).primary = true;
        auto countPrimary = [](Scene& s) {
            int count = 0;
            s.getRegistry().view<Camera3DComponent>().each([&](const Camera3DComponent& c) { count += c.primary; });
            return count;
        };
        const auto clipboard = SceneSerializer::copyEntities(scene, {group, camera});
        const auto dup = SceneSerializer::duplicateEntity(scene, group);
        const auto direct = SceneSerializer::duplicateEntity(scene, camera);
        CHECK(dup != entt::null && direct != entt::null && countPrimary(scene) == 1 &&
              scene.getPrimaryCamera3D() == camera, "çoğaltılan ağaç ve tek kamera ana kamerayı değiştirmez");
        const auto pasted = SceneSerializer::pasteEntities(scene, clipboard, entt::null);
        CHECK(pasted.size() == 2 && countPrimary(scene) == 1 && scene.getPrimaryCamera3D() == camera,
              "yapıştırılan ağacın alt kamerası mevcut ana kamerayı değiştirmez");
        Scene empty("yeni");
        const auto first = SceneSerializer::pasteEntities(empty, clipboard, entt::null);
        CHECK(first.size() == 2 && countPrimary(empty) == 1, "boş sahnede birden çok kökten yalnız ilk ana kamera korunur");
    }
    TestHarness::section("[3] MeshQuery: mesh'lere ışın");
    {
        Scene scene("q");
        auto& reg = scene.getRegistry();
        Entity box = cube(scene, "Kutu", { 0.f, 0.5f, 0.f });
        Entity wide = cube(scene, "Geniş", { 0.f, 0.5f, -6.f }, { 4.f, 1.f, 1.f });
        Entity ground = scene.createEntity("Zemin");
        ground.addComponent<MeshRendererComponent>().primitive = PrimitiveShape::Plane;
        ground.getComponent<TransformComponent>().scale = { 20.f, 1.f, 20.f };

        MeshQuery::Hit hit;
        const bool front = MeshQuery::raycast(reg, { 0.f, 0.5f, 5.f }, { 0.f, 0.f, -1.f }, hit);
        CHECK(front && hit.entity == box.getHandle() && near(hit.distance, 4.5f, 1e-3f) &&
                  near(hit.normal, glm::vec3(0.f, 0.f, 1.f), 1e-3f),
              "ışın küpün ön yüzüne 4.5 m'de, yüzün normaliyle değer");
        MeshQuery::Options skipBox;
        skipBox.ignore = box.getHandle();
        const bool behind = MeshQuery::raycast(reg, { 0.f, 0.5f, 5.f }, { 0.f, 0.f, -1.f }, hit, skipBox);
        CHECK(behind && hit.entity == wide.getHandle() && near(hit.distance, 10.5f, 1e-3f),
              "atlanan nesnenin arkasındaki nesne bulunur");
        const bool down = MeshQuery::raycast(reg, { 7.f, 3.f, 7.f }, { 0.f, -2.f, 0.f }, hit);
        CHECK(down && hit.entity == ground.getHandle() && near(hit.point, glm::vec3(7.f, 0.f, 7.f), 1e-3f) &&
                  near(hit.normal, glm::vec3(0.f, 1.f, 0.f), 1e-3f),
              "aşağı ışın ölçeklenmiş zemine değer (yön birim olmasa da metre)");
        MeshQuery::Options shortRay;
        shortRay.maxDistance = 2.f;
        CHECK(!MeshQuery::raycast(reg, { 7.f, 3.f, 7.f }, { 0.f, -1.f, 0.f }, hit, shortRay),
              "en büyük uzaklığın ötesindeki yüzey sayılmaz");
        CHECK(!MeshQuery::raycast(reg, { 0.f, 5.f, 0.f }, { 0.f, 1.f, 0.f }, hit), "boşluğa atılan ışın değmez");
        reg.emplace<HiddenTag>(box.getHandle());
        CHECK(MeshQuery::raycast(reg, { 0.f, 0.5f, 5.f }, { 0.f, 0.f, -1.f }, hit) && hit.entity == wide.getHandle(),
              "gizli nesne ışını durdurmaz");
        reg.remove<HiddenTag>(box.getHandle());

        Bounds3D b;
        CHECK(MeshQuery::worldBounds(reg, wide.getHandle(), b) && near(b.extent(), glm::vec3(2.f, 0.5f, 0.5f), 1e-3f) &&
                  near(b.center(), glm::vec3(0.f, 0.5f, -6.f), 1e-3f),
              "ölçeklenmiş küpün dünya kutusu");
        box.getComponent<TransformComponent>().rotation = { 0.f, 45.f, 0.f };
        CHECK(MeshQuery::worldBounds(reg, box.getHandle(), b) && near(b.extent().x, std::sqrt(0.5f), 1e-3f),
              "dönmüş küpün kutusu döndürmeyi örter");
    }

    TestHarness::section("[4] Model okuyucular (bellekten)");
    {
        // 2×2 dörtgen glTF (gömülü buffer), düğümünde 3 m yukarı kaydırma.
        const float verts[] = { -1.f, -1.f, 0.f, 1.f, -1.f, 0.f, 1.f, 1.f, 0.f, -1.f, 1.f, 0.f };
        const std::uint16_t idx[] = { 0, 1, 2, 2, 3, 0 };
        std::string bin(reinterpret_cast<const char*>(verts), sizeof(verts));
        bin.append(reinterpret_cast<const char*>(idx), sizeof(idx));
        const std::string gltf = std::string(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
            "nodes":[{"name":"Kök","children":[1]},{"mesh":0,"translation":[0,3,0],"name":"Levha"}],
            "meshes":[{"name":"Dörtgen","primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],
            "materials":[{"name":"Yeşil","pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1],"metallicFactor":0.25}}],
            "buffers":[{"byteLength":)") + std::to_string(bin.size()) +
                                 R"(,"uri":"data:application/octet-stream;base64,)" + base64(bin) + R"("}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":12}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-1,-1,0],"max":[1,1,0]},
                         {"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}]})";
        ModelData model;
        std::string error;
        const bool ok = ModelLoader::loadGLTF("bellek/levha.gltf", gltf, model, error);
        CHECK(ok && model.vertices.size() == 4 && model.indices.size() == 6 && model.meshes.size() == 1,
              "glTF: köşeler, indeksler ve mesh okunur");
        CHECK(ok && model.nodes.size() == 2 && model.nodes[1].parent == 0 && model.bounds.valid() &&
                  near(model.bounds.min.y, 2.f) && near(model.bounds.max.y, 4.f),
              "glTF: düğüm ağacı ve düğüm kaymasıyla modelin sınırları");
        CHECK(ok && model.materials.size() == 1 && near(model.materials[0].metallic, 0.25f),
              "glTF: malzeme değerleri");
        // Normal yoksa hesaplanır: dörtgen +Z'ye bakar.
        CHECK(ok && near(model.vertices[0].normal, glm::vec3(0.f, 0.f, 1.f), 1e-3f), "glTF: eksik normaller hesaplanır");

        ModelData broken;
        CHECK(!ModelLoader::loadGLTF("bellek/bozuk.gltf", R"({"asset":{"version":"2.0"},"meshes":[{"primitives":[{"attributes":{"POSITION":7}}]}]})",
                                     broken, error) && !error.empty(),
              "glTF: bozuk dosya açık bir hatayla reddedilir");

        // Öznitelik türü glTF'in istediğinden farklıysa (TANGENT VEC3, JOINTS_0 VEC2)
        // sabit bileşen sayısıyla öğenin dışı okunmaz: dosya açık hatayla reddedilir.
        struct BadAttr { const char* attr; const char* what; };
        for (const BadAttr& bad_ : { BadAttr{ R"("TANGENT":0)", "glTF: VEC3 TANGENT reddedilir (VEC4 olmalı)" },
                                     BadAttr{ R"("JOINTS_0":2)", "glTF: VEC2 JOINTS_0 reddedilir (VEC4 olmalı)" } }) {
            const char* attr = bad_.attr;
            std::string bad = gltf;
            const std::string from = R"("attributes":{"POSITION":0})";
            bad.replace(bad.find(from), from.size(), std::string(R"("attributes":{"POSITION":0,)") + attr + "}");
            if (std::string(attr).find("JOINTS") != std::string::npos) {
                const std::string acc = R"({"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}]})";
                bad.replace(bad.find(acc), acc.size(),
                            R"({"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"},)"
                            R"({"bufferView":0,"componentType":5126,"count":4,"type":"VEC2"}]})");
            }
            ModelData m;
            std::string err;
            CHECK(!ModelLoader::loadGLTF("bellek/tur.gltf", bad, m, err) && err.find("VEC4") != std::string::npos, bad_.what);
        }

        ModelData obj;
        const std::string text = "o Kare\nv -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
                                 "vn 0 1 0\nf 1/1/1 4/4/1 3/3/1 2/2/1\n";
        const bool objOk = ModelLoader::loadOBJ("bellek/kare.obj", text, obj, error);
        CHECK(objOk && obj.indices.size() == 6 && obj.vertices.size() >= 4, "OBJ: dörtgen yüz iki üçgene bölünür");
        CHECK(objOk && near(obj.bounds.min, glm::vec3(-1.f, 0.f, -1.f)) && near(obj.bounds.max, glm::vec3(1.f, 0.f, 1.f)),
              "OBJ: sınırlar");
        CHECK(ModelLoader::isModelFile("a/b/Karakter.GLB") && ModelLoader::isModelFile("x.obj") &&
                  !ModelLoader::isModelFile("x.png"),
              "model dosyası uzantıları");

        // Model dosyası diskte: MeshLibrary okur ve ışın testi düğüm dönüşümünü kullanır.
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_world3d_test";
        fs::create_directories(dir);
        const std::string path = (dir / "levha.gltf").generic_string();
        { std::FILE* f = std::fopen(path.c_str(), "wb"); if (f) { std::fwrite(gltf.data(), 1, gltf.size(), f); std::fclose(f); } }
        Scene scene("m");
        Entity e = scene.createEntity("Model");
        auto& mr = e.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        MeshQuery::Hit hit;
        CHECK(MeshQuery::raycast(scene.getRegistry(), { 0.f, 3.f, 5.f }, { 0.f, 0.f, -1.f }, hit) &&
                  hit.entity == e.getHandle() && near(hit.distance, 5.f, 1e-3f),
              "modelin düğümü 3 m yukarıda: ışın oraya değer");
        CHECK(!MeshQuery::raycast(scene.getRegistry(), { 0.f, 0.f, 5.f }, { 0.f, 0.f, -1.f }, hit),
              "düğüm kaymasının dışında değmez");
        fs::remove_all(dir);
    }

    TestHarness::section("[4b] 3D nesne ve 3D ses");
    {
        Scene scene("ses");
        auto& reg = scene.getRegistry();
        Entity body = scene.createEntity("Kutu");
        body.addComponent<RigidBody3DComponent>();
        Entity child = scene.createEntity("Çocuk");
        Hierarchy::setParent(reg, child.getHandle(), body.getHandle(), false);
        Entity sound = scene.createEntity("Meşale sesi");
        sound.addComponent<AudioSourceComponent>().positional = true;
        CHECK(Transform3D::uses3D(reg, body.getHandle()) && Transform3D::uses3D(reg, child.getHandle()),
              "yalnız 3D fiziği olan nesne (ve çocuğu) 3D sayılır");
        CHECK(!Transform3D::uses3D(reg, sound.getHandle()) && !AudioSource::is3D(scene, sound.getHandle()),
              "kamerasız sahnede yalnız Transform'lu ses 2D");
        Entity cam3 = scene.createEntity("Kamera 3D");
        cam3.addComponent<Camera3DComponent>().primary = true;
        CHECK(AudioSource::is3D(scene, sound.getHandle()), "yalnız 3D kameralı sahnede ses 3D çalar (metre)");
        Entity cam2 = scene.createEntity("Kamera");
        cam2.addComponent<CameraComponent>().primary = true;
        CHECK(!AudioSource::is3D(scene, sound.getHandle()) && AudioSource::is3D(scene, child.getHandle()),
              "2D kamera da varsa yalnız 3D nesnedeki ses 3D");
    }

    TestHarness::section("[5] 3D bileşenler ve ortam: kaydet / aç");
    {
        Scene scene("kayit");
        auto& env = scene.settings().environment3D;
        env.background = Background3D::Transparent;
        env.fog = true;
        env.fogDensity = 0.05f;
        env.toneMap = ToneMap3D::Linear;
        env.exposure = 1.4f;
        env.shadowSize = 4096;
        env.layer = 7;
        env.skyTop = { 0.1f, 0.2f, 0.3f };
        env.skyTexture = "Assets/Gok/aksam.png";
        env.skyRotation = -35.f;
        env.skyBrightness = 1.5f;
        env.skyLighting = true;
        env.localShadowSize = 1024;
        env.shadowCascades = 2;
        env.shadowFilter = 7;
        env.rayTracedShadows = true;
        env.ambientOcclusion = false;
        env.aoRadius = 1.25f;
        env.aoPower = 2.f;
        env.indirectLighting = true;
        env.probeCenter = { -2.f, 2.6f, 4.8f };
        env.probeSpacing = 1.25f;
        env.probeResolution = 12;
        env.indirectIntensity = 0.75f;
        env.antialias = Antialias3D::None;
        env.temporalScale = 73;
        env.temporalSharpness = 0.45f;
        env.temporalTargetFps = 120;
        env.temporalMinScale = 53;
        env.physicalSky = true;
        env.skyHaze = 3.5f;
        env.autoExposure = true;
        env.exposureMin = -2.5f;
        env.exposureMax = 5.f;
        env.exposureCompensation = 0.75f;
        env.adaptationSpeed = 3.f;
        env.bloom = true;
        env.bloomIntensity = 0.12f;
        env.bloomSpread = 0.55f;
        env.volumetricLight = true;
        env.volumetricIntensity = 2.5f;
        env.volumetricAnisotropy = -0.3f;
        env.volumetricDistance = 120.f;
        env.reflections = true;
        env.rayTracedReflections = true;
        env.reflectionDistance = 80.f;
        env.reflectionThickness = 0.5f;
        env.reflectionRoughness = 0.45f;
        Entity m = scene.createEntity("Mesh");
        auto& mr = m.addComponent<MeshRendererComponent>();
        mr.primitive = PrimitiveShape::Torus;
        mr.color = { 0.5f, 0.25f, 1.f, 0.5f };
        mr.alphaMode = AlphaMode3D::Blend;
        mr.metallic = 0.75f;
        mr.uvScale = { 4.f, 2.f };
        mr.waterStrength = 0.08f;
        mr.waterLength = 8.f;
        mr.waterDirection = -30.f;
        mr.waterSpeed = 1.5f;
        mr.castShadows = false;
        m.getComponent<TransformComponent>().rotation = { 10.f, 20.f, 30.f };
        Entity c = scene.createEntity("Kam");
        auto& cam = c.addComponent<Camera3DComponent>();
        cam.projection = Projection3D::Orthographic;
        cam.orthoSize = 14.f;
        cam.followTag = "Oyuncu";
        cam.followOffset = { 1.f, 5.f, 7.f };
        Entity l = scene.createEntity("Spot");
        auto& light = l.addComponent<Light3DComponent>();
        light.type = LightType3D::Spot;
        light.spotAngle = 22.f;
        light.range = 15.f;
        light.castShadows = true;
        Entity s = scene.createEntity("Ağaç");
        s.addComponent<SpriteComponent>();
        auto& s3 = s.addComponent<Sprite3DComponent>();
        s3.billboard = Billboard3D::AxisY;
        s3.pixelSize = 0.02f;

        std::string text;
        CHECK(SceneSerializer::serializeToString(scene, text), "3D sahne yazılır");
        Scene back("geri");
        CHECK(SceneSerializer::deserializeFromString(back, text), "3D sahne okunur");
        auto& br = back.getRegistry();
        CHECK(back.settings().environment3D == env, "3D ortamın bütün alanları korunur");
        bool meshOk = false, camOk = false, lightOk = false, spriteOk = false, rotOk = false;
        br.view<MeshRendererComponent, TransformComponent>().each([&](const MeshRendererComponent& b, const TransformComponent& t) {
            meshOk = b.primitive == PrimitiveShape::Torus && b.alphaMode == AlphaMode3D::Blend && near(b.metallic, 0.75f) &&
                     near(b.color.a, 0.5f) && near(b.uvScale.x, 4.f) && !b.castShadows &&
                     near(b.waterStrength, 0.08f) && near(b.waterLength, 8.f) &&
                     near(b.waterDirection, -30.f) && near(b.waterSpeed, 1.5f);
            rotOk = near(t.rotation, glm::vec3(10.f, 20.f, 30.f));
        });
        br.view<Camera3DComponent>().each([&](const Camera3DComponent& b) {
            camOk = b.projection == Projection3D::Orthographic && near(b.orthoSize, 14.f) && b.followTag == "Oyuncu" &&
                    near(b.followOffset, glm::vec3(1.f, 5.f, 7.f));
        });
        br.view<Light3DComponent>().each([&](const Light3DComponent& b) {
            lightOk = b.type == LightType3D::Spot && near(b.spotAngle, 22.f) && near(b.range, 15.f) && b.castShadows;
        });
        br.view<Sprite3DComponent>().each([&](const Sprite3DComponent& b) {
            spriteOk = b.billboard == Billboard3D::AxisY && near(b.pixelSize, 0.02f);
        });
        CHECK(meshOk && rotOk, "mesh çizici ve üç eksenli dönüşüm korunur");
        CHECK(camOk, "3D kamera (ortografik, takip) korunur");
        CHECK(lightOk, "3D ışık (spot) korunur");
        CHECK(spriteOk, "3D sprite korunur");

        // Varsayılan ortam yazılmaz; eski dosyalar (yeni alanlar yok) varsayılanla açılır.
        Scene plain("düz");
        CHECK(SceneSerializer::serializeToString(plain, text), "varsayılan sahne yazılır");
        CHECK(text.find("localSize") == std::string::npos && text.find("lighting") == std::string::npos,
              "varsayılan gök ve atlas ayarları dosyaya yazılmaz");
        CHECK(text.find("occlusion") == std::string::npos && text.find("antialias") == std::string::npos &&
                  text.find("cascades") == std::string::npos,
              "varsayılan ortam gölgesi, kenar yumuşatma ve kademe ayarları dosyaya yazılmaz");
        CHECK(text.find("physical") == std::string::npos && text.find("haze") == std::string::npos,
              "varsayılan fiziksel gök ayarları dosyaya yazılmaz");
        CHECK(text.find("autoExposure") == std::string::npos && text.find("bloom") == std::string::npos,
              "varsayılan HDR ayarları (otomatik pozlama, bloom) dosyaya yazılmaz");
        CHECK(text.find("volumetric") == std::string::npos, "varsayılan hacimsel ışık ayarları dosyaya yazılmaz");
        CHECK(text.find("reflections") == std::string::npos, "varsayılan ekran yansıması ayarları dosyaya yazılmaz");
        CHECK(text.find("temporal") == std::string::npos, "varsayılan TAA ölçeği ve keskinliği yazılmaz");
        CHECK(text.find("indirect") == std::string::npos && text.find("rayTracing") == std::string::npos,
              "eski sahnede ışık probları ve ışın izleme kapalı kalır");
        {
            Scene limits("Problar");
            const std::string json = R"({"name":"Problar","settings":{"environment3D":{
                "indirect":{"enabled":true,"resolution":10000,"spacing":0,"intensity":99},
                "reflections":{"enabled":true}}},"entities":[]})";
            CHECK(SceneSerializer::deserializeFromString(limits, json), "ışık probu ayarları okunur");
            const auto& t = limits.settings().environment3D;
            CHECK(t.indirectLighting && t.probeResolution == 24 && t.probeSpacing == 0.1f &&
                  t.indirectIntensity == 4.f && t.reflections && !t.rayTracedReflections,
                  "ışık probu sınırları uygulanır, eski yansıma ayarı SSR seçer");
        }
        {
            Scene limits("TAA");
            const std::string json = R"({"name":"TAA","settings":{"environment3D":{"antialias":"taa",
                "temporal":{"scale":5,"sharpness":20}}},"entities":[]})";
            CHECK(SceneSerializer::deserializeFromString(limits, json), "TAA ölçeği okunur");
            const auto& t = limits.settings().environment3D;
            CHECK(t.antialias == Antialias3D::TAA && t.temporalScale == 50 && t.temporalSharpness == 1.f,
                  "TAA kalite ayarlarının sınırları uygulanır");
        }
        {   // Eski dosya (yeni alanlar yok): ortam gölgesi, FXAA ve 4 kademe açık gelir.
            Scene old("eski");
            CHECK(SceneSerializer::deserializeFromString(old, text), "eski biçimli sahne okunur");
            const Environment3DSettings& o = old.settings().environment3D;
            CHECK(o.ambientOcclusion && o.antialias == Antialias3D::FXAA && o.shadowCascades == 4 && o.shadowFilter == 5,
                  "yeni 3D ayarları eski dosyada varsayılanla açılır");
            CHECK(!o.physicalSky && o.skyHaze == 1.f, "eski dosyada fiziksel gök kapalı, pus 1");
            CHECK(o.temporalScale == 100 && o.temporalSharpness == 0.f, "eski sahnede çözünürlük değişmez");
            CHECK(!o.autoExposure && !o.bloom, "eski dosyada otomatik pozlama ve bloom kapalı (LDR çizim)");
            CHECK(!o.volumetricLight && o.volumetricIntensity == 1.f && o.volumetricAnisotropy == 0.5f &&
                      o.volumetricDistance == 60.f,
                  "eski dosyada hacimsel ışık kapalı, ayarları varsayılan");
            CHECK(!o.reflections && o.reflectionDistance == 50.f && o.reflectionThickness == 0.25f &&
                      o.reflectionRoughness == 0.6f,
                  "eski dosyada ekran yansımaları kapalı, ayarları varsayılan");
        }
        {   // Aralık dışı ve sayı olmayan değerler kıstırılır ya da varsayılana döner.
            Scene bad("aralık");
            const std::string json = R"({"name": "aralık", "settings": {"environment3D": {"volumetric":
                {"enabled": true, "intensity": 100.0, "anisotropy": -5.0, "distance": 0.0}}}, "entities": []})";
            CHECK(SceneSerializer::deserializeFromString(bad, json), "aralık dışı hacimsel ayarlı sahne okunur");
            const Environment3DSettings& b = bad.settings().environment3D;
            CHECK(b.volumetricLight && b.volumetricIntensity == 16.f && b.volumetricAnisotropy == -0.9f &&
                      b.volumetricDistance == 1.f,
                  "hacimsel ışık güç, yönlülük ve uzaklığı geçerli aralığa kıstırılır");
            Scene badReflections("aralık 2");
            const std::string reflections = R"({"name": "aralık 2", "settings": {"environment3D": {"reflections":
                {"enabled": true, "distance": -4.0, "thickness": 1000.0, "roughness": 2.0}}}, "entities": []})";
            CHECK(SceneSerializer::deserializeFromString(badReflections, reflections),
                  "aralık dışı yansıma ayarlı sahne okunur");
            const Environment3DSettings& r = badReflections.settings().environment3D;
            CHECK(r.reflections && r.reflectionDistance == 0.1f && r.reflectionThickness == 100.f &&
                      r.reflectionRoughness == 1.f,
                  "yansıma uzaklığı, kalınlığı ve pürüzlülük sınırı geçerli aralığa kıstırılır");
        }
        {   // TAA: "taa" olarak yazılır, geri okunur; bilinmeyen ad şema hatasıdır.
            Scene taa("taa");
            taa.settings().environment3D.antialias = Antialias3D::TAA;
            std::string taaText;
            CHECK(SceneSerializer::serializeToString(taa, taaText) &&
                      taaText.find("\"antialias\"") != std::string::npos && taaText.find("\"taa\"") != std::string::npos,
                  "TAA \"taa\" adıyla yazılır");
            Scene taaBack("taa geri");
            CHECK(SceneSerializer::deserializeFromString(taaBack, taaText) &&
                      taaBack.settings().environment3D.antialias == Antialias3D::TAA,
                  "TAA geri okunur");
            Scene unknown("bilinmeyen");
            const std::string json = R"({"name": "bilinmeyen", "settings": {"environment3D": {"antialias": "msaa"}},
                "entities": []})";
            CHECK(!SceneSerializer::deserializeFromString(unknown, json), "bilinmeyen kenar yumuşatma adı reddedilir");
        }
        Environment3DSettings off;
        off.localShadowSize = 0;
        plain.settings().environment3D = off;
        CHECK(SceneSerializer::serializeToString(plain, text), "kapalı atlas yazılır");
        Scene offBack("geri2");
        CHECK(SceneSerializer::deserializeFromString(offBack, text) &&
                  offBack.settings().environment3D.localShadowSize == 0,
              "nokta/spot gölgesi kapalı (0) olarak korunur");
    }

    TestHarness::section("[5b] Gök panoraması: SH9 ışınımı");
    {
        // Tek renkli gök: her yönde ışınım göğün doğrusal rengidir.
        std::vector<unsigned char> gray(64 * 32 * 3, 128);
        const SkyPanorama::Irradiance flat = SkyPanorama::irradiance(gray.data(), 64, 32, 3);
        const float linear = std::pow(128.f / 255.f, 2.2f);
        bool uniform = true;
        const glm::vec3 dirs[] = { { 0.f, 1.f, 0.f }, { 0.f, -1.f, 0.f }, { 1.f, 0.f, 0.f }, { 0.f, 0.f, -1.f },
                                   glm::normalize(glm::vec3(1.f, 1.f, 1.f)) };
        for (const glm::vec3& n : dirs) uniform = uniform && near(SkyPanorama::evaluate(flat, n), glm::vec3(linear), 0.01f);
        CHECK(uniform, "tek renkli gök her yönde aynı ışınımı verir");
        // Üst yarı beyaz, alt yarı siyah (satır 0 = resmin altı).
        std::vector<unsigned char> half(128 * 64, 0);
        for (int y = 32; y < 64; ++y)
            for (int x = 0; x < 128; ++x) half[static_cast<size_t>(y) * 128 + x] = 255;
        const SkyPanorama::Irradiance sh = SkyPanorama::irradiance(half.data(), 128, 64, 1);
        const float up = SkyPanorama::evaluate(sh, { 0.f, 1.f, 0.f }).r;
        const float side = SkyPanorama::evaluate(sh, { 1.f, 0.f, 0.f }).r;
        const float down = SkyPanorama::evaluate(sh, { 0.f, -1.f, 0.f }).r;
        std::printf("    yarım gök ışınımı: yukarı %.3f, yan %.3f, aşağı %.3f\n", up, side, down);
        CHECK(std::abs(up - 1.f) < 0.08f && std::abs(side - 0.5f) < 0.02f && std::abs(down) < 0.08f,
              "yarım gök: yukarı ~1, yan 1/2, aşağı ~0 (kosinüs evrişimi)");
        // Yön ↔ panorama UV: -Z ortada (u = 0.5), +X u = 0.75, tepe v = 1.
        CHECK(near(SkyPanorama::direction(0.5f, 0.5f), glm::vec3(0.f, 0.f, -1.f), 1e-4f) &&
                  near(SkyPanorama::direction(0.75f, 0.5f), glm::vec3(1.f, 0.f, 0.f), 1e-4f) &&
                  near(SkyPanorama::direction(0.3f, 1.f), glm::vec3(0.f, 1.f, 0.f), 1e-4f),
              "panorama yönleri shader'daki panoramaUV ile aynı");
    }

    TestHarness::section("[5c] Fiziksel gök: atmosfer saçılması");
    {
        auto lum = [](const glm::vec3& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
        // Güneş -Z'de; az: güneşten yatay açı (derece), el: yükseklik.
        auto dirAt = [](float elDeg, float azDeg) {
            const float e = glm::radians(elDeg), a = glm::radians(azDeg);
            return glm::vec3(std::cos(e) * std::sin(a), std::sin(e), -std::cos(e) * std::cos(a));
        };
        PhysicalSky::Settings s;
        s.radiance = PhysicalSky::radianceForSun(1.f, 1.f);
        std::printf("    sahne çarpanı (güneş şiddeti 1): %.3f\n", s.radiance);
        CHECK(s.radiance > 3.2f && s.radiance < 4.f, "gök, güneşin şiddetine bağlı: π / tepedeki geçirgenlik");

        s.sunElevation = glm::radians(60.f);
        const glm::vec3 noonZenith = PhysicalSky::skyRadiance(s, { 0.f, 1.f, 0.f });
        const glm::vec3 noonHorizon = PhysicalSky::skyRadiance(s, dirAt(2.f, 90.f));
        std::printf("    öğlen: tepe (%.4f %.4f %.4f), ufuk (%.4f %.4f %.4f)\n", noonZenith.r, noonZenith.g, noonZenith.b,
                    noonHorizon.r, noonHorizon.g, noonHorizon.b);
        CHECK(noonZenith.b > noonZenith.g && noonZenith.g > noonZenith.r, "öğlen gök tepede mavi (Rayleigh)");
        CHECK(lum(noonHorizon) > 2.f * lum(noonZenith) && noonHorizon.b / noonHorizon.r < noonZenith.b / noonZenith.r,
              "ufuk tepeden aydınlık ve daha beyaz");

        s.sunElevation = glm::radians(2.f);
        const glm::vec3 sunset = PhysicalSky::skyRadiance(s, dirAt(3.f, 0.f));
        const glm::vec3 sunsetAway = PhysicalSky::skyRadiance(s, dirAt(3.f, 180.f));
        CHECK(sunset.r > 1.5f * sunset.b && lum(sunset) > lum(sunsetAway),
              "gün batımında güneş tarafındaki ufuk turuncu ve karşı taraftan parlak");
        s.haze = 6.f;
        const glm::vec3 hazySunset = PhysicalSky::skyRadiance(s, dirAt(3.f, 0.f));
        CHECK(lum(hazySunset) > lum(sunset), "pus, güneşin çevresindeki parlamayı artırır (Mie)");
        s.haze = 1.f;

        const glm::vec3 tintNoon = PhysicalSky::sunTint(glm::radians(90.f), 1.f);
        const glm::vec3 tintLow = PhysicalSky::sunTint(glm::radians(5.f), 1.f);
        const glm::vec3 tintNight = PhysicalSky::sunTint(glm::radians(-5.f), 1.f);
        std::printf("    güneş rengi: tepe (%.3f %.3f %.3f), 5° (%.3f %.3f %.3f)\n", tintNoon.r, tintNoon.g, tintNoon.b,
                    tintLow.r, tintLow.g, tintLow.b);
        CHECK(near(tintNoon, glm::vec3(1.f), 1e-3f), "güneş tepedeyken ışığı değişmez");
        CHECK(tintLow.r > tintLow.g && tintLow.g > tintLow.b && tintLow.r < 1.f && tintLow.b < 0.25f,
              "alçak güneşin ışığı turuncu ve zayıf");
        CHECK(tintNight == glm::vec3(0.f), "ufkun altındaki güneş ışık vermez");

        s.sunElevation = glm::radians(-3.f);
        const float twilight = lum(PhysicalSky::skyRadiance(s, { 0.f, 1.f, 0.f }));
        s.sunElevation = glm::radians(-20.f);
        const float night = lum(PhysicalSky::skyRadiance(s, { 0.f, 1.f, 0.f }));
        std::printf("    tepe parlaklığı: öğlen %.5f, -3° %.6f, -20° %.6f\n", lum(noonZenith), twilight, night);
        CHECK(night < 0.01f * lum(noonZenith) && night > 0.f, "gece gök karanlık (ama tam siyah değil)");
        CHECK(twilight > 4.f * night, "alacakaranlık (çoklu saçılma) geceden aydınlık");

        // Panorama: satır 0 = alt, güneş ortada (u = 0.5), yatayda simetrik.
        s.sunElevation = glm::radians(4.f);
        std::vector<unsigned char> rgba;
        std::vector<glm::vec3> radiance;
        PhysicalSky::panorama(s, 64, 32, rgba, &radiance);
        CHECK(rgba.size() == 64u * 32u * 4u && radiance.size() == 64u * 32u, "panorama boyutu");
        auto px = [&](int x, int y) { return radiance[static_cast<size_t>(y) * 64 + x]; };
        bool symmetric = true;
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) symmetric = symmetric && px(x, y) == px(63 - x, y);
        CHECK(symmetric, "panorama güneşin düzlemine göre simetrik");
        CHECK(lum(px(32, 16)) > lum(px(0, 16)) && px(32, 16).r > px(0, 16).r,
              "ufukta güneşin yönü (panoramanın ortası) karşı yönden parlak ve sıcak");
        CHECK(lum(px(10, 1)) < lum(px(10, 30)), "yer (alt satırlar) gökten karanlık");
        const SkyPanorama::Irradiance sh = SkyPanorama::irradiance(radiance.data(), 64, 32);
        const glm::vec3 up = SkyPanorama::evaluate(sh, { 0.f, 1.f, 0.f });
        const glm::vec3 down = SkyPanorama::evaluate(sh, { 0.f, -1.f, 0.f });
        CHECK(lum(up) > lum(down) && up.b > up.r, "gökten gelen ışık yukarıdan ve mavimsi");
        // Ekran rengi: mesh3d.frag'in pozlama + ACES + 1/2.2 dönüşümü.
        const float aces = (0.18f * (2.51f * 0.18f + 0.03f)) / (0.18f * (2.43f * 0.18f + 0.59f) + 0.14f);
        CHECK(near(PhysicalSky::toDisplay(glm::vec3(0.09f), { 0.f, 1.f, glm::vec3(0.f), 1.f, 2.f, true }),
                   glm::vec3(std::pow(aces, 1.f / 2.2f)), 1e-4f),
              "ekran rengi sahnenin pozlaması ve ton eşlemesiyle aynı");
    }

    TestHarness::section("[5d] 3D parçacıklar");
    {
        Scene scene("parcacik");
        auto& reg = scene.getRegistry();
        Entity e = scene.createEntity("Ates");
        e.getComponent<TransformComponent>().position = { 2.f, 1.f, -3.f };
        auto& p = e.addComponent<ParticleEmitter3DComponent>();
        p.rate = 100.f;
        p.maxParticles = 50;
        p.lifeMin = p.lifeMax = 1.f;
        p.spread = 0.f;
        p.speedMin = p.speedMax = 2.f;
        p.gravity = glm::vec3(0.f);
        Particles3D::update(scene, 0.1f);
        CHECK(p.pool.size() == 10, "sıklık × süre kadar doğar (100/sn × 0.1 sn = 10)");
        bool upward = true;
        for (const auto& q : p.pool)
            upward = upward && near(glm::normalize(q.vel), glm::vec3(0.f, 1.f, 0.f), 1e-4f) && near(glm::length(q.vel), 2.f);
        CHECK(upward, "saçılma 0: hepsi yön boyunca, hız aralığında");
        CHECK(near(p.pool.front().pos, glm::vec3(2.f, 1.2f, -3.f), 1e-3f), "dünyada: yayıcının yerinden doğup ilerler");
        for (int i = 0; i < 5; ++i) Particles3D::update(scene, 0.1f);   // 0.6 sn: henüz ölen yok
        CHECK(p.pool.size() == 50 && Particles3D::aliveCount(reg) == 50, "havuz en çok sayıda durur");
        p.emitting = false;
        for (int i = 0; i < 12; ++i) Particles3D::update(scene, 0.1f);
        CHECK(p.pool.empty(), "yayma kapanınca ömrünü dolduran söner");

        // Yön nesneyle döner; yerçekimi ve sönüm.
        e.getComponent<TransformComponent>().rotation = { 0.f, 0.f, -90.f };   // +Y → +X
        p.gravity = { 0.f, -10.f, 0.f };
        CHECK(Particles3D::burst(reg, e.getHandle(), 5) == 5, "patlama istenen sayıda doğurur");
        CHECK(near(glm::normalize(p.pool.front().vel), glm::vec3(1.f, 0.f, 0.f), 1e-4f), "yön nesnenin açısıyla döner");
        Particles3D::update(scene, 0.1f);
        CHECK(near(p.pool.front().vel, glm::vec3(2.f, -1.f, 0.f), 1e-4f), "yerçekimi hıza eklenir");
        p.drag = 1.f;
        const glm::vec3 before = p.pool.front().vel;
        Particles3D::update(scene, 0.1f);
        CHECK(near(p.pool.front().vel, (before + glm::vec3(0.f, -1.f, 0.f)) * std::exp(-0.1f), 1e-4f), "sönüm üstel azaltır");
        CHECK(Particles3D::burst(reg, e.getHandle()) == 45, "sayısız patlama havuzu doldurur");

        // Saçılma 180: her yöne; küre şekli yarıçap içinde.
        p.pool.clear();
        p.spread = 180.f;
        p.shape = EmitShape3D::Sphere;
        p.radius = 0.5f;
        p.maxParticles = 400;
        e.getComponent<TransformComponent>().rotation = glm::vec3(0.f);
        Particles3D::burst(reg, e.getHandle(), 400);
        int down = 0;
        bool inside = true;
        for (const auto& q : p.pool) {
            down += q.vel.y < 0.f ? 1 : 0;
            inside = inside && glm::length(q.pos - glm::vec3(2.f, 1.f, -3.f)) <= 0.5f + 1e-4f;
        }
        CHECK(down > 120 && down < 280, "saçılma 180: aşağı da gider");
        CHECK(inside, "küre: doğum yeri yarıçap içinde");

        // Yerel uzay: parçacıklar yayıcıyla taşınır (konum yayıcıya göre).
        p.pool.clear();
        p.shape = EmitShape3D::Point;
        p.spread = 0.f;
        p.worldSpace = false;
        p.gravity = glm::vec3(0.f);
        p.drag = 0.f;
        Particles3D::burst(reg, e.getHandle(), 1);
        CHECK(near(p.pool.front().pos, glm::vec3(0.f), 1e-5f), "yerel uzayda doğum noktası 0");

        // Kapalı/düzenleme: önizleme kapalıyken düzenleme modunda ilerlemez.
        p.preview = false;
        const glm::vec3 still = p.pool.front().pos;
        Particles3D::update(scene, 0.1f, /*onlyPreview=*/true);
        CHECK(near(p.pool.front().pos, still), "önizleme kapalı: düzenlerken durur");

        // Bitince sil: yayma kapalı + son parçacık söndü → nesne silinir.
        Entity once = scene.createEntity("Patlama");
        auto& b = once.addComponent<ParticleEmitter3DComponent>();
        b.emitting = false;
        b.autoDestroy = true;
        b.lifeMin = b.lifeMax = 0.2f;
        Particles3D::update(scene, 0.1f);
        CHECK(reg.valid(once.getHandle()), "hiç yaymamış yayıcı silinmez");
        Particles3D::burst(reg, once.getHandle(), 8);
        Particles3D::update(scene, 0.1f);
        CHECK(reg.valid(once.getHandle()), "parçacık yaşarken durur");
        Particles3D::update(scene, 0.15f);
        CHECK(!reg.valid(once.getHandle()), "son parçacık sönünce nesne silinir");

        // Kayıt: alanlar gidip gelir, havuz kaydedilmez.
        p.texturePath = "assets/kivilcim.png";
        p.shape = EmitShape3D::Box;
        p.boxSize = { 1.f, 2.f, 3.f };
        std::string json;
        CHECK(SceneSerializer::serializeToString(scene, json), "parçacıklı sahne kaydedilir");
        Scene back("geri");
        CHECK(SceneSerializer::deserializeFromString(back, json), "parçacıklı sahne yüklenir");
        bool found = false;
        back.getRegistry().view<ParticleEmitter3DComponent>().each([&](const ParticleEmitter3DComponent& q) {
            found = q.shape == EmitShape3D::Box && near(q.boxSize, { 1.f, 2.f, 3.f }) && q.texturePath == p.texturePath &&
                    !q.worldSpace && !q.preview && q.maxParticles == 400 && q.pool.empty();
        });
        CHECK(found, "3D yayıcı alanları kaydedilip yüklenir (havuz değil)");
    }

    TestHarness::section("[6] 3D kamera takibi");
    {
        Scene scene("takip");
        auto& reg = scene.getRegistry();
        Entity target = cube(scene, "Oyuncu", { 4.f, 0.f, -2.f });
        Entity c = scene.createEntity("Kamera");
        auto& cam = c.addComponent<Camera3DComponent>();
        cam.followTag = "Oyuncu";
        cam.followOffset = { 0.f, 3.f, 6.f };
        cam.followSmoothing = 0.f;
        cam.lookAtTarget = true;
        scene.updateCameras3D(1.f / 60.f);
        const glm::vec3 eye = Transform3D::worldPosition(reg, c.getHandle());
        CHECK(near(eye, glm::vec3(4.f, 3.f, 4.f), 1e-3f), "yumuşatmasız takip: kamera hedef + uzaklıkta");
        CHECK(near(Transform3D::forward(reg, c.getHandle()), glm::normalize(glm::vec3(4.f, 0.f, -2.f) - eye), 1e-3f),
              "kamera hedefe bakar");
        cam.followSmoothing = 0.5f;
        target.getComponent<TransformComponent>().position = { 10.f, 0.f, -2.f };
        scene.updateCameras3D(1.f / 60.f);
        const float x = Transform3D::worldPosition(reg, c.getHandle()).x;
        CHECK(x > 4.f && x < 10.f, "yumuşatmalı takip hedefe doğru ilerler ama bir karede varmaz");
        CHECK(scene.getPrimaryCamera3D() == c.getHandle() && scene.hasCamera(), "birincil 3D kamera bulunur");
    }

    MeshLibrary::shutdown();
    return TestHarness::finish("World3D");
}

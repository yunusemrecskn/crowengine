// ══════════════════════════════════════════════════════════════════════════
//  test_kristal3d.cpp — Kristal Vadisi (3D örnek) uçtan uca (pencere GEREKTİRMEZ)
//
//  Örneğin script'leri bu teste derlenir (templates/kristal3d/Scripts). Oyun
//  klavye olaylarıyla oynanır: kameraya göre yürüme ve dönme, zıplama
//  yüksekliği, merdiven, rampa, asansörle kuleye çıkma, sandık itme, kristal
//  toplama ve skor, dünyadan düşünce başa dönme. Robotun animasyonları
//  (Bekle, Koş, Zıpla, Düş, Sevin) ve eline bağlı kristal parçası da
//  denetlenir. Proje kökünde çalışır (ctest WORKING_DIRECTORY).
// ══════════════════════════════════════════════════════════════════════════
#include <Engine.h>
#include "TestHarness.h"
#include "Runtime/DefaultSystems.h"
#include "Scene/ProjectSettings.h"
#include "Scene/Transform3D.h"
#include <SDL2/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr float kDt = 1.f / 60.f;

void key(SDL_Keycode k, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.keysym.sym = k;
    e.key.repeat = 0;
    Input::processEvent(e);
}

// n kare oynar. İlk karede `down` tuşlarına basılır, `up` tuşları bırakılır.
void step(int n = 1, std::vector<SDL_Keycode> down = {}, std::vector<SDL_Keycode> up = {}) {
    for (int i = 0; i < n; ++i) {
        Input::beginFrame();
        if (i == 0) {
            for (SDL_Keycode k : up) key(k, false);
            for (SDL_Keycode k : down) key(k, true);
        }
        if (Scene* scene = SceneManager::getCurrent()) {
            UI::layout(scene->getRegistry(), { 1280.f, 720.f }, 1.f);
            scene->onUpdate(kDt);
        }
        SceneManager::update(kDt);
        SceneManager::processPending();
    }
}
// Tuşu `frames` kare basılı tutar, sonra bırakır.
void hold(SDL_Keycode k, int frames) {
    step(1, { k });
    step(frames - 1);
    step(1, {}, { k });
}

Scene& scene() { return *SceneManager::getCurrent(); }
entt::registry& reg() { return scene().getRegistry(); }
entt::entity find(const char* tag) { return scene().findByTag(tag); }
entt::entity player() { return find("Oyuncu"); }
glm::vec3 pos(entt::entity e) { return Transform3D::worldPosition(reg(), e); }
CharacterBody3DComponent& body() { return reg().get<CharacterBody3DComponent>(player()); }
bool onFloor() { return body().onFloor; }
void teleport(const glm::vec3& p) {
    Transform3D::setWorldPosition(reg(), player(), p);
    body().velocity = glm::vec3(0.f);
}
void settle(int maxFrames = 120) {
    step(2);
    for (int i = 0; i < maxFrames && !onFloor(); ++i) step();
    step(2);
}
// Oyuncuyu bir yere koyar ve takip kamerasının yetişmesini bekler: tuşlar
// kameraya göre yürüttüğü için kamera eski yerinde kalırsa yön sapar.
void place(const glm::vec3& p) {
    teleport(p);
    settle();
    step(90);
}
std::string uiText(const char* tag) {
    const entt::entity e = find(tag);
    const auto* l = e != entt::null ? reg().try_get<UILabelComponent>(e) : nullptr;
    return l ? l->text : std::string();
}
int crystalsLeft() { return static_cast<int>(scene().findAllInGroup("kristal").size()); }
float yawOf(entt::entity e) {
    const float y = reg().get<TransformComponent>(e).rotation.y;
    return std::fmod(std::fmod(y, 360.f) + 540.f, 360.f) - 180.f;   // (-180, 180]
}
bool near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }
entt::entity robot() { return find("Robot"); }
// Robotun istenen klibi (Model Animasyonu).
std::string anim() {
    const auto* a = robot() != entt::null ? reg().try_get<Animator3DComponent>(robot()) : nullptr;
    return a ? a->clip : std::string();
}
// Sağ elin (El.R kemiğine bağlı nesne) oyuncuya göre konumu.
glm::vec3 handOffset() { return pos(find("Sağ El")) - pos(player()); }

} // namespace

int main() {
    Runtime::useDefaultSystems();
    const TestHarness::Init harness("Kristal Vadisi uçtan uca");
    InputMap::load("input.json");
    InputMap::setupDefaults();

    std::printf("\n[1] Sahne\n");
    CHECK(ProjectSettings::resolveStartScene(".") == "Vadi.json", "başlangıç sahnesi Vadi'dir");
    SceneManager::loadScene("Vadi.json");
    SceneManager::processPending();
    step(2);
    CHECK(SceneManager::getCurrent() && scene().getName() == "Vadi", "Vadi açılır");
    CHECK(player() != entt::null && reg().all_of<CharacterBody3DComponent>(player()), "oyuncu ve karakter gövdesi var");
    CHECK(crystalsLeft() == 5, "beş kristal var");
    CHECK(uiText("Skor") == "Kristal: 0 / 5", "skor 0 / 5 yazar");
    CHECK(uiText("Mesaj").empty(), "başta mesaj yok");
    settle();
    CHECK(onFloor() && near(pos(player()).y, 1.f, 0.05f), "oyuncu zemine iner (merkez ~1 m)");

    std::printf("\n[1b] Robot: model, animasyon, kemiğe bağlı el\n");
    {
        CHECK(robot() != entt::null && Animation3D::clips(reg(), robot()).size() == 6 &&
                  Animation3D::bones(reg(), robot()).size() >= 14,
              "robot modeli okunur: 6 klip, 14 kemik");
        CHECK(near(pos(robot()).y, 0.f, 0.05f), "robotun ayakları zeminde");
        CHECK(anim() == "Bekle" && Animation3D::pose(reg(), robot()) != nullptr, "dururken Bekle oynar");
        glm::mat4 bone(1.f);
        const bool hasBone = Animation3D::boneWorld(reg(), robot(), "El.R", bone);
        CHECK(hasBone && glm::length(pos(find("Sağ El")) - glm::vec3(bone[3])) < 1e-3f,
              "sağ el nesnesi El.R kemiğini izler");
        CHECK(handOffset().x > 0.2f, "kristal parçası robotun sağ elinde (-Z'ye bakarken +X)");
    }

    std::printf("\n[2] Kameraya göre yürüme ve dönme\n");
    {
        const glm::vec3 p0 = pos(player());
        step(1, { SDLK_w });   // hold(SDLK_w, 60) ile aynı: arada animasyon denetlenir
        step(29);
        const std::string running = anim();
        const glm::vec3 h0 = handOffset();
        step(9);
        const glm::vec3 h1 = handOffset();
        step(21);
        step(1, {}, { SDLK_w });
        const glm::vec3 p1 = pos(player());
        CHECK(running == "Koş", "yürürken Koş oynar (tam hızda)");
        CHECK(glm::length(h1 - h0) > 0.05f, "koşarken el kemikle birlikte sallanır");
        std::printf("      W 1 sn: dz %.2f m, dx %.2f m\n", p1.z - p0.z, p1.x - p0.x);
        CHECK(p1.z - p0.z < -5.f && std::fabs(p1.x - p0.x) < 0.3f, "W kameradan uzağa (-Z) ~6 m yürütür");
        CHECK(near(yawOf(player()), 0.f, 2.f), "oyuncu yürüdüğü yöne (-Z) döner");
        settle();
        const glm::vec3 p2 = pos(player());
        hold(SDLK_d, 30);
        const glm::vec3 p3 = pos(player());
        CHECK(p3.x - p2.x > 2.5f && std::fabs(p3.z - p2.z) < 0.3f, "D sağa (+X) yürütür");
        std::printf("      sağa dönüş açısı %.1f derece\n", yawOf(player()));
        CHECK(near(yawOf(player()), -90.f, 10.f), "oyuncu sağa (kameraya göre) döner");
        step(10);
        const glm::vec3 p4 = pos(player());
        step(10);
        CHECK(glm::length(pos(player()) - p4) < 0.01f, "tuş bırakılınca durur");
        CHECK(anim() == "Bekle", "durunca Bekle'ye döner");
    }

    std::printf("\n[3] Zıplama\n");
    {
        place({ 0.f, 1.f, 8.f });
        const float y0 = pos(player()).y;
        float top = y0;
        bool rose = false, fell = false;
        step(1, { SDLK_SPACE });
        for (int i = 0; i < 90; ++i) {
            step(1, {}, i == 0 ? std::vector<SDL_Keycode>{ SDLK_SPACE } : std::vector<SDL_Keycode>{});
            top = std::max(top, pos(player()).y);
            rose = rose || anim() == "Zıpla";
            fell = fell || (rose && anim() == "Düş");
            if (i > 5 && onFloor()) break;
        }
        CHECK(rose && fell, "havada önce Zıpla, tepeden sonra Düş oynar");
        std::printf("      zıplama yüksekliği %.2f m\n", top - y0);
        CHECK(top - y0 > 1.9f && top - y0 < 2.4f, "zıplama ~2,15 m (v²/2g)");
        CHECK(onFloor() && near(pos(player()).y, y0, 0.05f), "zıpladıktan sonra yere iner");
    }

    std::printf("\n[4] Merdiven → teras kristali\n");
    {
        place({ 2.f, 1.f, -6.f });
        hold(SDLK_d, 110);   // ~11 m: teras 10,5-14,5 arasında
        settle();
        const glm::vec3 p = pos(player());
        std::printf("      merdiven sonrası (%.2f, %.2f, %.2f)\n", p.x, p.y, p.z);
        CHECK(p.x > 11.f && near(p.y, 2.5f, 0.08f), "altı basamak çıkılır, terasa varılır (zemin 1,5 m)");
        CHECK(crystalsLeft() == 4 && uiText("Skor") == "Kristal: 1 / 5", "teras kristali toplanır, skor 1 / 5");
    }

    std::printf("\n[5] Rampa → tepe kristali\n");
    {
        place({ 0.f, 1.f, 4.f });
        hold(SDLK_a, 105);   // ~10 m: tepe -11,9 ile -7,9 arasında
        settle();
        const glm::vec3 p = pos(player());
        std::printf("      rampa sonrası (%.2f, %.2f, %.2f)\n", p.x, p.y, p.z);
        CHECK(p.x < -8.f && near(p.y, 2.55f, 0.08f), "15 derecelik rampa çıkılır, tepeye varılır (zemin 1,55 m)");
        CHECK(crystalsLeft() == 3 && uiText("Skor") == "Kristal: 2 / 5", "tepe kristali toplanır, skor 2 / 5");
    }

    std::printf("\n[6] Asansör → kule kristali\n");
    {
        const entt::entity lift = find("Asansör");
        CHECK(lift != entt::null, "asansör var");
        // Asansörün altta olduğu anı bekle, oyuncuyu üstüne koy.
        for (int i = 0; i < 600 && pos(lift).y > 0.11f; ++i) step();
        teleport({ 0.f, 1.3f, -14.8f });
        settle(30);
        float top = pos(player()).y;
        bool stayedOn = true;
        for (int i = 0; i < 600 && pos(lift).y < 2.84f; ++i) {
            step();
            top = std::max(top, pos(player()).y);
            const glm::vec3 p = pos(player());
            stayedOn = stayedOn && std::fabs(p.x) < 1.5f && std::fabs(p.z + 14.8f) < 1.5f;
        }
        step(10);
        std::printf("      asansör üstte: oyuncu y %.2f\n", pos(player()).y);
        CHECK(stayedOn && near(pos(player()).y, 4.f, 0.08f), "asansör oyuncuyu kule yüksekliğine (3 m) taşır");
        hold(SDLK_w, 40);
        settle();
        const glm::vec3 p = pos(player());
        CHECK(p.z < -16.5f && near(p.y, 4.f, 0.08f), "asansörden kuleye geçilir");
        CHECK(crystalsLeft() == 2 && uiText("Skor") == "Kristal: 3 / 5", "kule kristali toplanır, skor 3 / 5");
    }

    std::printf("\n[7] Sandık itme\n");
    {
        const entt::entity crate = find("Sandık 5");
        CHECK(crate != entt::null, "sandık var");
        const glm::vec3 c0 = pos(crate);
        place({ c0.x, 1.f, c0.z + 2.f });
        hold(SDLK_w, 60);
        step(60);
        const glm::vec3 c1 = pos(crate);
        std::printf("      sandık dz %.2f m, y %.2f m\n", c1.z - c0.z, c1.y);
        CHECK(c1.z - c0.z < -1.f, "oyuncu sandığı iter");
        CHECK(c1.y > 0.35f && c1.y < 0.7f, "itilen sandık zeminde kalır (devrilse de batmaz, uçmaz)");
    }

    std::printf("\n[8] Son kristaller ve mesaj\n");
    {
        place({ -6.f, 1.f, -8.f });
        hold(SDLK_w, 30);
        CHECK(crystalsLeft() == 1, "dördüncü kristal toplanır");
        CHECK(uiText("Mesaj").empty(), "son kristale kadar mesaj yok");
        place({ 7.f, 1.f, 9.f });
        hold(SDLK_w, 30);
        CHECK(crystalsLeft() == 0 && uiText("Skor") == "Kristal: 5 / 5", "beşinci kristal toplanır, skor 5 / 5");
        CHECK(uiText("Mesaj") == "Bütün kristalleri topladın!", "hepsi bitince mesaj yazılır");
        CHECK(find("Kristal 1") == entt::null && find("Kristal 5") == entt::null, "toplanan kristaller silinir");
        step(30);
        CHECK(anim() == "Sevin", "hepsi toplanınca dururken Sevin oynar");
    }

    std::printf("\n[9] Dünyadan düşünce başa dönme\n");
    {
        teleport({ 40.f, 1.f, 40.f });   // zeminin dışı
        for (int i = 0; i < 240 && pos(player()).y > 0.f; ++i) step();
        step(120);
        settle();
        const glm::vec3 p = pos(player());
        CHECK(glm::length(glm::vec2(p.x, p.z) - glm::vec2(0.f, 5.f)) < 0.1f && near(p.y, 1.f, 0.05f) && onFloor(),
              "düşen oyuncu başlangıç noktasına döner");
    }

    SceneManager::clear();
    SceneManager::processPending();
    return TestHarness::finish("Kristal Vadisi uçtan uca");
}

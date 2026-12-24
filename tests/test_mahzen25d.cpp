// ══════════════════════════════════════════════════════════════════════════
//  test_mahzen25d.cpp — Fener Mahzeni (2.5D örnek) uçtan uca (pencere GEREKTİRMEZ)
//
//  Örneğin script'leri bu teste derlenir (templates/mahzen25d/Scripts). Oyun
//  klavye olaylarıyla oynanır: eğik ortografik kameraya göre yürüme, sprite'ın
//  yönü ve klipleri, duvar, zıplama, basamaktan kürsüye çıkma, meşale yakma
//  ve kayıt noktası, kıvılcım toplama, böceğin can götürmesi ve dokunulmazlık,
//  gölgenin ışığa girememesi, kapının açılması, çıkış, canlar bitince
//  boşlukla baştan başlama. Proje kökünde çalışır (ctest WORKING_DIRECTORY).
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
// Tuşları `frames` kare basılı tutar, sonra bırakır.
void hold(std::vector<SDL_Keycode> keys, int frames) {
    step(1, keys);
    step(frames - 1);
    step(1, {}, keys);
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
std::string uiText(const char* tag) {
    const entt::entity e = find(tag);
    const auto* l = e != entt::null ? reg().try_get<UILabelComponent>(e) : nullptr;
    return l ? l->text : std::string();
}
int sparksLeft() { return static_cast<int>(scene().findAllInGroup("kivilcim").size()); }
bool lit(const char* torch) {
    const entt::entity t = find(torch);
    return t != entt::null && scene().isInGroup(t, "yanan");
}
// Ebeveynin bu addaki doğrudan çocuğu.
entt::entity child(entt::entity parent, const char* name) {
    for (entt::entity c : Hierarchy::children(reg(), parent)) {
        const auto* tag = reg().try_get<TagComponent>(c);
        if (tag && tag->name == name) return c;
    }
    return entt::null;
}
entt::entity look() { return find("Görsel"); }
std::string clip() { return reg().get<SpriteAnimationComponent>(look()).clip; }
bool flipped() { return reg().get<SpriteComponent>(look()).flipX; }
float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
bool near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

void open() {
    SceneManager::loadScene("Mahzen.json");
    SceneManager::processPending();
    step(2);
    settle();
}

} // namespace

int main() {
    Runtime::useDefaultSystems();
    const TestHarness::Init harness("Fener Mahzeni uçtan uca");
    InputMap::load("input.json");
    InputMap::setupDefaults();

    std::printf("\n[1] Sahne\n");
    CHECK(ProjectSettings::resolveStartScene(".") == "Mahzen.json", "başlangıç sahnesi Mahzen'dir");
    open();
    CHECK(SceneManager::getCurrent() && scene().getName() == "Mahzen", "Mahzen açılır");
    CHECK(player() != entt::null && reg().all_of<CharacterBody3DComponent>(player()), "oyuncu ve karakter gövdesi var");
    CHECK(sparksLeft() == 6 && scene().findAllInGroup("mesale").size() == 6 && scene().findAllInGroup("yanan").empty(),
          "altı kıvılcım, altı sönük meşale");
    CHECK(uiText("Skor") == "Kıvılcım: 0 / 6" && uiText("Can") == "Can: 3", "gösterge 0 / 6 ve 3 can yazar");
    const entt::entity cam = scene().getPrimaryCamera3D();
    CHECK(cam != entt::null && reg().get<Camera3DComponent>(cam).projection == Projection3D::Orthographic,
          "kamera eğik ortografik");
    CHECK(reg().all_of<Sprite3DComponent>(look()) &&
              reg().get<Sprite3DComponent>(look()).billboard == Billboard3D::AxisY,
          "oyuncu kameraya dönen sprite (Sprite 3D, Y ekseni)");
    CHECK(onFloor() && near(pos(player()).y, 0.6f, 0.05f), "oyuncu zemine iner (merkez 0,6 m)");

    std::printf("\n[2] Kameraya göre yürüme, sprite yönü ve klipler\n");
    {
        const glm::vec3 p0 = pos(player());
        step(1, { SDLK_w });
        step(18);
        const std::string running = clip();
        step(1, {}, { SDLK_w });
        const glm::vec3 p1 = pos(player());
        std::printf("      W: dx %.2f, dz %.2f\n", p1.x - p0.x, p1.z - p0.z);
        CHECK(p1.x - p0.x < -0.9f && p1.z - p0.z < -0.9f && near(p1.x - p0.x, p1.z - p0.z, 0.1f),
              "W ekranın yukarısına (-X -Z köşegeni) yürütür");
        CHECK(running == "kos", "yürürken kos klibi");
        step(5);
        CHECK(clip() == "dur", "durunca dur klibi");
        hold({ SDLK_d }, 15);
        const glm::vec3 p2 = pos(player());
        CHECK(p2.x - p1.x > 0.6f && p2.z - p1.z < -0.6f, "D ekranın sağına (+X -Z) yürütür");
        CHECK(!flipped(), "sağa giderken sprite çevrilmez");
        hold({ SDLK_a }, 15);
        CHECK(flipped(), "sola giderken sprite yatay çevrilir");
        hold({ SDLK_w }, 120);
        const glm::vec3 p3 = pos(player());
        std::printf("      köşede: (%.2f, %.2f)\n", p3.x, p3.z);
        CHECK(p3.x > -11.25f && p3.z > -6.25f, "duvarlar geçilmez (köşede durur)");
        const float y0 = pos(player()).y;
        float top = y0;
        bool jumpClip = false;
        step(1, { SDLK_SPACE });
        for (int i = 0; i < 60; ++i) {
            step(1, {}, i == 0 ? std::vector<SDL_Keycode>{ SDLK_SPACE } : std::vector<SDL_Keycode>{});
            top = std::max(top, pos(player()).y);
            jumpClip = jumpClip || clip() == "zipla";
            if (i > 5 && onFloor()) break;
        }
        std::printf("      zıplama %.2f m\n", top - y0);
        CHECK(top - y0 > 1.f && top - y0 < 1.5f && jumpClip, "boşlukla zıplar (~1,27 m), havada zipla klibi");
    }

    std::printf("\n[3] Meşale: yakma ve kayıt noktası\n");
    {
        CHECK(!lit("Meşale 1"), "meşale başta sönük");
        const entt::entity embers = child(find("Meşale 1"), "Kor");
        CHECK(embers != entt::null && !reg().get<ParticleEmitter3DComponent>(embers).emitting &&
                  reg().get<ParticleEmitter3DComponent>(embers).pool.empty(),
              "sönük meşaleden kor yükselmez");
        teleport({ -7.f, 0.6f, -3.8f });
        settle();
        CHECK(lit("Meşale 1"), "yaklaşınca meşale yanar");
        const entt::entity torch = find("Meşale 1");
        const entt::entity light = child(torch, "Işık");
        CHECK(light != entt::null && reg().get<Light3DComponent>(light).enabled, "meşalenin ışığı açılır");
        CHECK(!scene().isVisibleInTree(child(torch, "Söndü")) &&
                  scene().isVisibleInTree(child(torch, "Yandı")),
              "sönük sprite gizlenir, yanan görünür");
        CHECK(uiText("Mesaj") == "Meşale yandı: kayıt noktası", "mesaj yazar");
        step(100);
        const auto& em = reg().get<ParticleEmitter3DComponent>(embers);
        bool rising = !em.pool.empty();
        for (const auto& q : em.pool) rising = rising && q.pos.y > 1.6f;
        CHECK(em.emitting && rising, "yanan meşalenin alevinden korlar yükselir");
        CHECK(uiText("Mesaj").empty(), "mesaj bir süre sonra silinir");
    }

    std::printf("\n[4] Kıvılcım toplama\n");
    {
        teleport({ -10.f, 0.6f, -2.f });
        step(3);
        CHECK(sparksLeft() == 5 && find("Kıvılcım 1") == entt::null, "kıvılcım toplanır ve silinir");
        CHECK(uiText("Skor") == "Kıvılcım: 1 / 6", "gösterge 1 / 6");
    }

    std::printf("\n[5] Böcek: can gider, son meşaleye dönülür\n");
    {
        const glm::vec3 b = pos(find("Böcek 1"));
        teleport({ b.x, 0.6f, b.z });
        step(3);
        const glm::vec3 p = pos(player());
        std::printf("      hasardan sonra (%.2f, %.2f)\n", p.x, p.z);
        CHECK(uiText("Can") == "Can: 2", "böcek değince bir can gider");
        CHECK(flat(p, { -7.f, 0.f, -3.8f }) < 0.3f, "son yakılan meşalenin yanına döner");
        const glm::vec3 b2 = pos(find("Böcek 1"));
        teleport({ b2.x, 0.6f, b2.z });
        step(3);
        CHECK(uiText("Can") == "Can: 2", "hasardan hemen sonra dokunulmaz");
        teleport({ -7.f, 0.6f, -3.8f });
        step(100);
    }

    std::printf("\n[6] Gölge ışığa giremez\n");
    {
        teleport({ -10.f, 0.6f, 2.f });
        settle();
        CHECK(lit("Meşale 4"), "dördüncü meşale yanar");
        const glm::vec3 torch = pos(find("Meşale 4"));
        const entt::entity shade = find("Gölge 1");
        float closest = 1e9f;
        for (int i = 0; i < 120; ++i) {
            step();
            closest = std::min(closest, flat(pos(shade), torch));
        }
        std::printf("      gölgenin meşaleye en yakın uzaklığı %.2f m\n", closest);
        CHECK(closest >= 2.95f, "gölge yanan meşalenin güvenli alanına girmez");
        CHECK(uiText("Can") == "Can: 2", "ışıktaki oyuncuya dokunamaz");
        teleport({ -6.f, 0.6f, 1.5f });   // ışığın dışında, gölgenin görüşünde
        step(2);
        const float d0 = flat(pos(shade), pos(player()));
        step(20);
        const float d1 = flat(pos(shade), pos(player()));
        std::printf("      karanlıkta: gölge %.2f → %.2f m\n", d0, d1);
        CHECK(d1 < d0 - 0.4f, "ışık dışındaki oyuncuyu kovalar");
        teleport({ -10.f, 0.6f, 2.f });   // ışığa geri
        step(60);
        CHECK(uiText("Can") == "Can: 2" && flat(pos(shade), torch) >= 2.95f, "oyuncu ışığa dönünce gölge dışarıda kalır");

        // Gölgeyle oyuncu arasındaki düz yol ışık dairesinden geçer: gölge
        // daireye girmez, kenarından dolaşıp karanlıktaki oyuncuya ulaşır.
        Transform3D::setWorldPosition(reg(), shade, { -8.6f, 0.8f, 3.5f });
        teleport({ -8.6f, 0.6f, -1.5f });
        closest = 1e9f;
        float minPathGap = 1e9f;   // düz yol ışığın içinden geçiyor mu
        for (float s = 0.f; s <= 1.f; s += 0.05f)
            minPathGap = std::min(minPathGap, flat(glm::mix(glm::vec3(-8.6f, 0.f, 3.5f), glm::vec3(-8.6f, 0.f, -1.5f), s), torch));
        int frames = 0;
        for (; frames < 360 && uiText("Can") == "Can: 2"; ++frames) {
            step();
            if (uiText("Can") == "Can: 2") closest = std::min(closest, flat(pos(shade), torch));
        }
        std::printf("      düz yol ışığa %.2f m; gölge en fazla %.2f m yaklaştı, %d karede ulaştı\n", minPathGap, closest,
                    frames);
        CHECK(minPathGap < 2.5f && closest >= 2.95f, "yolu ışıktan geçse de gölge daireye girmez");
        CHECK(uiText("Can") == "Can: 1", "ışığın kenarından dolaşıp karanlıktaki oyuncuya ulaşır");
        step(100);   // dokunulmazlık biter
    }

    std::printf("\n[7] Basamaktan kürsüye, bütün kıvılcımlar ve kapı\n");
    {
        teleport({ 5.5f, 0.6f, -4.5f });
        settle();
        hold({ SDLK_d, SDLK_s }, 40);   // D + S: dünyada +X
        settle();
        const glm::vec3 p = pos(player());
        std::printf("      kürsüde (%.2f, %.2f, %.2f)\n", p.x, p.y, p.z);
        CHECK(p.x > 8.f && near(p.y, 1.1f, 0.06f), "basamaktan 0,5 m'lik kürsüye çıkılır");
        const glm::vec3 spots[] = { { 10.f, 1.1f, -4.f }, { 2.f, 0.6f, -2.f }, { -2.f, 0.6f, 2.f },
                                    { -6.f, 0.6f, 2.f }, { -10.f, 0.6f, 6.f } };
        for (const glm::vec3& s : spots) {
            teleport(s);
            step(3);
        }
        teleport({ -10.f, 0.6f, 2.f });   // gölgeden uzak, ışıkta
        step(2);
        CHECK(sparksLeft() == 0 && uiText("Skor") == "Kıvılcım: 6 / 6", "altı kıvılcım toplanır");
        CHECK(uiText("Mesaj") == "Bütün kıvılcımlar toplandı: kapı açılıyor!", "kapı mesajı");
        const entt::entity door = find("Kapı");
        CHECK(scene().isEnabledInTree(door), "kapı açılırken hâlâ yerinde");
        step(90);
        CHECK(!scene().isEnabledInTree(door), "kapı gömülür ve geçit açılır");
    }

    std::printf("\n[8] Kapıdan geçip çıkışa\n");
    {
        teleport({ 2.5f, 0.6f, 3.5f });
        settle();
        hold({ SDLK_d, SDLK_s }, 60);
        const glm::vec3 p = pos(player());
        std::printf("      kapıdan sonra (%.2f, %.2f)\n", p.x, p.z);
        CHECK(p.x > 5.f, "açılan kapıdan yürüyerek geçilir");
        CHECK(lit("Meşale 6"), "çıkış odasının meşalesi yanar");
        teleport({ 10.f, 0.6f, 5.f });
        step(3);
        CHECK(uiText("Mesaj") == "Mahzenden çıktın!", "çıkışa girince oyun kazanılır");
        const glm::vec3 w0 = pos(player());
        hold({ SDLK_w }, 20);
        CHECK(flat(pos(player()), w0) < 0.05f, "kazandıktan sonra oyuncu durur");
    }

    std::printf("\n[9] Canlar bitince baştan başlama\n");
    {
        open();
        CHECK(uiText("Can") == "Can: 3" && sparksLeft() == 6, "sahne baştan açılır");
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 b = pos(find("Böcek 1"));
            teleport({ b.x, 0.6f, b.z });
            step(3);
            step(100);
        }
        CHECK(uiText("Can") == "Can: 0", "üç hasarda canlar biter");
        CHECK(uiText("Mesaj") == "Fener söndü… Boşluk: yeniden dene", "oyun bitti mesajı");
        hold({ SDLK_SPACE }, 2);
        for (int i = 0; i < 90 && uiText("Can") != "Can: 3"; ++i) step();
        CHECK(uiText("Can") == "Can: 3" && uiText("Skor") == "Kıvılcım: 0 / 6" && uiText("Mesaj").empty(),
              "boşluk mahzeni baştan başlatır");
    }

    SceneManager::clear();
    SceneManager::processPending();
    return TestHarness::finish("Fener Mahzeni uçtan uca");
}

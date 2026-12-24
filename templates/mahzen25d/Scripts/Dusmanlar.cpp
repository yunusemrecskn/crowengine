#include "Mahzen.h"

// ══════════════════════════════════════════════════════════════════════════════
//  Düşmanlar
//
//  İkisi de gövdesiz tetik alanıdır (Çarpıştırıcı 3D, Tetik açık, "tehlike"
//  grubu): script Transform'u değiştirir, fizik alanı yeni yerine sürer;
//  oyuncu içine girince Oyuncu'nun onCollision'ı can götürür.
// ══════════════════════════════════════════════════════════════════════════════

// ─── Böcek: iki uç arasında devriye ──────────────────────────────────────────
//  axis 0: X boyunca, 1: Z boyunca; range: başlangıçtan her iki yana uzaklık.
struct Bocek : Script {
    float range = 3.f;      // m
    float speed = 1.6f;     // m/sn
    int axis = 0;           // 0 = X, 1 = Z
    float t = 0.f;
    glm::vec3 start{ 0.f };

    void properties(ScriptProperties& p) override {
        p.add("range", range, 0.f, 20.f, "Devriye uzaklığı (m)");
        p.add("speed", speed, 0.f, 10.f, "Hız (m/sn)");
        p.add("axis", axis, 0, 1, "Eksen (0 = X, 1 = Z)");
    }

    void onCreate() override {
        start = position3D();
        t = range;   // ortadan başlar
    }

    void onUpdate(float dt) override {
        if (range <= 0.f) return;
        // Üçgen dalga: -range … +range arasında gidip gelir.
        t = std::fmod(t + dt * speed, 4.f * range);
        const bool back = t > 2.f * range;
        const float s = back ? 3.f * range - t : t - range;
        const glm::vec3 dir = axis ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(1.f, 0.f, 0.f);
        setPosition3D(start + dir * s);
        Mahzen::face(*this, self(), Mahzen::screenX(*this, back ? -dir : dir));
    }
};
CROWENGINE_REGISTER_SCRIPT(Bocek, "Bocek");

// ─── Gölge: yakındaki oyuncuyu kovalar, ışığa giremez ────────────────────────
//  Oyuncu görüş uzaklığındaysa ve yanan bir meşalenin güvenli alanında
//  değilse ona doğru süzülür; değilse evine döner. Duvarlardan geçer (gölge),
//  ama yanan meşalenin çevresine giremez: alanın kenarına itilir.
struct Golge : Script {
    float speed = 2.f;      // m/sn
    float sight = 6.f;      // m
    float t = 0.f;
    glm::vec3 home{ 0.f };

    void properties(ScriptProperties& p) override {
        p.add("speed", speed, 0.f, 10.f, "Hız (m/sn)");
        p.add("sight", sight, 0.f, 30.f, "Görüş uzaklığı (m)");
    }

    void onCreate() override {
        home = position3D();
        t = home.x;
    }

    void onUpdate(float dt) override {
        t += dt;
        glm::vec3 p = position3D();
        glm::vec3 target = home;
        if (Entity player = find("Oyuncu")) {
            const glm::vec3 q = Transform3D::worldPosition(reg(), player.getHandle());
            if (glm::length(glm::vec2(q.x - p.x, q.z - p.z)) < sight && !Mahzen::inLight(*this, q))
                target = q;
        }
        glm::vec2 to(target.x - p.x, target.z - p.z);
        const float d = glm::length(to);
        const float stepLen = std::min(d, speed * dt);
        if (d > 1e-3f) {
            p.x += to.x / d * stepLen;
            p.z += to.y / d * stepLen;
            Mahzen::face(*this, self(), Mahzen::screenX(*this, glm::vec3(to.x, 0.f, to.y)));
        }
        // Yanan meşalenin güvenli alanından dışarı itilir.
        glm::vec3 torch;
        if (Mahzen::inLight(*this, p, &torch)) {
            glm::vec2 away(p.x - torch.x, p.z - torch.z);
            if (glm::length(away) < 1e-3f) away = { 1.f, 0.f };
            away = glm::normalize(away) * Mahzen::kSafeRadius;
            p.x = torch.x + away.x;
            p.z = torch.z + away.y;
        }
        p.y = home.y + 0.12f * std::sin(t * 2.4f);   // süzülür
        setPosition3D(p);
    }
};
CROWENGINE_REGISTER_SCRIPT(Golge, "Golge");

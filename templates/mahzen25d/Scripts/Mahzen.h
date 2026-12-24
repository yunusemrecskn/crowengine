#pragma once
#include <Engine.h>

// ══════════════════════════════════════════════════════════════════════════════
//  Fener Mahzeni — script'lerin ortak parçaları
//
//  2.5D: dünya 3D (taş bloklar, Jolt fiziği, ışıklar), karakterler kameraya
//  dönen piksel sprite'lar (Sprite 3D, Y ekseninde döner). Kamera eğik
//  ortografik (izometrik) bakar ve oyuncuyu izler.
//
//  Gruplar
//    mesale   : meşaleler (oyuncu yaklaşınca yanar, kayıt noktası olur)
//    yanan    : yanmış meşaleler — çevresi güvenli: gölgeler giremez
//    kivilcim : toplanacak kıvılcımlar (hepsi bitince kapı açılır)
//    tehlike  : değince can götüren böcek ve gölgeler (tetik alanı)
//    cikis    : çıkış kapısının ötesindeki geçit
// ══════════════════════════════════════════════════════════════════════════════
namespace Mahzen {

constexpr float kSafeRadius = 3.f;   // yanan meşalenin güvenli alanı (m)

// Nokta yanan bir meşalenin güvenli alanında mı? torch: en yakın yanan meşale.
inline bool inLight(const Script& s, const glm::vec3& p, glm::vec3* torch = nullptr) {
    bool inside = false;
    float best = 1e9f;
    for (Entity t : s.findAllInGroup("yanan")) {
        const glm::vec3 q = Transform3D::worldPosition(s.reg(), t.getHandle());
        const float d = glm::length(glm::vec2(p.x - q.x, p.z - q.z));
        if (d < kSafeRadius && d < best) {
            best = d;
            inside = true;
            if (torch) *torch = q;
        }
    }
    return inside;
}

// Ekranda sağa mı gidiyor? (kameranın sağ yönüne göre; sprite çevirmek için)
inline float screenX(const Script& s, const glm::vec3& worldDir) {
    const Entity cam = s.camera3D();
    if (!cam) return worldDir.x;
    return glm::dot(worldDir, Transform3D::right(s.reg(), cam.getHandle()));
}

// Çocuk nesnenin sprite'ını yatay çevirir (piksel sanatı sağa bakar).
inline void face(const Script& s, Entity sprite, float dx) {
    if (!sprite || std::fabs(dx) < 1e-3f) return;
    if (auto* sp = s.reg().try_get<SpriteComponent>(sprite.getHandle())) sp->flipX = dx < 0.f;
}

}  // namespace Mahzen

// ─── Meşale ──────────────────────────────────────────────────────────────────
//  Taş sütunun üstünde sönük meşale. Oyuncu yaklaşınca yanar (Oyuncu script'i
//  light() çağırır): alev, korlar ve ışık açılır, "yanan" grubuna girer, titrer.
//  Çocuklar: "Söndü" ve "Yandı" (sprite'lar), "Alev" (sprite klibi),
//  "Kor" (yükselen korlar: 3D parçacık yayıcı), "Işık".
struct Mesale : Script {
    float power = 2.4f;     // yanınca ışığın gücü
    bool lit = false;
    float t = 0.f;

    void properties(ScriptProperties& p) override {
        p.add("power", power, 0.f, 10.f, "Işık gücü");
    }

    void onCreate() override {
        const glm::vec3 p = globalPosition3D();
        t = p.x * 1.3f + p.z * 0.7f;   // meşaleler aynı anda titremesin
        show(false);
    }

    void onUpdate(float dt) override {
        if (!lit) return;
        t += dt;
        // İki sinüsün toplamı: düzenli görünmeyen titreme.
        const float flicker = 0.88f + 0.08f * std::sin(t * 11.f) + 0.04f * std::sin(t * 23.f + 1.3f);
        if (auto* l = lightOf()) l->intensity = power * flicker;
    }

    void light() {
        if (lit) return;
        lit = true;
        addToGroup("yanan");
        show(true);
        playSound3D("sfx/torch.wav", 0.8f);
    }

private:
    Light3DComponent* lightOf() {
        const Entity l = findChild("Işık");
        return l ? reg().try_get<Light3DComponent>(l.getHandle()) : nullptr;
    }
    void show(bool on) {
        setVisible(findChild("Söndü"), !on);
        setVisible(findChild("Yandı"), on);
        setVisible(findChild("Alev"), on);
        if (const Entity k = findChild("Kor"))
            if (auto* p = reg().try_get<ParticleEmitter3DComponent>(k.getHandle())) p->emitting = on;
        if (auto* l = lightOf()) {
            l->enabled = on;
            l->intensity = power;
        }
    }
};

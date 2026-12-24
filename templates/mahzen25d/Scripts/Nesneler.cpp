#include "Mahzen.h"

// ══════════════════════════════════════════════════════════════════════════════
//  Nesneler: meşale (Mahzen.h'de tanımlı), kıvılcım, kapı
// ══════════════════════════════════════════════════════════════════════════════
CROWENGINE_REGISTER_SCRIPT(Mesale, "Mesale");

// ─── Kıvılcım: süzülür ──────────────────────────────────────────────────────
//  Toplanması Oyuncu'dadır: "kivilcim" grubundaki tetik alanı.
struct Kivilcim : Script {
    float bob = 0.12f;
    float t = 0.f;
    glm::vec3 base{ 0.f };

    void onCreate() override {
        base = position3D();
        t = base.x * 0.9f + base.z * 0.4f;
    }
    void onUpdate(float dt) override {
        t += dt;
        setPosition3D(base + glm::vec3(0.f, std::sin(t * 2.5f) * bob, 0.f));
    }
};
CROWENGINE_REGISTER_SCRIPT(Kivilcim, "Kivilcim");

// ─── Kapı: bütün kıvılcımlar toplanınca yere gömülür ────────────────────────
//  Kapının çarpıştırıcısı geçidi kapatır. Açılırken "Kanat" çocuğu aşağı
//  iner; inince kapı nesnesi kapanır (çarpıştırıcısı da gider).
struct Kapi : Script {
    float duration = 1.2f;   // açılma süresi (sn)
    float t = -1.f;          // < 0: kapalı

    void properties(ScriptProperties& p) override {
        p.add("duration", duration, 0.1f, 10.f, "Açılma süresi (sn)");
    }

    void onUpdate(float dt) override {
        if (t < 0.f) {
            if (!findAllInGroup("kivilcim").empty()) return;
            t = 0.f;   // son kıvılcım toplandı
        }
        t += dt;
        const float k = std::min(t / duration, 1.f);
        if (Entity wing = findChild("Kanat"))
            if (auto* tr = reg().try_get<TransformComponent>(wing.getHandle())) {
                tr->position.y = -1.6f * k * k;
                RenderChanges::mark(reg(), wing.getHandle(), RenderDirty::Transform);
            }
        if (k >= 1.f) setEnabled(false);
    }
};
CROWENGINE_REGISTER_SCRIPT(Kapi, "Kapi");

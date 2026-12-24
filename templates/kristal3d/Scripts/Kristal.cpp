#include <Engine.h>

// ══════════════════════════════════════════════════════════════════════════════
//  Kristal — yerinde döner ve hafifçe süzülür
//
//  Toplanması Oyuncu'dadır: kristal "kristal" grubunda ve tetik alanıdır
//  (Çarpıştırıcı 3D, Tetik açık); oyuncu içine girince onCollision gelir.
//  Tetik alanı gövdesizdir: Transform'u değiştikçe fizik onu yeni yerine sürer.
// ══════════════════════════════════════════════════════════════════════════════
struct Kristal : Script {
    float spin = 90.f;    // derece/sn
    float bob = 0.15f;    // metre
    float t = 0.f;
    glm::vec3 base{ 0.f };

    void properties(ScriptProperties& p) override {
        p.add("spin", spin, 0.f, 360.f, "Dönüş hızı (derece/sn)");
        p.add("bob", bob, 0.f, 1.f, "Süzülme yüksekliği (m)");
    }

    void onCreate() override {
        base = position3D();
        t = base.x * 0.7f + base.z * 0.3f;   // kristaller aynı anda inip kalkmasın
    }

    void onUpdate(float dt) override {
        t += dt;
        rotate3D({ 0.f, spin * dt, 0.f });
        setPosition3D(base + glm::vec3(0.f, std::sin(t * 2.f) * bob, 0.f));
    }
};
CROWENGINE_REGISTER_SCRIPT(Kristal, "Kristal");

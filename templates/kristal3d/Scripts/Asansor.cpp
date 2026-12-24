#include <Engine.h>

// ══════════════════════════════════════════════════════════════════════════════
//  Asansör — iki yükseklik arasında gidip gelen platform
//
//  Fizik Gövdesi 3D'si Kinematik: script yalnız Transform'u değiştirir, fizik
//  gövdeyi o yere sürer; üstündeki karakteri ve sandıkları taşır, önündekini
//  iter. Uçlarda yavaşlar (kosinüs eğrisi), her uçta biraz bekler.
// ══════════════════════════════════════════════════════════════════════════════
struct Asansor : Script {
    float height = 2.75f;   // yükselme (m)
    float travel = 2.5f;    // bir yön süresi (sn)
    float pause = 1.f;      // uçlarda bekleme (sn)
    float t = 0.f;
    glm::vec3 bottom{ 0.f };

    void properties(ScriptProperties& p) override {
        p.add("height", height, 0.5f, 20.f, "Yükselme (m)");
        p.add("travel", travel, 0.5f, 20.f, "Bir yön süresi (sn)");
        p.add("pause", pause, 0.f, 10.f, "Uçlarda bekleme (sn)");
    }

    void onCreate() override { bottom = position3D(); }

    void onUpdate(float dt) override {
        t += dt;
        const float cycle = 2.f * (travel + pause);
        const float c = std::fmod(t, cycle);
        float k = 0.f;   // 0 = altta, 1 = üstte
        if (c < pause) k = 0.f;
        else if (c < pause + travel) k = (c - pause) / travel;
        else if (c < 2.f * pause + travel) k = 1.f;
        else k = 1.f - (c - 2.f * pause - travel) / travel;
        k = 0.5f - 0.5f * std::cos(k * 3.14159265f);
        setPosition3D(bottom + glm::vec3(0.f, k * height, 0.f));
    }
};
CROWENGINE_REGISTER_SCRIPT(Asansor, "Asansor");

#include <Engine.h>

// ══════════════════════════════════════════════════════════════════════════════
//  Oyuncu — üçüncü şahıs karakter
//
//  Kameraya göre yürür (W ileri = kameradan uzağa), boşlukla zıplar, yürüdüğü
//  yöne yumuşakça döner. Karakter Gövdesi 3D duvar boyunca kayar, basamak ve
//  yokuş çıkar, asansörde taşınır. "kristal" grubundaki tetik alanına girince
//  kristali toplar; hepsi bitince ekrana mesaj yazar. Aşağı düşerse başa döner.
//
//  Görünen robot çocuk nesnedir (Models/Robot.glb, Model Animasyonu): klibini
//  hıza ve zemine göre seçer — Bekle, Yürü, Koş, Zıpla, Düş; bütün kristaller
//  toplanınca dururken Sevin. Robotun sağ elindeki kristal parçası "El.R"
//  kemiğine bağlıdır (Kemiğe Bağla).
// ══════════════════════════════════════════════════════════════════════════════
struct Oyuncu : Script {
    // ── Ayarlar (Inspector'da canlı değiştirilebilir) ───────────────────
    float speed = 6.f;          // m/sn
    float jumpSpeed = 6.5f;     // m/sn
    float turnSpeed = 720.f;    // derece/sn
    float fallLimit = -15.f;    // bu yüksekliğin altında başa döner

    void properties(ScriptProperties& p) override {
        p.add("speed", speed, 1.f, 20.f, "Yürüme hızı (m/sn)");
        p.add("jumpSpeed", jumpSpeed, 1.f, 20.f, "Zıplama hızı (m/sn)");
        p.add("turnSpeed", turnSpeed, 90.f, 1440.f, "Dönüş hızı (derece/sn)");
    }

    // ── Durum ───────────────────────────────────────────────────────────
    static constexpr float kCoyote = 0.12f;   // kenardan geç basılan zıplama
    static constexpr float kBuffer = 0.12f;   // yere değmeden erken basılan zıplama
    float coyoteT = 0.f, bufferT = 0.f;
    int collected = 0, total = 0;
    glm::vec3 start{ 0.f };
    float airT = 0.f;            // havada geçen süre (kısa sekmeler zıplama sayılmaz)

    void onCreate() override {
        start = globalPosition3D();
        total = static_cast<int>(findAllInGroup("kristal").size());
        onCollision([this](Entity other) {
            if (!inGroup(other, "kristal")) return;
            removeFromGroupOf(other);
            destroy(other);
            ++collected;
            updateHud();
        });
        updateHud();
    }

    void onUpdate(float dt) override {
        auto& body = get<CharacterBody3DComponent>();

        // Kameranın yatay ileri ve sağ yönü: W hep ekranın içine doğru yürütür.
        glm::vec3 ahead(0.f, 0.f, -1.f);
        if (Entity cam = camera3D()) {
            glm::vec3 f = Transform3D::forward(reg(), cam.getHandle());
            f.y = 0.f;
            if (glm::length(f) > 1e-3f) ahead = glm::normalize(f);
        }
        const glm::vec3 side = glm::cross(ahead, glm::vec3(0.f, 1.f, 0.f));
        const glm::vec2 input = Input::vector();   // x: sağ, y: ileri (çubukta analog)
        const glm::vec3 move = side * input.x + ahead * input.y;
        body.velocity.x = move.x * speed;
        body.velocity.z = move.z * speed;

        // Zıplama: coyote time ve tampon, zıplamayı affedici yapar.
        coyoteT = isOnFloor3D() ? kCoyote : std::max(0.f, coyoteT - dt);
        bufferT = Input::isActionPressed("jump") ? kBuffer : std::max(0.f, bufferT - dt);
        if (coyoteT > 0.f && bufferT > 0.f) {
            body.velocity.y = jumpSpeed;
            coyoteT = bufferT = 0.f;
        }
        moveAndSlide3D(dt);

        // Yürüdüğü yöne dön (önü -Z): en kısa açıdan, turnSpeed hızıyla.
        if (glm::length(move) > 0.1f) {
            const float target = glm::degrees(std::atan2(-move.x, -move.z));
            glm::vec3 r = rotation3D();
            float diff = std::fmod(target - r.y + 540.f, 360.f) - 180.f;
            const float stepDeg = turnSpeed * dt;
            r.y += std::clamp(diff, -stepDeg, stepDeg);
            setRotation3D(r);
        }

        if (globalPosition3D().y < fallLimit) {   // dünyadan düştü: başa
            setGlobalPosition3D(start);
            body.velocity = glm::vec3(0.f);
        }
        animate(dt);
    }

    // ── Robotun animasyonu ──────────────────────────────────────────────
    void animate(float dt) {
        const glm::vec3 v = get<CharacterBody3DComponent>().velocity;
        const float flat = glm::length(glm::vec2(v.x, v.z));
        airT = isOnFloor3D() ? 0.f : airT + dt;
        if (airT > 0.08f) {                       // basamak inerken titremesin
            if (v.y > 0.5f) clip("Zıpla", 0.08f, false);
            else clip("Düş", 0.2f);
        } else if (flat > 3.5f) {
            clip("Koş");
            setAnimationSpeed3D(std::clamp(flat / 6.f, 0.6f, 1.4f));
        } else if (flat > 0.3f) {
            clip("Yürü");
            setAnimationSpeed3D(std::clamp(flat / 2.2f, 0.5f, 1.6f));
        } else {
            clip(total > 0 && collected >= total ? "Sevin" : "Bekle", 0.25f);
        }
    }

    // Klip değişince: döngü ve hız klibe göre; aynı klip sürerken dokunmaz.
    void clip(const std::string& name, float fade = -1.f, bool loop = true) {
        if (currentAnimation3D() == name) return;
        setAnimationLoop3D(loop);
        setAnimationSpeed3D(1.f);
        playAnimation3D(name, fade);
    }

    void removeFromGroupOf(Entity other) {
        if (scene && other) scene->removeFromGroup(other.getHandle(), "kristal");
    }

    void updateHud() {
        setUIText("Skor", "Kristal: " + std::to_string(collected) + " / " + std::to_string(total));
        if (total > 0 && collected >= total) setUIText("Mesaj", "Bütün kristalleri topladın!");
    }
};
CROWENGINE_REGISTER_SCRIPT(Oyuncu, "Oyuncu");

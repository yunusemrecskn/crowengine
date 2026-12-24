#include "Mahzen.h"

// ══════════════════════════════════════════════════════════════════════════════
//  Oyuncu — feneriyle mahzende dolaşan kahraman
//
//  Kameraya göre yürür (W ekranın yukarısına), boşlukla zıplar. Yaklaştığı
//  meşaleyi yakar; yanan meşale kayıt noktasıdır. Kıvılcımları toplar; hepsi
//  bitince kapı açılır, ötesindeki geçide girince oyun kazanılır. Böcek ya da
//  gölge değerse bir can gider ve son meşaleye döner (kısa süre dokunulmaz).
//  Canlar bitince oyun durur; boşluk mahzeni baştan başlatır.
//
//  Görünüş: "Görsel" çocuğu kameraya dönen sprite (Sprite 3D); klipleri
//  dur / kos / zipla / dus / aci. "Fener" çocuğu oyuncuyla gezen ışık.
// ══════════════════════════════════════════════════════════════════════════════
struct Oyuncu : Script {
    float speed = 4.5f;        // m/sn
    float jumpSpeed = 5.f;     // m/sn
    int lives = 3;

    void properties(ScriptProperties& p) override {
        p.add("speed", speed, 1.f, 12.f, "Yürüme hızı (m/sn)");
        p.add("jumpSpeed", jumpSpeed, 1.f, 12.f, "Zıplama hızı (m/sn)");
        p.add("lives", lives, 1, 9, "Can");
    }

    // ── Durum ───────────────────────────────────────────────────────────
    int sparks = 0, total = 0;
    glm::vec3 checkpoint{ 0.f };
    float hurtT = 0.f;         // dokunulmazlık (sn)
    bool won = false, over = false;

    void onCreate() override {
        checkpoint = globalPosition3D();
        total = static_cast<int>(findAllInGroup("kivilcim").size());
        onCollision([this](Entity other) {
            if (inGroup(other, "kivilcim")) collect(other);
            else if (inGroup(other, "tehlike")) hurt();
            else if (inGroup(other, "cikis") && sparks >= total) win();
        });
        updateHud();
    }

    void onUpdate(float dt) override {
        auto& body = get<CharacterBody3DComponent>();
        if (over) {   // canlar bitti: boşluk baştan başlatır
            body.velocity = glm::vec3(0.f, body.velocity.y, 0.f);
            moveAndSlide3D(dt);
            if (Input::isActionPressed("jump")) reloadScene();
            return;
        }

        // Kameranın yatay ileri ve sağ yönü: W hep ekranın yukarısına yürütür.
        glm::vec3 ahead(0.f, 0.f, -1.f);
        if (Entity cam = camera3D()) {
            glm::vec3 f = Transform3D::forward(reg(), cam.getHandle());
            f.y = 0.f;
            if (glm::length(f) > 1e-3f) ahead = glm::normalize(f);
        }
        const glm::vec3 side = glm::cross(ahead, glm::vec3(0.f, 1.f, 0.f));
        glm::vec2 input = won ? glm::vec2(0.f) : Input::vector();
        if (glm::length(input) > 1.f) input = glm::normalize(input);   // çapraz daha hızlı değil
        const glm::vec3 move = side * input.x + ahead * input.y;
        body.velocity.x = move.x * speed;
        body.velocity.z = move.z * speed;
        if (!won && isOnFloor3D() && Input::isActionPressed("jump")) {
            body.velocity.y = jumpSpeed;
            playSound("sfx/jump.wav", 0.5f);
        }
        moveAndSlide3D(dt);

        lightTorches();
        if (globalPosition3D().y < -6.f) respawn();   // dünyanın dışına düştü

        // Dokunulmazken yanıp söner.
        hurtT = std::max(0.f, hurtT - dt);
        const Entity look = findChild("Görsel");
        setVisible(look, hurtT <= 0.f || std::fmod(hurtT, 0.2f) < 0.12f);
        animate(look, move);
    }

    // ── Meşaleler: yaklaşınca yanar, kayıt noktası olur ─────────────────
    void lightTorches() {
        for (Entity t : findAllInGroup("mesale")) {
            if (inGroup(t, "yanan") || distance3D(t) > 1.7f) continue;
            if (auto* torch = scriptOf<Mesale>(t)) torch->light();
            checkpoint = globalPosition3D();
            message("Meşale yandı: kayıt noktası", 1.5f);
        }
    }

    void collect(Entity spark) {
        if (scene) scene->removeFromGroup(spark.getHandle(), "kivilcim");
        destroy(spark);
        ++sparks;
        playSound("sfx/spark.wav", 0.7f);
        updateHud();
        if (sparks >= total) {
            playSound("sfx/door.wav", 0.8f);
            message("Bütün kıvılcımlar toplandı: kapı açılıyor!", 2.5f);
        }
    }

    void hurt() {
        if (hurtT > 0.f || won || over) return;
        --lives;
        updateHud();
        if (lives <= 0) {
            over = true;
            playSound("sfx/die.wav", 0.8f);
            message("Fener söndü… Boşluk: yeniden dene", 0.f);
            return;
        }
        playSound("sfx/hurt.wav", 0.8f);
        respawn();
        hurtT = 1.5f;
    }

    void respawn() {
        setGlobalPosition3D(checkpoint);
        get<CharacterBody3DComponent>().velocity = glm::vec3(0.f);
    }

    void win() {
        if (won) return;
        won = true;
        playSound("sfx/heal.wav", 0.8f);
        message("Mahzenden çıktın!", 0.f);
    }

    // ── Sprite klipleri ve yön ──────────────────────────────────────────
    void animate(Entity look, const glm::vec3& move) {
        const glm::vec3 v = get<CharacterBody3DComponent>().velocity;
        std::string clip = "dur";
        if (hurtT > 1.1f) clip = "aci";
        else if (!isOnFloor3D()) clip = v.y > 0.f ? "zipla" : "dus";
        else if (glm::length(glm::vec2(v.x, v.z)) > 0.3f) clip = "kos";
        playFrames(look, clip);
        Mahzen::face(*this, look, Mahzen::screenX(*this, move));
    }

    // ── Gösterge ────────────────────────────────────────────────────────
    // seconds = 0: kalıcı. Süresi dolan mesaj, ardından yazılanı silmez.
    int messageId = 0;
    void message(const std::string& text, float seconds) {
        setUIText("Mesaj", text);
        const int id = ++messageId;
        if (seconds > 0.f)
            after(seconds, [this, id] {
                if (id == messageId) setUIText("Mesaj", "");
            });
    }
    void updateHud() {
        setUIText("Skor", "Kıvılcım: " + std::to_string(sparks) + " / " + std::to_string(total));
        setUIText("Can", "Can: " + std::to_string(std::max(lives, 0)));
    }
};
CROWENGINE_REGISTER_SCRIPT(Oyuncu, "Oyuncu");

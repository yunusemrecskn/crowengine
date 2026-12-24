#pragma once
// ══════════════════════════════════════════════════════════════════════════════
//  Gizmo3D — 3D görünümün taşıma / döndürme / ölçekleme tutamaçları
//
//  Tutamaçlar ekranda hep aynı boyuttadır (kameraya uzaklıkla ölçeklenir) ve
//  sahnenin üstüne ImGui ile çizilir; isabet de ekran pikseliyle denetlenir.
//    • Taşı    — X (kırmızı), Y (yeşil), Z (mavi) okları, iki eksenli düzlem
//                kareleri ve ortadaki halka (ekrana paralel düzlemde)
//    • Döndür  — her eksenin halkası ve dıştaki görüş halkası
//    • Ölçekle — eksen uçlarında kareler (nesnenin eksenleri), ortada eşit ölçek
//  Taşıma ve döndürme dünya ya da nesne eksenlerinde (local); ölçek her zaman
//  nesnenin eksenlerindedir. Kenetleme: taşıma adımı, açı adımı, ölçek adımı.
// ══════════════════════════════════════════════════════════════════════════════
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

struct ImDrawList;

class Gizmo3D {
public:
    enum class Mode { None, Move, Rotate, Scale };

    struct View {
        glm::mat4 viewProj{ 1.f };
        glm::vec3 cameraPos{ 0.f };
        glm::vec3 cameraForward{ 0.f, 0.f, -1.f };
        bool      orthographic = false;
        float     orthoHeight = 10.f;   // ortografik: görünen yükseklik (m)
        float     fovY = 1.f;           // radyan
        glm::vec2 min{ 0.f };           // görüntünün ekrandaki sol üstü (px)
        glm::vec2 size{ 1.f };          // görüntünün boyutu (px)
    };

    struct Ctx {
        View      view;
        glm::vec2 mouse{ 0.f };   // ekran (px)
        bool  mouseDown = false;
        bool  mouseClicked = false;
        bool  local = false;      // taşıma/döndürme nesnenin eksenlerinde
        bool  snap = false;
        float snapMove = 0.5f;    // metre
        float snapAngle = 15.f;   // derece
        float snapScale = 0.1f;   // ölçek adımı
    };

    // Nesnenin dünya pozu. Sürüklerken update konumu ve dönüşü yazar;
    // ölçek değişimi scaleRatio'dadır (sürükleme başına göre, nesne eksenlerinde).
    struct Pose {
        glm::vec3 position{ 0.f };
        glm::quat rotation{ 1.f, 0.f, 0.f, 0.f };
        glm::vec3 scaleRatio{ 1.f };
    };

    // Girdi: tutamacın üstündeyse ya da sürükleniyorsa true (sahnenin kendi
    // seçim/taşıma davranışı o kare bastırılmalı).
    bool update(Pose& pose, const Ctx& c, Mode mode);
    void draw(ImDrawList* dl, const Pose& pose, const View& v, Mode mode, bool local) const;

    bool isDragging() const { return m_active != Part::None; }
    bool startedDrag() const { return m_started; }     // bu kare tutuldu
    bool finishedDrag() const { return m_finished; }   // bu kare bırakıldı → geri alma adımı
    void cancel() { m_active = Part::None; m_hot = Part::None; }

    // Ekran yardımcıları (görünüm ve seçim çizimleri de kullanır).
    static bool project(const View& v, const glm::vec3& world, glm::vec2& screen);
    static void ray(const View& v, const glm::vec2& screen, glm::vec3& origin, glm::vec3& dir);
    // Dünyada `pixels` piksel boyunda görünen uzunluk (nesnenin derinliğinde).
    static float pixelsToWorld(const View& v, const glm::vec3& at, float pixels);

private:
    enum class Part { None, X, Y, Z, XY, XZ, YZ, Center, RingX, RingY, RingZ, RingView, Uniform };

    Part hitTest(const Pose& pose, const View& v, const glm::vec2& mouse, Mode mode, bool local) const;
    glm::vec3 axisOf(Part part, const glm::quat& rotation, bool local) const;

    Part m_hot = Part::None;
    Part m_active = Part::None;
    bool m_started = false;
    bool m_finished = false;
    bool m_local = false;

    // Sürükleme başı
    Pose      m_start;
    glm::vec3 m_startHit{ 0.f };
    float     m_startParam = 0.f;
    float     m_startAngle = 0.f;
    float     m_lastAngle = 0.f;
    float     m_accumAngle = 0.f;
    glm::vec2 m_startMouse{ 0.f };
    float     m_length = 1.f;     // tutamaç boyu (dünya)
};

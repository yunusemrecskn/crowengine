#pragma once
// 3D fizik (Jolt): gövde, çarpıştırıcı, karakter gövdesi. Toplayıcı: Scene/Components/Components.h
// Birimler metre, kilogram, saniye; açılar derece. Çarpışma katmanı bitleri
// 2D ile ortaktır (CollisionLayer, PhysicsComponents.h).
#include "Scene/Components/PhysicsComponents.h"
#include <glm/glm.hpp>
#include <cstdint>

// ─── RigidBody3D: 3D fizik gövdesi ───────────────────────────────────────
//  Şekli nesnenin 3D çarpıştırıcısıdır (Collider3D). Kendi gövdesi olmayan
//  alt nesnelerin çarpıştırıcıları da bu gövdeye eklenir (bileşik şekil:
//  araba gövdesi + tampon kutuları). Gövdesiz çarpıştırıcı statik sayılır.
//    Static    : hiç kıpırdamaz (zemin, duvar).
//    Dynamic   : yerçekimi ve çarpışmalarla hareket eder (kutu, top, sandık).
//    Kinematic : yalnız oyun kodu ya da animasyon taşır; itilmez ama iter
//                (asansör, kayan kapı, dönen engel).
struct RigidBody3DComponent {
    enum class BodyType { Static, Dynamic, Kinematic };
    BodyType type = BodyType::Dynamic;
    float    mass = 1.f;              // kg (dinamik gövde)
    float    gravityScale = 1.f;      // sahnenin 3D yerçekimi × bu (0 = süzülür)
    float    linearDamping = 0.05f;   // hareketi yavaşlatır (hava sürtünmesi benzeri)
    float    angularDamping = 0.05f;
    // Bu eksenler çevresinde dönmez (devrilmeyen fıçı, yalnız Y'de dönen araç).
    bool     lockRotationX = false;
    bool     lockRotationY = false;
    bool     lockRotationZ = false;
    // Hızlı nesne: ince duvarın içinden geçmez (sürekli çarpışma, daha pahalı).
    bool     continuous = false;
    // Durunca uyur; bir şey çarpınca kendiliğinden uyanır.
    bool     canSleep = true;
};

// ─── Collider3D: 3D çarpıştırıcı ─────────────────────────────────────────
//  Boyutlar nesnenin ölçeğiyle çarpılır (1×1×1 kutu, ölçeği 2 olan küpü
//  tam örter). Mesh ve dışbükey kabuk, nesnenin Mesh bileşenindeki şekli
//  kullanır: Mesh yalnız kıpırdamayan (statik/kinematik) gövdelerde çarpışır,
//  dinamik gövdede kendiliğinden dışbükey kabuğa döner.
struct Collider3DComponent {
    enum class Shape { Box, Sphere, Capsule, Cylinder, ConvexHull, Mesh };
    Shape     shape = Shape::Box;
    glm::vec3 size = { 1.f, 1.f, 1.f };     // Kutu: kenar uzunlukları
    float     radius = 0.5f;                // Küre, kapsül, silindir
    float     height = 2.f;                 // Kapsül, silindir: uçlar dahil boy (Y ekseni)
    glm::vec3 offset = { 0.f, 0.f, 0.f };   // nesneye göre merkez (yerel)
    float     friction = 0.5f;
    float     restitution = 0.f;            // sekme 0..1
    // Tetik alanı: çarpışmaz, yalnız giren/çıkanı bildirir (Script::onCollision).
    bool      isTrigger = false;
    std::uint16_t categoryBits = CollisionLayer::Default;
    std::uint16_t maskBits     = CollisionLayer::All;
};

// ─── CharacterBody3D: 3D karakter gövdesi ────────────────────────────────
//  Godot CharacterBody3D::move_and_slide karşılığı. Script hızı yazar ve her
//  karede Script::moveAndSlide3D(dt) çağırır: karakter engele kadar ilerler,
//  duvar boyunca kayar, basamağa çıkar, yokuşta zeminde kalır ve dinamik
//  nesneleri iter. Şekli nesnenin Collider3D'sidir (kapsül önerilir); yoksa
//  0,5 m yarıçaplı, 2 m boylu, nesnenin merkezinde bir kapsül kullanılır.
//  Fizik gövdesi (RigidBody3D) gerekmez.
struct CharacterBody3DComponent {
    glm::vec3 velocity = { 0.f, 0.f, 0.f };   // m/sn; çarpışmada kırpılır
    float gravityScale = 1.f;      // havadayken sahnenin 3D yerçekimi × bu (0 = kapalı)
    float floorMaxAngle = 45.f;    // derece; daha dik yüzey duvar sayılır
    float stepHeight = 0.3f;       // m; bu kadar yüksek basamağa kendiliğinden çıkar
    float floorSnap = 0.3f;        // m; yokuş/basamak inerken zeminde kalma payı
    float mass = 70.f;             // kg; durduğu nesneye ağırlık, ittiği nesneye güç
    float pushForce = 1.f;         // dinamik nesneleri itme gücü (0 = itemez)

    // ── Durum (moveAndSlide3D yazar; kaydedilmez) ──────────────────────
    bool      onFloor = false;
    bool      onWall = false;
    bool      onCeiling = false;
    glm::vec3 floorNormal = { 0.f, 1.f, 0.f };
    glm::vec3 wallNormal = { 0.f, 0.f, 0.f };
    glm::vec3 platformVelocity = { 0.f, 0.f, 0.f };   // üstünde durduğu gövdenin hızı
};

// ─── Joint3D: 3D eklem (Godot HingeJoint3D, PinJoint3D, SliderJoint3D...) ─
//  Bu nesnenin 3D fizik gövdesini başka bir gövdeye (connectedTo: adı ya da
//  grubu) ya da boşsa dünyaya bağlar. İki nesnenin de gövdesi olmalı (en az
//  biri dinamik). Kurulduğu andaki duruş eklemin sıfırıdır: menteşenin açısı,
//  rayın konumu oradan ölçülür (sınırlar ya da gövdenin ayarları değişince de
//  aynı kalır; nokta, eksen ya da tür değişirse yeni duruş sıfır olur).
//  Nokta ve eksen bu nesneye göredir.
//    Hinge   : menteşe — eksen çevresinde döner (kapı, tekerlek, değirmen)
//    Ball    : bilye — nokta çevresinde her yöne döner (sarkaç, zincir);
//              sınır açıksa eksenden en çok "üst" derece sapar (koni)
//    Slider  : ray — yalnız eksen boyunca kayar (asansör, piston, çekmece)
//    Fixed   : kaynak — birlikte hareket eder (kırılınca dağılan yapı)
//    Spring  : yay — iki nokta arası "boy"a doğru çeker (amortisör)
//    Rope    : ip — en çok "boy" kadar uzaklaşır, gevşeyebilir
//  Yay ve ipin öbür ucu bağlı nesnede connectedAnchor'dur; dünyaya bağlıysa
//  bu nesnenin bağlantı noktasından connectedAnchor kadar ötedeki sabit nokta
//  (dünya eksenleri: (0, 2, 0) → 2 m yukarıdan sarkar).
//  Açılar derece, uzunluklar metre, hızlar derece/sn ya da m/sn.
enum class JointType3D { Hinge, Ball, Slider, Fixed, Spring, Rope };

struct Joint3DComponent {
    JointType3D type = JointType3D::Hinge;
    std::string connectedTo;                         // boş → dünyaya
    glm::vec3   anchor = { 0.f, 0.f, 0.f };          // bu nesnede (yerel, m)
    glm::vec3   connectedAnchor = { 0.f, 0.f, 0.f }; // Spring/Rope: öbür uç (bkz. üstte)
    glm::vec3   axis = { 0.f, 1.f, 0.f };            // Hinge: dönme, Slider: kayma, Ball: koni ekseni
    bool        collideConnected = false;            // bağlı iki gövde birbirine çarpsın mı

    // Hinge: açı (derece; alt ≤ 0 ≤ üst), Slider: konum (m), Ball: koni yarım açısı (üst)
    bool  useLimits = false;
    float lower = -45.f;
    float upper = 45.f;
    // Motor (Hinge, Slider): sabit hızla döndürür/kaydırır
    bool  motor = false;
    float motorSpeed = 90.f;          // derece/sn (Hinge) ya da m/sn (Slider)
    float maxMotorForce = 500.f;      // N·m (Hinge) ya da N (Slider)
    // Spring, Rope: boy (0 → kurulduğu andaki uzaklık)
    float length = 0.f;
    // Spring: sertlik (Hz; 0 → katı çubuk) ve sönüm (0 = hiç, 1 = salınımsız)
    float stiffness = 4.f;
    float damping = 0.5f;
    // Kopma: eklem bu kuvveti (N) ya da torku (N·m) aşınca kopar (0 = kopmaz).
    float breakForce = 0.f;

    // ── Durum (fizik yazar; kaydedilmez) ───────────────────────────────
    bool         broken = false;                     // koptu: yeniden kurulmaz
    float        runtimeRestLength = -1.f;           // ilk kurulumda ölçülen boy
    entt::entity runtimeConnected = entt::null;      // ilk kurulumda bulunan nesne
    std::string  runtimeConnectedName;              // çözümlenen connectedTo, canlı eklemden bağımsız
    bool         runtimeConnectedResolved = false;
};

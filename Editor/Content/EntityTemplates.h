#pragma once
#include "Editor/UI/EditorWidgets.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <string>

class Scene;

// ══════════════════════════════════════════════════════════════════════════════
//  EntityTemplates — Hazır nesneler ve hazır sahneler
//
//  "Yeni nesne" menüsü Hiyerarşi'nin + düğmesinde ve sahnedeki sağ tık
//  menüsünde AYNIDIR; nesne istenen noktada (görünen alanın ortası ya da
//  tıklanan yer) oluşur. Hazır sahneler "Yeni Sahne" penceresindeki
//  şablonlardır. Hiçbiri belirli bir oyunu ya da script'i varsaymaz.
// ══════════════════════════════════════════════════════════════════════════════
namespace EntityTemplates {

enum class Kind {
    Empty, Sprite, Text, HudText, Camera,
    PhysicsBox, Platform, Trigger, Character, OneWayPlatform, MovingPlatform,
    Particles, Tilemap, GPUFire, GPURain, GPUBurst, MiniMap,
    Light, Occluder,
    Polygon, Line,
    // Arayüz (UI): ekrana sabit, çapalı kutular
    UIPanel, UILabel, UIButton, UIImage, UIProgress, UISlider, UICheckBox,
    UIVBox, UIHBox, UIScroll, UILineEdit, UIDropdown, UITabs, UIMenu,
    // 3D: şekiller (zemine oturur), kamera, ışıklar, kameraya dönen sprite
    Cube3D, Sphere3D, Plane3D, Cylinder3D, Capsule3D, Cone3D, Torus3D,
    Camera3D, Sun3D, PointLight3D, SpotLight3D, Sprite3D,
    // 3D fizik: düşen küp ve top, karakter, tetik alanı
    PhysicsCube3D, PhysicsBall3D, Character3D, Trigger3D,
    // 3D efektler: parçacık yayıcıları
    Fire3D, Smoke3D,
};

// Arayüz nesnesi mi (seçili arayüz nesnesinin içine eklenir)?
bool isUIKind(Kind kind);
// 3D nesne mi (3D görünümde, 3D noktada oluşur)?
bool is3DKind(Kind kind);
// Görünümden bağımsız nesne (boş nesne): 2D ve 3D görünümde yerinde oluşur.
bool isNeutralKind(Kind kind);
// create + arayüz nesnesi seçili bir panelin/kapsayıcının içine konur (Godot gibi).
entt::entity createFor(Scene& scene, Kind kind, const glm::vec2& position, entt::entity selected);
entt::entity createFor(Scene& scene, Kind kind, const glm::vec3& position, entt::entity selected);
// Metin şablonları için projedeki font (kökteki tercih edilir; yoksa boş).
std::string defaultFontPath();

// Nesne oluşturur ve seçilmesi için döndürür.
entt::entity create(Scene& scene, Kind kind, const glm::vec2& position);
// 3D konumla (3D şekiller zemine oturur: kutularının altı bu noktadadır).
entt::entity create(Scene& scene, Kind kind, const glm::vec3& position);

// Kategorilere ayrılmış menü öğelerini çizer (açık bir popup/menü içinde).
// Bir öğe seçildiyse chosen yazılır ve true döner.
bool drawMenu(Kind& chosen);

// ── Hazır sahneler ─────────────────────────────────────────────────────────
enum class SceneKind { Empty, Platformer, TopDown, Menu, World3D, Iso25D, COUNT };

struct SceneInfo {
    const char*   title;
    const char*   description;
    EditorUI::Icon icon;
};
const SceneInfo& sceneInfo(SceneKind kind);

// Boş bir sahneyi şablona göre doldurur (kamera her şablonda vardır).
void buildScene(Scene& scene, SceneKind kind);

} // namespace EntityTemplates

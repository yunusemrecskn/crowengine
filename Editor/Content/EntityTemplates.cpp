#include "Editor/Content/EntityTemplates.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorWidgets.h"
#include "Editor/Tools/TextSearch.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/Components/Components.h"
#include "Assets/AssetManager.h"
#include "Renderer/Renderer2D.h"
#include "SceneRender/SubViewports.h"
#include "Renderer3D/MeshLibrary.h"
#include "Physics/PhysicsWorld3D.h"
#include <imgui.h>
#include <iterator>
#include <string>

namespace EntityTemplates {
namespace {

using EditorUI::Icon;

// Metin şablonları için projedeki bir font: kökteki bir font tercih edilir
// (editörün kendi fontları Assets/fonts altındadır). Font yoksa metin, font
// seçilene kadar görünmez.
std::string projectFont() {
    const auto& fonts = EditorUI::ProjectFiles(EditorUI::AssetKind::Font);
    for (const std::string& f : fonts)
        if (f.find('/') == std::string::npos) return f;
    return fonts.empty() ? std::string{} : fonts.front();
}

TextComponent& addText(Entity& e, const std::string& text, float fontSize) {
    auto& t = e.addComponent<TextComponent>();
    t.text = text;
    t.fontPath = projectFont();
    t.fontSize = fontSize;
    t.layer = 6;
    t.centered = true;
    if (!t.fontPath.empty()) t.font = AssetManager::loadFont(t.fontPath, fontSize);
    return t;
}

SpriteComponent& addSprite(Entity& e, glm::vec2 size, glm::vec4 color, int layer = 1) {
    auto& sp = e.addComponent<SpriteComponent>();
    sp.textureID = Renderer2D::getWhiteTextureID();
    sp.size = size;
    sp.color = color;
    sp.layer = layer;
    return sp;
}

void addBody(Entity& e, RigidBodyComponent::BodyType type, glm::vec2 size,
             bool sensor = false, bool fixedRotation = false) {
    auto& rb = e.addComponent<RigidBodyComponent>();
    rb.type = type;
    rb.fixedRotation = fixedRotation;
    auto& bc = e.addComponent<BoxColliderComponent>();
    bc.size = size;
    bc.isSensor = sensor;
}

struct Item { Kind kind; const char* label; Icon icon; const char* tip; };

bool iconItem(const Item& item) {
    const auto& pal = EditorTheme::pal();
    ImGui::PushID(static_cast<int>(item.kind));
    const bool clicked = ImGui::Selectable("##item", false, 0, ImVec2(230.f, 26.f));
    const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cy = (mn.y + mx.y) * 0.5f;
    EditorUI::DrawIcon(dl, item.icon, ImVec2(mn.x + 12.f, cy), 6.5f,
                       EditorTheme::U32(pal.accent), 1.6f);
    const char* label = tr(item.label);
    const ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(mn.x + 28.f, cy - ts.y * 0.5f), EditorTheme::U32(pal.text), label);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tr(item.tip));
    ImGui::PopID();
    return clicked;
}

// Arayüz kutusu: ekranın ortasına tutunur.
Entity uiNode(Scene& scene, const char* name, glm::vec2 size,
              UIMouseFilter filter = UIMouseFilter::Stop) {
    Entity e = scene.createEntity(name);
    auto& r = e.addComponent<UIRectComponent>();
    r.setAnchored({ 0.5f, 0.5f }, size);
    r.mouseFilter = filter;
    return e;
}

UIButtonComponent& addButton(Entity& e, const char* text) {
    auto& b = e.addComponent<UIButtonComponent>();
    b.text = text;
    b.fontPath = projectFont();
    return b;
}

} // namespace

std::string defaultFontPath() { return projectFont(); }

bool isUIKind(Kind kind) {
    return kind >= Kind::UIPanel && kind <= Kind::UIMenu;
}
bool is3DKind(Kind kind) { return kind >= Kind::Cube3D && kind <= Kind::Smoke3D; }
bool isNeutralKind(Kind kind) { return kind == Kind::Empty; }

entt::entity createFor(Scene& scene, Kind kind, const glm::vec2& position, entt::entity selected) {
    return createFor(scene, kind, glm::vec3(position, 0.f), selected);
}

entt::entity createFor(Scene& scene, Kind kind, const glm::vec3& position, entt::entity selected) {
    const entt::entity e = create(scene, kind, position);
    auto& reg = scene.getRegistry();
    if (isUIKind(kind) && e != entt::null && selected != entt::null && reg.valid(selected) &&
        reg.any_of<UIPanelComponent, UIContainerComponent, UIScrollComponent, UITabsComponent>(selected))
    {
        Hierarchy::setParent(reg, e, selected, /*keepWorld=*/false);
        Hierarchy::makeNameUnique(reg, e);   // yeni kardeşleri arasında
    }
    return e;
}

namespace {
entt::entity createRaw(Scene& scene, Kind kind, const glm::vec3& at3);
} // namespace

// Yeni nesnenin adı kardeşleri arasında benzersizdir ("Sprite", "Sprite 2"...).
entt::entity create(Scene& scene, Kind kind, const glm::vec2& at) {
    return create(scene, kind, glm::vec3(at, 0.f));
}

entt::entity create(Scene& scene, Kind kind, const glm::vec3& at) {
    const entt::entity e = createRaw(scene, kind, at);
    if (e != entt::null) Hierarchy::makeNameUnique(scene.getRegistry(), e);
    return e;
}

namespace {
// 3D şekil: kutusunun altı verilen noktada (zemine oturur).
Entity addShape3D(Scene& scene, const char* name, PrimitiveShape shape, const glm::vec3& at) {
    Entity e = scene.createEntity(name);
    auto& mr = e.addComponent<MeshRendererComponent>();
    mr.primitive = shape;
    const Bounds3D& b = MeshLibrary::primitiveData(shape).bounds;
    e.getComponent<TransformComponent>().position = at - glm::vec3(0.f, b.valid() ? b.min.y : 0.f, 0.f);
    return e;
}

Entity addLight3D(Scene& scene, const char* name, LightType3D type, const glm::vec3& at) {
    Entity e = scene.createEntity(name);
    auto& l = e.addComponent<Light3DComponent>();
    l.type = type;
    e.getComponent<TransformComponent>().position = at;
    return e;
}

entt::entity createRaw(Scene& scene, Kind kind, const glm::vec3& at3) {
    const glm::vec2 at(at3.x, at3.y);
    auto placed = [&](const char* name) {
        Entity e = scene.createEntity(name);
        e.getComponent<TransformComponent>().position = { at.x, at.y, 0.f };
        return e;
    };
    switch (kind) {
        case Kind::Cube3D:     return addShape3D(scene, tr("Küp"), PrimitiveShape::Cube, at3).getHandle();
        case Kind::Sphere3D:   return addShape3D(scene, tr("Küre"), PrimitiveShape::Sphere, at3).getHandle();
        case Kind::Cylinder3D: return addShape3D(scene, tr("Silindir"), PrimitiveShape::Cylinder, at3).getHandle();
        case Kind::Capsule3D:  return addShape3D(scene, tr("Kapsül"), PrimitiveShape::Capsule, at3).getHandle();
        case Kind::Cone3D:     return addShape3D(scene, tr("Koni"), PrimitiveShape::Cone, at3).getHandle();
        case Kind::Torus3D:    return addShape3D(scene, tr("Simit"), PrimitiveShape::Torus, at3).getHandle();
        case Kind::Plane3D: {
            // Üstünde durulur: ince kutu çarpıştırıcı (gövdesiz = sabit engel).
            Entity e = addShape3D(scene, tr("Zemin"), PrimitiveShape::Plane, at3);
            e.getComponent<TransformComponent>().scale = { 10.f, 1.f, 10.f };
            e.getComponent<MeshRendererComponent>().color = { 0.55f, 0.57f, 0.6f, 1.f };
            Physics3D::autoCollider(scene.getRegistry(), e.getHandle(), e.addComponent<Collider3DComponent>());
            return e.getHandle();
        }
        case Kind::PhysicsCube3D: {
            Entity e = addShape3D(scene, tr("Fizik Küpü"), PrimitiveShape::Cube, at3);
            e.getComponent<MeshRendererComponent>().color = { 0.93f, 0.62f, 0.3f, 1.f };
            e.addComponent<RigidBody3DComponent>();
            Physics3D::autoCollider(scene.getRegistry(), e.getHandle(), e.addComponent<Collider3DComponent>());
            return e.getHandle();
        }
        case Kind::PhysicsBall3D: {
            Entity e = addShape3D(scene, tr("Fizik Topu"), PrimitiveShape::Sphere, at3);
            e.getComponent<MeshRendererComponent>().color = { 0.36f, 0.62f, 0.95f, 1.f };
            e.addComponent<RigidBody3DComponent>();
            auto& c = e.addComponent<Collider3DComponent>();
            Physics3D::autoCollider(scene.getRegistry(), e.getHandle(), c);
            c.restitution = 0.5f;
            return e.getHandle();
        }
        case Kind::Character3D: {
            Entity e = addShape3D(scene, tr("Karakter 3D"), PrimitiveShape::Capsule, at3);
            e.getComponent<MeshRendererComponent>().color = { 0.45f, 0.8f, 0.55f, 1.f };
            e.addComponent<CharacterBody3DComponent>();
            auto& c = e.addComponent<Collider3DComponent>();
            c.shape = Collider3DComponent::Shape::Capsule;
            Physics3D::fitToMesh(scene.getRegistry(), e.getHandle(), c);
            c.categoryBits = CollisionLayer::Player;
            return e.getHandle();
        }
        case Kind::Trigger3D: {
            Entity e = scene.createEntity(tr("Tetik Alanı 3D"));
            e.getComponent<TransformComponent>().position = at3 + glm::vec3(0.f, 1.f, 0.f);
            auto& c = e.addComponent<Collider3DComponent>();
            c.size = { 2.f, 2.f, 2.f };
            c.isTrigger = true;
            return e.getHandle();
        }
        case Kind::Camera3D: {
            Entity e = scene.createEntity(tr("Kamera 3D"));
            auto& t = e.getComponent<TransformComponent>();
            t.position = at3 + glm::vec3(0.f, 2.f, 6.f);
            t.rotation = { -15.f, 0.f, 0.f };
            e.addComponent<Camera3DComponent>().primary = scene.getPrimaryCamera3D() == entt::null;
            return e.getHandle();
        }
        case Kind::Sun3D: {
            Entity e = addLight3D(scene, tr("Güneş"), LightType3D::Directional, at3 + glm::vec3(0.f, 6.f, 0.f));
            e.getComponent<TransformComponent>().rotation = { -50.f, -30.f, 0.f };
            e.getComponent<Light3DComponent>().castShadows = true;
            return e.getHandle();
        }
        case Kind::PointLight3D: {
            Entity e = addLight3D(scene, tr("Nokta Işık"), LightType3D::Point, at3 + glm::vec3(0.f, 2.f, 0.f));
            e.getComponent<Light3DComponent>().range = 8.f;
            return e.getHandle();
        }
        case Kind::SpotLight3D: {
            Entity e = addLight3D(scene, tr("Spot Işık"), LightType3D::Spot, at3 + glm::vec3(0.f, 4.f, 0.f));
            e.getComponent<TransformComponent>().rotation = { -90.f, 0.f, 0.f };   // aşağı bakar
            e.getComponent<Light3DComponent>().range = 12.f;
            return e.getHandle();
        }
        case Kind::Fire3D: {
            Entity e = scene.createEntity(tr("Ateş 3D"));
            e.getComponent<TransformComponent>().position = at3;
            auto& p = e.addComponent<ParticleEmitter3DComponent>();
            p.rate = 60.f;
            p.maxParticles = 200;
            p.lifeMin = 0.5f;
            p.lifeMax = 1.1f;
            p.shape = EmitShape3D::Sphere;
            p.radius = 0.15f;
            p.spread = 15.f;
            p.speedMin = 0.6f;
            p.speedMax = 1.4f;
            p.gravity = { 0.f, 0.6f, 0.f };   // sıcak hava yükselir
            p.sizeStart = 0.35f;
            p.sizeEnd = 0.05f;
            p.colorStart = { 1.f, 0.75f, 0.3f, 1.f };
            p.colorEnd = { 0.9f, 0.2f, 0.05f, 0.f };
            return e.getHandle();
        }
        case Kind::Smoke3D: {
            Entity e = scene.createEntity(tr("Duman 3D"));
            e.getComponent<TransformComponent>().position = at3;
            auto& p = e.addComponent<ParticleEmitter3DComponent>();
            p.rate = 12.f;
            p.maxParticles = 120;
            p.lifeMin = 2.f;
            p.lifeMax = 3.5f;
            p.shape = EmitShape3D::Sphere;
            p.radius = 0.2f;
            p.spread = 25.f;
            p.speedMin = 0.4f;
            p.speedMax = 0.8f;
            p.gravity = { 0.f, 0.15f, 0.f };
            p.drag = 0.3f;
            p.sizeStart = 0.4f;
            p.sizeEnd = 1.4f;
            p.colorStart = { 0.55f, 0.55f, 0.55f, 0.6f };
            p.colorEnd = { 0.35f, 0.35f, 0.35f, 0.f };
            p.additive = false;
            p.lit = true;
            return e.getHandle();
        }
        case Kind::Sprite3D: {
            Entity e = scene.createEntity(tr("Sprite 3D"));
            e.getComponent<TransformComponent>().position = at3 + glm::vec3(0.f, 0.5f, 0.f);
            addSprite(e, { 100.f, 100.f }, { 1.f, 1.f, 1.f, 1.f });
            e.addComponent<Sprite3DComponent>().billboard = Billboard3D::AxisY;
            return e.getHandle();
        }
        case Kind::Empty: {
            Entity e = placed(tr("Yeni Nesne"));
            e.getComponent<TransformComponent>().position = at3;
            return e.getHandle();
        }
        case Kind::Sprite: {
            Entity e = placed(tr("Sprite"));
            addSprite(e, { 64.f, 64.f }, { 1.f, 1.f, 1.f, 1.f });
            return e.getHandle();
        }
        case Kind::Text: {
            Entity e = placed(tr("Metin"));
            addText(e, tr("Metin"), 32.f);
            return e.getHandle();
        }
        case Kind::HudText: {
            // Ekrana sabit: konum, sol üst köşeden piksel cinsinden kaymadır.
            Entity e = scene.createEntity(tr("Ekran Metni"));
            e.getComponent<TransformComponent>().position = { 24.f, -24.f, 0.f };
            auto& t = addText(e, tr("Skor: 0"), 28.f);
            t.centered = false;
            t.screenSpace = true;
            t.anchor = { 0.f, 1.f };
            t.layer = 20;
            return e.getHandle();
        }
        case Kind::Camera: {
            Entity e = placed(tr("Kamera"));
            e.addComponent<CameraComponent>().primary = (scene.getPrimaryCamera() == entt::null);
            return e.getHandle();
        }
        case Kind::PhysicsBox: {
            Entity e = placed(tr("Fizik Kutusu"));
            addSprite(e, { 48.f, 48.f }, { 0.95f, 0.62f, 0.30f, 1.f }, 2);
            addBody(e, RigidBodyComponent::BodyType::Dynamic, { 48.f, 48.f });
            return e.getHandle();
        }
        case Kind::Platform: {
            Entity e = placed(tr("Zemin"));
            addSprite(e, { 320.f, 32.f }, { 0.36f, 0.45f, 0.56f, 1.f });
            addBody(e, RigidBodyComponent::BodyType::Static, { 320.f, 32.f });
            return e.getHandle();
        }
        case Kind::Character: {
            // Kodla yürütülen karakter: kapsül + kinematik gövde + Karakter
            // Gövdesi. Script'te setVelocityX(...) ve moveAndSlide(dt).
            Entity e = placed(tr("Karakter"));
            addSprite(e, { 32.f, 48.f }, { 0.36f, 0.78f, 0.95f, 1.f }, 3);
            auto& rb = e.addComponent<RigidBodyComponent>();
            rb.type = RigidBodyComponent::BodyType::Kinematic;
            rb.fixedRotation = true;
            auto& c = e.addComponent<CapsuleColliderComponent>();
            c.radius = 15.f;
            c.height = 48.f;
            c.categoryBits = CollisionLayer::Player;
            e.addComponent<CharacterBodyComponent>();
            return e.getHandle();
        }
        case Kind::OneWayPlatform: {
            Entity e = placed(tr("Tek yönlü platform"));
            addSprite(e, { 160.f, 16.f }, { 0.55f, 0.48f, 0.36f, 1.f });
            addBody(e, RigidBodyComponent::BodyType::Static, { 160.f, 16.f });
            e.getComponent<BoxColliderComponent>().oneWay = true;
            return e.getHandle();
        }
        case Kind::MovingPlatform: {
            // Yol + yolu gidip gelen kinematik platform (üstündekini taşır).
            Entity rail = placed(tr("Hareketli platform"));
            rail.addComponent<Path2DComponent>().points = { { 0.f, 0.f }, { 192.f, 0.f } };
            Entity e = scene.createChild(rail.getHandle(), tr("Platform"));
            addSprite(e, { 128.f, 16.f }, { 0.45f, 0.55f, 0.62f, 1.f });
            addBody(e, RigidBodyComponent::BodyType::Kinematic, { 128.f, 16.f });
            auto& f = e.addComponent<PathFollow2DComponent>();
            f.speed = 80.f;
            f.endMode = PathFollow2DComponent::EndMode::PingPong;
            return rail.getHandle();
        }
        case Kind::MiniMap: {
            // Alt görüntü (geniş bakış) + sağ üst köşede çerçeveli ekranı.
            auto& reg = scene.getRegistry();
            Entity view = placed(tr("Mini Harita"));
            auto& v = view.addComponent<SubViewportComponent>();
            v.width = 384;
            v.height = 216;
            v.zoom = 0.22f;
            v.background = SubViewportComponent::Background::Color;
            // Çerçeve 312 × 181 (16:9 + 6 birim kenar); sağ üstten 16 birim içeride.
            const glm::vec2 frameSize{ 312.f, 181.f };
            Entity frame = uiNode(scene, tr("Mini Harita Çerçevesi"), frameSize, UIMouseFilter::Ignore);
            frame.getComponent<UIRectComponent>().setAnchored(
                { 1.f, 1.f }, frameSize, { -16.f - frameSize.x * 0.5f, -16.f - frameSize.y * 0.5f });
            auto& panel = frame.addComponent<UIPanelComponent>().style;
            panel.cornerRadius = 10.f;
            panel.borderWidth = 2.f;
            panel.borderColor = { 1.f, 1.f, 1.f, 0.35f };
            auto& c = frame.addComponent<UIContainerComponent>();
            c.type = UIContainerComponent::Type::Margin;
            c.padding = { 6.f, 6.f, 6.f, 6.f };
            Entity image = uiNode(scene, tr("Mini Harita Ekranı"), { 0.f, 0.f }, UIMouseFilter::Ignore);
            auto& im = image.addComponent<UIImageComponent>();
            im.texturePath = std::string(SubViewports::kPrefix) + tr("Mini Harita");
            im.keepAspect = false;
            Hierarchy::setParent(reg, image.getHandle(), frame.getHandle());
            return view.getHandle();
        }
        case Kind::Trigger: {
            // Görünmez alan: oyuncu girince script'te overlaps(...) ile yakalanır.
            Entity e = placed(tr("Tetik Alanı"));
            addBody(e, RigidBodyComponent::BodyType::Static, { 96.f, 96.f }, /*sensor=*/true);
            return e.getHandle();
        }
        case Kind::Particles: {
            Entity e = placed(tr("Parçacık Yayıcı"));
            auto& em = e.addComponent<ParticleEmitterComponent>();
            em.emissionRate = 60.f;
            em.lifeMin = 0.5f; em.lifeMax = 1.0f;
            em.velMin = { -30.f,  70.f };
            em.velMax = {  30.f, 160.f };
            em.gravity = 40.f;
            em.sizeStart = 14.f; em.sizeEnd = 0.f;
            em.colorStart = { 1.f, 0.75f, 0.20f, 0.95f };
            em.colorEnd   = { 0.9f, 0.10f, 0.05f, 0.f };
            em.blend = BlendMode::Add;   // ateş üst üste bindikçe parlar
            em.unshaded = true;          // karanlıkta da kendi renginde yanar
            return e.getHandle();
        }
        case Kind::GPUFire: {
            Entity e = placed(tr("GPU Ateş"));
            auto& g = e.addComponent<GPUParticlesComponent>();
            g.amount = 3000;
            g.lifetime = 1.1f;
            g.shape = GPUParticlesComponent::Shape::Circle;
            g.extents = { 18.f, 18.f };
            g.spread = 12.f;
            g.speedMin = 60.f; g.speedMax = 140.f;
            g.gravity = { 0.f, 60.f };
            g.damping = 0.6f;
            g.sizeStart = 22.f; g.sizeEnd = 4.f; g.sizeRandom = 0.4f;
            g.colorStart = { 1.f, 0.72f, 0.25f, 0.9f };
            g.colorEnd = { 0.9f, 0.12f, 0.04f, 0.f };
            return e.getHandle();
        }
        case Kind::GPURain: {
            // Ekranın üstünde geniş kutu: binlerce damla, hıza hizalı çizgi, dolu başlar.
            Entity e = placed(tr("GPU Yağmur"));
            e.getComponent<TransformComponent>().position.y += 360.f;
            auto& g = e.addComponent<GPUParticlesComponent>();
            g.amount = 6000;
            g.lifetime = 1.4f;
            g.preprocess = 1.4f;
            g.shape = GPUParticlesComponent::Shape::Box;
            g.extents = { 900.f, 10.f };
            g.direction = -100.f; g.spread = 3.f;
            g.speedMin = 520.f; g.speedMax = 700.f;
            g.gravity = { 0.f, -200.f };
            g.alignToVelocity = true;
            g.sizeStart = g.sizeEnd = 2.5f;
            g.aspect = 9.f;   // 22 piksellik ince çizgi
            g.colorStart = { 0.7f, 0.82f, 1.f, 0.55f };
            g.colorEnd = { 0.7f, 0.82f, 1.f, 0.35f };
            g.blend = BlendMode::Mix;
            return e.getHandle();
        }
        case Kind::GPUBurst: {
            Entity e = placed(tr("GPU Patlama"));
            auto& g = e.addComponent<GPUParticlesComponent>();
            g.amount = 1500;
            g.lifetime = 0.9f;
            g.explosiveness = 1.f;
            g.oneShot = true;
            g.spread = 180.f;
            g.speedMin = 120.f; g.speedMax = 420.f;
            g.gravity = { 0.f, -300.f };
            g.damping = 1.2f;
            g.sizeStart = 10.f; g.sizeEnd = 1.f; g.sizeRandom = 0.5f;
            g.colorStart = { 1.f, 0.95f, 0.6f, 1.f };
            g.colorEnd = { 1.f, 0.35f, 0.1f, 0.f };
            return e.getHandle();
        }
        case Kind::Tilemap: {
            Entity e = placed(tr("Tilemap"));
            auto& tm = e.addComponent<TilemapComponent>();
            tm.width = 16; tm.height = 8;
            tm.cellSize = 32.f;
            tm.ensureSize();
            return e.getHandle();
        }
        case Kind::Light: {
            Entity e = placed(tr("Işık"));
            auto& l = e.addComponent<Light2DComponent>();
            l.color = { 1.f, 0.86f, 0.62f };   // sıcak lamba
            l.radius = 280.f;
            l.shadows = true;
            return e.getHandle();
        }
        case Kind::Polygon: {
            Entity e = placed(tr("Çokgen"));
            e.addComponent<Polygon2DComponent>().color = { 0.35f, 0.75f, 0.55f, 1.f };
            return e.getHandle();
        }
        case Kind::Line: {
            Entity e = placed(tr("Çizgi"));
            auto& l = e.addComponent<Line2DComponent>();
            l.width = 10.f;
            l.joint = Line2DComponent::Joint::Round;
            l.beginCap = l.endCap = Line2DComponent::Cap::Round;
            l.color = { 0.95f, 0.75f, 0.3f, 1.f };
            return e.getHandle();
        }
        case Kind::Occluder: {
            Entity e = placed(tr("Işık engelleyici"));
            auto& o = e.addComponent<LightOccluder2DComponent>();
            o.points = { { -32.f, -32.f }, { 32.f, -32.f }, { 32.f, 32.f }, { -32.f, 32.f } };
            return e.getHandle();
        }

        // ── Arayüz: konum ekranın ortasıdır (çapalar Inspector'da) ─────
        case Kind::UIPanel: {
            Entity e = uiNode(scene, tr("Panel"), { 360.f, 240.f });
            e.addComponent<UIPanelComponent>();
            return e.getHandle();
        }
        case Kind::UILabel: {
            Entity e = uiNode(scene, tr("Etiket"), { 240.f, 40.f }, UIMouseFilter::Ignore);
            auto& l = e.addComponent<UILabelComponent>();
            l.text = tr("Yazı");
            l.fontPath = projectFont();
            l.hAlign = UIAlign::Center;
            return e.getHandle();
        }
        case Kind::UIButton: {
            Entity e = uiNode(scene, tr("Düğme"), { 220.f, 52.f });
            addButton(e, tr("Düğme"));
            return e.getHandle();
        }
        case Kind::UIImage: {
            Entity e = uiNode(scene, tr("Resim"), { 128.f, 128.f }, UIMouseFilter::Ignore);
            e.addComponent<UIImageComponent>();
            return e.getHandle();
        }
        case Kind::UIProgress: {
            Entity e = uiNode(scene, tr("İlerleme"), { 280.f, 22.f }, UIMouseFilter::Ignore);
            e.addComponent<UIProgressBarComponent>().value = 60.f;
            return e.getHandle();
        }
        case Kind::UISlider: {
            Entity e = uiNode(scene, tr("Kaydırıcı"), { 280.f, 30.f });
            e.addComponent<UISliderComponent>();
            return e.getHandle();
        }
        case Kind::UICheckBox: {
            Entity e = uiNode(scene, tr("Onay Kutusu"), { 240.f, 34.f });
            auto& c = e.addComponent<UICheckBoxComponent>();
            c.fontPath = projectFont();
            return e.getHandle();
        }
        case Kind::UIVBox:
        case Kind::UIHBox: {
            const bool vertical = kind == Kind::UIVBox;
            Entity e = uiNode(scene, vertical ? tr("Dikey Kutu") : tr("Yatay Kutu"),
                              vertical ? glm::vec2(260.f, 200.f) : glm::vec2(420.f, 60.f),
                              UIMouseFilter::Ignore);
            auto& c = e.addComponent<UIContainerComponent>();
            c.type = vertical ? UIContainerComponent::Type::VBox : UIContainerComponent::Type::HBox;
            return e.getHandle();
        }
        case Kind::UIScroll: {
            // Panel + kaydırma kutusu; içinde tam kaplayan dikey kutu ve örnek satırlar.
            auto& reg = scene.getRegistry();
            Entity box = uiNode(scene, tr("Kaydırma Kutusu"), { 340.f, 260.f });
            box.addComponent<UIPanelComponent>();
            box.addComponent<UIScrollComponent>();
            Entity content = uiNode(scene, tr("İçerik"), { 0.f, 0.f }, UIMouseFilter::Ignore);
            content.getComponent<UIRectComponent>().setFullRect();
            auto& c = content.addComponent<UIContainerComponent>();
            c.type = UIContainerComponent::Type::VBox;
            c.spacing = 8.f;
            c.padding = { 14.f, 12.f, 14.f, 12.f };
            Hierarchy::setParent(reg, content.getHandle(), box.getHandle());
            for (int i = 1; i <= 10; ++i) {
                const std::string name = tr(tr("Satır ")) + std::to_string(i);
                Entity row = uiNode(scene, name.c_str(), { 0.f, 0.f }, UIMouseFilter::Ignore);
                auto& l = row.addComponent<UILabelComponent>();
                l.text = name;
                l.fontPath = projectFont();
                l.fontSize = 22.f;
                Hierarchy::setParent(reg, row.getHandle(), content.getHandle());
            }
            return box.getHandle();
        }
        case Kind::UILineEdit: {
            Entity e = uiNode(scene, tr("Metin Kutusu"), { 300.f, 44.f });
            e.addComponent<UILineEditComponent>().fontPath = projectFont();
            return e.getHandle();
        }
        case Kind::UIDropdown: {
            Entity e = uiNode(scene, tr("Açılır Liste"), { 260.f, 44.f });
            e.addComponent<UIDropdownComponent>().fontPath = projectFont();
            return e.getHandle();
        }
        case Kind::UITabs: {
            // Panel + sekmeler; iki örnek sayfa (sekme başlığı sayfanın adıdır).
            auto& reg = scene.getRegistry();
            Entity tabs = uiNode(scene, tr("Sekmeler"), { 460.f, 300.f });
            tabs.addComponent<UIPanelComponent>();
            tabs.addComponent<UITabsComponent>().fontPath = projectFont();
            for (const char* name : { tr("Ses"), tr("Görüntü") }) {
                Entity page = uiNode(scene, name, { 0.f, 0.f }, UIMouseFilter::Ignore);
                page.getComponent<UIRectComponent>().setFullRect();
                auto& c = page.addComponent<UIContainerComponent>();
                c.type = UIContainerComponent::Type::VBox;
                c.padding = { 18.f, 16.f, 18.f, 16.f };
                c.spacing = 10.f;
                Entity label = uiNode(scene, (std::string(name) + tr(tr(" ayarları"))).c_str(), { 0.f, 0.f }, UIMouseFilter::Ignore);
                auto& l = label.addComponent<UILabelComponent>();
                l.text = std::string(name) + tr(tr(" ayarları"));
                l.fontPath = projectFont();
                Hierarchy::setParent(reg, label.getHandle(), page.getHandle());
                Hierarchy::setParent(reg, page.getHandle(), tabs.getHandle());
            }
            return tabs.getHandle();
        }
        case Kind::UIMenu: {
            // Ortada panel: başlık ve üç düğme alt alta. İlk düğme klavye ve
            // gamepad odağını alır (ok tuşları + Enter hemen çalışır).
            auto& reg = scene.getRegistry();
            Entity menu = uiNode(scene, tr("Menü"), { 380.f, 0.f });
            menu.addComponent<UIPanelComponent>().style.cornerRadius = 16.f;
            auto& c = menu.addComponent<UIContainerComponent>();
            c.type = UIContainerComponent::Type::VBox;
            c.spacing = 14.f;
            c.padding = { 32.f, 28.f, 32.f, 32.f };
            Entity title = uiNode(scene, tr("Başlık"), { 0.f, 0.f }, UIMouseFilter::Ignore);
            auto& l = title.addComponent<UILabelComponent>();
            l.text = tr("Oyunum");
            l.fontPath = projectFont();
            l.fontSize = 44.f;
            l.hAlign = UIAlign::Center;
            title.getComponent<UIRectComponent>().minSize = { 0.f, 64.f };
            Hierarchy::setParent(reg, title.getHandle(), menu.getHandle());
            const char* names[] = { tr("Başla"), tr("Ayarlar"), tr("Çıkış") };
            for (int i = 0; i < 3; ++i) {
                Entity b = uiNode(scene, names[i], { 0.f, 0.f });
                addButton(b, names[i]);
                auto& br = b.getComponent<UIRectComponent>();
                br.minSize = { 0.f, 54.f };
                br.autoFocus = i == 0;
                Hierarchy::setParent(reg, b.getHandle(), menu.getHandle());
            }
            return menu.getHandle();
        }
    }
    return entt::null;
}
} // namespace

bool drawMenu(Kind& chosen) {
    static const Item kBasic[] = {
        { Kind::Empty,   "Boş nesne",    Icon::Box,    "Yalnız konumu olan nesne; bileşenleri sonra eklersin." },
        { Kind::Sprite,  "Sprite",       Icon::Scene,  "Görsel. Inspector'da bir resim seç." },
        { Kind::Text,    "Metin",        Icon::Text,   "Sahnede duran yazı." },
        { Kind::HudText, "Ekran metni",  Icon::Text,   "Kamerayla kaymayan arayüz yazısı (skor, can, süre)." },
        { Kind::Camera,  "Kamera",       Icon::Camera, "Oyunun ekranda neyi göstereceğini belirler." },
    };
    static const Item kShapes[] = {
        { Kind::Polygon, "Çokgen",       Icon::Polygon, "Noktalarla çizilen dolu şekil (arazi, platform)." },
        { Kind::Line,    "Çizgi",        Icon::Line,   "Kalın çizgi: yol, ip, lazer, kenarlık." },
    };
    static const Item kPhysics[] = {
        { Kind::PhysicsBox, "Fizik kutusu",   Icon::Box,       "Yerçekimiyle düşen, çarpışan kutu." },
        { Kind::Platform,   "Zemin / platform", Icon::Grid,    "Hareket etmeyen, üstünde durulabilen yüzey." },
        { Kind::OneWayPlatform, "Tek yönlü platform", Icon::Line, "Alttan zıplanınca geçilen, üstünde durulan platform." },
        { Kind::MovingPlatform, "Hareketli platform", Icon::Move, "Yol boyunca gidip gelen platform; üstündekini taşır.\n"
                                                                  "Yolun noktalarını Inspector'da düzenle." },
        { Kind::Character,  "Karakter",       Icon::Capsule,   "Kodla yürütülen oyuncu/düşman: duvarda durur,\n"
                                                               "yokuş çıkar (script'te moveAndSlide)." },
        { Kind::Trigger,    "Tetik alanı",    Icon::Crosshair, "Görünmez alan: içine girildiğini script yakalar." },
    };
    static const Item kMaps[] = {
        { Kind::Tilemap,   "Tilemap",         Icon::Grid,  "Karolarla boyanan harita (Tile Paleti)." },
        { Kind::MiniMap,   "Mini harita",     Icon::Monitor, "Alt görüntü + sağ üst köşede ekranı. Görüntü nesnesini\n"
                                                             "oyuncunun çocuğu yap: harita onu izler." },
    };
    static const Item kEffects[] = {
        { Kind::Particles, "Parçacık yayıcı", Icon::Spark, "Ateş, duman, kıvılcım gibi efektler." },
        { Kind::GPUFire,   "GPU ateş",        Icon::Spark, "GPU parçacıkları: binlerce parçacıklı ateş." },
        { Kind::GPURain,   "GPU yağmur",      Icon::Spark, "Ekran boyu yağmur (6000 damla, dolu başlar)." },
        { Kind::GPUBurst,  "GPU patlama",     Icon::Spark, "Tek seferlik patlama; Inspector'da Baştan ile yeniden." },
    };
    static const Item kLights[] = {
        { Kind::Light,    "Işık",             Icon::Light, "Çevresini aydınlatan, gölge düşüren 2D ışık.\n"
                                                           "Karanlık için Sahne → Görüntü → Ortam ışığı." },
        { Kind::Occluder, "Işık engelleyici", Icon::Box,   "Işığı kesen çokgen (duvar, sütun, kutu)." },
    };
    static const Item k3DShapes[] = {
        { Kind::Cube3D,     "Küp",       Icon::Cube, "Birim küp (1 m). Malzemesi Inspector'da: renk, doku, metal, pürüzlülük." },
        { Kind::Sphere3D,   "Küre",      Icon::Cube, "Birim küre (1 m çap)." },
        { Kind::Plane3D,    "Zemin",     Icon::Grid, "10 × 10 m düz zemin; üstünde durulur (çarpıştırıcılı)." },
        { Kind::Cylinder3D, "Silindir",  Icon::Cube, "1 m çaplı, 1 m boyunda silindir." },
        { Kind::Capsule3D,  "Kapsül",    Icon::Capsule, "Karakter gövdesi için kapsül." },
        { Kind::Cone3D,     "Koni",      Icon::Cube, "1 m çaplı koni." },
        { Kind::Torus3D,    "Simit",     Icon::Cube, "Halka (simit) şekli." },
    };
    static const Item k3DPhysics[] = {
        { Kind::PhysicsCube3D, "Fizik küpü",     Icon::Box,       "Yerçekimiyle düşen, çarpışan, devrilen küp." },
        { Kind::PhysicsBall3D, "Fizik topu",     Icon::Box,       "Zıplayan, yuvarlanan top." },
        { Kind::Character3D,   "Karakter 3D",    Icon::Capsule,   "Kodla yürütülen oyuncu/düşman: duvar boyunca kayar,\n"
                                                                  "basamak çıkar (script'te moveAndSlide3D)." },
        { Kind::Trigger3D,     "Tetik alanı 3D", Icon::Crosshair, "Görünmez alan: içine girildiğini script yakalar (onCollision)." },
    };
    static const Item k3DScene[] = {
        { Kind::Camera3D,     "Kamera 3D",  Icon::Camera, "3D dünyayı gösteren kamera (perspektif ya da ortografik).\n"
                                                         "Takip: bir nesnenin adını yaz, kamera onu izler." },
        { Kind::Sun3D,        "Güneş",      Icon::Light, "Yönlü ışık: bütün sahneyi aynı açıdan aydınlatır, gölge düşürür." },
        { Kind::PointLight3D, "Nokta ışık", Icon::Light, "Her yöne yayılan lamba (menzil metre)." },
        { Kind::SpotLight3D,  "Spot ışık",  Icon::Light, "Koni biçiminde ışık (el feneri, sahne ışığı)." },
        { Kind::Sprite3D,     "Sprite 3D",  Icon::Scene, "3D dünyada duran resim; kameraya döner (2.5D karakter, ağaç)." },
    };
    static const Item k3DEffects[] = {
        { Kind::Fire3D,  "Ateş 3D",  Icon::Spark, "Yükselen, toplamalı parlayan alev parçacıkları." },
        { Kind::Smoke3D, "Duman 3D", Icon::Spark, "Yavaşça büyüyüp sönen, ışıkla aydınlanan duman." },
    };
    static const Item kUIControls[] = {
        { Kind::UIButton,   "Düğme",         Icon::UIButton,   "Fareyle, klavyeyle ya da gamepad'le basılır." },
        { Kind::UILabel,    "Etiket",        Icon::Text,       "Kutuya hizalı yazı (satır kaydırma dahil)." },
        { Kind::UIImage,    "Resim",         Icon::UIImage,    "Arayüzde resim (ikon, logo, portre)." },
        { Kind::UIProgress, "İlerleme çubuğu", Icon::UIProgress, "Can, yükleme, deneyim çubuğu." },
        { Kind::UISlider,   "Kaydırıcı",     Icon::UISlider,   "Sürüklenen değer (ses düzeyi, parlaklık)." },
        { Kind::UICheckBox, "Onay kutusu",   Icon::UICheck,    "Açık/kapalı ayar (tam ekran, altyazı)." },
        { Kind::UILineEdit, "Metin kutusu",  Icon::Text,       "Oyuncunun yazdığı tek satır (isim, sohbet, parola).\n"
                                                               "Script'te onTextSubmitted(\"Metin Kutusu\", ...)." },
        { Kind::UIDropdown, "Açılır liste",  Icon::UIButton,   "Seçeneklerden biri (zorluk, dil, çözünürlük).\n"
                                                               "Script'te onItemSelected(\"Açılır Liste\", ...)." },
    };
    static const Item kUILayout[] = {
        { Kind::UIMenu,     "Menü",          Icon::UIPanel,    "Ortada panel: başlık ve üç düğme alt alta.\n"
                                                               "Script'te onClick(\"Başla\", ...) ile bağlanır." },
        { Kind::UIPanel,    "Panel",         Icon::UIPanel,    "Yuvarlak köşeli zemin kutusu (pencere, kart)." },
        { Kind::UIVBox,     "Dikey kutu",    Icon::UILayout,   "İçine konanları alt alta dizer." },
        { Kind::UIHBox,     "Yatay kutu",    Icon::UILayout,   "İçine konanları yan yana dizer." },
        { Kind::UIScroll,   "Kaydırma kutusu", Icon::UILayout, "Kutudan uzun içeriği kaydırır (liste, ayarlar,\n"
                                                               "günlük). Tekerlek, çubuk ve odak kaydırır." },
        { Kind::UITabs,     "Sekmeler",      Icon::UILayout,   "Sayfalar arasında sekmeyle geçiş (ayarlar ekranı).\n"
                                                               "Her çocuk bir sayfa, başlığı adıdır." },
    };
    // Gruplar alt menüdür (üzerine gelince sağda açılır). Arayüz alt menüsünde
    // iki bölüm: kontroller ve yerleşim (pencere, kutu, sekme).
    struct Section { const char* title; const Item* items; int count; };
    struct Group { const char* title; Icon icon; Section sections[4]; };
    auto section = [](const char* title, const auto& items) {
        return Section{ title, items, static_cast<int>(std::size(items)) };
    };
    static const Group kGroups[] = {
        { "Temel",       Icon::Box,      { section(nullptr, kBasic) } },
        { "Şekil",       Icon::Polygon,  { section(nullptr, kShapes) } },
        { "Fizik",       Icon::Capsule,  { section(nullptr, kPhysics) } },
        { "Harita",      Icon::Grid,     { section(nullptr, kMaps) } },
        { "Efekt",       Icon::Spark,    { section(nullptr, kEffects) } },
        { "Işık",        Icon::Light,    { section(nullptr, kLights) } },
        { "Arayüz",      Icon::UIPanel,  { section("Kontroller", kUIControls), section("Yerleşim", kUILayout) } },
        { "3D",          Icon::Cube,     { section("Şekiller", k3DShapes), section("Fizik", k3DPhysics),
                                           section("Sahne", k3DScene), section("Efekt", k3DEffects) } },
    };

    bool picked = false;
    static char s_search[64] = "";
    if (EditorUI::MenuSearchBox("##add_search", s_search, sizeof(s_search), tr("Ara (ör. ışık, düğme)"), 230.f)) {
        // Arama: bütün gruplardan düz liste; grubun adı sağda soluk. Enter ilk sonucu ekler.
        const Item* first = nullptr;
        for (const Group& g : kGroups)
            for (const Section& sec : g.sections)
                for (int i = 0; i < sec.count; ++i) {
                    const Item& item = sec.items[i];
                    if (!TextSearch::containsQuery(std::string(item.label) + " " + g.title + " " + item.tip + " " +
                                                       tr(item.label) + " " + tr(g.title) + " " + tr(item.tip), s_search))
                        continue;
                    if (!first) first = &item;
                    if (iconItem(item)) { chosen = item.kind; picked = true; }
                    const ImVec2 mx = ImGui::GetItemRectMax(), mn = ImGui::GetItemRectMin();
                    const ImVec2 ts = ImGui::CalcTextSize(tr(g.title));
                    ImGui::GetWindowDrawList()->AddText(ImVec2(mx.x - ts.x - 8.f, (mn.y + mx.y - ts.y) * 0.5f),
                                                        EditorTheme::U32(EditorTheme::pal().textDim), tr(g.title));
                }
        if (!first) ImGui::TextDisabled(tr("Sonuç yok"));
        else if (!picked && ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            chosen = first->kind;
            picked = true;
            ImGui::CloseCurrentPopup();
        }
        return picked;
    }
    for (const Group& g : kGroups) {
        if (!EditorUI::BeginIconMenu(tr(g.title), g.icon)) continue;
        for (const Section& sec : g.sections) {
            if (!sec.items) continue;
            if (sec.title) ImGui::SeparatorText(tr(sec.title));
            for (int i = 0; i < sec.count; ++i)
                if (iconItem(sec.items[i])) { chosen = sec.items[i].kind; picked = true; }
        }
        ImGui::EndMenu();
    }
    return picked;
}

// ── Hazır sahneler ─────────────────────────────────────────────────────────
const SceneInfo& sceneInfo(SceneKind kind) {
    static const SceneInfo kInfos[] = {
        { "Boş sahne",      "Yalnız bir kamera. Her şeyi sen eklersin.",          Icon::Scene },
        { "Platform",       "Yerçekimi, bir zemin ve düşen bir fizik kutusu.",     Icon::Box },
        { "Kuşbakışı",      "Yerçekimi yok; üstten görünen oyunlar için.",         Icon::Crosshair },
        { "Menü ekranı",    "Başlık ve üç düğmeli arayüz menüsü; fizik yok.",      Icon::UIPanel },
        { "3D dünya",       "3D kamera, gölgeli güneş, zemin ve düşen bir fizik küpü.", Icon::Cube },
        { "2.5D",           "3D dünyada kameraya dönen sprite'lar; eğik ortografik kamera.", Icon::Scene },
    };
    return kInfos[static_cast<int>(kind)];
}

void buildScene(Scene& scene, SceneKind kind) {
    if (kind == SceneKind::World3D || kind == SceneKind::Iso25D) {
        const bool iso = kind == SceneKind::Iso25D;
        scene.settings().gravity = { 0.f, 0.f };
        Entity cam = scene.createEntity(tr("Kamera 3D"));
        auto& c = cam.addComponent<Camera3DComponent>();
        c.primary = true;
        auto& ct = cam.getComponent<TransformComponent>();
        if (iso) {   // eğik ortografik bakış (izometrik oyunlar)
            c.projection = Projection3D::Orthographic;
            c.orthoSize = 12.f;
            ct.position = { 10.f, 10.f, 10.f };
            ct.rotation = { -35.264f, 45.f, 0.f };
        } else {
            ct.position = { 0.f, 3.f, 8.f };
            ct.rotation = { -15.f, 0.f, 0.f };
        }
        create(scene, Kind::Sun3D, glm::vec3(0.f));
        create(scene, Kind::Plane3D, glm::vec3(0.f));
        if (iso) {
            const entt::entity s = create(scene, Kind::Sprite3D, glm::vec3(0.f));
            if (auto* sp = scene.getRegistry().try_get<SpriteComponent>(s)) sp->color = { 0.35f, 0.75f, 1.f, 1.f };
            scene.getRegistry().get<TagComponent>(s).name = "Oyuncu";
        } else {
            // Oyunu başlatınca zemine düşüp devrilir.
            const entt::entity cube = create(scene, Kind::PhysicsCube3D, glm::vec3(0.f, 2.f, 0.f));
            scene.getRegistry().get<TransformComponent>(cube).rotation = { 20.f, 35.f, 10.f };
        }
        return;
    }
    Entity cam = scene.createEntity(tr("Kamera"));
    cam.addComponent<CameraComponent>().primary = true;

    switch (kind) {
        case SceneKind::Empty:
        case SceneKind::World3D:
        case SceneKind::Iso25D:
        case SceneKind::COUNT:
            break;
        case SceneKind::Platformer: {
            scene.settings().gravity = { 0.f, -800.f };
            Entity ground = scene.createEntity("Zemin");
            ground.getComponent<TransformComponent>().position = { 0.f, -220.f, 0.f };
            addSprite(ground, { 960.f, 40.f }, { 0.36f, 0.45f, 0.56f, 1.f });
            addBody(ground, RigidBodyComponent::BodyType::Static, { 960.f, 40.f });
            create(scene, Kind::PhysicsBox, { 0.f, 40.f });
            break;
        }
        case SceneKind::TopDown: {
            scene.settings().gravity = { 0.f, 0.f };
            Entity player = scene.createEntity("Oyuncu");
            addSprite(player, { 48.f, 48.f }, { 0.35f, 0.75f, 1.f, 1.f }, 2);
            addBody(player, RigidBodyComponent::BodyType::Dynamic, { 48.f, 48.f },
                    /*sensor=*/false, /*fixedRotation=*/true);
            break;
        }
        case SceneKind::Menu: {
            // Arayüz menüsü: başlık + Başla / Ayarlar / Çıkış (ilk düğme odakta:
            // ok tuşları, Enter ve gamepad hemen çalışır). Script'te:
            //   onClick("Başla", [this] { loadScene("level1.json"); });
            scene.settings().gravity = { 0.f, 0.f };
            entt::entity menu = create(scene, Kind::UIMenu, { 0.f, 0.f });
            if (auto* title = scene.getRegistry().try_get<UILabelComponent>(
                    Hierarchy::children(scene.getRegistry(), menu).front()))
                title->text = "Oyunun Adı";
            break;
        }
    }
}

} // namespace EntityTemplates

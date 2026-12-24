#include "Editor/App/EditorApp.h"
#include "Editor/App/EditorAppInternal.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorWidgets.h"
#include "Editor/Content/AssetTypes.h"
#include "Editor/Viewport/Picking.h"
#include "Renderer3D/Renderer3D.h"
#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/MeshQuery.h"
#include "Renderer/Renderer2D.h"
#include "Assets/AssetManager.h"
#include "SceneRender/SceneRenderer.h"
#include "SceneRender/DebugDraw.h"
#include "Runtime/Application.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Hierarchy.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include "Scene/RenderChanges.h"
#include "Systems/AudioSources.h"
#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <vector>

// ════════════════════════════════════════════════════════════════════════════
//  EditorApp — Sahne sekmesinin 3D görünümü
//
//  Kamera: orta tuş (ya da Alt + sol) yörünge, Shift ile kaydırma, tekerlek
//  yakınlaştırma, sağ tuş basılıyken serbest bakış ve W A S D / Q E ile uçuş.
//  Seçim ışınla: mesh'lerde üçgen düzeyinde, 3D sprite'ta dörtgende; görünür
//  gövdesi olmayan nesneler (ışık, kamera, boş nesne, ses) ikonlarından.
//  Tutamaçlar Gizmo3D (W/E/R); araç Seç iken nesne zemine paralel sürüklenir.
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;

namespace {

constexpr float kMarkerPx = 12.f;

// Mesh'in (ya da view verilirse 3D sprite'ın) dünya kutusu: seçim kutusu, odaklama.
bool worldBounds(const entt::registry& reg, entt::entity e, const Renderer3D::View* view, Bounds3D& out) {
    return MeshQuery::worldBounds(reg, e, out, view);
}

// 3D görünümde ikonla gösterilen nesne: görünür bir 3D gövdesi ve 2D görseli
// olmayan (ışık, kamera, boş nesne, ses). Arayüz ve ekran metni gösterilmez.
bool isMarker3D(const entt::registry& reg, entt::entity e) {
    if (reg.any_of<MeshRendererComponent, Sprite3DComponent, UIRectComponent>(e)) return false;
    if (Picking::isScreenSpace(reg, e)) return false;
    Picking::VisualBounds b;
    return !Picking::visualBounds(reg, e, b);
}

EditorUI::Icon markerIcon3D(const entt::registry& reg, entt::entity e) {
    if (reg.all_of<Camera3DComponent>(e)) return EditorUI::Icon::Camera;
    if (reg.all_of<Light3DComponent>(e)) return EditorUI::Icon::Light;
    if (reg.all_of<ParticleEmitter3DComponent>(e)) return EditorUI::Icon::Spark;
    return Picking::markerIcon(reg, e);
}

std::uint32_t rgba(float r, float g, float b, float a) { return packRGBA8({ r, g, b, a }); }

void addLine(std::vector<LineVertex3D>& out, const glm::vec3& a, const glm::vec3& b, std::uint32_t color) {
    out.push_back({ a, color });
    out.push_back({ b, color });
}

void addCircle(std::vector<LineVertex3D>& out, const glm::vec3& c, const glm::vec3& axisU, const glm::vec3& axisV,
               float radius, std::uint32_t color, int segments = 48) {
    for (int i = 0; i < segments; ++i) {
        const float a0 = glm::two_pi<float>() * static_cast<float>(i) / segments;
        const float a1 = glm::two_pi<float>() * static_cast<float>(i + 1) / segments;
        addLine(out, c + (axisU * std::cos(a0) + axisV * std::sin(a0)) * radius,
                c + (axisU * std::cos(a1) + axisV * std::sin(a1)) * radius, color);
    }
}

void addBox(std::vector<LineVertex3D>& out, const Bounds3D& b, std::uint32_t color) {
    const glm::vec3 p[8] = { { b.min.x, b.min.y, b.min.z }, { b.max.x, b.min.y, b.min.z }, { b.max.x, b.max.y, b.min.z },
                             { b.min.x, b.max.y, b.min.z }, { b.min.x, b.min.y, b.max.z }, { b.max.x, b.min.y, b.max.z },
                             { b.max.x, b.max.y, b.max.z }, { b.min.x, b.max.y, b.max.z } };
    const int e[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 },
                           { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    for (const auto& edge : e) addLine(out, p[edge[0]], p[edge[1]], color);
}

}  // namespace

// ════════════════════════════════════════════════════════════════════════════
//  Görünüm ve kamera
// ════════════════════════════════════════════════════════════════════════════
bool EditorApp::sceneLooks3D() const {
    if (!m_editScene) return false;
    auto& reg = m_editScene->getRegistry();
    const bool has3D = !reg.storage<MeshRendererComponent>().empty() || !reg.storage<Camera3DComponent>().empty() ||
                       !reg.storage<Sprite3DComponent>().empty() || !reg.storage<Light3DComponent>().empty() ||
                       !reg.storage<ParticleEmitter3DComponent>().empty();
    return has3D && reg.storage<CameraComponent>().empty();
}

void EditorApp::setView3D(bool on) {
    if (m_view3D == on) return;
    m_view3D = on;
    m_gizmo3D.cancel();
    m_hovered3D = entt::null;
    m_orbiting3D = m_panning3D = m_flying3D = m_drag3D = false;
    m_status = on ? tr("3D görünüm") : tr("2D görünüm");
}

Gizmo3D::View EditorApp::gizmoView3D() const {
    Gizmo3D::View v;
    const float aspect = m_viewportSize.x / std::max(m_viewportSize.y, 1.f);
    const Renderer3D::View rv = m_cam3D.view(aspect);
    v.viewProj = rv.viewProj();
    v.cameraPos = rv.position;
    v.cameraForward = m_cam3D.forward();
    v.orthographic = m_cam3D.orthographic;
    v.orthoHeight = m_cam3D.orthoHeight();
    v.fovY = glm::radians(m_cam3D.fov);
    v.min = m_viewportTopLeft;
    v.size = m_viewportSize;
    return v;
}

void EditorApp::ray3D(const glm::vec2& mouseLocal, glm::vec3& origin, glm::vec3& dir) const {
    Gizmo3D::ray(gizmoView3D(), m_viewportTopLeft + mouseLocal, origin, dir);
}

glm::vec3 EditorApp::spawnPoint3D(const glm::vec2* mouseLocal) const {
    glm::vec3 o, d;
    if (mouseLocal) ray3D(*mouseLocal, o, d);
    else ray3D(m_viewportSize * 0.5f, o, d);
    // Zemin (y = 0) önde ve makul uzaklıktaysa oraya; değilse pivot.
    if (std::abs(d.y) > 1e-3f) {
        const float t = -o.y / d.y;
        if (t > 0.f && t < m_cam3D.distance * 20.f + 50.f) {
            glm::vec3 p = o + d * t;
            p.y = 0.f;
            if (m_snap && m_snapMove3D > 0.f) {
                p.x = std::round(p.x / m_snapMove3D) * m_snapMove3D;
                p.z = std::round(p.z / m_snapMove3D) * m_snapMove3D;
            }
            return p;
        }
    }
    return m_cam3D.pivot;
}

void EditorApp::focusSelected3D() {
    if (!m_editScene || m_selected == entt::null) return;
    const auto& reg = m_editScene->getRegistry();
    if (!reg.valid(m_selected) || !reg.all_of<TransformComponent>(m_selected)) return;
    const float aspect = m_viewportSize.x / std::max(m_viewportSize.y, 1.f);
    const Renderer3D::View view = m_cam3D.view(aspect);
    Bounds3D b;
    if (worldBounds(reg, m_selected, &view, b))
        m_cam3D.frame(b.center(), glm::length(b.extent()));
    else
        m_cam3D.frame(Transform3D::worldPosition(reg, m_selected), 1.5f);
    m_status = tr("Odaklandı");
}

// Sahnenin bütün 3D içeriğini sığdırır; 3D kamera varsa onun bakışıyla açılır.
void EditorApp::frameScene3D() {
    if (!m_editScene) return;
    const auto& reg = m_editScene->getRegistry();
    Bounds3D all = Bounds3D::empty();
    for (const entt::entity e : reg.view<MeshRendererComponent>()) {
        Bounds3D b;
        if (worldBounds(reg, e, nullptr, b)) { all.expand(b.min); all.expand(b.max); }
    }
    const entt::entity cam = m_editScene->getPrimaryCamera3D();
    if (cam != entt::null) {
        // Oyun kamerasının yönünden, biraz arkasından bak: oyunda görünen alan
        // ve kameranın görüş piramidi birlikte görünür.
        const glm::vec3 eye = Transform3D::worldPosition(reg, cam);
        const glm::vec3 f = Transform3D::forward(reg, cam);
        m_cam3D.yaw = glm::degrees(std::atan2(-f.x, -f.z));
        m_cam3D.pitch = std::clamp(glm::degrees(std::asin(std::clamp(f.y, -1.f, 1.f))), -89.5f, 89.5f);
        const float dist = all.valid() ? std::max(glm::dot(all.center() - eye, f), 2.f) : 10.f;
        m_cam3D.pivot = eye + f * dist;
        m_cam3D.distance = dist * 1.35f + 1.f;
        return;
    }
    if (all.valid()) m_cam3D.frame(all.center(), glm::length(all.extent()));
    else m_cam3D = EditorCamera3D{};
}

// ════════════════════════════════════════════════════════════════════════════
//  Seçim
// ════════════════════════════════════════════════════════════════════════════
entt::entity EditorApp::pick3D(const glm::vec2& mouseLocal, bool precise, float* distanceOut) const {
    if (!m_editScene) return entt::null;
    const auto& reg = m_editScene->getRegistry();
    const Gizmo3D::View gv = gizmoView3D();
    const glm::vec2 mouse = m_viewportTopLeft + mouseLocal;

    // 1) İkonlar (küçük hedef, bilinçli tıklama): ekranda en yakın olan.
    entt::entity best = entt::null;
    float bestPx = kMarkerPx;
    for (const entt::entity e : reg.view<const TransformComponent>()) {
        if (reg.all_of<HiddenTag>(e) || !isMarker3D(reg, e)) continue;
        glm::vec2 s;
        if (!Gizmo3D::project(gv, Transform3D::worldPosition(reg, e), s)) continue;
        const float d = glm::length(s - mouse);
        if (d < bestPx) { bestPx = d; best = e; }
    }
    if (best != entt::null) {
        if (distanceOut) *distanceOut = 0.f;
        return SceneSerializer::outermostInstance(reg, best);
    }

    // 2) Mesh'ler ve 3D sprite'lar: ışının ilk değdiği (kesin değilse kutular).
    glm::vec3 o, d;
    Gizmo3D::ray(gv, mouse, o, d);
    const float aspect = m_viewportSize.x / std::max(m_viewportSize.y, 1.f);
    const Renderer3D::View view = m_cam3D.view(aspect);
    MeshQuery::Options q;
    q.maxDistance = std::numeric_limits<float>::max();
    q.precise = precise;
    q.sprites = true;
    q.view = &view;
    MeshQuery::Hit hit;
    float bestT = -1.f;
    if (MeshQuery::raycast(reg, o, d, hit, q)) {
        best = hit.entity;
        bestT = hit.distance;
    }
    if (distanceOut) *distanceOut = bestT;
    return best == entt::null ? best : SceneSerializer::outermostInstance(reg, best);
}

// ════════════════════════════════════════════════════════════════════════════
//  Girdi
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::viewport3DInput(const glm::vec2& mouseLocal, bool dragFromView) {
    (void)dragFromView;
    ImGuiIO& io = ImGui::GetIO();
    auto& reg = m_editScene->getRegistry();
    const bool hovered = m_viewportHovered;
    const glm::vec2 delta(io.MouseDelta.x, io.MouseDelta.y);

    // ── Kamera ──────────────────────────────────────────────────────────
    if (hovered && io.MouseWheel != 0.f) m_cam3D.zoom(io.MouseWheel);
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) m_midPressInView = true;
    if (m_midPressInView && ImGui::IsMouseDown(ImGuiMouseButton_Middle) && (delta.x != 0.f || delta.y != 0.f)) {
        if (io.KeyShift) m_cam3D.pan(delta.x, delta.y, m_viewportSize.y);
        else m_cam3D.orbit(delta.x, delta.y);
    }
    // Alt + sol: yörünge (Shift ile kaydırma) — orta tuşu olmayan farelerde/izleme dörtgeninde.
    if (hovered && io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) m_orbiting3D = true;
    if (m_orbiting3D) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_orbiting3D = false;
        else if (io.KeyShift) m_cam3D.pan(delta.x, delta.y, m_viewportSize.y);
        else m_cam3D.orbit(delta.x, delta.y);
    }
    // Sağ tuş: sürüklenirse serbest bakış + uçuş; sürüklenmeden bırakılırsa bağlam menüsü.
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) m_ctxPressed = true;
    if (m_ctxPressed && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) m_flying3D = true;
    if (m_flying3D) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            m_flying3D = false;
        } else {
            m_cam3D.look(delta.x, delta.y);
            glm::vec3 move(0.f);
            if (ImGui::IsKeyDown(ImGuiKey_W)) move += m_cam3D.forward();
            if (ImGui::IsKeyDown(ImGuiKey_S)) move -= m_cam3D.forward();
            if (ImGui::IsKeyDown(ImGuiKey_D)) move += m_cam3D.right();
            if (ImGui::IsKeyDown(ImGuiKey_A)) move -= m_cam3D.right();
            if (ImGui::IsKeyDown(ImGuiKey_E)) move.y += 1.f;
            if (ImGui::IsKeyDown(ImGuiKey_Q)) move.y -= 1.f;
            if (glm::length(move) > 1e-4f) {
                const float speed = std::max(m_cam3D.distance, 2.f) * (io.KeyShift ? 3.f : 1.f);
                m_cam3D.pivot += glm::normalize(move) * speed * std::min(io.DeltaTime, 0.1f);
            }
        }
    }
    const bool cameraBusy = m_orbiting3D || m_flying3D || (m_midPressInView && ImGui::IsMouseDown(ImGuiMouseButton_Middle));

    // ── Tutamaçlar ──────────────────────────────────────────────────────
    bool gizmoUsed = false;
    // Nesnenin kendisi tutulmuşken tutamaçlar beklemede: taşınan nesneyle
    // imlecin altına gelen bir tutamaç bırakmayı yutar, taşıma geri alma
    // adımı olmadan kalırdı. (m_leftPressInView bırakma karesinde de açıktır.)
    const bool freeDrag = m_drag3D || m_leftPressInView;
    const bool selValid = m_selected != entt::null && reg.valid(m_selected) &&
                          reg.all_of<TransformComponent>(m_selected) && !Picking::isScreenSpace(reg, m_selected);
    if (selValid && !freeDrag && !cameraBusy && !(io.KeyAlt && !m_gizmo3D.isDragging())) {
        Gizmo3D::Pose pose;
        pose.position = Transform3D::worldPosition(reg, m_selected);
        pose.rotation = Transform3D::worldRotation(reg, m_selected);
        Gizmo3D::Ctx c;
        c.view = gizmoView3D();
        c.mouse = glm::vec2(io.MousePos.x, io.MousePos.y);
        c.mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        c.mouseClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hovered;
        c.local = m_gizmoLocal;
        c.snap = m_snap != io.KeyCtrl;
        c.snapMove = m_snapMove3D;
        c.snapAngle = m_snapAngle;
        c.snapScale = m_snapScale3D;
        const auto mode = static_cast<Gizmo3D::Mode>(m_gizmo.mode);
        gizmoUsed = m_gizmo3D.update(pose, c, mode);
        if (m_gizmo3D.startedDrag()) {
            m_gizmo3DStartScale = reg.get<TransformComponent>(m_selected).scale;
            m_gizmo3DStartWorld = Transform3D::world(reg, m_selected);
            m_group3DStarts.clear();
            for (const entt::entity o : m_selection.roots(reg))
                if (o != m_selected && reg.all_of<TransformComponent>(o) && !Picking::isScreenSpace(reg, o) &&
                    !Hierarchy::isAncestorOrSelf(reg, m_selected, o))
                    m_group3DStarts.emplace_back(o, Transform3D::world(reg, o));
        } else if (m_gizmo3D.isDragging()) {
            if (mode == Gizmo3D::Mode::Scale) {
                RenderChanges::mark(reg, m_selected, RenderDirty::Transform);
                reg.get<TransformComponent>(m_selected).scale = m_gizmo3DStartScale * pose.scaleRatio;
            } else {
                Transform3D::setWorldPose(reg, m_selected, pose.position, pose.rotation);
            }
            // Çoklu seçim: birincilin değişimi (pivot birincil) diğerlerine de.
            if (!m_group3DStarts.empty() && std::abs(glm::determinant(glm::mat3(m_gizmo3DStartWorld))) > 1e-12f) {
                const glm::mat4 change = Transform3D::world(reg, m_selected) * glm::inverse(m_gizmo3DStartWorld);
                for (const auto& [o, start] : m_group3DStarts)
                    if (reg.valid(o)) Transform3D::setWorldMatrix(reg, o, change * start);
            }
        }
        if (m_gizmo3D.finishedDrag()) {
            m_group3DStarts.clear();
            pushHistory();
        }
    }

    // Serbest taşımanın bitişi (o kare Alt basılı ya da kamera dönüyor olabilir).
    if (m_drag3D && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        m_drag3D = m_clickedSelected = false;
        m_group3DStarts.clear();
        pushHistory();
    }

    // ── Seçim ve serbest taşıma ─────────────────────────────────────────
    if (!gizmoUsed && !cameraBusy && !io.KeyAlt) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            m_hovered3D = hovered ? pick3D(mouseLocal, false) : entt::null;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hovered) {
            const entt::entity under = pick3D(mouseLocal, true);
            const bool additive = io.KeyShift || io.KeySuper;
            m_leftPressInView = true;
            m_drag3D = false;
            m_clickedSelected = false;
            m_group3DStarts.clear();
            if (additive && under != entt::null) {
                m_selection.toggle(m_selected, under);
                m_leftPressInView = false;
            } else if (under == entt::null) {
                if (!additive) m_selection.clear(m_selected);
                m_leftPressInView = false;
            } else {
                m_clickedSelected = m_selection.multiple() && m_selection.contains(under);
                m_selected = under;
                m_selection.sync(m_selected, reg);
                // Tutulan nokta: nesne imlecin altında aynı yerde kalır (yatay düzlemde).
                m_drag3DStart = Transform3D::worldPosition(reg, under);
                m_drag3DPlaneY = m_drag3DStart.y;
                glm::vec3 o, d;
                ray3D(mouseLocal, o, d);
                m_drag3DGrab = glm::vec3(0.f);
                if (std::abs(d.y) > 1e-3f) {
                    const glm::vec3 hit = o + d * ((m_drag3DPlaneY - o.y) / d.y);
                    m_drag3DGrab = m_drag3DStart - hit;
                    m_drag3DGrab.y = 0.f;
                }
                for (const entt::entity e : m_selection.roots(reg))
                    if (e != under && reg.all_of<TransformComponent>(e) && !Picking::isScreenSpace(reg, e))
                        m_group3DStarts.emplace_back(e, Transform3D::world(reg, e));
            }
        }
        if (m_leftPressInView && m_selected != entt::null && reg.valid(m_selected) &&
            reg.all_of<TransformComponent>(m_selected) && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            glm::vec3 o, d;
            ray3D(mouseLocal, o, d);
            if (std::abs(d.y) > 0.02f) {
                const float t = (m_drag3DPlaneY - o.y) / d.y;
                if (t > 0.f) {
                    glm::vec3 target = o + d * t + m_drag3DGrab;
                    target.y = m_drag3DPlaneY;
                    if ((m_snap != io.KeyCtrl) && m_snapMove3D > 0.f) {
                        target.x = std::round(target.x / m_snapMove3D) * m_snapMove3D;
                        target.z = std::round(target.z / m_snapMove3D) * m_snapMove3D;
                    }
                    Transform3D::setWorldPosition(reg, m_selected, target);
                    const glm::vec3 moved = target - m_drag3DStart;
                    for (const auto& [e, start] : m_group3DStarts)
                        if (reg.valid(e)) Transform3D::setWorldPosition(reg, e, glm::vec3(start[3]) + moved);
                    m_drag3D = true;
                }
            }
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            if (m_clickedSelected) m_selection.set(m_selected, { m_selected });
            m_clickedSelected = false;
        }
    } else if (cameraBusy) {
        m_hovered3D = entt::null;
    }
}

// ════════════════════════════════════════════════════════════════════════════
//  Çizim
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::renderViewport3D(int vw, int vh, int& culled) {
    if (!m_editScene) return;
    auto& reg = m_editScene->getRegistry();
    const float aspect = static_cast<float>(vw) / static_cast<float>(std::max(vh, 1));
    const Renderer3D::View view = m_cam3D.view(aspect);
    const auto& pal = EditorTheme::pal();

    // ── Izgara (derinlik testli): XZ düzlemi, kameraya göre adım ────────
    // y = 0'daki zeminle aynı düzlemde olduğu için her nokta kameraya doğru
    // uzaklığının binde ikisi kadar çekilir: ekrandaki yeri değişmez (göze
    // merkezli ölçekleme), derinliği biraz öne gelir; zeminde titremez.
    // Renk nötr gri (açık ve koyu zeminde görünür), uzakta soluklaşır.
    std::vector<LineVertex3D> lines, overlay;
    if (m_showGrid3D) {
        const float height = m_cam3D.orthographic ? m_cam3D.orthoHeight()
                                                  : std::max(std::abs(m_cam3D.position().y), m_cam3D.distance * 0.35f);
        float step = (m_snap && m_snapMove3D > 0.f) ? m_snapMove3D : 1.f;
        while (height / step > 40.f) step *= 10.f;
        while (height / step < 4.f && step > 0.01f) step *= 0.1f;
        const int half = 60, pieces = 12;
        const glm::vec3 c = m_cam3D.orthographic ? m_cam3D.pivot : m_cam3D.position();
        const float cx = std::round(c.x / step) * step, cz = std::round(c.z / step) * step;
        const float extent = static_cast<float>(half) * step;
        const glm::vec3 eye = m_cam3D.position(), fwd = m_cam3D.forward();
        const float orthoPull = m_cam3D.distance * 0.002f + 0.001f;
        auto pulled = [&](glm::vec3 p) {
            return m_cam3D.orthographic ? p - fwd * orthoPull : p + (eye - p) * 0.002f;
        };
        auto gridLine = [&](glm::vec3 a, glm::vec3 b, glm::vec3 rgb, float alpha) {
            for (int k = 0; k < pieces; ++k) {
                const glm::vec3 p0 = glm::mix(a, b, static_cast<float>(k) / pieces);
                const glm::vec3 p1 = glm::mix(a, b, static_cast<float>(k + 1) / pieces);
                auto fade = [&](const glm::vec3& p) {
                    const float d = glm::length(glm::vec2(p.x - cx, p.z - cz)) / extent;
                    return alpha * std::clamp(1.f - (d - 0.45f) / 0.5f, 0.f, 1.f);
                };
                const float f0 = fade(p0), f1 = fade(p1);
                if (f0 <= 0.f && f1 <= 0.f) continue;
                lines.push_back({ pulled(p0), rgba(rgb.r, rgb.g, rgb.b, f0) });
                lines.push_back({ pulled(p1), rgba(rgb.r, rgb.g, rgb.b, f1) });
            }
        };
        const glm::vec3 gray(0.42f), xAxis(0.89f, 0.33f, 0.33f), zAxis(0.30f, 0.53f, 0.92f);
        for (int i = -half; i <= half; ++i) {
            const float x = cx + static_cast<float>(i) * step, z = cz + static_cast<float>(i) * step;
            const bool majorX = std::abs(std::fmod(std::round(x / step), 10.f)) < 0.5f;
            const bool majorZ = std::abs(std::fmod(std::round(z / step), 10.f)) < 0.5f;
            const bool axisZ = std::abs(x) < step * 0.5f, axisX = std::abs(z) < step * 0.5f;
            gridLine({ x, 0.f, cz - extent }, { x, 0.f, cz + extent }, axisZ ? zAxis : gray,
                     axisZ ? 0.9f : (majorX ? 0.55f : 0.28f));
            gridLine({ cx - extent, 0.f, z }, { cx + extent, 0.f, z }, axisX ? xAxis : gray,
                     axisX ? 0.9f : (majorZ ? 0.55f : 0.28f));
        }
    }

    // ── Yardımcılar (derinlik testsiz): seçim kutusu, kamera, ışık, ses ──
    const ImVec4 a = pal.accent;
    const std::uint32_t accent = rgba(a.x, a.y, a.z, 0.95f);
    const std::uint32_t accentDim = rgba(a.x, a.y, a.z, 0.45f);
    auto selected = [&](entt::entity e) { return e == m_selected || m_selection.contains(e); };
    for (const entt::entity e : m_selection.items()) {
        if (!reg.valid(e)) continue;
        Bounds3D b;
        if (worldBounds(reg, e, &view, b)) addBox(overlay, b, e == m_selected ? accent : accentDim);
    }
    if (m_hovered3D != entt::null && reg.valid(m_hovered3D) && !selected(m_hovered3D)) {
        Bounds3D b;
        if (worldBounds(reg, m_hovered3D, &view, b)) addBox(overlay, b, rgba(a.x, a.y, a.z, 0.35f));
    }
    if (m_showHelpers3D) {
        // Kameralar: görüş piramidi (seçiliyse belirgin).
        reg.view<Camera3DComponent>().each([&](entt::entity e, const Camera3DComponent& cam) {
            if (reg.all_of<HiddenTag>(e)) return;
            const glm::mat4 w = Transform3D::world(reg, e);
            const Renderer3D::View cv = Renderer3D::makeView(w, cam, aspect);
            const float far = std::min(cam.farPlane, cam.projection == Projection3D::Orthographic ? 20.f : 4.f);
            const glm::mat4 inv = glm::inverse(cv.projection * cv.view);
            const float farNdc = [&] {
                const glm::vec4 p = cv.projection * glm::vec4(0.f, 0.f, -far, 1.f);
                return p.z / p.w;
            }();
            glm::vec3 nearC[4], farC[4];
            const glm::vec2 ndc[4] = { { -1.f, -1.f }, { 1.f, -1.f }, { 1.f, 1.f }, { -1.f, 1.f } };
            for (int i = 0; i < 4; ++i) {
                glm::vec4 n = inv * glm::vec4(ndc[i], -1.f, 1.f), f = inv * glm::vec4(ndc[i], farNdc, 1.f);
                nearC[i] = glm::vec3(n) / n.w;
                farC[i] = glm::vec3(f) / f.w;
            }
            // Sahnenin rengi temadan bağımsız: açık gökte de karanlıkta da seçilen eflatun.
            const std::uint32_t col = selected(e) ? accent : rgba(0.74f, 0.56f, 0.96f, 0.85f);
            for (int i = 0; i < 4; ++i) {
                addLine(overlay, nearC[i], nearC[(i + 1) % 4], col);
                addLine(overlay, farC[i], farC[(i + 1) % 4], col);
                addLine(overlay, nearC[i], farC[i], col);
            }
            // Üst kenarda küçük üçgen: kameranın "yukarısı".
            const glm::vec3 top = (farC[2] + farC[3]) * 0.5f, up = glm::normalize(glm::vec3(w[1]));
            const float s = glm::length(farC[2] - farC[3]) * 0.15f;
            addLine(overlay, top + up * s, farC[2] - (farC[2] - farC[3]) * 0.35f, col);
            addLine(overlay, top + up * s, farC[3] + (farC[2] - farC[3]) * 0.35f, col);
        });
        // Işıklar: yönlü ışıkta yön oku, noktada menzil, spotta koni.
        reg.view<Light3DComponent>().each([&](entt::entity e, const Light3DComponent& l) {
            if (reg.all_of<HiddenTag>(e)) return;
            const glm::vec3 p = Transform3D::worldPosition(reg, e);
            const glm::vec3 f = Transform3D::forward(reg, e);
            const bool sel = selected(e);
            const glm::vec3 lc = glm::clamp(l.color, 0.f, 1.f);
            const std::uint32_t col = sel ? accent : rgba(lc.r, lc.g, lc.b, l.enabled ? 0.8f : 0.3f);
            const float size = Gizmo3D::pixelsToWorld(gizmoView3D(), p, 40.f);
            glm::vec3 u, v;
            u = std::abs(f.y) < 0.9f ? glm::normalize(glm::cross(f, glm::vec3(0.f, 1.f, 0.f)))
                                     : glm::normalize(glm::cross(f, glm::vec3(1.f, 0.f, 0.f)));
            v = glm::cross(f, u);
            if (l.type == LightType3D::Directional) {
                addCircle(overlay, p, u, v, size * 0.35f, col, 24);
                for (int i = 0; i < 4; ++i) {
                    const float ang = glm::half_pi<float>() * static_cast<float>(i);
                    const glm::vec3 o = p + (u * std::cos(ang) + v * std::sin(ang)) * size * 0.35f;
                    addLine(overlay, o, o + f * size * 1.4f, col);
                }
            } else if (l.type == LightType3D::Point) {
                if (sel) {
                    addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 1.f, 0.f }, l.range, col, 64);
                    addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 0.f, 1.f }, l.range, col, 64);
                    addCircle(overlay, p, { 0.f, 1.f, 0.f }, { 0.f, 0.f, 1.f }, l.range, col, 64);
                } else {
                    addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 0.f, 1.f }, size * 0.3f, col, 16);
                }
            } else {
                const float len = sel ? l.range : size * 1.5f;
                const float r = len * std::tan(glm::radians(std::clamp(l.spotAngle, 0.1f, 89.f)));
                const glm::vec3 c = p + f * len;
                addCircle(overlay, c, u, v, r, col, 32);
                for (int i = 0; i < 4; ++i) {
                    const float ang = glm::half_pi<float>() * static_cast<float>(i);
                    addLine(overlay, p, c + (u * std::cos(ang) + v * std::sin(ang)) * r, col);
                }
            }
        });
        // Seçili 3D eklem: bağlantı noktası, eksen (menteşe halkası, ray oku, koni)
        // ve bağlandığı yere çizgi.
        reg.view<Joint3DComponent>().each([&](entt::entity e, const Joint3DComponent& j) {
            if (!selected(e) || reg.all_of<HiddenTag>(e)) return;
            const glm::mat4 w = Transform3D::world(reg, e);
            const glm::vec3 p = glm::vec3(w * glm::vec4(j.anchor, 1.f));
            const float size = Gizmo3D::pixelsToWorld(gizmoView3D(), p, 60.f);
            const std::uint32_t col = accent;
            const std::uint32_t soft = rgba(0.95f, 0.75f, 0.35f, 0.9f);
            // Nokta: üç eksende kısa çizgi.
            for (int k = 0; k < 3; ++k) {
                glm::vec3 d(0.f);
                d[k] = size * 0.12f;
                addLine(overlay, p - d, p + d, col);
            }
            glm::vec3 axis = glm::mat3(w) * j.axis;
            axis = glm::length(axis) > 1e-6f ? glm::normalize(axis) : glm::vec3(0.f, 1.f, 0.f);
            const glm::vec3 u = std::abs(axis.y) < 0.9f ? glm::normalize(glm::cross(axis, glm::vec3(0.f, 1.f, 0.f)))
                                                        : glm::normalize(glm::cross(axis, glm::vec3(1.f, 0.f, 0.f)));
            const glm::vec3 v = glm::cross(axis, u);
            switch (j.type) {
            case JointType3D::Hinge:
                addLine(overlay, p - axis * size, p + axis * size, col);
                addCircle(overlay, p, u, v, size * 0.35f, col, 32);
                if (j.useLimits) {   // açı sınırının iki kolu
                    for (float deg : { std::min(j.lower, j.upper), std::max(j.lower, j.upper) }) {
                        const float a = glm::radians(std::clamp(deg, -180.f, 180.f));
                        addLine(overlay, p, p + (u * std::cos(a) + v * std::sin(a)) * size * 0.5f, soft);
                    }
                }
                break;
            case JointType3D::Slider: {
                const float lo = j.useLimits ? std::min(std::min(j.lower, j.upper), 0.f) : -size;
                const float hi = j.useLimits ? std::max(std::max(j.lower, j.upper), 0.f) : size;
                addLine(overlay, p + axis * lo, p + axis * hi, col);
                for (float t : { lo, hi }) {
                    addLine(overlay, p + axis * t - u * size * 0.1f, p + axis * t + u * size * 0.1f, col);
                    addLine(overlay, p + axis * t - v * size * 0.1f, p + axis * t + v * size * 0.1f, col);
                }
                break;
            }
            case JointType3D::Ball:
                addCircle(overlay, p, u, v, size * 0.18f, col, 20);
                addCircle(overlay, p, axis, u, size * 0.18f, col, 20);
                if (j.useLimits) {
                    const float a = glm::radians(std::clamp(std::max(j.lower, j.upper), 0.f, 179.f));
                    const glm::vec3 c = p + axis * (size * std::cos(a));
                    addCircle(overlay, c, u, v, size * std::sin(a), soft, 32);
                    for (int i = 0; i < 4; ++i) {
                        const float ang = glm::half_pi<float>() * static_cast<float>(i);
                        addLine(overlay, p, c + (u * std::cos(ang) + v * std::sin(ang)) * (size * std::sin(a)), soft);
                    }
                }
                break;
            default:
                break;
            }
            // Bağlandığı yer: nesnesi (ya da yay/ipin öbür ucu).
            const entt::entity other = j.connectedTo.empty() ? entt::null : m_editScene->findByTagOrGroup(j.connectedTo);
            glm::vec3 target = p;
            if (j.type == JointType3D::Spring || j.type == JointType3D::Rope)
                target = other != entt::null ? glm::vec3(Transform3D::world(reg, other) * glm::vec4(j.connectedAnchor, 1.f))
                                             : p + j.connectedAnchor;
            else if (other != entt::null)
                target = Transform3D::worldPosition(reg, other);
            if (glm::distance(target, p) > 1e-4f) {
                addLine(overlay, p, target, soft);
                for (int k = 0; k < 3; ++k) {
                    glm::vec3 d(0.f);
                    d[k] = size * 0.08f;
                    addLine(overlay, target - d, target + d, soft);
                }
            }
        });
        // Seçili 3D parçacık yayıcısı: çıkış şekli ve yön konisi.
        reg.view<ParticleEmitter3DComponent>().each([&](entt::entity e, const ParticleEmitter3DComponent& em) {
            if (!selected(e) || reg.all_of<HiddenTag>(e)) return;
            const glm::mat4 w = Transform3D::world(reg, e);
            const glm::vec3 p(w[3]);
            const std::uint32_t col = accent;
            if (em.shape == EmitShape3D::Sphere) {
                const float r = em.radius * glm::length(glm::vec3(w[0]));
                addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 1.f, 0.f }, r, col, 48);
                addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 0.f, 1.f }, r, col, 48);
                addCircle(overlay, p, { 0.f, 1.f, 0.f }, { 0.f, 0.f, 1.f }, r, col, 48);
            } else if (em.shape == EmitShape3D::Box) {
                const glm::vec3 h = em.boxSize * 0.5f;
                glm::vec3 c[8];
                for (int i = 0; i < 8; ++i)
                    c[i] = glm::vec3(w * glm::vec4((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z, 1.f));
                const int edges[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 },
                                           { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
                for (const auto& edge : edges) addLine(overlay, c[edge[0]], c[edge[1]], col);
            }
            glm::vec3 d = glm::mat3(w) * em.direction;
            if (glm::length(d) < 1e-6f) return;
            d = glm::normalize(d);
            const float len = Gizmo3D::pixelsToWorld(gizmoView3D(), p, 70.f);
            const float spread = glm::radians(std::clamp(em.spread, 0.f, 180.f));
            const glm::vec3 u = std::abs(d.y) < 0.9f ? glm::normalize(glm::cross(d, glm::vec3(0.f, 1.f, 0.f)))
                                                     : glm::normalize(glm::cross(d, glm::vec3(1.f, 0.f, 0.f)));
            const glm::vec3 v = glm::cross(d, u);
            addLine(overlay, p, p + d * len, col);
            if (spread > 1e-3f && spread < glm::pi<float>() - 1e-3f) {
                const glm::vec3 c = p + d * (len * std::cos(spread));
                const float r = len * std::sin(spread);
                addCircle(overlay, c, u, v, r, col, 32);
                for (int i = 0; i < 4; ++i) {
                    const float ang = glm::half_pi<float>() * static_cast<float>(i);
                    addLine(overlay, p, c + (u * std::cos(ang) + v * std::sin(ang)) * r, col);
                }
            }
        });
        // Seçili nesnelerin (ve alt nesnelerinin: bileşik gövde parçaları) 3D
        // çarpıştırıcıları. F1 (çarpıştırıcıları göster) açıkken hepsini sahne çizer.
        if (!Application::showColliders() && !m_selection.items().empty()) {
            std::vector<entt::entity> picked;
            for (const entt::entity e : m_selection.items())
                if (reg.valid(e)) Hierarchy::collectSubtree(reg, e, picked);
            DebugDraw::colliders3D(reg, overlay, &picked);
        }
        // Seçili konumsal sesin duyulma küreleri (3D nesnede metre).
        if (m_selected != entt::null && reg.valid(m_selected))
            if (const auto* au = reg.try_get<AudioSourceComponent>(m_selected); au && au->positional &&
                AudioSource::is3D(*m_editScene, m_selected)) {
                const glm::vec3 p = Transform3D::worldPosition(reg, m_selected);
                const std::uint32_t col = rgba(0.45f, 0.8f, 1.f, 0.85f);
                addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 0.f, 1.f }, au->minDistance, col, 48);
                addCircle(overlay, p, { 1.f, 0.f, 0.f }, { 0.f, 0.f, 1.f }, au->maxDistance, rgba(0.45f, 0.8f, 1.f, 0.4f), 96);
            }
    }

    Renderer3D::Options o;
    o.view = &view;
    o.exposureView = 1;   // editör kamerası oyun görünümünden ayrı uyum sağlar
    o.lines = lines.empty() ? nullptr : lines.data();
    o.lineCount = lines.size();
    o.overlayLines = overlay.empty() ? nullptr : overlay.data();
    o.overlayLineCount = overlay.size();
    SceneRenderer::Options so;
    so.draw2D = false;
    so.world3D = &o;
    so.culledOut = &culled;
    so.drawColliders = Application::showColliders();
    SceneRenderer::render(*m_editScene, vw, vh, so);
}

void EditorApp::drawViewport3DOverlay(ImDrawList* dl, ImVec2 rmin, ImVec2 rmax) {
    if (!m_editScene) return;
    const auto& reg = m_editScene->getRegistry();
    const auto& pal = EditorTheme::pal();
    const Gizmo3D::View gv = gizmoView3D();
    dl->PushClipRect(rmin, rmax, true);

    // Görünür gövdesi olmayan nesnelerin ikonları (ışık, kamera, boş nesne, ses).
    for (const entt::entity e : reg.view<const TransformComponent>()) {
        if (reg.all_of<HiddenTag>(e) || !isMarker3D(reg, e)) continue;
        glm::vec2 s;
        if (!Gizmo3D::project(gv, Transform3D::worldPosition(reg, e), s)) continue;
        if (s.x < rmin.x - 20.f || s.y < rmin.y - 20.f || s.x > rmax.x + 20.f || s.y > rmax.y + 20.f) continue;
        const ImVec2 c(s.x, s.y);
        const bool sel = e == m_selected || m_selection.contains(e), hov = e == m_hovered3D;
        dl->AddCircleFilled(c, kMarkerPx, EditorTheme::U32(EditorTheme::alpha(pal.bg0, 0.88f)));
        dl->AddCircle(c, kMarkerPx, EditorTheme::U32(sel ? pal.accent : (hov ? pal.text : pal.border)), 0, sel ? 2.f : 1.2f);
        EditorUI::DrawIcon(dl, markerIcon3D(reg, e), c, 6.f, EditorTheme::U32(sel ? pal.accent : pal.text), 1.5f);
    }

    // Tutamaçlar
    if (m_selected != entt::null && reg.valid(m_selected) && reg.all_of<TransformComponent>(m_selected) &&
        !Picking::isScreenSpace(reg, m_selected)) {
        Gizmo3D::Pose pose;
        pose.position = Transform3D::worldPosition(reg, m_selected);
        pose.rotation = Transform3D::worldRotation(reg, m_selected);
        m_gizmo3D.draw(dl, pose, gv, static_cast<Gizmo3D::Mode>(m_gizmo.mode), m_gizmoLocal);
    }

    // Sağ altta eksen göstergesi (kameranın yönü): X kırmızı, Y yeşil, Z mavi.
    {
        const ImVec2 c(rmax.x - 44.f, rmax.y - 44.f);
        const glm::mat4 v = glm::inverse(m_cam3D.world());
        struct Axis { glm::vec3 dir; ImU32 col; const char* name; float depth; };
        Axis axes[3] = { { { 1.f, 0.f, 0.f }, IM_COL32(226, 86, 86, 255), "X", 0.f },
                         { { 0.f, 1.f, 0.f }, IM_COL32(124, 196, 66, 255), "Y", 0.f },
                         { { 0.f, 0.f, 1.f }, IM_COL32(76, 136, 234, 255), "Z", 0.f } };
        for (Axis& ax : axes) ax.depth = (glm::mat3(v) * ax.dir).z;
        std::sort(std::begin(axes), std::end(axes), [](const Axis& l, const Axis& r) { return l.depth < r.depth; });
        dl->AddCircleFilled(c, 34.f, EditorTheme::U32(EditorTheme::alpha(pal.bg0, 0.55f)));
        for (const Axis& ax : axes) {
            const glm::vec3 s = glm::mat3(v) * ax.dir;
            const ImVec2 tip(c.x + s.x * 26.f, c.y - s.y * 26.f);
            dl->AddLine(c, tip, ax.col, 2.f);
            dl->AddCircleFilled(tip, 7.f, ax.col);
            const ImVec2 ts = ImGui::CalcTextSize(ax.name);
            dl->AddText(ImVec2(tip.x - ts.x * 0.5f, tip.y - ts.y * 0.5f), IM_COL32(20, 20, 20, 255), ax.name);
        }
        addViewOverlayRect(ImVec2(c.x - 36.f, c.y - 36.f), ImVec2(c.x + 36.f, c.y + 36.f));
    }

    // Kontroller ipucu (sol alt, soluk)
    {
        const char* hint = m_flying3D ? tr("W A S D · Q E: uç   Shift: hızlı")
                                      : tr("Orta tuş / Alt+sol: döndür   Shift: kaydır   Tekerlek: yaklaş   Sağ tuş: bak");
        dl->AddText(ImVec2(rmin.x + 10.f, rmax.y - ImGui::GetTextLineHeight() - 8.f),
                    EditorTheme::U32(EditorTheme::alpha(pal.textDim, 0.8f)), hint);
    }
    dl->PopClipRect();
}

// Başlıktaki "Görünüm" listesi: hazır bakışlar, izdüşüm, gösterilenler.
void EditorApp::drawView3DMenu() {
    MenuSection(tr("Bakış"));
    auto preset = [&](const char* label, float yaw, float pitch) {
        if (ImGui::MenuItem(label)) { m_cam3D.yaw = yaw; m_cam3D.pitch = pitch; }
    };
    preset(tr("Üstten"), 0.f, -89.5f);
    preset(tr("Önden"), 0.f, 0.f);
    preset(tr("Sağdan"), 90.f, 0.f);
    preset(tr("Arkadan"), 180.f, 0.f);
    preset(tr("Eğik (varsayılan)"), 35.f, -28.f);
    ImGui::MenuItem(tr("Ortografik"), nullptr, &m_cam3D.orthographic);
    if (ImGui::MenuItem(tr("Oyun kamerasından bak"), nullptr, false,
                        m_editScene && m_editScene->getPrimaryCamera3D() != entt::null))
        frameScene3D();
    if (ImGui::MenuItem(tr("Seçiliye odaklan"), "F", false, m_selected != entt::null)) focusSelected3D();
    MenuSection(tr("Göster"));
    ImGui::MenuItem(tr("Izgara"), nullptr, &m_showGrid3D);
    ImGui::MenuItem(tr("Işık ve kamera yardımcıları"), nullptr, &m_showHelpers3D);
    MenuSection(tr("Tutamaçlar"));
    ImGui::MenuItem(tr("Nesnenin eksenleri (yerel)"), nullptr, &m_gizmoLocal);
    if (ImGui::BeginMenu(tr("Taşıma adımı"))) {
        for (float v : { 0.1f, 0.25f, 0.5f, 1.f, 2.f }) {
            char lbl[24];
            std::snprintf(lbl, sizeof(lbl), tr("%.2f m"), v);
            if (ImGui::MenuItem(lbl, nullptr, std::abs(m_snapMove3D - v) < 1e-4f)) { m_snapMove3D = v; m_snap = true; }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Ölçek adımı"))) {
        for (float v : { 0.05f, 0.1f, 0.25f, 0.5f }) {
            char lbl[24];
            std::snprintf(lbl, sizeof(lbl), "%.2f", v);
            if (ImGui::MenuItem(lbl, nullptr, std::abs(m_snapScale3D - v) < 1e-4f)) { m_snapScale3D = v; m_snap = true; }
        }
        ImGui::EndMenu();
    }
}

// ════════════════════════════════════════════════════════════════════════════
//  Sürükle-bırak: model, görsel, prefab, ses
// ════════════════════════════════════════════════════════════════════════════
void EditorApp::handleViewportDrop3D(const std::string& path, const glm::vec2& mouseLocal) {
    if (!m_editScene) return;
    namespace fs = std::filesystem;
    const std::string ext = AssetTypes::lowerExtension(fs::u8path(path));
    const glm::vec3 at = spawnPoint3D(&mouseLocal);
    auto& reg = m_editScene->getRegistry();
    auto finish = [&](entt::entity e, const std::string& status) {
        Hierarchy::makeNameUnique(reg, e);
        m_selected = e;
        m_selection.sync(m_selected, reg);
        pushHistory();
        m_status = status;
    };

    if (AssetTypes::isModel(ext)) {
        const std::string rel = portableProjectPath(path, m_projectRoot);
        const std::shared_ptr<const ModelData> data = MeshLibrary::modelData(rel);
        if (!data) {
            m_status = tr("Model açılamadı: ") + MeshLibrary::error(rel);
            return;
        }
        Entity e = m_editScene->createEntity(fs::u8path(path).stem().u8string());
        e.getComponent<TransformComponent>().position = at;
        auto& mr = e.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = rel;
        // Model zemine otursun: kutusunun altı bırakılan noktada.
        if (data->bounds.valid()) e.getComponent<TransformComponent>().position.y = at.y - data->bounds.min.y;
        // Animasyonlu model ilk klibini oynar (Model Animasyonu bileşeni).
        if (!data->animations.empty()) e.addComponent<Animator3DComponent>();
        finish(e.getHandle(), tr("Model eklendi: ") + path);
        return;
    }
    if (AssetTypes::isImage(ext)) {   // 3D sprite (kameraya dönük)
        const unsigned int tex = AssetManager::loadTexture(path);
        if (!tex) { m_status = tr("Doku yüklenemedi: ") + path; return; }
        Entity e = m_editScene->createEntity(fs::u8path(path).stem().u8string());
        auto& sp = e.addComponent<SpriteComponent>();
        sp.textureID = tex;
        sp.texturePath = portableProjectPath(path, m_projectRoot);
        int w = 64, h = 64;
        if (AssetManager::getTextureSize(tex, w, h)) sp.size = { static_cast<float>(w), static_cast<float>(h) };
        auto& s3 = e.addComponent<Sprite3DComponent>();
        s3.billboard = Billboard3D::AxisY;
        // Yüksekliği 1 metre civarı olsun; tabanı zeminde.
        s3.pixelSize = sp.size.y > 0.f ? 1.f / sp.size.y : 0.01f;
        e.getComponent<TransformComponent>().position = at + glm::vec3(0.f, 0.5f, 0.f);
        finish(e.getHandle(), tr("3D sprite eklendi: ") + path);
        return;
    }
    if (path.size() > 12 && path.compare(path.size() - 12, 12, ".prefab.json") == 0) {
        const entt::entity h = SceneSerializer::instantiatePrefab(*m_editScene, path);
        if (h == entt::null) { m_status = tr("Prefab açılamadı: ") + path; return; }
        Transform3D::setWorldPosition(reg, h, at);
        finish(h, tr("Prefab örneği: ") + path);
        return;
    }
    if (AssetTypes::isAudio(ext)) {
        Entity e = m_editScene->createEntity(fs::u8path(path).stem().u8string());
        e.getComponent<TransformComponent>().position = at;
        auto& au = e.addComponent<AudioSourceComponent>();
        au.filePath = portableProjectPath(path, m_projectRoot);
        au.playOnStart = true;
        au.positional = true;
        au.minDistance = 1.f;
        au.maxDistance = 20.f;
        finish(e.getHandle(), tr("AudioSource eklendi: ") + path);
        return;
    }
    // Sahne ve diğerleri: 2D görünümdeki davranış.
    handleViewportDrop(path, glm::vec2(at.x, at.y));
}

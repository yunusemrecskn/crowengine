#include "Editor/UI/Gizmo3D.h"
#include <imgui.h>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float kHandlePx = 92.f;   // ok boyu (ekranda px)
constexpr float kHitPx = 7.f;       // isabet payı (px)
constexpr int   kRingSegments = 72;

ImU32 axisColor(int axis, bool hot, float alpha = 1.f) {
    if (hot) return IM_COL32(255, 208, 74, static_cast<int>(255.f * alpha));
    static const int rgb[4][3] = { { 226, 86, 86 }, { 124, 196, 66 }, { 76, 136, 234 }, { 228, 228, 228 } };
    const int* c = rgb[std::clamp(axis, 0, 3)];
    return IM_COL32(c[0], c[1], c[2], static_cast<int>(255.f * alpha));
}

float distToSegment(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-8f ? std::clamp(glm::dot(p - a, ab) / len2, 0.f, 1.f) : 0.f;
    return glm::length(p - (a + ab * t));
}

bool pointInQuad(const glm::vec2& p, const glm::vec2 q[4]) {
    float sign = 0.f;
    for (int i = 0; i < 4; ++i) {
        const glm::vec2 a = q[i], b = q[(i + 1) % 4];
        const float cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        if (std::abs(cross) < 1e-6f) continue;
        if (sign == 0.f) sign = cross;
        else if ((cross > 0.f) != (sign > 0.f)) return false;
    }
    return sign != 0.f;
}

// Doğru (p + s·d) üzerinde ışına (o + u·r) en yakın noktanın s'si.
float closestParam(const glm::vec3& p, const glm::vec3& d, const glm::vec3& o, const glm::vec3& r) {
    const glm::vec3 w0 = p - o;
    const float a = glm::dot(d, d), b = glm::dot(d, r), c = glm::dot(r, r);
    const float dd = glm::dot(d, w0), e = glm::dot(r, w0);
    const float denom = a * c - b * b;
    if (std::abs(denom) < 1e-8f) return 0.f;
    return (b * e - c * dd) / denom;
}

bool rayPlane(const glm::vec3& o, const glm::vec3& d, const glm::vec3& p, const glm::vec3& n, glm::vec3& out) {
    const float denom = glm::dot(d, n);
    if (std::abs(denom) < 1e-6f) return false;
    const float t = glm::dot(p - o, n) / denom;
    out = o + d * t;
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}

void basisFor(const glm::vec3& axis, glm::vec3& u, glm::vec3& w) {
    u = std::abs(axis.y) < 0.9f ? glm::normalize(glm::cross(axis, glm::vec3(0.f, 1.f, 0.f)))
                                : glm::normalize(glm::cross(axis, glm::vec3(1.f, 0.f, 0.f)));
    w = glm::cross(axis, u);
}

float angleOn(const glm::vec3& point, const glm::vec3& center, const glm::vec3& axis) {
    glm::vec3 u, w;
    basisFor(axis, u, w);
    const glm::vec3 v = point - center;
    return std::atan2(glm::dot(v, w), glm::dot(v, u));
}

float snapTo(float v, float step) { return step > 0.f ? std::round(v / step) * step : v; }

int axisIndex(int part) {   // X, Y, Z sırası (Part::X = 1)
    return part - 1;
}

}  // namespace

// ── Ekran yardımcıları ─────────────────────────────────────────────────────
bool Gizmo3D::project(const View& v, const glm::vec3& world, glm::vec2& screen) {
    const glm::vec4 clip = v.viewProj * glm::vec4(world, 1.f);
    if (clip.w <= 1e-6f) return false;
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    screen = v.min + glm::vec2((ndc.x * 0.5f + 0.5f) * v.size.x, (0.5f - ndc.y * 0.5f) * v.size.y);
    return std::isfinite(screen.x) && std::isfinite(screen.y);
}

void Gizmo3D::ray(const View& v, const glm::vec2& screen, glm::vec3& origin, glm::vec3& dir) {
    const glm::vec2 local = (screen - v.min) / glm::max(v.size, glm::vec2(1.f));
    const glm::vec2 ndc(local.x * 2.f - 1.f, 1.f - local.y * 2.f);
    const glm::mat4 inv = glm::inverse(v.viewProj);
    glm::vec4 n = inv * glm::vec4(ndc, -1.f, 1.f);
    glm::vec4 f = inv * glm::vec4(ndc, 1.f, 1.f);
    n /= n.w;
    f /= f.w;
    origin = glm::vec3(n);
    const glm::vec3 d = glm::vec3(f) - origin;
    const float len = glm::length(d);
    dir = len > 1e-12f ? d / len : v.cameraForward;
}

float Gizmo3D::pixelsToWorld(const View& v, const glm::vec3& at, float pixels) {
    const float h = std::max(v.size.y, 1.f);
    if (v.orthographic) return v.orthoHeight * pixels / h;
    const float depth = std::max(glm::dot(at - v.cameraPos, v.cameraForward), 1e-3f);
    return 2.f * depth * std::tan(v.fovY * 0.5f) * pixels / h;
}

glm::vec3 Gizmo3D::axisOf(Part part, const glm::quat& rotation, bool local) const {
    glm::vec3 a(0.f);
    switch (part) {
    case Part::X: case Part::RingX: case Part::YZ: a = { 1.f, 0.f, 0.f }; break;
    case Part::Y: case Part::RingY: case Part::XZ: a = { 0.f, 1.f, 0.f }; break;
    case Part::Z: case Part::RingZ: case Part::XY: a = { 0.f, 0.f, 1.f }; break;
    default: return a;
    }
    return local ? glm::normalize(rotation * a) : a;
}

// ── İsabet ─────────────────────────────────────────────────────────────────
Gizmo3D::Part Gizmo3D::hitTest(const Pose& pose, const View& v, const glm::vec2& mouse, Mode mode, bool local) const {
    glm::vec2 sc;
    if (!project(v, pose.position, sc)) return Part::None;
    const float L = pixelsToWorld(v, pose.position, kHandlePx);
    const glm::vec3 axes[3] = { axisOf(Part::X, pose.rotation, local), axisOf(Part::Y, pose.rotation, local),
                                axisOf(Part::Z, pose.rotation, local) };
    Part best = Part::None;
    float bestDist = kHitPx;

    if (mode == Mode::Move || mode == Mode::Scale) {
        if (mode == Mode::Move && glm::length(mouse - sc) < 9.f) return Part::Center;
        if (mode == Mode::Scale && std::abs(mouse.x - sc.x) < 8.f && std::abs(mouse.y - sc.y) < 8.f) return Part::Uniform;
        if (mode == Mode::Move) {
            const Part planes[3] = { Part::XY, Part::XZ, Part::YZ };
            const int pairs[3][2] = { { 0, 1 }, { 0, 2 }, { 1, 2 } };
            for (int i = 0; i < 3; ++i) {
                const glm::vec3 a = axes[pairs[i][0]], b = axes[pairs[i][1]];
                if (std::abs(glm::dot(glm::cross(a, b), v.cameraForward)) < 0.15f) continue;   // kenardan görünüyor
                glm::vec2 q[4];
                const glm::vec3 corners[4] = { pose.position + (a + b) * (0.2f * L), pose.position + a * (0.42f * L) + b * (0.2f * L),
                                               pose.position + (a + b) * (0.42f * L), pose.position + a * (0.2f * L) + b * (0.42f * L) };
                bool ok = true;
                for (int k = 0; k < 4 && ok; ++k) ok = project(v, corners[k], q[k]);
                if (ok && pointInQuad(mouse, q)) return planes[i];
            }
        }
        const Part parts[3] = { Part::X, Part::Y, Part::Z };
        for (int i = 0; i < 3; ++i) {
            glm::vec2 a, b;
            if (!project(v, pose.position + axes[i] * (0.18f * L), a) || !project(v, pose.position + axes[i] * (1.08f * L), b))
                continue;
            if (glm::length(b - sc) < 12.f) continue;   // kameraya doğru bakıyor
            const float d = distToSegment(mouse, a, b);
            if (d < bestDist) { bestDist = d; best = parts[i]; }
        }
        return best;
    }

    if (mode == Mode::Rotate) {
        const float R = L * 0.9f;
        const Part rings[3] = { Part::RingX, Part::RingY, Part::RingZ };
        for (int i = 0; i < 3; ++i) {
            glm::vec3 u, w;
            basisFor(axes[i], u, w);
            glm::vec2 prev;
            bool hasPrev = false;
            for (int s = 0; s <= kRingSegments; ++s) {
                const float t = glm::two_pi<float>() * static_cast<float>(s) / kRingSegments;
                const glm::vec3 p = pose.position + (u * std::cos(t) + w * std::sin(t)) * R;
                glm::vec2 sp;
                if (!project(v, p, sp)) { hasPrev = false; continue; }
                if (hasPrev) {
                    const float d = distToSegment(mouse, prev, sp);
                    if (d < bestDist) { bestDist = d; best = rings[i]; }
                }
                prev = sp;
                hasPrev = true;
            }
        }
        if (best != Part::None) return best;
        const float viewRing = kHandlePx * 0.9f * 1.18f;
        if (std::abs(glm::length(mouse - sc) - viewRing) < kHitPx) return Part::RingView;
    }
    return Part::None;
}

// ── Girdi ──────────────────────────────────────────────────────────────────
bool Gizmo3D::update(Pose& pose, const Ctx& c, Mode mode) {
    m_started = false;
    m_finished = false;
    if (mode == Mode::None) {
        if (m_active != Part::None) m_finished = true;
        m_active = m_hot = Part::None;
        return false;
    }
    const bool local = c.local || mode == Mode::Scale;
    glm::vec3 ro, rd;
    ray(c.view, c.mouse, ro, rd);

    if (m_active == Part::None) {
        m_hot = hitTest(pose, c.view, c.mouse, mode, local);
        if (m_hot == Part::None || !c.mouseClicked) return m_hot != Part::None;
        // Sürükleme başlar.
        m_active = m_hot;
        m_started = true;
        m_local = local;
        m_start = pose;
        m_start.scaleRatio = glm::vec3(1.f);
        m_startMouse = c.mouse;
        m_length = pixelsToWorld(c.view, pose.position, kHandlePx);
        const glm::vec3 axis = axisOf(m_active, pose.rotation, local);
        switch (m_active) {
        case Part::X: case Part::Y: case Part::Z:
            m_startParam = closestParam(pose.position, axis, ro, rd);
            if (mode == Mode::Scale && std::abs(m_startParam) < m_length * 0.05f) m_startParam = m_length;
            break;
        case Part::XY: case Part::XZ: case Part::YZ:
            if (!rayPlane(ro, rd, pose.position, axis, m_startHit)) m_startHit = pose.position;
            break;
        case Part::Center:
            if (!rayPlane(ro, rd, pose.position, c.view.cameraForward, m_startHit)) m_startHit = pose.position;
            break;
        case Part::RingX: case Part::RingY: case Part::RingZ: case Part::RingView: {
            const glm::vec3 ax = m_active == Part::RingView ? c.view.cameraForward : axis;
            glm::vec3 hit;
            m_startAngle = rayPlane(ro, rd, pose.position, ax, hit) ? angleOn(hit, pose.position, ax) : 0.f;
            m_lastAngle = m_startAngle;
            m_accumAngle = 0.f;
            break;
        }
        default: break;
        }
        return true;
    }

    if (!c.mouseDown) {   // bırakıldı
        m_active = Part::None;
        m_finished = true;
        return true;
    }

    // ── Sürükleme ───────────────────────────────────────────────────────
    const glm::vec3 axis = axisOf(m_active, m_start.rotation, m_local);
    pose = m_start;
    switch (m_active) {
    case Part::X: case Part::Y: case Part::Z: {
        const float t = closestParam(m_start.position, axis, ro, rd);
        if (mode == Mode::Scale) {
            float ratio = m_startParam != 0.f ? t / m_startParam : 1.f;
            ratio = std::clamp(ratio, -1000.f, 1000.f);
            if (c.snap) ratio = snapTo(ratio, c.snapScale);
            if (std::abs(ratio) < 1e-3f) ratio = ratio < 0.f ? -1e-3f : 1e-3f;
            pose.scaleRatio[axisIndex(static_cast<int>(m_active))] = ratio;
        } else {
            float delta = t - m_startParam;
            if (c.snap && m_local) delta = snapTo(delta, c.snapMove);
            pose.position = m_start.position + axis * delta;
            if (c.snap && !m_local) {
                const int i = axisIndex(static_cast<int>(m_active));
                pose.position[i] = snapTo(pose.position[i], c.snapMove);
            }
        }
        break;
    }
    case Part::XY: case Part::XZ: case Part::YZ: case Part::Center: {
        const glm::vec3 n = m_active == Part::Center ? c.view.cameraForward : axis;
        glm::vec3 hit;
        if (!rayPlane(ro, rd, m_start.position, n, hit)) break;
        glm::vec3 delta = hit - m_startHit;
        // Çok uzağa kaçma (düzlem neredeyse kenardan görünürken).
        const float limit = m_length * 2000.f;
        if (glm::length(delta) > limit) delta = glm::normalize(delta) * limit;
        if (c.snap && m_local && m_active != Part::Center) {
            glm::vec3 a(0.f), b(0.f);
            if (m_active == Part::XY) { a = axisOf(Part::X, m_start.rotation, true); b = axisOf(Part::Y, m_start.rotation, true); }
            if (m_active == Part::XZ) { a = axisOf(Part::X, m_start.rotation, true); b = axisOf(Part::Z, m_start.rotation, true); }
            if (m_active == Part::YZ) { a = axisOf(Part::Y, m_start.rotation, true); b = axisOf(Part::Z, m_start.rotation, true); }
            delta = a * snapTo(glm::dot(delta, a), c.snapMove) + b * snapTo(glm::dot(delta, b), c.snapMove);
        }
        pose.position = m_start.position + delta;
        if (c.snap && (!m_local || m_active == Part::Center)) {
            for (int i = 0; i < 3; ++i) {
                const bool fixedAxis = (m_active == Part::XY && i == 2) || (m_active == Part::XZ && i == 1) ||
                                       (m_active == Part::YZ && i == 0);
                if (!fixedAxis) pose.position[i] = snapTo(pose.position[i], c.snapMove);
            }
        }
        break;
    }
    case Part::RingX: case Part::RingY: case Part::RingZ: case Part::RingView: {
        const glm::vec3 ax = m_active == Part::RingView ? c.view.cameraForward : axis;
        glm::vec3 hit;
        if (rayPlane(ro, rd, m_start.position, ax, hit)) {
            const float a = angleOn(hit, m_start.position, ax);
            float d = a - m_lastAngle;
            while (d > glm::pi<float>()) d -= glm::two_pi<float>();
            while (d < -glm::pi<float>()) d += glm::two_pi<float>();
            m_accumAngle += d;
            m_lastAngle = a;
        }
        float total = m_accumAngle;
        if (c.snap && c.snapAngle > 0.f) total = glm::radians(snapTo(glm::degrees(total), c.snapAngle));
        pose.rotation = glm::normalize(glm::angleAxis(total, ax) * m_start.rotation);
        break;
    }
    case Part::Uniform: {
        const glm::vec2 d = c.mouse - m_startMouse;
        float ratio = std::max(0.01f, 1.f + (d.x - d.y) * 0.01f);
        if (c.snap) ratio = std::max(c.snapScale, snapTo(ratio, c.snapScale));
        pose.scaleRatio = glm::vec3(ratio);
        break;
    }
    default: break;
    }
    return true;
}

// ── Çizim ──────────────────────────────────────────────────────────────────
void Gizmo3D::draw(ImDrawList* dl, const Pose& pose, const View& v, Mode mode, bool localAxes) const {
    if (mode == Mode::None || !dl) return;
    glm::vec2 sc;
    if (!project(v, pose.position, sc)) return;
    const bool local = (m_active != Part::None ? m_local : localAxes) || mode == Mode::Scale;
    const float L = pixelsToWorld(v, pose.position, kHandlePx);
    const glm::vec3 axes[3] = { axisOf(Part::X, pose.rotation, local), axisOf(Part::Y, pose.rotation, local),
                                axisOf(Part::Z, pose.rotation, local) };
    const Part focus = m_active != Part::None ? m_active : m_hot;
    auto im = [](const glm::vec2& p) { return ImVec2(p.x, p.y); };

    if (mode == Mode::Move || mode == Mode::Scale) {
        const Part axisParts[3] = { Part::X, Part::Y, Part::Z };
        if (mode == Mode::Move) {   // düzlem kareleri (normalinin rengiyle)
            const Part planes[3] = { Part::XY, Part::XZ, Part::YZ };
            const int pairs[3][2] = { { 0, 1 }, { 0, 2 }, { 1, 2 } };
            const int normalAxis[3] = { 2, 1, 0 };
            for (int i = 0; i < 3; ++i) {
                const glm::vec3 a = axes[pairs[i][0]], b = axes[pairs[i][1]];
                if (std::abs(glm::dot(glm::cross(a, b), v.cameraForward)) < 0.15f) continue;
                const glm::vec3 corners[4] = { pose.position + (a + b) * (0.2f * L), pose.position + a * (0.42f * L) + b * (0.2f * L),
                                               pose.position + (a + b) * (0.42f * L), pose.position + a * (0.2f * L) + b * (0.42f * L) };
                ImVec2 q[4];
                bool ok = true;
                for (int k = 0; k < 4 && ok; ++k) {
                    glm::vec2 s;
                    ok = project(v, corners[k], s);
                    q[k] = im(s);
                }
                if (!ok) continue;
                const bool hot = focus == planes[i];
                dl->AddConvexPolyFilled(q, 4, axisColor(normalAxis[i], hot, hot ? 0.55f : 0.28f));
                dl->AddPolyline(q, 4, axisColor(normalAxis[i], hot, 0.9f), ImDrawFlags_Closed, 1.f);
            }
        }
        for (int i = 0; i < 3; ++i) {
            glm::vec2 a, b;
            if (!project(v, pose.position + axes[i] * (0.18f * L), a) || !project(v, pose.position + axes[i] * L, b)) continue;
            if (glm::length(b - sc) < 12.f) continue;
            const bool hot = focus == axisParts[i] || (mode == Mode::Scale && focus == Part::Uniform);
            const ImU32 col = axisColor(i, hot);
            dl->AddLine(im(a), im(b), col, hot ? 3.5f : 2.5f);
            const glm::vec2 dir = glm::normalize(b - sc);
            const glm::vec2 perp(-dir.y, dir.x);
            if (mode == Mode::Move) {
                dl->AddTriangleFilled(im(b + dir * 13.f), im(b + perp * 5.5f), im(b - perp * 5.5f), col);
            } else {
                dl->AddRectFilled(ImVec2(b.x - 5.f, b.y - 5.f), ImVec2(b.x + 5.f, b.y + 5.f), col);
            }
        }
        if (mode == Mode::Move) {
            const bool hot = focus == Part::Center;
            dl->AddCircle(im(sc), 7.f, axisColor(3, hot), 24, hot ? 2.5f : 1.8f);
        } else {
            const bool hot = focus == Part::Uniform;
            dl->AddRect(ImVec2(sc.x - 6.f, sc.y - 6.f), ImVec2(sc.x + 6.f, sc.y + 6.f), axisColor(3, hot), 0.f, 0, hot ? 2.5f : 1.8f);
        }
        return;
    }

    // Döndür: halkalar; kameradan uzak yarısı soluk.
    const float R = L * 0.9f;
    const Part rings[3] = { Part::RingX, Part::RingY, Part::RingZ };
    for (int i = 0; i < 3; ++i) {
        glm::vec3 u, w;
        basisFor(axes[i], u, w);
        const bool hot = focus == rings[i];
        glm::vec2 prev;
        bool hasPrev = false;
        for (int s = 0; s <= kRingSegments; ++s) {
            const float t = glm::two_pi<float>() * static_cast<float>(s) / kRingSegments;
            const glm::vec3 dir = u * std::cos(t) + w * std::sin(t);
            glm::vec2 sp;
            if (!project(v, pose.position + dir * R, sp)) { hasPrev = false; continue; }
            if (hasPrev) {
                const glm::vec3 toCam = v.orthographic ? -v.cameraForward : glm::normalize(v.cameraPos - pose.position);
                const bool front = glm::dot(dir, toCam) >= -0.05f;
                dl->AddLine(im(prev), im(sp), axisColor(i, hot, front ? 1.f : 0.25f), hot ? 3.f : (front ? 2.2f : 1.2f));
            }
            prev = sp;
            hasPrev = true;
        }
    }
    const bool viewHot = focus == Part::RingView;
    dl->AddCircle(im(sc), kHandlePx * 0.9f * 1.18f, axisColor(3, viewHot, viewHot ? 1.f : 0.6f), 64, viewHot ? 2.5f : 1.5f);
    if (m_active != Part::None && std::abs(m_accumAngle) > 1e-4f) {   // dönen açı
        char text[24];
        float shown = glm::degrees(m_accumAngle);
        std::snprintf(text, sizeof(text), "%.1f°", shown);
        dl->AddText(ImVec2(sc.x + 12.f, sc.y - 22.f), IM_COL32(255, 255, 255, 230), text);
    }
}

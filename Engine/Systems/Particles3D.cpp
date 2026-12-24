#include "Systems/Particles3D.h"
#include "Scene/Scene.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace {

std::mt19937& rng() {
    static std::mt19937 gen{ std::random_device{}() };
    return gen;
}

float frand(float a, float b) {
    if (b < a) std::swap(a, b);
    return std::uniform_real_distribution<float>(a, b)(rng());
}

// Yayıcının dünya matrisinden doğurma bilgileri.
struct Frame {
    glm::vec3 origin{ 0.f };
    glm::mat3 basis{ 1.f };   // yerel → dünya (ölçek dahil): çıkış şekli
    glm::vec3 dir{ 0.f, 1.f, 0.f }, t{ 1.f, 0.f, 0.f }, b{ 0.f, 0.f, 1.f };
};

Frame frameOf(const ParticleEmitter3DComponent& em, const glm::mat4& world) {
    Frame f;
    f.origin = glm::vec3(world[3]);
    f.basis = glm::mat3(world);
    glm::mat3 rotation = f.basis;
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(rotation[c]);
        rotation[c] = len > 1e-8f ? rotation[c] / len : glm::vec3(c == 0, c == 1, c == 2);
    }
    glm::vec3 d = rotation * em.direction;
    f.dir = glm::length(d) > 1e-8f ? glm::normalize(d) : glm::vec3(0.f, 1.f, 0.f);
    const glm::vec3 helper = std::abs(f.dir.y) < 0.99f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f);
    f.t = glm::normalize(glm::cross(helper, f.dir));
    f.b = glm::cross(f.dir, f.t);
    return f;
}

int spawn(ParticleEmitter3DComponent& em, const Frame& f, int count) {
    const int capacity = std::max(0, em.maxParticles);
    if (em.pool.capacity() < static_cast<size_t>(capacity) && em.pool.empty()) em.pool.reserve(static_cast<size_t>(capacity));
    const float cosSpread = std::cos(glm::radians(std::clamp(em.spread, 0.f, 180.f)));
    int born = 0;
    for (; born < count && static_cast<int>(em.pool.size()) < capacity; ++born) {
        ParticleEmitter3DComponent::Particle p;
        glm::vec3 offset(0.f);
        if (em.shape == EmitShape3D::Sphere) {
            // Küre hacminde düzgün: yön küre yüzeyinden, yarıçap küp kökle.
            const float z = frand(-1.f, 1.f), phi = frand(0.f, 6.2831853f);
            const float s = std::sqrt(std::max(0.f, 1.f - z * z));
            offset = glm::vec3(s * std::cos(phi), z, s * std::sin(phi)) * (std::max(em.radius, 0.f) * std::cbrt(frand(0.f, 1.f)));
        } else if (em.shape == EmitShape3D::Box) {
            offset = glm::vec3(frand(-0.5f, 0.5f), frand(-0.5f, 0.5f), frand(-0.5f, 0.5f)) * glm::max(em.boxSize, glm::vec3(0.f));
        }
        const glm::vec3 worldOffset = f.basis * offset;
        p.pos = em.worldSpace ? f.origin + worldOffset : worldOffset;
        // Yön: eksen çevresinde koni (küresel başlıkta düzgün).
        const float cosTheta = 1.f - frand(0.f, 1.f) * (1.f - cosSpread);
        const float sinTheta = std::sqrt(std::max(0.f, 1.f - cosTheta * cosTheta));
        const float phi = frand(0.f, 6.2831853f);
        const glm::vec3 d = f.dir * cosTheta + (f.t * std::cos(phi) + f.b * std::sin(phi)) * sinTheta;
        p.vel = d * frand(em.speedMin, em.speedMax);
        p.maxLife = std::max(0.05f, frand(em.lifeMin, em.lifeMax));
        p.life = p.maxLife;
        em.pool.push_back(p);
    }
    if (born > 0) em.hasEmitted = true;
    return born;
}

}  // namespace

namespace Particles3D {

void update(Scene& scene, float dt, bool onlyPreview) {
    auto& reg = scene.getRegistry();
    if (reg.storage<ParticleEmitter3DComponent>().empty()) return;
    dt = std::max(dt, 0.f);
    std::vector<entt::entity> finished;
    for (auto [e, em] : reg.view<ParticleEmitter3DComponent>().each()) {
        if (onlyPreview && !em.preview) continue;
        if (!onlyPreview && reg.any_of<DisabledTag, FrozenTag>(e)) continue;   // kapalı/donuk: bekler
        const Frame f = frameOf(em, Transform3D::world(reg, e));
        em.origin = f.origin;
        if (em.emitting && em.rate > 0.f) {
            em.emitAccum += em.rate * dt;
            float whole = std::floor(em.emitAccum);
            if (!(whole >= 0.f)) {   // NaN / sonsuz hız
                whole = 0.f;
                em.emitAccum = 0.f;
            }
            em.emitAccum -= whole;
            const int count = whole < static_cast<float>(em.maxParticles) ? static_cast<int>(whole) : em.maxParticles;
            spawn(em, f, count);
        }
        const float damping = em.drag > 0.f ? std::exp(-em.drag * dt) : 1.f;
        size_t alive = 0;
        for (size_t i = 0; i < em.pool.size(); ++i) {
            ParticleEmitter3DComponent::Particle p = em.pool[i];
            p.life -= dt;
            if (p.life <= 0.f) continue;
            p.vel = (p.vel + em.gravity * dt) * damping;
            p.pos += p.vel * dt;
            em.pool[alive++] = p;
        }
        em.pool.resize(alive);
        if (!onlyPreview && em.autoDestroy && em.hasEmitted && !em.emitting && em.pool.empty()) finished.push_back(e);
    }
    for (entt::entity e : finished)
        if (reg.valid(e)) scene.destroyEntity(Entity(e, &scene));
}

int burst(entt::registry& reg, entt::entity emitter, int count) {
    auto* em = reg.valid(emitter) ? reg.try_get<ParticleEmitter3DComponent>(emitter) : nullptr;
    if (!em) return 0;
    const Frame f = frameOf(*em, Transform3D::world(reg, emitter));
    em->origin = f.origin;
    if (count < 0) count = std::max(0, em->maxParticles - static_cast<int>(em->pool.size()));
    return spawn(*em, f, count);
}

int aliveCount(const entt::registry& reg) {
    int n = 0;
    for (auto [e, em] : reg.view<const ParticleEmitter3DComponent>().each()) n += static_cast<int>(em.pool.size());
    return n;
}

}  // namespace Particles3D

#include "Systems/AnimationTree.h"
#include "Systems/AnimationSystem.h"
#include "Systems/Animation3D.h"
#include "Scene/Scene.h"
#include "Scene/Components/Components.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace AnimationTree {
namespace {

void ensureValues(AnimationTreeComponent& tree) {
    const size_t old = tree.values.size();
    if (old == tree.params.size()) return;
    tree.values.resize(tree.params.size());
    for (size_t i = old; i < tree.params.size(); ++i) tree.values[i] = tree.params[i].value;
}

float valueAt(const AnimationTreeComponent& tree, int i) {
    if (i < 0 || i >= static_cast<int>(tree.params.size())) return 0.f;
    return i < static_cast<int>(tree.values.size()) ? tree.values[static_cast<size_t>(i)]
                                                    : tree.params[static_cast<size_t>(i)].value;
}

// Durumun oynattığı animasyon(lar): karışımda alttaki nokta asıl, üstteki ağırlıkla.
struct Pick {
    std::string primary, secondary;
    float weight = 0.f;   // secondary'nin ağırlığı
};

Pick pick(const AnimationTreeComponent& tree, const AnimState& state, bool blendable) {
    Pick p;
    if (state.blendParam.empty() || state.points.empty()) {
        p.primary = state.animation;
        return p;
    }
    const float v = valueAt(tree, tree.findParam(state.blendParam));
    const std::vector<AnimBlendPoint>& pts = state.points;   // at'e göre sıralı
    if (v <= pts.front().at) { p.primary = pts.front().animation; return p; }
    if (v >= pts.back().at) { p.primary = pts.back().animation; return p; }
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        if (v > pts[i + 1].at) continue;
        const float span = std::max(pts[i + 1].at - pts[i].at, 1e-6f);
        const float w = std::clamp((v - pts[i].at) / span, 0.f, 1.f);
        if (blendable) {
            p.primary = pts[i].animation;
            p.secondary = pts[i + 1].animation;
            p.weight = w;
        } else {
            p.primary = w < 0.5f ? pts[i].animation : pts[i + 1].animation;   // sprite: en yakın
        }
        return p;
    }
    p.primary = pts.back().animation;
    return p;
}

const AnimationClip* clipOf(const AnimationPlayerComponent* ap, const std::string& name) {
    if (!ap || name.empty()) return nullptr;
    const int i = ap->find(name);
    return i >= 0 ? &ap->animations[static_cast<size_t>(i)] : nullptr;
}

// Ağacın sürdüğü oynatıcılar: AnimationPlayer, sprite klipleri ve 3D model
// animasyonu (Animator3D; durumların animasyon adları modelin klipleridir).
struct Players {
    entt::registry* reg = nullptr;
    entt::entity e = entt::null;
    AnimationPlayerComponent* ap = nullptr;
    SpriteAnimationComponent* sprite = nullptr;
    Animator3DComponent* a3 = nullptr;
    std::shared_ptr<const ModelData> model;   // a3'ün modeli
};

const ModelAnimation* clip3D(const Players& pl, const std::string& name) {
    if (!pl.a3 || !pl.model || name.empty()) return nullptr;
    const int i = pl.model->findAnimation(name);
    return i >= 0 ? &pl.model->animations[static_cast<size_t>(i)] : nullptr;
}

// Karışabilen (ağırlıkla üst üste binebilen) animasyon: AnimationPlayer ya da 3D.
bool blendable(const Players& pl, const std::string& name) { return clipOf(pl.ap, name) || clip3D(pl, name); }

// Animasyonun bir turu (saniye). Bilinmiyorsa 0: "bitince" hemen sağlanır.
float lengthOf(const Players& pl, const std::string& name) {
    if (const AnimationClip* clip = clipOf(pl.ap, name)) return clip->length;
    if (const ModelAnimation* clip = clip3D(pl, name)) return clip->duration;
    if (pl.sprite)
        if (const SpriteClip* clip = pl.sprite->findClip(name); clip && clip->fps > 0.f)
            return static_cast<float>(clip->frames.size()) / clip->fps;
    return 0.f;
}

// Oynatıcının o anki oranı (0..1; bilinmiyorsa -1).
float phaseOf(const Players& pl, const std::string& name) {
    if (const AnimationClip* clip = clipOf(pl.ap, name)) return pl.ap->time / std::max(clip->length, 1e-4f);
    if (const ModelAnimation* clip = clip3D(pl, name)) return pl.a3->time / std::max(clip->duration, 1e-4f);
    return -1.f;
}

// phase >= 0: animasyonun aynı oranındaki yerden başlar (karışımın asıl
// noktası değişince). fade: 3D modelde önceki klipten geçiş süresi.
void playAnim(Players& pl, const std::string& name, float phase = -1.f, float fade = 0.f) {
    if (name.empty()) return;
    if (const AnimationClip* clip = clipOf(pl.ap, name)) {
        Animation::play(*pl.ap, name, /*restart=*/true);
        if (phase >= 0.f) {
            pl.ap->time = std::clamp(phase, 0.f, 1.f) * clip->length;
            pl.ap->fresh = false;
        }
        return;
    }
    if (const ModelAnimation* clip = clip3D(pl, name)) {
        if (phase >= 0.f) {
            Animation3D::play(*pl.reg, pl.e, name, 0.f, /*restart=*/false);
            if (pl.a3->current == name) pl.a3->time = std::clamp(phase, 0.f, 1.f) * clip->duration;
            else pl.a3->nextPhase = phase;
        } else {
            Animation3D::play(*pl.reg, pl.e, name, std::max(fade, 0.f), /*restart=*/true);
        }
        return;
    }
    if (pl.sprite) pl.sprite->play(name, /*restart=*/true);
}

// 1D karışımın üstteki noktası (3D: animatör kendi karıştırır).
void setMix3D(Players& pl, const Pick& p) {
    if (!pl.a3) return;
    const bool on = !p.secondary.empty() && p.weight > 0.f && clip3D(pl, p.secondary);
    pl.a3->mixClip = on ? p.secondary : std::string();
    pl.a3->mixWeight = on ? p.weight : 0.f;
}

void enter(AnimationTreeComponent& tree, int state, float fade, Players& pl) {
    tree.previous = tree.current;
    tree.fadingFrom = tree.playing;
    tree.fadingFromTime = pl.ap ? pl.ap->time : 0.f;
    tree.current = state;
    tree.stateTime = 0.f;
    tree.fadeTime = 0.f;
    tree.fadeLength = fade > 0.f && clipOf(pl.ap, tree.fadingFrom) ? fade : 0.f;
    const AnimState& s = tree.states[static_cast<size_t>(state)];
    const Pick p = pick(tree, s, blendable(pl, s.animation) || (!s.points.empty() && blendable(pl, s.points.front().animation)));
    tree.playing = p.primary;
    playAnim(pl, p.primary, -1.f, fade);
    setMix3D(pl, p);
}

// Uygulanmış değerlerin üstüne başka bir animasyonun anındaki değerleri karıştırır.
void mixClip(entt::registry& reg, entt::entity player, const AnimationClip& clip, float time, float weight) {
    if (weight <= 0.f) return;
    for (const AnimTrack& track : clip.tracks) {
        if (track.events || !track.enabled || track.keys.empty()) continue;
        Animation::ValueType type;
        if (!Animation::propertyType(track.property, type)) continue;
        const entt::entity target = Animation::resolve(reg, player, track.target);
        if (target == entt::null) continue;
        glm::vec4 other, now;
        if (!Animation::sample(track, time, type, other) || !Animation::getProperty(reg, target, track.property, now))
            continue;
        const bool discrete = type == Animation::ValueType::Bool || type == Animation::ValueType::Int;
        const glm::vec4 out = discrete ? (weight >= 0.5f ? other : now) : now + (other - now) * std::min(weight, 1.f);
        Animation::setProperty(reg, target, track.property, out);
    }
}

// Döngü kipine göre ilerletilen süre (çapraz geçişte çıkılan animasyon).
float advanceTime(const AnimationClip& clip, float t, float step) {
    const float length = std::max(clip.length, 1e-4f);
    t += step;
    if (clip.loop == AnimLoop::None) return std::clamp(t, 0.f, length);
    t = std::fmod(t, length);
    return t < 0.f ? t + length : t;
}

}  // namespace

bool setParam(AnimationTreeComponent& tree, const std::string& name, float value) {
    const int i = tree.findParam(name);
    if (i < 0) return false;
    ensureValues(tree);
    tree.values[static_cast<size_t>(i)] = value;
    return true;
}

float param(const AnimationTreeComponent& tree, const std::string& name) {
    return valueAt(tree, tree.findParam(name));
}

bool test(const AnimationTreeComponent& tree, const AnimCondition& c) {
    const int i = tree.findParam(c.param);
    if (i < 0) return false;
    const float v = valueAt(tree, i);
    switch (c.op) {
        case AnimCompare::IsTrue:   return v > 0.5f;
        case AnimCompare::IsFalse:  return v <= 0.5f;
        case AnimCompare::Greater:  return v > c.value;
        case AnimCompare::Less:     return v < c.value;
        case AnimCompare::Equal:    return std::fabs(v - c.value) < 1e-4f;
        case AnimCompare::NotEqual: return std::fabs(v - c.value) >= 1e-4f;
    }
    return false;
}

bool travel(AnimationTreeComponent& tree, const std::string& state) {
    const int i = tree.findState(state);
    if (i < 0) return false;
    // Animasyon bir sonraki güncellemede başlar (bileşenlere oradan erişilir).
    tree.current = -1;
    tree.start = state;
    tree.started = false;
    return true;
}

const std::string& currentState(const AnimationTreeComponent& tree) {
    static const std::string none;
    const AnimState* s = tree.currentState();
    return s ? s->name : none;
}

void update(Scene& scene, float dt) {
    entt::registry& reg = scene.getRegistry();
    auto view = reg.view<AnimationTreeComponent>(entt::exclude<DisabledTag, FrozenTag>);
    if (view.begin() == view.end()) return;
    std::vector<AnimationStateChanged> changes;
    for (const entt::entity e : view) {
        AnimationTreeComponent& tree = view.get<AnimationTreeComponent>(e);
        if (!tree.active || tree.states.empty()) continue;
        ensureValues(tree);
        Players pl;
        pl.reg = &reg;
        pl.e = e;
        pl.ap = reg.try_get<AnimationPlayerComponent>(e);
        pl.sprite = reg.try_get<SpriteAnimationComponent>(e);
        pl.a3 = reg.try_get<Animator3DComponent>(e);
        if (pl.a3) pl.model = Animation3D::modelOf(reg, e);
        AnimationPlayerComponent* ap = pl.ap;
        SpriteAnimationComponent* sprite = pl.sprite;
        const std::string before = currentState(tree);

        if (!tree.started || tree.current < 0 || tree.current >= static_cast<int>(tree.states.size())) {
            tree.started = true;
            const int s = tree.findState(tree.start);
            enter(tree, s >= 0 ? s : 0, 0.f, pl);
        } else {
            const AnimState& state = tree.states[static_cast<size_t>(tree.current)];
            tree.stateTime += dt * state.speed;
            const float length = lengthOf(pl, tree.playing);
            const bool ended = tree.stateTime >= length;
            for (const AnimTransition& tr : tree.transitions) {
                if (tr.to < 0 || tr.to >= static_cast<int>(tree.states.size())) continue;
                if (tr.from != tree.current && !(tr.from < 0 && tr.to != tree.current)) continue;
                if (tr.atEnd && !ended) continue;
                if (!std::all_of(tr.conditions.begin(), tr.conditions.end(),
                                 [&](const AnimCondition& c) { return test(tree, c); }))
                    continue;
                for (const AnimCondition& c : tr.conditions)   // tetik kullanıldı
                    if (const int i = tree.findParam(c.param);
                        i >= 0 && tree.params[static_cast<size_t>(i)].type == AnimParamType::Trigger)
                        tree.values[static_cast<size_t>(i)] = 0.f;
                enter(tree, tr.to, tr.fade, pl);
                break;
            }
        }

        // 1D karışım: parametre değişince asıl nokta değişebilir (aynı orandan sürer).
        const AnimState& state = tree.states[static_cast<size_t>(tree.current)];
        if (!state.blendParam.empty() && !state.points.empty()) {
            const Pick p = pick(tree, state, blendable(pl, state.points.front().animation));
            if (p.primary != tree.playing) {
                const float phase = phaseOf(pl, tree.playing);
                tree.playing = p.primary;
                playAnim(pl, p.primary, phase);
            }
            setMix3D(pl, p);
        }
        // Durumun hızı: oynatıcıların hızı ve sprite kliplerinin çarpanı.
        if (ap) ap->speed = state.speed;
        if (sprite) sprite->speedScale = state.speed;
        if (pl.a3 && pl.model) pl.a3->speed = state.speed;

        // Kullanılmayan tetikler bu karede kapanır (sonraki duruma taşınmaz).
        for (size_t i = 0; i < tree.params.size(); ++i)
            if (tree.params[i].type == AnimParamType::Trigger) tree.values[i] = 0.f;

        const std::string& after = currentState(tree);
        if (after != before) changes.push_back({ e, before, after });
    }
    for (const AnimationStateChanged& ev : changes)
        if (reg.valid(ev.entity)) scene.events().emit(ev);
}

void blend(Scene& scene, float dt) {
    entt::registry& reg = scene.getRegistry();
    auto view = reg.view<AnimationTreeComponent, AnimationPlayerComponent>(entt::exclude<DisabledTag, FrozenTag>);
    for (const entt::entity e : view) {
        AnimationTreeComponent& tree = view.get<AnimationTreeComponent>(e);
        const AnimationPlayerComponent& ap = view.get<AnimationPlayerComponent>(e);
        if (!tree.active || !tree.currentState()) continue;
        const AnimState& state = *tree.currentState();
        // Çapraz geçiş: çıkılan animasyon kendi zamanında sürer, ağırlığı azalır.
        if (tree.fadeLength > 0.f && tree.fadeTime < tree.fadeLength) {
            tree.fadeTime += dt;
            if (const AnimationClip* from = clipOf(&ap, tree.fadingFrom)) {
                tree.fadingFromTime = advanceTime(*from, tree.fadingFromTime, dt * state.speed);
                mixClip(reg, e, *from, tree.fadingFromTime, 1.f - std::clamp(tree.fadeTime / tree.fadeLength, 0.f, 1.f));
            }
        }
        // 1D karışım: üstteki nokta, asıl animasyonla aynı oranda.
        if (!state.blendParam.empty() && !state.points.empty()) {
            const Pick p = pick(tree, state, true);
            const AnimationClip* primary = clipOf(&ap, p.primary);
            const AnimationClip* secondary = clipOf(&ap, p.secondary);
            if (primary && secondary && p.weight > 0.f) {
                const float phase = ap.time / std::max(primary->length, 1e-4f);
                mixClip(reg, e, *secondary, phase * secondary->length, p.weight);
            }
        }
    }
}

}  // namespace AnimationTree

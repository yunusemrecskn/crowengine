#include "Systems/Animation3D.h"
#include "Systems/AnimationSystem.h"   // AnimationFinished
#include "Renderer3D/MeshLibrary.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/RenderChanges.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include <algorithm>
#include <cmath>

namespace Animation3D {
namespace {

const ModelAnimation* animationOf(const ModelData& model, const std::string& name) {
    const int i = model.findAnimation(name);
    return i >= 0 ? &model.animations[static_cast<size_t>(i)] : nullptr;
}

// Bileşenin istediği klip: adı boşsa modelin ilk animasyonu.
std::string wantedClip(const ModelData& model, const Animator3DComponent& a) {
    if (!a.clip.empty()) return a.clip;
    return model.animations.empty() ? std::string() : model.animations.front().name;
}

// Klibin içindeki anı ilerletir. Döngüsüzde uca gelince true.
bool advance(float& t, float duration, float step, bool loop) {
    if (duration <= 0.f) { t = 0.f; return !loop; }
    t += step;
    if (loop) {
        if (t >= duration || t < 0.f) {
            t = std::fmod(t, duration);
            if (t < 0.f) t += duration;
        }
        return false;
    }
    if (t >= duration) { t = duration; return step > 0.f; }
    if (t <= 0.f) { t = 0.f; return step < 0.f; }
    return false;
}

Animator3DRuntime& runtimeOf(Animator3DComponent& a) {
    if (!a.runtime.ptr) a.runtime.ptr = std::make_shared<Animator3DRuntime>();
    return *a.runtime.ptr;
}

// Bir animatörün bir adımı: klip değişimi, ilerletme, geçiş, poz.
void step(const std::shared_ptr<const ModelData>& model, Animator3DComponent& a, float dt, bool* finished) {
    Animator3DRuntime& rt = runtimeOf(a);
    const bool fresh = rt.model != model || rt.world.size() != model->nodes.size();
    if (rt.model != model) {
        rt.model = model;
        rt.skinned.clear();
        rt.skinnedVersion = ~std::uint64_t(0);
    }

    const std::string want = wantedClip(*model, a);
    const ModelAnimation* clip = animationOf(*model, want);
    if (a.current != want) {
        const float fade = a.nextFade >= 0.f ? a.nextFade : a.blendTime;
        if (!fresh && fade > 0.f && animationOf(*model, a.current)) {
            a.fadingFrom = a.current;
            a.fadingFromTime = a.time;
            a.fadeTime = 0.f;
            a.fadeLength = fade;
        } else {
            a.fadingFrom.clear();
            a.fadeLength = 0.f;
        }
        a.current = want;
        a.time = clip && a.speed < 0.f ? clip->duration : 0.f;
        if (clip && a.nextPhase >= 0.f) a.time = std::clamp(a.nextPhase, 0.f, 1.f) * clip->duration;
        a.finished = false;
        a.nextFade = -1.f;
        a.nextPhase = -1.f;
    }

    if (a.loop) a.finished = false;   // bittikten sonra döngü açıldı: sürer
    if (clip && a.playing && dt != 0.f && !a.finished)
        if (advance(a.time, clip->duration, dt * a.speed, a.loop)) {
            a.finished = true;
            if (finished) *finished = true;
        }
    const ModelAnimation* from = nullptr;
    if (a.fadeLength > 0.f) {
        if (a.playing) a.fadeTime += std::fabs(dt);
        from = animationOf(*model, a.fadingFrom);
        if (!from || a.fadeTime >= a.fadeLength) {
            a.fadeLength = 0.f;
            a.fadingFrom.clear();
            from = nullptr;
        } else if (a.playing) {
            advance(a.fadingFromTime, from->duration, dt * a.speed, a.loop);
        }
    }

    // Poz: klip, 1D karışım (aynı oranda), çıkılan klipten geçiş.
    ModelPose::rest(*model, rt.local);
    if (clip) ModelPose::sample(*model, *clip, a.time, rt.local);
    if (clip && !a.mixClip.empty() && a.mixWeight > 0.f)
        if (const ModelAnimation* mix = animationOf(*model, a.mixClip)) {
            const float phase = clip->duration > 0.f ? a.time / clip->duration : 0.f;
            ModelPose::rest(*model, rt.scratch);
            ModelPose::sample(*model, *mix, phase * mix->duration, rt.scratch);
            ModelPose::blend(rt.local, rt.scratch, a.mixWeight);
        }
    if (from) {
        ModelPose::rest(*model, rt.scratch);
        ModelPose::sample(*model, *from, a.fadingFromTime, rt.scratch);
        ModelPose::blend(rt.scratch, rt.local, std::clamp(a.fadeTime / a.fadeLength, 0.f, 1.f));
        rt.local.swap(rt.scratch);
    }
    ModelPose::worldMatrices(*model, rt.local, rt.world);
    ++rt.poseVersion;
}

// Kemiğin ebeveyn modelinin uzayındaki matrisi (poz ya da dinlenme).
bool boneLocal(const entt::registry& reg, entt::entity owner, const std::string& bone, glm::mat4& out) {
    if (bone.empty()) return false;
    const std::shared_ptr<const ModelData> model = modelOf(reg, owner);
    if (!model) return false;
    const int node = model->findNode(bone);
    if (node < 0) return false;
    const Animator3DRuntime* rt = pose(reg, owner);
    out = rt ? rt->world[static_cast<size_t>(node)] : model->nodes[static_cast<size_t>(node)].world;
    return true;
}

void moveAttachments(entt::registry& reg) {
    auto view = reg.view<BoneAttachment3DComponent, TransformComponent>(entt::exclude<DisabledTag, FrozenTag>);
    for (const entt::entity e : view) {
        const entt::entity owner = Hierarchy::parent(reg, e);
        glm::mat4 local;
        if (owner == entt::null || !boneLocal(reg, owner, view.get<BoneAttachment3DComponent>(e).bone, local)) continue;
        TransformComponent& t = view.get<TransformComponent>(e);
        Transform3D::decompose(local, t.position, t.rotation, t.scale);
        if (reg.all_of<RenderTrackingState>(e)) RenderChanges::mark(reg, e, RenderDirty::Transform);
    }
}

}  // namespace

std::shared_ptr<const ModelData> modelOf(const entt::registry& reg, entt::entity e) {
    const auto* mr = reg.valid(e) ? reg.try_get<MeshRendererComponent>(e) : nullptr;
    if (!mr || mr->source != MeshSource::Model || mr->modelPath.empty()) return nullptr;
    return MeshLibrary::modelData(mr->modelPath);
}

std::vector<std::string> clips(const entt::registry& reg, entt::entity e) {
    std::vector<std::string> out;
    if (const auto model = modelOf(reg, e))
        for (const ModelAnimation& a : model->animations) out.push_back(a.name);
    return out;
}

float length(const entt::registry& reg, entt::entity e, const std::string& name) {
    const auto model = modelOf(reg, e);
    const ModelAnimation* a = model ? animationOf(*model, name) : nullptr;
    return a ? a->duration : 0.f;
}

bool play(entt::registry& reg, entt::entity e, const std::string& name, float fade, bool restart) {
    auto* a = reg.valid(e) ? reg.try_get<Animator3DComponent>(e) : nullptr;
    if (!a) return false;
    const auto model = modelOf(reg, e);
    a->playing = true;
    // Klip boşsa modelin ilk animasyonu oynar: o ad istendiğinde de "aynı klip" sayılır.
    const std::string playingClip = model ? wantedClip(*model, *a) : a->clip;
    if (playingClip == name && a->current == name) {
        a->clip = name;
        // Aynı klip baştan (istendi ya da döngüsüz klip bitmişti): o anki pozdan geçişle.
        if (restart || a->finished) {
            const float f = fade >= 0.f ? fade : a->blendTime;
            a->fadingFrom = f > 0.f ? a->current : std::string();
            a->fadingFromTime = a->time;
            a->fadeTime = 0.f;
            a->fadeLength = f > 0.f ? f : 0.f;
            const ModelAnimation* clip = model ? animationOf(*model, name) : nullptr;
            a->time = clip && a->speed < 0.f ? clip->duration : 0.f;
            a->finished = false;
        }
    } else {
        a->clip = name;
        a->nextFade = fade;
    }
    return model && animationOf(*model, name);
}

void stop(Animator3DComponent& a) { a.playing = false; }

void update(Scene& scene, float dt) {
    entt::registry& reg = scene.getRegistry();
    std::vector<AnimationFinished> done;
    auto view = reg.view<Animator3DComponent>(entt::exclude<DisabledTag, FrozenTag>);
    for (const entt::entity e : view) {
        Animator3DComponent& a = view.get<Animator3DComponent>(e);
        const std::shared_ptr<const ModelData> model = modelOf(reg, e);
        if (!model || model->animations.empty()) {   // animasyonsuz: dinlenme pozu (statik)
            a.runtime.ptr.reset();
            continue;
        }
        bool finished = false;
        step(model, a, dt, &finished);
        if (finished) done.push_back({ e, a.current });
    }
    if (!reg.storage<BoneAttachment3DComponent>().empty()) moveAttachments(reg);
    for (const AnimationFinished& ev : done)
        if (reg.valid(ev.player)) scene.events().emit(ev);
}

void refresh(entt::registry& reg, float dt, entt::entity advanceEntity) {
    auto view = reg.view<Animator3DComponent>();
    for (const entt::entity e : view) {
        Animator3DComponent& a = view.get<Animator3DComponent>(e);
        const std::shared_ptr<const ModelData> model = modelOf(reg, e);
        if (!model || model->animations.empty()) {
            a.runtime.ptr.reset();
            continue;
        }
        step(model, a, e == advanceEntity ? dt : 0.f, nullptr);
    }
    if (!reg.storage<BoneAttachment3DComponent>().empty()) moveAttachments(reg);
}

const Animator3DRuntime* pose(const entt::registry& reg, entt::entity e) {
    const auto* a = reg.valid(e) ? reg.try_get<Animator3DComponent>(e) : nullptr;
    if (!a || !a->runtime.ptr) return nullptr;
    const Animator3DRuntime& rt = *a->runtime.ptr;
    if (!rt.model || rt.world.size() != rt.model->nodes.size()) return nullptr;
    const auto* mr = reg.try_get<MeshRendererComponent>(e);
    if (!mr || mr->source != MeshSource::Model) return nullptr;
    // Model değiştiyse (başka dosya, yeniden yükleme) poz eskidir.
    if (MeshLibrary::modelData(mr->modelPath) != rt.model) return nullptr;
    return &rt;
}

bool boneWorld(const entt::registry& reg, entt::entity e, const std::string& bone, glm::mat4& out) {
    glm::mat4 local;
    if (!boneLocal(reg, e, bone, local)) return false;
    out = Transform3D::world(reg, e) * local;
    return true;
}

std::vector<std::string> bones(const entt::registry& reg, entt::entity e) {
    std::vector<std::string> out;
    const auto model = modelOf(reg, e);
    if (!model) return out;
    std::vector<char> listed(model->nodes.size(), 0);
    for (const ModelSkin& sk : model->skins)
        for (const int j : sk.joints)
            if (j >= 0 && static_cast<size_t>(j) < model->nodes.size() && !listed[static_cast<size_t>(j)] &&
                !model->nodes[static_cast<size_t>(j)].name.empty()) {
                listed[static_cast<size_t>(j)] = 1;
                out.push_back(model->nodes[static_cast<size_t>(j)].name);
            }
    for (size_t i = 0; i < model->nodes.size(); ++i)
        if (!listed[i] && !model->nodes[i].name.empty()) out.push_back(model->nodes[i].name);
    return out;
}

}  // namespace Animation3D

#include "Systems/AudioSources.h"
#include "Audio/AudioEngine.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/Transform3D.h"
#include "Platform/Input.h"
#include <algorithm>

namespace AudioSource {

bool play(AudioSourceComponent& a) {
    if (a.filePath.empty()) return false;
    auto& rt = a.runtime.ptr;
    if (!rt || AudioVoice::path(*rt) != a.filePath) {
        rt.reset();
        rt = AudioVoice::open(a.filePath, a.bus);
        if (!rt) return false;
    }
    AudioVoice::setBus(*rt, a.bus);
    AudioVoice::play(*rt, a.loop, a.volume);
    return true;
}

void stop(AudioSourceComponent& a) {
    if (a.runtime.ptr) AudioVoice::stop(*a.runtime.ptr);
}

void pause(AudioSourceComponent& a) {
    if (a.runtime.ptr) AudioVoice::pause(*a.runtime.ptr);
}

void resume(AudioSourceComponent& a) {
    if (a.runtime.ptr) AudioVoice::resume(*a.runtime.ptr);
}

bool isPaused(const AudioSourceComponent& a) {
    return a.runtime.ptr && AudioVoice::isPaused(*a.runtime.ptr);
}

bool isPlaying(const AudioSourceComponent& a) {
    return a.runtime.ptr && AudioVoice::isPlaying(*a.runtime.ptr);
}

namespace {
void updateWith(AudioSourceComponent& a, const glm::vec3& worldPosition, bool is3D) {
    // Konum sesten önce: playOnStart ilk karede doğru düzeyde başlasın.
    auto place = [&] {
        if (!a.runtime.ptr) return;
        if (!a.positional) AudioVoice::clearPosition(*a.runtime.ptr);
        else if (is3D) AudioVoice::setPosition3D(*a.runtime.ptr, worldPosition, a.minDistance, a.maxDistance);
        else AudioVoice::setPosition(*a.runtime.ptr, glm::vec2(worldPosition), a.minDistance, a.maxDistance);
    };
    if (!a.started) {
        a.started = true;
        if (a.playOnStart && a.positional && !a.filePath.empty()) {
            a.runtime.ptr = AudioVoice::open(a.filePath, a.bus);
            place();
        }
        if (a.playOnStart) play(a);
    }
    if (!a.runtime.ptr) return;
    AudioVoice::setBus(*a.runtime.ptr, a.bus);
    place();
    AudioVoice::setParams(*a.runtime.ptr, a.loop, a.volume);
}
}  // namespace

void update(AudioSourceComponent& a, glm::vec2 worldPosition) { updateWith(a, glm::vec3(worldPosition, 0.f), false); }
void update3D(AudioSourceComponent& a, glm::vec3 worldPosition) { updateWith(a, worldPosition, true); }

bool is3D(Scene& scene, entt::entity e) {
    return Transform3D::uses3D(scene.getRegistry(), e, /*includeChildren=*/false) ||
           (scene.getPrimaryCamera() == entt::null && scene.getPrimaryCamera3D() != entt::null);
}

void updateScene(Scene& scene) {
    entt::registry& reg = scene.getRegistry();
    // Dinleyici: birincil kamera (yoksa önceki dinleyici kalır; üstteki
    // kamerasız arayüz sahnesi alttakinin dinleyicisini silmesin).
    if (const entt::entity cam = scene.getPrimaryCamera(); cam != entt::null) {
        const float zoom = std::max(0.01f, reg.get<CameraComponent>(cam).zoom);
        const glm::vec2 view = Input::getGameViewSize();
        AudioEngine::setListener(Hierarchy::world(reg, cam).position, view.x * 0.5f / zoom);
    }
    if (const entt::entity cam = scene.getPrimaryCamera3D(); cam != entt::null)
        AudioEngine::setListener3D(Transform3D::worldPosition(reg, cam), Transform3D::right(reg, cam));
    // Kapalı ya da donuk nesnenin sesi kendiliğinden başlamaz (C1.1). 3D
    // nesnenin sesi 3D dinleyiciye göre (uzaklıklar metre).
    reg.view<AudioSourceComponent>(entt::exclude<DisabledTag, FrozenTag>).each(
        [&](entt::entity e, AudioSourceComponent& a) {
            if (a.positional && is3D(scene, e)) update3D(a, Transform3D::worldPosition(reg, e));
            else update(a, a.positional ? Hierarchy::world(reg, e).position : glm::vec2(0.f));
        });
}

void setSceneCovered(Scene& scene, bool covered) {
    scene.getRegistry().view<AudioSourceComponent>().each([covered](AudioSourceComponent& a) {
        if (covered) {
            // Yalnız o an çalanlar bekletilir: zaten susmuş ya da script'in kendi
            // duraklattığı ses, sahne açılınca kendiliğinden başlamaz.
            a.coverPaused = false;
            if (!isPlaying(a)) return;
            pause(a);
            a.coverPaused = isPaused(a);
        } else if (a.coverPaused) {
            a.coverPaused = false;
            resume(a);
        }
    });
}

} // namespace AudioSource

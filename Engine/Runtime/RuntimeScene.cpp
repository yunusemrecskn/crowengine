#include "Runtime/RuntimeScene.h"
#include "Scene/SceneSerializer.h"
#include "Scene/Components/Components.h"
#include "SceneRender/TilemapRenderer.h"
#include "Audio/AudioEngine.h"
#include "Core/Types.h"
#include <filesystem>

namespace {
bool g_musicEnabled = true;
}

void RuntimeScene::setMusicEnabled(bool enabled) { g_musicEnabled = enabled; }
bool RuntimeScene::musicEnabled() { return g_musicEnabled; }

RuntimeScene::RuntimeScene(std::string path, bool applyMusic)
    : Scene(std::filesystem::u8path(path).stem().u8string()), m_path(std::move(path)),
      m_applyMusic(applyMusic) {
    if (!SceneSerializer::deserialize(*this, m_path)) {
        LOG_ERROR("Sahne yüklenemedi: " << m_path);
        return;
    }
    // Sahnenin adı dosya adıdır ("level1", "GameOver"); dosyanın içindeki ad
    // editörden kalma olabilir. Script'ler world().getName() ile güvenle sorar.
    setName(std::filesystem::u8path(m_path).stem().u8string());

    // Tilemap dolu hücreleri → birleşik statik collider'lar. enablePhysics'ten
    // ÖNCE: üretilen gövdeler de fizik dünyasına katılsın.
    TilemapRenderer::generateColliders(*this);
    enablePhysics(settings().gravity);
    // 3D fizik yalnız gereken sahnede (Jolt dünyası birkaç MB tutar). Sonradan
    // eklenen ilk 3D fizik bileşeninde "physics" sistemi kurar.
    auto& reg = getRegistry();
    if (!reg.storage<RigidBody3DComponent>().empty() || !reg.storage<Collider3DComponent>().empty() ||
        !reg.storage<CharacterBody3DComponent>().empty())
        enablePhysics3D(settings().gravity3D);

    m_loaded = true;
}

void RuntimeScene::activate() {
    if (m_activated || !m_loaded) return;
    m_activated = true;
    if (m_applyMusic && g_musicEnabled) {
        if (!settings().music.empty())
            AudioEngine::playMusic(settings().music, true, settings().musicVolume);
        else
            AudioEngine::stopMusic();
    }
}

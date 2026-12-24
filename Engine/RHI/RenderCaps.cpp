#include "RHI/RenderCaps.h"
#include "RHI/GraphicsDevice.h"
#include "RHI/IndexedTextures.h"
#include "RHI/SpriteOrder.h"
#include "RHI/TiledLights.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace RHI {

RenderPlatform hostPlatform() {
#if defined(__APPLE__)
    return RenderPlatform::MacOS;
#else
    return RenderPlatform::Windows;
#endif
}

const char* platformKey(RenderPlatform platform) {
    switch (platform) {
    case RenderPlatform::MacOS:   return "macos";
    case RenderPlatform::Windows: return "windows";
    }
    return "windows";
}

const char* platformName(RenderPlatform platform) {
    switch (platform) {
    case RenderPlatform::MacOS:   return "macOS";
    case RenderPlatform::Windows: return "Windows";
    }
    return "Windows";
}

bool parsePlatform(const std::string& text, RenderPlatform& out) {
    std::string v = text;
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (v == "macos" || v == "mac" || v == "osx")  { out = RenderPlatform::MacOS;   return true; }
    if (v == "windows" || v == "win")              { out = RenderPlatform::Windows; return true; }
    return false;
}

const std::vector<RenderBackend>& platformBackends(RenderPlatform platform) {
    // Metal Apple'ın yerel API'sidir; motorun bütün hızlandırmaları orada açıktır.
    // Windows'ta Vulkan aynı yolları (256 dokulu çizim, bölgesel ışık,
    // kare kuyruğu) taşır; OpenGL 3.3 bunların hiçbirini taşımaz, uyumluluk
    // yedeğidir. Sıra "Otomatik"in deneme sırasıdır.
    static const std::vector<RenderBackend> mac{ RenderBackend::Metal, RenderBackend::OpenGL, RenderBackend::Vulkan };
    static const std::vector<RenderBackend> windows{ RenderBackend::Vulkan, RenderBackend::OpenGL };
    return platform == RenderPlatform::MacOS ? mac : windows;
}

bool platformSupports(RenderPlatform platform, RenderBackend backend) {
    const auto& list = platformBackends(platform);
    return std::find(list.begin(), list.end(), backend) != list.end();
}

RenderBackend platformDefault(RenderPlatform platform) { return platformBackends(platform).front(); }

bool validRendererChoice(RenderPlatform platform, const std::string& choice) {
    if (choice == "auto") return true;
    RenderBackend backend{};
    return parseBackend(choice, backend) && platformSupports(platform, backend);
}

std::string normalizedRendererChoice(RenderPlatform platform, const std::string& choice) {
    RenderBackend backend{};
    if (choice != "auto" && parseBackend(choice, backend) && platformSupports(platform, backend))
        return backendKey(backend);
    return "auto";
}

const char* backendVersion(RenderPlatform platform, RenderBackend backend) {
    switch (backend) {
    case RenderBackend::Metal:  return "macOS 12+";
    case RenderBackend::OpenGL: return platform == RenderPlatform::MacOS ? "4.1 Core" : "3.3 Core";
    case RenderBackend::Vulkan: return platform == RenderPlatform::MacOS ? "1.3 · MoltenVK" : "1.3";
    }
    return "";
}

FeatureCell featureSupport(RenderFeature feature, RenderBackend backend) {
    const bool gl = backend == RenderBackend::OpenGL;
    switch (feature) {
    case RenderFeature::TexturesPerDraw:
        // Metal: Tier 2 argument buffer; Vulkan: descriptor indexing. Cihaz
        // desteklemezse liveFeature 16'ya düşer.
        return { FeatureLevel::Yes, gl ? static_cast<int>(kMaxBatchTextures) : static_cast<int>(IndexedTextures::Count) };
    case RenderFeature::DirectSprites:
        return { gl ? FeatureLevel::None : FeatureLevel::Yes, 0 };
    case RenderFeature::TiledLights:
        return { gl ? FeatureLevel::None : FeatureLevel::Yes, 0 };
    case RenderFeature::GpuCulling:
        // Sıkıştırma yolu ucuz 2D quad'larda dispatch maliyetini geçemediği için
        // varsayılan değildir; uyarlanan CPU/raster ayıklaması üç API'de de açıktır.
        return { gl ? FeatureLevel::None : FeatureLevel::Optional, 0 };
    case RenderFeature::FrameQueue:
        return gl ? FeatureCell{ FeatureLevel::Driver, 0 } : FeatureCell{ FeatureLevel::Yes, 3 };
    case RenderFeature::PipelineCache:
        return { gl ? FeatureLevel::Driver : FeatureLevel::Yes, 0 };
    case RenderFeature::COUNT: break;
    }
    return {};
}

const char* featureKey(RenderFeature feature) {
    switch (feature) {
    case RenderFeature::TexturesPerDraw: return "textures_per_draw";
    case RenderFeature::DirectSprites:   return "direct_sprites";
    case RenderFeature::TiledLights:     return "tiled_lights";
    case RenderFeature::GpuCulling:      return "gpu_culling";
    case RenderFeature::FrameQueue:      return "frame_queue";
    case RenderFeature::PipelineCache:   return "pipeline_cache";
    case RenderFeature::COUNT: break;
    }
    return "";
}

FeatureCell liveFeature(RenderFeature feature, const GraphicsDevice& device) {
    const RenderBackend backend = device.backend();
    const bool gl = backend == RenderBackend::OpenGL;
    switch (feature) {
    case RenderFeature::TexturesPerDraw: {
        const bool indexed = !gl && device.supportsIndexedSprites() && IndexedTextures::enabled();
        return { FeatureLevel::Yes, indexed ? static_cast<int>(IndexedTextures::Count) : static_cast<int>(kMaxBatchTextures) };
    }
    case RenderFeature::DirectSprites:
        return { !gl && device.supportsSpriteOrdering() && SpriteOrder::enabled() ? FeatureLevel::Yes : FeatureLevel::None, 0 };
    case RenderFeature::TiledLights:
        return { !gl && TiledLights::enabled() ? FeatureLevel::Yes : FeatureLevel::None, 0 };
    case RenderFeature::GpuCulling: {
        if (gl || !device.supportsGpuCulling()) return {};
        const char* mode = std::getenv("CROWENGINE_GPU_CULLING");
        return { mode && mode[0] == '1' ? FeatureLevel::Yes : FeatureLevel::Optional, 0 };
    }
    case RenderFeature::FrameQueue: {
        const unsigned depth = device.framesInFlight();
        return depth ? FeatureCell{ FeatureLevel::Yes, static_cast<int>(depth) } : FeatureCell{ FeatureLevel::Driver, 0 };
    }
    case RenderFeature::PipelineCache:
        return { gl ? FeatureLevel::Driver : FeatureLevel::Yes, 0 };
    case RenderFeature::COUNT: break;
    }
    return {};
}

DeviceSummary summarizeDevice(const GraphicsDevice& device) {
    DeviceSummary s;
    s.backend = device.backend();
    s.device = device.deviceName();
    s.presentation = device.presentationMode();
    s.maxTexture = device.maxTextureDimension();
    s.framesInFlight = device.framesInFlight();
    s.gpuTimestamps = device.gpuTimestampsEnabled();
    s.asyncReadback = device.asyncReadbackCapabilities().rgba8;
    return s;
}

}  // namespace RHI

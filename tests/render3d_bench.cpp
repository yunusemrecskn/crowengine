// ══════════════════════════════════════════════════════════════════════════════
//  render3d_bench — 3D çizim yolunun ÖLÇÜM aracı (geçti/kaldı testi değildir)
//
//  Deterministik bir 3D sahneyi (zeminde ızgara hâlinde küp ve küreler, gölgeli
//  güneş) SceneRenderer ile 1920 × 1080 offscreen hedefe çizer ve raporlar:
//    • CPU p50 / en iyi — SceneRenderer::render içinde geçen süre (görünürlük,
//                         gölge kademeleri, ön geçiş, çizim komutları)
//    • kare ort         — N karenin toplam süresi / N; ölçüm GPU'nun boşalmasıyla
//                         biter, GPU işi de dahildir
//    • çizim sayıları   — ana geçiş, gölge ve ön geçiş (Renderer3D::lastStats)
//
//      ./CrowEngineRender3DBench metal
//      ./CrowEngineRender3DBench vulkan --count 8000 --frames 300
//      ./CrowEngineRender3DBench opengl --only noshadow
//      ./CrowEngineRender3DBench metal --scene templates/kristal3d/Vadi.json --compare
//      ./CrowEngineRender3DBench metal --only lights --lights 128 [--unclustered]
//      ./CrowEngineRender3DBench metal --scene templates/kristal3d/Vitrin.json --motion --gpu
//      ./CrowEngineRender3DBench metal --only taa --scale 75 --sharpness 45 --target-fps 120
//
//  Senaryolar: full (gölge 4 kademe + ortam gölgesi + FXAA), noshadow (gölge,
//  ortam gölgesi ve FXAA kapalı), physical (full + fiziksel gök + gökten ışık),
//  hdr (physical + bloom + otomatik pozlama: HDR hattı), lights (full + loş
//  güneş + ızgaranın üstünde --lights tane nokta/spot ışık, varsayılan 128),
//  fog (hdr + üstel sis), volumetric (fog + hacimsel güneş ışığı), taa (full,
//  FXAA yerine TAA: hız ön geçişi ve zamansal birikim), ssr (hdr + ekran uzayı
//  yansımaları; cilalı zemin: neredeyse her piksel ışın yürütür, en kötü durum).
//  --unclustered: kümelenmiş aydınlatma kapalı (her ışık her pikselde; karşılaştırma).
//  --scene: yalnız verilen sahne dosyası ölçülür (çalışma klasörü sahnenin
//  klasörü olur; script'ler ve fizik çalışmaz, sahne yüklendiği gibi çizilir).
//  --compare: ölçümden sonra bir kare kopyalı çizimle, bir kare tekli çizimle;
//  bir kare kümelemeli, bir kare kümelemesiz okunur; en büyük kanal farkları
//  basılır, 0 değilse çıkış kodu 1'dir.
//  --shot <dosya.png>: ölçümden sonraki kare PNG'ye yazılır (birden çok
//  senaryoda adın sonuna "-senaryo" eklenir).
//  Ölçümü Release derlemesinde alın; Debug sayıları anlamsızdır.
// ══════════════════════════════════════════════════════════════════════════════
#include "Platform/Window.h"
#include "RHI/GraphicsDevice.h"
#include "Renderer/Framebuffer.h"
#include "Renderer/Renderer2D.h"
#include "Renderer3D/Renderer3D.h"
#include "Assets/AssetManager.h"
#include "Scene/Scene.h"
#include "Scene/Components/Components.h"
#include "SceneRender/SceneRenderer.h"
#include "Scene/SceneSerializer.h"
#include "Renderer/ScreenCapture.h"
#include "Core/Log.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

int width = 1920, height = 1080;
bool motion = false;

bool parseInt(const char* arg, int& dest, int low, int high) {
    const char* end = arg + std::strlen(arg);
    const auto result = std::from_chars(arg, end, dest);
    return result.ec == std::errc{} && result.ptr == end && dest >= low && dest <= high;
}

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

void buildScene(Scene& scene, int count, const std::string& scenario, int lightCount) {
    Environment3DSettings& env = scene.settings().environment3D;
    const bool full = scenario != "noshadow";
    env.ambientOcclusion = full;
    env.antialias = scenario == "taa" ? Antialias3D::TAA : full ? Antialias3D::FXAA : Antialias3D::None;
    env.shadowDistance = 60.f;
    const bool fog = scenario == "fog" || scenario == "volumetric";
    const bool ssr = scenario == "ssr";
    if (scenario == "physical" || scenario == "hdr" || fog || ssr) {
        env.physicalSky = true;
        env.skyLighting = true;
    }
    if (scenario == "hdr" || fog || ssr) {
        env.bloom = true;
        env.autoExposure = true;
    }
    env.reflections = ssr;
    if (fog) {
        env.fog = true;
        env.fogDensity = 0.02f;
        env.volumetricLight = scenario == "volumetric";
    }
    Entity cam = scene.createEntity("Kamera");
    cam.addComponent<Camera3DComponent>();
    auto& ct = cam.getComponent<TransformComponent>();
    // Izgara kenarı ~√count · 1.6 m; kamera bütününü görür.
    const int side = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count)))));
    const float extent = static_cast<float>(side) * 1.6f;
    ct.position = { 0.f, extent * 0.45f, extent * 0.75f };
    ct.rotation = { -35.f, 0.f, 0.f };

    Entity sun = scene.createEntity("Güneş");
    auto& light = sun.addComponent<Light3DComponent>();
    light.intensity = scenario == "lights" ? 0.15f : 1.2f;
    light.castShadows = full;
    // Sisli senaryolarda güneş alçak ve karşıdan: huzmeler nesnelerin
    // arasından kameraya doğru uzanır (ileri saçılım).
    sun.getComponent<TransformComponent>().rotation = fog ? glm::vec3(-14.f, 165.f, 0.f) : glm::vec3(-50.f, -30.f, 0.f);

    Entity ground = scene.createEntity("Zemin");
    auto& gm = ground.addComponent<MeshRendererComponent>();
    gm.primitive = PrimitiveShape::Plane;
    gm.color = { 0.45f, 0.5f, 0.42f, 1.f };
    if (ssr) {   // cilalı zemin: nesneler zeminde yansır
        gm.metallic = 0.7f;
        gm.roughness = 0.12f;
    }
    ground.getComponent<TransformComponent>().scale = glm::vec3(extent * 1.4f);

    for (int i = 0; i < count; ++i) {
        const int x = i % side, z = i / side;
        Entity e = scene.createEntity("Nesne");
        auto& mr = e.addComponent<MeshRendererComponent>();
        mr.primitive = (i % 3 == 0) ? PrimitiveShape::Sphere : PrimitiveShape::Cube;
        // Az sayıda farklı malzeme: gerçek sahnelerde de malzeme paylaşılır.
        static const glm::vec4 colors[4] = { { 0.8f, 0.3f, 0.2f, 1.f }, { 0.2f, 0.5f, 0.8f, 1.f },
                                             { 0.9f, 0.8f, 0.3f, 1.f }, { 0.6f, 0.6f, 0.6f, 1.f } };
        mr.color = colors[(i / 3) % 4];
        mr.roughness = 0.5f;
        auto& t = e.getComponent<TransformComponent>();
        t.position = { (static_cast<float>(x) - side * 0.5f) * 1.6f, 0.5f, (static_cast<float>(z) - side * 0.5f) * 1.6f };
        t.rotation = { 0.f, static_cast<float>((i * 37) % 360), 0.f };
    }
    if (fog) {
        // Güneşle kameranın arasında yüksek sütunlar: gölgeleri sisin içinde
        // kameraya doğru uzanan karanlık şeritler (huzmelerin arası) çizer.
        for (int i = 0; i < 9; ++i) {
            Entity e = scene.createEntity("Sütun");
            auto& mr = e.addComponent<MeshRendererComponent>();
            mr.primitive = PrimitiveShape::Cube;
            mr.color = { 0.55f, 0.52f, 0.48f, 1.f };
            auto& t = e.getComponent<TransformComponent>();
            t.position = { (static_cast<float>(i) - 4.f) * extent * 0.11f, 7.f, -extent * 0.3f };
            t.scale = { 1.2f, 14.f, 1.2f };
        }
    }
    if (scenario != "lights") return;
    // Yerel ışıklar ızgaranın üstünde eşit aralıklı; menzil aralığın 1.2 katı
    // (bir noktaya ortalama birkaç ışık yetişir). Her dördüncüsü aşağı bakan spot.
    const int lightSide = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<float>(lightCount)))));
    const int lightRows = std::max(1, (lightCount + lightSide - 1) / lightSide);
    const float spacing = extent / static_cast<float>(lightSide);
    const float rowSpacing = extent / static_cast<float>(lightRows);
    static const glm::vec3 tints[5] = { { 1.f, 0.55f, 0.25f }, { 0.35f, 0.6f, 1.f }, { 1.f, 0.9f, 0.6f },
                                        { 0.5f, 1.f, 0.55f }, { 1.f, 0.4f, 0.7f } };
    for (int i = 0; i < lightCount; ++i) {
        const int x = i % lightSide, z = i / lightSide;
        Entity e = scene.createEntity("Lamba");
        auto& l = e.addComponent<Light3DComponent>();
        l.type = i % 4 == 3 ? LightType3D::Spot : LightType3D::Point;
        l.color = tints[i % 5];
        l.intensity = 2.f;
        l.range = std::max(spacing, rowSpacing) * 1.2f;
        l.spotAngle = 50.f;
        auto& t = e.getComponent<TransformComponent>();
        t.position = { -extent * 0.5f + (static_cast<float>(x) + 0.5f) * spacing, 1.4f,
                       -extent * 0.5f + (static_cast<float>(z) + 0.5f) * rowSpacing };
        t.rotation = { -90.f, 0.f, 0.f };
    }
}

struct Result {
    double cpuP50 = 0, cpuBest = 0, frameAvg = 0;
    double cpuP95 = 0, frameP50 = 0, frameP95 = 0, frameP99 = 0, gpuP50 = -1, gpuP95 = -1;
    int gpuFrames = 0, sunHits = 0, localHits = 0;
    Renderer3D::Stats stats;
};

double percentile(const std::vector<double>& sorted, int percent) {
    if (sorted.empty()) return -1;
    return sorted[(sorted.size() * percent + 99) / 100 - 1];
}

bool run(Window& window, Framebuffer& target, Scene& scene, int frames, Result& out) {
    std::vector<double> cpu, wall, gpu;
    cpu.reserve(static_cast<size_t>(frames));
    wall.reserve(static_cast<size_t>(frames));
    gpu.reserve(static_cast<size_t>(frames));
    auto* camera = scene.getRegistry().try_get<TransformComponent>(scene.getPrimaryCamera3D());
    if (!camera) return false;
    const TransformComponent initial = *camera;
    Renderer3D::Options world;
    world.exposureDeltaTime = 1.f / 60.f;
    world.waitForProbes = true;
    auto frame = [&](int index) {
        const auto begin = Clock::now();
        if (motion) {   // 180 karelik döngü. Isınma da aynı yolu izler, duvar saatine bağlı değildir.
            const float phase = (index % 180) * (6.28318530718f / 180.f);
            camera->position.x = initial.position.x + 0.7f * std::sin(phase);
            camera->rotation.y = initial.rotation.y + 6.f * std::sin(phase);
        }
        if (!window.beginFrame(false)) return false;
        target.bind();
        Renderer2D::clear(0.f, 0.f, 0.f, 1.f);
        SceneRenderer::Options options;
        options.shaderTime = motion ? (index + 20) / 60.f : 0.f;
        options.world3D = &world;
        const auto t = Clock::now();
        const bool ok = SceneRenderer::render(scene, width, height, options);
        if (index >= 0) {
            cpu.push_back(msSince(t));
            if (Renderer3D::lastStats().sunShadowCached) ++out.sunHits;
            if (Renderer3D::lastStats().localShadowsCached) ++out.localHits;
        }
        target.unbind();
        window.endFrame();
        if (index >= 0) wall.push_back(msSince(begin));
        return ok;
    };
    for (int i = -20; i < 0; ++i)   // ısınma: boru hatları, gök, gölge atlası
        if (!frame(i)) return false;
    GraphicsDevice* dev = window.getDevice();
    if (!dev->waitIdle() || dev->hasDeviceError()) return false;
    dev->enableFrameMeasurements(dev->gpuTimestampsEnabled());
    GraphicsDevice::GpuSample sample;
    while (dev->pollGpuSample(sample)) {}
    const auto start = Clock::now();
    for (int i = 0; i < frames; ++i)
        if (!frame(i)) return false;
    if (!dev->waitIdle() || dev->hasDeviceError()) return false;
    out.frameAvg = msSince(start) / frames;
    dev->enableFrameMeasurements(false);
    while (dev->pollGpuSample(sample))
        if (sample.milliseconds >= 0) gpu.push_back(sample.milliseconds);
    std::sort(cpu.begin(), cpu.end());
    std::sort(wall.begin(), wall.end());
    std::sort(gpu.begin(), gpu.end());
    out.cpuP50 = cpu[cpu.size() / 2];
    out.cpuBest = cpu.front();
    out.cpuP95 = percentile(cpu, 95);
    out.frameP50 = percentile(wall, 50);
    out.frameP95 = percentile(wall, 95);
    out.frameP99 = percentile(wall, 99);
    out.gpuFrames = static_cast<int>(gpu.size());
    out.gpuP50 = percentile(gpu, 50);
    out.gpuP95 = percentile(gpu, 95);
    out.stats = Renderer3D::lastStats();
    return true;
}

// Bir kare çizip hedefi okur; boş vektör: başarısız. TAA'da ve ekran
// yansımalarında sonuç önceki kareye bağlıdır: fresh ise geçmiş sıfırlanıp iki
// kare çizilir (ikincisi ilkini taşır / yansıtır), ikincisi okunur:
// karşılaştırılan iki yol aynı girdileri görür.
// fresh değilse ölçümün birikmiş geçmişiyle bir kare daha (çekim).
std::vector<unsigned char> capture(Window& window, Framebuffer& target, Scene& scene, bool fresh = true, float time = 0.f) {
    std::vector<unsigned char> pixels;
    const Environment3DSettings& env = scene.settings().environment3D;
    const bool temporal = fresh && (env.antialias == Antialias3D::TAA || env.reflections);
    if (temporal) Renderer3D::resetTemporal();
    for (int frame = temporal ? 0 : 1; frame < 2; ++frame) {
        if (!window.beginFrame(false)) return pixels;
        target.bind();
        Renderer2D::clear(0.f, 0.f, 0.f, 1.f);
        SceneRenderer::Options options;
        options.shaderTime = time;
        Renderer3D::Options world;
        world.exposureDeltaTime = 0.f;
        world.waitForProbes = true;
        options.world3D = &world;
        const bool ok = SceneRenderer::render(scene, width, height, options);
        target.unbind();
        window.endFrame();
        if (!ok) return pixels;
    }
    int w = 0, h = 0;
    if (!window.getDevice()->readRenderTarget(target.getHandle(), pixels, w, h)) pixels.clear();
    return pixels;
}

// Kopyalı ↔ tekli çizim: en büyük kanal farkı (-1: okunamadı).
int compareInstancing(Window& window, Framebuffer& target, Scene& scene, int& callsOn, int& callsOff) {
    Renderer3D::setInstancing(true);
    const std::vector<unsigned char> on = capture(window, target, scene);
    callsOn = Renderer3D::lastStats().drawCalls;
    Renderer3D::setInstancing(false);
    const std::vector<unsigned char> off = capture(window, target, scene);
    callsOff = Renderer3D::lastStats().drawCalls;
    Renderer3D::setInstancing(true);
    if (on.empty() || on.size() != off.size()) return -1;
    int worst = 0;
    for (size_t i = 0; i < on.size(); ++i) worst = std::max(worst, std::abs(on[i] - off[i]));
    return worst;
}

// Kümelemeli ↔ kümelemesiz aydınlatma: en büyük kanal farkı (-1: okunamadı).
int compareClustering(Window& window, Framebuffer& target, Scene& scene, bool clustered, int& visibleLights) {
    Renderer3D::setClusteredLights(true);
    const std::vector<unsigned char> on = capture(window, target, scene);
    visibleLights = Renderer3D::lastStats().clusteredLights;
    Renderer3D::setClusteredLights(false);
    const std::vector<unsigned char> off = capture(window, target, scene);
    Renderer3D::setClusteredLights(clustered);
    if (on.empty() || on.size() != off.size()) return -1;
    int worst = 0;
    for (size_t i = 0; i < on.size(); ++i) worst = std::max(worst, std::abs(on[i] - off[i]));
    return worst;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "kullanım: CrowEngineRender3DBench <metal|opengl|vulkan> [--count N] [--frames N] "
                             "[--only full|noshadow|physical|hdr|lights|fog|volumetric|taa|ssr] [--lights N] [--unclustered] "
                             "[--width W --height H] [--motion] [--gpu] [--no-shadow-cache] [--rt] [--rt-sun] [--gi] "
                             "[--scale 50..100] [--sharpness 0..100] [--target-fps 30..240] "
                             "[--scene sahne.json] [--compare] [--shot kare.png]\n");
        return 2;
    }
    RenderBackend backend{};
    if (!RHI::parseBackend(argv[1], backend) || !RHI::isBackendAvailable(backend)) {
        std::fprintf(stderr, "Backend yok: %s\n", argv[1]);
        return 3;
    }
    int count = 2000, frames = 200, lightCount = 128;
    int scale = 0, sharpness = -1, targetFps = 0;
    std::string only, scenePath, shotPath;
    bool compare = false, clustered = true, rt = false, rtSun = false, gi = false;
    RenderDeviceOptions renderOptions;
    renderOptions.gpuTimestamps = false;
    for (int i = 2; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--compare")) compare = true;
        else if (!std::strcmp(argv[i], "--unclustered")) clustered = false;
        else if (!std::strcmp(argv[i], "--motion")) motion = true;
        else if (!std::strcmp(argv[i], "--rt")) rt = true;
        else if (!std::strcmp(argv[i], "--rt-sun")) rtSun = true;
        else if (!std::strcmp(argv[i], "--gi")) gi = true;
        else if (!std::strcmp(argv[i], "--no-shadow-cache")) Renderer3D::setShadowCache(false);
        else if (!std::strcmp(argv[i], "--gpu")) renderOptions.gpuTimestamps = true;
        else if (i + 1 >= argc) return 2;
        else if (!std::strcmp(argv[i], "--width")) { if (!parseInt(argv[++i], width, 16, 8192)) return 2; }
        else if (!std::strcmp(argv[i], "--height")) { if (!parseInt(argv[++i], height, 16, 8192)) return 2; }
        else if (!std::strcmp(argv[i], "--scale")) { if (!parseInt(argv[++i], scale, 50, 100)) return 2; }
        else if (!std::strcmp(argv[i], "--sharpness")) { if (!parseInt(argv[++i], sharpness, 0, 100)) return 2; }
        else if (!std::strcmp(argv[i], "--target-fps")) { if (!parseInt(argv[++i], targetFps, 30, 240)) return 2; }
        else if (!std::strcmp(argv[i], "--lights")) { if (!parseInt(argv[++i], lightCount, 0, 10000)) return 2; }
        else if (!std::strcmp(argv[i], "--count")) { if (!parseInt(argv[++i], count, 1, 1000000)) return 2; }
        else if (!std::strcmp(argv[i], "--frames")) { if (!parseInt(argv[++i], frames, 10, 60000)) return 2; }
        else if (!std::strcmp(argv[i], "--only")) only = argv[++i];
        else if (!std::strcmp(argv[i], "--scene")) scenePath = std::filesystem::absolute(argv[++i]).string();
        else if (!std::strcmp(argv[i], "--shot")) shotPath = std::filesystem::absolute(argv[++i]).string();
        else { std::fprintf(stderr, "bilinmeyen seçenek: %s\n", argv[i]); return 2; }
    }
    if (targetFps || !scenePath.empty()) renderOptions.gpuTimestamps = true;
    std::vector<std::string> scenarios = { "full", "noshadow", "physical", "hdr", "lights", "fog", "volumetric", "taa",
                                           "ssr" };
    if (!scenePath.empty()) scenarios = { "scene" };
    if (!only.empty() && std::find(scenarios.begin(), scenarios.end(), only) == scenarios.end()) return 2;
    Log::setSink([](Log::Level level, const std::string& message) {
        if (level == Log::Level::Error) std::fprintf(stderr, "[hata] %s\n", message.c_str());
    });
    Window window;
    if (!window.init("Render 3D Bench", 320, 240, false, false, backend, false, renderOptions) || window.getBackend() != backend) {
        std::fprintf(stderr, "%s başlatılamadı\n", argv[1]);
        return 4;
    }
    AssetManager::init();
    Renderer2D::init();
    Renderer3D::setClusteredLights(clustered);
    Framebuffer target;
    if (!target.create(width, height)) {
        std::fprintf(stderr, "hedef kurulamadı\n");
        return 5;
    }
    if (scenePath.empty())
        std::printf("3D ölçüm: %s, %d nesne, %d kare, %dx%d\n", argv[1], count, frames, width, height);
    else
        std::printf("3D ölçüm: %s, %s, %d kare, %dx%d\n", argv[1], scenePath.c_str(), frames, width, height);
    std::printf("%-10s %9s %9s %9s %7s %8s %7s %8s\n", "senaryo", "CPU p50", "CPU en iyi", "kare ort", "çizim",
                "gölge", "ön", "çağrı");
    int status = 0;
    if (!scenePath.empty()) {
        std::filesystem::current_path(std::filesystem::path(scenePath).parent_path());
    }
    // Senaryoların sahneleri koşu boyunca yaşar: göz uyumunun durumu sahnenin
    // adresine bağlıdır; aynı adreste kurulan yeni sahne öncekinin pozlamasını
    // devralıp karşılaştırma karelerinde uyumunu sürdürürdü.
    std::vector<std::unique_ptr<Scene>> scenes;
    for (const std::string& scenario : scenarios) {
        if (!only.empty() && only != scenario) continue;
        scenes.push_back(std::make_unique<Scene>(scenario));
        Scene& scene = *scenes.back();
        if (scenePath.empty()) {
            buildScene(scene, count, scenario, lightCount);
        } else if (!SceneSerializer::deserialize(scene, std::filesystem::path(scenePath).filename().string())) {
            std::fprintf(stderr, "sahne yüklenemedi: %s\n", scenePath.c_str());
            status = 1;
            continue;
        }
        auto& env = scene.settings().environment3D;
        if (rt) env.reflections = env.rayTracedReflections = true;
        if (rtSun) env.rayTracedShadows = true;
        if (gi) env.indirectLighting = true;
        if (scale || sharpness >= 0 || targetFps) {
            env.antialias = Antialias3D::TAA;
            if (scale) env.temporalScale = scale;
            if (sharpness >= 0) env.temporalSharpness = sharpness * 0.01f;
            env.temporalTargetFps = targetFps;
        }
        Result r;
        if (!run(window, target, scene, frames, r)) {
            std::printf("%-10s başarısız\n", scenario.c_str());
            status = 1;
            continue;
        }
        std::printf("%-10s %7.2f ms %7.2f ms %7.2f ms %7d %8d %7d %8d\n", scenario.c_str(), r.cpuP50, r.cpuBest,
                    r.frameAvg, r.stats.draws, r.stats.shadowDraws, r.stats.depthDraws, r.stats.drawCalls);
        std::printf("RESULT %s %.3f %.3f %.3f %d %d %d %d\n", scenario.c_str(), r.cpuP50, r.cpuBest, r.frameAvg,
                    r.stats.draws, r.stats.shadowDraws, r.stats.depthDraws, r.stats.drawCalls);
        std::printf("TIMING %s fps=%.2f wall_p50=%.3f wall_p95=%.3f wall_p99=%.3f cpu_p95=%.3f "
                    "gpu_samples=%d gpu_p50=%.3f gpu_p95=%.3f motion=%d\n",
                    scenario.c_str(), 1000.0 / r.frameAvg, r.frameP50, r.frameP95, r.frameP99, r.cpuP95,
                    r.gpuFrames, r.gpuP50, r.gpuP95, motion ? 1 : 0);
        std::printf("CACHE %s sun=%d local=%d reused=%d sun_hits=%d local_hits=%d frames=%d\n",
                    scenario.c_str(), r.stats.sunShadowCached ? 1 : 0, r.stats.localShadowsCached ? 1 : 0,
                    r.stats.cachedShadowDraws, r.sunHits, r.localHits, frames);
        std::printf("DETAIL %s internal=%dx%d output=%dx%d scale=%d taa=%d taau=%d target=%d\n",
                    scenario.c_str(), r.stats.renderWidth, r.stats.renderHeight, r.stats.outputWidth, r.stats.outputHeight,
                    r.stats.renderScale, r.stats.temporal ? 1 : 0, r.stats.temporalUpscale ? 1 : 0, env.temporalTargetFps);
        const auto& rays = r.stats.rayTracing;
        std::printf("RAYS %s rt=%d ssr=%d sun_rt=%d instances=%u geometries=%u built=%u rebuilt=%d probes=%d bake_ms=%.2f\n",
                    scenario.c_str(), r.stats.rayTracedReflections, r.stats.reflections && !r.stats.rayTracedReflections,
                    r.stats.rayTracedShadows, rays.instances, rays.geometries, rays.built, rays.sceneUpdated,
                    r.stats.lightProbes, r.stats.probeBakeMs);
        if ((rt && !r.stats.rayTracedReflections) || (rtSun && !r.stats.rayTracedShadows) || (gi && !r.stats.lightProbes)) {
            std::fprintf(stderr, "İstenen ışın izleme ya da prob hesabı uygulanmadı\n");
            status = 1;
        }
        if (scenario == "volumetric" && !r.stats.volumetric) {
            std::printf("  hacimsel ışık çizilmedi\n");
            status = 1;
        }
        if (env.antialias == Antialias3D::TAA && !r.stats.temporal) {
            std::printf("  TAA uygulanmadı\n");
            status = 1;
        }
        if (scenario == "ssr" && !r.stats.reflections) {
            std::printf("  ekran yansıması izlenmedi\n");
            status = 1;
        }
        if (compare) {
            int on = 0, off = 0;
            const int diff = compareInstancing(window, target, scene, on, off);
            std::printf("  kopyalı ↔ tekli: en büyük fark %d, çağrı %d ↔ %d\n", diff, on, off);
            if (diff != 0) status = 1;
            int visibleLights = 0;
            const int lightDiff = compareClustering(window, target, scene, clustered, visibleLights);
            std::printf("  kümelemeli ↔ kümelemesiz: en büyük fark %d (%d yerel ışık görüntüde)\n", lightDiff,
                        visibleLights);
            if (lightDiff != 0) status = 1;
        }
        if (!shotPath.empty()) {
            std::string path = shotPath;
            if (only.empty() && scenePath.empty()) {
                const std::size_t dot = path.rfind('.');
                path.insert(dot == std::string::npos ? path.size() : dot, "-" + scenario);
            }
            const std::vector<unsigned char> pixels = capture(window, target, scene, false,
                                                               motion ? (frames + 19) / 60.f : 0.f);
            if (pixels.empty() || !ScreenCapture::writePNG(path, pixels, width, height)) {
                std::fprintf(stderr, "kare yazılamadı: %s\n", path.c_str());
                status = 1;
            } else {
                std::printf("  kare: %s\n", path.c_str());
            }
        }
    }
    scenes.clear();   // sahneler aygıt kapanmadan bırakılır
    target.destroy();
    Renderer2D::shutdown();
    AssetManager::shutdown();
    window.shutdown();
    return status;
}

// ══════════════════════════════════════════════════════════════════════════════
//  render3d_checks — 3D çizim yolunun GPU testleri (grafik oturumu gerekir)
//
//      CrowEngineRender3DTests <metal|opengl|vulkan> [görüntü.png]
//
//  Her arka uçta aynı beklentiler denetlenir: ön yüz ve ayıklama yönü, yerleşik
//  şekillerin dışa bakan yüzleri, derinlik testi, UV yönü (glTF: (0,0) resmin sol
//  üstü), noktasal ışık, yönlü gölge, gökyüzü, çizgiler, saydamlık ve 16 bitlik
//  hedef. İsteğe bağlı PNG bütün durumları yan yana gösterir (arka uçları gözle
//  karşılaştırmak için).
// ══════════════════════════════════════════════════════════════════════════════
#include "Platform/Window.h"
#include "RHI/GraphicsDevice.h"
#include "Renderer3D/MeshData.h"
#include "Renderer3D/Renderer3D.h"
#include "Renderer3D/SkyPanorama.h"
#include "Renderer/ScreenCapture.h"
#include "Renderer/Renderer2D.h"
#include "Renderer/Framebuffer.h"
#include "Assets/AssetManager.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Runtime/SceneManager.h"
#include "Renderer3D/MeshLibrary.h"
#include "Scene/Hierarchy.h"
#include "SceneRender/SceneRenderer.h"
#include "Core/Log.h"
#include "TestHarness.h"
#include "SkinnedBarModel.h"
#include "Systems/Animation3D.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {
constexpr int kW = 96, kH = 96;
std::atomic<bool> s_loggedError{ false };

struct Rgba { int r = 0, g = 0, b = 0, a = 0; };

struct Image {
    std::vector<unsigned char> pixels;
    int w = 0, h = 0;
    bool valid() const { return w == kW && h == kH && pixels.size() == static_cast<size_t>(w) * h * 4; }
    // x soldan, y ÜSTTEN sayılır (okuma satır 0 = alt; RHI sözleşmesi).
    Rgba at(int x, int y) const {
        if (!valid()) return {};
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        const unsigned char* p = &pixels[(static_cast<size_t>(h - 1 - y) * w + x) * 4];
        return { p[0], p[1], p[2], p[3] };
    }
    int luma(int x, int y) const {
        const Rgba p = at(x, y);
        return (p.r * 3 + p.g * 6 + p.b) / 10;
    }
};

bool near(const Rgba& p, int r, int g, int b, int tolerance = 8) {
    return std::abs(p.r - r) <= tolerance && std::abs(p.g - g) <= tolerance && std::abs(p.b - b) <= tolerance;
}

std::string describe(const Rgba& p) {
    char text[48];
    std::snprintf(text, sizeof(text), "(%d,%d,%d,%d)", p.r, p.g, p.b, p.a);
    return text;
}

void checkColor(const Image& image, int x, int y, int r, int g, int b, const std::string& label, int tolerance = 8) {
    const Rgba p = image.at(x, y);
    const bool ok = near(p, r, g, b, tolerance);
    const std::string text = label + " " + describe(p);
    TestHarness::check(ok, text.c_str(), __LINE__);
}

class Gpu {
public:
    Gpu(Window& window, RenderTargetHandle target) : m_window(window), m_dev(*window.getDevice()), m_target(target) {}
    GraphicsDevice& dev() { return m_dev; }
    RenderTargetHandle target() const { return m_target; }

    // Bir kare: hedefi temizle, body(dev) çizsin, kareyi bitir ve hedefi oku.
    template <class Body>
    Image frame(const glm::vec4& clear, Body&& body, RenderTargetHandle target = kDefaultRenderTarget) {
        const RenderTargetHandle t = target ? target : m_target;
        Image image;
        if (!m_window.beginFrame(false)) {
            CHECK(false, "kare başlatılamadı");
            return image;
        }
        m_dev.bindRenderTarget(t);
        m_dev.clear(clear.r, clear.g, clear.b, clear.a);
        body(m_dev);
        m_dev.bindRenderTarget(kDefaultRenderTarget);
        m_window.endFrame();
        if (t == m_target && !m_dev.readRenderTarget(t, image.pixels, image.w, image.h))
            CHECK(false, "hedef geri okunamadı");
        if (image.valid()) m_shots.push_back(image);
        return image;
    }

    const std::vector<Image>& shots() const { return m_shots; }

private:
    Window& m_window;
    GraphicsDevice& m_dev;
    RenderTargetHandle m_target;
    std::vector<Image> m_shots;
};

glm::mat4 projection() { return glm::perspective(glm::radians(60.f), 1.f, 0.1f, 100.f); }

Frame3DUniforms cameraFrame(const glm::vec3& eye, const glm::vec3& at) {
    Frame3DUniforms f;
    const glm::vec3 forward = glm::normalize(at - eye);
    const glm::vec3 up = std::abs(forward.y) > 0.99f ? glm::vec3(0.f, 0.f, -1.f) : glm::vec3(0.f, 1.f, 0.f);
    f.view = glm::lookAt(eye, at, up);
    f.viewProj = projection() * f.view;
    f.cameraPos = glm::vec4(eye, 0.f);
    f.ambientSky = { 0.f, 0.f, 0.f, 1.f };      // ışık yalnız lambalardan; pozlama 1
    f.ambientGround = { 0.f, 0.f, 0.f, 0.f };   // ton eşleme yok
    return f;
}

void addLight(Frame3DUniforms& f, LightType3D type, const glm::vec3& position, const glm::vec3& direction,
              const glm::vec3& color, float range = 10.f, bool shadow = false) {
    const int i = static_cast<int>(f.fogParams.w + 0.5f);
    Light3DGPU& l = f.lights[i];
    l.position = glm::vec4(position, static_cast<float>(type));
    l.direction = glm::vec4(glm::normalize(direction), range);
    l.color = glm::vec4(color, shadow ? 1.f : 0.f);
    f.fogParams.w = static_cast<float>(i + 1);
}

Object3DUniforms object(const glm::mat4& model, const glm::vec4& color, std::uint32_t flags) {
    Object3DUniforms o;
    o.model = model;
    o.normalMatrix = glm::mat4(glm::transpose(glm::inverse(glm::mat3(model))));
    o.baseColor = color;
    o.material = { 0.f, 1.f, 0.5f, static_cast<float>(flags) };
    return o;
}

Mesh3DDraw drawOf(MeshHandle mesh, const Object3DUniforms& o, CullMode3D cull = CullMode3D::Back) {
    Mesh3DDraw d;
    d.mesh = mesh;
    d.object = o;
    d.cull = cull;
    return d;
}

MeshHandle upload(GraphicsDevice& dev, const MeshData& mesh, const char* name) {
    MeshDesc desc;
    desc.vertices = mesh.vertices.data();
    desc.vertexCount = mesh.vertices.size();
    desc.indices = mesh.indices.data();
    desc.indexCount = mesh.indices.size();
    desc.debugName = name;
    return dev.createMesh(desc);
}

// Dünya noktasının hedefteki pikseli (x soldan, y üstten).
glm::ivec2 project(const glm::mat4& viewProj, const glm::vec3& p) {
    const glm::vec4 c = viewProj * glm::vec4(p, 1.f);
    const glm::vec2 ndc = glm::vec2(c) / c.w;
    return { static_cast<int>((ndc.x * 0.5f + 0.5f) * kW), static_cast<int>((0.5f - ndc.y * 0.5f) * kH) };
}

// ── Durumlar ─────────────────────────────────────────────────────────────────
void windingChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Ön yüz ve ayıklama (CCW)");
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    const Object3DUniforms red = object(glm::mat4(1.f), { 1.f, 0.f, 0.f, 1.f }, Material3DFlags::Unlit);
    const Image back = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, red, CullMode3D::Back));
        dev.end3D();
    });
    checkColor(back, kW / 2, kH / 2, 255, 0, 0, "kameraya bakan dörtgen arka yüz ayıklamasında görünür");
    checkColor(back, 2, 2, 0, 0, 0, "dörtgenin dışı temizleme rengi");
    const Image front = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, red, CullMode3D::Front));
        dev.end3D();
    });
    checkColor(front, kW / 2, kH / 2, 0, 0, 0, "ön yüz ayıklamasında aynı dörtgen görünmez");
    // Dörtgenin üst kenarı ekranın üstünde (çevrilmiş y değil).
    const Object3DUniforms upper = object(glm::translate(glm::mat4(1.f), { 0.f, 0.6f, 0.f }) *
                                          glm::scale(glm::mat4(1.f), { 0.5f, 0.5f, 1.f }),
                                          { 0.f, 1.f, 0.f, 1.f }, Material3DFlags::Unlit);
    const Image up = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, upper));
        dev.end3D();
    });
    const glm::ivec2 p = project(f.viewProj, { 0.f, 0.6f, 0.f });
    checkColor(up, p.x, p.y, 0, 255, 0, "+Y'deki dörtgen görüntünün üst yarısında");
    CHECK(p.y < kH / 2, "izdüşüm denetimi üst yarıyı gösteriyor");
    checkColor(up, kW / 2, kH - 4, 0, 0, 0, "alt kenar boş");
}

void primitiveChecks(Gpu& gpu) {
    TestHarness::section("Yerleşik şekillerin yüzleri dışa bakar");
    GraphicsDevice& dev = gpu.dev();
    for (int i = 0; i < kPrimitiveShapeCount; ++i) {
        const auto shape = static_cast<PrimitiveShape>(i);
        const MeshData data = Primitives::make(shape);
        CHECK(data.valid(), (std::string(Primitives::key(shape)) + ": indeksler geçerli").c_str());
        const MeshHandle mesh = upload(dev, data, Primitives::key(shape));
        CHECK(mesh != kInvalidMesh, (std::string(Primitives::key(shape)) + ": GPU'ya yüklendi").c_str());
        // Düzlem yukarı bakar: kamera üstte. Diğerleri: kamera +Z'de.
        const bool flat = shape == PrimitiveShape::Plane;
        const glm::vec3 eye = flat ? glm::vec3(0.f, 3.f, 0.f) : glm::vec3(0.f, 0.f, 3.f);
        Frame3DUniforms f = cameraFrame(eye, { 0.f, 0.f, 0.f });
        addLight(f, LightType3D::Directional, {}, -eye, { 1.f, 1.f, 1.f });   // kafa lambası
        const Object3DUniforms o = object(glm::mat4(1.f), { 0.8f, 0.8f, 0.8f, 1.f }, 0);
        const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
            d.begin3D(f, 0);
            d.drawMesh3D(drawOf(mesh, o));
            d.end3D();
        });
        // Halkanın ortası boştur: yan tarafını ölç.
        const glm::vec3 probe = shape == PrimitiveShape::Torus ? glm::vec3(0.375f, 0.f, 0.125f) : glm::vec3(0.f);
        const glm::ivec2 p = project(f.viewProj, flat ? probe : probe + glm::vec3(0.f, 0.f, 0.1f));
        const int luma = image.luma(p.x, p.y);
        const std::string label = std::string(Primitives::key(shape)) + ": kameraya bakan yüz aydınlık (" +
                                  std::to_string(luma) + ")";
        TestHarness::check(luma > 150, label.c_str(), __LINE__);
        dev.destroyMesh(mesh);
    }
}

void depthChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Derinlik testi");
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    const Object3DUniforms nearGreen = object(glm::mat4(1.f), { 0.f, 1.f, 0.f, 1.f }, Material3DFlags::Unlit);
    const Object3DUniforms farBlue = object(glm::translate(glm::mat4(1.f), { 0.f, 0.f, -1.f }) *
                                            glm::scale(glm::mat4(1.f), { 3.f, 3.f, 1.f }),
                                            { 0.f, 0.f, 1.f, 1.f }, Material3DFlags::Unlit);
    const Image tested = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, nearGreen));
        dev.drawMesh3D(drawOf(quad, farBlue));   // sonra çizilen ama arkada
        dev.end3D();
    });
    checkColor(tested, kW / 2, kH / 2, 0, 255, 0, "yakındaki yeşil arkadakinin önünde");
    const glm::ivec2 corner = project(f.viewProj, { -1.2f, 1.2f, -1.f });
    checkColor(tested, corner.x, corner.y, 0, 0, 255, "yalnız arkadakinin örttüğü köşe mavi");
    const Image untested = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, nearGreen));
        Mesh3DDraw d = drawOf(quad, farBlue);
        d.depthTest = false;
        dev.drawMesh3D(d);
        dev.end3D();
    });
    checkColor(untested, kW / 2, kH / 2, 0, 0, 255, "derinlik testi kapalıyken son çizilen üstte");
    // Pass bölünse de derinlik korunur: araya hedef değişimi girer.
    const Image split = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, nearGreen));
        dev.end3D();
        dev.bindRenderTarget(kDefaultRenderTarget);
        dev.bindRenderTarget(gpu.target());
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, farBlue));
        dev.end3D();
    });
    checkColor(split, kW / 2, kH / 2, 0, 255, 0, "hedef yeniden bağlansa da derinlik korunur");
}

void textureChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("UV yönü (glTF: (0,0) sol üst) ve doku");
    GraphicsDevice& dev = gpu.dev();
    // Satırlar üstten: kırmızı yeşil / mavi beyaz.
    const unsigned char pixels[16] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 };
    TextureDesc desc;
    desc.pixels = pixels;
    desc.width = desc.height = 2;
    desc.filter = TextureFilter::Nearest;
    desc.generateMipmaps = false;
    desc.debugName = "uv-checker";
    const TextureHandle texture = dev.createTexture(desc);
    CHECK(texture != kInvalidTexture, "doku oluşturuldu");
    // 2×2 dörtgen, 60° görüş açısıyla √3 uzaktan ekranı tam doldurur.
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, std::sqrt(3.f) }, { 0.f, 0.f, 0.f });
    Mesh3DDraw d = drawOf(quad, object(glm::scale(glm::mat4(1.f), { 2.f, 2.f, 1.f }), { 1.f, 1.f, 1.f, 1.f },
                                       Material3DFlags::Unlit | Material3DFlags::BaseTexture));
    d.textures[0] = texture;
    d.sampler = makeSamplerCode(SamplerFilter::Nearest, TextureWrap::Clamp);
    const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(d);
        g.end3D();
    });
    checkColor(image, kW / 4, kH / 4, 255, 0, 0, "sol üst kırmızı");
    checkColor(image, kW * 3 / 4, kH / 4, 0, 255, 0, "sağ üst yeşil");
    checkColor(image, kW / 4, kH * 3 / 4, 0, 0, 255, "sol alt mavi");
    checkColor(image, kW * 3 / 4, kH * 3 / 4, 255, 255, 255, "sağ alt beyaz");
    // UV ölçeği: 2× tekrar → sol üst çeyrekte dört kare.
    d.object.uvTransform = { 2.f, 2.f, 0.f, 0.f };
    d.sampler = makeSamplerCode(SamplerFilter::Nearest, TextureWrap::Repeat);
    const Image tiled = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(d);
        g.end3D();
    });
    checkColor(tiled, kW / 8, kH / 8, 255, 0, 0, "tekrarda ilk kare kırmızı");
    checkColor(tiled, kW * 3 / 8, kH / 8, 0, 255, 0, "tekrarda ikinci kare yeşil");
    checkColor(tiled, kW * 5 / 8, kH / 8, 255, 0, 0, "tekrar başa döner");
    // Köşe rengi bayrağı.
    MeshData colored = Primitives::quad();
    for (Vertex3D& v : colored.vertices) v.color = 0xff00ffffu;   // RGBA8: sarı (R=ff, G=ff, B=0)
    const MeshHandle coloredMesh = upload(dev, colored, "vertex-color");
    const Image vc = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(drawOf(coloredMesh, object(glm::scale(glm::mat4(1.f), { 2.f, 2.f, 1.f }), { 1.f, 1.f, 1.f, 1.f },
                                                Material3DFlags::Unlit | Material3DFlags::VertexColor)));
        g.end3D();
    });
    checkColor(vc, kW / 2, kH / 2, 255, 255, 0, "köşe rengi (RGBA8, R düşük bayt)");
    dev.destroyMesh(coloredMesh);
    dev.destroyTexture(texture);
}

void lightChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Işıklar");
    const glm::mat4 wall = glm::scale(glm::mat4(1.f), { 4.f, 4.f, 1.f });
    const Object3DUniforms white = object(wall, { 1.f, 1.f, 1.f, 1.f }, 0);
    // Noktasal: menzil 1.2, duvarın 0.3 önünde. Merkez aydınlık, uzak köşe karanlık.
    Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    addLight(f, LightType3D::Point, { 0.f, 0.f, 0.3f }, { 0.f, 0.f, -1.f }, { 1.f, 1.f, 1.f }, 1.2f);
    const Image point = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, white));
        dev.end3D();
    });
    CHECK(point.luma(kW / 2, kH / 2) > 200, "noktasal ışığın önü aydınlık");
    CHECK(point.luma(4, 4) < 3, "menzil dışı karanlık");
    CHECK(point.luma(kW / 2, kH / 2) > point.luma(kW / 2 + 14, kH / 2), "uzaklaştıkça sönümlenir");
    // Spot: aşağı (−Z) değil, duvara dik; dış koni dar → kenar karanlık.
    Frame3DUniforms s = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    addLight(s, LightType3D::Spot, { 0.f, 0.f, 2.f }, { 0.f, 0.f, -1.f }, { 3.f, 3.f, 3.f }, 10.f);
    s.lights[0].spot = { std::cos(glm::radians(8.f)), std::cos(glm::radians(12.f)), 0.f, 0.f };
    const Image spot = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(s, 0);
        dev.drawMesh3D(drawOf(quad, white));
        dev.end3D();
    });
    CHECK(spot.luma(kW / 2, kH / 2) > 150, "spot konisinin içi aydınlık");
    CHECK(spot.luma(kW / 2 + 30, kH / 2) < 3, "spot konisinin dışı karanlık");
    // Ortam ışığı: gökyüzü yukarı bakan yüzeye, yer aşağı bakana.
    Frame3DUniforms a = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    a.ambientSky = { 0.5f, 0.5f, 0.5f, 1.f };
    a.ambientGround = { 0.f, 0.f, 0.f, 0.f };
    const Image ambient = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(a, 0);
        dev.drawMesh3D(drawOf(quad, white));
        dev.end3D();
    });
    const int mid = ambient.luma(kW / 2, kH / 2);
    CHECK(mid > 60 && mid < 230, ("yana bakan yüzey ortam ışığının yarısını alır (" + std::to_string(mid) + ")").c_str());
    // Pozlama ve ACES: doğrusal ~1 parlaklık ton eşlemesiz 255'e yakın, ACES ile
    // ~230; pozlama 0.5 yarıya indirir.
    Frame3DUniforms head = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    addLight(head, LightType3D::Directional, {}, { 0.f, 0.f, -1.f }, { 1.f, 1.f, 1.f });
    auto shade = [&](const Frame3DUniforms& frame) {
        const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
            dev.begin3D(frame, 0);
            dev.drawMesh3D(drawOf(quad, white));
            dev.end3D();
        });
        return image.luma(kW / 2, kH / 2);
    };
    const int linear = shade(head);
    Frame3DUniforms toned = head;
    toned.ambientGround.w = 1.f;
    const int aces = shade(toned);
    Frame3DUniforms dim = head;
    dim.ambientSky.w = 0.5f;
    const int exposed = shade(dim);
    std::printf("    ton ölçümü: doğrusal %d, ACES %d, pozlama 0.5 %d\n", linear, aces, exposed);
    CHECK(linear > 245, "doğrusal ~1 parlaklık beyaza yakın");
    CHECK(aces > 210 && aces < 245, "ACES ton eşleme parlaklığı sıkıştırır");
    CHECK(exposed > 170 && exposed < 200, "pozlama 0.5 parlaklığı yarıya indirir (sRGB)");
    // Sis: uzak duvar sis rengine yaklaşır.
    Frame3DUniforms fog = a;
    fog.fogColor = { 1.f, 0.f, 1.f, 1.f };
    fog.fogParams.x = 0.f;
    fog.fogParams.y = 3.f;
    const Image fogged = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(fog, 0);
        dev.drawMesh3D(drawOf(quad, white));
        dev.end3D();
    });
    checkColor(fogged, kW / 2, kH / 2, 255, 0, 255, "doğrusal sis bitiş mesafesinde tam", 10);
}

// Kümelenmiş ışık bloğu (Pass3DDesc::lights): std140 düzeni, kova aralığının
// sözcük/bit maskeleri ve karo satırının yönü (satır 0 = NDC y -1) her arka
// uçta aynı okunmalı. 101 ışığın 40.'sı (sözcük 1) kırmızı, 100.'sü (sözcük 3)
// yeşil, ötekiler siyah; ikisi de duvarın ortasına yetişir, karo maskesi
// kırmızıyı sol, yeşili sağ yarıyla sınırlar.
void clusterBlockChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Kümelenmiş ışık bloğu");
    const glm::mat4 wall = glm::scale(glm::mat4(1.f), { 4.f, 4.f, 1.f });
    const Object3DUniforms white = object(wall, { 1.f, 1.f, 1.f, 1.f }, 0);
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    auto block = std::make_unique<Lights3DUniforms>();
    auto point = [](const glm::vec3& p, const glm::vec3& c) {
        Light3DGPU l;
        l.position = glm::vec4(p, 1.f);
        l.direction = glm::vec4(0.f, 0.f, -1.f, 1.5f);
        l.color = glm::vec4(c, 0.f);
        return l;
    };
    constexpr int kRed = 40, kGreen = 100, kCount = 101;
    for (int i = 0; i < kCount; ++i) block->lights[i] = point({ 0.f, 0.f, 0.3f }, glm::vec3(0.f));
    block->lights[kRed] = point({ -1.f, 0.f, 0.3f }, { 1.f, 0.f, 0.f });
    block->lights[kGreen] = point({ 1.f, 0.f, 0.3f }, { 0.f, 1.f, 0.f });
    // Her derinlik kova 6'ya düşer (bins[1].z); kova aralığı [first, last].
    auto fill = [&](std::uint32_t first, std::uint32_t last, bool redBottomOnly) {
        block->info = glm::vec4(static_cast<float>(kCount), 0.f, 0.f, 6.5f);
        for (glm::uvec4& b : block->bins) b = glm::uvec4(0xFFFFu);
        block->bins[1][2] = first | (last << 16);
        for (int y = 0; y < RHI::kLightTilesY3D; ++y)
            for (int x = 0; x < RHI::kLightTilesX3D; ++x) {
                glm::uvec4 mask(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0x1Fu);   // ışık 0..100
                const bool left = x < RHI::kLightTilesX3D / 2;
                if (!left || (redBottomOnly && y >= RHI::kLightTilesY3D / 2)) mask[kRed >> 5] &= ~(1u << (kRed & 31));
                if (left) mask[kGreen >> 5] &= ~(1u << (kGreen & 31));
                block->tiles[y * RHI::kLightTilesX3D + x] = mask;
            }
    };
    auto shoot = [&](bool withBlock) {
        Pass3DDesc pass;
        pass.lights = withBlock ? block.get() : nullptr;
        return gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
            dev.begin3DPass(f, pass);
            dev.drawMesh3D(drawOf(quad, white));
            dev.end3D();
        });
    };
    const glm::ivec2 red = project(f.viewProj, { -1.f, 0.f, 0.f });
    const glm::ivec2 green = project(f.viewProj, { 1.f, 0.f, 0.f });
    const glm::ivec2 leftMid = project(f.viewProj, { -0.3f, 0.f, 0.f });   // ikisinin de menzilinde
    const glm::ivec2 rightMid = project(f.viewProj, { 0.3f, 0.f, 0.f });
    const glm::ivec2 redLow = project(f.viewProj, { -1.f, -0.5f, 0.f });
    const glm::ivec2 redHigh = project(f.viewProj, { -1.f, 0.5f, 0.f });
    auto px = [](const Image& image, glm::ivec2 p) { return image.at(p.x, p.y); };

    fill(0, kCount - 1, false);
    const Image both = shoot(true);
    std::printf("    kırmızı %d, yeşil %d; orta sol (r %d, g %d), orta sağ (r %d, g %d)\n", px(both, red).r,
                px(both, green).g, px(both, leftMid).r, px(both, leftMid).g, px(both, rightMid).r, px(both, rightMid).g);
    CHECK(px(both, red).r > 150 && px(both, red).g == 0, "40. ışık (2. sözcük) sol karolarda yanar");
    CHECK(px(both, green).g > 150 && px(both, green).r == 0, "100. ışık (4. sözcük) sağ karolarda yanar");
    CHECK(px(both, leftMid).r > 20 && px(both, leftMid).g == 0, "karo maskesi: menzildeki yeşil sol yarıda yok");
    CHECK(px(both, rightMid).g > 20 && px(both, rightMid).r == 0, "karo maskesi: menzildeki kırmızı sağ yarıda yok");
    fill(kRed + 1, kCount - 1, false);
    const Image fromNext = shoot(true);
    CHECK(px(fromNext, red).r == 0 && px(fromNext, green).g > 150, "kova aralığı 41..100: 40. ışık dışarıda");
    fill(0, kGreen - 1, false);
    const Image toPrevious = shoot(true);
    CHECK(px(toPrevious, green).g == 0 && px(toPrevious, red).r > 150, "kova aralığı 0..99: 100. ışık dışarıda");
    fill(0, kCount - 1, true);
    const Image bottom = shoot(true);
    CHECK(px(bottom, redLow).r > 20 && px(bottom, redHigh).r == 0, "karo satırı 0 görüntünün altında");
    fill(0, kCount - 1, false);
    block->info.w = 5.5f;   // kova 5: boş
    const Image otherBin = shoot(true);
    CHECK(px(otherBin, red).r == 0 && px(otherBin, green).g == 0, "pikselin kovası boşsa kümelenmiş ışık yok");
    fill(0, kCount - 1, false);
    block->info.x = 0.f;
    const Image none = shoot(true);
    CHECK(px(none, red).r == 0 && px(none, green).g == 0, "ışık sayısı 0: kümelenmiş ışık yok");
    const Image absent = shoot(false);
    CHECK(px(absent, red).r == 0 && px(absent, green).g == 0, "blok verilmezse kümelenmiş ışık yok");
}

// Çizim blokları halkası (OpenGL, 4 MB): bir geçişte halkanın katı kadar blok
// yazılır, halka geçişin ortasında başa sarar (glBufferData yeni depolama
// verir). Geçiş boyunca bağlı kare bloğu yeni depolamaya da yazılmalı; yoksa
// geçişin kalanı yazılmamış ya da önceki karenin bloğunu okur. Her kare kendi
// ortam rengini taşır; son çizim daha koyu, daha küçük bir dörtgendir.
void uniformRingChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Çizim blokları: geçişin ortasında halka sarması");
    const Object3DUniforms wall = object(glm::scale(glm::mat4(1.f), { 4.f, 4.f, 1.f }), { 1.f, 1.f, 1.f, 1.f }, 0);
    const Object3DUniforms last = object(glm::translate(glm::mat4(1.f), { 0.f, 0.f, 0.05f }), { 0.5f, 0.5f, 0.5f, 1.f }, 0);
    const glm::vec3 ambient[3] = { { 0.8f, 0.05f, 0.05f }, { 0.05f, 0.8f, 0.05f }, { 0.05f, 0.05f, 0.8f } };
    constexpr int kDraws = 18000;   // çizim başına en az 256 B: geçiş başına en az bir sarma
    bool allRight = true;
    for (int k = 0; k < 3; ++k) {
        Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
        f.ambientSky = glm::vec4(ambient[k], 1.f);
        f.ambientGround = glm::vec4(ambient[k], 0.f);
        const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
            dev.begin3D(f, 0);
            for (int i = 0; i < kDraws; ++i) dev.drawMesh3D(drawOf(quad, wall));
            dev.drawMesh3D(drawOf(quad, last));
            dev.end3D();
        });
        const Rgba center = image.at(kW / 2, kH / 2), corner = image.at(6, 6);
        auto channel = [k](const Rgba& p) { return k == 0 ? p.r : k == 1 ? p.g : p.b; };
        auto others = [k](const Rgba& p) { return k == 0 ? std::max(p.g, p.b) : k == 1 ? std::max(p.r, p.b) : std::max(p.r, p.g); };
        std::printf("    kare %d: duvar (%d,%d,%d), son dörtgen (%d,%d,%d)\n", k, corner.r, corner.g, corner.b, center.r,
                    center.g, center.b);
        allRight = allRight && channel(corner) > 200 && others(corner) < 100 && channel(center) > 140 &&
                   channel(center) < 200 && others(center) < 80;
    }
    CHECK(allRight, "halka geçişin ortasında sarınca kare bloğu geçerli (her karenin rengi, son çizim yerinde)");
}

void shadowChecks(Gpu& gpu, MeshHandle cube, MeshHandle plane) {
    TestHarness::section("Yönlü ışığın gölgesi");
    GraphicsDevice& dev = gpu.dev();
    constexpr int kShadow = 1024;
    const RenderTargetHandle shadow = dev.createShadowTarget(kShadow);
    CHECK(shadow != kDefaultRenderTarget, "gölge hedefi oluşturuldu");
    CHECK(dev.createShadowTarget(64) == kDefaultRenderTarget, "çok küçük gölge haritası reddedilir");
    const glm::vec3 lightDir = glm::normalize(glm::vec3(1.f, -2.f, 0.f));
    const glm::mat4 lightView = glm::lookAt(-lightDir * 15.f, glm::vec3(0.f), { 0.f, 1.f, 0.f });
    const glm::mat4 lightProj = glm::ortho(-6.f, 6.f, -6.f, 6.f, 0.1f, 40.f);
    Frame3DUniforms lightFrame;
    lightFrame.viewProj = lightProj * lightView;
    lightFrame.view = lightView;

    const glm::mat4 cubeModel = glm::translate(glm::mat4(1.f), { 0.f, 1.f, 0.f });
    const glm::mat4 planeModel = glm::scale(glm::mat4(1.f), { 10.f, 1.f, 10.f });
    const std::uint32_t receive = Material3DFlags::ReceiveShadow;
    Frame3DUniforms f = cameraFrame({ 0.f, 12.f, 0.f }, { 0.f, 0.f, 0.f });
    addLight(f, LightType3D::Directional, {}, lightDir, { 1.f, 1.f, 1.f }, 0.f, true);
    f.shadowMatrix = lightFrame.viewProj;
    f.shadowParams = { 1.f, 0.0015f, 1.f / kShadow, 0.02f };

    auto scene = [&](bool withShadow) {
        return gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
            if (withShadow) {
                g.bindRenderTarget(shadow);
                g.clear(0.f, 0.f, 0.f, 0.f);
                g.begin3D(lightFrame, 0);
                g.drawMesh3D(drawOf(cube, object(cubeModel, glm::vec4(1.f), 0)));
                g.drawMesh3D(drawOf(plane, object(planeModel, glm::vec4(1.f), 0)));
                g.end3D();
                g.bindRenderTarget(gpu.target());
                g.clear(0.f, 0.f, 0.f, 1.f);
            }
            g.begin3D(f, withShadow ? shadow : 0);
            g.drawMesh3D(drawOf(plane, object(planeModel, { 0.8f, 0.8f, 0.8f, 1.f }, receive)));
            g.drawMesh3D(drawOf(cube, object(cubeModel, { 0.8f, 0.2f, 0.2f, 1.f }, receive)));
            g.end3D();
        });
    };
    const Image lit = scene(false);
    const Image shaded = scene(true);
    const glm::ivec2 inShadow = project(f.viewProj, { 1.f, 0.f, 0.f });
    const glm::ivec2 open = project(f.viewProj, { -2.f, 0.f, 0.f });
    const glm::ivec2 far = project(f.viewProj, { 3.f, 0.f, 2.f });
    const int litShadowSpot = lit.luma(inShadow.x, inShadow.y);
    const int dark = shaded.luma(inShadow.x, inShadow.y);
    const int bright = shaded.luma(open.x, open.y);
    std::printf("    gölge ölçümü: gölgesiz %d, gölgede %d, açıkta %d, uzak %d\n", litShadowSpot, dark, bright,
                shaded.luma(far.x, far.y));
    CHECK(litShadowSpot > 120, "gölge haritası verilmezse zemin aydınlık");
    CHECK(dark * 2 < bright, "küpün gölgesi zemini karartır");
    CHECK(std::abs(bright - lit.luma(open.x, open.y)) <= 3, "gölge dışı zemin aynı parlaklıkta (gölge akne yok)");
    CHECK(std::abs(shaded.luma(far.x, far.y) - lit.luma(far.x, far.y)) <= 3, "uzak zemin gölgesiz");
    // Gölge haritası yalnız gölge hedefinde derinlik olarak kullanılabilir.
    dev.destroyRenderTarget(shadow);
}

void skyChecks(Gpu& gpu) {
    TestHarness::section("Gökyüzü");
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 0.f }, { 0.f, 0.f, -1.f });
    Sky3DUniforms sky;
    sky.invViewProj = glm::inverse(f.viewProj);
    sky.top = { 0.1f, 0.2f, 0.9f, 1.f };
    sky.horizon = { 0.9f, 0.9f, 0.9f, 1.f };
    sky.ground = { 0.4f, 0.3f, 0.1f, 1.f };
    sky.sunDir = glm::vec4(glm::normalize(glm::vec3(0.3f, 0.2f, -1.f)), std::cos(glm::radians(4.f)));
    sky.sunColor = { 1.f, 1.f, 0.f, 1.f };
    const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawSky3D(sky);
        dev.end3D();
    });
    const Rgba top = image.at(kW / 4, 1), bottom = image.at(kW / 4, kH - 2), mid = image.at(kW / 4, kH / 2);
    CHECK(top.b > top.r + 40, ("üst gök mavi " + describe(top)).c_str());
    CHECK(bottom.r > bottom.b + 30, ("alt yer kahverengi " + describe(bottom)).c_str());
    CHECK(mid.r > 200 && mid.g > 200, ("ufuk açık renk " + describe(mid)).c_str());
    const glm::ivec2 sun = project(f.viewProj, glm::vec3(sky.sunDir) * 10.f);
    checkColor(image, sun.x, sun.y, 255, 255, 0, "güneş diski güneş yönünde", 12);
}

void lineChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Çizgiler");
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    const LineVertex3D line[4] = { { { -1.f, 0.25f, 0.f }, 0xff00ffffu }, { { 1.f, 0.25f, 0.f }, 0xff00ffffu },
                                   { { -1.f, -0.25f, -2.f }, 0xffffff00u }, { { 1.f, -0.25f, -2.f }, 0xffffff00u } };
    const Object3DUniforms red = object(glm::scale(glm::mat4(1.f), { 3.f, 3.f, 1.f }), { 1.f, 0.f, 0.f, 1.f },
                                        Material3DFlags::Unlit);
    const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& dev) {
        dev.begin3D(f, 0);
        dev.drawMesh3D(drawOf(quad, red));
        dev.drawLines3D(line, 2, false);       // sarı, derinlik testi yok
        dev.drawLines3D(line + 2, 2, true);    // camgöbeği, dörtgenin arkasında → gizli
        dev.end3D();
    });
    const glm::ivec2 a = project(f.viewProj, { 0.f, 0.25f, 0.f });
    const glm::ivec2 b = project(f.viewProj, { 0.f, -0.25f, -2.f });
    bool yellow = false, cyan = false;
    for (int dy = -1; dy <= 1; ++dy) {
        yellow = yellow || near(image.at(a.x, a.y + dy), 255, 255, 0, 10);
        cyan = cyan || near(image.at(b.x, b.y + dy), 0, 255, 255, 10);
    }
    CHECK(yellow, "derinlik testi kapalı çizgi görünür");
    CHECK(!cyan, "derinlik testli çizgi dörtgenin arkasında gizli");
}

void blendChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Saydamlık ve kesme");
    GraphicsDevice& dev = gpu.dev();
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    const Object3DUniforms red = object(glm::scale(glm::mat4(1.f), { 3.f, 3.f, 1.f }), { 1.f, 0.f, 0.f, 1.f },
                                        Material3DFlags::Unlit);
    Mesh3DDraw glass = drawOf(quad, object(glm::translate(glm::mat4(1.f), { 0.f, 0.f, 0.5f }), { 1.f, 1.f, 1.f, 0.5f },
                                           Material3DFlags::Unlit | Material3DFlags::Blend));
    glass.blend = Blend3D::Alpha;
    glass.depthWrite = false;
    Mesh3DDraw glow = glass;
    glow.blend = Blend3D::Additive;
    glow.object.baseColor = { 0.f, 0.5f, 0.f, 1.f };
    glow.object.material.w = static_cast<float>(Material3DFlags::Unlit);
    glow.object.model = glm::translate(glm::mat4(1.f), { 0.f, 0.f, 0.5f }) * glm::scale(glm::mat4(1.f), { 0.4f, 0.4f, 1.f });
    const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(drawOf(quad, red));
        g.drawMesh3D(glass);
        g.drawMesh3D(glow);
        g.end3D();
    });
    const glm::ivec2 side = project(f.viewProj, { 0.35f, 0.f, 0.5f });
    checkColor(image, side.x, side.y, 255, 128, 128, "yarı saydam beyaz kırmızının üstünde", 10);
    checkColor(image, kW / 2, kH / 2, 255, 255, 128, "toplamalı yeşil üstüne eklenir", 10);
    // Kesme: alfa eşiğin altındaysa piksel atılır (arkadaki görünür).
    const unsigned char holes[16] = { 255, 255, 255, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0 };
    TextureDesc desc;
    desc.pixels = holes;
    desc.width = desc.height = 2;
    desc.filter = TextureFilter::Nearest;
    desc.generateMipmaps = false;
    const TextureHandle texture = dev.createTexture(desc);
    Mesh3DDraw cut = drawOf(quad, object(glm::translate(glm::mat4(1.f), { 0.f, 0.f, 0.5f }) *
                                         glm::scale(glm::mat4(1.f), { 1.5f, 1.5f, 1.f }),
                                         { 0.f, 0.f, 1.f, 1.f },
                                         Material3DFlags::Unlit | Material3DFlags::BaseTexture | Material3DFlags::Cutout));
    cut.textures[0] = texture;
    cut.sampler = makeSamplerCode(SamplerFilter::Nearest, TextureWrap::Clamp);
    const Image cutout = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(drawOf(quad, red));
        g.drawMesh3D(cut);
        g.end3D();
    });
    const glm::ivec2 tl = project(f.viewProj, { -0.375f, 0.375f, 0.5f });
    const glm::ivec2 tr = project(f.viewProj, { 0.375f, 0.375f, 0.5f });
    checkColor(cutout, tl.x, tl.y, 255, 0, 0, "alfa 0 kesilir (arkadaki kırmızı)");
    checkColor(cutout, tr.x, tr.y, 0, 0, 255, "alfa 1 kalır (mavi)");
    dev.destroyTexture(texture);
}

// İşlemcide bükülmüş köşeler: kareye akıtılır, mesh'in indeksleriyle çizilir.
void streamChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Köşe akışı (bükülmüş mesh)");
    GraphicsDevice& dev = gpu.dev();
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    const MeshData q = Primitives::quad();
    std::vector<Vertex3D> moved = q.vertices;
    for (Vertex3D& v : moved) v.position.x += 1.f;   // akıştaki dörtgen 1 m sağda
    CHECK(dev.streamVertices3D(moved.data(), moved.size()) == 0, "kare dışında akış açılmaz");
    const Object3DUniforms green = object(glm::mat4(1.f), { 0.f, 1.f, 0.f, 1.f }, Material3DFlags::Unlit);
    const glm::ivec2 right = project(f.viewProj, { 1.f, 0.f, 0.f });
    const glm::ivec2 left = project(f.viewProj, { -1.f, 0.f, 0.f });

    std::uint32_t id = 0;
    const Image one = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        id = d.streamVertices3D(moved.data(), moved.size());
        d.begin3D(f, 0);
        Mesh3DDraw draw = drawOf(quad, green);
        draw.vertexStream = id;
        d.drawMesh3D(draw);
        d.end3D();
    });
    CHECK(id != 0, "kare içinde akış kimliği verilir");
    checkColor(one, right.x, right.y, 0, 255, 0, "akışın köşeleriyle çizilir (1 m sağda)");
    checkColor(one, kW / 2, kH / 2, 0, 0, 0, "mesh'in kendi köşeleri kullanılmaz");

    const Image twice = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        const std::uint32_t a = d.streamVertices3D(moved.data(), moved.size());
        const std::uint32_t b = d.streamVertices3D(q.vertices.data(), q.vertices.size());
        d.begin3D(f, 0);
        Mesh3DDraw draw = drawOf(quad, green);
        draw.vertexStream = a;
        d.drawMesh3D(draw);
        draw.object = object(glm::translate(glm::mat4(1.f), { -2.f, 0.f, 0.f }), { 0.f, 1.f, 0.f, 1.f },
                             Material3DFlags::Unlit);
        d.drawMesh3D(draw);   // aynı akış ikinci kez (gölge + ana geçiş gibi)
        draw.vertexStream = b;
        draw.object = object(glm::translate(glm::mat4(1.f), { 0.f, 1.f, 0.f }), { 1.f, 0.f, 0.f, 1.f },
                             Material3DFlags::Unlit);
        d.drawMesh3D(draw);   // ikinci akış: kaymamış köşeler, 1 m yukarıda
        d.end3D();
    });
    checkColor(twice, right.x, right.y, 0, 255, 0, "aynı akış iki kez çizilir (sağ)");
    checkColor(twice, left.x, left.y, 0, 255, 0, "aynı akış iki kez çizilir (sol)");
    const glm::ivec2 up = project(f.viewProj, { 0.f, 1.f, 0.f });
    checkColor(twice, up.x, up.y, 255, 0, 0, "bir karede iki ayrı akış");
    checkColor(twice, kW / 2, kH / 2, 0, 0, 0, "akışlar birbirine karışmaz");

    // Büyük akış (~8,6 MB): kare tamponunun olağan parçasından büyük.
    std::vector<Vertex3D> large(120000, q.vertices[0]);
    std::copy(moved.begin(), moved.end(), large.begin());
    const Image big = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        Mesh3DDraw draw = drawOf(quad, green);
        draw.vertexStream = d.streamVertices3D(large.data(), large.size());
        d.begin3D(f, 0);
        d.drawMesh3D(draw);
        d.end3D();
    });
    checkColor(big, right.x, right.y, 0, 255, 0, "büyük akış da çizilir");

    // Önceki karenin kimliği bu karede geçersiz: çizim atlanır, çökmez.
    const Image stale = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        d.begin3D(f, 0);
        Mesh3DDraw draw = drawOf(quad, green);
        draw.vertexStream = id;
        d.drawMesh3D(draw);
        d.drawMesh3D(drawOf(quad, object(glm::mat4(1.f), { 1.f, 0.f, 0.f, 1.f }, Material3DFlags::Unlit)));
        d.end3D();
    });
    checkColor(stale, right.x, right.y, 0, 0, 0, "eski karenin akışı çizilmez");
    checkColor(stale, kW / 2, kH / 2, 255, 0, 0, "aynı karede akışsız çizim sürer");
}

// GPU giydirme: eklem matrisleri karede yüklenir, köşeler shader'da bükülür.
int maxDifference(const Image& a, const Image& b);

// Kopyalı çizim (cihaz düzeyi): 100 kopya (kMaxInstances3D'yi aşar, iki parçaya
// bölünür) tek tek çizimle birebir aynı; desteklenmeyen girişler çizilmez.
void instanceChecks(Gpu& gpu, MeshHandle cube) {
    TestHarness::section("Kopyalı çizim (cihaz)");
    Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 14.f }, { 0.f, 0.f, 0.f });
    f.ambientSky = { 0.05f, 0.05f, 0.08f, 1.f };
    f.ambientGround = { 0.02f, 0.02f, 0.02f, 0.f };
    addLight(f, LightType3D::Directional, glm::vec3(0.f), { -0.4f, -0.6f, -1.f }, { 1.f, 0.9f, 0.8f });
    constexpr int kCount = 100;
    static_assert(kCount > static_cast<int>(RHI::kMaxInstances3D), "parçalara bölünme denenmeli");
    std::vector<Object3DUniforms> objects;
    std::vector<glm::vec3> centers;
    for (int i = 0; i < kCount; ++i) {
        const glm::vec3 c((static_cast<float>(i % 10) - 4.5f) * 1.5f, (static_cast<float>(i / 10) - 4.5f) * 1.5f, 0.f);
        glm::mat4 m = glm::translate(glm::mat4(1.f), c);
        m = glm::rotate(m, glm::radians(static_cast<float>(i * 23 % 90)), glm::normalize(glm::vec3(1.f, 2.f, 0.5f)));
        m = glm::scale(m, glm::vec3(0.9f, 0.6f + 0.004f * static_cast<float>(i), 0.8f));   // eşit olmayan ölçek
        const glm::vec4 color(static_cast<float>(i % 7) / 6.f, static_cast<float>(i % 5) / 4.f,
                              static_cast<float>(i % 3) / 2.f, 1.f);
        Object3DUniforms o = object(m, color, i % 4 == 0 ? Material3DFlags::Unlit : 0u);
        o.material.x = static_cast<float>(i % 2);          // metalik
        o.material.y = 0.2f + 0.008f * static_cast<float>(i);   // pürüzlülük
        o.emissive = glm::vec4(i % 9 == 0 ? glm::vec3(0.3f, 0.f, 0.f) : glm::vec3(0.f), 1.f);
        objects.push_back(o);
        centers.push_back(c);
    }
    const Image batched = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        d.begin3D(f, 0);
        d.drawMesh3DInstanced(drawOf(cube, objects[0]), objects.data(), kCount);
        d.end3D();
    });
    const Image single = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        d.begin3D(f, 0);
        for (const Object3DUniforms& o : objects) d.drawMesh3D(drawOf(cube, o));
        d.end3D();
    });
    const int diff = maxDifference(batched, single);
    std::printf("    100 kopya: tek tek çizimden en büyük fark %d\n", diff);
    CHECK(diff == 0, "100 kopya tek çağrıda: tek tek çizimle birebir aynı");
    // Son kopya ikinci parçadadır: bölünme kopyaları kaybetmez.
    const glm::ivec2 last = project(f.viewProj, centers[kCount - 1]);
    const glm::ivec2 first = project(f.viewProj, centers[4]);   // kopya 4 (aydınlatılmış)
    CHECK(batched.luma(last.x, last.y) > 10 && batched.luma(first.x, first.y) > 10,
          "ilk ve ikinci parçanın kopyaları çizildi");

    const Image rejected = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        d.begin3D(f, 0);
        Mesh3DDraw skinned = drawOf(cube, objects[0]);
        skinned.skin = 1;   // giydirmeli kopyalı çizim desteklenmez
        d.drawMesh3DInstanced(skinned, objects.data(), kCount);
        d.drawMesh3DInstanced(drawOf(cube, objects[0]), nullptr, kCount);
        d.drawMesh3DInstanced(drawOf(cube, objects[0]), objects.data(), 0);
        d.end3D();
    });
    int lit = 0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) lit += rejected.luma(x, y) > 0;
    CHECK(lit == 0, "giydirmeli, bloksuz ya da sıfır kopyalı çağrı çizmez");
}

void skinChecks(Gpu& gpu) {
    TestHarness::section("GPU giydirme (eklem blokları)");
    GraphicsDevice& dev = gpu.dev();
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    MeshData q = Primitives::quad();
    for (Vertex3D& v : q.vertices) {   // hepsi 1 numaralı ekleme tam ağırlıkla bağlı
        v.joints = 1u;
        v.weights = { 1.f, 0.f, 0.f, 0.f };
    }
    MeshData loose = Primitives::quad();   // ağırlıksız: düğümün matrisiyle gider
    const MeshHandle bound = upload(dev, q, "skin-quad");
    const MeshHandle unweighted = upload(dev, loose, "skin-loose");
    CHECK(bound && unweighted, "giydirilecek mesh'ler yüklendi");
    const glm::mat4 joints[2] = { glm::mat4(1.f), glm::translate(glm::mat4(1.f), { 1.f, 0.f, 0.f }) };
    const glm::mat4 node = glm::translate(glm::mat4(1.f), { 0.f, 1.f, 0.f });
    CHECK(dev.uploadSkin3D(joints, 2, node) == 0, "kare dışında eklem bloğu açılmaz");
    const Object3DUniforms green = object(glm::mat4(1.f), { 0.f, 1.f, 0.f, 1.f }, Material3DFlags::Unlit);
    const glm::ivec2 right = project(f.viewProj, { 1.f, 0.f, 0.f });
    const glm::ivec2 up = project(f.viewProj, { 0.f, 1.f, 0.f });
    const glm::ivec2 left = project(f.viewProj, { -1.f, 0.f, 0.f });

    std::uint32_t first = 0;
    const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        std::vector<glm::mat4> tooMany(RHI::kMaxJoints3D + 1, glm::mat4(1.f));
        CHECK(d.uploadSkin3D(tooMany.data(), tooMany.size(), node) == 0, "128'den çok eklem reddedilir");
        first = d.uploadSkin3D(joints, 2, node);
        // Çok sayıda blok (Vulkan'da birkaç tampon parçası): sonuncusu da doğru okunur.
        std::uint32_t last = 0;
        const glm::mat4 leftJoints[2] = { glm::mat4(1.f), glm::translate(glm::mat4(1.f), { -1.f, 0.f, 0.f }) };
        for (int i = 0; i < 160; ++i) last = d.uploadSkin3D(leftJoints, 2, node);
        d.begin3D(f, 0);
        Mesh3DDraw draw = drawOf(bound, green);
        draw.skin = first;
        d.drawMesh3D(draw);
        draw.skin = last;
        d.drawMesh3D(draw);
        Mesh3DDraw loose3 = drawOf(unweighted, object(glm::mat4(1.f), { 1.f, 0.f, 0.f, 1.f }, Material3DFlags::Unlit));
        loose3.skin = first;
        d.drawMesh3D(loose3);
        d.end3D();
    });
    CHECK(first != 0, "kare içinde eklem bloğu kimliği verilir");
    checkColor(image, right.x, right.y, 0, 255, 0, "köşeler eklemle 1 m sağa bükülür");
    checkColor(image, left.x, left.y, 0, 255, 0, "160. blok da doğru eklemlerle (1 m sol)");
    checkColor(image, up.x, up.y, 255, 0, 0, "ağırlıksız köşeler düğüm matrisiyle (1 m yukarı)");
    checkColor(image, kW / 2, kH / 2, 0, 0, 0, "mesh'in bükülmemiş yeri boş");

    const Image stale = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& d) {
        d.begin3D(f, 0);
        Mesh3DDraw draw = drawOf(bound, green);
        draw.skin = first;   // önceki karenin bloğu
        d.drawMesh3D(draw);
        d.end3D();
    });
    checkColor(stale, right.x, right.y, 0, 0, 0, "eski karenin eklem bloğu kullanılmaz");
    dev.destroyMesh(bound);
    dev.destroyMesh(unweighted);
}

void targetChecks(Gpu& gpu, MeshHandle quad) {
    TestHarness::section("Hedefler ve ömür");
    GraphicsDevice& dev = gpu.dev();
    // HDR hedef: aynı pipeline başka bir renk biçimiyle de kurulur.
    const RenderTargetHandle hdr = dev.createDepthRenderTarget(kW, kH, RenderTargetFormat::RGBA16F);
    CHECK(hdr != kDefaultRenderTarget, "RGBA16F + derinlik hedefi");
    const Frame3DUniforms f = cameraFrame({ 0.f, 0.f, 3.f }, { 0.f, 0.f, 0.f });
    gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(drawOf(quad, object(glm::mat4(1.f), glm::vec4(1.f), Material3DFlags::Unlit)));
        g.end3D();
    }, hdr);
    // Derinliksiz hedefte begin3D çizim yapmaz (hata günlüğe yazılır ama çökme yok).
    // Ömür: kare içinde silinen mesh GPU işini bozmaz.
    const MeshData data = Primitives::cube();
    const MeshHandle temporary = upload(dev, data, "temporary");
    const Image image = gpu.frame({ 0.f, 0.f, 0.f, 1.f }, [&](GraphicsDevice& g) {
        g.begin3D(f, 0);
        g.drawMesh3D(drawOf(temporary, object(glm::mat4(1.f), { 0.f, 1.f, 1.f, 1.f }, Material3DFlags::Unlit)));
        g.end3D();
        g.destroyMesh(temporary);
    });
    checkColor(image, kW / 2, kH / 2, 0, 255, 255, "kare içinde silinen mesh çizilmiş olarak kalır");
    MeshDesc bad;
    const Vertex3D v{};
    const std::uint32_t outOfRange[3] = { 0, 1, 5 };
    bad.vertices = &v;
    bad.vertexCount = 1;
    bad.indices = outOfRange;
    bad.indexCount = 3;
    s_loggedError.store(false);
    CHECK(dev.createMesh(bad) == kInvalidMesh, "aralık dışı indeksli mesh reddedilir");
    s_loggedError.store(false);   // beklenen hata
    dev.destroyRenderTarget(hdr);
}

void writeContactSheet(const std::vector<Image>& shots, const std::string& path) {
    if (shots.empty()) return;
    const int columns = 8;
    const int rows = static_cast<int>((shots.size() + columns - 1) / columns);
    const int w = columns * kW, h = rows * kH;
    std::vector<unsigned char> sheet(static_cast<size_t>(w) * h * 4, 0);
    for (size_t i = 0; i < shots.size(); ++i) {
        const int cx = static_cast<int>(i % columns) * kW;
        const int cy = (rows - 1 - static_cast<int>(i / columns)) * kH;   // satır 0 = alt
        for (int y = 0; y < kH; ++y)
            std::copy_n(&shots[i].pixels[static_cast<size_t>(y) * kW * 4], kW * 4,
                        &sheet[(static_cast<size_t>(cy + y) * w + cx) * 4]);
    }
    if (ScreenCapture::writePNG(path, sheet, w, h)) std::printf("Görüntü: %s\n", path.c_str());
}



// ══════════════════════════════════════════════════════════════════════════════
//  Sahne düzeyi: bileşenler → SceneRenderer → Renderer3D
// ══════════════════════════════════════════════════════════════════════════════
struct SceneShot {
    Window& window;
    Framebuffer& target;
    std::vector<Image>& shots;
    Image operator()(Scene& scene, const glm::vec4& clear = { 0.f, 0.f, 0.f, 1.f }) {
        Image image;
        if (!window.beginFrame(false)) {
            CHECK(false, "kare başlatılamadı");
            return image;
        }
        target.bind();
        Renderer2D::clear(clear.r, clear.g, clear.b, clear.a);
        SceneRenderer::Options options;
        options.shaderTime = 0.f;
        CHECK(SceneRenderer::render(scene, kW, kH, options), "sahne çizildi");
        target.unbind();
        window.endFrame();
        if (!window.getDevice()->readRenderTarget(target.getHandle(), image.pixels, image.w, image.h))
            CHECK(false, "sahne hedefi okunamadı");
        if (image.valid()) shots.push_back(image);
        return image;
    }
};

// Renderer3D'yi doğrudan, verilen seçeneklerle çizer (2D katmanları yok).
Image renderDirect(Window& window, Framebuffer& target, Scene& scene, const Renderer3D::Options& options,
                   std::vector<Image>& shots) {
    Image image;
    if (!window.beginFrame(false)) {
        CHECK(false, "kare başlatılamadı");
        return image;
    }
    target.bind();
    Renderer2D::clear(0.f, 0.f, 0.f, 1.f);
    CHECK(Renderer3D::render(scene, options), "3D dünya çizildi");
    target.unbind();
    window.endFrame();
    if (!window.getDevice()->readRenderTarget(target.getHandle(), image.pixels, image.w, image.h))
        CHECK(false, "hedef okunamadı");
    if (image.valid()) shots.push_back(image);
    return image;
}

int maxDifference(const Image& a, const Image& b) {
    if (!a.valid() || !b.valid()) return 255;
    int worst = 0;
    for (size_t i = 0; i < a.pixels.size(); ++i)
        worst = std::max(worst, std::abs(static_cast<int>(a.pixels[i]) - static_cast<int>(b.pixels[i])));
    return worst;
}

// Eşdikdörtgen deneme panoraması (satır 0 = alt). color(u, v) piksel rengini verir.
template <class Color>
std::string writePanorama(const std::filesystem::path& dir, const char* name, Color&& color) {
    constexpr int w = 64, h = 32;
    std::vector<unsigned char> rgba(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const glm::vec3 c = color((x + 0.5f) / w, (y + 0.5f) / h);
            unsigned char* p = &rgba[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = static_cast<unsigned char>(c.r * 255.f + 0.5f);
            p[1] = static_cast<unsigned char>(c.g * 255.f + 0.5f);
            p[2] = static_cast<unsigned char>(c.b * 255.f + 0.5f);
            p[3] = 255;
        }
    const std::string path = (dir / name).generic_string();
    CHECK(ScreenCapture::writePNG(path, rgba, w, h), "deneme panoraması yazıldı");
    return path;
}

Entity addLocalLight(Scene& scene, LightType3D type, const glm::vec3& position, const glm::vec3& rotation,
                     float intensity, bool shadows, float range = 12.f) {
    Entity e = scene.createEntity(type == LightType3D::Point ? "Nokta" : "Spot");
    auto& l = e.addComponent<Light3DComponent>();
    l.type = type;
    l.intensity = intensity;
    l.range = range;
    l.spotAngle = 50.f;
    l.castShadows = shadows;
    auto& t = e.getComponent<TransformComponent>();
    t.position = position;
    t.rotation = rotation;
    return e;
}

// Düz arka planlı, ton eşlemesiz, ortam ışıksız deney sahnesi.
// Kenar yumuşatma kapalı (pikseller kesin ölçülür); ortam gölgesi açık kalır
// (ortam ışığı yokken etkisizdir, yolu yine de her sahnede çalışır).
void plainEnvironment(Scene& scene) {
    Environment3DSettings& env = scene.settings().environment3D;
    env.background = Background3D::Color;
    env.toneMap = ToneMap3D::Linear;
    env.antialias = Antialias3D::None;
    env.ambientSky = env.ambientGround = glm::vec3(0.f);
    scene.settings().environment.background = { 0.f, 0.f, 0.f, 1.f };
}

Entity addCamera(Scene& scene, const glm::vec3& position, const glm::vec3& rotation = glm::vec3(0.f)) {
    Entity cam = scene.createEntity("Camera3D");
    cam.addComponent<Camera3DComponent>();
    auto& t = cam.getComponent<TransformComponent>();
    t.position = position;
    t.rotation = rotation;
    return cam;
}

Entity addMesh(Scene& scene, PrimitiveShape shape, const glm::vec4& color, const glm::vec3& position) {
    Entity e = scene.createEntity("Mesh");
    auto& mr = e.addComponent<MeshRendererComponent>();
    mr.primitive = shape;
    mr.color = color;
    e.getComponent<TransformComponent>().position = position;
    return e;
}

Entity addSun(Scene& scene, const glm::vec3& rotation, float intensity = 1.f, bool shadows = false) {
    Entity e = scene.createEntity("Sun");
    auto& l = e.addComponent<Light3DComponent>();
    l.intensity = intensity;
    l.castShadows = shadows;
    e.getComponent<TransformComponent>().rotation = rotation;
    return e;
}

// Sahnenin 3D kamerasıyla bir dünya noktasının ekrandaki yeri (x, y üstten).
glm::ivec2 projectScene(Scene& scene, const glm::vec3& p) {
    Renderer3D::View view;
    if (!Renderer3D::cameraView(scene, static_cast<float>(kW) / kH, view)) return { -1, -1 };
    const glm::vec4 c = view.viewProj() * glm::vec4(p, 1.f);
    const glm::vec2 ndc = glm::vec2(c) / c.w;
    return { static_cast<int>((ndc.x * 0.5f + 0.5f) * kW), static_cast<int>((0.5f - ndc.y * 0.5f) * kH) };
}

void shadowCacheChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Gölge önbelleği: aynı görüntü, bağımsız geçersiz kılma");
    Framebuffer target;
    CHECK(target.create(kW, kH), "gölge önbelleği hedefi");
    SceneShot shot{ window, target, shots };
    Scene scene("gölge önbelleği");
    plainEnvironment(scene);
    auto& env = scene.settings().environment3D;
    env.shadowSize = 512;
    env.localShadowSize = 1024;
    env.shadowDistance = 20.f;
    Entity cam = addCamera(scene, { 0.f, 6.f, 3.f }, { -62.f, 0.f, 0.f });
    Entity ground = addMesh(scene, PrimitiveShape::Plane, glm::vec4(1.f), glm::vec3(0.f));
    ground.getComponent<TransformComponent>().scale = glm::vec3(10.f);
    Entity box = addMesh(scene, PrimitiveShape::Cube, glm::vec4(1.f), { 0.f, 1.5f, 0.f });
    Entity sun = addSun(scene, { -55.f, 0.f, 0.f }, 0.6f, true);
    Entity bulb = addLocalLight(scene, LightType3D::Point, { -2.f, 4.f, 0.f }, {}, 0.8f, true);
    Renderer3D::setShadowCache(true);
    const Image initial = shot(scene);
    const auto first = Renderer3D::lastStats();
    CHECK(first.shadowDraws > 0 && first.cachedShadowDraws == 0, "ilk karede iki atlas çizildi");
    const Image cached = shot(scene);
    const auto second = Renderer3D::lastStats();
    CHECK(second.frameNumber == window.getDevice()->frameNumber() && second.frameNumber > first.frameNumber,
          "3D ölçümleri son çizilen karenin numarasını taşıyor");
    CHECK(second.sunShadowCached && second.localShadowsCached && second.shadowDraws == 0 &&
          second.cachedShadowDraws == first.shadowDraws && second.drawCalls < first.drawCalls,
          "sabit karede gölge çağrılarının tümü elendi");
    CHECK(maxDifference(initial, cached) == 0, "önbellek varken ve yokken piksel eşitliği");

    auto check = [&](bool sunHit, bool localHit, const char* label) {
        const Image actual = shot(scene);
        const auto stats = Renderer3D::lastStats();
        CHECK(stats.sunShadowCached == sunHit && stats.localShadowsCached == localHit, label);
        Renderer3D::setShadowCache(false);
        const Image reference = shot(scene);
        CHECK(maxDifference(actual, reference) == 0 && Renderer3D::lastStats().cachedShadowDraws == 0,
              "değişen sahne önbelleksiz referansla aynı");
        Renderer3D::setShadowCache(true);
        shot(scene);
    };
    box.getComponent<MeshRendererComponent>().color.r = 0.3f;
    check(true, true, "renk derinliği değiştirmez");
    sun.getComponent<TransformComponent>().rotation.x += 9.f;
    check(false, true, "güneş yönü yalnız güneş atlasını yeniler");
    bulb.getComponent<TransformComponent>().position.z += 0.7f;
    check(true, false, "nokta ışık yalnız yerel atlası yeniler");
    cam.getComponent<TransformComponent>().position.x = 0.01f;
    const Image drift = shot(scene);
    CHECK(Renderer3D::lastStats().sunShadowCached && Renderer3D::lastStats().localShadowsCached && drift.valid(),
          "dilimlerin sınırları içinde kamera hareketi gölge atlasını korur");
    cam.getComponent<TransformComponent>().position.x = 0.5f;
    check(false, true, "dilim dışına çıkan kamera CSM'yi yeniler");
    box.getComponent<TransformComponent>().position.x = 1.5f;
    check(false, false, "nesne hareketi iki atlası da yeniler");
    box.getComponent<MeshRendererComponent>().primitive = PrimitiveShape::Sphere;
    check(false, false, "mesh değişimi aynı dönüşümle bile atlasları yeniler");
    box.getComponent<MeshRendererComponent>().castShadows = false;
    check(false, false, "gölge düşürenin çıkarılması atlasları yeniler");
    env.shadowSize = 256;
    check(false, true, "güneş atlası yeniden boyutlandırıldı");
    env.localShadowSize = 512;
    check(true, false, "yerel atlas yeniden boyutlandırıldı");
    env.shadowCascades = 2;
    check(false, true, "kademe sayısı değişimi");
    target.destroy();
}

void sceneChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: bileşenlerden 3D çizim");
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    SceneShot shot{ window, target, shots };

    {   // Kameraya bakan kırmızı küp, önden yönlü ışık.
        Scene scene("küp");
        plainEnvironment(scene);
        addCamera(scene, { 0.f, 0.f, 3.f });
        addMesh(scene, PrimitiveShape::Cube, { 1.f, 0.f, 0.f, 1.f }, glm::vec3(0.f));
        addSun(scene, { 0.f, 0.f, 0.f });   // -Z yönünde: küpün kameraya bakan yüzü aydınlık
        const Image image = shot(scene);
        const Rgba c = image.at(kW / 2, kH / 2);
        // Işık kamerayla aynı yönde: ortada parlama (specular) da vardır.
        CHECK(c.r > 200 && c.r > c.g + 120 && c.g == c.b, ("küpün ön yüzü kırmızı ve aydınlık " + describe(c)).c_str());
        checkColor(image, 2, 2, 0, 0, 0, "küpün dışı arka plan rengi");
        CHECK(Renderer3D::lastStats().draws == 1 && Renderer3D::lastStats().lights == 1, "bir çizim, bir ışık");
    }
    {   // Gökyüzü arka planı ve 2D katmanın 3D'nin üstünde olması.
        Scene scene("gök");
        addCamera(scene, { 0.f, 0.f, 3.f });
        addMesh(scene, PrimitiveShape::Cube, { 1.f, 0.f, 0.f, 1.f }, glm::vec3(0.f));
        Entity sprite = scene.createEntity("Sprite");
        auto& sp = sprite.addComponent<SpriteComponent>();
        sp.size = { 10.f, 10.f };
        sp.color = { 0.f, 1.f, 0.f, 1.f };
        Image image = shot(scene);
        const Rgba top = image.at(kW / 2, 2);
        CHECK(top.b > top.r && top.b > 120, ("gökyüzünün üstü mavi " + describe(top)).c_str());
        checkColor(image, kW / 2, kH / 2, 0, 255, 0, "2D sprite 3D dünyanın üstünde (varsayılan kamera)");
        // Katman 16: 3D dünya bütün 2D'nin üstünde, arka planı saydam.
        scene.settings().environment3D.layer = 16;
        sp.size = { 1000.f, 1000.f };
        image = shot(scene);
        const Rgba center = image.at(kW / 2, kH / 2);
        CHECK(center.r > 100 && center.g < 60, ("katman 16: küp 2D'nin önünde " + describe(center)).c_str());
        checkColor(image, 2, 2, 0, 255, 0, "katman 16: 3D'nin boş yeri saydam, 2D görünür");
    }
    {   // 3D sprite: Sprite bileşeni 3D dünyada, 2D katmanında değil.
        Scene scene("sprite3d");
        plainEnvironment(scene);
        addCamera(scene, { 0.f, 0.f, 3.f });
        Entity e = scene.createEntity("Billboard");
        auto& sp = e.addComponent<SpriteComponent>();
        sp.size = { 100.f, 100.f };   // 0.01 m/px → 1 m
        sp.color = { 1.f, 1.f, 0.f, 1.f };
        e.addComponent<Sprite3DComponent>().billboard = Billboard3D::Full;
        e.getComponent<TransformComponent>().rotation = { 0.f, 70.f, 0.f };   // billboard dönüşü yok sayar
        const Image image = shot(scene);
        checkColor(image, kW / 2, kH / 2, 255, 255, 0, "3D sprite kameraya dönük (billboard)");
        // 1 m, 3 m uzakta, 60° görüş: genişlik ≈ 96 × 1 / (2·3·tan30°) ≈ 28 px.
        checkColor(image, kW / 2 + 20, kH / 2, 0, 0, 0, "3D sprite 2D boyutunda (100 px) çizilmedi");
        checkColor(image, kW / 2 + 11, kH / 2, 255, 255, 0, "3D sprite dünya boyutunda");
    }
    {   // Ebeveyn dönüşümü: Y'de 90° dönmüş ebeveynin +X'teki çocuğu dünyada -Z'de.
        Scene scene("ağaç");
        plainEnvironment(scene);
        scene.settings().environment3D.ambientSky = scene.settings().environment3D.ambientGround = glm::vec3(1.f);
        addCamera(scene, { 0.f, 4.f, 0.f }, { -90.f, 0.f, 0.f });   // tepeden aşağı bakar
        Entity parent = scene.createEntity("Parent");
        parent.getComponent<TransformComponent>().rotation = { 0.f, 90.f, 0.f };
        Entity child = scene.createChild(parent.getHandle(), "Child");
        auto& mr = child.addComponent<MeshRendererComponent>();
        mr.unlit = true;
        mr.color = { 0.f, 0.f, 1.f, 1.f };
        child.getComponent<TransformComponent>().position = { 1.f, 0.f, 0.f };
        child.getComponent<TransformComponent>().scale = glm::vec3(0.5f);
        const glm::mat4 world = Renderer3D::worldMatrix(scene.getRegistry(), child.getHandle());
        const glm::vec3 p(world[3]);
        CHECK(std::abs(p.x) < 1e-4f && std::abs(p.z + 1.f) < 1e-4f, "çocuğun dünya konumu (0, 0, -1)");
        const Image image = shot(scene);
        const glm::ivec2 at = projectScene(scene, p);
        checkColor(image, at.x, at.y, 0, 0, 255, "çocuk ebeveyninin dönüşüyle çizildi");
        checkColor(image, kW / 2 + (kW / 2 - at.x), kH / 2 + (kH / 2 - at.y), 0, 0, 0, "karşı tarafta değil");
    }
    {   // Model dosyaları: glTF (gömülü buffer) ve OBJ + MTL.
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_model_test";
        fs::create_directories(dir);
        // 2×2 dörtgen, XY düzleminde, +Z'ye bakar; malzeme yeşil (doğrusal 1).
        const float verts[] = { -1.f, -1.f, 0.f, 1.f, -1.f, 0.f, 1.f, 1.f, 0.f, -1.f, 1.f, 0.f };
        const std::uint16_t idx[] = { 0, 1, 2, 2, 3, 0 };
        std::string bin(reinterpret_cast<const char*>(verts), sizeof(verts));
        bin.append(reinterpret_cast<const char*>(idx), sizeof(idx));
        static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string enc;
        for (size_t i = 0; i < bin.size(); i += 3) {
            const unsigned v = (static_cast<unsigned char>(bin[i]) << 16) |
                               (i + 1 < bin.size() ? static_cast<unsigned char>(bin[i + 1]) << 8 : 0) |
                               (i + 2 < bin.size() ? static_cast<unsigned char>(bin[i + 2]) : 0);
            enc += b64[(v >> 18) & 63];
            enc += b64[(v >> 12) & 63];
            enc += i + 1 < bin.size() ? b64[(v >> 6) & 63] : '=';
            enc += i + 2 < bin.size() ? b64[v & 63] : '=';
        }
        const std::string gltf = std::string(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
            "nodes":[{"mesh":0,"translation":[0,0,0]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],
            "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1]},"extensions":{"KHR_materials_unlit":{}}}],
            "buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(,"uri":"data:application/octet-stream;base64,)" + enc + R"("}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":12}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-1,-1,0],"max":[1,1,0]},
                         {"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}]})";
        const std::string gltfPath = (dir / "quad.gltf").generic_string();
        std::ofstream(gltfPath, std::ios::binary) << gltf;
        std::ofstream(dir / "tri.mtl") << "newmtl Mavi\nKd 0 0 1\n";
        std::ofstream(dir / "tri.obj") << "mtllib tri.mtl\no Tri\nv -1 -1 0\nv 1 -1 0\nv 0 1 0\nusemtl Mavi\nf 1 2 3\n";
        Scene scene("model");
        plainEnvironment(scene);
        addCamera(scene, { 0.f, 0.f, 3.f });
        Entity model = scene.createEntity("Model");
        auto& mr = model.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = gltfPath;
        Image image = shot(scene);
        checkColor(image, kW / 2, kH / 2, 0, 255, 0, "glTF modeli (gömülü buffer, ışıksız malzeme)");
        mr.modelPath = (dir / "tri.obj").generic_string();
        mr.unlit = true;
        addSun(scene, { 0.f, 0.f, 0.f });
        image = shot(scene);
        const Rgba c = image.at(kW / 2, kH / 2);
        CHECK(c.b > 200 && c.b > c.r + 120 && c.r == c.g, ("OBJ modeli MTL malzemesiyle (mavi) " + describe(c)).c_str());
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    {   // İskeletli model: köşeler işlemcide bükülür, bir kez akıtılır (gölge ve ana geçiş).
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_render3d_skin";
        fs::create_directories(dir);
        const std::string path = (dir / "cubuk.gltf").generic_string();
        std::ofstream(path, std::ios::binary) << SkinnedBar::gltf(0.25f, /*unlitGreen=*/true);
        Scene scene("iskelet");
        plainEnvironment(scene);
        addCamera(scene, { 0.f, 1.f, 3.f });
        addSun(scene, { -60.f, 0.f, 0.f }, 1.f, true);
        Entity bar = scene.createEntity("Çubuk");
        auto& mr = bar.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        const glm::ivec2 tip = projectScene(scene, { 0.f, 1.8f, 0.f });
        const glm::ivec2 arm = projectScene(scene, { -0.7f, 1.f, 0.f });
        Image image = shot(scene);
        checkColor(image, tip.x, tip.y, 0, 255, 0, "animatörsüz: dinlenme pozu (dik çubuk)");
        checkColor(image, arm.x, arm.y, 0, 0, 0, "dinlenme pozunda yanda bir şey yok");
        CHECK(Renderer3D::lastStats().skinned == 0, "animatörsüz model bükülmez");
        auto& anim = bar.addComponent<Animator3DComponent>();
        anim.clip = "Bük";
        anim.playing = false;
        Animation3D::update(scene, 0.f);
        anim.time = 1.f;
        Animation3D::update(scene, 0.f);
        image = shot(scene);
        checkColor(image, arm.x, arm.y, 0, 255, 0, "bükülmüş: üst parça 90° sola döner");
        checkColor(image, tip.x, tip.y, 0, 0, 0, "bükülmüş: eski ucun yeri boş");
        CHECK(Renderer3D::lastStats().gpuSkinned == 1 && Renderer3D::lastStats().skinned == 0 &&
                  Renderer3D::lastStats().shadowDraws >= 1,
              "GPU'da bir kez giydirilir; gölge haritasına da çizilir");
        bar.getComponent<TransformComponent>().position.x = 1.f;
        const glm::ivec2 moved = projectScene(scene, { 0.3f, 1.f, 0.f });
        image = shot(scene);
        checkColor(image, moved.x, moved.y, 0, 255, 0, "nesnenin dönüşümü bükülmüş köşelere uygulanır");
        checkColor(image, arm.x, arm.y, 0, 0, 0, "taşınınca eski yer boş");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    {   // Gölge: küpün altındaki zemin, açıktaki zeminden karanlık.
        Scene scene("gölge");
        plainEnvironment(scene);
        scene.settings().environment3D.ambientSky = scene.settings().environment3D.ambientGround = glm::vec3(0.1f);
        addCamera(scene, { 0.f, 6.f, 0.01f }, { -89.9f, 0.f, 0.f });
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(8.f);
        addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, { 0.f, 1.5f, 0.f });
        addSun(scene, { -60.f, 0.f, 0.f }, 1.f, true);   // (0, -0.87, -0.5): gölge -Z'ye düşer
        const Image image = shot(scene);
        // Gölge zeminde z ∈ [-1.65, -0.08]; tepedeki kamera küpün kendisini |z| < 0.75'te görür.
        const glm::ivec2 under = projectScene(scene, { 0.f, 0.f, -1.3f });
        const glm::ivec2 open = projectScene(scene, { 0.f, 0.f, 1.5f });
        const int shadowed = image.luma(under.x, under.y), lit = image.luma(open.x, open.y);
        std::printf("    sahne gölgesi: gölgede %d, açıkta %d (çizim %d, gölge çizimi %d)\n", shadowed, lit,
                    Renderer3D::lastStats().draws, Renderer3D::lastStats().shadowDraws);
        CHECK(Renderer3D::lastStats().shadowDraws >= 2, "gölge haritasına zemin ve küp çizildi");
        CHECK(lit > 150 && shadowed * 2 < lit, "küpün gölgesi zemine düşer");
    }
    {   // İskeletli model: GPU giydirmesi işlemcideki bükmeyle aynı görüntüyü verir.
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_render3d_gpuskin";
        fs::create_directories(dir);
        const std::string path = (dir / "cubuk.gltf").generic_string();
        std::ofstream(path, std::ios::binary) << SkinnedBar::gltf(0.25f, /*unlitGreen=*/false);
        Scene scene("giydirme");
        plainEnvironment(scene);
        scene.settings().environment3D.ambientSky = scene.settings().environment3D.ambientGround = glm::vec3(0.15f);
        addCamera(scene, { 0.f, 1.f, 3.f });
        addSun(scene, { -40.f, 30.f, 0.f }, 1.f, true);
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(6.f);
        Entity bar = scene.createEntity("Çubuk");
        auto& mr = bar.addComponent<MeshRendererComponent>();
        mr.source = MeshSource::Model;
        mr.modelPath = path;
        bar.getComponent<TransformComponent>().rotation = { 0.f, 25.f, 0.f };
        auto& anim = bar.addComponent<Animator3DComponent>();
        anim.clip = "Bük";
        anim.playing = false;
        Animation3D::update(scene, 0.f);
        anim.time = 0.5f;   // 45°: ortadaki satır iki kemiğin karışımı
        Animation3D::update(scene, 0.f);
        Renderer3D::Options cpu;
        cpu.cpuSkinning = true;
        const Image onCpu = renderDirect(window, target, scene, cpu, shots);
        CHECK(Renderer3D::lastStats().skinned == 1 && Renderer3D::lastStats().gpuSkinned == 0, "işlemci yolu seçildi");
        const Image onGpu = renderDirect(window, target, scene, Renderer3D::Options{}, shots);
        CHECK(Renderer3D::lastStats().gpuSkinned == 1 && Renderer3D::lastStats().skinned == 0, "GPU yolu seçildi");
        const int diff = maxDifference(onCpu, onGpu);
        std::printf("    giydirme farkı (işlemci / GPU): en çok %d\n", diff);
        CHECK(diff <= 4, "GPU giydirmesi işlemcideki bükmeyle aynı (gölge dahil)");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    // Nokta ve spot ışık gölgeleri (atlas): küpün ardındaki zemin karanlık.
    auto localShadowScene = [&](LightType3D type, const glm::vec3& lightPos, const glm::vec3& rotation,
                                const glm::vec3& cubePos, const glm::vec3& shadowPoint, const glm::vec3& openPoint,
                                const char* label) {
        int luma[2] = {}, open[2] = {};
        for (int withShadow = 0; withShadow < 2; ++withShadow) {
            Scene scene("yerel gölge");
            plainEnvironment(scene);
            scene.settings().environment3D.ambientSky = scene.settings().environment3D.ambientGround = glm::vec3(0.05f);
            addCamera(scene, { 0.f, 6.f, 0.01f }, { -89.9f, 0.f, 0.f });
            Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
            ground.getComponent<TransformComponent>().scale = glm::vec3(8.f);
            addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, cubePos);
            addLocalLight(scene, type, lightPos, rotation, 6.f, withShadow != 0);
            const Image image = shot(scene);
            const glm::ivec2 a = projectScene(scene, shadowPoint), b = projectScene(scene, openPoint);
            luma[withShadow] = image.luma(a.x, a.y);
            open[withShadow] = image.luma(b.x, b.y);
            if (withShadow)
                CHECK(Renderer3D::lastStats().localShadows == 1, (std::string(label) + ": atlasa çizildi").c_str());
        }
        std::printf("    %s: gölgesiz %d, gölgede %d, açıkta %d / %d\n", label, luma[0], luma[1], open[0], open[1]);
        CHECK(luma[0] > 60, (std::string(label) + ": gölge kapalıyken zemin aydınlık").c_str());
        CHECK(luma[1] * 3 < luma[0], (std::string(label) + ": küpün gölgesi zemine düşer").c_str());
        CHECK(std::abs(open[1] - open[0]) <= 3, (std::string(label) + ": açıktaki zemin gölgesiz (akne yok)").c_str());
    };
    localShadowScene(LightType3D::Point, { -1.f, 3.f, 0.f }, {}, { 0.f, 0.5f, 0.f }, { 0.9f, 0.f, 0.f },
                     { -1.f, 0.f, 1.2f }, "nokta ışık (-Y yüzü)");
    localShadowScene(LightType3D::Point, { 0.f, 1.f, 0.f }, {}, { 1.5f, 0.5f, 0.f }, { 2.8f, 0.f, 0.f },
                     { -2.5f, 0.f, 0.f }, "nokta ışık (+X yüzü)");
    localShadowScene(LightType3D::Spot, { -1.f, 3.f, 0.f }, { -90.f, 0.f, 0.f }, { 0.f, 0.5f, 0.f },
                     { 0.9f, 0.f, 0.f }, { -1.f, 0.f, 1.2f }, "spot ışık");
    {   // Atlas 16 karo: üç gölgeli nokta ışıktan ikisi sığar (6 + 6), spot kalan karoya.
        Scene scene("atlas");
        plainEnvironment(scene);
        addCamera(scene, { 0.f, 6.f, 0.01f }, { -89.9f, 0.f, 0.f });
        addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        for (int i = 0; i < 3; ++i) addLocalLight(scene, LightType3D::Point, { i - 1.f, 2.f, 0.f }, {}, 1.f, true);
        addLocalLight(scene, LightType3D::Spot, { 0.f, 2.f, 1.f }, { -90.f, 0.f, 0.f }, 1.f, true);
        shot(scene);
        CHECK(Renderer3D::lastStats().localShadows == 3, "atlasa iki nokta ve bir spot ışık sığar");
        scene.settings().environment3D.localShadowSize = 0;
        shot(scene);
        CHECK(Renderer3D::lastStats().localShadows == 0, "atlas boyutu 0: nokta/spot gölgesi kapalı");
    }
    {   // Gök panoraması, dönüşü ve parlaklığı.
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_render3d_sky";
        fs::create_directories(dir);
        const std::string halves = writePanorama(dir, "yarim.png", [](float u, float) {
            return u < 0.5f ? glm::vec3(1.f, 0.f, 0.f) : glm::vec3(0.f, 0.f, 1.f);
        });
        Scene scene("panorama");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.background = Background3D::Sky;
        env.skyTexture = halves;
        addCamera(scene, glm::vec3(0.f));   // -Z'ye bakar: ekranın ortası u = 0.5
        addMesh(scene, PrimitiveShape::Cube, glm::vec4(1.f), { 0.f, 0.f, 5.f });   // arkada: 3D içerik var
        Image image = shot(scene);
        checkColor(image, kW / 4, kH / 2, 255, 0, 0, "panoramanın sol yarısı solda", 12);
        checkColor(image, kW * 3 / 4, kH / 2, 0, 0, 255, "panoramanın sağ yarısı sağda", 12);
        env.skyRotation = 90.f;
        image = shot(scene);
        checkColor(image, kW / 4, kH / 2, 0, 0, 255, "90° döndürülünce bütün görüş sağ yarıdan", 12);
        env.skyRotation = -90.f;
        env.skyBrightness = 0.5f;
        image = shot(scene);
        checkColor(image, kW * 3 / 4, kH / 2, 128, 0, 0, "-90° ve yarı parlaklık", 12);

        // Gökten ortam ışığı ve yansıma: üst yarı yeşil, alt yarı kırmızı (u'dan bağımsız).
        const std::string sky = writePanorama(dir, "gok.png", [](float, float v) {
            return v > 0.5f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f);
        });
        Scene lit("gökten ışık");
        plainEnvironment(lit);
        Environment3DSettings& e = lit.settings().environment3D;
        e.background = Background3D::Sky;   // gök ışığı görünen gökten gelir
        Entity cam = addCamera(lit, { 0.f, 4.f, 0.01f }, { -89.9f, 0.f, 0.f });
        Entity cube = addMesh(lit, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        auto& mr = cube.getComponent<MeshRendererComponent>();
        mr.roughness = 1.f;
        image = shot(lit);
        checkColor(image, kW / 2, kH / 2, 0, 0, 0, "gök ışığı kapalı: ortam ışıksız küp karanlık", 6);
        e.skyLighting = true;
        lit.settings().environment3D.background = Background3D::Color;
        image = shot(lit);
        checkColor(image, kW / 2, kH / 2, 0, 0, 0, "düz renk arka planda gök ışığı yok", 6);
        e.background = Background3D::Sky;
        e.skyTop = { 0.f, 0.f, 1.f };
        e.skyHorizon = e.skyGround = glm::vec3(0.f);
        image = shot(lit);
        Rgba c = image.at(kW / 2, kH / 2);
        CHECK(c.b > 150 && c.r < 30 && c.g < 30, ("panoramasız: üst yüz gök renginden (mavi) " + describe(c)).c_str());
        e.skyTexture = sky;
        image = shot(lit);
        c = image.at(kW / 2, kH / 2);
        CHECK(c.g > 200 && c.r < 40 && c.b < 30, ("panorama: üst yüz gökten yeşil ışık alır " + describe(c)).c_str());
        mr.metallic = 1.f;
        mr.roughness = 0.f;
        image = shot(lit);
        c = image.at(kW / 2, kH / 2);
        CHECK(c.g > 180 && c.r < 40, ("ayna küp yukarıdaki gökü (yeşil) yansıtır " + describe(c)).c_str());
        cam.getComponent<TransformComponent>().position = { 0.f, -4.f, 0.01f };
        cam.getComponent<TransformComponent>().rotation = { 89.9f, 0.f, 0.f };
        image = shot(lit);
        c = image.at(kW / 2, kH / 2);
        CHECK(c.r > 180 && c.g < 40, ("alttan bakınca aşağıdaki yer (kırmızı) yansır " + describe(c)).c_str());
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    {   // 3D parçacıklar: havuz elle kurulur (benzetim World3D testinde).
        Scene scene("parçacık");
        plainEnvironment(scene);
        addCamera(scene, glm::vec3(0.f));   // -Z'ye bakar
        Entity e = scene.createEntity("Yayıcı");
        auto& p = e.addComponent<ParticleEmitter3DComponent>();
        p.emitting = false;
        p.sizeStart = p.sizeEnd = 1.f;
        p.colorStart = p.colorEnd = { 1.f, 0.f, 0.f, 1.f };
        auto particle = [](const glm::vec3& pos, float life = 1.f) {
            ParticleEmitter3DComponent::Particle q;
            q.pos = pos;
            q.life = life;
            q.maxLife = 1.f;
            return q;
        };
        p.pool = { particle({ 0.f, 0.f, -3.f }) };
        Image image = shot(scene);
        checkColor(image, kW / 2, kH / 2, 255, 0, 0, "toplamalı parçacığın ortası kendi renginde", 10);
        checkColor(image, 2, 2, 0, 0, 0, "parçacığın dışı boş");
        const glm::ivec2 edge = projectScene(scene, { 0.49f, 0.f, -3.f });
        checkColor(image, edge.x, edge.y, 0, 0, 0, "yumuşak nokta kenarda söner", 6);
        CHECK(Renderer3D::lastStats().particles == 1, "bir parçacık çizildi");

        p.colorStart = p.colorEnd = { 0.3f, 0.3f, 0.3f, 1.f };
        const int one = shot(scene).at(kW / 2, kH / 2).r;
        p.pool.push_back(particle({ 0.f, 0.f, -3.5f }));
        const int two = shot(scene).at(kW / 2, kH / 2).r;
        CHECK(two > one + 20, ("toplamada üst üste binen parlar: " + std::to_string(one) + " → " + std::to_string(two)).c_str());

        // Saydam karışım arkadan öne sıralanır: havuz sırası önce yakın olsa da öndeki görünür.
        p.additive = false;
        p.colorStart = p.colorEnd = { 1.f, 0.f, 0.f, 1.f };
        p.pool = { particle({ 0.f, 0.f, -2.f }) };
        // İkinci renk için ikinci yayıcı yok: renk ömre göre değişir (son = mavi).
        p.colorEnd = { 0.f, 0.f, 1.f, 1.f };
        p.pool.push_back(particle({ 0.f, 0.f, -4.f }, 1e-4f));   // ömrünün sonunda: mavi
        image = shot(scene);
        Rgba c = image.at(kW / 2, kH / 2);
        CHECK(c.r > 200 && c.b < 40, ("saydam: öndeki (kırmızı) arkadakinin üstünde " + describe(c)).c_str());
        std::swap(p.pool[0], p.pool[1]);
        c = shot(scene).at(kW / 2, kH / 2);
        CHECK(c.r > 200 && c.b < 40, ("havuz sırası değişince de öndeki görünür " + describe(c)).c_str());

        // Opak nesnenin arkasındaki parçacık görünmez (derinlik sınaması), boyutu 0 olan çizilmez.
        Entity wall = addMesh(scene, PrimitiveShape::Cube, { 0.f, 1.f, 0.f, 1.f }, { 0.f, 0.f, -1.5f });
        wall.getComponent<MeshRendererComponent>().unlit = true;
        p.pool = { particle({ 0.f, 0.f, -3.f }) };
        checkColor(shot(scene), kW / 2, kH / 2, 0, 255, 0, "duvarın arkasındaki parçacık gizli", 10);
        scene.destroyEntity(wall);
        p.sizeStart = p.sizeEnd = 0.f;
        checkColor(shot(scene), kW / 2, kH / 2, 0, 0, 0, "boyutu 0 olan parçacık çizilmez", 4);
        CHECK(Renderer3D::lastStats().particles == 0, "boyutsuz parçacık sayılmaz");
        p.sizeStart = p.sizeEnd = 1.f;

        // Görüş dışındaki yayıcı elenir.
        p.pool = { particle({ 0.f, 0.f, 5.f }) };
        shot(scene);
        CHECK(Renderer3D::lastStats().particles == 0 && Renderer3D::lastStats().culled >= 1, "kamera arkasındaki yayıcı elenir");

        // Kullanıcı görseli: beyaz parçacık × yeşil doku = yeşil (ortadaki yumuşak nokta değil, kare).
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_render3d_particles";
        fs::create_directories(dir);
        p.texturePath = writePanorama(dir, "yesil.png", [](float, float) { return glm::vec3(0.f, 1.f, 0.f); });
        p.colorStart = p.colorEnd = glm::vec4(1.f);
        p.additive = true;
        p.pool = { particle({ 0.f, 0.f, -3.f }) };
        image = shot(scene);
        checkColor(image, kW / 2, kH / 2, 0, 255, 0, "parçacık kendi görselini çizer", 10);
        checkColor(image, edge.x, edge.y, 0, 255, 0, "kare görsel kenara kadar dolu", 10);

        // Işıktan etkilenen: ışık yokken karanlık, önde ışık varken aydınlık.
        p.texturePath.clear();
        p.lit = true;
        checkColor(shot(scene), kW / 2, kH / 2, 0, 0, 0, "ışıksız sahnede aydınlanan parçacık karanlık", 6);
        addLocalLight(scene, LightType3D::Point, { 0.f, 0.f, -1.f }, glm::vec3(0.f), 3.f, false);
        c = shot(scene).at(kW / 2, kH / 2);
        CHECK(c.r > 60 && c.r == c.g, ("önündeki ışıkla aydınlanır " + describe(c)).c_str());
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    target.destroy();
}


// ══════════════════════════════════════════════════════════════════════════════
//  Ortam gölgesi (GTAO), kenar yumuşatma (FXAA) ve kademeli güneş gölgesi
// ══════════════════════════════════════════════════════════════════════════════
int mixedPixels(const Image& image) {
    int mixed = 0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const int l = image.luma(x, y);
            if (l > 12 && l < 243) ++mixed;
        }
    return mixed;
}

void frontierChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: ortam gölgesi, kenar yumuşatma, kademeli gölge");
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    SceneShot shot{ window, target, shots };
    const bool screen = window.getDevice()->supportsScreenPasses3D();
    CHECK(screen, "arka uç 3D ekran geçişlerini destekliyor");

    {   // Ortam gölgesi: küpün dibindeki zemin yalnız ortam ışığıyla kararır; açık
        // zemin ve kapalıyken zemin değişmez.
        Scene scene("ortam gölgesi");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.ambientSky = env.ambientGround = glm::vec3(0.8f);   // her yönden aynı ortam ışığı
        addCamera(scene, { 0.f, 3.f, 4.f }, { -35.f, 0.f, 0.f });
        const glm::vec4 grey(0.5f, 0.5f, 0.5f, 1.f);
        Entity ground = addMesh(scene, PrimitiveShape::Plane, grey, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(8.f);
        addMesh(scene, PrimitiveShape::Cube, grey, { 0.f, 0.5f, 0.f });   // zeminde duran birim küp
        env.ambientOcclusion = false;
        const Image off = shot(scene);
        CHECK(!Renderer3D::lastStats().occlusion, "kapalıyken ortam gölgesi hesaplanmaz");
        env.ambientOcclusion = true;
        const Image on = shot(scene);
        CHECK(Renderer3D::lastStats().occlusion == screen && Renderer3D::lastStats().depthDraws == 2,
              "açıkken ön geçiş (zemin + küp) ve ortam gölgesi");
        const glm::ivec2 corner = projectScene(scene, { 0.f, 0.f, 0.56f });   // küpün ön yüzünün dibi
        const glm::ivec2 open = projectScene(scene, { 2.2f, 0.f, 2.f });
        const glm::ivec2 face = projectScene(scene, { 0.f, 0.75f, 0.5f });   // küpün ön yüzü (üst yarısı)
        const int cornerOff = off.luma(corner.x, corner.y), cornerOn = on.luma(corner.x, corner.y);
        const int openOff = off.luma(open.x, open.y), openOn = on.luma(open.x, open.y);
        std::printf("    ortam gölgesi: köşe %d → %d, açık zemin %d → %d, yüz %d → %d\n", cornerOff, cornerOn,
                    openOff, openOn, off.luma(face.x, face.y), on.luma(face.x, face.y));
        CHECK(cornerOff > 60 && std::abs(cornerOff - openOff) <= 2, "kapalıyken zemin her yerde aynı aydınlık");
        CHECK(cornerOn + 6 < cornerOff, "küpün dibindeki zemin ortam gölgesiyle kararır");
        CHECK(std::abs(openOn - openOff) <= 3, "açık zemin ortam gölgesinden etkilenmez");
        CHECK(on.luma(face.x, face.y) <= off.luma(face.x, face.y) + 2, "ortam gölgesi hiçbir yeri aydınlatmaz");
        checkColor(on, 2, 2, 0, 0, 0, "arka plan ortam gölgesinden etkilenmez");
        // Yalnız dolaylı ışığa uygulanır: ortam ışığı yokken köşe de açık zemin gibi.
        env.ambientSky = env.ambientGround = glm::vec3(0.f);
        addSun(scene, { -90.f, 0.f, 0.f }, 1.f, false);   // tepeden, gölgesiz
        const Image direct = shot(scene);
        CHECK(std::abs(direct.luma(corner.x, corner.y) - direct.luma(open.x, open.y)) <= 2,
              "doğrudan ışık ortam gölgesinden etkilenmez");
    }
    {   // Kenar yumuşatma: eğik kenarda ara tonlar; düz alanlar ve arka plan aynı.
        Scene scene("fxaa");
        plainEnvironment(scene);
        addCamera(scene, { 0.f, 0.f, 3.f });
        Entity cube = addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        cube.getComponent<MeshRendererComponent>().unlit = true;
        cube.getComponent<TransformComponent>().rotation = { 0.f, 0.f, 22.f };   // eğik kenarlar
        const Image off = shot(scene);
        CHECK(!Renderer3D::lastStats().antialiased, "kapalıyken düz kopya");
        scene.settings().environment3D.antialias = Antialias3D::FXAA;
        const Image on = shot(scene);
        CHECK(Renderer3D::lastStats().antialiased == screen, "açıkken FXAA ile aktarıldı");
        const int before = mixedPixels(off), after = mixedPixels(on);
        std::printf("    FXAA: ara tonlu piksel %d → %d\n", before, after);
        CHECK(before == 0, "yumuşatmasız kenar keskin (yalnız siyah ve beyaz)");
        CHECK(after >= 20, "FXAA eğik kenarda ara tonlar üretir");
        checkColor(on, kW / 2, kH / 2, 255, 255, 255, "düz alan FXAA'dan etkilenmez", 0);
        checkColor(on, 2, 2, 0, 0, 0, "arka plan FXAA'dan etkilenmez", 0);
        // Saydam arka plan: kenar ön-çarpılmış bindirilir, boş yer 2D'yi örtmez.
        scene.settings().environment3D.background = Background3D::Transparent;
        const Image over = shot(scene, { 0.f, 1.f, 0.f, 1.f });
        checkColor(over, 2, 2, 0, 255, 0, "saydam arka planda FXAA boş yeri örtmez", 0);
        checkColor(over, kW / 2, kH / 2, 255, 255, 255, "saydam arka planda küp çizilir", 0);
    }
    {   // Kademeli gölge: yakındaki ve uzaktaki kulelerin gölgeleri (farklı kademeler).
        Scene scene("kademeli gölge");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.ambientSky = env.ambientGround = glm::vec3(0.1f);
        env.ambientOcclusion = false;
        env.shadowDistance = 50.f;
        addCamera(scene, { 0.f, 6.f, 4.f }, { -20.f, 0.f, 0.f });
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(100.f);
        struct Tower { glm::vec3 position, scale; };
        // Uzaktaki kule derin (z'de 6 m): yere çok yatık bakılan gölge şeridi birkaç piksel olsun.
        const Tower towers[2] = { { { 0.f, 2.f, -4.f }, { 1.f, 4.f, 1.f } }, { { 0.f, 4.f, -34.f }, { 2.f, 8.f, 6.f } } };
        for (const Tower& t : towers) {
            Entity e = addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, t.position);
            e.getComponent<TransformComponent>().scale = t.scale;
        }
        Entity sun = addSun(scene, { -35.f, 90.f, 0.f }, 1.f, true);
        const glm::mat4 sunWorld = Renderer3D::worldMatrix(scene.getRegistry(), sun.getHandle());
        const glm::vec3 dir = glm::normalize(-glm::vec3(sunWorld[2]));
        const glm::vec3 flat = glm::normalize(glm::vec3(dir.x, 0.f, dir.z));
        const float tanElevation = -dir.y / std::max(glm::length(glm::vec2(dir.x, dir.z)), 1e-4f);
        CHECK(tanElevation > 0.3f && tanElevation < 2.f, "güneş yandan, eğik vuruyor");
        for (int cascades : { 4, 1 }) {
            env.shadowCascades = cascades;
            const Image image = shot(scene);
            CHECK(Renderer3D::lastStats().cascades == cascades, ("kademe sayısı " + std::to_string(cascades)).c_str());
            for (const Tower& t : towers) {
                // Gölge kulenin yanından H / tan(yükseklik) uzar; ortası örneklenir.
                const float reach = t.scale.x * 0.5f + 0.5f * t.scale.y / tanElevation;
                const glm::vec3 base(t.position.x, 0.f, t.position.z);
                const glm::ivec2 a = projectScene(scene, base + flat * reach), b = projectScene(scene, base - flat * reach);
                const int shadowed = image.luma(a.x, a.y), lit = image.luma(b.x, b.y);
                std::printf("    %d kademe, kule z %.0f: gölgede %d, açıkta %d (%d,%d / %d,%d)\n", cascades, t.position.z,
                            shadowed, lit, a.x, a.y, b.x, b.y);
                CHECK(a.x > 1 && a.x < kW - 2 && a.y > 1 && a.y < kH - 2 && b.x > 1 && b.x < kW - 2,
                      "örnek noktalar görüntüde");
                CHECK(lit > 100 && shadowed * 2 < lit, ("kulenin gölgesi düşer (z " + std::to_string(int(t.position.z)) +
                                                        ", " + std::to_string(cascades) + " kademe)").c_str());
            }
        }
    }
    {   // Uzak kademe tek haritadan kaba değil: uzaktaki duvarın gölge kenarının
        // yarı gölge genişliği 4 kademede de tek haritadaki kadar (küçük harita:
        // genişlik piksellerle ölçülebilir).
        Scene scene("uzak kademe");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.ambientOcclusion = false;
        env.shadowDistance = 45.f;
        env.shadowSize = 256;
        addCamera(scene, { 0.f, 6.f, 14.f }, { -20.f, 0.f, 0.f });
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(200.f);
        Entity wall = addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, { 0.f, 2.f, -10.f });
        wall.getComponent<TransformComponent>().scale = { 0.4f, 4.f, 8.f };
        addSun(scene, { -40.f, -90.f, 0.f }, 1.f, true);   // +X'e ve aşağı: gölge x ∈ [0.2, ~5]
        int widths[2] = { 0, 0 };
        for (int pass = 0; pass < 2; ++pass) {
            env.shadowCascades = pass == 0 ? 1 : 4;
            const Image image = shot(scene);
            // Gölgenin uzak kenarı boyunca (z = -10) dünya x'i taranır.
            int umbra = 255, lit = 0;
            std::vector<int> samples;
            for (float x = 0.5f; x <= 9.f; x += 0.05f) {
                const glm::ivec2 p = projectScene(scene, { x, 0.f, -10.f });
                samples.push_back(image.luma(p.x, p.y));
                umbra = std::min(umbra, samples.back());
                lit = std::max(lit, samples.back());
            }
            for (int v : samples)
                if (v > umbra + (lit - umbra) / 10 && v < lit - (lit - umbra) / 10) ++widths[pass];
            std::printf("    %d kademe: gölge %d, açık %d, yarı gölge %d örnek (5 cm)\n", env.shadowCascades, umbra,
                        lit, widths[pass]);
            CHECK(lit > 100 && umbra * 3 < lit, "uzaktaki duvarın gölgesi düşer");
        }
        CHECK(widths[0] > 0 && widths[1] <= widths[0] + 2, "uzak kademenin yarı gölgesi tek haritadakinden geniş değil");
    }
    {   // Yatık güneş: açık zeminde gölge lekesi (acne) yok; her çekirdek boyunda.
        Scene scene("yatık güneş");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.ambientOcclusion = false;
        env.shadowDistance = 45.f;
        addCamera(scene, { 0.f, 4.f, 10.f }, { -12.f, 0.f, 0.f });
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(200.f);
        addSun(scene, { -12.f, -60.f, 0.f }, 4.f, true);   // ufka 12°: zemine çok yatık
        for (int filter : { 3, 5, 7 }) {
            env.shadowFilter = filter;
            const Image image = shot(scene);
            int lo = 255, hi = 0;
            for (float z : { 8.f, 5.f, 2.f, -2.f, -8.f, -16.f, -26.f })
                for (float x : { -3.f, -1.f, 1.f, 3.f }) {
                    const glm::ivec2 p = projectScene(scene, { x * (1.f + std::max(0.f, -z) * 0.1f), 0.f, z });
                    if (p.x < 0 || p.x >= kW || p.y < 0 || p.y >= kH) continue;
                    const int v = image.luma(p.x, p.y);
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                }
            std::printf("    yatık güneş, %d texel çekirdek: zemin %d..%d\n", filter, lo, hi);
            CHECK(lo > 40 && hi - lo <= 4, ("yatık güneşte açık zemin lekesiz (" + std::to_string(filter) + " texel)").c_str());
        }
    }
    target.destroy();
}

}  // namespace

// Fiziksel gök: renkler, güneş diski ve ışığı, gökten ışık, sis ve yansıma.
// Kamera (0, 1, 0)'da; görüş 60°, 96 piksel: satır 47 ufkun 0.34° üstü, 46
// 1.03°, 45 1.72°; 48 ufkun 0.34° altı, 50 1.72° altı.
void physicalSkyChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: fiziksel gök");
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    SceneShot shot{ window, target, shots };
    auto physicalEnvironment = [](Scene& scene) {
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.background = Background3D::Sky;
        env.physicalSky = true;
        env.toneMap = ToneMap3D::ACES;
        env.ambientOcclusion = false;
        // Oyun görünümü 3D'yi yalnız çizilecek bir şey varken çizer: görüş dışında küçük küp.
        addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, { 0.f, -40.f, 40.f });
    };
    auto channels = [](const Rgba& a, const Rgba& b, int tolerance) {
        return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance;
    };

    {   // Öğlen: tepeye doğru koyu mavi, ufuk açık ve beyazımsı. Güneş arkada (60°).
        Scene scene("öğlen gökü");
        physicalEnvironment(scene);
        addCamera(scene, { 0.f, 1.f, 0.f }, { 30.f, 0.f, 0.f });   // satırlar ~0° .. 60°
        addSun(scene, { -60.f, 0.f, 0.f });
        const Image image = shot(scene);
        const Rgba top = image.at(kW / 2, 2), low = image.at(kW / 2, kH - 3);
        std::printf("    öğlen gökü: tepe %s, ufuk %s\n", describe(top).c_str(), describe(low).c_str());
        CHECK(top.b > top.r + 40 && top.b > top.g, "tepeye doğru gök mavi");
        CHECK(image.luma(kW / 2, kH - 3) > image.luma(kW / 2, 2) + 40 && low.b - low.r < top.b - top.r,
              "ufuk tepeden açık ve daha beyaz");
    }
    {   // Gün batımı: güneş önde, 2° yükseklikte. Disk turuncu, çevresi sıcak ve simetrik.
        Scene scene("gün batımı");
        physicalEnvironment(scene);
        addCamera(scene, { 0.f, 1.f, 0.f });
        Entity sun = addSun(scene, { -2.f, 180.f, 0.f });   // -Z yönünde (kameranın önünde)
        const std::uint64_t before = SkyPanorama::physicalGenerations();
        const Image image = shot(scene);
        const Rgba disk = image.at(47, 45), left = image.at(40, 44), right = image.at(55, 44), away = image.at(2, 44);
        std::printf("    gün batımı: disk %s, yanı %s / %s, uzak %s\n", describe(disk).c_str(), describe(left).c_str(),
                    describe(right).c_str(), describe(away).c_str());
        CHECK(SkyPanorama::physicalGenerations() == before + 1, "gök bir kez üretildi");
        CHECK(disk.r >= 240 && disk.r > disk.b + 120, "güneş diski alçakta turuncu");
        CHECK(left.r > left.b + 60, "güneşin çevresindeki gök sıcak (turuncu)");
        CHECK(channels(left, right, 2), "gök güneşin yönüne göre simetrik (panorama güneşe döner)");
        CHECK(image.luma(40, 44) > image.luma(2, 44), "güneşin çevresi uzak gökten parlak");
        // Güneş yalnız yatayda dönünce gök yeniden üretilmez (doku döner).
        sun.getComponent<TransformComponent>().rotation = { -2.f, 120.f, 0.f };
        shot(scene);
        CHECK(SkyPanorama::physicalGenerations() == before + 1, "güneş yatayda dönünce gök yeniden üretilmez");
        sun.getComponent<TransformComponent>().rotation = { -12.f, 120.f, 0.f };
        shot(scene);
        CHECK(SkyPanorama::physicalGenerations() == before + 2, "güneş yükselince gök yeniden üretilir");
    }
    {   // Güneş ışığı atmosferden geçer: alçak güneş turuncu, ufkun altındaki ışık vermez
        // (gölge geçişi de atlanır). Gökten ışık kapalı, ortam ışığı yok.
        Scene scene("güneşin rengi");
        physicalEnvironment(scene);
        scene.settings().environment3D.toneMap = ToneMap3D::Linear;
        addCamera(scene, { 0.f, 0.f, 3.f });
        addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        Entity sun = addSun(scene, { -5.f, 0.f, 0.f }, 1.f, true);   // arkadan (+Z), 5°
        scene.settings().environment3D.physicalSky = false;
        const Image neutral = shot(scene);
        scene.settings().environment3D.physicalSky = true;
        const Image low = shot(scene);
        const auto lowStats = Renderer3D::lastStats();
        sun.getComponent<TransformComponent>().rotation = { 10.f, 0.f, 0.f };   // ufkun 10° altı
        const Image night = shot(scene);
        const Rgba n = neutral.at(kW / 2, kH / 2), l = low.at(kW / 2, kH / 2), d = night.at(kW / 2, kH / 2);
        std::printf("    güneşin ışığı: kapalı %s, 5° %s, -10° %s\n", describe(n).c_str(), describe(l).c_str(),
                    describe(d).c_str());
        CHECK(n.r > 240 && std::abs(n.r - n.b) <= 2, "fiziksel gök kapalıyken ışık değişmez");
        CHECK(l.r > l.b + 60 && l.r < n.r, "alçak güneşin ışığı turuncu ve zayıf");
        const auto nightStats = Renderer3D::lastStats();
        CHECK(lowStats.cascades > 0 && lowStats.shadowDraws + lowStats.cachedShadowDraws > 0 &&
              nightStats.cascades == 0 && nightStats.shadowDraws == 0 && nightStats.cachedShadowDraws == 0,
              "ufkun altındaki güneşin gölgesi çizilmez");
        CHECK(d.r <= 3 && d.g <= 3 && d.b <= 3, "ufkun altındaki güneş ışık vermez");
    }
    {   // Gökten ışık (yönlü ışık yok: gök varsayılan güneşle): yukarı bakan beyaz zemin mavimsi.
        Scene scene("gökten ışık");
        physicalEnvironment(scene);
        scene.settings().environment3D.toneMap = ToneMap3D::Linear;
        addCamera(scene, { 0.f, 3.f, 3.f }, { -45.f, 0.f, 0.f });
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(6.f);
        const Image dark = shot(scene);
        scene.settings().environment3D.skyLighting = true;
        const Image lit = shot(scene);
        const Rgba c = lit.at(kW / 2, kH / 2);
        std::printf("    gökten ışık: kapalı %s, açık %s\n", describe(dark.at(kW / 2, kH / 2)).c_str(), describe(c).c_str());
        CHECK(dark.luma(kW / 2, kH / 2) <= 2, "gökten ışık kapalıyken (ortam yok) zemin karanlık");
        CHECK(c.b > c.r + 8 && lit.luma(kW / 2, kH / 2) > 30, "gökten ışık açıkken zemin göğün mavisini alır");
    }
    {   // Sis göğün rengini alır (kullanıcının kırmızı sis rengi değil): uzaktaki zemin
        // ufkun üstündeki gökle aynı. Ayna zemin göğü aynı renkte yansıtır (ekran →
        // sahne dönüşümü ton eşlemeyi iki kez uygulamaz).
        Scene scene("sis ve yansıma");
        physicalEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.skyLighting = true;
        addCamera(scene, { 0.f, 1.f, 0.f });
        addSun(scene, { -30.f, 0.f, 0.f });   // arkada: yansımada güneş parlaması yok
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(800.f);
        auto& material = ground.getComponent<MeshRendererComponent>();
        material.metallic = 1.f;
        material.roughness = 0.f;
        const Image mirror = shot(scene);
        const Rgba sky45 = mirror.at(kW / 2, 45), sky46 = mirror.at(kW / 2, 46), reflected = mirror.at(kW / 2, 50);
        std::printf("    ayna: gök (1.7°) %s, yansıması %s\n", describe(sky45).c_str(), describe(reflected).c_str());
        CHECK(channels(reflected, sky45, 8), "ayna zemin göğü aynı renkte yansıtır");
        env.fog = true;
        env.fogColor = { 1.f, 0.f, 0.f };
        env.fogStart = 0.5f;
        env.fogEnd = 20.f;
        material.metallic = 0.f;
        material.roughness = 0.6f;
        const Image fog = shot(scene);
        const Rgba fogged = fog.at(kW / 2, 49);
        std::printf("    sis: gök %s / %s, sisli zemin %s\n", describe(fog.at(kW / 2, 45)).c_str(),
                    describe(fog.at(kW / 2, 46)).c_str(), describe(fogged).c_str());
        CHECK(channels(fogged, fog.at(kW / 2, 45), 10) && channels(fogged, fog.at(kW / 2, 46), 10),
              "fiziksel gökte uzaktaki zemin sisle göğe karışır");
        CHECK(channels(fog.at(kW / 2, 45), sky45, 0) && channels(fog.at(kW / 2, 46), sky46, 0), "sis göğü değiştirmez");
    }
}

// Kopyalı çizim (sahne düzeyi): gölgeli güneş (kademeler), gölgeli nokta ışık
// (atlas), ortam gölgesi (ön geçiş), dokulu, kesikli, saydam, çift yüzlü ve
// iskeletli nesnelerden oluşan sahne. Kopyalı ve tekli çizim aynı sırayı
// izler: görüntüler birebir aynı olmalı, çağrı sayısı belirgin düşmeli.
void instancingChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: kopyalı çizim");
    namespace fs = std::filesystem;
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    SceneShot shot{ window, target, shots };
    const fs::path dir = fs::temp_directory_path() / "crowengine_render3d_instancing";
    fs::create_directories(dir);
    const std::string green = writePanorama(dir, "yesil.png", [](float u, float) { return glm::vec3(0.1f, u, 0.2f); });
    const std::string red = writePanorama(dir, "kirmizi.png", [](float, float v) { return glm::vec3(v, 0.1f, 0.1f); });
    const std::string skinPath = (dir / "cubuk.gltf").generic_string();
    std::ofstream(skinPath, std::ios::binary) << SkinnedBar::gltf(0.25f, /*unlitGreen=*/false);

    Scene scene("kopyalı çizim");
    Environment3DSettings& env = scene.settings().environment3D;
    env.ambientOcclusion = true;
    env.antialias = Antialias3D::FXAA;
    env.shadowDistance = 30.f;
    addCamera(scene, { 0.f, 9.f, 13.f }, { -35.f, 0.f, 0.f });
    addSun(scene, { -50.f, -30.f, 0.f }, 1.f, true);
    addLocalLight(scene, LightType3D::Point, { 2.f, 2.5f, 2.f }, glm::vec3(0.f), 3.f, true, 10.f);
    Entity ground = addMesh(scene, PrimitiveShape::Plane, { 0.5f, 0.5f, 0.45f, 1.f }, glm::vec3(0.f));
    ground.getComponent<TransformComponent>().scale = glm::vec3(30.f);
    int index = 0;
    for (int z = 0; z < 12; ++z)
        for (int x = 0; x < 12; ++x, ++index) {
            const PrimitiveShape shape = index % 3 == 0 ? PrimitiveShape::Sphere : PrimitiveShape::Cube;
            const glm::vec4 color(static_cast<float>(index % 5) / 4.f, static_cast<float>(index % 7) / 6.f,
                                  static_cast<float>(index % 3) / 2.f, 1.f);
            Entity e = addMesh(scene, shape, color, { (x - 5.5f) * 1.3f, 0.5f, (z - 5.5f) * 1.3f });
            auto& mr = e.getComponent<MeshRendererComponent>();
            mr.metallic = static_cast<float>(index % 2);
            mr.roughness = 0.15f + 0.005f * static_cast<float>(index);
            if (index % 11 == 0) {
                mr.emissive = { 1.f, 0.5f, 0.f };
                mr.emissiveStrength = 0.6f;
            }
            if (index % 13 == 0) mr.texturePath = index % 2 ? green : red;   // iki ayrı doku grubu
            if (index % 17 == 0) {
                mr.alphaMode = AlphaMode3D::Cutout;
                mr.color.a = index % 2 ? 0.2f : 1.f;   // aynı grupta: biri kesilir, biri kalır
            }
            if (index % 19 == 0) {
                mr.alphaMode = AlphaMode3D::Blend;
                mr.color.a = 0.5f;
            }
            if (index % 23 == 0) mr.doubleSided = true;
            auto& t = e.getComponent<TransformComponent>();
            t.rotation = { 0.f, static_cast<float>(index * 37 % 360), static_cast<float>(index % 4) * 10.f };
            t.scale = { 0.8f, 0.5f + 0.01f * static_cast<float>(index % 50), 0.8f };
        }
    Entity bar = scene.createEntity("Çubuk");
    auto& barMesh = bar.addComponent<MeshRendererComponent>();
    barMesh.source = MeshSource::Model;
    barMesh.modelPath = skinPath;
    bar.getComponent<TransformComponent>().position = { -1.f, 0.f, 3.f };
    auto& anim = bar.addComponent<Animator3DComponent>();
    anim.clip = "Bük";
    anim.playing = false;
    Animation3D::update(scene, 0.f);
    anim.time = 0.5f;
    Animation3D::update(scene, 0.f);

    CHECK(Renderer3D::instancing(), "kopyalı çizim varsayılan açık");
    const Image first = shot(scene);
    const Renderer3D::Stats on = Renderer3D::lastStats();
    Renderer3D::setInstancing(false);
    const Image plain = shot(scene);
    const Renderer3D::Stats off = Renderer3D::lastStats();
    Renderer3D::setInstancing(true);
    const Image again = shot(scene);
    std::printf("    çağrılar: kopyalı %d, tekli %d (nesne: ana %d, gölge %d, ön geçiş %d; ışık atlası %d)\n",
                on.drawCalls, off.drawCalls, on.draws, on.shadowDraws, on.depthDraws, on.localShadows);
    int lit = 0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) lit += first.luma(x, y) > 12;
    CHECK(lit > kW * kH / 3, "sahne çizildi");
    CHECK(on.occlusion && on.cascades > 0 && on.localShadows == 1 && on.gpuSkinned == 1,
          "ortam gölgesi, kademeler, nokta ışık gölgesi ve GPU giydirme çalıştı");
    CHECK(maxDifference(first, again) == 0, "aynı sahne iki kez: birebir aynı");
    const int diff = maxDifference(first, plain);
    std::printf("    kopyalı ↔ tekli en büyük fark: %d\n", diff);
    CHECK(diff == 0, "kopyalı ve tekli çizim birebir aynı görüntü");
    CHECK(on.draws == off.draws && on.shadowDraws == off.shadowDraws && on.depthDraws == off.depthDraws,
          "çizilen nesneler aynı");
    CHECK(off.drawCalls == off.draws + off.shadowDraws + off.depthDraws, "kapalıyken nesne başına bir çağrı");
    CHECK(on.drawCalls * 4 < off.drawCalls, "kopyalı çizim çağrıları en az 4 kat azaltır");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// ══════════════════════════════════════════════════════════════════════════════
//  Kümelenmiş aydınlatma: 16'dan çok yerel ışık; kümelemeli ↔ kümelemesiz aynı
// ══════════════════════════════════════════════════════════════════════════════
int litPixels(const Image& image) {
    int n = 0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) n += image.luma(x, y) > 10;
    return n;
}

void clusterChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: kümelenmiş aydınlatma");
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    SceneShot shot{ window, target, shots };
    CHECK(Renderer3D::clusteredLights(), "kümelenmiş aydınlatma varsayılan açık");
    // Aynı sahne kümelemeli ve kümelemesiz (her ışık her karoda): birebir aynı olmalı.
    auto compare = [&](Scene& scene, const char* label, Renderer3D::Stats* stats = nullptr) {
        const Image clustered = shot(scene);
        const Renderer3D::Stats on = Renderer3D::lastStats();
        Renderer3D::setClusteredLights(false);
        const Image plain = shot(scene);
        const Renderer3D::Stats off = Renderer3D::lastStats();
        Renderer3D::setClusteredLights(true);
        const int diff = maxDifference(clustered, plain);
        std::printf("    %s: %d ışık, %d'i görüntüde (kümelemesiz %d), aydınlık piksel %d, en büyük fark %d\n", label,
                    on.lights, on.clusteredLights, off.clusteredLights, litPixels(clustered), diff);
        CHECK(diff == 0, (std::string(label) + ": kümelemeli ve kümelemesiz birebir aynı").c_str());
        CHECK(on.clusteredLights <= off.clusteredLights && on.clusteredLights > 0,
              (std::string(label) + ": blokta ışık var, seçilenlerden fazla değil").c_str());
        if (stats) *stats = on;
        return clustered;
    };

    // 1) 6 × 6 nokta ışık havuzu ve 5°–82° arası sekiz spot, yukarıdan.
    Scene pools("ışık havuzları");
    plainEnvironment(pools);
    addCamera(pools, { 0.f, 9.f, 9.f }, { -45.f, 0.f, 0.f });
    Entity ground = addMesh(pools, PrimitiveShape::Plane, { 0.8f, 0.8f, 0.8f, 1.f }, glm::vec3(0.f));
    ground.getComponent<TransformComponent>().scale = glm::vec3(40.f);
    std::vector<glm::vec3> centers;
    for (int z = 0; z < 6; ++z)
        for (int x = 0; x < 6; ++x) {
            const int i = z * 6 + x;
            const glm::vec3 p((x - 2.5f) * 2.2f, 0.5f, (z - 2.5f) * 2.2f);
            Entity e = addLocalLight(pools, LightType3D::Point, p, glm::vec3(0.f), 2.f, false, 1.4f);
            e.getComponent<Light3DComponent>().color = { i % 3 == 0 ? 1.f : 0.3f, i % 3 == 1 ? 1.f : 0.3f,
                                                         i % 3 == 2 ? 1.f : 0.3f };
            centers.push_back({ p.x, 0.f, p.z });
        }
    for (int i = 0; i < 8; ++i) {
        Entity e = addLocalLight(pools, LightType3D::Spot, { (static_cast<float>(i) - 3.5f) * 1.8f, 2.f, -8.f },
                                 { -90.f, 0.f, 0.f }, 3.f, false, 4.f);
        auto& l = e.getComponent<Light3DComponent>();
        l.spotAngle = 5.f + 11.f * static_cast<float>(i);
        l.spotBlend = i % 2 ? 0.f : 0.3f;   // keskin kenar da
    }
    for (int i = 0; i < 5; ++i)   // havuzların arasında küpler: aynı karoda farklı derinlikler
        addMesh(pools, PrimitiveShape::Cube, { 0.6f, 0.6f, 0.6f, 1.f }, { (static_cast<float>(i) - 2.f) * 2.2f, 0.5f, 2.2f });
    Renderer3D::Stats stats;
    const Image lit = compare(pools, "ışık havuzları", &stats);
    int onScreen = 0, bright = 0;
    for (const glm::vec3& c : centers) {
        const glm::ivec2 p = projectScene(pools, c);
        if (p.x < 3 || p.y < 3 || p.x >= kW - 3 || p.y >= kH - 3) continue;
        ++onScreen;
        bright += lit.luma(p.x, p.y) > 40;
    }
    std::printf("    görüntüdeki %d nokta ışık havuzunun %d'i aydınlık\n", onScreen, bright);
    CHECK(stats.lights == 44, "44 yerel ışığın hepsi seçildi (16 sınırı yok)");
    CHECK(onScreen > 16 && bright == onScreen, "16'dan çok ışık havuzunun hepsi aydınlık");
    const glm::ivec2 gapA = projectScene(pools, { 0.f, 0.f, -2.2f });
    const glm::ivec2 gapB = projectScene(pools, { 2.2f, 0.f, 0.f });
    CHECK(lit.luma(gapA.x, gapA.y) < 4 && lit.luma(gapB.x, gapB.y) < 4, "havuzların arası karanlık (ışıklar menzilde kalır)");

    // 2) Kamerayı içeren, kameranın düzlemini kesen ve arkadan ileri bakan
    //    ışıklar; duvarın önünde yirmi küçük ışık; gölgeli güneş ve gölgeli nokta ışık.
    Scene close("yakın ışıklar");
    plainEnvironment(close);
    close.settings().environment3D.shadowDistance = 20.f;
    Entity cam = addCamera(close, { 0.f, 1.2f, 2.f });
    Entity floor = addMesh(close, PrimitiveShape::Plane, { 0.7f, 0.7f, 0.7f, 1.f }, glm::vec3(0.f));
    floor.getComponent<TransformComponent>().scale = glm::vec3(20.f);
    Entity wall = addMesh(close, PrimitiveShape::Cube, { 0.7f, 0.7f, 0.7f, 1.f }, { 0.f, 2.f, -3.f });
    wall.getComponent<TransformComponent>().scale = { 10.f, 4.f, 0.5f };
    addMesh(close, PrimitiveShape::Sphere, { 0.9f, 0.9f, 0.9f, 1.f }, { 0.8f, 0.5f, 0.2f });
    addSun(close, { -60.f, 30.f, 0.f }, 0.2f, true);
    addLocalLight(close, LightType3D::Point, { 0.5f, 1.2f, 2.3f }, glm::vec3(0.f), 0.5f, false, 4.f);   // kamerayı içerir
    addLocalLight(close, LightType3D::Point, { 2.2f, 1.2f, 2.4f }, glm::vec3(0.f), 2.f, true, 2.f);     // düzlemini keser
    addLocalLight(close, LightType3D::Spot, { 0.f, 2.f, 4.f }, glm::vec3(0.f), 4.f, false, 8.f);       // arkadan -Z'ye
    for (int i = 0; i < 20; ++i)
        addLocalLight(close, LightType3D::Point,
                      { static_cast<float>(i % 5 - 2) * 1.5f, 0.3f + static_cast<float>(i / 5) * 0.8f, -2.4f },
                      glm::vec3(0.f), 1.5f, false, 1.f);
    const Image perspective = compare(close, "yakın ışıklar");
    CHECK(litPixels(perspective) > kW * kH / 2, "yakın sahne aydınlık");
    auto& camera = cam.getComponent<Camera3DComponent>();
    camera.projection = Projection3D::Orthographic;
    camera.orthoSize = 6.f;
    const Image ortho = compare(close, "ortografik");
    CHECK(litPixels(ortho) > kW * kH / 2, "ortografik sahne aydınlık");
}

// ══════════════════════════════════════════════════════════════════════════════
//  HDR hattı: bloom, otomatik pozlama (göz uyumu), ton eşleme
// ══════════════════════════════════════════════════════════════════════════════
double meanLuma(const Image& image) {
    if (!image.valid()) return 0.0;
    double sum = 0.0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) sum += image.luma(x, y);
    return sum / (kW * kH);
}

bool isRed(const Rgba& p) { return p.r > 230 && p.g < 30 && p.b < 30; }

int redPixels(const Image& image) {
    int n = 0;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) n += isRed(image.at(x, y));
    return n;
}

// Çizim + istatistik: aynı hedefle, verilen seçeneklerle.
struct HdrShot {
    Image image;
    Renderer3D::Stats stats;
};

void hdrChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: HDR hattı (bloom, otomatik pozlama)");
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    auto draw = [&](Scene& scene, const Renderer3D::Options& options) {
        HdrShot shot;
        shot.image = renderDirect(window, target, scene, options, shots);
        shot.stats = Renderer3D::lastStats();
        return shot;
    };

    // ── 1. Nötr HDR (otomatik pozlama 0 EV'ye kilitli, bloom yok) = LDR ──────
    //  Işıklı, ışıksız, yayan yüzeyler, gölge, ortam gölgesi, gökten ışık,
    //  editör çizgileri (derinlik testli ve üstte): ton eşleme sona taşınınca
    //  görüntü değişmemeli. Güneş diski kapalı: HDR'de disk gerçek ışınımıyla
    //  (beyaza doyar), LDR'de rengiyle çizilir.
    {
        Scene scene("nötr HDR");
        Environment3DSettings& env = scene.settings().environment3D;
        env.antialias = Antialias3D::None;
        env.sunDisk = false;
        env.skyLighting = true;
        env.shadowDistance = 20.f;
        addCamera(scene, { 0.f, 3.f, 8.f }, { -15.f, 0.f, 0.f });
        addSun(scene, { -45.f, -30.f, 0.f }, 1.2f, true);
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 0.45f, 0.5f, 0.4f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(20.f);
        addMesh(scene, PrimitiveShape::Cube, { 0.8f, 0.2f, 0.15f, 1.f }, { -2.f, 0.5f, 0.f });
        Entity metal = addMesh(scene, PrimitiveShape::Sphere, { 0.9f, 0.8f, 0.5f, 1.f }, { 0.f, 0.6f, 1.f });
        metal.getComponent<MeshRendererComponent>().metallic = 1.f;
        metal.getComponent<MeshRendererComponent>().roughness = 0.3f;
        Entity unlit = addMesh(scene, PrimitiveShape::Cube, { 1.f, 1.f, 1.f, 1.f }, { 2.f, 0.5f, 0.f });
        unlit.getComponent<MeshRendererComponent>().unlit = true;
        Entity tinted = addMesh(scene, PrimitiveShape::Cube, { 0.2f, 0.6f, 0.9f, 1.f }, { 3.2f, 0.5f, -1.5f });
        tinted.getComponent<MeshRendererComponent>().unlit = true;
        Entity glow = addMesh(scene, PrimitiveShape::Sphere, { 0.1f, 0.1f, 0.1f, 1.f }, { -0.8f, 0.4f, 2.5f });
        glow.getComponent<MeshRendererComponent>().emissive = { 1.f, 0.6f, 0.1f };
        glow.getComponent<MeshRendererComponent>().emissiveStrength = 0.5f;
        const std::uint32_t red = packRGBA8(glm::vec4(1.f, 0.f, 0.f, 1.f));
        const std::uint32_t green = packRGBA8(glm::vec4(0.f, 1.f, 0.f, 0.5f));
        const LineVertex3D lines[] = { { { -6.f, 0.01f, 0.5f }, red }, { { 6.f, 0.01f, 0.5f }, red },
                                       { { -2.f, 0.5f, -0.6f }, green }, { { 2.f, 0.5f, -0.6f }, green } };
        const LineVertex3D overlay[] = { { { -4.f, 2.f, 0.f }, red }, { { 4.f, 2.f, 0.f }, red } };
        Renderer3D::Options options;
        options.lines = lines;
        options.lineCount = 4;
        options.overlayLines = overlay;
        options.overlayLineCount = 2;
        auto compare = [&](const char* label) {
            env.autoExposure = false;
            env.bloom = false;
            const HdrShot ldr = draw(scene, options);
            env.autoExposure = true;
            env.exposureMin = env.exposureMax = 0.f;
            const HdrShot hdr = draw(scene, options);
            env.autoExposure = false;
            const int diff = maxDifference(ldr.image, hdr.image);
            std::printf("    %s: LDR ↔ nötr HDR en büyük fark %d\n", label, diff);
            CHECK(!ldr.stats.hdr && hdr.stats.hdr && hdr.stats.autoExposure && hdr.stats.bloomLevels == 0,
                  (std::string(label) + ": HDR hattı yalnız açıkken").c_str());
            CHECK(diff <= 3, (std::string(label) + ": nötr HDR, LDR ile aynı görüntü (±3)").c_str());
            CHECK(redPixels(hdr.image) > 20 && redPixels(hdr.image) == redPixels(ldr.image),
                  (std::string(label) + ": çizgiler ton eşlemeden sonra aynı renkte").c_str());
        };
        compare("renk geçişi gök, ACES");
        env.toneMap = ToneMap3D::Linear;
        compare("renk geçişi gök, doğrusal");
        env.toneMap = ToneMap3D::ACES;
        env.physicalSky = true;
        env.fog = true;
        env.fogDensity = 0.04f;
        compare("fiziksel gök + sis");
    }

    // ── 2. Bloom: parlak yüzeyden çevreye simetrik, uzaklıkla sönen hale ────
    {
        Scene scene("bloom");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.toneMap = ToneMap3D::ACES;
        addCamera(scene, { 0.f, 0.f, 6.f });
        Entity lamp = addMesh(scene, PrimitiveShape::Cube, { 0.f, 0.f, 0.f, 1.f }, glm::vec3(0.f));
        lamp.getComponent<MeshRendererComponent>().emissive = { 1.f, 1.f, 1.f };
        lamp.getComponent<MeshRendererComponent>().emissiveStrength = 6.f;
        Renderer3D::Options options;
        const HdrShot off = draw(scene, options);
        env.bloom = true;
        env.bloomIntensity = 0.3f;
        const HdrShot on = draw(scene, options);
        CHECK(on.stats.hdr && on.stats.bloomLevels == 6 && !on.stats.autoExposure, "bloom: HDR hattı, 6 düzey");
        const int d = 16;   // merkezden (47.5) uzaklık, piksel
        const int left = on.image.luma(47 - d, 47), right = on.image.luma(48 + d, 47);
        const int up = on.image.luma(47, 47 - d), down = on.image.luma(47, 48 + d);
        std::printf("    hale: sol %d sağ %d üst %d alt %d, köşe %d, merkez %d (bloom yokken yan %d)\n", left, right,
                    up, down, on.image.luma(1, 1), on.image.luma(47, 47), off.image.luma(47 - d, 47));
        CHECK(off.image.luma(47 - d, 47) <= 2 && off.image.luma(47, 48 + d) <= 2, "bloom yokken yüzeyin yanı karanlık");
        CHECK(left > 25 && right > 25 && up > 25 && down > 25, "bloom: parlak yüzeyin çevresinde hale");
        CHECK(std::abs(left - right) <= 4 && std::abs(up - down) <= 4 && std::abs(left - up) <= 4,
              "bloom halesi dört yöne simetrik (geçişlerin satır düzeni doğru)");
        CHECK(on.image.luma(1, 1) < left - 10, "hale uzaklıkla söner");
        CHECK(on.image.luma(47, 47) > 240, "parlak yüzeyin kendisi yine parlak");
        env.bloomSpread = 0.2f;
        const HdrShot tight = draw(scene, options);
        CHECK(tight.image.luma(1, 1) < on.image.luma(1, 1), "yayılım küçülünce uzaktaki hale azalır");
        env.bloomSpread = 0.7f;
        // Kenar yumuşatmayla (ton eşleme ara hedefe, FXAA ondan): düz yerler aynı.
        env.antialias = Antialias3D::FXAA;
        const HdrShot smooth = draw(scene, options);
        env.antialias = Antialias3D::None;
        CHECK(smooth.stats.hdr && smooth.stats.antialiased &&
                  std::abs(smooth.image.luma(47 - d, 47) - left) <= 2 && smooth.image.luma(47, 47) > 240,
              "bloom + FXAA: hale ve yüzey aynı");
        // Saydam arka plan (2D'nin üstüne bindirme): örtülmeyen yerde hale
        // arka plana eklenen ışıktır; siyahın üstünde opak arka planla aynı.
        options.transparent = true;
        const HdrShot overlay = draw(scene, options);
        std::printf("    saydam arka plan: hale %d (opak %d), merkez %d\n", overlay.image.luma(47 - d, 47), left,
                    overlay.image.luma(47, 47));
        CHECK(overlay.stats.hdr, "saydam arka planda HDR hattı");
        CHECK(std::abs(overlay.image.luma(47 - d, 47) - left) <= 3 && overlay.image.luma(47, 47) > 240,
              "saydam arka planda hale ve yüzey, siyahın üstünde opakla aynı");
    }

    // ── 3. Otomatik pozlama: karanlık aydınlanır, aydınlık kararır; aralık ve
    //       telafi elle pozlamayla birebir; uyum zamanla, tek yönlü ilerler ──
    {
        Scene scene("göz uyumu");
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.toneMap = ToneMap3D::ACES;
        addCamera(scene, { 0.f, 6.f, 1.f }, { -80.f, 0.f, 0.f });   // tepeden: görüntünün hepsi zemin
        Entity ground = addMesh(scene, PrimitiveShape::Plane, { 0.5f, 0.5f, 0.5f, 1.f }, glm::vec3(0.f));
        ground.getComponent<TransformComponent>().scale = glm::vec3(40.f);
        addMesh(scene, PrimitiveShape::Cube, { 0.7f, 0.3f, 0.2f, 1.f }, { 0.f, 0.5f, 0.f });
        Entity sun = addSun(scene, { -60.f, -20.f, 0.f }, 0.02f);
        auto& light = sun.getComponent<Light3DComponent>();
        // Uyum yalnız art arda otomatik pozlamalı çizimlerde sürer: LDR'den sonra
        // ilk çizim doğrudan hedefe atlar; süre 100 s de hedefe vardırır.
        Renderer3D::Options options;
        options.exposureDeltaTime = 100.f;
        const HdrShot darkLdr = draw(scene, options);
        env.autoExposure = true;
        env.exposureMin = -6.f;
        env.exposureMax = 6.f;
        const HdrShot darkAuto = draw(scene, options);
        light.intensity = 30.f;
        env.autoExposure = false;
        const HdrShot brightLdr = draw(scene, options);
        env.autoExposure = true;
        const HdrShot brightAuto = draw(scene, options);   // önceki çizim LDR: doğrudan hedefe
        std::printf("    ortalama parlaklık: karanlık %.1f → %.1f, aydınlık %.1f → %.1f\n", meanLuma(darkLdr.image),
                    meanLuma(darkAuto.image), meanLuma(brightLdr.image), meanLuma(brightAuto.image));
        CHECK(darkAuto.stats.hdr && darkAuto.stats.autoExposure, "otomatik pozlama: HDR hattı");
        CHECK(meanLuma(darkAuto.image) > meanLuma(darkLdr.image) * 3.0, "karanlık sahne aydınlanır");
        CHECK(meanLuma(brightAuto.image) < meanLuma(brightLdr.image) * 0.8, "aydınlık sahne kararır");
        CHECK(std::abs(meanLuma(darkAuto.image) - meanLuma(brightAuto.image)) < 12.0,
              "iki sahne de aynı orta parlaklığa uyar");

        // Aralık: karanlık sahne +1 EV'de kalır = elle pozlama × 2; telafi de aynı.
        light.intensity = 0.02f;
        env.exposureMin = -1.f;
        env.exposureMax = 1.f;
        const HdrShot clamped = draw(scene, options);
        env.exposureMin = env.exposureMax = 0.f;
        env.exposureCompensation = 1.f;
        const HdrShot compensated = draw(scene, options);
        env.exposureCompensation = 0.f;
        env.autoExposure = false;
        env.exposure = 2.f;
        const HdrShot manual = draw(scene, options);
        env.exposure = 1.f;
        std::printf("    +1 EV: aralık ↔ elle %d, telafi ↔ elle %d\n", maxDifference(clamped.image, manual.image),
                    maxDifference(compensated.image, manual.image));
        CHECK(maxDifference(clamped.image, manual.image) <= 2, "aralığın üstü (+1 EV) = elle pozlama × 2");
        CHECK(maxDifference(compensated.image, manual.image) <= 2, "telafi (+1 EV) = elle pozlama × 2");

        // Uyum: karanlığa alışmış göz aydınlıkta önce kamaşır, sonra kararır.
        env.autoExposure = true;
        env.exposureMin = -6.f;
        env.exposureMax = 6.f;
        env.adaptationSpeed = 1.5f;
        (void)draw(scene, options);   // önceki çizim LDR: karanlığa doğrudan uyar
        light.intensity = 30.f;
        options.exposureDeltaTime = 0.05f;
        const HdrShot first = draw(scene, options);
        options.exposureDeltaTime = 0.2f;
        HdrShot later;
        for (int i = 0; i < 9; ++i) later = draw(scene, options);
        options.exposureDeltaTime = 100.f;
        const HdrShot settled = draw(scene, options);
        std::printf("    uyum: 0.05 s %.1f, 1.85 s %.1f, sonunda %.1f\n", meanLuma(first.image),
                    meanLuma(later.image), meanLuma(settled.image));
        CHECK(meanLuma(first.image) > meanLuma(later.image) + 10.0 &&
                  meanLuma(later.image) > meanLuma(settled.image) + 5.0,
              "göz zamanla uyum sağlar (parlaklık tek yönlü azalır)");
        CHECK(maxDifference(settled.image, brightAuto.image) <= 2, "uyumun sonu doğrudan hedefle aynı");
        options.exposureDeltaTime = 0.f;
        const HdrShot frozen = draw(scene, options);
        CHECK(maxDifference(frozen.image, settled.image) == 0, "süre 0: pozlama değişmez");

        // Görüş başına uyum: aynı sahne, aynı boy, iki ayrı göz (editörün sahne
        // ve oyun görünümü gibi). Görüş A aydınlığa, B karanlığa uyar; süre 0
        // ile yeniden çizilen A ve oyun görüşü kendi pozlamalarını korur (ortak
        // durum olsaydı B'ninkini alırlardı).
        Renderer3D::Options viewA = options, viewB = options;
        viewA.exposureView = 7;
        viewB.exposureView = 8;
        viewA.exposureDeltaTime = viewB.exposureDeltaTime = 100.f;
        const HdrShot ownA = draw(scene, viewA);   // ışık 30: aydınlık
        light.intensity = 0.02f;
        const HdrShot ownB = draw(scene, viewB);
        light.intensity = 30.f;
        viewA.exposureDeltaTime = 0.f;
        const HdrShot againA = draw(scene, viewA);
        const HdrShot againGame = draw(scene, options);   // görüş 0, süre 0
        std::printf("    iki görüş: A ↔ yeniden A %d, oyun ↔ önceki oyun %d; B ↔ karanlık uyum %d\n",
                    maxDifference(againA.image, ownA.image), maxDifference(againGame.image, frozen.image),
                    maxDifference(ownB.image, darkAuto.image));
        CHECK(maxDifference(ownA.image, brightAuto.image) <= 2 && maxDifference(ownB.image, darkAuto.image) <= 2,
              "yeni görüş kendi sahnesine doğrudan uyar");
        CHECK(maxDifference(againA.image, ownA.image) == 0, "görüş A, B'nin çiziminden etkilenmez");
        CHECK(maxDifference(againGame.image, frozen.image) == 0, "oyun görüşü öbür görüşlerden etkilenmez");
    }
}

// ── Hacimsel güneş ışığı ─────────────────────────────────────────────────────
// Piksel merkezinden geçen ışın (dünya; perspektifte kameradan çıkar).
struct PixelRay {
    glm::vec3 origin{ 0.f }, dir{ 0.f, 0.f, -1.f };
};
PixelRay pixelRay(Scene& scene, int x, int y) {
    Renderer3D::View view;
    PixelRay ray;
    if (!Renderer3D::cameraView(scene, static_cast<float>(kW) / kH, view)) return ray;
    const glm::mat4 inv = glm::inverse(view.viewProj());
    const glm::vec2 ndc((x + 0.5f) / kW * 2.f - 1.f, 1.f - (y + 0.5f) / kH * 2.f);
    const glm::vec4 a = inv * glm::vec4(ndc, -1.f, 1.f), b = inv * glm::vec4(ndc, 1.f, 1.f);
    const glm::vec3 pa = glm::vec3(a) / a.w, pb = glm::vec3(b) / b.w;
    ray.origin = view.orthographic ? pa : view.position;
    ray.dir = glm::normalize(pb - pa);
    return ray;
}

// Doğrusal ton eşlemeli HDR çıktısında sahne biriminden piksel değeri (2.2 üssü).
double displayValue(double radiance) { return 255.0 * std::pow(std::clamp(radiance, 0.0, 1.0), 1.0 / 2.2); }

// Henyey–Greenstein (1/sr).
double phaseHG(double cosTheta, double g) {
    const double d = 1.0 + g * g - 2.0 * g * cosTheta;
    return (1.0 - g * g) / (4.0 * glm::pi<double>() * d * std::sqrt(d));
}

// Sis güneşin ışığını saçar: değerler analitik integralle karşılaştırılır
// (görünürlük 1 iken saçılan = E · faz · sis çarpanı(ışın boyu)); gölgedeki
// hava karanlık, yarıktan geçen ışık huzme; ince cisimde gök sızmaz.
void volumetricChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: hacimsel güneş ışığı");
    Framebuffer target;
    CHECK(target.create(kW, kH), "sahne hedefi");
    SceneShot shot{ window, target, shots };
    const bool screen = window.getDevice()->supportsScreenPasses3D();
    // Kamera −Z'ye bakar; güneş yatay ve kameraya doğru ışır (göğün ortası
    // güneşe bakar). Arka plan, sis rengi ve ortam ışığı siyah: görünen yalnız
    // saçılan ışıktır. Kameranın arkasındaki küp görünmez; mesh'siz 3D dünya
    // hiç çizilmediğinden sahnede bulunur.
    auto setup = [](Scene& scene, float density, float anisotropy) {
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.fog = true;
        env.fogColor = glm::vec3(0.f);
        env.fogDensity = density;
        env.volumetricLight = true;
        env.volumetricAnisotropy = anisotropy;
        env.volumetricDistance = 60.f;
        addCamera(scene, { 0.f, 1.f, 5.f });
        addMesh(scene, PrimitiveShape::Cube, { 0.f, 0.f, 0.f, 1.f }, { 0.f, 1.f, 30.f });
    };
    auto blackWall = [](Scene& scene, const glm::vec3& center, const glm::vec3& size) {
        Entity e = addMesh(scene, PrimitiveShape::Cube, { 0.f, 0.f, 0.f, 1.f }, center);
        e.getComponent<MeshRendererComponent>().unlit = true;
        e.getComponent<TransformComponent>().scale = size;
        return e;
    };
    const double fourPi = 4.0 * glm::pi<double>();
    auto expFog = [](double density, double length) { return 1.0 - std::exp(-density * length); };
    const int c = kW / 2;

    {   // 1. İzotropik, gölgesiz: her gök pikseli E / 4π · (1 − e^(−σ·60)).
        Scene scene("hacimsel izotropik");
        setup(scene, 0.05f, 0.f);
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, false);
        const Image image = shot(scene);
        const double want = displayValue(4.0 / fourPi * expFog(0.05, 60.0));
        const int center = image.at(c, c).r, corner = image.at(3, 4).r, edge = image.at(kW - 2, c).r;
        std::printf("    izotropik: merkez %d, köşe %d, kenar %d (beklenen %.1f)\n", center, corner, edge, want);
        CHECK(Renderer3D::lastStats().volumetric == screen && Renderer3D::lastStats().hdr == screen,
              "sis ve güneşle hacimsel ışık çizildi (HDR hattında)");
        CHECK(std::abs(center - want) <= 3 && std::abs(corner - want) <= 3 && std::abs(edge - want) <= 3,
              "izotropik saçılma her yönde analitik değerde");
        const Rgba p = image.at(c, c);
        CHECK(p.r == p.g && p.g == p.b, "beyaz güneşin saçılan ışığı beyaz");
        int lo = 255, hi = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                lo = std::min(lo, static_cast<int>(image.at(x, y).r));
                hi = std::max(hi, static_cast<int>(image.at(x, y).r));
            }
        CHECK(hi - lo <= 2, "gölgesiz düzgün ortamda desen yok (titreme tam söner)");

        scene.settings().environment3D.fog = false;
        const Image noFog = shot(scene);
        CHECK(!Renderer3D::lastStats().volumetric && noFog.at(c, c).r == 0, "sis kapalıyken hacimsel ışık yok");
        scene.settings().environment3D.fog = true;
        scene.settings().environment3D.volumetricLight = false;
        const Image off = shot(scene);
        CHECK(!Renderer3D::lastStats().volumetric && !Renderer3D::lastStats().hdr && off.at(c, c).r == 0,
              "kapalıyken çizilmez, sahne LDR kalır");
    }
    {   // 2. Yönlülük (g = 0.5): güneşe bakan merkez ileri saçılımla parlak, köşe
        // açısına göre; güneş arkadayken merkez geri saçılımla sönük.
        Scene scene("hacimsel yönlü");
        setup(scene, 0.05f, 0.5f);
        Entity sun = addSun(scene, { 0.f, 180.f, 0.f }, 1.f, false);
        const Image front = shot(scene);
        const glm::vec3 toSun(0.f, 0.f, -1.f);
        const PixelRay cornerRay = pixelRay(scene, 8, 8);
        const double wantCenter = displayValue(phaseHG(1.0, 0.5) * expFog(0.05, 60.0));
        const double wantCorner = displayValue(phaseHG(glm::dot(cornerRay.dir, toSun), 0.5) * expFog(0.05, 60.0));
        sun.getComponent<TransformComponent>().rotation = { 0.f, 0.f, 0.f };
        const Image back = shot(scene);
        const double wantBack = displayValue(phaseHG(-1.0, 0.5) * expFog(0.05, 60.0));
        std::printf("    g 0.5: güneşe bakan merkez %d (%.1f), köşe %d (%.1f), güneş arkada %d (%.1f)\n",
                    front.at(c, c).r, wantCenter, front.at(8, 8).r, wantCorner, back.at(c, c).r, wantBack);
        CHECK(std::abs(front.at(c, c).r - wantCenter) <= 3, "ileri saçılım: güneşe bakınca analitik değer");
        CHECK(std::abs(front.at(8, 8).r - wantCorner) <= 4 && front.at(8, 8).r + 20 < front.at(c, c).r,
              "saçılım açıyla Henyey–Greenstein'a göre azalır");
        CHECK(std::abs(back.at(c, c).r - wantBack) <= 3, "geri saçılım: güneş arkadayken sönük");
    }
    {   // 3. Doğrusal sis: başlangıçtan önce saçılma yok, bitişten sonra tam.
        Scene scene("hacimsel doğrusal sis");
        setup(scene, 0.f, 0.f);
        Environment3DSettings& env = scene.settings().environment3D;
        env.fogStart = 10.f;
        env.fogEnd = 30.f;
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, false);
        const Image full = shot(scene);
        env.volumetricDistance = 20.f;
        const Image half = shot(scene);
        env.volumetricDistance = 5.f;
        const Image none = shot(scene);
        std::printf("    doğrusal sis: 60 m %d (%.1f), 20 m %d (%.1f), 5 m %d\n", full.at(c, c).r,
                    displayValue(4.0 / fourPi), half.at(c, c).r, displayValue(2.0 / fourPi), none.at(c, c).r);
        CHECK(std::abs(full.at(c, c).r - displayValue(4.0 / fourPi)) <= 3, "bitişin ötesine yürünen ışın tam saçar");
        CHECK(std::abs(half.at(c, c).r - displayValue(2.0 / fourPi)) <= 3, "başlangıçla bitişin ortasına kadar yarısı");
        CHECK(none.at(c, c).r <= 1, "sisin başladığı yere ulaşmayan ışın saçmaz");
    }
    {   // 4. Yüzeye çarpan ışın yüzeyde biter: saçılma kameraya uzaklığa göre.
        Scene scene("hacimsel yüzey");
        setup(scene, 0.05f, 0.f);
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, false);
        blackWall(scene, { 0.f, 0.f, -15.5f }, { 200.f, 200.f, 1.f });   // ön yüzü z = −15
        const Image image = shot(scene);
        bool all = true;
        for (const glm::ivec2 px : { glm::ivec2(c, c), glm::ivec2(10, 20), glm::ivec2(80, 70), glm::ivec2(4, 90) }) {
            const PixelRay ray = pixelRay(scene, px.x, px.y);
            const double length = (ray.origin.z + 15.0) / -ray.dir.z;
            const double want = displayValue(4.0 / fourPi * expFog(0.05, length));
            const int got = image.at(px.x, px.y).r;
            if (std::abs(got - want) > 3) {
                std::printf("    yüzey (%d,%d): %d, beklenen %.1f (%.1f m)\n", px.x, px.y, got, want, length);
                all = false;
            }
        }
        CHECK(all, "duvara çarpan ışınların saçılması duvara uzaklıkla analitik");
    }
    {   // 5. Gölge: güneşle kameranın arasındaki büyük duvar bütün havayı gölgeler.
        Scene scene("hacimsel gölge");
        setup(scene, 0.05f, 0.f);
        Entity sun = addSun(scene, { 0.f, 180.f, 0.f }, 4.f, true);
        blackWall(scene, { 0.f, 0.f, -30.f }, { 200.f, 200.f, 1.f });   // ön yüzü z = −29.5
        const Image shadowed = shot(scene);
        sun.getComponent<Light3DComponent>().castShadows = false;
        const Image open = shot(scene);
        const double want = displayValue(4.0 / fourPi * expFog(0.05, 34.5));
        std::printf("    gölge: gölgede %d, gölgesiz %d (beklenen %.1f)\n", shadowed.at(c, c).r, open.at(c, c).r, want);
        CHECK(Renderer3D::lastStats().volumetric == screen, "gölgesiz güneşle de çizilir");
        CHECK(std::abs(open.at(c, c).r - want) <= 3, "gölgesiz güneşte bütün ışın saçar");
        CHECK(shadowed.at(c, c).r <= 6 && shadowed.at(10, 10).r <= 6 && shadowed.at(85, 80).r <= 6,
              "gölgedeki hava güneşi saçmaz");
    }
    // Yarık sahnesi (6, 7): güneş z = −10.5'teki duvarın dikey yarığından
    // (|x| < 1) geçer. Kameranın yanındaki hava |x| < 1 iken aydınlık; yarıktan
    // geçen ışın sonuna dek aydınlık. Pikselin ışını, çarptığı yüzey (0 gök,
    // 1 duvar, 2 zemin, 3 yarığın iç yüzü) ve aydınlık uzunluğu analitik.
    struct SlotRay {
        double lit = 0.0;
        int surface = 0;
    };
    auto slotRay = [](Scene& scene, int x, int y, bool floor) {
        const PixelRay ray = pixelRay(scene, x, y);
        const glm::dvec3 o(ray.origin), d(ray.dir);
        SlotRay r;
        double hit = 60.0;   // gökte volumetricDistance
        bool throughSlot = false;
        if (d.z < 0.0) {
            const double t = (o.z + 10.0) / -d.z;
            if (std::abs(o.x + d.x * t) >= 1.0) {
                hit = std::min(hit, t);
                r.surface = t < 60.0 ? 1 : 0;
            } else {
                throughSlot = true;
                if (std::abs(d.x) > 1e-9) {   // yarığın iç yüzü (x = ±1, −11 ≤ z ≤ −10)
                    const double ts = (std::copysign(1.0, d.x) - o.x) / d.x;
                    const double zs = o.z + d.z * ts;
                    if (zs >= -11.0 && zs <= -10.0 && ts < hit) {
                        hit = ts;
                        r.surface = 3;
                    }
                }
            }
        }
        if (floor && d.y < 0.0) {   // zeminin üstü y = 0, −120 ≤ z ≤ 80
            const double t = o.y / -d.y;
            const double z = o.z + d.z * t;
            if (t < hit && z >= -120.0 && z <= 80.0) {
                hit = t;
                r.surface = 2;
                throughSlot = throughSlot && t > (o.z + 10.0) / -d.z;
            }
        }
        const double exit = std::abs(d.x) > 1e-9 ? (1.0 - std::abs(o.x)) / std::abs(d.x) : 1e9;
        r.lit = throughSlot ? hit : std::min(exit, hit);
        return r;
    };
    // Bütün görüntü: yüzey değişiminin (kenar, kıvrım) ±3 pikseli ve kenar
    // pikselleri dışındaki her piksel analitik değerinden en çok 4 sapar
    // (ölçülen 3: yarığın kenarındaki dik eğimi bulanıklık biraz yumuşatır).
    auto slotScan = [&](Scene& scene, const Image& image, bool floor, int rowFrom, const char* label) {
        std::vector<SlotRay> rays(static_cast<std::size_t>(kW * kH));
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) rays[static_cast<std::size_t>(y * kW + x)] = slotRay(scene, x, y, floor);
        int worst = 0, count = 0, worstX = 0, worstY = 0;
        double worstWant = 0.0, worstRow = 0.0;
        for (int y = std::max(rowFrom, 3); y < kH - 3; ++y) {
            // Işının sonu gölgede kalan (yarığın dışındaki) zemin piksellerinin
            // satırdaki ortalama işaretli sapması: titreme deseni tek yönde
            // ortalandığında satırlar arası sapma (şerit) kalmamalı.
            double rowError = 0.0;
            int rowCount = 0;
            for (int x = 3; x < kW - 3; ++x) {
                const SlotRay& r = rays[static_cast<std::size_t>(y * kW + x)];
                bool uniform = true;
                for (int j = -3; j <= 3 && uniform; ++j)
                    for (int i = -3; i <= 3 && uniform; ++i)
                        uniform = rays[static_cast<std::size_t>((y + j) * kW + x + i)].surface == r.surface;
                if (!uniform || r.surface == 3) continue;
                const double want = displayValue(4.0 / fourPi * expFog(0.05, r.lit));
                const double signedError = image.at(x, y).r - want;
                const int error = static_cast<int>(std::lround(std::abs(signedError)));
                ++count;
                if (r.surface == 2 && r.lit < 5.0) {
                    rowError += signedError;
                    ++rowCount;
                }
                if (error > worst) {
                    worst = error;
                    worstX = x;
                    worstY = y;
                    worstWant = want;
                }
            }
            if (rowCount >= 8) worstRow = std::max(worstRow, std::abs(rowError / rowCount));
        }
        std::printf("    %s: %d piksel, en büyük sapma %d ((%d,%d): %d, beklenen %.1f), satır ortalamasında %.2f\n", label,
                    count, worst, worstX, worstY, image.at(worstX, worstY).r, worstWant, worstRow);
        return worst <= 4 && worstRow <= 0.8 && count > kW * kH / 4;
    };
    {   // 6. Yarık: yarığın ardındaki hava aydınlık (huzme), duvarın gölgesi
        // karanlık; duvara bakan ışın yalnız yarığın düzleminden (x = ±1)
        // çıkana kadar saçar.
        Scene scene("hacimsel yarık");
        setup(scene, 0.05f, 0.f);
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, true);
        blackWall(scene, { -25.5f, 0.f, -10.5f }, { 49.f, 100.f, 1.f });   // x ≤ −1
        blackWall(scene, { 25.5f, 0.f, -10.5f }, { 49.f, 100.f, 1.f });    // x ≥ 1
        const Image image = shot(scene);
        const double wantGap = displayValue(4.0 / fourPi * expFog(0.05, 60.0));
        std::printf("    yarık: merkez %d (beklenen %.1f)\n", image.at(c, c).r, wantGap);
        CHECK(std::abs(image.at(c, c).r - wantGap) <= 3, "yarıktan bakan ışın baştan sona aydınlık");
        CHECK(slotScan(scene, image, false, 0, "yarık"), "duvara bakan ışın gölgeye girdiği yerde saçmayı keser");

        // 6b. Aynı sahneye zemin: yüzey ışına çok eğik (sıyırarak bakılır);
        // titreşim bulanıklıkla yine tümüyle söner.
        blackWall(scene, { 0.f, -0.5f, -20.f }, { 200.f, 1.f, 200.f });
        const Image floor = shot(scene);
        CHECK(slotScan(scene, floor, true, kH / 2 + 2, "eğik zemin"),
              "eğik zeminde her piksel analitik değerinde (desen kalmaz)");
    }
    {   // 7. İnce direk gökyüzünün önünde: direğin pikselleri kendi (kısa)
        // ışınının değerini alır; seyrek sonuç büyütülürken gök sızmaz.
        Scene scene("hacimsel direk");
        setup(scene, 0.05f, 0.f);
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, false);
        blackWall(scene, { 0.f, 1.f, 3.f }, { 0.3f, 8.f, 0.3f });   // ön yüzü 1.85 m'de
        const Image image = shot(scene);
        const double wantPole = displayValue(4.0 / fourPi * expFog(0.05, 1.85));
        const double wantSky = displayValue(4.0 / fourPi * expFog(0.05, 60.0));
        // Direğin ön yüzünün kenarları (x = ±0.15, z = 3.15) ekranda: merkezi bu
        // aralıkta olan pikseller direktir, kenara bitişik pikseller de denenir.
        Renderer3D::View view;
        Renderer3D::cameraView(scene, static_cast<float>(kW) / kH, view);
        auto screenX = [&](float x) {
            const glm::vec4 p = view.viewProj() * glm::vec4(x, 1.f, 3.15f, 1.f);
            return (p.x / p.w * 0.5f + 0.5f) * static_cast<float>(kW);
        };
        const int left = static_cast<int>(std::ceil(screenX(-0.15f) - 0.5f));
        const int right = static_cast<int>(std::floor(screenX(0.15f) - 0.5f));
        int worstPole = 0, worstSky = 0;
        for (int y = 30; y < 66; ++y) {
            for (int x = left; x <= right; ++x)
                worstPole = std::max(worstPole, static_cast<int>(std::abs(image.at(x, y).r - wantPole)));
            for (int d = 1; d <= 4; ++d)
                for (const int x : { left - d, right + d })
                    worstSky = std::max(worstSky, static_cast<int>(std::abs(image.at(x, y).r - wantSky)));
        }
        std::printf("    direk: %d..%d px, direkte en büyük sapma %d (beklenen %.1f), yanında %d (%.1f)\n", left, right,
                    worstPole, wantPole, worstSky, wantSky);
        CHECK(right - left >= 10 && right - left <= 16, "direk görüntüde beklenen genişlikte");
        CHECK(worstPole <= 4, "direğin her pikseli kendi ışınının değerinde (gök sızmaz)");
        CHECK(worstSky <= 4, "direğin yanındaki gök kararmaz");
    }
    {   // 8. Saydam arka plan: örtülmeyen yere ışık eklenmez (2D görünür); duvarın
        // pikselleri saçılmış ışığı alır; yarı saydam camın ardındaki ışık örtüsü
        // kadar (ton eşleme örtüye bölünce büyümez).
        Scene scene("hacimsel saydam");
        setup(scene, 0.05f, 0.f);
        scene.settings().environment3D.background = Background3D::Transparent;
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, false);
        blackWall(scene, { 0.f, -40.f, -15.5f }, { 200.f, 80.f, 1.f });   // alt yarı (y ≤ 0)
        Entity glass = blackWall(scene, { -2.f, 2.6f, -2.f }, { 1.5f, 1.5f, 0.1f });   // sol üstte
        glass.getComponent<MeshRendererComponent>().color.a = 0.5f;
        const Image image = shot(scene, { 0.f, 1.f, 0.f, 1.f });
        const PixelRay ray = pixelRay(scene, c, 80);
        const double want = displayValue(4.0 / fourPi * expFog(0.05, (ray.origin.z + 15.0) / -ray.dir.z));
        const glm::ivec2 g = projectScene(scene, { -2.f, 2.6f, -1.9f });
        const double wantGlass = 0.5 * displayValue(4.0 / fourPi * expFog(0.05, 60.0));
        const Rgba sky = image.at(c, 6), wall = image.at(c, 80), behind = image.at(g.x, g.y);
        std::printf("    saydam: gök (%d,%d,%d), duvar (%d,%d,%d) beklenen %.1f, cam (%d,%d,%d) beklenen r %.1f\n",
                    sky.r, sky.g, sky.b, wall.r, wall.g, wall.b, want, behind.r, behind.g, behind.b, wantGlass);
        CHECK(sky.r == 0 && sky.g == 255 && sky.b == 0, "saydam arka plana ışık eklenmez");
        CHECK(std::abs(wall.r - want) <= 3 && wall.r == wall.g, "örtülen yere ışık eklenir");
        CHECK(std::abs(behind.r - wantGlass) <= 3 && std::abs(behind.g - (127.5 + wantGlass)) <= 3,
              "yarı saydam camda ışık örtüsü kadar eklenir");
    }
    {   // 9. Ortografik kamera: ışınlar paralel, yakın düzlemden yürünür.
        Scene scene("hacimsel ortografik");
        setup(scene, 0.05f, 0.f);
        for (auto e : scene.getRegistry().view<Camera3DComponent>())
            scene.getRegistry().get<Camera3DComponent>(e).projection = Projection3D::Orthographic;
        addSun(scene, { 0.f, 180.f, 0.f }, 4.f, false);
        const Image image = shot(scene);
        // Sis kameranın konumuna uzaklıkla artar: ışın yakın düzlemdeki
        // noktasından başlar (köşede kameradan ~7 m ötede).
        auto want = [&](int x, int y) {
            const PixelRay ray = pixelRay(scene, x, y);
            const glm::vec3 start = ray.origin - glm::vec3(0.f, 1.f, 5.f);
            return displayValue(4.0 / fourPi *
                                (std::exp(-0.05 * glm::length(start)) - std::exp(-0.05 * glm::length(start + ray.dir * 60.f))));
        };
        std::printf("    ortografik: merkez %d (beklenen %.1f), köşe %d (beklenen %.1f)\n", image.at(c, c).r, want(c, c),
                    image.at(3, 4).r, want(3, 4));
        CHECK(std::abs(image.at(c, c).r - want(c, c)) <= 3 && std::abs(image.at(3, 4).r - want(3, 4)) <= 3,
              "ortografik kamerada analitik değer");
    }
    {   // 11. Yandan güneş: duvardaki pencereden (−22 ≤ z ≤ −18) geçen ışık
        // bakış yönünü dik keser; ışının uzak kısmı kameradan uzak kademelerde.
        Scene scene("hacimsel yan güneş");
        setup(scene, 0.05f, 0.f);
        scene.settings().environment3D.volumetricDistance = 30.f;
        Entity sun = addSun(scene, { 0.f, -90.f, 0.f }, 4.f, true);
        blackWall(scene, { -3.5f, 0.f, -61.f }, { 1.f, 100.f, 78.f });   // z ≤ −22
        blackWall(scene, { -3.5f, 0.f, 31.f }, { 1.f, 100.f, 98.f });    // z ≥ −18
        const Image image = shot(scene);
        const glm::vec3 toSun = glm::normalize(glm::vec3(sun.getComponent<TransformComponent>().getMatrix()[2]));
        int worst = 0, count = 0;
        for (int y = 6; y < kH - 6; y += 6)
            for (int x = c; x < kW - 4; x += 4) {   // sağ yarı: duvara çarpmaz
                const PixelRay ray = pixelRay(scene, x, y);
                const double near = 23.0 / -ray.dir.z, far = std::min(27.0 / -ray.dir.z, 30.0);
                const double scatter = near < far ? std::exp(-0.05 * near) - std::exp(-0.05 * far) : 0.0;
                const double want = displayValue(4.0 / fourPi * scatter);
                worst = std::max(worst, static_cast<int>(std::lround(std::abs(image.at(x, y).r - want))));
                ++count;
            }
        const PixelRay ray = pixelRay(scene, c, c);
        const double want = displayValue(4.0 / fourPi * (std::exp(-0.05 * 23.0 / -ray.dir.z) - std::exp(-0.05 * 27.0 / -ray.dir.z)));
        std::printf("    yan güneş: güneş yönü (%.2f, %.2f, %.2f), merkez %d (beklenen %.1f), %d pikselde en büyük sapma %d\n",
                    toSun.x, toSun.y, toSun.z, image.at(c, c).r, want, count, worst);
        CHECK(std::abs(toSun.x + 1.f) < 1e-3f, "güneş −x'ten gelir");
        CHECK(std::abs(image.at(c, c).r - want) <= 3 && worst <= 3, "pencereden geçen huzme uzak kademelerde de analitik");

        // Gölgedeki havanın önünde direk: direğin ışını hiç saçmaz, yanındaki
        // gök huzmeyi görür. Uzun ışının sonucu kısa ışına taşınamaz (huzme
        // kısa ışının ötesinde); uzunluğu farklı komşular karışmamalı.
        blackWall(scene, { 0.f, 1.f, 3.f }, { 0.3f, 8.f, 0.3f });   // ön yüzü 1.85 m'de
        const Image pole = shot(scene);
        Renderer3D::View view;
        Renderer3D::cameraView(scene, static_cast<float>(kW) / kH, view);
        auto screenX = [&](float x) {
            const glm::vec4 p = view.viewProj() * glm::vec4(x, 1.f, 3.15f, 1.f);
            return (p.x / p.w * 0.5f + 0.5f) * static_cast<float>(kW);
        };
        const int left = static_cast<int>(std::ceil(screenX(-0.15f) - 0.5f));
        const int right = static_cast<int>(std::floor(screenX(0.15f) - 0.5f));
        int worstPole = 0, worstSky = 0;
        for (int y = 30; y < 66; ++y) {
            for (int x = left; x <= right; ++x) worstPole = std::max(worstPole, static_cast<int>(pole.at(x, y).r));
            for (int d = 1; d <= 4; ++d)
                for (const int x : { left - d, right + d }) {
                    const PixelRay r = pixelRay(scene, x, y);
                    const double expected =
                        displayValue(4.0 / fourPi * (std::exp(-0.05 * 23.0 / -r.dir.z) - std::exp(-0.05 * 27.0 / -r.dir.z)));
                    worstSky = std::max(worstSky, static_cast<int>(std::lround(std::abs(pole.at(x, y).r - expected))));
                }
        }
        std::printf("    yan güneş direği: direkte en büyük %d (beklenen 0), yanındaki gökte sapma %d\n", worstPole, worstSky);
        // Direğin yanında bulanıklık çekirdeği yarım kalır, titreme tam sönmez
        // (ölçülen 3); karışma 10'dan büyük sapma verir.
        CHECK(worstPole <= 3 && worstSky <= 5, "gölgedeki direğe huzme sızmaz, yanındaki gök kararmaz");
    }
    {   // 10. Güneş yoksa (yalnız nokta ışık) hacimsel ışık çizilmez.
        Scene scene("hacimsel güneşsiz");
        setup(scene, 0.05f, 0.f);
        addLocalLight(scene, LightType3D::Point, { 0.f, 1.f, 0.f }, glm::vec3(0.f), 4.f, false);
        shot(scene);
        CHECK(!Renderer3D::lastStats().volumetric, "güneş yoksa hacimsel ışık yok");
    }
}

// ── TAA (zamansal kenar yumuşatma) ───────────────────────────────────────────
//  Ortografik kamera, 96 piksel = 4,8 m (piksel 5 cm); siyah boşlukta ışıksız
//  beyaz kareler: her pikselin rengi bilinir. Yakınsamış görüntü 4 × 4 süper
//  örneklemeli kaynağa yakın olmalı; hareket eden kare iz bırakmamalı ve
//  kenarı durağan kadar yumuşak kalmalı; görüşler birbirinin geçmişini
//  çekmemeli; çizgiler titrememeli.

// Kaynak: 4 kat büyük çizimin doğrusal ışıkta 4 × 4 ortalaması (ekran 2.2 üssü).
Image supersampled(const std::vector<unsigned char>& big, int bigWidth) {
    Image out;
    out.w = kW;
    out.h = kH;
    out.pixels.assign(static_cast<size_t>(kW) * kH * 4, 255);
    const int f = bigWidth / kW;
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
            for (int c = 0; c < 3; ++c) {
                double sum = 0.0;
                for (int j = 0; j < f; ++j)
                    for (int i = 0; i < f; ++i)
                        sum += std::pow(big[(static_cast<size_t>(y * f + j) * bigWidth + x * f + i) * 4 + c] / 255.0, 2.2);
                out.pixels[(static_cast<size_t>(y) * kW + x) * 4 + c] =
                    static_cast<unsigned char>(std::lround(255.0 * std::pow(sum / (f * f), 1.0 / 2.2)));
            }
    return out;
}

// Kaynağa göre bölgeler: kenar (kaynakta ara değer) pikselleri ve 5 × 5
// komşuluğu tümüyle dolu/boş pikseller (yalnız beyaz-siyah sahneler).
struct TemporalError {
    double edge = 0.0;      // kenar piksellerinde ortalama mutlak fark
    int    edgeWorst = 0;   // kenarda en büyük fark
    int    flat = 0;        // düz bölgelerde en büyük fark
    int    ghost = 0;       // siyah düz bölgede en büyük değer (iz; tam 0 beklenir)
    int    edgePixels = 0;
};

TemporalError temporalError(const Image& image, const Image& reference, int channel = 0) {
    TemporalError e;
    double sum = 0.0;
    auto value = [channel](const Rgba& p) { return channel == 1 ? p.g : channel == 2 ? p.b : p.r; };
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const int r = value(reference.at(x, y));
            const int d = std::abs(value(image.at(x, y)) - r);
            if (r > 8 && r < 247) {
                sum += d;
                e.edgeWorst = std::max(e.edgeWorst, d);
                ++e.edgePixels;
                continue;
            }
            bool flat = true;
            for (int j = -2; j <= 2 && flat; ++j)
                for (int i = -2; i <= 2 && flat; ++i) flat = value(reference.at(x + i, y + j)) == r;
            if (flat) {
                e.flat = std::max(e.flat, d);
                if (r == 0) e.ghost = std::max(e.ghost, d);
            }
        }
    e.edge = e.edgePixels ? sum / e.edgePixels : 0.0;
    return e;
}

void temporalChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: TAA (zamansal kenar yumuşatma)");
    Framebuffer target, big;
    CHECK(target.create(kW, kH), "sahne hedefi");
    CHECK(big.create(kW * 4, kH * 4), "4 kat büyük hedef (süper örnekleme kaynağı)");
    GraphicsDevice& dev = *window.getDevice();
    const bool screen = dev.supportsScreenPasses3D();
    int failedFrames = 0;
    glm::vec4 background{ 0.f, 0.f, 0.f, 1.f };   // 2D katmanı (hedefin temizlendiği renk)
    // Bir kare çizer; out verilirse hedefi okur. Döngülerde her karenin
    // CHECK'i yerine başarısızlar sayılır (bölüm sonunda tek CHECK).
    auto frame = [&](Framebuffer& fb, Scene& scene, const Renderer3D::Options& options, Image* out,
                     std::vector<unsigned char>* raw = nullptr) {
        if (!window.beginFrame(false)) {
            ++failedFrames;
            return;
        }
        fb.bind();
        Renderer2D::clear(background.r, background.g, background.b, background.a);
        if (!Renderer3D::render(scene, options)) ++failedFrames;
        fb.unbind();
        window.endFrame();
        int w = 0, h = 0;
        std::vector<unsigned char> pixels;
        if ((out || raw) && !dev.readRenderTarget(fb.getHandle(), pixels, w, h)) ++failedFrames;
        if (out) {
            out->pixels = pixels;
            out->w = w;
            out->h = h;
        }
        if (raw) *raw = std::move(pixels);
    };
    auto setup = [](Scene& scene) {
        plainEnvironment(scene);
        scene.settings().environment3D.antialias = Antialias3D::TAA;
        Entity cam = addCamera(scene, { 0.f, 0.f, 10.f });
        auto& camera = cam.getComponent<Camera3DComponent>();
        camera.projection = Projection3D::Orthographic;
        camera.orthoSize = 4.8f;
        return cam;
    };
    auto makeSquare = [](Entity e, const glm::vec3& position, float size, float angle) {
        auto& mr = e.addComponent<MeshRendererComponent>();
        mr.primitive = PrimitiveShape::Cube;
        mr.color = { 1.f, 1.f, 1.f, 1.f };
        mr.unlit = true;
        auto& t = e.getComponent<TransformComponent>();
        t.position = position;
        t.scale = { size, size, 0.1f };
        t.rotation = { 0.f, 0.f, angle };
        return e;
    };
    auto square = [&](Scene& scene, const glm::vec3& position, float size, float angle) {
        return makeSquare(scene.createEntity("Kare"), position, size, angle);
    };
    // Durağan sahnenin yakınsamış görüntüsü (geçmiş sıfırdan, 40 kare).
    auto converge = [&](Scene& scene, const Renderer3D::Options& options) {
        Renderer3D::resetTemporal();
        Image image;
        for (int i = 0; i < 40; ++i) frame(target, scene, options, nullptr);
        frame(target, scene, options, &image);
        return image;
    };
    auto reference = [&](Scene& scene) {
        Environment3DSettings& env = scene.settings().environment3D;
        const Antialias3D saved = env.antialias;
        env.antialias = Antialias3D::None;
        std::vector<unsigned char> raw;
        frame(big, scene, Renderer3D::Options{}, nullptr, &raw);
        env.antialias = saved;
        return raw.size() == static_cast<size_t>(kW) * kH * 64 ? supersampled(raw, kW * 4) : Image{};
    };
    const Renderer3D::Options game;

    {   // 1. Durağan: ilk kare geçmişsiz; yakınsamış görüntü süper örneklemeye yakın, düz bölgeler birebir.
        Scene scene("TAA durağan");
        setup(scene);
        square(scene, { 0.2f, -0.1f, 0.f }, 2.6f, 23.f);
        Image first, aliased;
        Renderer3D::resetTemporal();
        frame(target, scene, game, &first);
        const Renderer3D::Stats firstStats = Renderer3D::lastStats();
        Image converged;
        for (int i = 0; i < 40; ++i) frame(target, scene, game, nullptr);
        frame(target, scene, game, &converged);
        const Renderer3D::Stats stats = Renderer3D::lastStats();
        Image next;
        frame(target, scene, game, &next);
        // 16 kare daha: pikselin değer aralığı ve ardışık karelerin farkı.
        std::vector<Image> sequence(17);
        sequence[0] = next;
        for (int i = 1; i <= 16; ++i) frame(target, scene, game, &sequence[i]);
        int stable = 0, widest = 0;
        double change = 0.0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                int lo = 255, hi = 0;
                for (int i = 0; i <= 16; ++i) {
                    const int v = sequence[i].at(x, y).r;
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                    if (i > 0) change += std::abs(v - static_cast<int>(sequence[i - 1].at(x, y).r));
                }
                stable += hi - lo < 4;
                widest = std::max(widest, hi - lo);
            }
        change /= 16.0 * kW * kH;
        scene.settings().environment3D.antialias = Antialias3D::None;
        frame(target, scene, game, &aliased);
        scene.settings().environment3D.antialias = Antialias3D::TAA;
        const Image truth = reference(scene);
        CHECK(truth.valid() && converged.valid() && first.valid(), "görüntüler okundu");
        if (truth.valid()) shots.push_back(truth);
        if (converged.valid()) shots.push_back(converged);
        CHECK(firstStats.temporal == screen && stats.temporal == screen && stats.hdr == screen,
              "TAA uygulandı (HDR hattında; ilk karede de)");
        CHECK(!stats.antialiased, "TAA'da FXAA yok");
        CHECK(firstStats.moving == 0 && stats.moving == 0, "durağan sahnede hareket eden yok");
        if (screen && truth.valid()) {
            const TemporalError none = temporalError(aliased, truth);
            const TemporalError taa = temporalError(converged, truth);
            const TemporalError start = temporalError(first, truth);
            std::printf("    kenar (%d piksel) ort. sapma: TAA'sız %.1f, ilk kare %.1f, yakınsamış %.1f (en büyük %d); "
                        "düz bölge %d / %d\n",
                        taa.edgePixels, none.edge, start.edge, taa.edge, taa.edgeWorst, start.flat, taa.flat);
            std::printf("    16 karede: piksel başına ort. değişim %.3f, 4'ten az oynayan %%%.1f, en geniş aralık %d\n",
                        change, 100.0 * stable / (kW * kH), widest);
            CHECK(start.flat <= 1 && taa.flat <= 1, "düz bölgeler birikimde değişmez (renk kaybı ya da sızma yok)");
            // Titreme işareti ters olsaydı süzgeç yanlış komşuları ağırlıklandırırdı:
            // ilk kare TAA'sızın ~%49'u kadar sapar (doğrusu ~%36), titreme ~3 kat.
            CHECK(start.edge < none.edge * 0.42, "ilk kare titremeye göre süzülür (geçmişsiz de yumuşak)");
            CHECK(taa.edge < none.edge * 0.35, "yakınsamış kenarlar süper örneklemeye yakın");
            // Piksel altı ayrıntı (dönük karenin köşe ucu) bazı titreme
            // konumlarında hiç örneklenmez: komşuluk kutusu çöker, geçmiş
            // kırpılır (komşuluk kırpmalı TAA'nın bilinen sınırı). Ölçülen en
            // geniş aralık 35; bütüne bakılır.
            CHECK(change < 0.15 && stable >= kW * kH * 97 / 100, "yakınsamış görüntü karelerde titremez");
        }
    }

    if (screen) {
        Scene scene("TAAU");
        setup(scene);
        Entity object = square(scene, { -0.7f, -0.1f, 0.f }, 1.6f, 23.f);
        auto& env = scene.settings().environment3D;
        const Image truth = reference(scene);
        env.temporalScale = 73;
        const Image scaled = converge(scene, game);
        const auto stats = Renderer3D::lastStats();
        CHECK(scaled.valid() && stats.temporalUpscale && stats.renderWidth == 70 && stats.renderHeight == 70 &&
              stats.outputWidth == kW && stats.outputHeight == kH, "TAAU 70×70 girdiden 96×96 çıktı üretir");
        const auto error = temporalError(scaled, truth);
        std::printf("    TAAU %%73 kenar hata %.2f, düz bölge %d\n", error.edge, error.flat);
        CHECK(error.edgePixels > 40 && error.edge < 40.0 && error.flat <= 2, "TAAU süper örneklenmiş referansa yakın");
        env.temporalSharpness = 0.8f;
        const Image sharper = converge(scene, game);
        CHECK(maxDifference(scaled, sharper) > 1, "keskinlik ayarı kenarlara uygulanır");
        CHECK(temporalError(sharper, truth).flat <= 2, "keskinlik düz yüzeylerde rengi korur");
        if (sharper.valid()) shots.push_back(sharper);
        // Geri besleme yalnız keskinleştirilmemiş HDR geçmişinden yapılır.
        env.temporalSharpness = 0.f;
        Image after;
        frame(target, scene, game, &after);
        converge(scene, game);
        Image noSharpen;
        frame(target, scene, game, &noSharpen);
        CHECK(maxDifference(after, noSharpen) == 0, "keskinlik geçmişte birikmez");
        object.getComponent<TransformComponent>().position.x = 1.2f;
        env.temporalScale = 50;
        Image moved;
        frame(target, scene, game, &moved);
        CHECK(Renderer3D::lastStats().moving == 1 && Renderer3D::lastStats().renderWidth == kW / 2,
              "iç boy değiştiğinde hareket bilgisi korunur");
        checkColor(moved, 32, kH / 2, 0, 0, 0, "eski konumda hayalet görüntü yok", 1);
        checkColor(moved, 72, kH / 2, 255, 255, 255, "yeni konum dolu", 1);
        Framebuffer odd;
        CHECK(odd.create(131, 89), "TAAU tek sayılı hedef");
        env.temporalScale = 67;
        frame(odd, scene, game, &moved);
        CHECK(moved.w == 131 && moved.h == 89 && Renderer3D::lastStats().renderWidth == 88 &&
              Renderer3D::lastStats().renderHeight == 60, "TAAU kesirli oran ve tek sayılı boyları korur");
        odd.destroy();
        env.antialias = Antialias3D::FXAA;
        frame(target, scene, game, nullptr);
        CHECK(Renderer3D::lastStats().renderWidth == kW && !Renderer3D::lastStats().temporalUpscale,
              "TAA kapalıyken ölçek doğal boyda");
    }

    {   // 2. Hareket: kare her karede 2 piksel sağa kayar; iz bırakmaz, kenarı durağanınki kadar yumuşak.
        Scene scene("TAA hareket");
        setup(scene);
        Entity e = square(scene, { -1.4f, 0.1f, 0.f }, 1.6f, 23.f);
        Renderer3D::resetTemporal();
        int moving = 0;
        Image moved;
        for (int i = 0; i <= 24; ++i) {
            e.getComponent<TransformComponent>().position.x = -1.4f + 0.1f * static_cast<float>(i);
            frame(target, scene, game, i == 24 ? &moved : nullptr);
            moving += Renderer3D::lastStats().moving;
        }
        Scene still("TAA hareketsiz");
        setup(still);
        square(still, { 1.f, 0.1f, 0.f }, 1.6f, 23.f);
        const Image rest = converge(still, game);
        const Image truth = reference(still);
        if (moved.valid()) shots.push_back(moved);
        std::printf("    hareket eden çizim sayısı (24 karede): %d\n", moving);
        CHECK(moving == 24 * (screen ? 1 : 0), "her karede hareket eden kare sayıldı (ilk kare geçmişsiz)");
        if (screen && truth.valid()) {
            const TemporalError motion = temporalError(moved, truth);
            const TemporalError resting = temporalError(rest, truth);
            std::printf("    hareketli kenar ort. sapma %.1f (en büyük %d), durağan %.1f; düz bölge %d\n", motion.edge,
                        motion.edgeWorst, resting.edge, motion.flat);
            // Siyah düz bölge tam 0 olmalı: doğrusal 1e-5'lik kalıntı bile ekranın
            // 2.2 üssünde 1-2 birimlik iz olur.
            CHECK(motion.ghost == 0 && motion.flat <= 1, "kare iz bırakmaz, içine arka plan sızmaz");
            CHECK(motion.edge <= resting.edge + 8.0, "hareketli kenar durağan kadar doğru (hız doğru)");
        }
    }

    {   // 2b. Kesirli hız (kare başına 1,37 piksel): geçmiş her karede yeniden örneklenir; kenar bulanıklaşmaz.
        Scene scene("TAA kesirli hareket");
        setup(scene);
        Entity e = square(scene, { -1.2f, -0.2f, 0.f }, 1.6f, 23.f);
        Renderer3D::resetTemporal();
        Image moved;
        const float step = 1.37f * 0.05f;
        for (int i = 0; i <= 30; ++i) {
            e.getComponent<TransformComponent>().position.x = -1.2f + step * static_cast<float>(i);
            frame(target, scene, game, i == 30 ? &moved : nullptr);
        }
        Scene still("TAA kesirli hareketsiz");
        setup(still);
        square(still, { -1.2f + step * 30.f, -0.2f, 0.f }, 1.6f, 23.f);
        const Image rest = converge(still, game);
        const Image truth = reference(still);
        if (screen && truth.valid()) {
            const TemporalError motion = temporalError(moved, truth);
            const TemporalError resting = temporalError(rest, truth);
            std::printf("    kesirli hızda kenar ort. sapma %.1f (en büyük %d), durağan %.1f; düz bölge %d\n", motion.edge,
                        motion.edgeWorst, resting.edge, motion.flat);
            CHECK(motion.ghost == 0 && motion.flat <= 1, "kesirli hızda iz yok");
            CHECK(motion.edge <= resting.edge + 12.0, "kesirli hızda kenar durağana yakın (Catmull-Rom geçmiş)");
        }
    }

    {   // 3. Kamera hareketi: kamera her karede 2 piksel sağa; ona bağlı kare ekranda durur, dünyadaki kare sola kayar.
        Scene scene("TAA kamera");
        Entity cam = setup(scene);
        makeSquare(scene.createChild(cam.getHandle(), "Bağlı"), { -1.2f, 1.1f, -4.f }, 1.2f, 31.f);
        square(scene, { 0.4f, -1.f, 0.f }, 1.6f, 17.f);
        auto& camPos = cam.getComponent<TransformComponent>().position;
        Renderer3D::resetTemporal();
        int moving = 0;
        Image moved;
        for (int i = 0; i <= 24; ++i) {
            camPos.x = -1.2f + 0.1f * static_cast<float>(i);
            frame(target, scene, game, i == 24 ? &moved : nullptr);
            moving += Renderer3D::lastStats().moving;
        }
        const Image rest = converge(scene, game);   // kamera son konumunda durur
        const Image truth = reference(scene);
        if (moved.valid()) shots.push_back(moved);
        CHECK(moving == 24 * (screen ? 1 : 0), "kameraya bağlı kare dünyada hareket eden sayılır");
        if (screen && truth.valid()) {
            const TemporalError motion = temporalError(moved, truth);
            const TemporalError resting = temporalError(rest, truth);
            std::printf("    kamera hareketinde kenar ort. sapma %.1f (en büyük %d), durağan %.1f; düz bölge %d\n",
                        motion.edge, motion.edgeWorst, resting.edge, motion.flat);
            CHECK(motion.ghost == 0 && motion.flat <= 1, "kamera hareketinde iz yok");
            CHECK(motion.edge <= resting.edge + 8.0, "kameraya bağlı ve dünyadaki kare doğru taşınır");
        }
    }

    {   // 4. İki görüş sırayla (editörün sahne ve oyun görünümü gibi): her biri kendi geçmişini taşır.
        Scene scene("TAA iki görüş");
        Entity cam = setup(scene);
        square(scene, { 0.f, 0.f, 0.f }, 2.f, 11.f);
        const Renderer3D::View editorView = Renderer3D::makeView(
            glm::translate(glm::mat4(1.f), glm::vec3(0.55f, 0.3f, 10.f)), cam.getComponent<Camera3DComponent>(), 1.f);
        Renderer3D::Options editor;
        editor.view = &editorView;
        editor.exposureView = 21;
        Image alone, together, gameImage;
        Renderer3D::resetTemporal();
        for (int i = 0; i < 12; ++i) frame(target, scene, editor, i == 11 ? &alone : nullptr);
        Renderer3D::resetTemporal();
        for (int i = 0; i < 12; ++i) {
            frame(target, scene, editor, i == 11 ? &together : nullptr);
            frame(target, scene, game, i == 11 ? &gameImage : nullptr);
        }
        std::printf("    sırayla çizilen görüş ↔ tek başına: %d\n", maxDifference(alone, together));
        CHECK(alone.valid() && maxDifference(alone, together) == 0, "görüşler birbirinin geçmişini çekmez");
        CHECK(maxDifference(alone, gameImage) > 100, "iki görüş farklı yerden bakıyor");
    }

    {   // 5. Çizgiler TAA'dan sonra ve titremesiz: ardışık karelerde birebir, TAA'sız çizimle aynı.
        Scene scene("TAA çizgiler");
        setup(scene);
        scene.settings().environment3D.temporalScale = 60;
        square(scene, { 0.f, -1.f, 0.f }, 1.4f, 0.f);
        const std::uint32_t red = packRGBA8(glm::vec4(1.f, 0.f, 0.f, 1.f));
        const LineVertex3D overlay[] = { { { -2.f, 1.23f, 0.f }, red }, { { 2.f, 1.71f, 0.f }, red } };
        Renderer3D::Options options;
        options.overlayLines = overlay;
        options.overlayLineCount = 2;
        Image a, b, plain;
        for (int i = 0; i < 6; ++i) frame(target, scene, options, nullptr);
        frame(target, scene, options, &a);
        CHECK(Renderer3D::lastStats().renderWidth == kW, "editör çizgileri ile tam boyda çizilir");
        frame(target, scene, options, &b);
        scene.settings().environment3D.antialias = Antialias3D::None;
        frame(target, scene, options, &plain);
        int lineDiff = 0, linePixels = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                if (isRed(plain.at(x, y))) {
                    ++linePixels;
                    lineDiff = std::max({ lineDiff, std::abs(a.at(x, y).r - plain.at(x, y).r),
                                          std::abs(a.at(x, y).g - plain.at(x, y).g),
                                          std::abs(b.at(x, y).r - a.at(x, y).r), std::abs(b.at(x, y).g - a.at(x, y).g) });
                }
        std::printf("    çizgi: %d piksel, en büyük fark %d\n", linePixels, lineDiff);
        CHECK(linePixels > 60 && lineDiff == 0, "çizgiler titremesiz (TAA'sız çizimle birebir)");
    }

    {   // 6. Boy değişimi: geçmiş yeni boyda sıfırdan başlar (eski boyun geçmişi okunmaz).
        Scene scene("TAA boy");
        setup(scene);
        square(scene, { 0.1f, 0.2f, 0.f }, 2.2f, 37.f);
        Renderer3D::resetTemporal();
        for (int i = 0; i < 6; ++i) frame(target, scene, game, nullptr);
        frame(big, scene, game, nullptr);
        const bool bigTemporal = Renderer3D::lastStats().temporal;
        Image back;
        frame(target, scene, game, &back);
        const Image truth = reference(scene);
        if (screen && truth.valid()) {
            const TemporalError e = temporalError(back, truth);
            std::printf("    boy değişiminden sonra düz bölge %d\n", e.flat);
            CHECK(bigTemporal && e.flat <= 1, "boy değişince geçmiş sıfırdan, görüntü bozulmaz");
        }
    }
    {   // 7. GPU'da giydirilen model: hız geçişi giydirilmiş köşelerle (önceki model matrisi, aynı poz).
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "crowengine_render3d_taa_skin";
        fs::create_directories(dir);
        const std::string path = (dir / "cubuk.gltf").generic_string();
        std::ofstream(path, std::ios::binary) << SkinnedBar::gltf(0.25f, /*unlitGreen=*/true);
        auto build = [&](Scene& scene, float x) {
            setup(scene);
            Entity bar = scene.createEntity("Çubuk");
            auto& mr = bar.addComponent<MeshRendererComponent>();
            mr.source = MeshSource::Model;
            mr.modelPath = path;
            bar.getComponent<TransformComponent>().position = { x, -1.2f, 0.f };
            auto& anim = bar.addComponent<Animator3DComponent>();
            anim.clip = "Bük";
            anim.playing = false;
            Animation3D::update(scene, 0.f);
            anim.time = 0.5f;   // Uç 45° dönük
            Animation3D::update(scene, 0.f);
            return bar;
        };
        Scene scene("TAA iskelet");
        Entity bar = build(scene, -1.f);
        Renderer3D::resetTemporal();
        Image moved;
        int gpuSkinned = 0;
        for (int i = 0; i <= 24; ++i) {
            bar.getComponent<TransformComponent>().position.x = -1.f + 0.1f * static_cast<float>(i);
            frame(target, scene, game, i == 24 ? &moved : nullptr);
            gpuSkinned += Renderer3D::lastStats().gpuSkinned;
        }
        Scene still("TAA iskelet durağan");
        build(still, 1.4f);
        const Image rest = converge(still, game);
        const Image truth = reference(still);
        if (moved.valid()) shots.push_back(moved);
        std::printf("    giydirilen çizim (25 kare): %d\n", gpuSkinned);
        CHECK(gpuSkinned == 25, "model her karede GPU'da giydirildi");
        if (screen && truth.valid()) {
            const TemporalError motion = temporalError(moved, truth, 1);
            const TemporalError resting = temporalError(rest, truth, 1);
            std::printf("    giydirilmiş model: hareketli kenar ort. sapma %.1f (en büyük %d), durağan %.1f; düz bölge %d\n",
                        motion.edge, motion.edgeWorst, resting.edge, motion.flat);
            CHECK(motion.ghost == 0 && motion.flat <= 1 && motion.edge <= resting.edge + 8.0,
                  "giydirilmiş model doğru taşınır, iz bırakmaz");
        }
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    {   // 8. Saydam arka plan (2D'nin üstüne): boş yer 2D'yi örtmez; kenar 2D ile karışır, koyu saçak yok.
        Scene scene("TAA saydam");
        setup(scene);
        scene.settings().environment3D.background = Background3D::Transparent;
        square(scene, { 0.f, 0.f, 0.f }, 2.4f, 23.f);
        background = { 1.f, 0.f, 0.f, 1.f };   // kırmızı 2D katmanı
        const Image over = converge(scene, game);
        background = { 0.f, 0.f, 0.f, 1.f };
        if (over.valid()) shots.push_back(over);
        int darkest = 255, mixed = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const Rgba p = over.at(x, y);
                darkest = std::min(darkest, p.r);
                mixed += p.g > 8 && p.g < 247;
            }
        std::printf("    saydam arka plan: en koyu kırmızı %d, karışık kenar pikseli %d\n", darkest, mixed);
        checkColor(over, 2, 2, 255, 0, 0, "saydam arka planda TAA boş yeri örtmez", 0);
        checkColor(over, kW / 2, kH / 2, 255, 255, 255, "saydam arka planda kare çizilir", 0);
        // Kırmızı ile beyazın her karışımında kırmızı 255'tir: düşmesi ön-çarpımsız
        // süzmenin koyu saçağı olurdu.
        CHECK(darkest >= 254 && (mixed >= 40 || !screen), "kenar 2D ile karışır, koyu saçak yok");
    }
    {   // 9. Bloom ve göz uyumu TAA'nın çıktısını okur: düz bölgeler FXAA'lı çizimle aynı.
        Scene scene("TAA bloom");
        setup(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.bloom = true;
        env.autoExposure = true;
        env.exposureMin = env.exposureMax = 0.f;   // göz uyumu 0 EV'ye kilitli
        square(scene, { 0.f, 0.f, 0.f }, 2.4f, 23.f);
        const Image taa = converge(scene, game);
        const Renderer3D::Stats stats = Renderer3D::lastStats();
        env.antialias = Antialias3D::FXAA;
        Image fxaa;
        frame(target, scene, game, &fxaa);
        env.antialias = Antialias3D::TAA;
        CHECK(stats.temporal == screen && (stats.bloomLevels > 0) == screen && stats.autoExposure == screen,
              "TAA, bloom ve göz uyumu birlikte çizildi");
        if (screen && fxaa.valid()) {
            const TemporalError e = temporalError(taa, fxaa);
            std::printf("    bloom + göz uyumu: düz bölgede FXAA'lı çizimden en büyük fark %d\n", e.flat);
            CHECK(e.flat <= 3, "TAA bloom'un ve göz uyumunun girdisini değiştirmez (düz bölge)");
        }
    }
    CHECK(failedFrames == 0, "bütün TAA kareleri çizildi ve okundu");
}

// ── Ekran uzayı yansımaları (SSR) ────────────────────────────────────────────
// Ayna zemin (beyaz, metalik, en düşük pürüzlülük: f0 = 1) üstünde ışıksız
// kırmızı küp; ortam ve arka plan siyah: zeminin rengi yalnız yansımadır.
// Doğrusu, küpün zemine göre aynalanmış kopyasıdır: zeminsiz, küp ve
// kopyasıyla çizilen sahnenin kırmızı bölgesiyle piksel piksel karşılaştırılır.
void reflectionChecks(Window& window, std::vector<Image>& shots) {
    TestHarness::section("Sahne: ekran uzayı yansımaları (SSR)");
    Framebuffer target, wide;
    CHECK(target.create(kW, kH), "sahne hedefi");
    CHECK(wide.create(kW + 32, kH), "başka boyda hedef");
    GraphicsDevice& dev = *window.getDevice();
    const bool screen = dev.supportsScreenPasses3D();
    int failedFrames = 0;
    auto frame = [&](Framebuffer& fb, Scene& scene, const Renderer3D::Options& options, Image* out) {
        if (!window.beginFrame(false)) {
            ++failedFrames;
            return;
        }
        fb.bind();
        Renderer2D::clear(0.f, 0.f, 0.f, 1.f);
        if (!Renderer3D::render(scene, options)) ++failedFrames;
        fb.unbind();
        window.endFrame();
        int w = 0, h = 0;
        std::vector<unsigned char> pixels;
        if (out && !dev.readRenderTarget(fb.getHandle(), pixels, w, h)) ++failedFrames;
        if (out) {
            out->pixels = std::move(pixels);
            out->w = w;
            out->h = h;
        }
    };
    const Renderer3D::Options game;
    // Sahne: kamera 1,6 m yükseklikte 14° aşağı bakar; küp zeminde.
    // mirrored: zemin yerine küpün aynalanmış kopyası (doğru görüntü).
    auto build = [](Scene& scene, float roughness, bool mirrored) {
        plainEnvironment(scene);
        Environment3DSettings& env = scene.settings().environment3D;
        env.reflections = true;
        Entity cam = addCamera(scene, { 0.f, 1.6f, 5.f }, { -14.f, 0.f, 0.f });
        Entity cube = addMesh(scene, PrimitiveShape::Cube, { 1.f, 0.f, 0.f, 1.f }, { 0.f, 0.5f, 0.f });
        cube.getComponent<MeshRendererComponent>().unlit = true;
        if (mirrored) {
            Entity image = addMesh(scene, PrimitiveShape::Cube, { 1.f, 0.f, 0.f, 1.f }, { 0.f, -0.5f, 0.f });
            image.getComponent<MeshRendererComponent>().unlit = true;
        } else {
            Entity floor = addMesh(scene, PrimitiveShape::Plane, { 1.f, 1.f, 1.f, 1.f }, { 0.f, 0.f, 0.f });
            auto& mr = floor.getComponent<MeshRendererComponent>();
            mr.metallic = 1.f;
            mr.roughness = roughness;
            floor.getComponent<TransformComponent>().scale = { 30.f, 1.f, 30.f };
        }
        return cam;
    };
    auto red = [](const Image& image, int x, int y) {
        const Rgba p = image.at(x, y);
        return p.r > 128 && p.g < 64 && p.b < 64;
    };
    struct MaskDiff { int truth = 0, missing = 0, extra = 0; };
    auto compare = [&](const Image& image, const Image& truth) {
        MaskDiff d;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const bool t = red(truth, x, y), i = red(image, x, y);
                d.truth += t;
                d.missing += t && !i;
                d.extra += i && !t;
            }
        return d;
    };
    // Aynalanmış küpün bölgesi (doğru görüntüde kırmızı, yansımasızda değil) d piksel genişletilerek.
    auto mirrorRegion = [&](const Image& truth, const Image& plain, int dilate) {
        std::vector<char> region(static_cast<size_t>(kW) * kH, 0);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                if (!red(truth, x, y) || red(plain, x, y)) continue;
                for (int dy = -dilate; dy <= dilate; ++dy)
                    for (int dx = -dilate; dx <= dilate; ++dx) {
                        const int px = x + dx, py = y + dy;
                        if (px >= 0 && py >= 0 && px < kW && py < kH) region[static_cast<size_t>(py) * kW + px] = 1;
                    }
            }
        return region;
    };
    // Sabit görüntünün ikinci karesi: ilki kaynağı yazar.
    auto settled = [&](Scene& scene, const Renderer3D::Options& options, Image& first, Image& second) {
        Renderer3D::resetTemporal();
        frame(target, scene, options, &first);
        const Renderer3D::Stats a = Renderer3D::lastStats();
        frame(target, scene, options, &second);
        return std::make_pair(a, Renderer3D::lastStats());
    };

    Image truth, plain;
    {   // Doğru görüntü ve yansımasız çizim (aynı kamera).
        Scene t("SSR doğru görüntü");
        build(t, 0.04f, true);
        frame(target, t, game, &truth);
        Scene p("SSR kapalı");
        build(p, 0.04f, false);
        p.settings().environment3D.reflections = false;
        frame(target, p, game, &plain);
        CHECK(!Renderer3D::lastStats().reflections, "kapalıyken yansıma izlenmez");
    }
    const std::vector<char> region = mirrorRegion(truth, plain, 0);
    int regionPixels = 0;
    for (char c : region) regionPixels += c;
    std::printf("    aynalanmış küp %d piksel\n", regionPixels);
    CHECK(regionPixels > 120, "aynalanmış küp ekranda");

    {   // 1. Ayna: ilk kare kaynaksız (yansımasızla birebir), ikincisi aynalanmış küple örtüşür.
        Scene scene("SSR ayna");
        build(scene, 0.04f, false);
        Image first, mirror;
        const auto [a, b] = settled(scene, game, first, mirror);
        CHECK(truth.valid() && mirror.valid() && first.valid(), "görüntüler okundu");
        if (mirror.valid()) shots.push_back(mirror);
        CHECK(!a.reflections && b.reflections == screen, "ilk karede kaynak yok, ikincide yansıma izlendi");
        CHECK(a.hdr == screen, "yansıma HDR hattında");
        CHECK(maxDifference(first, plain) == 0, "kaynaksız ilk kare yansımasız çizimle birebir");
        if (screen) {
            const MaskDiff d = compare(mirror, truth);
            int darkest = 255;
            for (int y = 0; y < kH; ++y)
                for (int x = 0; x < kW; ++x)
                    if (region[static_cast<size_t>(y) * kW + x] && red(mirror, x, y))
                        darkest = std::min(darkest, mirror.at(x, y).r);
            // Temas çizgisi: küpün hemen altındaki ilk yansıma satırı (ışın en kısa).
            int contactRow = -1, contactMissing = 0, contactPixels = 0;
            for (int y = 0; y < kH && contactRow < 0; ++y)
                for (int x = 0; x < kW; ++x)
                    if (region[static_cast<size_t>(y) * kW + x]) contactRow = y;
            for (int x = 0; contactRow >= 0 && x < kW; ++x)
                if (region[static_cast<size_t>(contactRow) * kW + x]) {
                    ++contactPixels;
                    contactMissing += !red(mirror, x, contactRow);
                }
            std::printf("    ayna: doğru kırmızı %d piksel, eksik %d, fazla %d; yansımanın en koyu kırmızısı %d; "
                        "temas çizgisinde %d / %d eksik\n",
                        d.truth, d.missing, d.extra, darkest, contactMissing, contactPixels);
            CHECK(d.missing + d.extra <= 20, "yansıma aynalanmış küple örtüşür (uzak kenarda en çok bir satır)");
            CHECK(darkest >= 240, "aynanın yansıttığı renk küpün rengi (f0 = 1)");
            CHECK(contactPixels > 8 && contactMissing == 0, "temas çizgisinde yansıma kesintisiz");
        }
    }

    {   // 2. Çarpmayan ışın: gök/ortam yansıması değişmez (yalnız aynalanmış küpün çevresi farklı).
        Scene on("SSR ortam");
        build(on, 0.04f, false);
        Environment3DSettings& env = on.settings().environment3D;
        env.ambientSky = { 0.15f, 0.35f, 0.7f };
        env.ambientGround = { 0.3f, 0.2f, 0.1f };
        Image first, lit, off;
        settled(on, game, first, lit);
        env.reflections = false;
        frame(target, on, game, &off);
        const std::vector<char> near = mirrorRegion(truth, plain, 3);
        int outside = 0, changed = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                if (near[static_cast<size_t>(y) * kW + x]) continue;
                const Rgba p = lit.at(x, y), q = off.at(x, y);
                const int diff = std::max({ std::abs(p.r - q.r), std::abs(p.g - q.g), std::abs(p.b - q.b) });
                outside = std::max(outside, diff);
                changed += diff > 1;
            }
        std::printf("    ortam: aynalanmış küpün dışında en büyük fark %d (%d piksel)\n", outside, changed);
        CHECK(lit.valid() && off.valid() && outside <= 1, "çarpmayan ışında ortamın yansıması aynen kalır");
    }

    {   // 3. Pürüzlülük: parlakta yansıma bulanıklaşır; sınırın ötesinde yansıma yok.
        Scene glossy("SSR parlak");
        build(glossy, 0.3f, false);
        Image first, blurred;
        settled(glossy, game, first, blurred);
        Scene sharpScene("SSR ayna 2");
        build(sharpScene, 0.04f, false);
        Image firstSharp, sharp;
        settled(sharpScene, game, firstSharp, sharp);
        auto partial = [&](const Image& image) {
            int count = 0;
            for (int y = 0; y < kH; ++y)
                for (int x = 0; x < kW; ++x) {
                    const Rgba p = image.at(x, y);
                    count += !red(plain, x, y) && p.r > 24 && p.r < 200 && p.g < 64;
                }
            return count;
        };
        const int sharpEdge = partial(sharp), glossyEdge = partial(blurred);
        std::printf("    pürüzlülük: yarı kırmızı pikseller ayna %d, pürüzlü (0,3) %d\n", sharpEdge, glossyEdge);
        if (blurred.valid()) shots.push_back(blurred);
        CHECK(screen ? glossyEdge > 2 * sharpEdge + 20 : true, "pürüzlü yüzeyde yansıma bulanık (mip zinciri)");

        Scene rough("SSR pürüzlü");
        build(rough, 0.7f, false);
        Image firstRough, roughImage, roughOff;
        settled(rough, game, firstRough, roughImage);
        rough.settings().environment3D.reflections = false;
        frame(target, rough, game, &roughOff);
        std::printf("    sınırın (0,6) ötesinde (0,7) yansımasızdan fark %d\n", maxDifference(roughImage, roughOff));
        CHECK(roughImage.valid() && maxDifference(roughImage, roughOff) == 0, "pürüzlülük sınırının ötesinde yansıma yok");
    }

    {   // 4. Kamera hareketi: kaynak önceki karenin görüntüsü, çarpma noktası o kareye taşınır
        // (küp ekranda her karede ~5 piksel yana, ~2 piksel aşağı kayar).
        Scene scene("SSR hareket");
        Entity cam = build(scene, 0.04f, false);
        auto& t = cam.getComponent<TransformComponent>();
        Scene truthScene("SSR hareket doğru");
        Entity truthCam = build(truthScene, 0.04f, true);
        Renderer3D::resetTemporal();
        Image moved, movedTruth;
        for (int i = 0; i < 4; ++i) {
            t.position = { -0.5f + 0.35f * static_cast<float>(i), 1.6f, 5.f };
            t.rotation = { -12.5f - 1.f * static_cast<float>(i), 0.f, 0.f };
            frame(target, scene, game, i == 3 ? &moved : nullptr);
        }
        const Renderer3D::Stats stats = Renderer3D::lastStats();
        truthCam.getComponent<TransformComponent>().position = t.position;
        truthCam.getComponent<TransformComponent>().rotation = t.rotation;
        frame(target, truthScene, game, &movedTruth);
        CHECK(stats.reflections == screen, "hareket eden kamerada yansıma izlendi");
        if (screen) {
            const MaskDiff d = compare(moved, movedTruth);
            std::printf("    kamera hareketi: doğru kırmızı %d piksel, eksik %d, fazla %d\n", d.truth, d.missing, d.extra);
            CHECK(d.missing + d.extra <= 28, "kamera hareket ederken yansıma yerinde (önceki kareye taşınarak)");
        }
    }

    {   // 5. Ortografik kamera: derinlik doğrusal (izdüşümün öteki z dönüşümü).
        auto ortho = [](Entity cam) {
            auto& c = cam.getComponent<Camera3DComponent>();
            c.projection = Projection3D::Orthographic;
            c.orthoSize = 4.f;
            auto& t = cam.getComponent<TransformComponent>();
            t.position = { 0.f, 3.f, 6.f };
            t.rotation = { -24.f, 0.f, 0.f };
        };
        Scene scene("SSR ortografik");
        ortho(build(scene, 0.04f, false));
        Scene truthScene("SSR ortografik doğru");
        ortho(build(truthScene, 0.04f, true));
        Image first, image, orthoTruth;
        const auto [a, b] = settled(scene, game, first, image);
        frame(target, truthScene, game, &orthoTruth);
        CHECK(b.reflections == screen, "ortografik kamerada yansıma izlendi");
        if (screen) {
            const MaskDiff d = compare(image, orthoTruth);
            std::printf("    ortografik: doğru kırmızı %d piksel, eksik %d, fazla %d\n", d.truth, d.missing, d.extra);
            CHECK(d.truth > 1000 && d.missing + d.extra <= 24,
                  "ortografikte yansıma aynalanmış küple örtüşür (uzak kenarda en çok bir satır)");
        }
    }

    {   // 6. Pozlama: kaynak pozlanmış renk tutar; yansıma sahne biriminde (pozlamaya bölünür).
        Scene scene("SSR pozlama");
        build(scene, 0.04f, false);
        scene.settings().environment3D.exposure = 2.f;
        auto view = scene.getRegistry().view<MeshRendererComponent>();
        for (auto e : view) {
            auto& mr = view.get<MeshRendererComponent>(e);
            if (!mr.unlit) continue;
            mr.unlit = false;
            mr.color = { 0.f, 0.f, 0.f, 1.f };
            mr.emissive = { 0.25f, 0.f, 0.f };   // sRGB → doğrusal 0,05; × 2 pozlama
        }
        Image first, image;
        settled(scene, game, first, image);
        const glm::ivec2 cubeCenter = projectScene(scene, { 0.f, 0.5f, 0.5f });
        int cubeRed = image.at(cubeCenter.x, cubeCenter.y).r, reflected = 0, count = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                if (region[static_cast<size_t>(y) * kW + x] && image.at(x, y).r > 0) {
                    reflected = std::max(reflected, static_cast<int>(image.at(x, y).r));
                    ++count;
                }
        std::printf("    pozlama 2: küp %d, yansıması %d (%d piksel)\n", cubeRed, reflected, count);
        CHECK(screen ? count > 60 && std::abs(reflected - cubeRed) <= 6 : true,
              "yansıma pozlamadan bağımsız (kaynağın pozlamasına bölünür)");
    }

    {   // 7. İki görüş sırayla: her biri kendi kaynağını taşır.
        Scene scene("SSR iki görüş");
        Entity cam = build(scene, 0.04f, false);
        const Renderer3D::View editorView = Renderer3D::makeView(
            glm::translate(glm::mat4(1.f), glm::vec3(0.8f, 1.2f, 4.5f)) *
                glm::rotate(glm::mat4(1.f), glm::radians(-10.f), glm::vec3(1.f, 0.f, 0.f)),
            cam.getComponent<Camera3DComponent>(), 1.f);
        Renderer3D::Options editor;
        editor.view = &editorView;
        editor.exposureView = 31;
        Image alone, together, gameImage;
        Renderer3D::resetTemporal();
        for (int i = 0; i < 3; ++i) frame(target, scene, editor, i == 2 ? &alone : nullptr);
        Renderer3D::resetTemporal();
        for (int i = 0; i < 3; ++i) {
            frame(target, scene, editor, i == 2 ? &together : nullptr);
            frame(target, scene, game, i == 2 ? &gameImage : nullptr);
        }
        const bool tracedBoth = Renderer3D::lastStats().reflections == screen;
        std::printf("    sırayla çizilen görüş ↔ tek başına: %d\n", maxDifference(alone, together));
        CHECK(alone.valid() && maxDifference(alone, together) == 0, "görüşler birbirinin kaynağını çekmez");
        CHECK(tracedBoth && maxDifference(alone, gameImage) > 100, "iki görüş farklı yerden bakıyor");
    }

    {   // 8. Boy değişimi ve kamera kesmesi: kaynak bir kare yok sayılır, sonra yeniden.
        Scene scene("SSR boy");
        build(scene, 0.04f, false);
        Renderer3D::resetTemporal();
        frame(target, scene, game, nullptr);
        frame(target, scene, game, nullptr);
        const bool before = Renderer3D::lastStats().reflections;
        frame(wide, scene, game, nullptr);
        const bool resized = Renderer3D::lastStats().reflections;
        frame(wide, scene, game, nullptr);
        const bool after = Renderer3D::lastStats().reflections;
        Renderer3D::resetTemporal();
        frame(wide, scene, game, nullptr);
        const bool cut = Renderer3D::lastStats().reflections;
        frame(wide, scene, game, nullptr);
        const bool resumed = Renderer3D::lastStats().reflections;
        CHECK(before == screen && !resized && after == screen, "boy değişince kaynak bir kare yok sayılır");
        CHECK(!cut && resumed == screen, "kamera kesmesinden (resetTemporal) sonra bir kare yansımasız");
    }

    {   // 9. TAA ile: titremeli ızgarada yürür, kaynak TAA'nın çıktısı; yakınsamış görüntü doğruyla örtüşür.
        Scene scene("SSR TAA");
        build(scene, 0.04f, false);
        scene.settings().environment3D.antialias = Antialias3D::TAA;
        Scene truthScene("SSR TAA doğru");
        build(truthScene, 0.04f, true);
        truthScene.settings().environment3D.antialias = Antialias3D::TAA;
        Renderer3D::resetTemporal();
        Image image, taaTruth;
        for (int i = 0; i < 24; ++i) frame(target, scene, game, i == 23 ? &image : nullptr);
        const Renderer3D::Stats stats = Renderer3D::lastStats();
        for (int i = 0; i < 24; ++i) frame(target, truthScene, game, i == 23 ? &taaTruth : nullptr);
        CHECK(stats.temporal == screen && stats.reflections == screen, "TAA ve yansıma birlikte");
        if (screen) {
            const MaskDiff d = compare(image, taaTruth);
            std::printf("    TAA: doğru kırmızı %d piksel, eksik %d, fazla %d\n", d.truth, d.missing, d.extra);
            CHECK(d.missing + d.extra <= 22, "TAA'da yansıma aynalanmış küple örtüşür");
        }
    }

    {   // 10. Saydam arka plan: yansıma zeminde görünür, örtü tam.
        Scene scene("SSR saydam");
        build(scene, 0.04f, false);
        scene.settings().environment3D.background = Background3D::Transparent;
        Image first, image;
        settled(scene, game, first, image);
        int found = 0, opaque = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                if (region[static_cast<size_t>(y) * kW + x]) {
                    found += red(image, x, y);
                    opaque += image.at(x, y).a == 255;
                }
        std::printf("    saydam arka plan: yansıma %d / %d piksel, örtüsü tam %d\n", found, regionPixels, opaque);
        CHECK(screen ? found * 10 >= regionPixels * 9 && opaque == regionPixels : true,
              "saydam arka planda da yansıma (zemin örtüsü tam)");
    }
    {   // 11. Hareketli su yalnızca malzeme normalini değiştirir.
        Scene scene("SSR su");
        build(scene, 0.04f, false);
        auto meshes = scene.getRegistry().view<MeshRendererComponent>();
        for (auto e : meshes) {
            auto& m = meshes.get<MeshRendererComponent>(e);
            if (m.unlit) continue;
            Renderer3D::Options opt;
            Image first, mirror, a, b, repeat, frozen, still, back;
            settled(scene, opt, first, mirror);
            m.waterStrength = 0.1f;
            m.waterLength = 4.f;
            m.waterDirection = 23.f;
            opt.time = 0.3f;
            settled(scene, opt, first, a);
            opt.time = 1.f;
            settled(scene, opt, first, b);
            settled(scene, opt, first, repeat);
            CHECK(a.valid() && b.valid() && maxDifference(b, repeat) == 0,
                  "aynı anda su dalgası ve yansıma tekrarlanır");
            CHECK(!screen || (maxDifference(a, b) > 16 && maxDifference(mirror, b) > 16),
                  "su dalgası yansımanın biçimini zamanla değiştirir");
            m.waterSpeed = 0.f;
            settled(scene, opt, first, frozen);
            opt.time = 83.f;
            settled(scene, opt, first, still);
            CHECK(maxDifference(frozen, still) == 0, "sıfır hızda su zamandan bağımsız");
            m.waterStrength = 0.f;
            settled(scene, opt, first, back);
            CHECK(maxDifference(back, mirror) == 0, "sıfır genlikte asıl malzeme piksel piksel korunur");
            break;
        }
    }
    {   // Dik aynaya bakarken kamera ARKASINDA duran iki küp.
        Scene scene("Işın izleme");
        plainEnvironment(scene);
        auto& env = scene.settings().environment3D;
        env.reflections = true;
        env.ambientOcclusion = false;
        Entity cam = addCamera(scene, { 0.f, 0.f, 3.f });
        Entity mirror = addMesh(scene, PrimitiveShape::Quad, glm::vec4(1.f), { 0.f, 0.f, 0.f });
        mirror.getComponent<TransformComponent>().scale = { 5.f, 5.f, 1.f };
        auto& surface = mirror.getComponent<MeshRendererComponent>();
        surface.roughness = 0.04f;
        surface.metallic = 1.f;
        Entity cube = addMesh(scene, PrimitiveShape::Cube, { 1.f, 0.f, 0.f, 1.f }, { 0.f, 0.f, 5.f });
        cube.getComponent<MeshRendererComponent>().unlit = true;
        Entity other = addMesh(scene, PrimitiveShape::Cube, { 0.f, 0.f, 1.f, 1.f }, { 2.f, 0.f, 5.f });
        other.getComponent<MeshRendererComponent>().unlit = true;
        Image first, ssr, traced, repeat;
        settled(scene, game, first, ssr);
        const int x = kW / 2, y = kH / 2;
        CHECK(ssr.valid() && ssr.at(x, y).r < 8, "ekran yansıması kameranın arkasındaki küpü görmez");
        env.rayTracedReflections = true;
        Renderer3D::resetTemporal();
        frame(target, scene, game, &traced);
        const auto a = Renderer3D::lastStats();
        frame(target, scene, game, &repeat);
        const auto b = Renderer3D::lastStats();
        CHECK(traced.valid() && repeat.valid(), "ışın deneyi okundu");
        if (dev.supportsRayTracingFromRender3D()) {
            std::printf("    RT ayna: SSR=%d ışın=%d, %u nesne / %u geometri, %u yeni\n",
                        ssr.at(x,y).r, traced.at(x,y).r, a.rayTracing.instances, a.rayTracing.geometries, a.rayTracing.built);
            CHECK(a.rayTracedReflections && red(traced, x, y), "ilk karede ekran dışı küpün ışın izli yansıması");
            CHECK(a.rayTracing.instances == 3 && a.rayTracing.geometries == 2 && a.rayTracing.built == 2,
                  "iki küp aynı üçgen hızlandırma yapısını paylaşır");
            CHECK(!b.rayTracing.sceneUpdated && b.rayTracing.built == 0 && maxDifference(traced, repeat) == 0,
                  "durağan sahne yeniden kurulmaz ve yansıma tekrarlanır");
            if (traced.valid()) shots.push_back(traced);
            cam.getComponent<TransformComponent>().position.x = 0.05f;
            frame(target, scene, game, &repeat);
            CHECK(!Renderer3D::lastStats().rayTracing.sceneUpdated && red(repeat, x, y),
                  "kameranın yeri hızlandırma yapısını etkilemez");
            cube.getComponent<MeshRendererComponent>().color = { 0.f, 1.f, 0.f, 1.f };
            frame(target, scene, game, &repeat);
            CHECK(!Renderer3D::lastStats().rayTracing.sceneUpdated && repeat.at(x, y).g > 200 && repeat.at(x, y).r < 8,
                  "yalnız malzeme değişince ayna aynı karede yenilenir");
            cube.getComponent<TransformComponent>().position.x = -2.f;
            frame(target, scene, game, &repeat);
            CHECK(Renderer3D::lastStats().rayTracing.sceneUpdated && Renderer3D::lastStats().rayTracing.built == 0 &&
                  repeat.at(x, y).g < 8, "taşınan küp yalnız üst yapıyı yeniler, eski yansıma kalmaz");
            other.getComponent<TransformComponent>().position.x = 0.f;
            frame(target, scene, game, &repeat);
            CHECK(repeat.at(x, y).b > 200, "ortak geometrinin iki malzemesi birbirine karışmaz");
            // Yeni örnek ve yeni parça: var olan parçaların üçgen verisi (normal,
            // renk) taşınır; ışık alan yüzün yansıması aynı kalır.
            env.ambientSky = { 1.f, 1.f, 1.f };
            other.getComponent<MeshRendererComponent>().unlit = false;
            Image lit, grown;
            frame(target, scene, game, &lit);
            const auto same = [&](const Image& img) {
                const auto p = img.at(x, y), q = lit.at(x, y);
                return std::abs(int(p.r) - int(q.r)) <= 1 && std::abs(int(p.g) - int(q.g)) <= 1 &&
                       std::abs(int(p.b) - int(q.b)) <= 1;
            };
            Entity spare = addMesh(scene, PrimitiveShape::Cube, { 0.f, 1.f, 0.f, 1.f }, { -6.f, -3.f, 5.f });
            frame(target, scene, game, &grown);
            const auto added = Renderer3D::lastStats().rayTracing;
            CHECK(lit.valid() && lit.at(x, y).b > 40 && lit.at(x, y).b < 250 && added.instances == 4 &&
                  added.geometries == 2 && added.built == 0 && added.sceneUpdated && same(grown),
                  "aynı mesh'ten yeni örnek yalnız üst yapıyı kurar");
            Entity ball = addMesh(scene, PrimitiveShape::Sphere, { 1.f, 1.f, 0.f, 1.f }, { -6.f, 3.f, 5.f });
            frame(target, scene, game, &grown);
            const auto part = Renderer3D::lastStats().rayTracing;
            CHECK(part.instances == 5 && part.geometries == 3 && part.built == 1 && same(grown),
                  "yeni parça eklenince var olan parçaların üçgenleri korunur");
            scene.destroyEntity(ball);
            scene.destroyEntity(spare);
            frame(target, scene, game, &grown);
            const auto removed = Renderer3D::lastStats().rayTracing;
            CHECK(removed.instances == 3 && removed.geometries == 2 && removed.built == 0 && same(grown),
                  "çıkarılan parçalardan sonra yansıma aynı");
            other.getComponent<MeshRendererComponent>().unlit = true;
            env.ambientSky = glm::vec3(0.f);
            env.reflectionDistance = 2.f;
            frame(target, scene, game, &repeat);
            CHECK(repeat.at(x, y).b < 8, "ışın uzaklığı dışında kalan nesne yansımaz");
        } else {
            CHECK(!a.rayTracedReflections && b.reflections == screen && maxDifference(ssr, repeat) == 0,
                  "ışın desteği olmayan aygıt ekran yansımasına döner");
        }
    }
    {   // Dikey güneş ışığını kesen küp kameranın üstünde, görüşün dışında.
        Scene scene("Işın izli güneş");
        plainEnvironment(scene);
        auto& env = scene.settings().environment3D;
        env.ambientOcclusion = false;
        env.shadowSize = 512;
        env.shadowCascades = 1;
        env.rayTracedShadows = true;
        addCamera(scene, { 0.f, 1.7f, 4.f }, { -23.f, 0.f, 0.f });
        addSun(scene, { -90.f, 0.f, 0.f }, 1.f, true);
        Entity floor = addMesh(scene, PrimitiveShape::Plane, glm::vec4(1.f), { 0.f, 0.f, 0.f });
        floor.getComponent<TransformComponent>().scale = { 18.f, 1.f, 18.f };
        Entity box = addMesh(scene, PrimitiveShape::Cube, glm::vec4(1.f), { 0.f, 3.f, 0.f });
        Image shadow, noCast, noReceive, outside, fallback;
        frame(target, scene, game, &shadow);
        const auto stats = Renderer3D::lastStats();
        const bool traced = dev.supportsRayTracingFromRender3D();
        CHECK(stats.rayTracedShadows == traced && !stats.rayTracedReflections, "ışın izli güneş bağımsız açılır");
        CHECK(traced ? stats.cascades == 0 && stats.shadowDraws == 0 : stats.cascades == 1,
              "saf ışın gölgesinde harita çizilmez, destek yoksa kademeli harita kullanılır");
        const int x = kW / 2, y = kH / 2;
        box.getComponent<MeshRendererComponent>().castShadows = false;
        frame(target, scene, game, &noCast);
        std::printf("    güneş RT=%d gölge=%d açık=%d\n", traced, shadow.luma(x, y), noCast.luma(x, y));
        CHECK(shadow.valid() && shadow.luma(x, y) < 15 && noCast.luma(x, y) > 210,
              "ekran dışındaki nesnenin gölge maskesi değişir");
        box.getComponent<MeshRendererComponent>().castShadows = true;
        floor.getComponent<MeshRendererComponent>().receiveShadows = false;
        frame(target, scene, game, &noReceive);
        CHECK(noReceive.luma(x, y) > 210, "gölge almayan yüzey aydınlık kalır");
        floor.getComponent<MeshRendererComponent>().receiveShadows = true;
        box.getComponent<TransformComponent>().position.x = 4.f;
        frame(target, scene, game, &outside);
        CHECK(outside.luma(x, y) > 210, "hareket eden nesnenin gölgesi yerinde kalmaz");
        box.getComponent<TransformComponent>().position.x = 0.f;
        env.rayTracedShadows = false;
        frame(target, scene, game, &fallback);
        CHECK(!Renderer3D::lastStats().rayTracedShadows && fallback.luma(x, y) < 15,
              "ışın kapatıldığında gölge haritası geri gelir");
    }
    {   // Kameranın arkasında, karşısındaki zemine kırmızı ışık taşıyan duvar.
        Scene scene("Dolaylı ışık");
        plainEnvironment(scene);
        auto& env = scene.settings().environment3D;
        env.ambientOcclusion = false;
        env.probeCenter = { 0.f, 0.f, 1.5f };
        env.probeSpacing = 1.f;
        env.probeResolution = 8;
        Entity cam = addCamera(scene, { 0.f, 1.7f, 4.f }, { -23.f, 0.f, 0.f });
        Entity floor = addMesh(scene, PrimitiveShape::Plane, glm::vec4(1.f), { 0.f, 0.f, 0.f });
        floor.getComponent<TransformComponent>().scale = { 20.f, 1.f, 20.f };
        Entity wall = addMesh(scene, PrimitiveShape::Cube, { 1.f, 0.f, 0.f, 1.f }, { 0.f, 2.5f, 5.6f });
        wall.getComponent<TransformComponent>().scale = { 10.f, 5.f, 0.1f };
        // Güneş yataydır. Zemin doğrudan ışık alamaz.
        Entity sun = addSun(scene, { 0.f, 180.f, 0.f }, 2.f, false);
        Renderer3D::Options sync;
        sync.waitForProbes = true;
        Image off, bounce, repeat, green, dark, emissive, blocked;
        frame(target, scene, sync, &off);
        env.indirectLighting = true;
        frame(target, scene, game, nullptr);
        CHECK(Renderer3D::lastStats().probesUpdating, "oyun ilk ışık hesabını beklemez");
        frame(target, scene, sync, &bounce);
        const auto a = Renderer3D::lastStats();
        frame(target, scene, sync, &repeat);
        const int x = kW / 2, y = kH / 2;
        const auto c = bounce.at(x, y);
        std::printf("    prob GI: %d prob %.2f ms, başlangıç=%d, seken=(%d,%d,%d)\n",
                    a.lightProbes, a.probeBakeMs, off.at(x,y).r, c.r,c.g,c.b);
        CHECK(a.lightProbes == 256 && a.probesUploaded && !a.probesUpdating, "8 × 4 × 8 ışık probu hazır");
        CHECK(!Renderer3D::lastStats().probesUploaded && maxDifference(repeat, bounce) == 0,
              "durağan sahnede prob hesabı ve GPU yüklemesi tekrarlanmaz");
        CHECK(off.at(x, y).r < 8 && c.r > 30 && c.g < 8 && c.b < 8,
              "kamera arkasındaki kırmızı duvardan beyaz zemine yalnız kırmızı ışık seker");
        if (bounce.valid()) shots.push_back(bounce);
        cam.getComponent<TransformComponent>().position.x = 0.1f;
        frame(target, scene, sync, &repeat);
        CHECK(!Renderer3D::lastStats().probesUploaded && repeat.at(x,y).r > 30,
              "kamera hareketi dünyadaki probları değiştirmez");
        wall.getComponent<MeshRendererComponent>().color = { 0.f, 1.f, 0.f, 1.f };
        frame(target, scene, sync, &green);
        CHECK(Renderer3D::lastStats().probesUploaded && green.at(x,y).r < 8 && green.at(x,y).g > 30,
              "duvarın rengi değiştiğinde seken ışık güncellenir");
        sun.getComponent<Light3DComponent>().intensity = 0.f;
        frame(target, scene, sync, &dark);
        CHECK(dark.at(x,y).g < 8, "ışık kapanınca duvar karanlık kalır");
        auto& mat = wall.getComponent<MeshRendererComponent>();
        mat.emissive = { 0.f, 0.f, 1.f };
        mat.emissiveStrength = 2.f;
        frame(target, scene, sync, &emissive);
        CHECK(emissive.at(x,y).b > 30 && emissive.at(x,y).r < 8, "ışık yayan malzeme zemini aydınlatır");
        Entity barrier = addMesh(scene, PrimitiveShape::Cube, { 0.f, 0.f, 0.f, 1.f }, { 0.f, 0.f, 4.6f });
        barrier.getComponent<TransformComponent>().scale = { 20.f, 20.f, 0.1f };
        frame(target, scene, sync, &blocked);
        CHECK(blocked.at(x,y).b < 8, "araya duvar girince ışık diğer tarafa geçmez");
        env.indirectLighting = false;
        frame(target, scene, sync, &repeat);
        CHECK(Renderer3D::lastStats().lightProbes == 0 && maxDifference(dark, repeat) == 0,
              "problar kapandığında atlas bırakılır ve ortam ışığı geri gelir");
    }
    CHECK(failedFrames == 0, "bütün yansıma ve dolaylı ışık kareleri çizildi ve okundu");
}

// Sahne dosyası değişince kullanılmayan dokular bırakılır; önbellekteki
// modelin kendi dokuları kalmalıdır (model yeniden yüklenmez).
static void modelTextureChecks() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "crowengine_model_dokusu";
    fs::create_directories(dir);
    const std::vector<unsigned char> red{ 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255 };
    const std::string image = (dir / "kirmizi.png").generic_string(), loose = (dir / "bos.png").generic_string();
    CHECK(ScreenCapture::writePNG(image, red, 2, 2) && ScreenCapture::writePNG(loose, red, 2, 2), "deneme dokuları yazıldı");
    std::ofstream(dir / "tri.mtl") << "newmtl Kirmizi\nKd 1 1 1\nmap_Kd kirmizi.png\n";
    std::ofstream(dir / "tri.obj") << "mtllib tri.mtl\no Tri\nv -1 -1 0\nv 1 -1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\n"
                                      "usemtl Kirmizi\nf 1/1 2/2 3/3\n";
    const std::string next = (dir / "sonraki.json").generic_string();
    Scene empty("Sonraki");
    CHECK(SceneSerializer::serialize(empty, next), "sonraki sahne yazıldı");
    const GpuModel* model = MeshLibrary::model((dir / "tri.obj").generic_string());
    const TextureHandle texture = model && !model->materialTextures.empty() ? model->materialTextures[0][0] : 0;
    const TextureHandle unused = AssetManager::loadTexture(loose);
    CHECK(texture && unused, "model dokusu dosyadan yüklenir");
    SceneManager::loadScene(next);
    SceneManager::processPending();
    int w = 0, h = 0;
    CHECK(!AssetManager::hasTexture(loose), "sahne değişince kullanılmayan doku bırakılır");
    CHECK(texture && AssetManager::hasTexture(image) && AssetManager::getTexture(image) == texture && AssetManager::getTextureSize(texture, w, h) && w == 2,
          "sahne değişince önbellekteki modelin dokusu kalır");
    SceneManager::clear();
    SceneManager::processPending();
    std::error_code ec;
    fs::remove_all(dir, ec);
}

int main(int argc, char** argv) {
    const TestHarness::Init harness("Render 3D");
    if (argc < 2) {
        std::fprintf(stderr, "kullanım: CrowEngineRender3DTests <opengl|metal|vulkan> [görüntü.png]\n");
        return 2;
    }
    RenderBackend backend{};
    if (!RHI::parseBackend(argv[1], backend) || !RHI::isBackendAvailable(backend)) {
        std::fprintf(stderr, "Backend yok: %s\n", argv[1]);
        return 3;
    }
    Log::setSink([](Log::Level level, const std::string& message) {
        if (level == Log::Level::Error) {
            s_loggedError.store(true);
            std::printf("    [hata günlüğü] %s\n", message.c_str());
        }
    });
    Window window;
    if (!window.init("Render 3D", 320, 240, false, false, backend, false) || window.getBackend() != backend) {
        std::fprintf(stderr, "%s başlatılamadı\n", argv[1]);
        return 4;
    }
    GraphicsDevice& dev = *window.getDevice();
    CHECK(dev.supports3D(), "arka uç 3D destekliyor");
    std::printf("    %s | ray tracing: compute=%d render=%d\n", dev.deviceName(),
                dev.supportsRayTracing3D(), dev.supportsRayTracingFromRender3D());
    CHECK(!dev.supportsRayTracingFromRender3D() || dev.supportsRayTracing3D(),
          "çizim sırasında ışın takibi temel üçgen kesişimi gerektirir");
    if (!dev.supports3D()) return TestHarness::finish("Render 3D");
    const RenderTargetHandle target = dev.createDepthRenderTarget(kW, kH, RenderTargetFormat::RGBA8);
    CHECK(target != kDefaultRenderTarget, "renk + derinlik hedefi");
    if (!target) return TestHarness::finish("Render 3D");
    Gpu gpu(window, target);
    const MeshHandle quad = upload(dev, Primitives::quad(), "quad");
    const MeshHandle cube = upload(dev, Primitives::cube(), "cube");
    const MeshHandle plane = upload(dev, Primitives::plane(), "plane");
    CHECK(quad && cube && plane, "temel mesh'ler yüklendi");

    windingChecks(gpu, quad);
    primitiveChecks(gpu);
    depthChecks(gpu, quad);
    textureChecks(gpu, quad);
    lightChecks(gpu, quad);
    clusterBlockChecks(gpu, quad);
    uniformRingChecks(gpu, quad);
    shadowChecks(gpu, cube, plane);
    skyChecks(gpu);
    lineChecks(gpu, quad);
    blendChecks(gpu, quad);
    streamChecks(gpu, quad);
    instanceChecks(gpu, cube);
    skinChecks(gpu);
    targetChecks(gpu, quad);

    // Sahne düzeyi: 2D çizici ve varlık yöneticisi gerekir.
    std::vector<Image> sceneShots;
    AssetManager::init();
    Renderer2D::init();
    sceneChecks(window, sceneShots);
    shadowCacheChecks(window, sceneShots);
    frontierChecks(window, sceneShots);
    physicalSkyChecks(window, sceneShots);
    instancingChecks(window, sceneShots);
    clusterChecks(window, sceneShots);
    hdrChecks(window, sceneShots);
    volumetricChecks(window, sceneShots);
    temporalChecks(window, sceneShots);
    reflectionChecks(window, sceneShots);
    modelTextureChecks();
    Renderer2D::shutdown();
    AssetManager::shutdown();

    if (argc > 2) {
        std::vector<Image> all = gpu.shots();
        all.insert(all.end(), sceneShots.begin(), sceneShots.end());
        writeContactSheet(all, argv[2]);
    }
    dev.destroyMesh(quad);
    dev.destroyMesh(cube);
    dev.destroyMesh(plane);
    dev.destroyRenderTarget(target);
    CHECK(dev.waitIdle(), "GPU boşaldı");
    CHECK(!dev.hasDeviceError(), "aygıt hatası yok");
    CHECK(!s_loggedError.load(), "beklenmeyen hata günlüğü yok");
    window.shutdown();
    return TestHarness::finish("Render 3D");
}

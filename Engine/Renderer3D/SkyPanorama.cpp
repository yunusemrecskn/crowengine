#include "Renderer3D/SkyPanorama.h"
#include "Renderer/Renderer2D.h"
#include "RHI/GraphicsDevice.h"
#include "Core/Log.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <unordered_map>

namespace {

constexpr float kPi = 3.14159265358979f;

struct Entry {
    SkyPanorama::Info info;
    GraphicsDevice*   device = nullptr;
    long long         stamp = 0;
    bool              failed = false;
    std::uint64_t     checkedAt = 0;
};

std::unordered_map<std::string, Entry> s_entries;
std::uint64_t s_calls = 0;

// Fiziksel gök: tek doku, üretildiği ayarların anahtarıyla.
constexpr int kPhysicalWidth = 256, kPhysicalHeight = 128;
struct PhysicalKey {
    long elevation = 0, haze = 0, radiance = 0, exposure = 0;
    long albedo[3] = { 0, 0, 0 };
    bool aces = true;
    bool valid = false;
    bool operator==(const PhysicalKey& o) const {
        return valid == o.valid && elevation == o.elevation && haze == o.haze && radiance == o.radiance &&
               exposure == o.exposure && albedo[0] == o.albedo[0] && albedo[1] == o.albedo[1] &&
               albedo[2] == o.albedo[2] && aces == o.aces;
    }
};
Entry         s_physical;
PhysicalKey   s_physicalKey;
std::uint64_t s_physicalGenerations = 0;

// Güneşin yüksekliğinin adımı: ufka 10°'den yakınken 0.25° (gün batımının
// renkleri hızlı değişir), yukarıda 1°. Gün boyu dönen güneşte gök seyrek üretilir.
long elevationKey(float radians) {
    const float deg = std::clamp(radians * 180.f / kPi, -90.f, 90.f);
    const float a = std::abs(deg);
    const long k = a <= 10.f ? std::lround(a / 0.25f) : 40 + std::lround(a - 10.f);
    return deg < 0.f ? -k : k;
}

float elevationOf(long key) {
    const long a = std::abs(key);
    const float deg = a <= 40 ? static_cast<float>(a) * 0.25f : 10.f + static_cast<float>(a - 40);
    return (key < 0 ? -deg : deg) * kPi / 180.f;
}

long long fileStamp(const std::string& path) {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(std::filesystem::u8path(path), ec);
    return ec ? 0 : static_cast<long long>(t.time_since_epoch().count());
}

void release(Entry& e) {
    GraphicsDevice* dev = RHI::device();
    if (dev && dev == e.device && e.info.texture) dev->destroyTexture(e.info.texture);
    e.info = SkyPanorama::Info{};
    e.device = nullptr;
}

// Gerçel küresel harmonikler (mesh3d.frag shIrradiance sırası).
void basis(const glm::vec3& n, float out[9]) {
    out[0] = 0.282095f;
    out[1] = 0.488603f * n.y;
    out[2] = 0.488603f * n.z;
    out[3] = 0.488603f * n.x;
    out[4] = 1.092548f * n.x * n.y;
    out[5] = 1.092548f * n.y * n.z;
    out[6] = 0.315392f * (3.f * n.z * n.z - 1.f);
    out[7] = 1.092548f * n.x * n.z;
    out[8] = 0.546274f * (n.x * n.x - n.y * n.y);
}

bool load(const std::string& path, Entry& e) {
    GraphicsDevice* dev = RHI::device();
    if (!dev) return false;
    int w = 0, h = 0, ch = 0;
    unsigned char* pixels = Renderer2D::decodeImageFile(path, w, h, ch);   // satır 0 = resmin altı
    if (!pixels) return false;
    TextureDesc desc;
    desc.pixels = pixels;
    desc.width = w;
    desc.height = h;
    desc.channels = ch;
    desc.filter = TextureFilter::LinearMipmap;
    desc.generateMipmaps = true;
    desc.debugName = "sky:" + path;
    e.info.texture = dev->createTexture(desc);
    e.info.width = w;
    e.info.height = h;
    int levels = 1;
    for (int s = std::max(w, h); s > 1; s >>= 1) ++levels;
    e.info.mipLevels = levels;
    e.info.irradiance = SkyPanorama::irradiance(pixels, w, h, ch);
    Renderer2D::freeDecodedImage(pixels);
    if (!e.info.texture) return false;
    e.device = dev;
    if (w != 2 * h) LOG_WARN("Gök panoraması 2:1 değil (" << w << "x" << h << "): " << path);
    return true;
}

}  // namespace

namespace SkyPanorama {

glm::vec3 direction(float u, float v) {
    const float phi = (u - 0.5f) * 2.f * kPi;
    const float theta = (1.f - v) * kPi;
    const float s = std::sin(theta);
    return { s * std::sin(phi), std::cos(theta), -s * std::cos(phi) };
}

Irradiance irradiance(const unsigned char* pixels, int width, int height, int channels) {
    Irradiance out{};
    if (!pixels || width <= 0 || height <= 0 || channels < 1 || channels > 4) return out;
    // En çok ~256 × 128 örnek: ışınım düşük frekanslıdır, seyreltmek yeter.
    const int stepX = std::max(1, width / 256), stepY = std::max(1, height / 128);
    float lut[256];
    for (int i = 0; i < 256; ++i) lut[i] = std::pow(static_cast<float>(i) / 255.f, 2.2f);
    double acc[9][3] = {};
    const double dPhi = 2.0 * kPi * stepX / width, dTheta = kPi * stepY / height;
    for (int y = 0; y < height; y += stepY) {
        const float v = (static_cast<float>(y) + 0.5f * stepY) / static_cast<float>(height);
        const float theta = (1.f - std::min(v, 1.f)) * kPi;
        const double weight = dPhi * dTheta * std::sin(theta);   // katı açı
        for (int x = 0; x < width; x += stepX) {
            const float u = (static_cast<float>(x) + 0.5f * stepX) / static_cast<float>(width);
            const unsigned char* p = pixels + (static_cast<size_t>(y) * width + x) * channels;
            glm::vec3 c;
            if (channels >= 3) c = { lut[p[0]], lut[p[1]], lut[p[2]] };
            else c = glm::vec3(lut[p[0]]);
            float b[9];
            basis(direction(u, v), b);
            for (int k = 0; k < 9; ++k) {
                acc[k][0] += c.r * b[k] * weight;
                acc[k][1] += c.g * b[k] * weight;
                acc[k][2] += c.b * b[k] * weight;
            }
        }
    }
    // Kosinüs çekirdeği bant başına A_l (π, 2π/3, π/4); π'ye bölünür.
    const float band[9] = { 1.f, 2.f / 3.f, 2.f / 3.f, 2.f / 3.f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
    for (int k = 0; k < 9; ++k)
        out[static_cast<size_t>(k)] = glm::vec3(static_cast<float>(acc[k][0]), static_cast<float>(acc[k][1]),
                                                static_cast<float>(acc[k][2])) * band[k];
    return out;
}

Irradiance irradiance(const glm::vec3* linear, int width, int height) {
    Irradiance out{};
    if (!linear || width <= 0 || height <= 0) return out;
    double acc[9][3] = {};
    const double dPhi = 2.0 * kPi / width, dTheta = kPi / height;
    for (int y = 0; y < height; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
        const double weight = dPhi * dTheta * std::sin((1.f - v) * kPi);   // katı açı
        for (int x = 0; x < width; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
            const glm::vec3& c = linear[static_cast<size_t>(y) * width + x];
            float b[9];
            basis(direction(u, v), b);
            for (int k = 0; k < 9; ++k) {
                acc[k][0] += c.r * b[k] * weight;
                acc[k][1] += c.g * b[k] * weight;
                acc[k][2] += c.b * b[k] * weight;
            }
        }
    }
    const float band[9] = { 1.f, 2.f / 3.f, 2.f / 3.f, 2.f / 3.f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
    for (int k = 0; k < 9; ++k)
        out[static_cast<size_t>(k)] = glm::vec3(static_cast<float>(acc[k][0]), static_cast<float>(acc[k][1]),
                                                static_cast<float>(acc[k][2])) * band[k];
    return out;
}

glm::vec3 evaluate(const Irradiance& sh, const glm::vec3& n) {
    float b[9];
    basis(n, b);
    glm::vec3 sum(0.f);
    for (int k = 0; k < 9; ++k) sum += sh[static_cast<size_t>(k)] * b[k];
    return sum;
}

const Info* get(const std::string& path) {
    if (path.empty()) return nullptr;
    ++s_calls;
    Entry& e = s_entries[path];
    GraphicsDevice* dev = RHI::device();
    if (e.device && e.device != dev) release(e);   // cihaz değişti
    // Dosya değişti mi (saniyede bir kadar bakılır; paketli oyunda damga 0 kalır).
    if (s_calls - e.checkedAt >= 60 || e.checkedAt == 0) {
        e.checkedAt = s_calls;
        const long long stamp = fileStamp(path);
        if (stamp != e.stamp) {
            if (e.stamp != 0 || e.failed) {
                release(e);
                e.failed = false;
            }
            e.stamp = stamp;
        }
    }
    if (e.failed) return nullptr;
    if (!e.info.texture) {
        if (!load(path, e)) {
            release(e);
            e.failed = true;
            LOG_ERROR("Gök panoraması yüklenemedi: " << path);
            return nullptr;
        }
    }
    return &e.info;
}

const Info* physical(const PhysicalSky::Settings& settings) {
    GraphicsDevice* dev = RHI::device();
    if (!dev) return nullptr;
    if (s_physical.device && s_physical.device != dev) {   // cihaz değişti
        release(s_physical);
        s_physicalKey = PhysicalKey{};
    }
    // Ayarlar nicelenir: küçük oynamalar (ör. sürüklenen kaydırıcı) her karede
    // yeniden üretmez; üretim nicelenmiş değerlerle yapılır.
    PhysicalKey key;
    key.valid = true;
    key.elevation = elevationKey(settings.sunElevation);
    key.haze = std::lround(std::clamp(settings.haze, 0.f, 50.f) * 100.f);
    key.radiance = std::lround(std::log2(std::clamp(settings.radiance, 1e-6f, 1e6f)) * 64.f);   // ~%1
    key.exposure = std::lround(std::log2(std::clamp(settings.exposure, 1e-3f, 64.f)) * 64.f);
    for (int c = 0; c < 3; ++c) key.albedo[c] = std::lround(std::clamp(settings.groundAlbedo[c], 0.f, 1.f) * 255.f);
    key.aces = settings.aces;
    if (key == s_physicalKey && (s_physical.info.texture || s_physical.failed))
        return s_physical.failed ? nullptr : &s_physical.info;

    PhysicalSky::Settings quantized;
    quantized.sunElevation = elevationOf(key.elevation);
    quantized.haze = static_cast<float>(key.haze) / 100.f;
    quantized.radiance = std::exp2(static_cast<float>(key.radiance) / 64.f);
    quantized.exposure = std::exp2(static_cast<float>(key.exposure) / 64.f);
    for (int c = 0; c < 3; ++c) quantized.groundAlbedo[c] = static_cast<float>(key.albedo[c]) / 255.f;
    quantized.aces = key.aces;
    std::vector<unsigned char> rgba;
    std::vector<glm::vec3> radiance;
    PhysicalSky::panorama(quantized, kPhysicalWidth, kPhysicalHeight, rgba, &radiance);
    ++s_physicalGenerations;
    TextureDesc desc;
    desc.pixels = rgba.data();
    desc.width = kPhysicalWidth;
    desc.height = kPhysicalHeight;
    desc.channels = 4;
    desc.filter = TextureFilter::LinearMipmap;
    desc.generateMipmaps = true;
    desc.debugName = "sky:physical";
    // Aynı tanıtıcıda yenilenir: uçuştaki kareler eski içeriği kullanmayı sürdürür.
    if (s_physical.info.texture && !dev->replaceTexture(s_physical.info.texture, desc)) release(s_physical);
    if (!s_physical.info.texture) {
        s_physical.info.texture = dev->createTexture(desc);
        s_physical.device = s_physical.info.texture ? dev : nullptr;
    }
    s_physicalKey = key;
    s_physical.failed = !s_physical.info.texture;
    if (s_physical.failed) {
        LOG_ERROR("Fiziksel gök dokusu kurulamadı");
        return nullptr;
    }
    s_physical.info.width = kPhysicalWidth;
    s_physical.info.height = kPhysicalHeight;
    int levels = 1;
    for (int s = std::max(kPhysicalWidth, kPhysicalHeight); s > 1; s >>= 1) ++levels;
    s_physical.info.mipLevels = levels;
    // Ortam ışığı ekrandaki (ton eşlenmiş) renklerden değil, sahne parlaklığından.
    s_physical.info.irradiance = irradiance(radiance.data(), kPhysicalWidth, kPhysicalHeight);
    return &s_physical.info;
}

std::uint64_t physicalGenerations() { return s_physicalGenerations; }

void shutdown() {
    for (auto& [path, e] : s_entries) release(e);
    s_entries.clear();
    s_calls = 0;
    release(s_physical);
    s_physical = Entry{};
    s_physicalKey = PhysicalKey{};
}

}  // namespace SkyPanorama

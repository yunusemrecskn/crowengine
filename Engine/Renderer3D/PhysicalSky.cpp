#include "Renderer3D/PhysicalSky.h"
#include "Core/JobSystem.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace {

using glm::dvec3;
using glm::vec3;

constexpr double kPi = 3.14159265358979323846;
constexpr double kGround = 6360e3;   // gezegenin yarıçapı (m)
constexpr double kTop = 6420e3;      // atmosferin üstü
constexpr double kObserver = 200.0;  // gözlemcinin yerden yüksekliği
// Saçılma / sönüm katsayıları (1/m), deniz seviyesinde.
const vec3 kRayleigh(5.802e-6f, 13.558e-6f, 33.1e-6f);
constexpr double kRayleighHeight = 8000.0;
constexpr float  kMieScatter = 3.996e-6f;
constexpr float  kMieExtinction = 4.40e-6f;
constexpr double kMieHeight = 1200.0;
constexpr float  kMieG = 0.8f;
const vec3 kOzone(0.650e-6f, 1.881e-6f, 0.085e-6f);   // yalnız soğurma
constexpr double kOzoneCenter = 25000.0, kOzoneHalfWidth = 15000.0;
constexpr double kSunRadius = 0.004675;   // güneşin açısal yarıçapı (radyan)
// Gezegenin gölgesinde gök tam siyah olmasın (yıldız ve ay ışığının yerine).
const vec3 kNight(2e-5f, 4e-5f, 1.2e-4f);
const vec3 kLuminance(0.2126f, 0.7152f, 0.0722f);
// Göğe giden ışınlar 24, yere değenler 8 adım (yer ≤ ~20 km uzakta, hava tekdüze).
constexpr int kSkySteps = 24, kGroundSteps = 8;

struct Density {
    float rayleigh, mie, ozone;
};

Density densityAt(double altitude) {
    altitude = std::max(altitude, 0.0);
    return { static_cast<float>(std::exp(-altitude / kRayleighHeight)),
             static_cast<float>(std::exp(-altitude / kMieHeight)),
             static_cast<float>(std::max(0.0, 1.0 - std::abs(altitude - kOzoneCenter) / kOzoneHalfWidth)) };
}

struct Medium {
    vec3  scattering;   // Rayleigh + Mie
    vec3  rayleigh;     // Rayleigh saçılması
    float mie;          // Mie saçılması
    vec3  extinction;
};

Medium mediumAt(double altitude, float haze) {
    const Density d = densityAt(altitude);
    Medium m;
    m.rayleigh = kRayleigh * d.rayleigh;
    m.mie = kMieScatter * haze * d.mie;
    m.scattering = m.rayleigh + vec3(m.mie);
    m.extinction = m.rayleigh + vec3(kMieExtinction * haze * d.mie) + kOzone * d.ozone;
    return m;
}

// r yarıçapındaki noktadan, yukarıyla açısının kosinüsü mu olan ışın.
double distanceToTop(double r, double mu) {
    const double disc = r * r * (mu * mu - 1.0) + kTop * kTop;
    return std::max(0.0, -r * mu + std::sqrt(std::max(disc, 0.0)));
}

bool hitsGround(double r, double mu) {
    return mu < 0.0 && r * r * (mu * mu - 1.0) + kGround * kGround >= 0.0;
}

double distanceToGround(double r, double mu) {
    const double disc = r * r * (mu * mu - 1.0) + kGround * kGround;
    return std::max(0.0, -r * mu - std::sqrt(std::max(disc, 0.0)));
}

double smoothstep(double a, double b, double x) {
    const double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// Segmentin enerjiyi koruyan integrali (Hillaire 2020): ∫ S·e^(-σt) dt.
vec3 segment(const vec3& source, const vec3& extinction, const vec3& transmittance) {
    return (source - source * transmittance) / glm::max(extinction, vec3(1e-12f));
}

// Bir noktadan atmosferin üstüne kadar yoğunluk integralleri (m): Rayleigh,
// Mie, ozon. Bruneton'un (2017) parametrelemesi: yükseklik ρ = √(r² − Rg²),
// açı atmosferin üstüne uzaklıkla; tablo yalnız yere değmeyen ışınları tutar.
// Pus çarpanından bağımsızdır (sönüm örneklenirken çarpılır).
class TransmittanceTable {
public:
    static constexpr int kR = 64, kMu = 256, kSteps = 64;

    TransmittanceTable() : m_data(static_cast<size_t>(kR) * kMu * 3) {
        const double H = horizonDistance();
        for (int i = 0; i < kR; ++i) {
            const double rho = H * i / (kR - 1.0);
            const double r = std::sqrt(rho * rho + kGround * kGround);
            const double dMin = kTop - r, dMax = rho + H;
            for (int j = 0; j < kMu; ++j) {
                const double d = dMin + (dMax - dMin) * j / (kMu - 1.0);
                const double mu = d <= 0.0 ? 1.0 : std::clamp((H * H - rho * rho - d * d) / (2.0 * r * d), -1.0, 1.0);
                const double length = distanceToTop(r, mu);
                const double dt = length / kSteps;
                double sum[3] = { 0.0, 0.0, 0.0 };
                for (int k = 0; k < kSteps; ++k) {
                    const double t = (k + 0.5) * dt;
                    const double ri = std::sqrt(std::max(r * r + 2.0 * r * mu * t + t * t, 0.0));
                    const Density den = densityAt(ri - kGround);
                    sum[0] += den.rayleigh * dt;
                    sum[1] += den.mie * dt;
                    sum[2] += den.ozone * dt;
                }
                float* out = &m_data[(static_cast<size_t>(i) * kMu + j) * 3];
                for (int c = 0; c < 3; ++c) out[c] = static_cast<float>(sum[c]);
            }
        }
    }

    // Ufkun altındaki açı ufka kıstırılır (görünürlük ayrıca hesaplanır).
    vec3 opticalDepth(double r, double mu, float haze) const {
        const double H = horizonDistance();
        const double rho = std::sqrt(std::max(r * r - kGround * kGround, 0.0));
        const double d = distanceToTop(r, mu);
        const double dMin = kTop - r, dMax = rho + H;
        const double xr = std::clamp(rho / H, 0.0, 1.0) * (kR - 1);
        const double xm = std::clamp((d - dMin) / std::max(dMax - dMin, 1e-6), 0.0, 1.0) * (kMu - 1);
        const int i0 = std::min(static_cast<int>(xr), kR - 2), j0 = std::min(static_cast<int>(xm), kMu - 2);
        const float fr = static_cast<float>(xr - i0), fm = static_cast<float>(xm - j0);
        float depth[3];
        for (int c = 0; c < 3; ++c) {
            const float a = at(i0, j0, c) * (1.f - fm) + at(i0, j0 + 1, c) * fm;
            const float b = at(i0 + 1, j0, c) * (1.f - fm) + at(i0 + 1, j0 + 1, c) * fm;
            depth[c] = a * (1.f - fr) + b * fr;
        }
        return kRayleigh * depth[0] + vec3(kMieExtinction * haze * depth[1]) + kOzone * depth[2];
    }

private:
    static double horizonDistance() { return std::sqrt(kTop * kTop - kGround * kGround); }
    float at(int i, int j, int c) const { return m_data[(static_cast<size_t>(i) * kMu + j) * 3 + c]; }
    std::vector<float> m_data;
};

const TransmittanceTable& transmittanceTable() {
    static const TransmittanceTable instance;   // ilk kullanımda bir kez (iş parçacığı güvenli)
    return instance;
}

// Güneş ışığının r yarıçapındaki noktaya ulaşan oranı; güneş diski ufkun
// altına indikçe (gezegenin gölgesi) yumuşakça söner.
vec3 sunTransmittance(double r, double muS, float haze) {
    const double sinH = kGround / r;
    const double cosH = -std::sqrt(std::max(1.0 - sinH * sinH, 0.0));
    const double visible = smoothstep(-sinH * kSunRadius, sinH * kSunRadius, muS - cosH);
    if (visible <= 0.0) return vec3(0.f);
    return glm::exp(-transmittanceTable().opticalDepth(r, muS, haze)) * static_cast<float>(visible);
}

float rayleighPhase(float nu) { return 3.f / (16.f * static_cast<float>(kPi)) * (1.f + nu * nu); }

float miePhase(float nu) {   // Cornette-Shanks
    const float g2 = kMieG * kMieG;
    const float k = 3.f / (8.f * static_cast<float>(kPi)) * (1.f - g2) / (2.f + g2);
    return k * (1.f + nu * nu) / std::pow(std::max(1.f + g2 - 2.f * kMieG * nu, 1e-6f), 1.5f);
}

// ── Çoklu saçılma (Hillaire 2020) ───────────────────────────────────────────
// Ψ(r, μs): bir noktaya her yönden eşit gelen, ikinci ve sonraki saçılmaların
// ışığı. Saçılmanın kaynağına σs · Ψ olarak eklenir. Pusa ve zeminin rengine
// bağlıdır; ikisi değişince yeniden hesaplanır.
class MultiScattering {
public:
    static constexpr int kN = 32, kDirs = 8, kSteps = 20;

    MultiScattering(float hazeValue, const vec3& albedoValue)
        : haze(hazeValue), albedo(albedoValue), m_data(static_cast<size_t>(kN) * kN) {
        JobSystem::get().parallelFor(computeRows, this, kN, 1);
    }

    vec3 sample(double r, double muS) const {
        const double x = std::clamp(muS * 0.5 + 0.5, 0.0, 1.0) * (kN - 1);
        const double y = std::clamp((r - kGround) / (kTop - kGround), 0.0, 1.0) * (kN - 1);
        const int i0 = std::min(static_cast<int>(x), kN - 2), j0 = std::min(static_cast<int>(y), kN - 2);
        const float fx = static_cast<float>(x - i0), fy = static_cast<float>(y - j0);
        const vec3 a = glm::mix(at(i0, j0), at(i0 + 1, j0), fx);
        const vec3 b = glm::mix(at(i0, j0 + 1), at(i0 + 1, j0 + 1), fx);
        return glm::mix(a, b, fy);
    }

    const float haze;
    const vec3  albedo;

private:
    vec3 at(int i, int j) const { return m_data[static_cast<size_t>(j) * kN + i]; }

    static void computeRows(int start, int end, std::uint32_t, void* context) {
        auto& self = *static_cast<MultiScattering*>(context);
        for (int j = start; j < end; ++j)
            for (int i = 0; i < kN; ++i) self.m_data[static_cast<size_t>(j) * kN + i] = self.compute(i, j);
    }

    vec3 compute(int i, int j) const {
        const double muS = -1.0 + 2.0 * i / (kN - 1.0);
        const double r = std::clamp(kGround + (kTop - kGround) * j / (kN - 1.0), kGround + 1.0, kTop - 1.0);
        const dvec3 sun(std::sqrt(std::max(1.0 - muS * muS, 0.0)), muS, 0.0);
        const dvec3 origin(0.0, r, 0.0);
        const float isotropic = static_cast<float>(1.0 / (4.0 * kPi));
        vec3 light(0.f), transfer(0.f);
        for (int a = 0; a < kDirs; ++a)
            for (int b = 0; b < kDirs; ++b) {
                // Küre üzerinde eşit alanlı katmanlı yönler.
                const double cosTheta = 1.0 - 2.0 * (b + 0.5) / kDirs;
                const double sinTheta = std::sqrt(std::max(1.0 - cosTheta * cosTheta, 0.0));
                const double phi = 2.0 * kPi * (a + 0.5) / kDirs;
                const dvec3 v(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
                const bool ground = hitsGround(r, v.y);
                const double length = ground ? distanceToGround(r, v.y) : distanceToTop(r, v.y);
                const double dt = length / kSteps;
                vec3 throughput(1.f);
                for (int k = 0; k < kSteps; ++k) {
                    const dvec3 p = origin + v * ((k + 0.5) * dt);
                    const double rp = glm::length(p);
                    const Medium m = mediumAt(rp - kGround, haze);
                    const vec3 stepT = glm::exp(-m.extinction * static_cast<float>(dt));
                    const vec3 sunT = sunTransmittance(rp, glm::dot(p, sun) / rp, haze);
                    light += throughput * segment(sunT * m.scattering * isotropic, m.extinction, stepT);
                    transfer += throughput * segment(m.scattering, m.extinction, stepT);
                    throughput *= stepT;
                }
                if (ground) {
                    const dvec3 p = origin + v * length;
                    const double muG = glm::dot(p, sun) / glm::length(p);
                    light += throughput * sunTransmittance(kGround, muG, haze) *
                             static_cast<float>(std::max(muG, 0.0) / kPi) * albedo;
                }
            }
        // Küre ortalaması (eşit evre: ∫ L · 1/4π dω), sonra 1 + f + f² + ...
        const float n = static_cast<float>(kDirs * kDirs);
        const vec3 secondOrder = light / n;
        const vec3 f = transfer / n;
        return secondOrder / glm::max(vec3(1.f) - f, vec3(1e-3f));
    }

    std::vector<vec3> m_data;
};

// Pus ya da zemin değişince yeniden hesaplanır (ana iş parçacığında).
std::shared_ptr<const MultiScattering> multiScattering(float haze, const vec3& albedo) {
    static std::shared_ptr<const MultiScattering> cached;
    if (!cached || cached->haze != haze || cached->albedo != albedo)
        cached = std::make_shared<const MultiScattering>(haze, albedo);
    return cached;
}

dvec3 sunDirection(double elevation) { return { 0.0, std::sin(elevation), -std::cos(elevation) }; }

struct Ray {
    vec3   light{ 0.f };           // yol boyunca saçılan ışık
    vec3   transmittance{ 1.f };   // yolun sonuna kadar geçirgenlik
    bool   ground = false;
    double groundMuS = 0.0;        // zemin noktasında güneşin kosinüsü
};

// Gözlemciden v yönünde (y yukarı). Adımlar gözlemciye yakın sık (karesel).
Ray trace(const dvec3& v, const dvec3& sun, float haze, const MultiScattering& ms) {
    Ray out;
    const double r0 = kGround + kObserver;
    out.ground = hitsGround(r0, v.y);
    const double length = out.ground ? distanceToGround(r0, v.y) : distanceToTop(r0, v.y);
    const float nu = static_cast<float>(glm::dot(v, sun));
    const float pR = rayleighPhase(nu), pM = miePhase(nu);
    const dvec3 origin(0.0, r0, 0.0);
    const int steps = out.ground ? kGroundSteps : kSkySteps;
    double previous = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double f = (i + 1.0) / steps;
        const double t1 = length * f * f;
        const double dt = t1 - previous;
        const dvec3 p = origin + v * (previous + 0.5 * dt);
        previous = t1;
        const double r = glm::length(p);
        const double muS = glm::dot(p, sun) / r;
        const Medium m = mediumAt(r - kGround, haze);
        const vec3 stepT = glm::exp(-m.extinction * static_cast<float>(dt));
        const vec3 source = sunTransmittance(r, muS, haze) * (m.rayleigh * pR + vec3(m.mie * pM)) +
                            ms.sample(r, muS) * m.scattering;
        out.light += out.transmittance * segment(source, m.extinction, stepT);
        out.transmittance *= stepT;
    }
    if (out.ground) {
        const dvec3 p = origin + v * length;
        out.groundMuS = glm::dot(p, sun) / glm::length(p);
    }
    return out;
}

// Zeminin güneşten aldığı ışınım (model birimi).
vec3 groundSunIrradiance(double muS, float haze) {
    return sunTransmittance(kGround, muS, haze) * static_cast<float>(std::max(muS, 0.0));
}

// SkyPanorama::direction ile aynı: u boylam (-Z ortada), v enlem (0 = aşağı).
dvec3 panoramaDirection(double u, double v) {
    const double phi = (u - 0.5) * 2.0 * kPi;
    const double theta = (1.0 - v) * kPi;
    const double s = std::sin(theta);
    return { s * std::sin(phi), std::cos(theta), -s * std::cos(phi) };
}

struct PanoramaJob {
    int   width = 0, height = 0;
    float haze = 1.f;
    dvec3 sun{ 0.0 };
    const MultiScattering* ms = nullptr;
    std::vector<Ray>* rays = nullptr;
};

void traceRows(int start, int end, std::uint32_t, void* context) {
    const PanoramaJob& job = *static_cast<const PanoramaJob*>(context);
    for (int y = start; y < end; ++y) {
        const double v = (y + 0.5) / job.height;
        // Gök güneşin düşey düzlemine göre simetrik: yarısı hesaplanıp aynalanır.
        for (int x = job.width / 2; x < job.width; ++x) {
            const double u = (x + 0.5) / job.width;
            const Ray ray = trace(panoramaDirection(u, v), job.sun, job.haze, *job.ms);
            (*job.rays)[static_cast<size_t>(y) * job.width + x] = ray;
            (*job.rays)[static_cast<size_t>(y) * job.width + (job.width - 1 - x)] = ray;
        }
    }
}

float clampedHaze(float haze) { return std::clamp(haze, 0.f, 50.f); }
vec3 clampedAlbedo(const vec3& a) { return glm::clamp(a, 0.f, 1.f); }

}  // namespace

namespace PhysicalSky {

float radianceForSun(float sunLuminance, float haze) {
    const vec3 zenith = sunTransmittance(kGround + kObserver, 1.0, clampedHaze(haze));
    return static_cast<float>(kPi) * std::max(sunLuminance, 0.f) / std::max(glm::dot(zenith, kLuminance), 1e-6f);
}

glm::vec3 skyRadiance(const Settings& s, const glm::vec3& dir) {
    const double len = glm::length(glm::dvec3(dir));
    if (len < 1e-9) return vec3(0.f);
    const float haze = clampedHaze(s.haze);
    const vec3 albedo = clampedAlbedo(s.groundAlbedo);
    const auto ms = multiScattering(haze, albedo);
    const Ray ray = trace(dvec3(dir) / len, sunDirection(s.sunElevation), haze, *ms);
    vec3 light = ray.light;
    if (ray.ground)
        light += ray.transmittance * albedo * groundSunIrradiance(ray.groundMuS, haze) / static_cast<float>(kPi);
    else
        light += kNight;
    return light * std::max(s.radiance, 0.f);
}

glm::vec3 sunTint(float sunElevation, float haze) {
    const double r0 = kGround + kObserver;
    const float h = clampedHaze(haze);
    const vec3 now = sunTransmittance(r0, std::sin(static_cast<double>(sunElevation)), h);
    const vec3 zenith = sunTransmittance(r0, 1.0, h);
    return now / glm::max(zenith, vec3(1e-12f));
}

glm::vec3 toDisplay(const glm::vec3& linear, const Settings& s) {
    vec3 x = glm::max(linear * std::max(s.exposure, 1e-3f), vec3(0.f));
    if (s.aces) x = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);   // mesh3d.frag acesFilm
    x = glm::clamp(x, 0.f, 1.f);
    return glm::pow(x, vec3(1.f / 2.2f));
}

void panorama(const Settings& s, int width, int height, std::vector<unsigned char>& rgba,
              std::vector<glm::vec3>* radiance) {
    rgba.clear();
    if (radiance) radiance->clear();
    if (width <= 0 || height <= 0) return;
    const float haze = clampedHaze(s.haze);
    const vec3 albedo = clampedAlbedo(s.groundAlbedo);
    transmittanceTable();   // tablolar iş parçacıklarından önce kurulur
    const auto ms = multiScattering(haze, albedo);
    std::vector<Ray> rays(static_cast<size_t>(width) * height);
    PanoramaJob job;
    job.width = width;
    job.height = height;
    job.haze = haze;
    job.sun = sunDirection(s.sunElevation);
    job.ms = ms.get();
    job.rays = &rays;
    JobSystem::get().parallelFor(traceRows, &job, height, 1);

    // Gece tabanı ve gözlemcinin üstündeki gökün ışınımı (kosinüs ağırlıklı):
    // zemin güneşin yanında bununla da aydınlanır.
    vec3 skyIrradiance(0.f);
    const double dOmega = (2.0 * kPi / width) * (kPi / height);
    for (int y = 0; y < height; ++y) {
        const double theta = (1.0 - (y + 0.5) / height) * kPi;
        const float weight = static_cast<float>(std::max(std::cos(theta), 0.0) * std::sin(theta) * dOmega);
        for (int x = 0; x < width; ++x) {
            Ray& ray = rays[static_cast<size_t>(y) * width + x];
            if (ray.ground) continue;
            ray.light += kNight;
            skyIrradiance += ray.light * weight;
        }
    }
    const float scale = std::max(s.radiance, 0.f);
    rgba.resize(static_cast<size_t>(width) * height * 4);
    if (radiance) radiance->resize(rays.size());
    for (size_t i = 0; i < rays.size(); ++i) {
        const Ray& ray = rays[i];
        vec3 light = ray.light;
        if (ray.ground)
            light += ray.transmittance * albedo * (groundSunIrradiance(ray.groundMuS, haze) + skyIrradiance) /
                     static_cast<float>(kPi);
        light *= scale;
        if (radiance) (*radiance)[i] = light;
        const vec3 c = toDisplay(light, s);
        unsigned char* p = &rgba[i * 4];
        for (int k = 0; k < 3; ++k) p[k] = static_cast<unsigned char>(std::lround(std::clamp(c[k], 0.f, 1.f) * 255.f));
        p[3] = 255;
    }
}

}  // namespace PhysicalSky

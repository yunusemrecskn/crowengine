#pragma once
#include "RHI/RHITypes.h"
#include "Renderer3D/PhysicalSky.h"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  SkyPanorama — gök panoramasının dokusu ve ışınımı
//
//  Panorama eşdikdörtgen bir resimdir (genişlik = 2 × yükseklik): u boylam
//  (-Z ortada), v enlem (satır 0 = resmin altı, AssetManager ile aynı).
//  Dokusu mipmap'li yüklenir: pürüzlü yüzeylerin yansıması daha küçük
//  seviyelerden okunur. Dağınık ortam ışığı için resmin ışınımı 9 küresel
//  harmonikle (SH9) özetlenir; shader'lar aynı tabanla değerlendirir.
//
//  Önbellek yol başınadır; dosya değişince yeniden yüklenir. Cihaz değişince
//  ya da shutdown'da dokular bırakılır.
// ══════════════════════════════════════════════════════════════════════════════
namespace SkyPanorama {

using Irradiance = std::array<glm::vec3, 9>;

struct Info {
    TextureHandle texture = kInvalidTexture;
    int           width = 0, height = 0;
    int           mipLevels = 1;
    // Parlaklık 1'deki ışınım (doğrusal). Parlaklık b için b^2.2 ile çarpılır
    // (shader resmi b ile çarpıp doğrusala çevirir: (c·b)^2.2 = b^2.2 · c^2.2).
    Irradiance    irradiance{};
};

// Panoramayı yükler. Yüklenemezse nullptr (hata bir kez günlüğe yazılır).
const Info* get(const std::string& path);

// Eşdikdörtgen resmin SH9 ışınımı: kosinüsle evrişilmiş ve π'ye bölünmüş, yani
// Lambert yüzeyin dağınık rengi = yansıtma × evaluate(n). Pikseller sRGB
// (üs 2.2 ile doğrusala), 1–4 kanal; büyük resimler seyreltilerek örneklenir.
Irradiance irradiance(const unsigned char* pixels, int width, int height, int channels);

// Aynısı, doğrusal (sahne birimi) renklerden: width × height, satır 0 = alt.
Irradiance irradiance(const glm::vec3* linear, int width, int height);

// Fiziksel gök panoraması (PhysicalSky; güneş -Z'de, çizici güneşin yönüne
// döndürür). Doku ekran renklerini tutar (sahnenin pozlaması ve ton eşlemesi
// uygulanmış); ışınımı ise sahne biriminde (parlaklık çarpanı gerekmez). Tek
// doku tutulur; ayarlar değişince yeniden üretilir (güneşin yüksekliği ufka
// yakınken 0.25°, yukarıda 1° adımla). Kurulamazsa nullptr (aynı ayarla
// yeniden denenmez).
const Info* physical(const PhysicalSky::Settings& settings);

// Fiziksel gökün kaç kez üretildiği (testler: güneş yalnız yatayda dönünce
// yeniden üretilmez).
std::uint64_t physicalGenerations();

// Işınımın n yönündeki değeri (mesh3d.frag shIrradiance ile aynı taban).
glm::vec3 evaluate(const Irradiance& sh, const glm::vec3& n);

// Panoramanın v yönündeki birim vektörü (u, v ∈ [0, 1]; shader panoramaUV'nin tersi).
glm::vec3 direction(float u, float v);

void shutdown();

}  // namespace SkyPanorama

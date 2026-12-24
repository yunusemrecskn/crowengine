#pragma once
#include <glm/glm.hpp>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  PhysicalSky — fiziksel gökyüzü (atmosfer saçılması)
//
//  Bruneton (2017) ve Hillaire (2020, Unreal Engine'in "Sky Atmosphere"ı)
//  modelleri; katsayılar ikisinin de varsayılanı:
//   • Rayleigh saçılması (gökün mavisi), Mie saçılması (pus; güneşin
//     çevresindeki parlama, Cornette-Shanks evresi), ozon soğurması
//     (alacakaranlıkta tepenin mavisi). Gezegen 6360 km, atmosfer 60 km;
//     gözlemci yerden 200 m yukarıda.
//   • Güneş ışığının bir noktaya ulaşan oranı ön hesaplanmış tablodan
//     (yükseklik × güneşin açısı; Bruneton'un parametrelemesi). Gezegenin
//     gölgesi dahil: güneş batınca gök alttan kararır.
//   • Çoklu saçılma (Hillaire 2020): ikinci saçılma küre üzerinde 64 yönle
//     integrallenir, sonraki saçılmalar geometrik seriyle toplanır (1/(1-f));
//     sonuç yükseklik × güneşin açısı tablosudur. Zeminden yansıyan ışık da
//     dahildir. Tek saçılma gökü 2-3 kat karanlık, alacakaranlığı kısa gösterir.
//   • Işının yere değdiği yönlerde zemin (yansıtma rengiyle) güneş ve gökle
//     aydınlanır, aradaki havanın sisi (hava perspektifi) eklenir.
//
//  Birimler: modelde atmosferin üstündeki güneş ışınımı 1'dir; Settings::
//  radiance sahne birimine çevirir (radianceForSun: güneş ışığının şiddetine
//  bağlar). Gök, güneş -Z yönünde (panoramanın ortası) varsayılarak
//  eşdikdörtgen bir panoramaya üretilir (satır 0 = alt; SkyPanorama ile aynı);
//  çizici panoramayı güneşin yönüne döndürür.
// ══════════════════════════════════════════════════════════════════════════════
namespace PhysicalSky {

struct Settings {
    float     sunElevation = 0.7f;           // radyan; ufkun altı negatif
    float     haze = 1.f;                    // Mie (pus) yoğunluğu çarpanı; 1 = açık hava
    glm::vec3 groundAlbedo{ 0.08f };         // zeminin yansıtma rengi (doğrusal)
    float     radiance = 1.f;                // model biriminden sahne parlaklığına çarpan
    float     exposure = 1.f;                // sahnenin pozlaması
    bool      aces = true;                   // sahnenin ton eşlemesi (ACES ya da kırpma)
};

// Güneş ışığı tepedeyken (motorun birimiyle: güneşe bakan beyaz yüzeyin
// parlaklığı) bu şiddetteyse gökün sahne birimine çarpanı. Motorun ışık
// birimi ışınım/π'dir; atmosferin üstündeki ışınım = π · şiddet / geçirgenlik.
float radianceForSun(float sunLuminance, float haze);

// Gözlemcinin dir yönünde gördüğü ışık (doğrusal sahne birimi: radiance
// uygulanmış, pozlama uygulanmamış; gece tabanı dahil). Güneş (0, sin e,
// -cos e) yönündedir. Yere değen ışınlarda zemin yalnız güneşle aydınlanır
// (panoramada gökün ışığı da eklenir). Ana iş parçacığından çağrılmalıdır.
glm::vec3 skyRadiance(const Settings& s, const glm::vec3& dir);

// Güneş ışığının gözlemciye ulaşan oranının, güneş tepedeyken ulaşana oranı:
// öğlen ≈ 1, gün batımında turuncu-kızıl, güneş ufkun altındayken 0.
glm::vec3 sunTint(float sunElevation, float haze);

// Doğrusal sahne rengi → ekran rengi (0..1): pozlama, ton eşleme, 1/2.2
// (mesh3d.frag'in çıkışıyla aynı).
glm::vec3 toDisplay(const glm::vec3& linear, const Settings& s);

// Panoramayı üretir: RGBA8 ekran renkleri, width × height, satır 0 = alt.
// radiance verilirse aynı düzende doğrusal sahne parlaklığı (pozlamasız; ortam
// ışığı bundan hesaplanır). Satırlar motorun iş parçacığı havuzunda paralel
// hesaplanır. Ana iş parçacığından çağrılmalıdır.
void panorama(const Settings& s, int width, int height, std::vector<unsigned char>& rgba,
              std::vector<glm::vec3>* radiance = nullptr);

}  // namespace PhysicalSky

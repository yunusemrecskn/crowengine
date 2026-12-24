#pragma once
// ══════════════════════════════════════════════════════════════════════════════
//  Kümelenmiş yerel ışıklar (Drobot 2017, "Improved Culling for Tiled and
//  Clustered Rendering"): işlemcide kurulur, Lights3DUniforms bloğuna
//  yazılır. Işıklar görüş derinliğine göre sıralanır; her derinlik kovası
//  örttüğü ışıkların [ilk, son] aralığını, her ekran karosu 128 bitlik ışık
//  maskesini tutar. Parça aşaması karosunun maskesini kovasının aralığıyla
//  keser ve yalnız oradaki ışıkları dolaşır.
//
//  Sınırlar tutucudur: bir ışığın katkısının sıfır olmadığı her nokta o ışığın
//  karosunda ve kovasındadır (küre sınırları kayan nokta payıyla genişletilir,
//  kovalara iki yanda bir kova pay eklenir). Işıklar artan sırayla dolaşıldığı
//  için sonuç, bütün ışıkları aynı sırayla dolaşmakla birebir aynıdır.
// ══════════════════════════════════════════════════════════════════════════════
#include "RHI/RHI3D.h"
#include <glm/glm.hpp>
#include <cstddef>

namespace LightClusters {

struct Sphere {
    glm::vec3 center{ 0.f };
    float radius = 0.f;
};

// Nokta (tür 1) ya da spot (tür 2) ışığının katkı verdiği bölgeyi saran küre
// (position.xyz, direction.w menzil, spot.y dış koninin kosinüsü). Spot: koni +
// küresel kapak; 45°'ye kadar tepeden ve taban çemberinden geçen küre, daha
// genişte taban çemberinin küresi.
Sphere bounds(const Light3DGPU& light);

// Görüş uzayındaki kürenin (kamera -Z'ye bakar) NDC dikdörtgeni: x0, y0, x1, y1
// (-1..1'e kırpılmaz). projection GL kuralında perspektif (w = -k·z) ya da
// ortografik olmalıdır; başka biçimde bütün ekran döner. Küre görüntüde
// değilse false.
bool screenRect(const Sphere& viewSphere, const glm::mat4& projection, glm::vec4& rect);

// Işıkları (en çok RHI::kMaxClusteredLights3D tanesi alınır; tür 0 atlanır)
// bloğa yazar: görüş derinliğine göre sıralar, kovaları ve karo maskelerini
// doldurur. Görüntüde olmayan ışıklar atlanır. exhaustive: her ışık her karoda
// ve kovada (kümelemesiz karşılaştırma için; sıra aynıdır). Yazılan ışık sayısı.
std::size_t build(const Light3DGPU* lights, std::size_t count, const glm::mat4& view,
                  const glm::mat4& projection, Lights3DUniforms& out, bool exhaustive = false);

// Shader'ın hesabının aynısı (testler için).
int binOf(const Lights3DUniforms& block, float viewDepth);
glm::ivec2 tileOf(const glm::mat4& viewProj, const glm::vec3& worldPos);
// index. ışık (bloktaki sırasıyla) bu kova ve karoda dolaşılır mı.
bool contains(const Lights3DUniforms& block, int bin, glm::ivec2 tile, std::size_t index);

}  // namespace LightClusters

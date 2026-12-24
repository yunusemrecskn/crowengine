#pragma once
#include "Renderer3D/Model.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  ModelPose — model animasyonunun örneklenmesi, karıştırılması ve mesh bükme
//
//  Bir poz, düğümlerin yerel konum/dönüş/ölçeğidir (NodePose). Animasyon
//  kanalları pozun ilgili düğümlerini değiştirir; kanalı olmayan düğüm
//  dinlenme pozunda kalır. Pozdan model uzayındaki düğüm matrisleri bulunur;
//  bükülen mesh'lerin köşeleri eklem matrisleriyle model uzayına taşınır
//  (doğrusal harmanlama: köşe = Σ ağırlık · eklem · ters bağlanma · köşe).
//
//  Bükme işlemcide yapılır; köşeler her kare bir kez GPU'ya akıtılır
//  (GraphicsDevice::streamVertices3D) ve gölge ile ana geçişte kullanılır.
//  Shader'lar değişmez; üç arka uçta aynı sonuç.
// ══════════════════════════════════════════════════════════════════════════════
struct NodePose {
    glm::vec3 t{ 0.f };
    glm::quat r{ 1.f, 0.f, 0.f, 0.f };
    glm::vec3 s{ 1.f };
};

namespace ModelPose {

// Düğümlerin dinlenme (dosyadaki) yerel pozları.
void rest(const ModelData& model, std::vector<NodePose>& out);

// Kanalın t anındaki değeri (t anahtarların dışındaysa uçtaki değer).
// Dönüşte birim kuaterniyon (xyzw), diğerlerinde xyz.
glm::vec4 sampleChannel(const ModelChannel& channel, float t);

// Animasyonun t anını poza yazar (kanalı olan düğümler değişir).
void sample(const ModelData& model, const ModelAnimation& animation, float t, std::vector<NodePose>& io);

// a ← a ile b'nin karışımı (w = 0: a, w = 1: b). Konum ve ölçek doğrusal,
// dönüş en kısa yoldan küresel (slerp).
void blend(std::vector<NodePose>& a, const std::vector<NodePose>& b, float w);

// Yerel pozlardan model uzayındaki düğüm matrisleri (ebeveyn çocuktan önce).
void worldMatrices(const ModelData& model, const std::vector<NodePose>& pose, std::vector<glm::mat4>& out);

// Düğümün mesh'i hangi matrisle çizilir: bükülen mesh'in köşeleri zaten model
// uzayındadır (birim), diğerleri düğüm matrisiyle.
inline glm::mat4 meshMatrix(const ModelNode& node, const glm::mat4& nodeWorld) {
    return node.skin >= 0 ? glm::mat4(1.f) : nodeWorld;
}

// Bükülen mesh'lerin köşelerini verilen düğüm matrisleriyle büker. source:
// bağlanma pozundaki köşeler (ModelData::bindVertices), out: modelin bütün
// köşeleri (bükülmeyenler model.vertices'ten kopyalanır). bounds verilirse
// bükülen köşelerin sınırları yazılır (bükülen yoksa boş kutu).
void skin(const ModelData& model, const std::vector<Vertex3D>& source, const std::vector<glm::mat4>& world,
          std::vector<Vertex3D>& out, Bounds3D* bounds = nullptr);

// Bükülmüş mesh'in sınırları, köşeler bükülmeden: eklemlerin kutusu + derinin
// payı (görüş alanı elemesi için; gerçek sınırı her zaman örter).
Bounds3D skinnedBounds(const ModelData& model, const std::vector<glm::mat4>& world);

}  // namespace ModelPose

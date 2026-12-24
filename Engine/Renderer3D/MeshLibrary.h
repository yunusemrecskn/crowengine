#pragma once
#include "Renderer3D/Model.h"
#include "RHI/RHI3D.h"
#include <array>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  MeshLibrary — model ve ilkel şekil önbelleği (CPU + GPU)
//
//  CPU verisi (ModelData) cihaz olmadan da okunur: fizik çarpıştırıcıları ve
//  editörün ışın seçimi onu kullanır. GPU hali (tek köşe/indeks tamponu ve
//  malzeme dokuları) ilk çizimde yüklenir. Dosya okunamazsa hata bir kez
//  günlüğe yazılır; dosya değişince (reloadChanged) yeniden denenir.
//
//  Doku kuralı: dosyadan gelen dokular AssetManager'dan yüklenir (2D ile
//  aynı; satır 0 resmin ALTI). Gömülü resimler de aynı düzende çözülür.
//  Çizici bu yüzden v eksenini çevirir (Renderer3D).
// ══════════════════════════════════════════════════════════════════════════════
struct GpuModel {
    std::shared_ptr<const ModelData> data;
    MeshHandle mesh = kInvalidMesh;
    // Bükülen modellerde bağlanma pozundaki köşeler (ModelData::bindVertices):
    // GPU'da giydirilerek çizilir (eklem matrisleri her kare yüklenir).
    MeshHandle bindMesh = kInvalidMesh;
    // Malzeme başına dokular (MaterialSlot3D sırası; 0 = yok).
    std::vector<std::array<TextureHandle, 4>> materialTextures;
    std::vector<TextureHandle> ownedTextures;   // gömülü resimler (kütüphanenin)
};

namespace MeshLibrary {

// Modelin CPU verisi (önbellekli). Okunamazsa nullptr.
std::shared_ptr<const ModelData> modelData(const std::string& path);
// İlkel şeklin CPU verisi (her zaman geçerli).
const ModelData& primitiveData(PrimitiveShape shape);

// GPU'ya yüklenmiş hali: cihaz yoksa ya da 3D desteklenmiyorsa nullptr.
const GpuModel* model(const std::string& path);
const GpuModel* primitive(PrimitiveShape shape);

// Son okuma hatası (boş: hata yok). Editör Inspector'da gösterir.
std::string error(const std::string& path);

// Diskte değişen model dosyalarını (ve bağımlılıklarını) yeniden okur.
// Yeniden yüklenen model sayısı. Paketli oyunda hiçbir şey yapmaz.
int reloadChanged();
// Yüklü modellerin AssetManager'dan aldığı dokuları ekler. Önbellek süreç
// boyunca bu tanıtıcıları tutar: sahne geçişinde bırakılmamalıdırlar.
void collectTextures(std::unordered_set<unsigned int>& out);
// Bütün GPU kaynaklarını ve önbelleği bırakır (Renderer2D::shutdown çağırır).
void shutdown();

}  // namespace MeshLibrary

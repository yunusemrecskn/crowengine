#pragma once
#include <functional>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  ModelRefs — model dosyalarının başvurduğu öteki dosyalar (ImGui'siz)
//
//  Sahne ve script'ler varlıkları köke göreli, tırnaklı yollarla yazar
//  (AssetRefactor). Modeller ise kendi klasörlerine göreli yazar:
//    .gltf/.glb  buffers ve images "uri" alanları (yüzdeyle kaçırılmış olabilir)
//    .obj        mtllib
//    .mtl        map_Kd, bump, norm... (önünde seçenekler olabilir)
//  Bu yüzden bir .bin/.mtl/doku taşınınca da, modelin kendisi başka klasöre
//  gidince de bu yollar yeniden hesaplanır. Dosyanın gerisi bayt bayt korunur.
// ══════════════════════════════════════════════════════════════════════════════
namespace ModelRefs {

// Uzantıdan (harf duyarsız): .gltf .glb .obj .mtl
bool supports(const std::string& path);

// Köke göreli bir yolun taşımadan sonraki yeri; taşınmadıysa boş.
using Remap = std::function<std::string(const std::string&)>;

// bytes: from yolundaki dosyanın içeriği. Dosya to yoluna geçince (aynı da
// olabilir) göreli yolları yeniden yazar; değişen başvuru sayısı.
int rewrite(std::string& bytes, const std::string& from, const std::string& to, const Remap& remap);

// visit'e her başvurunun köke göreli yolunu verir.
void list(const std::string& bytes, const std::string& path, const std::function<void(const std::string&)>& visit);

} // namespace ModelRefs

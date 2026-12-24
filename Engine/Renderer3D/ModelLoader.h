#pragma once
#include "Renderer3D/Model.h"
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  ModelLoader — model dosyalarını ModelData'ya okur (GPU gerektirmez)
//
//    .gltf  glTF 2.0 (JSON + .bin / data: URI; dokular dosya ya da gömülü)
//    .glb   glTF 2.0 ikili
//    .obj   Wavefront OBJ (+ .mtl malzemeleri)
//
//  Dosyalar VirtualFS ile okunur: dışa aktarılan oyunda paketten, editörde
//  diskten. Yollar proje köküne görelidir; modelin başvurduğu dosyalar
//  (.bin, .mtl, dokular) modelin klasörüne göre çözülür ve
//  ModelData::dependencies'e yazılır (dışa aktarma bunları da paketler).
//
//  Desteklenmeyenler açık bir hata iletisiyle reddedilir: Draco/meshopt
//  sıkıştırması, KTX2/WebP dokular. Nokta/çizgi primitifleri atlanır.
// ══════════════════════════════════════════════════════════════════════════════
namespace ModelLoader {

// Uzantıdan: .gltf, .glb, .obj (harf duyarsız).
bool isModelFile(const std::string& path);

bool load(const std::string& path, ModelData& out, std::string& error);

// glTF dosya adındaki yüzde kaçışları ("ta%C5%9F%20duvar.png" → "taş duvar.png").
std::string decodeUri(const std::string& uri);

// MTL doku satırının değeri: "-o 0 0 -bm 2 doku dosyası.png" → dosya adı (+ -bm değeri).
std::string mtlTexture(const std::string& value, float* bumpScale = nullptr);

// Bellekteki içerikten (testler ve araçlar). path yalnız göreli dosyaları
// çözmek ve iletiler içindir.
bool loadGLTF(const std::string& path, const std::string& bytes, ModelData& out, std::string& error);
bool loadOBJ(const std::string& path, const std::string& text, ModelData& out, std::string& error);

}  // namespace ModelLoader

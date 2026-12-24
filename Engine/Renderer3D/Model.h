#pragma once
#include "Renderer3D/MeshData.h"
#include "Scene/Components/Render3DComponents.h"   // AlphaMode3D
#include "RHI/RHITypes.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  Model verisi (CPU) — bir model dosyasının (.gltf, .glb, .obj) ya da bir
//  ilkel şeklin bellekteki hali. Bütün mesh'lerin köşeleri tek dizidedir;
//  indeksler bu diziye göredir (alt mesh'ler firstIndex/indexCount ile
//  seçilir). GPU'ya MeshLibrary yükler; fizik ve editörün ışın seçimi
//  CPU verisini kullanır.
//
//  Kurallar: +Y yukarı, sağ el, metre; UV (0,0) resmin sol üstü (glTF).
//  Malzeme renkleri DOĞRUSALDIR (glTF çarpanları gibi).
//
//  İskelet ve animasyon (glTF): bir düğümün mesh'i bir deriye (skin) bağlıysa
//  köşeleri eklem düğümlerine (Vertex3D::joints/weights) göre bükülür;
//  animasyon kanalları düğümlerin konum, dönüş ve ölçeğini zamanla değiştirir
//  (iskeletsiz düğüm animasyonu da olur: pervane, kapı). Oynatma ve bükme
//  Renderer3D/ModelPose.h'dedir.
// ══════════════════════════════════════════════════════════════════════════════
struct ModelMaterial {
    std::string name;
    glm::vec4   baseColor{ 1.f };              // doğrusal rgb, a
    float       metallic = 0.f;
    float       roughness = 0.6f;
    glm::vec3   emissive{ 0.f };               // doğrusal
    float       normalScale = 1.f;
    AlphaMode3D alphaMode = AlphaMode3D::Opaque;
    float       alphaCutoff = 0.5f;
    bool        doubleSided = false;
    bool        unlit = false;
    bool        vertexColors = false;          // köşe renkleri çarpılır
    glm::vec4   uvTransform{ 1.f, 1.f, 0.f, 0.f };   // xy ölçek, zw kaydırma (glTF UV uzayında)
    SamplerCode sampler = makeSamplerCode(SamplerFilter::Linear, TextureWrap::Repeat);
    // Doku kaynakları (MaterialSlot3D sırası): dosya yolu (proje köküne göre)
    // ya da modelin içindeki resmin indeksi (images). İkisi de yoksa doku yok.
    std::string texturePaths[4];
    int         textureImages[4] = { -1, -1, -1, -1 };
};

struct ModelPrimitive {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    int           material = -1;   // -1: varsayılan malzeme
    Bounds3D      bounds = Bounds3D::empty();   // mesh uzayında
};

struct ModelMesh {
    std::string                 name;
    std::vector<ModelPrimitive> primitives;
    Bounds3D                    bounds = Bounds3D::empty();
    // Primitiflerin kullandığı köşe aralığı (finalize hesaplar).
    std::uint32_t               firstVertex = 0, vertexCount = 0;
};

struct ModelNode {
    std::string name;
    int         parent = -1;
    int         mesh = -1;          // -1: boş düğüm
    int         skin = -1;          // mesh'i bükülüyorsa ModelData::skins indeksi
    glm::mat4   local{ 1.f };
    glm::mat4   world{ 1.f };       // model uzayında (kökün dönüşümü dahil)
    // local'ın parçaları: animasyonsuz kanallar bu değerlerde kalır.
    glm::vec3   translation{ 0.f };
    glm::quat   rotation{ 1.f, 0.f, 0.f, 0.f };
    glm::vec3   scale{ 1.f };
};

// Deri: köşelerin bağlı olduğu eklemler (Vertex3D::joints bu listenin indeksidir).
struct ModelSkin {
    std::string            name;
    std::vector<int>       joints;        // düğüm indeksleri
    std::vector<glm::mat4> inverseBind;   // eklem başına: mesh uzayı → eklem uzayı
    // Bir köşenin ağırlıklı ekleminden en uzak mesafesi (bağlanma pozunda);
    // bükülmüş mesh'in sınır kutusu eklemlerin kutusu + bu pay olarak bulunur.
    float                  reach = 0.f;
};

enum class AnimPath3D : std::uint8_t { Translation = 0, Rotation, Scale };
enum class AnimInterp3D : std::uint8_t { Step = 0, Linear, CubicSpline };

// Bir düğümün bir özelliğinin zaman çizelgesi. Değerler: konum/ölçek xyz,
// dönüş birim kuaterniyon xyzw. CubicSpline'da anahtar başına üç değer
// (giriş teğeti, değer, çıkış teğeti; glTF sırası).
struct ModelChannel {
    int                    node = -1;
    AnimPath3D             path = AnimPath3D::Translation;
    AnimInterp3D           interp = AnimInterp3D::Linear;
    std::vector<float>     times;     // artan
    std::vector<glm::vec4> values;
};

struct ModelAnimation {
    std::string               name;
    float                     duration = 0.f;   // en uzun kanalın son anahtarı (sn)
    std::vector<ModelChannel> channels;
};

// Modelin içine gömülü resim (GLB ya da data: URI). PNG/JPEG baytları.
struct ModelImage {
    std::string                name;
    std::vector<unsigned char> encoded;
};

struct ModelData {
    std::string                 path;        // kaynak dosya ("" = ilkel şekil)
    std::vector<Vertex3D>       vertices;
    std::vector<std::uint32_t>  indices;
    std::vector<ModelMesh>      meshes;
    std::vector<ModelNode>      nodes;       // ebeveyn her zaman çocuktan önce
    std::vector<ModelMaterial>  materials;
    std::vector<ModelImage>     images;
    std::vector<ModelSkin>      skins;
    std::vector<ModelAnimation> animations;
    // İskeletli modelde köşelerin bağlanma pozundaki (mesh uzayı) hali; bükme
    // bunlardan yapılır. vertices ise dinlenme pozunda bükülmüş haldir (model
    // uzayı): GPU tamponu, ışın seçimi ve fizik onu kullanır. İskelet yoksa boş.
    std::vector<Vertex3D>       bindVertices;
    std::vector<std::string>    dependencies;   // okunan diğer dosyalar (.bin, .mtl, dokular)
    Bounds3D                    bounds = Bounds3D::empty();   // bütün düğümler, model uzayında

    // Düğümlerin world matrislerini, mesh'lerin köşe aralıklarını, derilerin
    // payını ve modelin sınırlarını hesaplar.
    void finalize();
    // Adıyla animasyon / düğüm (yoksa -1). Animasyon adı harf duyarlıdır.
    int findAnimation(const std::string& name) const;
    int findNode(const std::string& name) const;
    // Bükülen mesh'i olan bir düğüm var mı?
    bool skinned() const;
    // İlkel şekil: tek mesh, tek düğüm, varsayılan malzeme.
    static ModelData fromMesh(const MeshData& mesh, const std::string& name);
};

#pragma once
#include "RHI/RHI3D.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  MeshData — CPU tarafındaki 3D mesh (köşeler, üçgenler, sınır kutusu)
//
//  Kurallar (RHI3D.h ile aynı): sağ el, +Y yukarı, dışarıdan bakınca köşe sırası
//  saat yönünün tersi (CCW). UV (0,0) resmin SOL ÜST köşesidir (glTF kuralı);
//  teğetin w'si bitanjantın (resmin yukarı yönü) işaretidir.
//
//  Yerleşik şekiller (Primitives) birim boyutludur: küp 1×1×1, küre çapı 1,
//  düzlem 1×1 (XZ), silindir ve koni yüksekliği 1 ve çapı 1, kapsül yüksekliği 2
//  ve çapı 1 (karakter boyu). Boyut nesnenin ölçeğiyle verilir (Unity, Godot).
// ══════════════════════════════════════════════════════════════════════════════
struct Bounds3D {
    glm::vec3 min{ 0.f };
    glm::vec3 max{ 0.f };
    bool valid() const { return min.x <= max.x && min.y <= max.y && min.z <= max.z; }
    glm::vec3 center() const { return (min + max) * 0.5f; }
    glm::vec3 extent() const { return (max - min) * 0.5f; }
    // Dönüştürülmüş kutuyu örten eksen hizalı kutu (köşeler değil, eksen yöntemi).
    Bounds3D transformed(const glm::mat4& m) const;
    void expand(const glm::vec3& p);
    static Bounds3D empty();
};

struct MeshData {
    std::vector<Vertex3D>      vertices;
    std::vector<std::uint32_t> indices;   // üçgen listesi
    Bounds3D                   bounds = Bounds3D::empty();

    bool empty() const { return vertices.empty() || indices.size() < 3; }
    void computeBounds();
    // Köşe normallerini üçgenlerden yeniden hesaplar (alan ağırlıklı).
    void computeNormals();
    // UV'lerden teğet ve bitanjant işareti (Lengyel). UV'si olmayan (dejenere)
    // üçgenler normale dik keyfi bir teğet alır.
    void computeTangents();
    // İçerik tutarlı mı (indeksler köşe sayısının altında, 3'ün katı)?
    bool valid() const;
};

enum class PrimitiveShape : std::uint8_t { Cube = 0, Sphere, Plane, Cylinder, Capsule, Cone, Quad, Torus };
inline constexpr int kPrimitiveShapeCount = 8;

namespace Primitives {
MeshData cube();
MeshData sphere(int segments = 32, int rings = 16);
// XZ düzlemi, +Y'ye bakar; subdivisions: kenar başına parça.
MeshData plane(int subdivisions = 1);
MeshData cylinder(int segments = 32);
MeshData capsule(int segments = 32, int rings = 8);
MeshData cone(int segments = 32);
// XY düzlemi, +Z'ye bakar (sprite ve tabela); tek yüzlü.
MeshData quad();
// Halka: büyük yarıçap 0.375, tüp 0.125 (dış çap 1).
MeshData torus(int segments = 48, int sides = 16);
MeshData make(PrimitiveShape shape);
const char* key(PrimitiveShape shape);          // "cube", "sphere" ... (dosya adı)
bool parse(const std::string& text, PrimitiveShape& out);
}

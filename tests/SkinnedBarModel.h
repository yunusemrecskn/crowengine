#pragma once
// Testlerin ortak iskeletli modeli: bellekte kurulan iki kemikli glTF.
//
// Dikey çubuk: satırlar y = 0, 1, 2; sütunlar x = ±halfWidth (köşe = satır*2 +
// sütun). Alt satır "Kök" kemiğine, üst satır "Uç" kemiğine, ortası ikisine
// yarı yarıya bağlı. Bükülen mesh'in düğümünde x = 5 kaydırma var (glTF
// kuralı gereği yok sayılmalı). Klipler (1 sn): "Bük" Uç'u Z çevresinde 90°
// döndürür (doğrusal), "Kay" Kök'ü 2 m kaydırır (basamak), "Eğri" Kök'ü kübik
// eğriyle yükseltir (ikinci anahtarın giriş teğeti (4, 0, 0)).
// Kullanan: tests/test_skeletal3d.cpp, tests/render3d_checks.cpp
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace SkinnedBar {

inline std::string base64(const std::string& bin) {
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string enc;
    for (size_t i = 0; i < bin.size(); i += 3) {
        const unsigned v = (static_cast<unsigned char>(bin[i]) << 16) |
                           (i + 1 < bin.size() ? static_cast<unsigned char>(bin[i + 1]) << 8 : 0) |
                           (i + 2 < bin.size() ? static_cast<unsigned char>(bin[i + 2]) : 0);
        enc += b64[(v >> 18) & 63];
        enc += b64[(v >> 12) & 63];
        enc += i + 1 < bin.size() ? b64[(v >> 6) & 63] : '=';
        enc += i + 2 < bin.size() ? b64[v & 63] : '=';
    }
    return enc;
}

// Gömülü tek buffer'lı glTF kurucusu: her veri parçası bir bufferView + accessor.
struct GltfBuilder {
    std::string bin, views, accessors;
    int count = 0;
    template <typename T>
    int add(const std::vector<T>& data, int componentType, const char* type, size_t elements,
            const std::string& extra = {}) {
        while (bin.size() % 4) bin.push_back('\0');
        const size_t offset = bin.size();
        bin.append(reinterpret_cast<const char*>(data.data()), data.size() * sizeof(T));
        if (count) { views += ","; accessors += ","; }
        views += "{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
                 ",\"byteLength\":" + std::to_string(data.size() * sizeof(T)) + "}";
        accessors += "{\"bufferView\":" + std::to_string(count) + ",\"componentType\":" +
                     std::to_string(componentType) + ",\"count\":" + std::to_string(elements) +
                     ",\"type\":\"" + type + "\"" + extra + "}";
        return count++;
    }
};

// Dikey çubuk: satırlar y = 0, 1, 2; sütunlar x = ±0,1. Köşe = satır*2 + sütun.
inline std::string gltf(float halfWidth = 0.1f, bool unlitGreen = false) {
    GltfBuilder b;
    std::vector<float> pos;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 2; ++c) { pos.push_back(c ? halfWidth : -halfWidth); pos.push_back(float(r)); pos.push_back(0.f); }
    std::vector<std::uint8_t> joints;
    std::vector<float> weights;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 2; ++c) {
            joints.insert(joints.end(), { 0, 1, 0, 0 });
            const float w1 = r * 0.5f;   // alt satır Kök, orta yarı yarıya, üst Uç
            weights.insert(weights.end(), { 1.f - w1, w1, 0.f, 0.f });
        }
    std::vector<std::uint16_t> idx;
    for (std::uint16_t r = 0; r < 2; ++r) {
        const std::uint16_t a = r * 2;
        idx.insert(idx.end(), { a, std::uint16_t(a + 1), std::uint16_t(a + 3), std::uint16_t(a + 3),
                                std::uint16_t(a + 2), a });
    }
    // Bağlanma matrislerinin tersi: Kök birim, Uç (0, -1, 0) kaydırma (sütun öncelikli).
    std::vector<float> ibm(32, 0.f);
    for (int m = 0; m < 2; ++m)
        for (int d = 0; d < 4; ++d) ibm[m * 16 + d * 5] = 1.f;
    ibm[16 + 13] = -1.f;
    const std::vector<float> times = { 0.f, 1.f };
    const float h = std::sqrt(0.5f);
    const std::vector<float> rot = { 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, h, h };   // birim → Z çevresinde 90°
    const std::vector<float> slide = { 0.f, 0.f, 0.f, 2.f, 0.f, 0.f };
    // Kübik: (giriş teğeti, değer, çıkış teğeti) × 2. İkinci anahtarın giriş teğeti (4, 0, 0).
    const std::vector<float> curve = { 0, 0, 0, 0, 0, 0, 0, 0, 0,  4, 0, 0, 0, 4, 0, 0, 0, 0 };

    const std::string w = std::to_string(halfWidth);
    const int aPos = b.add(pos, 5126, "VEC3", 6, ",\"min\":[-" + w + ",0,0],\"max\":[" + w + ",2,0]");
    const int aJoint = b.add(joints, 5121, "VEC4", 6);
    const int aWeight = b.add(weights, 5126, "VEC4", 6);
    const int aIdx = b.add(idx, 5123, "SCALAR", 12);
    const int aIbm = b.add(ibm, 5126, "MAT4", 2);
    const int aTime = b.add(times, 5126, "SCALAR", 2, R"(,"min":[0],"max":[1])");
    const int aRot = b.add(rot, 5126, "VEC4", 2);
    const int aSlide = b.add(slide, 5126, "VEC3", 2);
    const int aCurve = b.add(curve, 5126, "VEC3", 6);
    auto n = [](int v) { return std::to_string(v); };
    return std::string(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,2]}],
        "nodes":[{"name":"Kök","children":[1]},{"name":"Uç","translation":[0,1,0]},
                 {"name":"Çubuk","mesh":0,"skin":0,"translation":[5,0,0]}],
        "skins":[{"name":"İskelet","joints":[0,1],"inverseBindMatrices":)") + n(aIbm) + R"(}],
        "meshes":[{"name":"Çubuk","primitives":[{"attributes":{"POSITION":)" + n(aPos) +
           R"(,"JOINTS_0":)" + n(aJoint) + R"(,"WEIGHTS_0":)" + n(aWeight) + R"(},"indices":)" + n(aIdx) +
           (unlitGreen ? R"(,"material":0}]}],
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1]},"extensions":{"KHR_materials_unlit":{}}}],)"
                       : R"(}]}],)") + R"(
        "animations":[
          {"name":"Bük","samplers":[{"input":)" + n(aTime) + R"(,"output":)" + n(aRot) + R"(}],
           "channels":[{"sampler":0,"target":{"node":1,"path":"rotation"}}]},
          {"name":"Kay","samplers":[{"input":)" + n(aTime) + R"(,"output":)" + n(aSlide) + R"(,"interpolation":"STEP"}],
           "channels":[{"sampler":0,"target":{"node":0,"path":"translation"}}]},
          {"name":"Eğri","samplers":[{"input":)" + n(aTime) + R"(,"output":)" + n(aCurve) + R"(,"interpolation":"CUBICSPLINE"}],
           "channels":[{"sampler":0,"target":{"node":0,"path":"translation"}}]}],
        "buffers":[{"byteLength":)" + n(int(b.bin.size())) + R"(,"uri":"data:application/octet-stream;base64,)" +
           base64(b.bin) + R"("}],
        "bufferViews":[)" + b.views + R"(],
        "accessors":[)" + b.accessors + "]}";
}

}  // namespace SkinnedBar

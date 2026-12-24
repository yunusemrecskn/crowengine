#include "Renderer3D/ModelLoader.h"
#include "Renderer3D/ModelPose.h"
#include "Core/VirtualFS.h"
#include "Core/Log.h"
#include "nlohmann/json.hpp"
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace {
using json = nlohmann::json;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool endsWith(const std::string& s, const char* suffix) {
    const size_t n = std::strlen(suffix);
    return s.size() >= n && lower(s.substr(s.size() - n)) == suffix;
}

std::string directoryOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

// "a/b/../c.png" → "a/c.png"; ayraç '/'.
std::string joinPath(const std::string& dir, const std::string& rel) {
    std::string path = rel;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && (path[0] == '/' || (path.size() > 1 && path[1] == ':'))) return VirtualFS::normalize(path);
    return VirtualFS::normalize(dir + path);
}

float srgbToLinear(float c) { return std::pow(std::max(c, 0.f), 2.2f); }

bool base64Decode(const std::string& in, size_t start, std::string& out) {
    static const auto table = [] {
        std::array<int, 256> t{};
        t.fill(-1);
        const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) t[static_cast<unsigned char>(chars[i])] = i;
        t[static_cast<unsigned char>('-')] = 62;   // URL güvenli
        t[static_cast<unsigned char>('_')] = 63;
        return t;
    }();
    out.clear();
    out.reserve((in.size() - start) * 3 / 4);
    unsigned buffer = 0;
    int bits = 0;
    for (size_t i = start; i < in.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '=' ) break;
        if (std::isspace(c)) continue;
        const int v = table[c];
        if (v < 0) return false;
        buffer = (buffer << 6) | static_cast<unsigned>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xffu));
        }
    }
    return true;
}

// data:[<mime>][;base64],<veri>
bool decodeDataUri(const std::string& uri, std::string& out, std::string* mime = nullptr) {
    if (uri.compare(0, 5, "data:") != 0) return false;
    const size_t comma = uri.find(',');
    if (comma == std::string::npos) return false;
    const std::string header = uri.substr(5, comma - 5);
    if (mime) *mime = header.substr(0, header.find(';'));
    if (header.find(";base64") == std::string::npos) {
        out = ModelLoader::decodeUri(uri.substr(comma + 1));
        return true;
    }
    return base64Decode(uri, comma + 1, out);
}

std::uint32_t packColor(const glm::vec4& c) {
    auto b = [](float v) {
        return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
    };
    return b(c.r) | (b(c.g) << 8) | (b(c.b) << 16) | (b(c.a) << 24);
}

// Bir primitifin köşelerinden normal/tanjant üretir (yalnız eksikse).
void completePrimitive(ModelData& m, std::uint32_t firstVertex, std::uint32_t vertexCount,
                       std::uint32_t firstIndex, std::uint32_t indexCount, bool normals, bool tangents) {
    if (!normals && !tangents) return;
    MeshData tmp;
    tmp.vertices.assign(m.vertices.begin() + firstVertex, m.vertices.begin() + firstVertex + vertexCount);
    tmp.indices.reserve(indexCount);
    for (std::uint32_t i = 0; i < indexCount; ++i) tmp.indices.push_back(m.indices[firstIndex + i] - firstVertex);
    if (normals) tmp.computeNormals();
    if (tangents) tmp.computeTangents();
    std::copy(tmp.vertices.begin(), tmp.vertices.end(), m.vertices.begin() + firstVertex);
}

// ═══════════════════════════════════════════════════════════════════════════
//  glTF 2.0
// ═══════════════════════════════════════════════════════════════════════════
struct Gltf {
    std::string path, dir;
    json doc;
    std::vector<std::string> buffers;
    ModelData* out = nullptr;
    std::string error;
    std::map<int, int> imageMap;   // glTF resim → ModelData::images / -2 dosya
    std::vector<int> nodeMap;      // glTF düğümü → ModelData::nodes (-1: sahnede değil)

    bool fail(const std::string& message) {
        if (error.empty()) error = message;
        return false;
    }
};

const json* member(const json& object, const char* key) {
    if (!object.is_object()) return nullptr;
    const auto it = object.find(key);
    return it == object.end() ? nullptr : &*it;
}

int intOf(const json& object, const char* key, int fallback) {
    const json* v = member(object, key);
    return v && v->is_number_integer() ? v->get<int>() : (v && v->is_number() ? static_cast<int>(v->get<double>()) : fallback);
}

float floatOf(const json& object, const char* key, float fallback) {
    const json* v = member(object, key);
    return v && v->is_number() ? v->get<float>() : fallback;
}

const json* arrayAt(const json& doc, const char* key, int index) {
    const json* a = member(doc, key);
    if (!a || !a->is_array() || index < 0 || static_cast<size_t>(index) >= a->size()) return nullptr;
    return &(*a)[static_cast<size_t>(index)];
}

template <int N> glm::vec<N, float, glm::defaultp> vecOf(const json& object, const char* key,
                                                        glm::vec<N, float, glm::defaultp> fallback) {
    const json* v = member(object, key);
    if (!v || !v->is_array() || v->size() != N) return fallback;
    for (int i = 0; i < N; ++i)
        if ((*v)[static_cast<size_t>(i)].is_number()) fallback[i] = (*v)[static_cast<size_t>(i)].get<float>();
    return fallback;
}

int componentSize(int type) {
    switch (type) {
    case 5120: case 5121: return 1;
    case 5122: case 5123: return 2;
    case 5125: case 5126: return 4;
    default: return 0;
    }
}

int componentCount(const std::string& type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT2") return 4;
    if (type == "MAT3") return 9;
    if (type == "MAT4") return 16;
    return 0;
}

struct Accessor {
    const unsigned char* data = nullptr;   // nullptr: bütün değerler sıfır
    size_t stride = 0, count = 0;
    int    componentType = 0, components = 0;
    bool   normalized = false;

    // c, türün bileşen sayısından küçük olmalı; değilse 0 (öğenin dışı okunmaz).
    float get(size_t i, int c) const {
        if (!data || c >= components) return 0.f;
        const unsigned char* p = data + i * stride + static_cast<size_t>(c * componentSize(componentType));
        switch (componentType) {
        case 5126: { float f; std::memcpy(&f, p, 4); return f; }
        case 5120: { const auto v = static_cast<std::int8_t>(*p); return normalized ? std::max(v / 127.f, -1.f) : v; }
        case 5121: { const auto v = *p; return normalized ? v / 255.f : v; }
        case 5122: { std::int16_t v; std::memcpy(&v, p, 2); return normalized ? std::max(v / 32767.f, -1.f) : v; }
        case 5123: { std::uint16_t v; std::memcpy(&v, p, 2); return normalized ? v / 65535.f : v; }
        case 5125: { std::uint32_t v; std::memcpy(&v, p, 4); return static_cast<float>(v); }
        default: return 0.f;
        }
    }
    std::uint32_t getUint(size_t i, int c = 0) const {
        if (!data || c >= components) return 0;
        const unsigned char* p = data + i * stride + static_cast<size_t>(c * componentSize(componentType));
        switch (componentType) {
        case 5121: return *p;
        case 5123: { std::uint16_t v; std::memcpy(&v, p, 2); return v; }
        case 5125: { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
        default: return static_cast<std::uint32_t>(std::max(0.f, get(i, c)));
        }
    }
};

bool accessor(Gltf& g, int index, Accessor& a) {
    const json* acc = arrayAt(g.doc, "accessors", index);
    if (!acc) return g.fail("geçersiz accessor " + std::to_string(index));
    if (member(*acc, "sparse")) return g.fail("seyrek (sparse) accessor desteklenmiyor");
    a.componentType = intOf(*acc, "componentType", 0);
    const json* type = member(*acc, "type");
    a.components = type && type->is_string() ? componentCount(type->get<std::string>()) : 0;
    const int csize = componentSize(a.componentType);
    if (!csize || !a.components) return g.fail("accessor " + std::to_string(index) + ": bilinmeyen tür");
    const json* norm = member(*acc, "normalized");
    a.normalized = norm && norm->is_boolean() && norm->get<bool>();
    const int count = intOf(*acc, "count", -1);
    if (count < 0) return g.fail("accessor " + std::to_string(index) + ": count yok");
    a.count = static_cast<size_t>(count);
    const size_t elementSize = static_cast<size_t>(csize * a.components);
    const int viewIndex = intOf(*acc, "bufferView", -1);
    if (viewIndex < 0) {   // tamamen sıfır
        a.data = nullptr;
        a.stride = elementSize;
        return true;
    }
    const json* view = arrayAt(g.doc, "bufferViews", viewIndex);
    if (!view) return g.fail("geçersiz bufferView " + std::to_string(viewIndex));
    const int buffer = intOf(*view, "buffer", -1);
    if (buffer < 0 || static_cast<size_t>(buffer) >= g.buffers.size())
        return g.fail("bufferView " + std::to_string(viewIndex) + ": geçersiz buffer");
    const size_t viewOffset = static_cast<size_t>(std::max(0, intOf(*view, "byteOffset", 0)));
    const size_t viewLength = static_cast<size_t>(std::max(0, intOf(*view, "byteLength", 0)));
    const size_t accOffset = static_cast<size_t>(std::max(0, intOf(*acc, "byteOffset", 0)));
    const int stride = intOf(*view, "byteStride", 0);
    a.stride = stride > 0 ? static_cast<size_t>(stride) : elementSize;
    const std::string& bytes = g.buffers[static_cast<size_t>(buffer)];
    if (viewOffset + viewLength > bytes.size())
        return g.fail("bufferView " + std::to_string(viewIndex) + " buffer'ın dışına taşıyor");
    if (a.count > 0 && accOffset + a.stride * (a.count - 1) + elementSize > viewLength)
        return g.fail("accessor " + std::to_string(index) + " bufferView'ın dışına taşıyor");
    a.data = reinterpret_cast<const unsigned char*>(bytes.data()) + viewOffset + accOffset;
    return true;
}

// Doku kaynağı: dosya yolu ya da gömülü resim (ModelData::images).
void textureSource(Gltf& g, const json& textureInfo, ModelMaterial& mat, int slot, SamplerCode* sampler) {
    const int texIndex = intOf(textureInfo, "index", -1);
    const json* tex = arrayAt(g.doc, "textures", texIndex);
    if (!tex) return;
    if (intOf(textureInfo, "texCoord", 0) != 0)
        LOG_WARN("Model '" << g.path << "': yalnız ilk UV kümesi destekleniyor (TEXCOORD_0)");
    int source = intOf(*tex, "source", -1);
    if (const json* ext = member(*tex, "extensions"); ext && (member(*ext, "KHR_texture_basisu") ||
                                                             member(*ext, "EXT_texture_webp"))) {
        if (source < 0) {
            LOG_WARN("Model '" << g.path << "': KTX2/WebP doku desteklenmiyor, doku atlandı");
            return;
        }
    }
    const json* image = arrayAt(g.doc, "images", source);
    if (!image) return;
    if (sampler) {
        const json* s = arrayAt(g.doc, "samplers", intOf(*tex, "sampler", -1));
        const int mag = s ? intOf(*s, "magFilter", 9729) : 9729;
        const int wrapS = s ? intOf(*s, "wrapS", 10497) : 10497;
        const TextureWrap wrap = wrapS == 33071 ? TextureWrap::Clamp
                               : wrapS == 33648 ? TextureWrap::Mirror : TextureWrap::Repeat;
        *sampler = makeSamplerCode(mag == 9728 ? SamplerFilter::Nearest : SamplerFilter::Linear, wrap);
    }
    const json* uri = member(*image, "uri");
    if (uri && uri->is_string() && uri->get<std::string>().compare(0, 5, "data:") != 0) {
        const std::string file = joinPath(g.dir, ModelLoader::decodeUri(uri->get<std::string>()));
        const std::string ext = lower(file.substr(file.find_last_of('.') == std::string::npos ? file.size()
                                                                                              : file.find_last_of('.')));
        if (ext == ".ktx2" || ext == ".webp" || ext == ".dds") {
            LOG_WARN("Model '" << g.path << "': '" << file << "' biçimi desteklenmiyor (PNG/JPEG kullanın)");
            return;
        }
        mat.texturePaths[slot] = file;
        if (std::find(g.out->dependencies.begin(), g.out->dependencies.end(), file) == g.out->dependencies.end())
            g.out->dependencies.push_back(file);
        return;
    }
    // Gömülü resim: bir kez çözülür, malzemeler aynı indeksi paylaşır.
    if (const auto found = g.imageMap.find(source); found != g.imageMap.end()) {
        mat.textureImages[slot] = found->second;
        return;
    }
    ModelImage img;
    const json* name = member(*image, "name");
    img.name = name && name->is_string() ? name->get<std::string>() : "image" + std::to_string(source);
    std::string bytes;
    if (uri && uri->is_string()) {
        if (!decodeDataUri(uri->get<std::string>(), bytes)) {
            LOG_WARN("Model '" << g.path << "': resim " << source << " çözülemedi");
            return;
        }
    } else {
        const json* view = arrayAt(g.doc, "bufferViews", intOf(*image, "bufferView", -1));
        if (!view) return;
        const int buffer = intOf(*view, "buffer", -1);
        if (buffer < 0 || static_cast<size_t>(buffer) >= g.buffers.size()) return;
        const size_t off = static_cast<size_t>(std::max(0, intOf(*view, "byteOffset", 0)));
        const size_t len = static_cast<size_t>(std::max(0, intOf(*view, "byteLength", 0)));
        const std::string& b = g.buffers[static_cast<size_t>(buffer)];
        if (off + len > b.size()) return;
        bytes = b.substr(off, len);
    }
    img.encoded.assign(bytes.begin(), bytes.end());
    const int index = static_cast<int>(g.out->images.size());
    g.out->images.push_back(std::move(img));
    g.imageMap[source] = index;
    mat.textureImages[slot] = index;
}

void readMaterials(Gltf& g) {
    const json* materials = member(g.doc, "materials");
    if (!materials || !materials->is_array()) return;
    for (const json& m : *materials) {
        ModelMaterial mat;
        mat.metallic = 1.f;   // glTF varsayılanları
        mat.roughness = 1.f;
        if (const json* name = member(m, "name"); name && name->is_string()) mat.name = name->get<std::string>();
        if (const json* pbr = member(m, "pbrMetallicRoughness")) {
            mat.baseColor = vecOf<4>(*pbr, "baseColorFactor", glm::vec4(1.f));
            mat.metallic = std::clamp(floatOf(*pbr, "metallicFactor", 1.f), 0.f, 1.f);
            mat.roughness = std::clamp(floatOf(*pbr, "roughnessFactor", 1.f), 0.f, 1.f);
            if (const json* t = member(*pbr, "baseColorTexture")) {
                textureSource(g, *t, mat, 0, &mat.sampler);
                if (const json* ext = member(*t, "extensions"))
                    if (const json* tt = member(*ext, "KHR_texture_transform")) {
                        const glm::vec2 offset = vecOf<2>(*tt, "offset", glm::vec2(0.f));
                        const glm::vec2 scale = vecOf<2>(*tt, "scale", glm::vec2(1.f));
                        mat.uvTransform = { scale.x, scale.y, offset.x, offset.y };
                        if (floatOf(*tt, "rotation", 0.f) != 0.f)
                            LOG_WARN("Model '" << g.path << "': doku döndürmesi (KHR_texture_transform rotation) yok sayıldı");
                    }
            }
            if (const json* t = member(*pbr, "metallicRoughnessTexture")) textureSource(g, *t, mat, 2, nullptr);
        }
        if (const json* t = member(m, "normalTexture")) {
            textureSource(g, *t, mat, 1, nullptr);
            mat.normalScale = floatOf(*t, "scale", 1.f);
        }
        if (const json* t = member(m, "emissiveTexture")) textureSource(g, *t, mat, 3, nullptr);
        mat.emissive = vecOf<3>(m, "emissiveFactor", glm::vec3(0.f));
        if (const json* mode = member(m, "alphaMode"); mode && mode->is_string()) {
            const std::string v = mode->get<std::string>();
            mat.alphaMode = v == "MASK" ? AlphaMode3D::Cutout : v == "BLEND" ? AlphaMode3D::Blend : AlphaMode3D::Opaque;
        }
        mat.alphaCutoff = floatOf(m, "alphaCutoff", 0.5f);
        if (const json* ds = member(m, "doubleSided"); ds && ds->is_boolean()) mat.doubleSided = ds->get<bool>();
        if (const json* ext = member(m, "extensions")) {
            if (member(*ext, "KHR_materials_unlit")) mat.unlit = true;
            if (const json* es = member(*ext, "KHR_materials_emissive_strength"))
                mat.emissive *= std::max(0.f, floatOf(*es, "emissiveStrength", 1.f));
        }
        g.out->materials.push_back(std::move(mat));
    }
}

bool readMeshes(Gltf& g) {
    const json* meshes = member(g.doc, "meshes");
    if (!meshes || !meshes->is_array()) return true;
    bool warnedMode = false;
    for (const json& jm : *meshes) {
        ModelMesh mesh;
        if (const json* name = member(jm, "name"); name && name->is_string()) mesh.name = name->get<std::string>();
        const json* prims = member(jm, "primitives");
        if (prims && prims->is_array())
            for (const json& jp : *prims) {
                const int mode = intOf(jp, "mode", 4);
                if (mode != 4 && mode != 5 && mode != 6) {
                    if (!warnedMode) LOG_WARN("Model '" << g.path << "': nokta/çizgi primitifleri atlandı");
                    warnedMode = true;
                    continue;
                }
                if (const json* ext = member(jp, "extensions"); ext && member(*ext, "KHR_draco_mesh_compression"))
                    return g.fail("Draco sıkıştırmalı mesh desteklenmiyor (sıkıştırmadan dışa aktarın)");
                const json* attrs = member(jp, "attributes");
                if (!attrs || !attrs->is_object()) continue;
                Accessor pos, nrm, uv, tan, col, jnt, wgt, idx;
                if (!accessor(g, intOf(*attrs, "POSITION", -1), pos)) return false;
                if (pos.components != 3) return g.fail("POSITION VEC3 olmalı");
                const bool hasNormal = member(*attrs, "NORMAL") && accessor(g, intOf(*attrs, "NORMAL", -1), nrm);
                const bool hasUV = member(*attrs, "TEXCOORD_0") && accessor(g, intOf(*attrs, "TEXCOORD_0", -1), uv);
                const bool hasTangent = member(*attrs, "TANGENT") && accessor(g, intOf(*attrs, "TANGENT", -1), tan);
                const bool hasColor = member(*attrs, "COLOR_0") && accessor(g, intOf(*attrs, "COLOR_0", -1), col);
                const bool hasJoints = member(*attrs, "JOINTS_0") && accessor(g, intOf(*attrs, "JOINTS_0", -1), jnt);
                const bool hasWeights = member(*attrs, "WEIGHTS_0") && accessor(g, intOf(*attrs, "WEIGHTS_0", -1), wgt);
                if (!g.error.empty()) return false;
                // Öznitelikler glTF'in istediği türde olmalı (okuma sabit bileşen sayısıyla).
                if (hasNormal && nrm.components != 3) return g.fail("NORMAL VEC3 olmalı");
                if (hasUV && uv.components != 2) return g.fail("TEXCOORD_0 VEC2 olmalı");
                if (hasTangent && tan.components != 4) return g.fail("TANGENT VEC4 olmalı");
                if (hasColor && col.components != 3 && col.components != 4) return g.fail("COLOR_0 VEC3 ya da VEC4 olmalı");
                if (hasJoints && jnt.components != 4) return g.fail("JOINTS_0 VEC4 olmalı");
                if (hasWeights && wgt.components != 4) return g.fail("WEIGHTS_0 VEC4 olmalı");
                const size_t n = pos.count;
                auto sameCount = [&](bool has, const Accessor& a) { return !has || a.count == n; };
                if (!sameCount(hasNormal, nrm) || !sameCount(hasUV, uv) || !sameCount(hasTangent, tan) ||
                    !sameCount(hasColor, col) || !sameCount(hasJoints, jnt) || !sameCount(hasWeights, wgt))
                    return g.fail("bir primitifin öznitelik sayıları farklı");
                if (n == 0) continue;
                if (g.out->vertices.size() + n > 0xffffffffull) return g.fail("model çok büyük");
                const auto base = static_cast<std::uint32_t>(g.out->vertices.size());
                g.out->vertices.reserve(g.out->vertices.size() + n);
                for (size_t i = 0; i < n; ++i) {
                    Vertex3D v;
                    v.position = { pos.get(i, 0), pos.get(i, 1), pos.get(i, 2) };
                    if (hasNormal) v.normal = { nrm.get(i, 0), nrm.get(i, 1), nrm.get(i, 2) };
                    if (hasUV) v.uv = { uv.get(i, 0), uv.get(i, 1) };
                    if (hasTangent) v.tangent = { tan.get(i, 0), tan.get(i, 1), tan.get(i, 2), tan.get(i, 3) };
                    if (hasColor)
                        v.color = packColor({ col.get(i, 0), col.get(i, 1), col.get(i, 2),
                                              col.components == 4 ? col.get(i, 3) : 1.f });
                    if (hasJoints)
                        v.joints = std::min(jnt.getUint(i, 0), 255u) | (std::min(jnt.getUint(i, 1), 255u) << 8) |
                                   (std::min(jnt.getUint(i, 2), 255u) << 16) | (std::min(jnt.getUint(i, 3), 255u) << 24);
                    if (hasWeights) v.weights = { wgt.get(i, 0), wgt.get(i, 1), wgt.get(i, 2), wgt.get(i, 3) };
                    g.out->vertices.push_back(v);
                }
                // İndeksler (yoksa sıralı); şerit ve yelpaze üçgen listesine çevrilir.
                std::vector<std::uint32_t> local;
                if (member(jp, "indices")) {
                    if (!accessor(g, intOf(jp, "indices", -1), idx)) return false;
                    local.resize(idx.count);
                    for (size_t i = 0; i < idx.count; ++i) local[i] = idx.getUint(i);
                } else {
                    local.resize(n);
                    for (size_t i = 0; i < n; ++i) local[i] = static_cast<std::uint32_t>(i);
                }
                if (mode != 4) {
                    std::vector<std::uint32_t> list;
                    for (size_t i = 2; i < local.size(); ++i) {
                        if (mode == 5) {   // şerit: tek üçgenlerde sıra çevrilir
                            if (i % 2 == 0) list.insert(list.end(), { local[i - 2], local[i - 1], local[i] });
                            else list.insert(list.end(), { local[i - 1], local[i - 2], local[i] });
                        } else {
                            list.insert(list.end(), { local[0], local[i - 1], local[i] });
                        }
                    }
                    local.swap(list);
                }
                local.resize(local.size() - local.size() % 3);
                for (std::uint32_t i : local)
                    if (i >= n) return g.fail("indeks köşe sayısını aşıyor");
                ModelPrimitive prim;
                prim.firstIndex = static_cast<std::uint32_t>(g.out->indices.size());
                prim.indexCount = static_cast<std::uint32_t>(local.size());
                prim.material = intOf(jp, "material", -1);
                if (prim.material >= static_cast<int>(g.out->materials.size())) prim.material = -1;
                for (std::uint32_t i : local) g.out->indices.push_back(base + i);
                const bool wantsTangents = !hasTangent && prim.material >= 0 &&
                    (!g.out->materials[static_cast<size_t>(prim.material)].texturePaths[1].empty() ||
                     g.out->materials[static_cast<size_t>(prim.material)].textureImages[1] >= 0);
                completePrimitive(*g.out, base, static_cast<std::uint32_t>(n), prim.firstIndex, prim.indexCount,
                                  !hasNormal, wantsTangents);
                if (hasColor && prim.material >= 0) g.out->materials[static_cast<size_t>(prim.material)].vertexColors = true;
                for (std::uint32_t i : local) prim.bounds.expand(g.out->vertices[base + i].position);
                if (prim.indexCount == 0) continue;
                if (prim.bounds.valid()) {
                    mesh.bounds.expand(prim.bounds.min);
                    mesh.bounds.expand(prim.bounds.max);
                }
                mesh.primitives.push_back(prim);
            }
        g.out->meshes.push_back(std::move(mesh));
    }
    return true;
}

// Matrisi konum, dönüş ve ölçeğe ayırır (kayma/perspektif yok sayılır).
void decomposeTRS(const glm::mat4& m, glm::vec3& t, glm::quat& r, glm::vec3& s) {
    t = glm::vec3(m[3]);
    glm::vec3 c0(m[0]), c1(m[1]), c2(m[2]);
    s = { glm::length(c0), glm::length(c1), glm::length(c2) };
    if (glm::determinant(glm::mat3(m)) < 0.f) s.x = -s.x;
    const glm::mat3 rot(c0 / (s.x != 0.f ? s.x : 1.f), c1 / (s.y != 0.f ? s.y : 1.f), c2 / (s.z != 0.f ? s.z : 1.f));
    r = glm::normalize(glm::quat_cast(rot));
}

// Düğümün dönüşümü: matris ya da konum/dönüş/ölçek (glTF ikisinden birini verir).
glm::mat4 nodeMatrix(const json& node, ModelNode& out) {
    if (const json* m = member(node, "matrix"); m && m->is_array() && m->size() == 16) {
        float v[16];
        for (int i = 0; i < 16; ++i) v[i] = (*m)[static_cast<size_t>(i)].is_number() ? (*m)[static_cast<size_t>(i)].get<float>() : 0.f;
        const glm::mat4 matrix = glm::make_mat4(v);
        decomposeTRS(matrix, out.translation, out.rotation, out.scale);
        return matrix;
    }
    const glm::vec3 t = vecOf<3>(node, "translation", glm::vec3(0.f));
    const glm::vec4 r = vecOf<4>(node, "rotation", glm::vec4(0.f, 0.f, 0.f, 1.f));
    const glm::vec3 s = vecOf<3>(node, "scale", glm::vec3(1.f));
    glm::quat q(r.w, r.x, r.y, r.z);
    if (glm::length(q) < 1e-6f) q = glm::quat(1.f, 0.f, 0.f, 0.f);
    q = glm::normalize(q);
    out.translation = t;
    out.rotation = q;
    out.scale = s;
    return glm::translate(glm::mat4(1.f), t) * glm::mat4_cast(q) * glm::scale(glm::mat4(1.f), s);
}

void readNodes(Gltf& g) {
    const json* nodes = member(g.doc, "nodes");
    if (!nodes || !nodes->is_array()) {
        // Düğümsüz dosya: her mesh kendi düğümüyle.
        for (size_t i = 0; i < g.out->meshes.size(); ++i) {
            ModelNode n;
            n.name = g.out->meshes[i].name;
            n.mesh = static_cast<int>(i);
            g.out->nodes.push_back(n);
        }
        return;
    }
    const size_t count = nodes->size();
    g.nodeMap.assign(count, -1);
    std::vector<int> parent(count, -1);
    for (size_t i = 0; i < count; ++i)
        if (const json* kids = member((*nodes)[i], "children"); kids && kids->is_array())
            for (const json& k : *kids)
                if (k.is_number_integer() && k.get<int>() >= 0 && static_cast<size_t>(k.get<int>()) < count &&
                    parent[static_cast<size_t>(k.get<int>())] < 0 && static_cast<size_t>(k.get<int>()) != i)
                    parent[static_cast<size_t>(k.get<int>())] = static_cast<int>(i);
    std::vector<int> roots;
    const json* scenes = member(g.doc, "scenes");
    const int sceneIndex = intOf(g.doc, "scene", 0);
    if (scenes && scenes->is_array() && sceneIndex >= 0 && static_cast<size_t>(sceneIndex) < scenes->size()) {
        if (const json* list = member((*scenes)[static_cast<size_t>(sceneIndex)], "nodes"); list && list->is_array())
            for (const json& r : *list)
                if (r.is_number_integer() && r.get<int>() >= 0 && static_cast<size_t>(r.get<int>()) < count)
                    roots.push_back(r.get<int>());
    } else {
        for (size_t i = 0; i < count; ++i)
            if (parent[i] < 0) roots.push_back(static_cast<int>(i));
    }
    // Derinlik öncelikli: ebeveyn çocuktan önce. Döngüye karşı ziyaret kümesi.
    std::vector<char> visited(count, 0);
    struct Item { int node; int parentOut; };
    std::vector<Item> stack;
    for (auto it = roots.rbegin(); it != roots.rend(); ++it) stack.push_back({ *it, -1 });
    const int meshCount = static_cast<int>(g.out->meshes.size());
    while (!stack.empty()) {
        const Item item = stack.back();
        stack.pop_back();
        if (visited[static_cast<size_t>(item.node)]) continue;
        visited[static_cast<size_t>(item.node)] = 1;
        const json& jn = (*nodes)[static_cast<size_t>(item.node)];
        ModelNode n;
        if (const json* name = member(jn, "name"); name && name->is_string()) n.name = name->get<std::string>();
        n.parent = item.parentOut;
        n.mesh = intOf(jn, "mesh", -1);
        if (n.mesh >= meshCount) n.mesh = -1;
        n.skin = n.mesh >= 0 ? intOf(jn, "skin", -1) : -1;   // readSkins doğrular
        n.local = nodeMatrix(jn, n);
        const int self = static_cast<int>(g.out->nodes.size());
        g.nodeMap[static_cast<size_t>(item.node)] = self;
        g.out->nodes.push_back(std::move(n));
        if (const json* kids = member(jn, "children"); kids && kids->is_array())
            for (auto k = kids->rbegin(); k != kids->rend(); ++k)
                if (k->is_number_integer() && k->get<int>() >= 0 && static_cast<size_t>(k->get<int>()) < count)
                    stack.push_back({ k->get<int>(), self });
    }
}

// Deriler: eklem düğümleri ve ters bağlanma matrisleri (yoksa birim).
bool readSkins(Gltf& g) {
    const json* skins = member(g.doc, "skins");
    if (skins && skins->is_array()) {
        for (size_t si = 0; si < skins->size(); ++si) {
            const json& js = (*skins)[si];
            ModelSkin skin;
            if (const json* name = member(js, "name"); name && name->is_string()) skin.name = name->get<std::string>();
            const json* joints = member(js, "joints");
            if (!joints || !joints->is_array() || joints->empty())
                return g.fail("deri " + std::to_string(si) + ": eklem listesi yok");
            if (joints->size() > 256) return g.fail("deri " + std::to_string(si) + ": 256'dan çok eklem desteklenmiyor");
            for (const json& j : *joints) {
                const int index = j.is_number_integer() ? j.get<int>() : -1;
                if (index < 0 || static_cast<size_t>(index) >= g.nodeMap.size())
                    return g.fail("deri " + std::to_string(si) + ": geçersiz eklem düğümü");
                skin.joints.push_back(g.nodeMap[static_cast<size_t>(index)]);   // sahne dışı: -1 (birim)
            }
            skin.inverseBind.assign(skin.joints.size(), glm::mat4(1.f));
            if (member(js, "inverseBindMatrices")) {
                Accessor ibm;
                if (!accessor(g, intOf(js, "inverseBindMatrices", -1), ibm)) return false;
                if (ibm.components != 16 || ibm.count < skin.joints.size())
                    return g.fail("deri " + std::to_string(si) + ": ters bağlanma matrisleri eksik");
                for (size_t k = 0; k < skin.joints.size(); ++k) {
                    float v[16];
                    for (int c = 0; c < 16; ++c) v[c] = ibm.get(k, c);
                    skin.inverseBind[k] = glm::make_mat4(v);
                }
            }
            g.out->skins.push_back(std::move(skin));
        }
    }
    for (ModelNode& n : g.out->nodes)
        if (n.skin >= static_cast<int>(g.out->skins.size())) n.skin = -1;
    return true;
}

// Animasyonlar: düğümlerin konum/dönüş/ölçek kanalları. Morph hedefi
// ağırlıkları (weights) desteklenmez, atlanır.
bool readAnimations(Gltf& g) {
    const json* anims = member(g.doc, "animations");
    if (!anims || !anims->is_array()) return true;
    bool warnedWeights = false, warnedMissing = false;
    for (size_t ai = 0; ai < anims->size(); ++ai) {
        const json& ja = (*anims)[ai];
        ModelAnimation anim;
        if (const json* name = member(ja, "name"); name && name->is_string()) anim.name = name->get<std::string>();
        if (anim.name.empty()) anim.name = "Animasyon " + std::to_string(ai + 1);
        const json* samplers = member(ja, "samplers");
        const json* channels = member(ja, "channels");
        if (!samplers || !samplers->is_array() || !channels || !channels->is_array()) continue;
        for (const json& jc : *channels) {
            const json* target = member(jc, "target");
            if (!target) continue;
            const json* pathJ = member(*target, "path");
            const std::string path = pathJ && pathJ->is_string() ? pathJ->get<std::string>() : std::string();
            ModelChannel ch;
            if (path == "translation") ch.path = AnimPath3D::Translation;
            else if (path == "rotation") ch.path = AnimPath3D::Rotation;
            else if (path == "scale") ch.path = AnimPath3D::Scale;
            else {
                if (path == "weights" && !warnedWeights)
                    LOG_WARN("Model '" << g.path << "': morph hedefi animasyonu (weights) desteklenmiyor, atlandı");
                warnedWeights = warnedWeights || path == "weights";
                continue;
            }
            const int node = intOf(*target, "node", -1);
            if (node < 0 || static_cast<size_t>(node) >= g.nodeMap.size() || g.nodeMap[static_cast<size_t>(node)] < 0) {
                if (!warnedMissing) LOG_WARN("Model '" << g.path << "': sahnede olmayan düğümün animasyonu atlandı");
                warnedMissing = true;
                continue;
            }
            ch.node = g.nodeMap[static_cast<size_t>(node)];
            const json* sampler = arrayAt(ja, "samplers", intOf(jc, "sampler", -1));
            if (!sampler) return g.fail("animasyon '" + anim.name + "': geçersiz örnekleyici");
            const json* interpJ = member(*sampler, "interpolation");
            const std::string interp = interpJ && interpJ->is_string() ? interpJ->get<std::string>() : "LINEAR";
            ch.interp = interp == "STEP" ? AnimInterp3D::Step
                      : interp == "CUBICSPLINE" ? AnimInterp3D::CubicSpline : AnimInterp3D::Linear;
            Accessor in, outA;
            if (!accessor(g, intOf(*sampler, "input", -1), in) || !accessor(g, intOf(*sampler, "output", -1), outA))
                return false;
            const int want = ch.path == AnimPath3D::Rotation ? 4 : 3;
            const size_t perKey = ch.interp == AnimInterp3D::CubicSpline ? 3 : 1;
            if (in.components != 1 || outA.components != want || in.count == 0 || outA.count != in.count * perKey)
                return g.fail("animasyon '" + anim.name + "': anahtar sayıları uyuşmuyor");
            ch.times.resize(in.count);
            for (size_t k = 0; k < in.count; ++k) {
                ch.times[k] = in.get(k, 0);
                if (k > 0 && ch.times[k] < ch.times[k - 1])
                    return g.fail("animasyon '" + anim.name + "': zamanlar artan değil");
            }
            ch.values.resize(outA.count);
            for (size_t k = 0; k < outA.count; ++k) {
                glm::vec4 v(0.f);
                for (int c = 0; c < want; ++c) v[c] = outA.get(k, c);
                ch.values[k] = v;
            }
            anim.duration = std::max(anim.duration, ch.times.back());
            anim.channels.push_back(std::move(ch));
        }
        if (!anim.channels.empty()) g.out->animations.push_back(std::move(anim));
    }
    return true;
}

bool parseGlb(const std::string& bytes, std::string& jsonText, std::string& bin, std::string& error) {
    auto u32 = [&](size_t at) {
        std::uint32_t v = 0;
        std::memcpy(&v, bytes.data() + at, 4);
        return v;
    };
    if (bytes.size() < 20 || u32(0) != 0x46546C67u) { error = "GLB başlığı geçersiz"; return false; }
    if (u32(4) != 2) { error = "yalnız glTF 2.0 destekleniyor"; return false; }
    const size_t total = std::min<size_t>(u32(8), bytes.size());
    size_t at = 12;
    while (at + 8 <= total) {
        const size_t length = u32(at);
        const std::uint32_t type = u32(at + 4);
        if (at + 8 + length > total) { error = "GLB parçası dosyanın dışına taşıyor"; return false; }
        if (type == 0x4E4F534Au && jsonText.empty()) jsonText = bytes.substr(at + 8, length);
        else if (type == 0x004E4942u && bin.empty()) bin = bytes.substr(at + 8, length);
        at += 8 + ((length + 3) & ~size_t(3));
    }
    if (jsonText.empty()) { error = "GLB'de JSON parçası yok"; return false; }
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════
//  OBJ + MTL
// ═══════════════════════════════════════════════════════════════════════════
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

void loadMtl(const std::string& file, ModelData& out, std::map<std::string, int>& byName, const std::string& objPath) {
    if (std::find(out.dependencies.begin(), out.dependencies.end(), file) == out.dependencies.end())
        out.dependencies.push_back(file);
    std::string text;
    if (!VirtualFS::readFile(file, text)) {
        LOG_WARN("Model '" << objPath << "': malzeme dosyası okunamadı: " << file);
        return;
    }
    const std::string dir = directoryOf(file);
    ModelMaterial* mat = nullptr;
    bool keSet = false;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string key;
        in >> key;
        std::string rest;
        std::getline(in, rest);
        rest = trim(rest);
        if (key == "newmtl") {
            ModelMaterial m;
            m.name = rest;
            m.metallic = 0.f;
            m.roughness = 0.6f;
            byName[rest] = static_cast<int>(out.materials.size());
            out.materials.push_back(m);
            mat = &out.materials.back();
            keSet = false;
            continue;
        }
        if (!mat) continue;
        std::istringstream values(rest);
        float a = 0.f, b = 0.f, c = 0.f;
        auto addTexture = [&](int slot, const std::string& name) {
            if (name.empty()) return;
            const std::string path = joinPath(dir, name);
            mat->texturePaths[slot] = path;
            if (std::find(out.dependencies.begin(), out.dependencies.end(), path) == out.dependencies.end())
                out.dependencies.push_back(path);
        };
        if (key == "Kd" && (values >> a >> b >> c)) {
            mat->baseColor = { srgbToLinear(a), srgbToLinear(b), srgbToLinear(c), mat->baseColor.a };
        } else if (key == "d" && (values >> a)) {
            mat->baseColor.a = std::clamp(a, 0.f, 1.f);
        } else if (key == "Tr" && (values >> a)) {
            mat->baseColor.a = std::clamp(1.f - a, 0.f, 1.f);
        } else if (key == "Ke" && (values >> a >> b >> c)) {
            mat->emissive = { srgbToLinear(a), srgbToLinear(b), srgbToLinear(c) };
            keSet = true;
        } else if (key == "Ns" && (values >> a)) {
            mat->roughness = std::clamp(std::sqrt(2.f / (std::max(a, 0.f) + 2.f)), 0.04f, 1.f);
        } else if (key == "Pr" && (values >> a)) {
            mat->roughness = std::clamp(a, 0.f, 1.f);
        } else if (key == "Pm" && (values >> a)) {
            mat->metallic = std::clamp(a, 0.f, 1.f);
        } else if (key == "map_Kd") {
            addTexture(0, ModelLoader::mtlTexture(rest));
        } else if (key == "map_Bump" || key == "map_bump" || key == "bump" || key == "norm" || key == "map_Kn") {
            float scale = 1.f;
            addTexture(1, ModelLoader::mtlTexture(rest, &scale));
            mat->normalScale = scale;
        } else if (key == "map_Ke") {
            addTexture(3, ModelLoader::mtlTexture(rest));
            if (!keSet) mat->emissive = glm::vec3(1.f);
        }
    }
    for (ModelMaterial& m : out.materials)
        if (m.baseColor.a < 0.999f) m.alphaMode = AlphaMode3D::Blend;
}

struct ObjKey {
    int v, t, n;
    bool operator==(const ObjKey& o) const { return v == o.v && t == o.t && n == o.n; }
};
struct ObjKeyHash {
    size_t operator()(const ObjKey& k) const noexcept {
        return (static_cast<size_t>(k.v) * 73856093u) ^ (static_cast<size_t>(k.t) * 19349663u) ^
               (static_cast<size_t>(k.n) * 83492791u);
    }
};

}  // namespace

// ═══════════════════════════════════════════════════════════════════════════
namespace ModelLoader {

std::string decodeUri(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out.push_back(static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string mtlTexture(const std::string& rest, float* bumpScale) {
    std::istringstream in(rest);
    std::vector<std::string> tokens;
    for (std::string t; in >> t;) tokens.push_back(t);
    size_t i = 0;
    auto isNumber = [](const std::string& t) {
        char* end = nullptr;
        std::strtod(t.c_str(), &end);
        return end && *end == '\0' && !t.empty();
    };
    while (i < tokens.size() && tokens[i].size() > 1 && tokens[i][0] == '-' && !isNumber(tokens[i])) {
        const std::string opt = tokens[i++];
        if (opt == "-bm" && i < tokens.size() && bumpScale) *bumpScale = std::strtof(tokens[i].c_str(), nullptr);
        if (opt == "-blendu" || opt == "-blendv" || opt == "-cc" || opt == "-clamp" || opt == "-imfchan" ||
            opt == "-type") {
            ++i;   // tek argümanlı (sayı değil)
            continue;
        }
        while (i < tokens.size() && isNumber(tokens[i])) ++i;
    }
    std::string name;
    for (; i < tokens.size(); ++i) name += (name.empty() ? "" : " ") + tokens[i];
    return name;
}

bool isModelFile(const std::string& path) {
    return endsWith(path, ".gltf") || endsWith(path, ".glb") || endsWith(path, ".obj");
}

bool loadGLTF(const std::string& path, const std::string& bytes, ModelData& out, std::string& error) {
    out = ModelData{};
    out.path = path;
    Gltf g;
    g.path = path;
    g.dir = directoryOf(path);
    g.out = &out;
    std::string jsonText, glbBin;
    const bool binary = bytes.size() >= 4 && std::memcmp(bytes.data(), "glTF", 4) == 0;
    if (binary) {
        if (!parseGlb(bytes, jsonText, glbBin, error)) return false;
    }
    try {
        g.doc = json::parse(binary ? jsonText : bytes);
    } catch (const std::exception& e) {
        error = std::string("JSON çözümlenemedi: ") + e.what();
        return false;
    }
    if (!g.doc.is_object()) { error = "glTF kökü nesne değil"; return false; }
    if (const json* asset = member(g.doc, "asset")) {
        const json* version = member(*asset, "version");
        if (version && version->is_string() && version->get<std::string>().compare(0, 1, "2") != 0) {
            error = "yalnız glTF 2.0 destekleniyor";
            return false;
        }
    }
    static const std::set<std::string> supported = {
        "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_texture_transform",
        "KHR_mesh_quantization",
    };
    if (const json* required = member(g.doc, "extensionsRequired"); required && required->is_array())
        for (const json& e : *required)
            if (e.is_string() && !supported.count(e.get<std::string>())) {
                error = "gerekli uzantı desteklenmiyor: " + e.get<std::string>();
                return false;
            }
    // Buffer'lar: GLB'nin kendi parçası, data: URI ya da yanındaki dosya.
    if (const json* buffers = member(g.doc, "buffers"); buffers && buffers->is_array()) {
        for (size_t i = 0; i < buffers->size(); ++i) {
            const json& b = (*buffers)[i];
            const json* uri = member(b, "uri");
            std::string data;
            if (!uri) {
                if (!binary || i != 0) { error = "buffer " + std::to_string(i) + " için veri yok"; return false; }
                data = glbBin;
            } else if (!uri->is_string()) {
                error = "buffer uri metin değil";
                return false;
            } else if (uri->get<std::string>().compare(0, 5, "data:") == 0) {
                if (!decodeDataUri(uri->get<std::string>(), data)) { error = "buffer data: URI çözülemedi"; return false; }
            } else {
                const std::string file = joinPath(g.dir, ModelLoader::decodeUri(uri->get<std::string>()));
                out.dependencies.push_back(file);
                if (!VirtualFS::readFile(file, data)) { error = "buffer dosyası okunamadı: " + file; return false; }
            }
            const int length = intOf(b, "byteLength", -1);
            if (length >= 0 && static_cast<size_t>(length) > data.size()) {
                error = "buffer " + std::to_string(i) + " beklenenden kısa";
                return false;
            }
            g.buffers.push_back(std::move(data));
        }
    }
    readMaterials(g);
    if (!readMeshes(g)) { error = g.error; return false; }
    readNodes(g);
    if (!g.error.empty()) { error = g.error; return false; }
    if (!readSkins(g) || !readAnimations(g)) { error = g.error; return false; }
    if (out.indices.empty()) { error = "modelde çizilecek üçgen yok"; return false; }
    out.finalize();
    return true;
}

bool loadOBJ(const std::string& path, const std::string& text, ModelData& out, std::string& error) {
    out = ModelData{};
    out.path = path;
    const std::string dir = directoryOf(path);
    std::vector<glm::vec3> positions, colors, normals;
    std::vector<glm::vec2> uvs;
    bool anyColor = false;
    std::map<std::string, int> materialByName;
    std::unordered_map<ObjKey, std::uint32_t, ObjKeyHash> vertexOf;
    bool missingNormals = false;

    // Bir nesnenin yüzleri malzemeye göre toplanır; nesne kapanınca primitiflere döner.
    std::string meshName = "default";
    std::vector<std::pair<int, std::vector<std::uint32_t>>> groups;   // malzeme → indeksler (ilk kullanım sırası)
    int currentMaterial = -1;
    auto groupFor = [&](int material) -> std::vector<std::uint32_t>& {
        for (auto& g : groups)
            if (g.first == material) return g.second;
        groups.push_back({ material, {} });
        return groups.back().second;
    };
    auto closeMesh = [&] {
        ModelMesh mesh;
        mesh.name = meshName;
        for (auto& [material, indices] : groups) {
            if (indices.empty()) continue;
            ModelPrimitive prim;
            prim.firstIndex = static_cast<std::uint32_t>(out.indices.size());
            prim.indexCount = static_cast<std::uint32_t>(indices.size());
            prim.material = material;
            for (std::uint32_t i : indices) {
                out.indices.push_back(i);
                prim.bounds.expand(out.vertices[i].position);
            }
            mesh.bounds.expand(prim.bounds.min);
            mesh.bounds.expand(prim.bounds.max);
            mesh.primitives.push_back(prim);
        }
        groups.clear();
        if (mesh.primitives.empty()) return;
        ModelNode node;
        node.name = mesh.name;
        node.mesh = static_cast<int>(out.meshes.size());
        out.nodes.push_back(node);
        out.meshes.push_back(std::move(mesh));
    };
    auto resolve = [](int index, size_t count) -> int {
        if (index > 0) return index - 1;
        if (index < 0) return static_cast<int>(count) + index;
        return -1;
    };

    std::istringstream lines(text);
    size_t lineNo = 0;
    for (std::string line; std::getline(lines, line);) {
        ++lineNo;
        while (!line.empty() && line.back() == '\\') {   // satır devamı
            line.pop_back();
            std::string next;
            if (!std::getline(lines, next)) break;
            line += next;
        }
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream in(line);
        std::string key;
        if (!(in >> key)) continue;
        if (key == "v") {
            glm::vec3 p(0.f), c(1.f);
            in >> p.x >> p.y >> p.z;
            if (in >> c.r >> c.g >> c.b) anyColor = true;
            positions.push_back(p);
            colors.push_back(c);
        } else if (key == "vt") {
            glm::vec2 t(0.f);
            in >> t.x >> t.y;
            uvs.push_back({ t.x, 1.f - t.y });   // OBJ: v yukarı → glTF düzeni
        } else if (key == "vn") {
            glm::vec3 n(0.f);
            in >> n.x >> n.y >> n.z;
            normals.push_back(n);
        } else if (key == "f") {
            std::vector<std::uint32_t> face;
            for (std::string corner; in >> corner;) {
                int v = 0, t = 0, n = 0;
                const size_t s1 = corner.find('/');
                v = std::atoi(corner.substr(0, s1).c_str());
                if (s1 != std::string::npos) {
                    const size_t s2 = corner.find('/', s1 + 1);
                    const std::string ts = corner.substr(s1 + 1, s2 == std::string::npos ? std::string::npos : s2 - s1 - 1);
                    if (!ts.empty()) t = std::atoi(ts.c_str());
                    if (s2 != std::string::npos) n = std::atoi(corner.substr(s2 + 1).c_str());
                }
                const ObjKey k{ resolve(v, positions.size()), t ? resolve(t, uvs.size()) : -1,
                                n ? resolve(n, normals.size()) : -1 };
                if (k.v < 0 || static_cast<size_t>(k.v) >= positions.size() ||
                    (t && (k.t < 0 || static_cast<size_t>(k.t) >= uvs.size())) ||
                    (n && (k.n < 0 || static_cast<size_t>(k.n) >= normals.size()))) {
                    error = "satır " + std::to_string(lineNo) + ": geçersiz köşe indeksi";
                    return false;
                }
                auto found = vertexOf.find(k);
                if (found == vertexOf.end()) {
                    Vertex3D vx;
                    vx.position = positions[static_cast<size_t>(k.v)];
                    if (k.t >= 0) vx.uv = uvs[static_cast<size_t>(k.t)];
                    if (k.n >= 0) vx.normal = normals[static_cast<size_t>(k.n)];
                    else missingNormals = true;
                    vx.color = packColor(glm::vec4(colors[static_cast<size_t>(k.v)], 1.f));
                    found = vertexOf.emplace(k, static_cast<std::uint32_t>(out.vertices.size())).first;
                    out.vertices.push_back(vx);
                }
                face.push_back(found->second);
            }
            std::vector<std::uint32_t>& target = groupFor(currentMaterial);
            for (size_t i = 2; i < face.size(); ++i) target.insert(target.end(), { face[0], face[i - 1], face[i] });
        } else if (key == "usemtl") {
            std::string rest;
            std::getline(in, rest);
            const auto it = materialByName.find(trim(rest));
            currentMaterial = it == materialByName.end() ? -1 : it->second;
        } else if (key == "mtllib") {
            std::string rest;
            std::getline(in, rest);
            loadMtl(joinPath(dir, trim(rest)), out, materialByName, path);
        } else if (key == "o" || key == "g") {
            std::string rest;
            std::getline(in, rest);
            bool any = false;
            for (const auto& g : groups) any = any || !g.second.empty();
            if (any) closeMesh();
            meshName = trim(rest).empty() ? meshName : trim(rest);
        }
    }
    closeMesh();
    if (out.indices.empty()) {
        error = "modelde yüz (f) yok";
        return false;
    }
    if (missingNormals || std::any_of(out.materials.begin(), out.materials.end(), [](const ModelMaterial& m) {
            return !m.texturePaths[1].empty();
        })) {
        MeshData all;
        all.vertices = std::move(out.vertices);
        all.indices = out.indices;
        if (missingNormals) all.computeNormals();
        all.computeTangents();
        out.vertices = std::move(all.vertices);
    }
    if (anyColor)
        for (ModelMaterial& m : out.materials) m.vertexColors = true;
    if (anyColor && out.materials.empty()) {
        ModelMaterial m;
        m.vertexColors = true;
        out.materials.push_back(m);
        for (ModelMesh& mesh : out.meshes)
            for (ModelPrimitive& p : mesh.primitives) p.material = 0;
    }
    out.finalize();
    return true;
}

bool load(const std::string& path, ModelData& out, std::string& error) {
    std::string bytes;
    if (!VirtualFS::readFile(path, bytes)) {
        error = "dosya okunamadı";
        return false;
    }
    if (endsWith(path, ".obj")) return loadOBJ(path, bytes, out, error);
    if (endsWith(path, ".gltf") || endsWith(path, ".glb")) return loadGLTF(path, bytes, out, error);
    error = "desteklenmeyen model biçimi (.gltf, .glb, .obj)";
    return false;
}

}  // namespace ModelLoader

// ═══════════════════════════════════════════════════════════════════════════
//  ModelData
// ═══════════════════════════════════════════════════════════════════════════
void ModelData::finalize() {
    // Mesh'lerin köşe aralıkları (primitiflerin indekslerinden).
    for (ModelMesh& mesh : meshes) {
        std::uint32_t lo = 0xffffffffu, hi = 0;
        for (const ModelPrimitive& p : mesh.primitives)
            for (std::uint32_t i = p.firstIndex; i < p.firstIndex + p.indexCount && i < indices.size(); ++i) {
                lo = std::min(lo, indices[i]);
                hi = std::max(hi, indices[i]);
            }
        mesh.firstVertex = lo == 0xffffffffu ? 0 : lo;
        mesh.vertexCount = lo == 0xffffffffu ? 0 : hi - lo + 1;
    }
    // Düğümlerin dinlenme pozundaki matrisleri.
    for (size_t i = 0; i < nodes.size(); ++i) {
        ModelNode& n = nodes[i];
        n.world = n.parent >= 0 && static_cast<size_t>(n.parent) < i ? nodes[static_cast<size_t>(n.parent)].world * n.local
                                                                     : n.local;
    }
    // İskelet: köşeler bir kez dinlenme pozunda model uzayına bükülür; bağlanma
    // pozundaki asılları bükme için saklanır. Bükülen mesh'lerin sınırları yenilenir.
    if (skinned() && bindVertices.empty()) {
        bindVertices = vertices;
        std::vector<glm::mat4> world(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i) world[i] = nodes[i].world;
        std::vector<Vertex3D> rested;
        ModelPose::skin(*this, bindVertices, world, rested);
        vertices.swap(rested);
        for (const ModelNode& n : nodes) {
            if (n.skin < 0 || n.mesh < 0 || static_cast<size_t>(n.mesh) >= meshes.size()) continue;
            ModelMesh& mesh = meshes[static_cast<size_t>(n.mesh)];
            mesh.bounds = Bounds3D::empty();
            for (ModelPrimitive& p : mesh.primitives) {
                p.bounds = Bounds3D::empty();
                for (std::uint32_t i = p.firstIndex; i < p.firstIndex + p.indexCount && i < indices.size(); ++i)
                    p.bounds.expand(vertices[indices[i]].position);
                if (p.bounds.valid()) {
                    mesh.bounds.expand(p.bounds.min);
                    mesh.bounds.expand(p.bounds.max);
                }
            }
        }
    }
    // Derinin payı: köşenin ağırlıklı eklemlerine bağlanma pozundaki uzaklığı.
    for (size_t si = 0; si < skins.size(); ++si) {
        ModelSkin& skin = skins[si];
        skin.reach = 0.f;
        for (const ModelNode& n : nodes) {
            if (n.skin != static_cast<int>(si) || n.mesh < 0 || static_cast<size_t>(n.mesh) >= meshes.size()) continue;
            const ModelMesh& mesh = meshes[static_cast<size_t>(n.mesh)];
            for (std::uint32_t v = mesh.firstVertex; v < mesh.firstVertex + mesh.vertexCount && v < vertices.size(); ++v) {
                const Vertex3D& vx = bindVertices.size() == vertices.size() ? bindVertices[v] : vertices[v];
                for (int k = 0; k < 4; ++k) {
                    if (vx.weights[k] <= 0.f) continue;
                    const std::uint32_t j = (vx.joints >> (8 * k)) & 0xffu;
                    if (j >= skin.inverseBind.size()) continue;
                    skin.reach = std::max(skin.reach, glm::length(glm::vec3(skin.inverseBind[j] * glm::vec4(vx.position, 1.f))));
                }
            }
        }
    }
    bounds = Bounds3D::empty();
    for (size_t i = 0; i < nodes.size(); ++i) {
        const ModelNode& n = nodes[i];
        if (n.mesh >= 0 && static_cast<size_t>(n.mesh) < meshes.size() && meshes[static_cast<size_t>(n.mesh)].bounds.valid()) {
            const Bounds3D b = meshes[static_cast<size_t>(n.mesh)].bounds.transformed(ModelPose::meshMatrix(n, n.world));
            bounds.expand(b.min);
            bounds.expand(b.max);
        }
    }
}

int ModelData::findAnimation(const std::string& name) const {
    for (size_t i = 0; i < animations.size(); ++i)
        if (animations[i].name == name) return static_cast<int>(i);
    return -1;
}

int ModelData::findNode(const std::string& name) const {
    for (size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].name == name) return static_cast<int>(i);
    return -1;
}

bool ModelData::skinned() const {
    for (const ModelNode& n : nodes)
        if (n.skin >= 0 && n.mesh >= 0) return true;
    return false;
}

ModelData ModelData::fromMesh(const MeshData& mesh, const std::string& name) {
    ModelData out;
    out.vertices = mesh.vertices;
    out.indices = mesh.indices;
    ModelMesh m;
    m.name = name;
    ModelPrimitive p;
    p.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    p.bounds = mesh.bounds;
    m.primitives.push_back(p);
    m.bounds = mesh.bounds;
    out.meshes.push_back(std::move(m));
    ModelNode node;
    node.name = name;
    node.mesh = 0;
    out.nodes.push_back(node);
    out.finalize();
    return out;
}

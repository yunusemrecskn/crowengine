#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/ModelLoader.h"
#include "Assets/AssetManager.h"
#include "Core/Log.h"
#include "Core/VirtualFS.h"
#include "RHI/GraphicsDevice.h"
#include "stb/stb_image.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <unordered_map>

namespace {

struct Entry {
    std::shared_ptr<ModelData> data;
    std::string error;
    std::uint64_t stamp = 0;       // model + bağımlılıklarının değişiklik zamanı
    std::vector<std::string> failedDependencies;
    bool loaded = false;           // CPU okuması denendi
    GpuModel gpu;
    bool uploaded = false;         // GPU yüklemesi denendi
    GraphicsDevice* device = nullptr;
};

std::unordered_map<std::string, Entry> s_models;
std::array<Entry, kPrimitiveShapeCount> s_primitives;

std::uint64_t fileStamp(const std::string& path) {
    if (VirtualFS::mounted()) return 0;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(std::filesystem::u8path(path), ec);
    if (ec) return 0;
    const auto stamp = static_cast<std::uint64_t>(t.time_since_epoch().count());
    return stamp ? stamp : 1;  // eksik dosya için 0 ayrıldı
}

std::uint64_t stampOf(const std::string& path, const Entry& e) {
    std::uint64_t stamp = fileStamp(path);
    for (const auto& dep : e.data ? e.data->dependencies : e.failedDependencies)
        stamp = stamp * 31u + fileStamp(dep);
    return stamp;
}

void releaseGpu(Entry& e) {
    GraphicsDevice* dev = RHI::device();
    if (dev && dev == e.device) {
        if (e.gpu.mesh) dev->destroyMesh(e.gpu.mesh);
        if (e.gpu.bindMesh) dev->destroyMesh(e.gpu.bindMesh);
        for (TextureHandle t : e.gpu.ownedTextures)
            if (t) dev->destroyTexture(t);
    }
    e.gpu = GpuModel{};
    e.uploaded = false;
    e.device = nullptr;
}

void loadCpu(const std::string& path, Entry& e) {
    e.loaded = true;
    auto data = std::make_shared<ModelData>();
    std::string error;
    if (!ModelLoader::load(path, *data, error)) {
        e.data.reset();
        e.error = error.empty() ? "bilinmeyen hata" : error;
        e.failedDependencies = std::move(data->dependencies);
        e.stamp = stampOf(path, e);
        LOG_ERROR("Model yüklenemedi: " << path << " (" << e.error << ")");
        return;
    }
    e.error.clear();
    e.failedDependencies.clear();
    e.data = std::move(data);
    e.stamp = stampOf(path, e);
    LOG_INFO("Model yüklendi: " << path << " (" << e.data->vertices.size() << " köşe, "
             << e.data->indices.size() / 3 << " üçgen, " << e.data->meshes.size() << " mesh)");
}

TextureHandle decodeEmbedded(GraphicsDevice& dev, const ModelImage& image, const std::string& owner) {
    if (image.encoded.empty()) return kInvalidTexture;
    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load_thread(true);   // AssetManager dokularıyla aynı satır düzeni
    unsigned char* pixels = stbi_load_from_memory(image.encoded.data(), static_cast<int>(image.encoded.size()),
                                                  &w, &h, &ch, 4);
    if (!pixels) {
        LOG_WARN("Model '" << owner << "': gömülü resim '" << image.name << "' çözülemedi ("
                 << (stbi_failure_reason() ? stbi_failure_reason() : "?") << ")");
        return kInvalidTexture;
    }
    TextureDesc desc;
    desc.pixels = pixels;
    desc.width = w;
    desc.height = h;
    desc.channels = 4;
    desc.filter = TextureFilter::LinearMipmap;
    desc.generateMipmaps = true;
    desc.debugName = owner + "#" + image.name;
    const TextureHandle texture = dev.createTexture(desc);
    stbi_image_free(pixels);
    return texture;
}

const GpuModel* upload(Entry& e, const std::string& name) {
    GraphicsDevice* dev = RHI::device();
    if (!dev || !dev->supports3D() || !e.data) return nullptr;
    if (e.uploaded && e.device == dev) return e.gpu.mesh ? &e.gpu : nullptr;
    if (e.uploaded) releaseGpu(e);   // cihaz değişti
    e.uploaded = true;
    e.device = dev;
    const ModelData& data = *e.data;
    MeshDesc desc;
    desc.vertices = data.vertices.data();
    desc.vertexCount = data.vertices.size();
    desc.indices = data.indices.data();
    desc.indexCount = data.indices.size();
    desc.debugName = name.c_str();
    e.gpu.data = e.data;
    e.gpu.mesh = dev->createMesh(desc);
    if (!e.gpu.mesh) {
        LOG_ERROR("Model GPU'ya yüklenemedi: " << name);
        return nullptr;
    }
    if (!data.skins.empty() && data.bindVertices.size() == data.vertices.size()) {
        MeshDesc bind = desc;
        bind.vertices = data.bindVertices.data();
        const std::string bindName = name + "#bind";
        bind.debugName = bindName.c_str();
        e.gpu.bindMesh = dev->createMesh(bind);   // kurulamazsa işlemcide bükülür
    }
    e.gpu.ownedTextures.assign(data.images.size(), kInvalidTexture);
    for (size_t i = 0; i < data.images.size(); ++i)
        e.gpu.ownedTextures[i] = decodeEmbedded(*dev, data.images[i], name);
    e.gpu.materialTextures.resize(data.materials.size());
    for (size_t m = 0; m < data.materials.size(); ++m)
        for (int slot = 0; slot < 4; ++slot) {
            const ModelMaterial& mat = data.materials[m];
            TextureHandle t = kInvalidTexture;
            if (!mat.texturePaths[slot].empty()) t = AssetManager::loadTexture(mat.texturePaths[slot]);
            else if (mat.textureImages[slot] >= 0 && static_cast<size_t>(mat.textureImages[slot]) < e.gpu.ownedTextures.size())
                t = e.gpu.ownedTextures[static_cast<size_t>(mat.textureImages[slot])];
            e.gpu.materialTextures[m][static_cast<size_t>(slot)] = t;
        }
    return &e.gpu;
}

Entry& modelEntry(const std::string& path) {
    Entry& e = s_models[path];
    if (!e.loaded) loadCpu(path, e);
    return e;
}

Entry& primitiveEntry(PrimitiveShape shape) {
    const int index = std::clamp(static_cast<int>(shape), 0, kPrimitiveShapeCount - 1);
    Entry& e = s_primitives[static_cast<size_t>(index)];
    if (!e.loaded) {
        e.loaded = true;
        e.data = std::make_shared<ModelData>(
            ModelData::fromMesh(Primitives::make(static_cast<PrimitiveShape>(index)),
                                Primitives::key(static_cast<PrimitiveShape>(index))));
    }
    return e;
}

}  // namespace

namespace MeshLibrary {

std::shared_ptr<const ModelData> modelData(const std::string& path) {
    if (path.empty()) return nullptr;
    return modelEntry(path).data;
}

const ModelData& primitiveData(PrimitiveShape shape) { return *primitiveEntry(shape).data; }

const GpuModel* model(const std::string& path) {
    if (path.empty()) return nullptr;
    Entry& e = modelEntry(path);
    return upload(e, path);
}

const GpuModel* primitive(PrimitiveShape shape) {
    Entry& e = primitiveEntry(shape);
    // Yüklüyse ad dizesi kurulmadan (her nesne için her karede çağrılır).
    if (e.uploaded && e.device && e.device == RHI::device()) return e.gpu.mesh ? &e.gpu : nullptr;
    return upload(e, Primitives::key(shape));
}

std::string error(const std::string& path) {
    const auto it = s_models.find(path);
    return it == s_models.end() ? std::string() : it->second.error;
}

int reloadChanged() {
    if (VirtualFS::mounted()) return 0;
    int reloaded = 0;
    for (auto& [path, e] : s_models) {
        if (!e.loaded) continue;
        if (stampOf(path, e) == e.stamp) continue;
        releaseGpu(e);
        loadCpu(path, e);
        ++reloaded;
    }
    return reloaded;
}

void collectTextures(std::unordered_set<unsigned int>& out) {
    for (const auto& [path, e] : s_models)
        for (const auto& slots : e.gpu.materialTextures)
            for (const TextureHandle t : slots)
                if (t) out.insert(t);
}

void shutdown() {
    for (auto& [path, e] : s_models) releaseGpu(e);
    for (Entry& e : s_primitives) releaseGpu(e);
    s_models.clear();
}

}  // namespace MeshLibrary

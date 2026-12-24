#pragma once
#import <Metal/Metal.h>
#include "RHI/RHI3D.h"
#include "RHI/MetalCommands.h"
#include "Core/Log.h"
#include <glm/gtc/matrix_inverse.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace MetalNative {

// Bir mesh aralığı bir kez kurulur (BLAS). Düğümler, dünya matrislerini
// içeren ayrı bir yapıda (TLAS) aynı üçgenlere başvurur. Kamera, ışık ve
// pozlama bu anahtarlara girmez. Uçuştaki kaynaklar yerinde değiştirilmez.
class RayScene {
    struct Key {
        MeshHandle mesh;
        std::uint32_t first, count;
        bool operator==(const Key& b) const { return mesh == b.mesh && first == b.first && count == b.count; }
    };
    struct Hash {
        size_t operator()(const Key& k) const { return (size_t(k.mesh) * 16777619u ^ k.first) * 16777619u ^ k.count; }
    };
    struct Part {
        id<MTLAccelerationStructure> geometry = nil;
        std::uint32_t first = 0, index = 0;
    };
    // Karşılıkları three_d.metal'deki RayTriangle ve RayObject.
    struct Triangle {
        glm::vec4 normal;
        glm::uvec4 colors;
    };
    struct Object {
        glm::mat4 normal;
        glm::vec4 base, emission;
        glm::uvec4 info;
    };
    static_assert(sizeof(Triangle) == 32 && sizeof(Object) == 112);
    using Parts = std::unordered_map<Key, Part, Hash>;
    Parts m_parts;
    std::vector<RayInstance3D> m_instances;
    std::vector<id<MTLResource>> m_geometries;
    // Kurulamayan örnek dizisi (üçgen bütçesi, geçersiz mesh, boyut sınırı):
    // parçaları değişene kadar yeniden denenmez.
    std::vector<Key> m_failed;
    // Geçici hata (GPU belleği ya da kodlayıcı alınamadı): sahne ne olursa olsun
    // bu kadar çağrı beklenir; her yeni geçici hatada bekleme iki katına çıkar.
    std::uint32_t m_wait = 0, m_backoff = 0;
    id<MTLAccelerationStructure> m_scene = nil;
    id<MTLBuffer> m_objects = nil, m_triangles = nil;

    // nil dönünce `fatal` true ise aynı girdiyle yeniden denemek boşuna (boyut
    // sınırı); false ise bellek ya da kodlayıcı o an alınamadı.
    static id<MTLAccelerationStructure> build(id<MTLDevice> device, id<MTLCommandBuffer> command,
                                               MTLAccelerationStructureDescriptor* descriptor, bool& fatal) {
        const auto sizes = [device accelerationStructureSizesWithDescriptor:descriptor];
        fatal = !sizes.accelerationStructureSize || sizes.buildScratchBufferSize > device.maxBufferLength;
        if (fatal) return nil;
        id<MTLAccelerationStructure> result = [device newAccelerationStructureWithSize:sizes.accelerationStructureSize];
        id<MTLBuffer> scratch = [device newBufferWithLength:std::max<NSUInteger>(sizes.buildScratchBufferSize, 256)
                                                    options:MTLResourceStorageModePrivate];
        if (!result || !scratch) return nil;
        id<MTLAccelerationStructureCommandEncoder> encoder = [command accelerationStructureCommandEncoder];
        if (!encoder) return nil;
        [encoder buildAccelerationStructure:result descriptor:descriptor scratchBuffer:scratch scratchBufferOffset:0];
        [encoder endEncoding];
        return result;
    }

public:
    void releaseMesh(MeshHandle h) {
        if (std::any_of(m_parts.begin(), m_parts.end(), [h](const auto& p) { return p.first.mesh == h; }))
            *this = {};
    }
    void bind(RenderEncoder& encoder) const API_AVAILABLE(macos(12.0)) {
        encoder.acceleration(m_scene, 3);
        encoder.buffer(m_objects, 0, 4, 1);
        encoder.buffer(m_triangles, 0, 5, 1);
        encoder.resources(m_geometries.data(), m_geometries.size(), MTLResourceUsageRead, MTLRenderStageFragment);
    }
    template<typename MeshLookup, typename GetCommand>
    bool prepare(id<MTLDevice> device, const RayInstance3D* input, size_t count, RayTracingStats3D& stats,
                 MeshLookup lookup, GetCommand getCommand) {
        if (!input || !count || count > 262144) return false;
        stats.instances = static_cast<std::uint32_t>(count);
        stats.geometries = static_cast<std::uint32_t>(m_parts.size());
        if (m_scene && count == m_instances.size() && std::equal(m_instances.begin(), m_instances.end(), input))
            return true;
        if (m_wait) {
            --m_wait;
            return false;
        }
        if (count == m_failed.size() &&
            std::equal(m_failed.begin(), m_failed.end(), input, [](const Key& k, const RayInstance3D& a) {
                return k == Key{a.mesh, a.firstIndex, a.indexCount};
            })) return false;
        Result result = Result::Retry;
        try {
            result = update(device, input, count, stats, lookup, getCommand);
        } catch (...) {
            delay();    // yer ayrılamadı (std::bad_alloc): geçici sayılır
            throw;
        }
        switch (result) {
        case Result::Ok:
            m_failed.clear();
            m_backoff = 0;
            break;
        case Result::Retry:
            break;
        case Result::Transient:
            delay();
            LOG_WARN("Metal ışın sahnesi için GPU belleği ayrılamadı; " << m_wait << " kare sonra yeniden denenecek");
            break;
        case Result::Failed:
            remember(input, count);
            LOG_WARN("Metal ışın sahnesi kurulamadı (" << count << " nesne): sahne değişene kadar ışın izleme kapalı");
            break;
        }
        return result == Result::Ok;
    }

private:
    // Retry: GPU'ya iş verilmedi, sonraki karede denenir. Transient: bellek ya da
    // kodlayıcı alınamadı, beklenip denenir. Failed: aynı girdiyle hep başarısız.
    enum class Result { Ok, Retry, Transient, Failed };

    void delay() {
        m_backoff = m_backoff ? std::min<std::uint32_t>(m_backoff * 2, 480) : 30;
        m_wait = m_backoff;
    }

    void remember(const RayInstance3D* input, size_t count) {
        m_failed.clear();
        m_failed.reserve(count);
        for (size_t i = 0; i < count; ++i) m_failed.push_back({input[i].mesh, input[i].firstIndex, input[i].indexCount});
    }

    template<typename MeshLookup, typename GetCommand>
    Result update(id<MTLDevice> device, const RayInstance3D* input, size_t count, RayTracingStats3D& stats,
                  MeshLookup lookup, GetCommand getCommand) {
        // Benzersiz parçalar ve üçgen bütçesi, GPU'ya iş verilmeden önce.
        Parts parts;
        std::vector<Key> order;
        size_t total = 0;
        const size_t budget = std::min<size_t>(device.maxBufferLength / sizeof(Triangle), 4u * 1024u * 1024u);
        for (size_t i = 0; i < count; ++i) {
            const RayInstance3D& a = input[i];
            const Key key{a.mesh, a.firstIndex, a.indexCount};
            if (!parts.try_emplace(key).second) continue;
            const auto* mesh = lookup(a.mesh);
            if (!mesh || !a.indexCount || a.indexCount % 3 || a.firstIndex >= mesh->indexCount ||
                a.indexCount > mesh->indexCount - a.firstIndex) return Result::Failed;
            total += a.indexCount / 3;
            if (total > budget) return Result::Failed;
            order.push_back(key);
        }
        // Parça kümesi aynıysa (yalnız örnek eklenip çıktıysa) üçgen tamponu ve
        // aralıkları korunur. Örnek dizisi ya da matris değiştiyse üst yapı yeniden kurulur.
        bool partsChanged = !m_scene || parts.size() != m_parts.size();
        for (size_t k = 0; !partsChanged && k < order.size(); ++k) partsChanged = !m_parts.count(order[k]);
        bool transformsChanged = partsChanged || count != m_instances.size();
        for (size_t i = 0; !transformsChanged && i < count; ++i) {
            const auto& a = input[i];
            const auto& b = m_instances[i];
            transformsChanged = a.mesh != b.mesh || a.firstIndex != b.firstIndex || a.indexCount != b.indexCount ||
                                a.model != b.model || a.castShadow != b.castShadow;
        }
        id<MTLCommandBuffer> command = transformsChanged ? getCommand() : nil;
        if (transformsChanged && !command) return Result::Retry;

        // Var olan parçanın BLAS'ı ve üçgenleri yeniden kullanılır; yalnız yeni
        // parçalar kurulur. Uçuştaki tampon yerinde değiştirilmez: yenisi yazılır.
        id<MTLBuffer> triangleBuffer = m_triangles;
        Triangle* triangles = nullptr;
        if (partsChanged) {
            triangleBuffer = [device newBufferWithLength:total * sizeof(Triangle) options:MTLResourceStorageModeShared];
            if (!triangleBuffer) return Result::Transient;
            triangles = static_cast<Triangle*>(triangleBuffer.contents);
        }
        const auto* previous = m_triangles ? static_cast<const Triangle*>(m_triangles.contents) : nullptr;
        std::vector<id<MTLResource>> geometries;
        geometries.reserve(order.size());
        NSMutableArray<id<MTLAccelerationStructure>>* bottom = [NSMutableArray arrayWithCapacity:order.size()];
        std::uint32_t first = 0;
        for (const Key& key : order) {
            Part& part = parts[key];
            const auto old = m_parts.find(key);
            if (old != m_parts.end()) part = old->second;
            const auto* mesh = lookup(key.mesh);
            const std::uint32_t triangleCount = key.count / 3;
            if (!part.geometry) {
                auto geo = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor];
                geo.vertexBuffer = mesh->vertices;
                geo.vertexStride = sizeof(Vertex3D);
                geo.triangleCount = triangleCount;
                geo.indexBuffer = mesh->indices;
                geo.indexBufferOffset = size_t(key.first) * sizeof(std::uint32_t);
                geo.indexType = MTLIndexTypeUInt32;
                geo.opaque = YES;
                auto primitive = [MTLPrimitiveAccelerationStructureDescriptor descriptor];
                primitive.geometryDescriptors = @[geo];
                bool fatal = false;
                part.geometry = build(device, command, primitive, fatal);
                if (!part.geometry) return fatal ? Result::Failed : Result::Transient;
                ++stats.built;
            }
            if (partsChanged) {
                if (old != m_parts.end() && previous) {
                    std::copy_n(previous + old->second.first, triangleCount, triangles + first);
                } else {
                    const auto* v = static_cast<const Vertex3D*>(mesh->vertices.contents);
                    const auto* index = static_cast<const std::uint32_t*>(mesh->indices.contents) + key.first;
                    for (std::uint32_t j = 0; j < triangleCount; ++j) {
                        const auto& p = v[index[3 * j]];
                        const auto& q = v[index[3 * j + 1]];
                        const auto& r = v[index[3 * j + 2]];
                        glm::vec3 n = glm::cross(q.position - p.position, r.position - p.position);
                        if (glm::dot(n, p.normal + q.normal + r.normal) < 0.f) n = -n;
                        const float len = glm::length(n);
                        n = len > 1e-12f ? n / len : glm::vec3(0.f, 1.f, 0.f);
                        triangles[first + j] = {glm::vec4(n, 0.f), {p.color, q.color, r.color, 0}};
                    }
                }
                part.first = first;
                first += triangleCount;
            }
            part.index = static_cast<std::uint32_t>(geometries.size());
            geometries.push_back(part.geometry);
            [bottom addObject:part.geometry];
        }

        // Renk ve malzeme yalnız nesne tamponuna gider; matrisler üst yapıya.
        std::vector<MTLAccelerationStructureInstanceDescriptor> desc(transformsChanged ? count : 0);
        std::vector<Object> objects(count);
        for (size_t i = 0; i < count; ++i) {
            const RayInstance3D& a = input[i];
            const Part& part = parts.find(Key{a.mesh, a.firstIndex, a.indexCount})->second;
            if (transformsChanged) {
                auto& item = desc[i];
                for (int c = 0; c < 4; ++c)
                    for (int r = 0; r < 3; ++r)
                        item.transformationMatrix.columns[c].elements[r] = a.model[c][r];
                item.accelerationStructureIndex = part.index;
                item.mask = a.castShadow ? 3u : 1u; // 1 yansıma, 2 gölge
                item.options = MTLAccelerationStructureInstanceOptionOpaque |
                               MTLAccelerationStructureInstanceOptionDisableTriangleCulling;
            }
            objects[i] = {glm::mat4(glm::inverseTranspose(glm::mat3(a.model))), a.base, a.emission,
                          {part.first, a.indexCount / 3, 0, 0}};
        }
        id<MTLBuffer> newObjects = [device newBufferWithBytes:objects.data() length:count * sizeof(Object)
                                                     options:MTLResourceStorageModeShared];
        if (!newObjects) return Result::Transient;
        id<MTLAccelerationStructure> scene = m_scene;
        if (transformsChanged) {
            auto descriptor = [MTLInstanceAccelerationStructureDescriptor descriptor];
            descriptor.instancedAccelerationStructures = bottom;
            descriptor.instanceCount = count;
            descriptor.instanceDescriptorBuffer =
                [device newBufferWithBytes:desc.data() length:count * sizeof(desc[0]) options:MTLResourceStorageModeShared];
            if (!descriptor.instanceDescriptorBuffer) return Result::Transient;
            bool fatal = false;
            scene = build(device, command, descriptor, fatal);
            if (!scene) return fatal ? Result::Failed : Result::Transient;
            stats.sceneUpdated = true;
        }
        // Her şey hazır olmadan eski yapıya ait hiçbir parçayı değiştirme.
        m_instances.assign(input, input + count);
        m_geometries.swap(geometries);
        m_parts.swap(parts);
        m_scene = scene;
        m_triangles = triangleBuffer;
        m_objects = newObjects;
        stats.geometries = static_cast<std::uint32_t>(m_parts.size());
        return Result::Ok;
    }
};

} // namespace MetalNative

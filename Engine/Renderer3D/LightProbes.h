#pragma once
#include "RHI/RHI3D.h"
#include <memory>
#include <vector>

struct ModelData;
struct Environment3DSettings;
class GraphicsDevice;

namespace LightProbes {

// Kamera elemesinden önce toplanmış opak geometri. Her model aynı sıradaki
// RayInstance3D'nin CPU verisidir. Çalışan iş, sahneye veya GPU'ya dokunmaz.
using Models = std::vector<std::shared_ptr<const ModelData>>;
struct Result {
    TextureHandle texture = kInvalidTexture;
    glm::vec4 origin{0.f};
    glm::vec4 grid{0.f};
    float milliseconds = 0.f;
    bool updating = false;
    bool uploaded = false;
};

Result update(GraphicsDevice& device, std::uint64_t scene, const Environment3DSettings& settings,
              const std::vector<RayInstance3D>& instances, const Models& models,
              const std::vector<Light3DGPU>& lights, bool wait);
void shutdown(GraphicsDevice* device);

} // namespace LightProbes

#pragma once
#include "Renderer/ShaderCompiler.h"

// Kullanıcı shader'ının çalışma zamanı karşılığı. Kaynak .shader metni ve
// düzenleyicinin ara GLSL 450 kodu yok. OpenGL ve Metal sürücüleri yine
// kendi dilini makine koduna çevirir. Vulkan doğrudan SPIR-V alır.
namespace ShaderPackage {

inline constexpr char kParticles[] = "__crow/gpu_particles.cws";

bool bake(const std::string& source, bool includeMetal, std::string& bytes, std::string& error);
bool load(const std::string& bytes, RenderBackend backend, CompiledShader& result, std::string& error);

} // namespace ShaderPackage

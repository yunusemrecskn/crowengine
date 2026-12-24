#include "Renderer/ShaderPackage.h"
#include <cmath>
#include <cstring>
#include <string_view>
#include <utility>

namespace ShaderPackage {
namespace {

// Desteklenen x64 ve arm64 hedeflerinin ikisi de küçük sonlu, float IEEE 754.
// Hiçbir C++ yapısı, enum genişliği veya dolgu baytı dosya biçimine girmez.
static_assert(sizeof(float) == 4);
constexpr std::string_view kMagic = "CWSHD001";
constexpr size_t kMaxBytes = 64u * 1024u * 1024u;

struct Writer {
    std::string data{ kMagic };
    void byte(unsigned b) { data += static_cast<char>(b); }
    void number(float f) { data.append(reinterpret_cast<const char*>(&f), sizeof(f)); }
    void blob(const void* p, size_t length) {
        const auto n = static_cast<std::uint32_t>(length);
        data.append(reinterpret_cast<const char*>(&n), sizeof(n));
        if (length) data.append(static_cast<const char*>(p), length);
    }
    void text(const std::string& s) { blob(s.data(), s.size()); }
};

struct Reader {
    std::string_view rest;
    bool ok = true;
    unsigned byte() {
        if (rest.empty()) { ok = false; return 0; }
        const auto b = static_cast<unsigned char>(rest.front());
        rest.remove_prefix(1);
        return b;
    }
    template<class T> T value() {
        if (rest.size() < sizeof(T)) { ok = false; return {}; }
        T result;
        std::memcpy(&result, rest.data(), sizeof(result));
        rest.remove_prefix(sizeof(result));
        return result;
    }
    float number() {
        const float n = value<float>();
        if (!std::isfinite(n)) ok = false;
        return n;
    }
    std::string_view blob() {
        const auto size = value<std::uint32_t>();
        if (size > rest.size()) { ok = false; return {}; }
        const auto bytes = rest.substr(0, size);
        rest.remove_prefix(size);
        return bytes;
    }
    bool stage(RenderBackend backend, std::vector<std::uint32_t>& spirv, std::string& gl, std::string& msl) {
        const auto words = blob(), glText = blob(), metalText = blob();
        if (!ok || words.size() < 20 || words.size() % 4 || glText.empty()) return false;
        if (backend == RenderBackend::Vulkan) {
            spirv.resize(words.size() / 4);
            std::memcpy(spirv.data(), words.data(), words.size());
            return spirv.front() == 0x07230203u;
        }
        if (backend == RenderBackend::OpenGL) gl.assign(glText);
        else if (backend == RenderBackend::Metal && !metalText.empty()) msl.assign(metalText);
        else return false;
        return true;
    }
};

} // namespace

bool bake(const std::string& source, bool includeMetal, std::string& bytes, std::string& error) {
    bytes.clear();
    CompiledShader gl, metal;
    if (!ShaderCompiler::compile(source, RenderBackend::OpenGL, gl, error) ||
        (includeMetal && !ShaderCompiler::compile(source, RenderBackend::Metal, metal, error))) return false;
    Writer w;
    const auto& s = gl.info;
    w.byte(s.unshaded | (s.hasBlend << 1) | (s.premulAlpha << 2) | (s.hasFragment << 3) |
           (s.hasVertex << 4) | (s.readsScreen << 5));
    w.byte(static_cast<unsigned>(s.blend));
    w.byte(static_cast<unsigned>(s.params.size()));
    for (const auto& p : s.params) {
        w.text(p.name);
        w.byte(static_cast<unsigned>(p.type));
        w.byte(static_cast<unsigned>(p.hint));
        w.byte(p.sampler);
        w.byte(p.screen);
        for (int i = 0; i < 4; ++i) w.number(p.defaultValue[i]);
        for (int i = 0; i < 4; ++i) w.number(p.defaultTexel[i]);
        w.number(p.rangeMin);
        w.number(p.rangeMax);
        w.number(p.rangeStep);
    }
    w.blob(gl.spirv.data(), gl.spirv.size() * 4);
    w.text(gl.glsl330);
    w.text(metal.msl);
    if (s.hasVertex) {
        for (int i = 0; i < 2; ++i) {
            w.blob(gl.spirvVertex[i].data(), gl.spirvVertex[i].size() * 4);
            w.text(gl.glsl330Vertex[i]);
            w.text(metal.mslVertex[i]);
        }
    }
    if (w.data.size() > kMaxBytes) { error = "Shader paketi çok büyük"; return false; }
    bytes = std::move(w.data);
    return true;
}

bool load(const std::string& bytes, RenderBackend backend, CompiledShader& result, std::string& error) {
    error = "Shader paketi geçersiz veya arka uç desteklenmiyor";
    if (bytes.size() > kMaxBytes || bytes.compare(0, kMagic.size(), kMagic) != 0) return false;
    Reader r{ std::string_view(bytes).substr(kMagic.size()) };
    CompiledShader loaded;
    auto& s = loaded.info;
    const unsigned flags = r.byte();
    if (flags > 63) return false;
    s.unshaded = flags & 1;
    s.hasBlend = flags & 2;
    s.premulAlpha = flags & 4;
    s.hasFragment = flags & 8;
    s.hasVertex = flags & 16;
    s.readsScreen = flags & 32;
    s.blend = static_cast<BlendMode>(r.byte());
    const unsigned count = r.byte();
    if (!r.ok || s.blend > BlendMode::Multiply || count > RHI::kMaxShaderParams) return false;
    for (unsigned i = 0; i < count; ++i) {
        ShaderParam p;
        p.name.assign(r.blob());
        p.slot = static_cast<int>(i);
        p.type = static_cast<ShaderParamType>(r.byte());
        p.hint = static_cast<ShaderParamHint>(r.byte());
        p.sampler = static_cast<SamplerCode>(r.byte());
        const unsigned screen = r.byte();
        if (!r.ok || p.name.empty() || s.find(p.name) || p.type > ShaderParamType::Sampler ||
            p.hint > ShaderParamHint::Range || p.sampler > 10 || samplerFilterOf(p.sampler) > SamplerFilter::Linear ||
            screen > 1) return false;
        p.screen = screen != 0;
        if (p.type == ShaderParamType::Sampler && ++s.textureParamCount > ShaderCompiler::kMaxTextureParams)
            return false;
        for (int k = 0; k < 4; ++k) p.defaultValue[k] = r.number();
        for (int k = 0; k < 4; ++k) p.defaultTexel[k] = r.number();
        p.rangeMin = r.number();
        p.rangeMax = r.number();
        p.rangeStep = r.number();
        s.params.push_back(std::move(p));
    }
    if (!r.stage(backend, loaded.spirv, loaded.glsl330, loaded.msl)) return false;
    if (s.hasVertex) {
        for (int i = 0; i < 2; ++i)
            if (!r.stage(backend, loaded.spirvVertex[i], loaded.glsl330Vertex[i], loaded.mslVertex[i])) return false;
    }
    if (!r.ok || !r.rest.empty()) return false;
    result = std::move(loaded);
    error.clear();
    return true;
}

} // namespace ShaderPackage

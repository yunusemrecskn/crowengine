#version 450
#extension GL_GOOGLE_include_directive : require
// Gökyüzü renkleri ekranda görünecek (sRGB) değerlerdir: ton eşleme yapılmaz.
// Panoramanın üstüne güneş diski yalnız fiziksel gökte çizilir (sunColor.w);
// parlaması (Mie) panoramadadır, disk ufkun (gözlemcinin 200 m'den gördüğü,
// 0.45° aşağıdaki) altında görünmez. HDR çıkışında gök ton eşlemenin tersiyle
// yazılır; güneş diski ise gerçek ışınımıyla (srgbToLinear(sunColor) · top.w).
#include "three_d_common.glsl"
#include "tone3d.glsl"

// Gökyüzü çiziminde Object3D bağlaması bu bloğu taşır (RHI3D.h: Sky3DUniforms).
layout(std140, set = 0, binding = 1) uniform Sky3D {
    mat4 invViewProj;
    vec4 top;        // rgb, w = HDR'de güneş diskinin ışınım ölçeği
    vec4 horizon;    // rgb
    vec4 ground;     // rgb
    vec4 sunDir;     // xyz güneşe doğru (birim), w = cos(disk yarıçapı)
    vec4 sunColor;   // rgb, w = 1 → disk çizilir
    vec4 panorama;   // x = 1 → eşdikdörtgen panorama, y cos, z sin (dönüş), w parlaklık
} sky;

layout(set = 1, binding = 6) uniform sampler2D uEnvironment;

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 nearP = sky.invViewProj * vec4(vNdc, -1.0, 1.0);
    vec4 farP = sky.invViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(farP.xyz / farP.w - nearP.xyz / nearP.w);
    if (sky.panorama.x > 0.5) {
        vec3 r = vec3(sky.panorama.y * dir.x - sky.panorama.z * dir.z, dir.y,
                      sky.panorama.z * dir.x + sky.panorama.y * dir.z);
        vec2 uv = vec2(atan(r.x, -r.z) * (0.5 / 3.14159265) + 0.5, 1.0 - acos(clamp(r.y, -1.0, 1.0)) / 3.14159265);
        vec3 p = textureLod(uEnvironment, uv, 0.0).rgb * sky.panorama.w;
        float disk = 0.0;
        if (sky.sunColor.w > 0.5) {
            float d = dot(dir, sky.sunDir.xyz);
            float edge = 1.0 - sky.sunDir.w;
            disk = smoothstep(sky.sunDir.w - edge * 0.35, sky.sunDir.w, d) * clamp((dir.y + 0.008) * 400.0, 0.0, 1.0);
            if (!hdrOutput()) p = mix(p, sky.sunColor.rgb, disk);
        }
        if (hdrOutput())
            p = mix(displayToHdr(srgbToLinear(p)), srgbToLinear(sky.sunColor.rgb) * sky.top.w, disk);
        outColor = vec4(p, 1.0);
        return;
    }
    float t = dir.y;
    vec3 c = t >= 0.0 ? mix(sky.horizon.rgb, sky.top.rgb, pow(clamp(t, 0.0, 1.0), 0.6))
                      : mix(sky.horizon.rgb, sky.ground.rgb, pow(clamp(-t, 0.0, 1.0), 0.4));
    float disk = 0.0;
    if (sky.sunColor.w > 0.5) {
        float d = dot(dir, sky.sunDir.xyz);
        float edge = 1.0 - sky.sunDir.w;
        disk = smoothstep(sky.sunDir.w - edge * 0.35, sky.sunDir.w, d);
        float halo = pow(max(d, 0.0), 64.0) * 0.25;
        c = mix(c, sky.sunColor.rgb, clamp(disk + halo, 0.0, 1.0));
    }
    if (hdrOutput()) c = mix(displayToHdr(srgbToLinear(c)), srgbToLinear(sky.sunColor.rgb) * sky.top.w, disk);
    outColor = vec4(c, 1.0);
}

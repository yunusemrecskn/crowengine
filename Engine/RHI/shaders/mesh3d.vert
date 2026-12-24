#version 450
#extension GL_GOOGLE_include_directive : require
// 3D mesh köşe aşaması: ana çizim ve gölge haritası (yalnız derinlik) ortak.
// SKINNED: köşeler bağlanma pozundadır, eklem matrisleriyle burada bükülür
// (doğrusal harmanlama; işlemcideki ModelPose::skin ile aynı hesap).
// INSTANCED: nesne bloğu kopya numarasıyla diziden okunur (kopyalı çizim).
// VELOCITY: hız geçişi (velocity3d.frag): bu karenin titremesiz ve önceki
// karenin kırpma konumu; bu geçişte normalMatrix önceki karenin model matrisidir.
#include "three_d_common.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aTangent;
layout(location = 4) in vec4 aColor;
#ifdef SKINNED
layout(location = 5) in uvec4 aJoints;
layout(location = 6) in vec4 aWeights;

layout(std140, set = 2, binding = 0) uniform Skin3D {
    vec4 info;                          // x = eklem sayısı
    mat4 joints[MAX_JOINTS_3D + 1];     // [info.x]: ağırlıksız köşenin matrisi
} skin;
#endif

#ifdef VELOCITY
layout(location = 0) out vec3 vCurrent;    // titremesiz kırpma (x, y, w)
layout(location = 1) out vec3 vPrevious;   // önceki karenin kırpması (x, y, w)
#else
layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vTangent;
layout(location = 3) out vec2 vUV;
layout(location = 4) out vec4 vColor;
#endif
#ifdef INSTANCED
#ifndef VELOCITY
layout(location = 5) flat out int vInstance;
#endif
#define OBJECT_INDEX gl_InstanceIndex
#endif

void main() {
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
#ifdef SKINNED
    uint count = uint(skin.info.x + 0.5);
    mat4 m = mat4(0.0);
    float total = 0.0;
    for (int k = 0; k < 4; ++k) {
        float w = aWeights[k];
        uint j = aJoints[k];
        if (w > 0.0 && j < count) {
            m += skin.joints[j] * w;
            total += w;
        }
    }
    m = total > 1e-6 ? m * (1.0 / total) : skin.joints[count];
    position = (m * vec4(aPosition, 1.0)).xyz;
    normal = mat3(m) * aNormal;
    tangent = mat3(m) * aTangent.xyz;
#endif
    vec4 world = obj.model * vec4(position, 1.0);
#ifdef VELOCITY
    vec4 clip = frame.viewProj * world;
    vCurrent = vec3(clip.xy - frame.jitter.xy * clip.w, clip.w);
    vec4 previous = frame.previousViewProj * (obj.normalMatrix * vec4(position, 1.0));
    vPrevious = vec3(previous.xy, previous.w);
    gl_Position = toClip(clip);
#else
    vWorldPos = world.xyz;
    vNormal = mat3(obj.normalMatrix) * normal;
    vTangent = vec4(mat3(obj.model) * tangent, aTangent.w);
    vUV = aUV * obj.uvTransform.xy + obj.uvTransform.zw;
    vColor = aColor;
#ifdef INSTANCED
    vInstance = gl_InstanceIndex;
#endif
    gl_Position = toClip(frame.viewProj * world);
#endif
}

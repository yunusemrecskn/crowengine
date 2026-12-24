// ══════════════════════════════════════════════════════════════════════════════
//  3D ekran uzayı geçişlerinin ortak bloğu (RHI/RHI3D.h: Screen3DUniforms).
//  Kaynak budur: Vulkan SPIR-V'si ve OpenGL GLSL 330'u bundan üretilir
//  (tools/compile_shaders.sh); Metal karşılığı three_d.metal'dedir.
// ══════════════════════════════════════════════════════════════════════════════
layout(std140, set = 0, binding = 0) uniform Screen3D {
    mat4 invProjection;   // kırpma → görüş uzayı
    vec4 projection;      // x P[0][0], y P[1][1], z 1 → ortografik
    vec4 texel;           // xy 1 / çıkış boyu, zw 1 / kaynak boyu
    vec4 params[4];       // geçişe özgü
    vec4 info;            // x geçiş, y flipY (arka uç yazar)
    mat4 shadowMatrix[4]; // Volumetric: görüş uzayı → gölge atlası (kademe başına)
    vec4 shadowRect[4];   // Volumetric: xy karonun kıstırma köşesi, z kademenin sonu
} sp;

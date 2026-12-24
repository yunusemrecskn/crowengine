#version 450
#extension GL_GOOGLE_include_directive : require
// Gökyüzü: tek üçgen bütün hedefi örter; yön ters VP'den bulunur.
#include "three_d_common.glsl"

layout(location = 0) out vec2 vNdc;

void main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2)) * 2.0 - 1.0;
    vNdc = p;
    gl_Position = vec4(p.x, p.y * frame.clipParams.x, 1.0, 1.0);
}

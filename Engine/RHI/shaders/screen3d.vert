#version 450
#extension GL_GOOGLE_include_directive : require
// 3D ekran uzayı geçişi — köşe aşaması: köşe tamponu yok, hedefi örten tek
// üçgen. UV'nin satır 0'ı alttır (hedef dokularıyla aynı düzen); flipY arka
// ucun pencere/ekran dışı hedef kuralıdır.
#include "screen3d_common.glsl"

layout(location = 0) out vec2 vUV;

void main() {
    vec2 pos = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2)) * 2.0 - 1.0;
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos.x, pos.y * sp.info.y, 0.0, 1.0);
}

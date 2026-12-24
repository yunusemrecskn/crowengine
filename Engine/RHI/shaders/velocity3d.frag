#version 450
// Hız geçişi (GraphicsDevice::createVelocityTarget; TAA): pikselin ekran hızı,
// UV farkı = (bu karenin titremesiz NDC'si − önceki karenin NDC'si) / 2.
// Önceki karede kameranın arkasındaki nokta: geçmişi olmayan hız (2, 2).
layout(location = 0) in vec3 vCurrent;
layout(location = 1) in vec3 vPrevious;
layout(location = 0) out vec2 outVelocity;

void main() {
    vec2 current = vCurrent.xy / vCurrent.z;
    outVelocity = vPrevious.z > 1e-6 ? (current - vPrevious.xy / vPrevious.z) * 0.5 : vec2(2.0);
}

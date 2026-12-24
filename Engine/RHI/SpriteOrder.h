#pragma once
#include <cstdlib>

// GPU sırası: büyük kök sprite gruplarında dönüşüm ve görünüm kalıcı GPU
// akışlarında durur, çizim sırası sprite başına 8 baytlık indeksle gönderilir;
// işlemci sprite'ları her karede instance verisine yeniden paketlemez. Y-sort
// yine işlemcide yapılır. Destekleyen cihazda (Metal, Vulkan;
// GraphicsDevice::supportsSpriteOrdering) varsayılandır; CROWENGINE_GPU_ORDER=0
// eski instance akışını seçer.
//
// M4, aynı binary, 720p ve 4K, Metal ve MoltenVK: 100k hareketli sprite
// +%21–22 (kare başına işlemci 1,00 → 0,77 ms; yükleme aynı), 50k Y-sort
// +%0,4–1,7, 100k statik −%0,2–1,3.
namespace SpriteOrder {
inline bool enabled() {
    const char* value = std::getenv("CROWENGINE_GPU_ORDER");
    return !value || value[0] != '0';
}
} // namespace SpriteOrder

#pragma once
#include "RHI/GraphicsDevice.h"
#include <memory>

// ══════════════════════════════════════════════════════════════════════════════
//  MetalDevice — Apple Metal backend'i (macOS)
//
//  Gerçeklemesi Objective-C++ olduğu için (MetalDevice.mm) sınıf tanımı bu
//  başlıkta görünmez; yalnız fabrika fonksiyonu dışa verilir. Böylece motorun
//  geri kalanı Objective-C tiplerinden tamamen habersiz kalır.
// ══════════════════════════════════════════════════════════════════════════════
std::unique_ptr<GraphicsDevice> createMetalDevice();

// Internal post-process allocation hint; does not change the RHI vtable/ABI.
// Does a bloom chain whose source is width×height use raster passes (true:
// targets need no ShaderWrite and stay compressible) or one compute dispatch?
bool metalRasterBloomFor(const GraphicsDevice& device, int width, int height);

// Internal diagnostics; no virtual method or script/module ABI change.
struct MetalFrameDiagnostics {
    bool available=false,nativeTransfers=false;
    std::uint64_t computeEncoders=0,transferEncoders=0,textureUploadBytes=0;
};
MetalFrameDiagnostics metalFrameDiagnostics(const GraphicsDevice& device);

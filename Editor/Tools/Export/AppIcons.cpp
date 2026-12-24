#include "Editor/Tools/Export/AppIcons.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include "stb/stb_image.h"
#include "stb/stb_image_write.h"
#include <algorithm>
#include <cmath>

namespace AppIcons {

bool load(const std::filesystem::path& png, Image& out, std::string& error) {
    std::string bytes;
    if (!FileUtil::readFile(png, bytes)) {
        error = tr("ikon okunamadı (PNG mi?): ") + png.filename().u8string();
        return false;
    }
    int w = 0, h = 0, n = 0;
    stbi_set_flip_vertically_on_load_thread(false);
    unsigned char* pixels = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                                  static_cast<int>(bytes.size()), &w, &h, &n, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        error = tr("ikon okunamadı (PNG mi?): ") + png.filename().u8string();
        return false;
    }
    // Kareye tamamla (ortala, kenarlar saydam).
    const int side = std::max(w, h);
    out.size = side;
    out.rgba.assign(static_cast<std::size_t>(side) * side * 4, 0);
    const int ox = (side - w) / 2, oy = (side - h) / 2;
    for (int y = 0; y < h; ++y)
        std::copy(pixels + static_cast<std::size_t>(y) * w * 4, pixels + static_cast<std::size_t>(y + 1) * w * 4,
                  out.rgba.begin() + (static_cast<std::ptrdiff_t>(y + oy) * side + ox) * 4);
    stbi_image_free(pixels);
    return true;
}

Image resized(const Image& src, int size) {
    Image out;
    out.size = size;
    out.rgba.assign(static_cast<std::size_t>(size) * size * 4, 0);
    if (src.size <= 0) return out;
    const int S = src.size;
    auto at = [&](int x, int y, int c) {
        return static_cast<float>(src.rgba[(static_cast<std::size_t>(y) * S + x) * 4 + c]);
    };
    const float scale = static_cast<float>(S) / static_cast<float>(size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float acc[4] = { 0, 0, 0, 0 }, weight = 0.f;
            if (scale > 1.f) {
                // Küçültme: hedef pikselin kapladığı kaynak alanın ortalaması (kesirli kenarlar dahil).
                const float x0 = x * scale, x1 = (x + 1) * scale, y0 = y * scale, y1 = (y + 1) * scale;
                for (int sy = static_cast<int>(y0); sy < std::min(S, static_cast<int>(std::ceil(y1))); ++sy) {
                    const float wy = std::min(y1, sy + 1.f) - std::max(y0, static_cast<float>(sy));
                    for (int sx = static_cast<int>(x0); sx < std::min(S, static_cast<int>(std::ceil(x1))); ++sx) {
                        const float wx = std::min(x1, sx + 1.f) - std::max(x0, static_cast<float>(sx));
                        const float w = wx * wy, a = at(sx, sy, 3) / 255.f;
                        for (int c = 0; c < 3; ++c) acc[c] += at(sx, sy, c) * a * w;
                        acc[3] += a * w;
                        weight += w;
                    }
                }
            } else {
                // Büyütme: çift doğrusal.
                const float fx = std::clamp((x + 0.5f) * scale - 0.5f, 0.f, static_cast<float>(S - 1));
                const float fy = std::clamp((y + 0.5f) * scale - 0.5f, 0.f, static_cast<float>(S - 1));
                const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
                const int jx = std::min(ix + 1, S - 1), jy = std::min(iy + 1, S - 1);
                const float tx = fx - ix, ty = fy - iy;
                const int xs[2] = { ix, jx }, ys[2] = { iy, jy };
                const float wxs[2] = { 1.f - tx, tx }, wys[2] = { 1.f - ty, ty };
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const float w = wxs[i] * wys[j], a = at(xs[i], ys[j], 3) / 255.f;
                        for (int c = 0; c < 3; ++c) acc[c] += at(xs[i], ys[j], c) * a * w;
                        acc[3] += a * w;
                        weight += w;
                    }
            }
            unsigned char* d = &out.rgba[(static_cast<std::size_t>(y) * size + x) * 4];
            const float alpha = weight > 0.f ? acc[3] / weight : 0.f;
            for (int c = 0; c < 3; ++c)
                d[c] = static_cast<unsigned char>(acc[3] > 0.f ? std::clamp(acc[c] / acc[3] + 0.5f, 0.f, 255.f) : 0.f);
            d[3] = static_cast<unsigned char>(std::clamp(alpha * 255.f + 0.5f, 0.f, 255.f));
        }
    }
    return out;
}

std::string encodePng(const Image& image) {
    std::string out;
    stbi_write_png_to_func([](void* ctx, void* data, int size) {
        static_cast<std::string*>(ctx)->append(static_cast<const char*>(data), static_cast<std::size_t>(size));
    }, &out, image.size, image.size, 4, image.rgba.data(), image.size * 4);
    return out;
}

namespace {

void putBE32(std::string& s, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) s += static_cast<char>((v >> (8 * i)) & 0xFF);
}

// icns "ARGB" girdisi (ic04 = 16 px, ic05 = 32 px): kanallar sırayla (A, R, G, B),
// her biri icns RLE'siyle; burada yalnız düz diziler (başlık 0x7F = 128 bayt).
std::string argbPayload(const Image& image) {
    std::string out = "ARGB";
    const int order[4] = { 3, 0, 1, 2 };
    const std::size_t count = static_cast<std::size_t>(image.size) * image.size;
    for (int channel : order) {
        std::size_t i = 0;
        while (i < count) {
            const std::size_t run = std::min<std::size_t>(128, count - i);
            out += static_cast<char>(run - 1);
            for (std::size_t k = 0; k < run; ++k) out += static_cast<char>(image.rgba[(i + k) * 4 + channel]);
            i += run;
        }
    }
    return out;
}

} // namespace

std::string makeIcns(const Image& source) {
    struct Kind { const char* type; int px; bool argb; };
    // iconutil'in yazdığı türler: 1x ve @2x boyutları.
    const Kind kinds[] = {
        { "ic12", 64, false },   { "ic07", 128, false }, { "ic13", 256, false }, { "ic08", 256, false },
        { "ic04", 16, true },    { "ic14", 512, false }, { "ic09", 512, false }, { "ic05", 32, true },
        { "ic10", 1024, false }, { "ic11", 32, false },
    };
    std::string body;
    for (const Kind& k : kinds) {
        const Image image = resized(source, k.px);
        const std::string payload = k.argb ? argbPayload(image) : encodePng(image);
        body += k.type;
        putBE32(body, static_cast<std::uint32_t>(payload.size() + 8));
        body += payload;
    }
    std::string out = "icns";
    putBE32(out, static_cast<std::uint32_t>(body.size() + 8));
    return out + body;
}

std::vector<IconEntry> windowsIcons(const Image& source) {
    std::vector<IconEntry> out;
    for (int px : { 16, 24, 32, 48, 64, 128, 256 }) out.push_back({ px, encodePng(resized(source, px)) });
    return out;
}

std::string makeIco(const Image& source) {
    const auto images = windowsIcons(source);
    std::string out;
    auto put = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out += static_cast<char>((value >> (8 * i)) & 255);
    };
    put(0, 2);
    put(1, 2);
    put(static_cast<std::uint32_t>(images.size()), 2);
    auto offset = static_cast<std::uint32_t>(6 + 16 * images.size());
    for (const auto& image : images) {
        put(image.size, 1);   // 0 = 256
        put(image.size, 1);
        put(0, 2);
        put(1, 2);
        put(32, 2);
        put(static_cast<std::uint32_t>(image.png.size()), 4);
        put(offset, 4);
        offset += static_cast<std::uint32_t>(image.png.size());
    }
    for (const auto& image : images) out += image.png;
    return out;
}

} // namespace AppIcons

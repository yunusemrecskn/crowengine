// CrowEngine uygulama simgesi ve logo görselleri. Karga çizimi ve piksele
// dökülmesi Editor/UI/CrowMark.h'tan gelir (editördeki işaretle aynı kod):
//
//   make_icon AppIcon.png              1024 px macOS/Windows simgesi: kemik
//                                      rengi yuvarlak kare, mürekkep karga,
//                                      altta yumuşak gölge (Big Sur ızgarası)
//   make_icon --mark logo.png [px]     zeminsiz karga (şeffaf), belgeler için
//   make_icon --svg logo.svg           simgenin vektör hali (zeminli)
//   make_icon --svg-mark karga.svg     zeminsiz karganın vektör hali
//
//   clang++ -std=c++17 -O2 -I. -IThirdParty tools/make_icon.cpp -o /tmp/make_icon
//   tools/make_icons.sh   (PNG'den AppIcon.icns ve AppIcon.ico)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#include "Editor/UI/CrowMark.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Color { float r, g, b, a; };

Color rgb(int r, int g, int b, float a = 1.f) { return { r / 255.f, g / 255.f, b / 255.f, a }; }

// Simgenin iki rengi: kemik zemin, mürekkep karga.
const Color kPaper = rgb(236, 232, 222);
const Color kInk = rgb(17, 17, 19);

Color over(Color dst, Color src) {
    const float a = src.a + dst.a * (1.f - src.a);
    if (a <= 0.f) return { 0, 0, 0, 0 };
    auto mix = [&](float s, float d) { return (s * src.a + d * dst.a * (1.f - src.a)) / a; };
    return { mix(src.r, dst.r), mix(src.g, dst.g), mix(src.b, dst.b), a };
}

bool writePng(const char* path, int N, const std::vector<Color>& px) {
    std::vector<unsigned char> bytes(px.size() * 4);
    for (size_t i = 0; i < px.size(); ++i) {
        const Color& c = px[i];
        bytes[i * 4 + 0] = static_cast<unsigned char>(std::lround(std::clamp(c.r, 0.f, 1.f) * 255.f));
        bytes[i * 4 + 1] = static_cast<unsigned char>(std::lround(std::clamp(c.g, 0.f, 1.f) * 255.f));
        bytes[i * 4 + 2] = static_cast<unsigned char>(std::lround(std::clamp(c.b, 0.f, 1.f) * 255.f));
        bytes[i * 4 + 3] = static_cast<unsigned char>(std::lround(std::clamp(c.a, 0.f, 1.f) * 255.f));
    }
    if (stbi_write_png(path, N, N, 4, bytes.data(), N * 4)) return true;
    std::fprintf(stderr, "yazılamadı: %s\n", path);
    return false;
}

// Simge: Big Sur ızgarasında 824 px gövde, altta yumuşak gölge, düz kemik
// zemin üstünde mürekkep karga.
int writeIcon(const char* path) {
    const int N = 1024, SS = CrowMark::kSupersample;
    const float cx = 512.f, cy = 500.f, half = 412.f, radius = 2.f * half * CrowMark::kTileRadius;
    const float ox = cx - half, oy = cy - half, s = 2.f * half;
    const std::vector<float> ink = CrowMark::coverage(CrowMark::polygons(false, ox, oy, s), N, SS);
    const std::vector<float> cut = CrowMark::coverage(CrowMark::polygons(true, ox, oy, s), N, SS);
    std::vector<Color> px(static_cast<size_t>(N) * N);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const size_t i = static_cast<size_t>(y) * N + x;
            const float fx = x + 0.5f, fy = y + 0.5f;
            Color c{ 0, 0, 0, 0 };
            const float shadow = CrowMark::roundedBox(fx, fy, cx, cy + 18.f, half, half, radius);
            const float sa = std::clamp(1.f - (shadow + 4.f) / 34.f, 0.f, 1.f);
            c = over(c, { 0, 0, 0, 0.28f * sa * sa });
            const float body = CrowMark::tileCoverage(fx, fy, cx, cy, half);
            c = over(c, { kPaper.r, kPaper.g, kPaper.b, body });
            c = over(c, { kInk.r, kInk.g, kInk.b, CrowMark::crowAlpha(ink[i], cut[i]) * body });
            px[i] = c;
        }
    }
    return writePng(path, N, px) ? 0 : 1;
}

// Zeminsiz karga: oyuklar gerçek boşluktur (şeffaf).
int writeMark(const char* path, int N) {
    const CrowMark::Masks masks = CrowMark::rasterize(N);
    std::vector<Color> px(static_cast<size_t>(N) * N);
    for (size_t i = 0; i < px.size(); ++i) px[i] = { kInk.r, kInk.g, kInk.b, masks.crow[i] };
    return writePng(path, N, px) ? 0 : 1;
}

// Vektör hali. tile: kemik zeminli yuvarlak kare (simge); değilse zeminsiz
// karga, oyuklar maskeyle gerçek boşluk olur (sunum, belge, koyu zemin).
int writeSvg(const char* path, bool tile) {
    // Her şekil ayrı <path>: üst üste binen parçaların (bacak, dal) sarım
    // yönleri birbirini götürüp boşluk açmasın.
    auto d = [](bool cuts, const char* fill) {
        std::string out;
        char buf[160];
        for (int i = 0; i < CrowMark::kShapeCount; ++i) {
            const CrowMark::Shape& shape = CrowMark::kShapes[i];
            if (shape.cut != cuts) continue;
            out += std::string("<path fill=\"") + fill + "\" d=\"";
            if (shape.width > 0.f) {
                // Çizgi: kenarları çokgen olarak yazılır.
                char cmd = 'M';
                CrowMark::flatten(shape, 24, [&](CrowMark::Pt p) {
                    std::snprintf(buf, sizeof buf, "%c%.1f %.1f", cmd, p.x * 1024.f, p.y * 1024.f);
                    out += buf;
                    cmd = 'L';
                });
                out += "Z\"/>";
                continue;
            }
            std::snprintf(buf, sizeof buf, "M%.1f %.1f", shape.start.x * 1024.f, shape.start.y * 1024.f);
            out += buf;
            for (int k = 0; k < shape.count; ++k) {
                const CrowMark::Seg& sg = shape.segs[k];
                std::snprintf(buf, sizeof buf, "C%.1f %.1f %.1f %.1f %.1f %.1f",
                              sg.c1.x * 1024.f, sg.c1.y * 1024.f, sg.c2.x * 1024.f, sg.c2.y * 1024.f,
                              sg.p.x * 1024.f, sg.p.y * 1024.f);
                out += buf;
            }
            out += "Z\"/>";
        }
        return out;
    };
    FILE* f = std::fopen(path, "wb");
    if (!f) { std::fprintf(stderr, "yazılamadı: %s\n", path); return 1; }
    std::fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 1024 1024\" role=\"img\" "
                    "aria-label=\"CrowEngine\">\n");
    if (tile) {
        std::fprintf(f, "  <rect width=\"1024\" height=\"1024\" rx=\"231\" fill=\"#ece8de\"/>\n  %s\n  %s\n",
                     d(false, "#111113").c_str(), d(true, "#ece8de").c_str());
    } else {
        std::fprintf(f,
                     "  <mask id=\"oyuk\"><rect width=\"1024\" height=\"1024\" fill=\"#fff\"/>%s</mask>\n"
                     "  <g mask=\"url(#oyuk)\">%s</g>\n",
                     d(true, "#000").c_str(), d(false, "#111113").c_str());
    }
    std::fprintf(f, "</svg>\n");
    std::fclose(f);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 && std::strcmp(argv[1], "--mark") == 0)
        return writeMark(argv[2], argc >= 4 ? std::max(16, std::atoi(argv[3])) : 512);
    if (argc >= 3 && std::strcmp(argv[1], "--svg") == 0) return writeSvg(argv[2], /*tile=*/true);
    if (argc >= 3 && std::strcmp(argv[1], "--svg-mark") == 0) return writeSvg(argv[2], /*tile=*/false);
    return writeIcon(argc > 1 ? argv[1] : "AppIcon.png");
}

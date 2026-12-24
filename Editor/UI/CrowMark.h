#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// ════════════════════════════════════════════════════════════════════════════
//  CrowEngine işareti: dalda tünemiş, sağa bakan bir karganın siyah silüeti.
//  Çizim tek bir yerde, birim kare koordinatlarında (x sağa, y aşağı) kübik
//  Bezier yolları olarak durur; editördeki işaret (EditorUI::DrawBrandMark),
//  uygulama simgesi ve belgelerdeki görseller (tools/make_icon.cpp) hepsi bu
//  veriden üretilir, bu yüzden hepsi aynı görünür.
//
//  Gövde "mürekkep" rengiyle doldurulur; ardından "oyuk"lar zemin rengiyle
//  üstüne çizilir (linol baskıdaki gibi): kanadı gövdeden ayıran tek boşluk,
//  gagadaki ağız çizgisi ve dalın kuyruğun önünden geçtiğini gösteren iki
//  ince kenar. Göz kare bir piksel — 2D motorun tek kırpıntısı.
//
//  Piksele dökmenin de tek yolu buradadır (rasterize): editör ve simge aracı
//  aynı fonksiyonu çağırır. Eğriler her boyutta aynı sayıda parçaya bölünür,
//  hiçbir oyuk küçük boyutta atlanmaz; bu yüzden işaret her yerde aynı
//  şekildir ve aynı boyutta piksel piksel aynı çıkar. Renkler çizenindir.
// ════════════════════════════════════════════════════════════════════════════

namespace CrowMark {

struct Pt { float x, y; };
struct Seg { Pt c1, c2, p; };          // önceki noktadan p'ye kübik Bezier

// width == 0: kapalı yol, doldurulur. width > 0: açık yol bir çizginin orta
// çizgisidir; taper ise çizgi başta width kalınlığında açılıp uca doğru
// sivrilir (oyma kalemi), değilse baştan sona aynı kalınlıktadır.
struct Shape {
    bool cut;                          // true: zemin rengiyle oyulur
    Pt start;
    const Seg* segs;
    int count;
    float width = 0.f;
    bool taper = false;
};

// Çizim 100 birimlik ızgarada tasarlandı; P() birim kareye çevirir ve
// bütün çizimi kare içinde ortalar (kZoom, kDx, kDy).
constexpr float kZoom = 1.04f, kDx = -1.2f, kDy = -1.0f;
constexpr Pt P(float x, float y) {
    return { ((x - 50.f) * kZoom + 50.f + kDx) / 100.f, ((y - 50.f) * kZoom + 50.f + kDy) / 100.f };
}

// Düz kenar: kontrol noktaları kenarın üçte birlerinde.
constexpr Seg line(Pt a, Pt b) {
    return { { a.x + (b.x - a.x) / 3.f, a.y + (b.y - a.y) / 3.f },
             { a.x + (b.x - a.x) * 2.f / 3.f, a.y + (b.y - a.y) * 2.f / 3.f }, b };
}

// ── Gövde: gaga ucundan başlar, başın üstünden sırta, kuyruğa, karına ve
//    gerdana dolaşıp gagaya döner.
inline constexpr Pt kBodyStart = P(87.6f, 31.6f);
inline constexpr Seg kBody[] = {
    { P(88.6f, 30.2f), P(88.4f, 29.4f), P(86.6f, 28.2f) },   // gaga ucundaki kanca
    { P(81.0f, 24.6f), P(74.5f, 20.9f), P(67.2f, 20.4f) },   // gaga sırtı → alın
    { P(65.0f, 15.2f), P(61.4f, 12.2f), P(56.8f, 12.2f) },   // alın → tepe
    { P(51.6f, 12.2f), P(48.0f, 15.2f), P(47.2f, 19.4f) },   // tepe → kafa arkası
    { P(46.4f, 23.0f), P(46.6f, 26.0f), P(45.8f, 28.6f) },   // ense
    { P(43.6f, 33.4f), P(38.8f, 39.2f), P(35.8f, 45.2f) },   // sırt
    { P(30.8f, 55.2f), P(24.4f, 72.0f), P(20.0f, 89.0f) },   // sırt → kuyruk ucu
    line(P(20.0f, 89.0f), P(26.0f, 92.4f)),                   // kuyruk ucu
    { P(31.0f, 84.0f), P(36.0f, 77.0f), P(40.0f, 72.0f) },   // kuyruk altı
    { P(44.0f, 70.0f), P(49.0f, 69.5f), P(54.0f, 68.0f) },   // karın altı
    { P(64.0f, 64.5f), P(70.8f, 55.0f), P(69.8f, 44.0f) },   // karın → göğüs
    { P(69.2f, 38.6f), P(68.4f, 35.0f), P(70.0f, 31.8f) },   // göğüs → gerdan → çene
    { P(76.0f, 32.3f), P(83.0f, 32.4f), P(87.6f, 31.6f) },   // alt gaga → uç
};

// ── Bacaklar (dala girer) ve dal.
inline constexpr Seg kLegBack[] = {
    line(P(50.6f, 66.0f), P(55.4f, 66.0f)),
    line(P(55.4f, 66.0f), P(55.4f, 81.0f)),
    line(P(55.4f, 81.0f), P(52.2f, 81.0f)),
    line(P(52.2f, 81.0f), P(50.6f, 66.0f)),
};
inline constexpr Seg kLegFront[] = {
    line(P(56.4f, 64.0f), P(61.2f, 63.0f)),
    line(P(61.2f, 63.0f), P(61.8f, 81.0f)),
    line(P(61.8f, 81.0f), P(58.6f, 81.0f)),
    line(P(58.6f, 81.0f), P(56.4f, 64.0f)),
};
inline constexpr Seg kPerch[] = {
    line(P(16.0f, 79.6f), P(84.0f, 79.4f)),
    { P(86.2f, 79.4f), P(86.2f, 83.8f), P(84.0f, 83.8f) },
    line(P(84.0f, 83.8f), P(16.0f, 84.0f)),
    { P(13.8f, 84.0f), P(13.8f, 79.6f), P(16.0f, 79.6f) },
};

// ── Oyuklar.
inline constexpr Seg kEye[] = {
    line(P(58.8f, 19.2f), P(62.4f, 19.2f)),
    line(P(62.4f, 19.2f), P(62.4f, 22.8f)),
    line(P(62.4f, 22.8f), P(58.8f, 22.8f)),
    line(P(58.8f, 22.8f), P(58.8f, 19.2f)),
};
// Ağız çizgisi: gaga dibinden uca doğru sivrilen ince yarık.
inline constexpr Seg kGape[] = { { P(73.0f, 30.0f), P(78.0f, 29.8f), P(83.0f, 29.6f) } };
// Kanadı ayıran boşluk: enseden kanadın ön kenarı boyunca bileğe iner,
// kanadın alt kenarından kanat ucuna süzülüp sırttan çıkar. Arada kalan
// hilal kanattır; baş, gövde ve kuyruk tek parça kalır.
inline constexpr Seg kWing[] = {
    { P(50.0f, 31.5f), P(60.0f, 38.5f), P(61.5f, 49.0f) },
    { P(62.5f, 58.0f), P(44.0f, 63.5f), P(22.6f, 72.8f) },
};

// Dal kuyruğun önünden geçer: kuyrukla kesiştiği yerde üstünde ve altında
// ince boşluk.
inline constexpr Seg kPerchTop[] = { line(P(12.0f, 78.6f), P(40.0f, 78.5f)) };
inline constexpr Seg kPerchBottom[] = { line(P(12.0f, 85.0f), P(40.0f, 84.9f)) };

inline constexpr Shape kShapes[] = {
    { false, kBodyStart, kBody, int(sizeof(kBody) / sizeof(Seg)) },
    { false, P(50.6f, 66.0f), kLegBack, 4 },
    { false, P(56.4f, 64.0f), kLegFront, 4 },
    { false, P(16.0f, 79.6f), kPerch, 4 },
    { true,  P(58.8f, 19.2f), kEye, 4 },
    { true,  P(68.6f, 30.4f), kGape, 1, 0.011f, true },
    { true,  P(43.0f, 27.0f), kWing, 2, 0.017f },
    { true,  P(12.0f, 78.6f), kPerchTop, 1, 0.014f },
    { true,  P(12.0f, 85.0f), kPerchBottom, 1, 0.014f },
};
inline constexpr int kShapeCount = int(sizeof(kShapes) / sizeof(Shape));

// Kübik Bezier üzerindeki nokta.
inline Pt bezier(Pt a, const Seg& s, float t) {
    const float u = 1.f - t;
    const float w0 = u * u * u, w1 = 3.f * u * u * t, w2 = 3.f * u * t * t, w3 = t * t * t;
    return { w0 * a.x + w1 * s.c1.x + w2 * s.c2.x + w3 * s.p.x,
             w0 * a.y + w1 * s.c1.y + w2 * s.c2.y + w3 * s.p.y };
}

// Şekli birim karede çokgene açar: emit(Pt) her köşe için bir kez çağrılır
// (kapanış noktası tekrar edilmez). Darbeler iki kenarıyla tek çokgen olur.
template <class Emit>
void flatten(const Shape& shape, int steps, Emit&& emit) {
    if (shape.width <= 0.f) {
        Pt at = shape.start;
        emit(at);
        for (int i = 0; i < shape.count; ++i) {
            const Seg& s = shape.segs[i];
            const bool last = i == shape.count - 1;
            for (int k = 1; k <= steps; ++k) {
                if (last && k == steps) break;
                emit(bezier(at, s, float(k) / float(steps)));
            }
            at = s.p;
        }
        return;
    }
    // Çizgi: orta çizgi örneklenir, iki yanına normal boyunca açılır.
    // Sivrilen çizgide kalınlık başta yuvarlakça açılır, sonra uca doğru
    // incelir (oyma kalemi gibi).
    const int n = steps * shape.count * 2;
    auto center = [&](float u) {           // u: 0..count
        int i = int(u);
        if (i >= shape.count) i = shape.count - 1;
        const Pt from = i == 0 ? shape.start : shape.segs[i - 1].p;
        return bezier(from, shape.segs[i], u - float(i));
    };
    auto side = [&](int k, float sign) {
        const float total = float(shape.count);
        const float u = total * float(k) / float(n), d = 0.002f;
        const Pt a = center(std::fmax(0.f, u - d)), b = center(std::fmin(total, u + d));
        float nx = -(b.y - a.y), ny = b.x - a.x;
        const float len = std::sqrt(nx * nx + ny * ny);
        nx /= len; ny /= len;
        const float t = float(k) / float(n);
        float w = 0.5f * shape.width;
        if (shape.taper) w *= std::sqrt(std::fmin(1.f, t / 0.06f)) * std::pow(1.f - t, 0.9f);
        const Pt c = center(u);
        return Pt{ c.x + nx * w * sign, c.y + ny * w * sign };
    };
    for (int k = 0; k <= n; ++k) emit(side(k, 1.f));
    for (int k = shape.taper ? n - 1 : n; k >= (shape.taper ? 1 : 0); --k) emit(side(k, -1.f));
}

// ── Piksele dökme ─────────────────────────────────────────────────────────
// Sabit örnekleme: eğri başına kFlattenSteps parça, piksel satırı başına
// kSupersample alt satır (yatayda aralığın piksel içindeki payı tam alınır).
constexpr int kFlattenSteps = 48;
constexpr int kSupersample = 16;
// Zemin karesinin köşe yarıçapı, kenarın oranı olarak (macOS ızgarası 186/824).
constexpr float kTileRadius = 186.f / 824.f;

using Poly = std::vector<Pt>;

// Şekilleri piksel uzayında çokgenlere açar (karga (ox, oy)'de, s piksel).
// Hepsi aynı yöne çevrilir: sıfırdan farklı sarım kuralı örtüşen şekillerin
// (gövde, bacak, dal) birleşimini verir.
inline std::vector<Poly> polygons(bool cuts, float ox, float oy, float s) {
    std::vector<Poly> out;
    for (int i = 0; i < kShapeCount; ++i) {
        const Shape& shape = kShapes[i];
        if (shape.cut != cuts) continue;
        Poly poly;
        flatten(shape, kFlattenSteps, [&](Pt p) { poly.push_back({ ox + p.x * s, oy + p.y * s }); });
        float area = 0.f;
        for (size_t k = 0; k < poly.size(); ++k) {
            const Pt& a = poly[k];
            const Pt& b = poly[(k + 1) % poly.size()];
            area += a.x * b.y - b.x * a.y;
        }
        if (area < 0.f) std::reverse(poly.begin(), poly.end());
        out.push_back(std::move(poly));
    }
    return out;
}

// N×N kapsama maskesi (satır 0 üstte; değerler 0..1, örtüşmede 1'i aşabilir).
inline std::vector<float> coverage(const std::vector<Poly>& polys, int N, int SS = kSupersample) {
    std::vector<float> cov(static_cast<size_t>(N) * N, 0.f);
    struct Cross { float x; int dir; };
    std::vector<Cross> xs;
    for (int y = 0; y < N; ++y) {
        float* row = &cov[static_cast<size_t>(y) * N];
        for (int j = 0; j < SS; ++j) {
            const float sy = y + (j + 0.5f) / SS;
            xs.clear();
            for (const Poly& poly : polys) {
                for (size_t k = 0; k < poly.size(); ++k) {
                    const Pt& a = poly[k];
                    const Pt& b = poly[(k + 1) % poly.size()];
                    if ((a.y <= sy) == (b.y <= sy)) continue;
                    const float t = (sy - a.y) / (b.y - a.y);
                    xs.push_back({ a.x + t * (b.x - a.x), b.y > a.y ? 1 : -1 });
                }
            }
            std::sort(xs.begin(), xs.end(), [](const Cross& a, const Cross& b) { return a.x < b.x; });
            int winding = 0;
            for (size_t k = 0; k + 1 < xs.size(); ++k) {
                winding += xs[k].dir;
                if (winding == 0) continue;
                const float x0 = std::clamp(xs[k].x, 0.f, float(N)), x1 = std::clamp(xs[k + 1].x, 0.f, float(N));
                for (int px = int(x0); px < N && px < x1; ++px) {
                    const float span = std::min(x1, px + 1.f) - std::max(x0, float(px));
                    if (span > 0.f) row[px] += span / SS;
                }
            }
        }
    }
    return cov;
}

// Yuvarlak köşeli kutunun işaretli uzaklığı (içi negatif).
inline float roundedBox(float px, float py, float cx, float cy, float hw, float hh, float r) {
    const float qx = std::fabs(px - cx) - hw + r;
    const float qy = std::fabs(py - cy) - hh + r;
    const float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - r;
}

// Yarıçapı halfSize * 2 * kTileRadius olan zemin karesinin pikseldeki kapsaması.
inline float tileCoverage(float px, float py, float cx, float cy, float halfSize) {
    return std::clamp(0.5f - roundedBox(px, py, cx, cy, halfSize, halfSize, 2.f * halfSize * kTileRadius),
                      0.f, 1.f);
}

// Karganın pikseldeki örtüsü: mürekkep kapsaması, oyukların deldiği kadar
// eksik. Mürekkebi zeminin üstüne bu alfayla koymak, mürekkebi koyup
// oyukları zemin rengiyle üstüne çizmekle aynı sonucu verir.
inline float crowAlpha(float ink, float cut) {
    ink = std::min(ink, 1.f);
    return ink * (1.f - std::min(cut, 1.f) * ink);
}

// N×N kareyi dolduran işaret: zemin karesinin ve karganın örtüleri (0..1,
// satır 0 üstte). Editör ikisini kendi renkleriyle üst üste çizer.
struct Masks { std::vector<float> tile, crow; };
inline Masks rasterize(int N) {
    const float s = float(N);
    const std::vector<float> ink = coverage(polygons(false, 0.f, 0.f, s), N);
    const std::vector<float> cut = coverage(polygons(true, 0.f, 0.f, s), N);
    Masks m;
    m.tile.resize(ink.size());
    m.crow.resize(ink.size());
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const size_t i = static_cast<size_t>(y) * N + x;
            m.tile[i] = tileCoverage(x + 0.5f, y + 0.5f, 0.5f * s, 0.5f * s, 0.5f * s);
            m.crow[i] = crowAlpha(ink[i], cut[i]);
        }
    return m;
}

} // namespace CrowMark

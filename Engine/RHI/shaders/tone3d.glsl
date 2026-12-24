// ══════════════════════════════════════════════════════════════════════════════
//  Ton eşleme ve HDR çıkışı yardımcıları (mesh3d.frag, sky3d.frag).
//  three_d_common.glsl'den sonra dahil edilir (Frame3D bloğunu okur).
//  Metal karşılığı three_d.metal'dedir.
//
//  Frame3D::ambientGround.w ton eşleme kipidir: 0 doğrusal, 1 ACES —
//  ekran rengi (sRGB) yazılır. 2 eklenirse HDR çıkışı: pozlanmış doğrusal
//  sahne rengi yazılır; ton eşlemeyi ve 2.2 üssünü Renderer3D'nin Resolve
//  geçişi yapar (bloom ve otomatik pozlama ondan önce).
// ══════════════════════════════════════════════════════════════════════════════

bool hdrOutput() { return frame.ambientGround.w > 1.5; }
bool acesToneMap() { return frame.ambientGround.w - (hdrOutput() ? 2.0 : 0.0) > 0.5; }

vec3 srgbToLinear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }
vec3 linearToSrgb(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }

// ACES (Narkowicz 2015).
vec3 acesFilm(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// acesFilm'in tersi (y ≤ 1): (2.43y − 2.51)x² + (0.59y − 0.03)x + 0.14y = 0'ın
// artı kökü. y = 1 → ≈ 7.24.
vec3 inverseAces(vec3 y) {
    vec3 a = 2.43 * y - 2.51;
    vec3 b = 0.59 * y - 0.03;
    return (-b - sqrt(max(b * b - 4.0 * a * (0.14 * y), vec3(0.0)))) / (2.0 * a);
}

// HDR çıkışında, ekranda y (ton eşlenmiş, doğrusal) görünecek değer: ışıksız
// çizimler ve gök ekran rengidir; LDR yoluyla aynı görünsünler diye ton
// eşlemenin tersiyle yazılırlar (otomatik pozlama 0 EV'de birebir).
vec3 displayToHdr(vec3 y) { return acesToneMap() ? inverseAces(min(y, vec3(1.0))) : y; }

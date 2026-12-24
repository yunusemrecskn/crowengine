#version 450
#extension GL_GOOGLE_include_directive : require
// 3D ekran uzayı geçişleri — parça aşaması (RHI/RHI3D.h: ScreenPass3D):
//   0 Occlusion      GTAO (Jimenez 2016; XeGTAO'nun dilim/ufuk integrali):
//                    ön geçişin derinliğinden görüş uzayı konumu ve normali,
//                    her dilimde iki yöndeki en yüksek ufuk açısı, kosinüs
//                    ağırlıklı görünürlüğün analitik integrali.
//   1 OcclusionBlur  derinliğe (yüzeyin düzlemine) duyarlı 5 × 5 bulanıklık;
//                    çekirdek 4 × 4 kutunun [½ ½] ile evrişimidir: GTAO'nun
//                    4 × 4 titreme desenini düz yüzeyde tam söndürür.
//                    İkisi de seyrek çözünürlükte çalışabilir: çıktı pikseli
//                    derinliğin (k·x, k·y) pikselidir (k = params[2].x).
//   2 Antialias      FXAA 3.11 kalite yolu (Lottes): kenarın yönü ve ucu aranır,
//                    piksel kenara dik kaydırılarak örneklenir.
//   3..8 HDR hattı   kopya, bloom (Jimenez 2014: 13 örnekli aşağı örnekleme,
//                    çadır büyütme), log2 parlaklık özeti, göz uyumu, ton
//                    eşleme. Renkler ön-çarpılmış ve doğrusal; alfa örtüdür.
//   9..11 hacimsel   sisin saçtığı güneş ışığı: ışın yürüyüşü (gölge
//        güneş ışığı kademelerinden görünürlük), derinliğe duyarlı bulanıklık
//                    ve tam boya büyütüp ekleme (RHI3D.h).
//   12 Temporal      zamansal kenar yumuşatma (TAA; Karis 2014, Salvi 2016):
//                    geçmiş hızla taşınır, Catmull-Rom ile örneklenir,
//                    komşuluğun YCoCg kutusuna kırpılıp yeni örnekle karışır.
#include "screen3d_common.glsl"

layout(set = 0, binding = 1) uniform sampler2D uSource;
layout(set = 0, binding = 2) uniform sampler2D uDepth;
layout(set = 0, binding = 3) uniform sampler2D uAux0;
layout(set = 0, binding = 4) uniform sampler2D uAux1;
layout(set = 0, binding = 5) uniform sampler2DShadow uShadow;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

const float kPI = 3.14159265;
const float kHalfPI = 1.57079633;
// 4 × 4 sıralı titreme deseni (0..15).
const float kBayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                   3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);

float depthAt(vec2 uv) { return textureLod(uDepth, uv, 0.0).r; }

// Çıktı pikselinin temsil ettiği derinlik pikselinin UV'si (texel.zw = 1 / derinlik boyu).
vec2 depthPixelUV(vec2 cell) { return (cell * max(sp.params[2].x, 1.0) + 0.5) * sp.texel.zw; }

// Görüş uzayı konumu: uv (satır 0 = alt) ve derinlik (0..1, GL kuralı).
vec3 viewPosition(vec2 uv, float depth) {
    vec4 p = sp.invProjection * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}

vec4 occlusion() {
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 uv = depthPixelUV(cell);
    float depth = depthAt(uv);
    if (depth >= 1.0) return vec4(1.0);   // gök / boş
    vec3 P = viewPosition(uv, depth);
    // Normal: iki yandaki farklardan derinliği merkeze yakın olanı (kenarda
    // öteki yüzeye atlamaz). Uzunluklar derinlik pikseliyle.
    vec2 t = sp.texel.zw;
    vec3 Pl = viewPosition(uv - vec2(t.x, 0.0), depthAt(uv - vec2(t.x, 0.0)));
    vec3 Pr = viewPosition(uv + vec2(t.x, 0.0), depthAt(uv + vec2(t.x, 0.0)));
    vec3 Pd = viewPosition(uv - vec2(0.0, t.y), depthAt(uv - vec2(0.0, t.y)));
    vec3 Pu = viewPosition(uv + vec2(0.0, t.y), depthAt(uv + vec2(0.0, t.y)));
    vec3 dx = abs(Pr.z - P.z) < abs(P.z - Pl.z) ? Pr - P : P - Pl;
    vec3 dy = abs(Pu.z - P.z) < abs(P.z - Pd.z) ? Pu - P : P - Pd;
    bool ortho = sp.projection.z > 0.5;
    vec3 V = ortho ? vec3(0.0, 0.0, 1.0) : normalize(-P);
    vec3 N = cross(dx, dy);
    float nn = dot(N, N);
    N = nn > 1e-20 ? N * inversesqrt(nn) : V;
    if (dot(N, V) < 0.0) N = -N;

    // Dünya yarıçapının ekrandaki karşılığı (UV), en büyük yarıçapla sınırlı.
    float radius = sp.params[0].x;
    float invDepth = ortho ? 1.0 : 1.0 / max(-P.z, 1e-4);
    vec2 radiusUV = 0.5 * sp.projection.xy * (radius * invDepth);
    if (radiusUV.y > sp.params[0].z) radiusUV *= sp.params[0].z / radiusUV.y;
    float radiusPx = radiusUV.y / t.y;
    if (radiusPx < 1.5) return vec4(1.0);   // yarıçap pikselden küçük: ortam gölgesi yok

    // Uzaklıkla sönme: yarıçapın sonundaki örnekler etkisizleşir.
    float falloffRange = max(sp.params[0].w * radius, 1e-4);
    float falloffMul = -1.0 / falloffRange;
    float falloffAdd = (radius - falloffRange) / falloffRange + 1.0;

    ivec2 pixel = ivec2(cell);
    int index = (pixel.x & 3) + ((pixel.y & 3) << 2);
    float noiseSlice = (kBayer[index] + 0.5) * (1.0 / 16.0);
    float noiseStep = (kBayer[(index * 7 + 5) & 15] + 0.5) * (1.0 / 16.0);
    int slices = max(int(sp.params[1].x + 0.5), 1);
    int steps = max(int(sp.params[1].y + 0.5), 1);

    float visibility = 0.0;
    for (int slice = 0; slice < slices; ++slice) {
        float phi = (float(slice) + noiseSlice) * (kPI / float(slices));
        vec2 omega = vec2(cos(phi), sin(phi));
        // Dilim düzlemi: bakış yönü V ve ekrandaki yön ω.
        vec3 direction = vec3(omega, 0.0);
        vec3 orthoDirection = direction - dot(direction, V) * V;
        vec3 axis = normalize(cross(orthoDirection, V));
        vec3 projectedN = N - axis * dot(N, axis);
        float projectedLength = length(projectedN);
        float signN = dot(orthoDirection, projectedN) < 0.0 ? -1.0 : 1.0;
        float cosN = clamp(dot(projectedN, V) / max(projectedLength, 1e-5), 0.0, 1.0);
        float n = signN * acos(cosN);
        // Engel yoksa ufuk, normalin yarım küresinin kenarıdır.
        float lowCos0 = cos(n + kHalfPI);
        float lowCos1 = cos(n - kHalfPI);
        float horizon0 = lowCos0, horizon1 = lowCos1;
        for (int j = 0; j < steps; ++j) {
            float s = (float(j) + noiseStep) / float(steps);
            s *= s;   // merkeze yakın örnekler sık
            // Piksel merkezlerine oturtulur (derinlik ve konum aynı pikselden), en az 1 piksel.
            vec2 offset = floor(omega * mix(1.0, radiusPx, s) + 0.5) * t;
            vec2 uv0 = uv + offset, uv1 = uv - offset;
            vec3 delta0 = viewPosition(uv0, depthAt(uv0)) - P;
            vec3 delta1 = viewPosition(uv1, depthAt(uv1)) - P;
            float dist0 = length(delta0), dist1 = length(delta1);
            float cos0 = dot(delta0, V) / max(dist0, 1e-5);
            float cos1 = dot(delta1, V) / max(dist1, 1e-5);
            float w0 = clamp(dist0 * falloffMul + falloffAdd, 0.0, 1.0);
            float w1 = clamp(dist1 * falloffMul + falloffAdd, 0.0, 1.0);
            horizon0 = max(horizon0, mix(lowCos0, cos0, w0));
            horizon1 = max(horizon1, mix(lowCos1, cos1, w1));
        }
        // Ufuk açıları (+ω yönü pozitif), normalin yarım küresine kıstırılır.
        float h0 = -acos(clamp(horizon1, -1.0, 1.0));
        float h1 = acos(clamp(horizon0, -1.0, 1.0));
        h0 = n + clamp(h0 - n, -kHalfPI, kHalfPI);
        h1 = n + clamp(h1 - n, -kHalfPI, kHalfPI);
        float sinN = sin(n);
        float arc0 = (cosN + 2.0 * h0 * sinN - cos(2.0 * h0 - n)) * 0.25;
        float arc1 = (cosN + 2.0 * h1 * sinN - cos(2.0 * h1 - n)) * 0.25;
        visibility += projectedLength * (arc0 + arc1);
    }
    visibility = clamp(visibility / float(slices), 0.0, 1.0);
    return vec4(pow(visibility, sp.params[0].y), 0.0, 0.0, 1.0);
}

vec4 occlusionBlur() {
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 uv = depthPixelUV(cell);
    float depth = depthAt(uv);
    if (depth >= 1.0) return vec4(1.0);
    vec2 t = sp.texel.zw;
    float scale = max(sp.params[2].x, 1.0);   // komşu çıktı pikseli = scale derinlik pikseli
    float z = viewPosition(uv, depth).z;
    // Merkezin derinlik eğimi (kenarda öteki yüzeye atlamayan tek yanlı fark):
    // eğik düzlemde komşular düzlemin öngördüğü derinlikle karşılaştırılır.
    float zl = viewPosition(uv - vec2(t.x, 0.0), depthAt(uv - vec2(t.x, 0.0))).z;
    float zr = viewPosition(uv + vec2(t.x, 0.0), depthAt(uv + vec2(t.x, 0.0))).z;
    float zd = viewPosition(uv - vec2(0.0, t.y), depthAt(uv - vec2(0.0, t.y))).z;
    float zu = viewPosition(uv + vec2(0.0, t.y), depthAt(uv + vec2(0.0, t.y))).z;
    float gx = abs(zr - z) < abs(z - zl) ? zr - z : z - zl;
    float gy = abs(zu - z) < abs(z - zd) ? zu - z : z - zd;
    float tolerance = 0.02 * abs(z) + 0.02;
    float sum = 0.0, weight = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec2 o = vec2(float(x), float(y));
            vec2 tap = depthPixelUV(cell + o);
            float k = (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            float zi = viewPosition(tap, depthAt(tap)).z;
            float expected = z + (gx * o.x + gy * o.y) * scale;
            float w = k * max(0.0, 1.0 - abs(zi - expected) / tolerance);
            sum += textureLod(uSource, (cell + o + 0.5) * sp.texel.xy, 0.0).r * w;
            weight += w;
        }
    float center = textureLod(uSource, (cell + 0.5) * sp.texel.xy, 0.0).r;
    return vec4(weight > 1e-4 ? sum / weight : center, 0.0, 0.0, 1.0);
}

float luma(vec4 c) { return dot(c.rgb, vec3(0.299, 0.587, 0.114)); }

vec4 antialias() {
    vec2 rcpFrame = sp.texel.zw;
    float subpixQuality = sp.params[0].x;
    float edgeThreshold = sp.params[0].y;
    float edgeThresholdMin = sp.params[0].z;
    vec2 posM = vUV;
    vec4 rgbyM = textureLod(uSource, posM, 0.0);
    float lumaM = luma(rgbyM);
    float lumaS = luma(textureLodOffset(uSource, posM, 0.0, ivec2(0, 1)));
    float lumaE = luma(textureLodOffset(uSource, posM, 0.0, ivec2(1, 0)));
    float lumaN = luma(textureLodOffset(uSource, posM, 0.0, ivec2(0, -1)));
    float lumaW = luma(textureLodOffset(uSource, posM, 0.0, ivec2(-1, 0)));
    float rangeMax = max(max(lumaN, lumaW), max(lumaE, max(lumaS, lumaM)));
    float rangeMin = min(min(lumaN, lumaW), min(lumaE, min(lumaS, lumaM)));
    float range = rangeMax - rangeMin;
    if (range < max(edgeThresholdMin, rangeMax * edgeThreshold)) return rgbyM;

    float lumaNW = luma(textureLodOffset(uSource, posM, 0.0, ivec2(-1, -1)));
    float lumaSE = luma(textureLodOffset(uSource, posM, 0.0, ivec2(1, 1)));
    float lumaNE = luma(textureLodOffset(uSource, posM, 0.0, ivec2(1, -1)));
    float lumaSW = luma(textureLodOffset(uSource, posM, 0.0, ivec2(-1, 1)));
    float lumaNS = lumaN + lumaS;
    float lumaWE = lumaW + lumaE;
    float subpixRcpRange = 1.0 / range;
    float subpixNSWE = lumaNS + lumaWE;
    float edgeHorz1 = -2.0 * lumaM + lumaNS;
    float edgeVert1 = -2.0 * lumaM + lumaWE;
    float lumaNESE = lumaNE + lumaSE;
    float lumaNWNE = lumaNW + lumaNE;
    float edgeHorz2 = -2.0 * lumaE + lumaNESE;
    float edgeVert2 = -2.0 * lumaN + lumaNWNE;
    float lumaNWSW = lumaNW + lumaSW;
    float lumaSWSE = lumaSW + lumaSE;
    float edgeHorz4 = abs(edgeHorz1) * 2.0 + abs(edgeHorz2);
    float edgeVert4 = abs(edgeVert1) * 2.0 + abs(edgeVert2);
    float edgeHorz3 = -2.0 * lumaW + lumaNWSW;
    float edgeVert3 = -2.0 * lumaS + lumaSWSE;
    float edgeHorz = abs(edgeHorz3) + edgeHorz4;
    float edgeVert = abs(edgeVert3) + edgeVert4;
    float subpixNWSWNESE = lumaNWSW + lumaNESE;
    float lengthSign = rcpFrame.x;
    bool horzSpan = edgeHorz >= edgeVert;
    float subpixA = subpixNSWE * 2.0 + subpixNWSWNESE;
    if (!horzSpan) {
        lumaN = lumaW;
        lumaS = lumaE;
    } else {
        lengthSign = rcpFrame.y;
    }
    float subpixB = subpixA * (1.0 / 12.0) - lumaM;
    float gradientN = lumaN - lumaM;
    float gradientS = lumaS - lumaM;
    float lumaNN = lumaN + lumaM;
    float lumaSS = lumaS + lumaM;
    bool pairN = abs(gradientN) >= abs(gradientS);
    float gradient = max(abs(gradientN), abs(gradientS));
    if (pairN) lengthSign = -lengthSign;
    float subpixC = clamp(abs(subpixB) * subpixRcpRange, 0.0, 1.0);

    vec2 posB = posM;
    vec2 offNP = horzSpan ? vec2(rcpFrame.x, 0.0) : vec2(0.0, rcpFrame.y);
    if (!horzSpan) posB.x += lengthSign * 0.5;
    else posB.y += lengthSign * 0.5;

    // Kenar boyunca iki yöne arama (kalite ön ayarı 29: 12 adım).
    const float kStep[12] = float[12](1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);
    if (!pairN) lumaNN = lumaSS;
    float gradientScaled = gradient * 0.25;
    float lumaMM = lumaM - lumaNN * 0.5;
    bool lumaMLTZero = lumaMM < 0.0;
    vec2 posN = posB - offNP * kStep[0];
    vec2 posP = posB + offNP * kStep[0];
    float lumaEndN = luma(textureLod(uSource, posN, 0.0)) - lumaNN * 0.5;
    float lumaEndP = luma(textureLod(uSource, posP, 0.0)) - lumaNN * 0.5;
    bool doneN = abs(lumaEndN) >= gradientScaled;
    bool doneP = abs(lumaEndP) >= gradientScaled;
    for (int i = 1; i < 12; ++i) {
        if (doneN && doneP) break;
        if (!doneN) {
            posN -= offNP * kStep[i];
            lumaEndN = luma(textureLod(uSource, posN, 0.0)) - lumaNN * 0.5;
            doneN = abs(lumaEndN) >= gradientScaled;
        }
        if (!doneP) {
            posP += offNP * kStep[i];
            lumaEndP = luma(textureLod(uSource, posP, 0.0)) - lumaNN * 0.5;
            doneP = abs(lumaEndP) >= gradientScaled;
        }
    }
    float dstN = horzSpan ? posM.x - posN.x : posM.y - posN.y;
    float dstP = horzSpan ? posP.x - posM.x : posP.y - posM.y;
    bool goodSpanN = (lumaEndN < 0.0) != lumaMLTZero;
    bool goodSpanP = (lumaEndP < 0.0) != lumaMLTZero;
    float spanLength = dstP + dstN;
    bool directionN = dstN < dstP;
    float dst = min(dstN, dstP);
    bool goodSpan = directionN ? goodSpanN : goodSpanP;
    float pixelOffset = 0.5 - dst / spanLength;
    float subpixD = -2.0 * subpixC + 3.0;
    float subpixE = subpixC * subpixC;
    float subpixF = subpixD * subpixE;
    float subpixH = subpixF * subpixF * subpixQuality;
    float pixelOffsetSubpix = max(goodSpan ? pixelOffset : 0.0, subpixH);
    if (!horzSpan) posM.x += pixelOffsetSubpix * lengthSign;
    else posM.y += pixelOffsetSubpix * lengthSign;
    return textureLod(uSource, posM, 0.0);
}

// ── HDR hattı ────────────────────────────────────────────────────────────────
// Doğrusal rengin parlaklığı (Rec. 709).
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// mesh3d.frag'daki ACES (Narkowicz) ile aynı.
vec3 acesFilm(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// 13 örnek; her 2 × 2 kutu dört örneğin ortalaması (örnekler çift doğrusal:
// kutular kaynağın 4 × 4'ünü örter). Köşe kutuları 0.125, merkez 0.5.
vec4 bloomDown() {
    vec2 t = sp.texel.zw;
    vec4 a = textureLod(uSource, vUV + t * vec2(-2.0, 2.0), 0.0);
    vec4 b = textureLod(uSource, vUV + t * vec2(0.0, 2.0), 0.0);
    vec4 c = textureLod(uSource, vUV + t * vec2(2.0, 2.0), 0.0);
    vec4 d = textureLod(uSource, vUV + t * vec2(-2.0, 0.0), 0.0);
    vec4 e = textureLod(uSource, vUV, 0.0);
    vec4 f = textureLod(uSource, vUV + t * vec2(2.0, 0.0), 0.0);
    vec4 g = textureLod(uSource, vUV + t * vec2(-2.0, -2.0), 0.0);
    vec4 h = textureLod(uSource, vUV + t * vec2(0.0, -2.0), 0.0);
    vec4 i = textureLod(uSource, vUV + t * vec2(2.0, -2.0), 0.0);
    vec4 j = textureLod(uSource, vUV + t * vec2(-1.0, 1.0), 0.0);
    vec4 k = textureLod(uSource, vUV + t * vec2(1.0, 1.0), 0.0);
    vec4 l = textureLod(uSource, vUV + t * vec2(-1.0, -1.0), 0.0);
    vec4 m = textureLod(uSource, vUV + t * vec2(1.0, -1.0), 0.0);
    vec4 box0 = (a + b + d + e) * 0.25;
    vec4 box1 = (b + c + e + f) * 0.25;
    vec4 box2 = (d + e + g + h) * 0.25;
    vec4 box3 = (e + f + h + i) * 0.25;
    vec4 box4 = (j + k + l + m) * 0.25;
    vec4 w = vec4(0.125);
    float wc = 0.5;
    if (sp.params[0].x > 0.5) {
        // Karis ortalaması: kutular parlaklıklarıyla ters ağırlıklı (tek bir
        // çok parlak piksel kareden kareye titreşmez); ağırlıklar 1'e ölçeklenir.
        w /= vec4(1.0) + vec4(luminance(box0.rgb), luminance(box1.rgb), luminance(box2.rgb), luminance(box3.rgb));
        wc /= 1.0 + luminance(box4.rgb);
        float sum = w.x + w.y + w.z + w.w + wc;
        w /= sum;
        wc /= sum;
    }
    return box0 * w.x + box1 * w.y + box2 * w.z + box3 * w.w + box4 * wc;
}

// 3 × 3 çadır (1 2 1 / 2 4 2 / 1 2 1) / 16; t kaynağın texel'i.
vec4 tent(sampler2D tex, vec2 uv, vec2 t) {
    vec4 s = textureLod(tex, uv, 0.0) * 4.0;
    s += (textureLod(tex, uv + vec2(t.x, 0.0), 0.0) + textureLod(tex, uv - vec2(t.x, 0.0), 0.0) +
          textureLod(tex, uv + vec2(0.0, t.y), 0.0) + textureLod(tex, uv - vec2(0.0, t.y), 0.0)) * 2.0;
    s += textureLod(tex, uv + t, 0.0) + textureLod(tex, uv - t, 0.0) +
         textureLod(tex, uv + vec2(t.x, -t.y), 0.0) + textureLod(tex, uv + vec2(-t.x, t.y), 0.0);
    return s * (1.0 / 16.0);
}

vec4 bloomUp() {
    return mix(textureLod(uAux0, vUV, 0.0), tent(uSource, vUV, sp.texel.zw), sp.params[0].x);
}

// Ön-çarpılmış rengin (ağırlık · log2 parlaklık, ağırlık); ağırlık örtüdür.
vec2 logLuminance(vec4 c, vec2 range) {
    float w = clamp(c.a, 0.0, 1.0);
    float L = luminance(c.rgb) / clamp(c.a, 1e-4, 1.0);
    return vec2(w * clamp(log2(max(L, 1e-9)), range.x, range.y), w);
}

// Dört çift doğrusal örnek, kaynağın 4 × 4 bloğu. Ağırlıklı toplamlar düz
// ortalanır: oran (r / g) her düzeyde ağırlıklı ortalamadır.
vec4 luminanceReduce() {
    vec2 t = sp.texel.zw;
    vec4 s0 = textureLod(uSource, vUV + vec2(-t.x, -t.y), 0.0);
    vec4 s1 = textureLod(uSource, vUV + vec2(t.x, -t.y), 0.0);
    vec4 s2 = textureLod(uSource, vUV + vec2(-t.x, t.y), 0.0);
    vec4 s3 = textureLod(uSource, vUV + vec2(t.x, t.y), 0.0);
    if (sp.params[0].x > 0.5) {
        vec2 range = sp.params[0].yz;
        vec2 r = logLuminance(s0, range) + logLuminance(s1, range) + logLuminance(s2, range) +
                 logLuminance(s3, range);
        return vec4(r * 0.25, 0.0, 1.0);
    }
    return vec4((s0.rg + s1.rg + s2.rg + s3.rg) * 0.25, 0.0, 1.0);
}

// Göz uyumu (EV uzayında üstel yaklaşma). Örtü yoksa (boş görüntü) önceki
// değer korunur; doğrudan hedefte (oran ≥ 1) 0 EV.
vec4 adapt() {
    vec4 m = textureLod(uSource, vec2(0.5), 0.0);
    float prev = textureLod(uAux0, vec2(0.5), 0.0).r;
    float lo = sp.params[0].y, hi = sp.params[0].z, rate = sp.params[0].w;
    float target = m.g > 1e-4 ? clamp(sp.params[0].x - m.r / m.g, lo, hi) : (rate >= 1.0 ? clamp(0.0, lo, hi) : prev);
    float ev = rate >= 1.0 ? target : mix(prev, target, rate);
    return vec4(clamp(ev, lo, hi), 0.0, 0.0, 1.0);
}

// Doğrusal renkten ekran rengine: ton eşleme (ACES ya da kırpmasız) ve 2.2 üssü.
vec3 toDisplay(vec3 x) {
    if (sp.params[0].w > 0.5) x = acesFilm(x);
    return pow(max(x, vec3(0.0)), vec3(1.0 / 2.2));
}

// Ton eşleme. Yüzey (örtü a) ön-çarpılmış rengin örtüye bölünüp eşlenmesiyle;
// örtülmeyen kısımdaki bloom halesi arka planın üstüne eklenen ışıktır (alfa 0,
// saydam arka planda 2D'nin üstüne). Opak hedefte a = 1: yalnız ilki.
vec4 resolve() {
    vec4 c = textureLod(uSource, vUV, 0.0);
    // Keskinlik yalnız çıkışta. Gerçek HDR komşuluk aralığını aşma,
    // saydam kenarları ve çok parlak tekil örnekleri güçlendirme.
    if (sp.params[1].x > 0.0 && c.a >= 0.999) {
        vec4 n = textureLodOffset(uSource, vUV, 0.0, ivec2(0, 1));
        vec4 s = textureLodOffset(uSource, vUV, 0.0, ivec2(0, -1));
        vec4 e = textureLodOffset(uSource, vUV, 0.0, ivec2(1, 0));
        vec4 w = textureLodOffset(uSource, vUV, 0.0, ivec2(-1, 0));
        vec4 lo = min(c, min(min(n, s), min(e, w)));
        vec4 hi = max(c, max(max(n, s), max(e, w)));
        float contrast = luminance(hi.rgb - lo.rgb) / max(luminance(hi.rgb), 1e-4);
        float gain = sp.params[1].x * (1.5 - contrast) * step(0.999, lo.a);
        vec3 detail = c.rgb - 0.25 * (n.rgb + s.rgb + e.rgb + w.rgb);
        c.rgb = clamp(c.rgb + detail * gain, lo.rgb, hi.rgb);
    }
    float amount = sp.params[0].x;
    vec3 glow = vec3(0.0);
    if (amount > 0.0) {
        glow = tent(uAux0, vUV, sp.texel.zw).rgb * amount;
        c.rgb = c.rgb * (1.0 - amount) + glow;
    }
    float exposure = sp.params[0].y;
    if (sp.params[0].z > 0.5) exposure *= exp2(textureLod(uAux1, vec2(0.5), 0.0).r);
    float a = clamp(c.a, 0.0, 1.0);
    vec3 color = toDisplay(c.rgb / clamp(c.a, 1e-4, 1.0) * exposure) * a;
    if (a < 1.0 && amount > 0.0) color += toDisplay(glow * exposure) * (1.0 - a);
    return vec4(color, a);
}

// ── Hacimsel güneş ışığı ─────────────────────────────────────────────────────
// Ana geçişin sis çarpanı (mesh3d.frag): kameraya uzaklık d'de sise karışma payı.
float fogAmount(float d) {
    if (sp.params[2].z > 0.5) return 1.0 - exp(-sp.params[2].w * d);
    return clamp((d - sp.params[3].x) * sp.params[3].y, 0.0, 1.0);
}

// Henyey–Greenstein faz fonksiyonu (1/sr): g > 0 ışık ileri saçılır.
float phaseHG(float cosTheta, float g) {
    float d = 1.0 + g * g - 2.0 * g * cosTheta;
    return (1.0 - g * g) / (4.0 * kPI * d * sqrt(max(d, 1e-6)));
}

// Hacimsel ışığın titremesi: 4 × 4 sihirli kare (0..15). Her satır ve sütun
// dört çeyreği birer kez içerir, ortalaması tam yarım adımdır: bulanıklık
// yalnız bir yönde yapılabildiğinde de (sıyırarak bakılan zemin) sapmasız.
const float kVolumetricJitter[16] = float[16](0.0, 5.0, 10.0, 15.0, 6.0, 3.0, 12.0, 9.0,
                                             11.0, 14.0, 1.0, 4.0, 13.0, 8.0, 7.0, 2.0);

// Pikselin ışını: perspektifte kameradan, ortografikte yakın düzlemden yüzeye
// (gökte uzak düzleme doğru); en çok params[1].w metre.
void volumetricRay(vec2 uv, out vec3 start, out vec3 dir, out float rayLength) {
    float depth = depthAt(uv);
    start = sp.projection.z > 0.5 ? viewPosition(uv, 0.0) : vec3(0.0);
    vec3 toEnd = viewPosition(uv, min(depth, 1.0)) - start;
    float endLength = length(toEnd);
    dir = endLength > 1e-6 ? toEnd / endLength : vec3(0.0, 0.0, -1.0);
    rayLength = depth >= 1.0 ? sp.params[1].w : min(endLength, sp.params[1].w);
}

// Işının başından t uzaktaki sis çarpanı (F(t) = fogAt(t) − fogAt(0)).
// Perspektifte başlangıç kamera (yön önemsiz), ortografikte ışın −z boyunca.
float fogAt(vec3 start, float t) { return fogAmount(length(start - vec3(0.0, 0.0, t))); }

// Seyrek sonuç (r, g, b) = (∫ görünürlük dF, ışının sonundaki görünürlük, ışın
// uzunluğu). Komşu texel'in sonucu bu ışının uzunluğuna birinci dereceden
// taşınır: I + v_son · (F(L) − F(L_komşu)) (fogEnd = fogAt(L)). Işın sonu tam
// aydınlık ya da tam gölgedeyse kesindir; sıyırarak bakılan yüzeyde de
// uzaklık farkı sapma yaratmaz.
float carryScatter(vec4 tap, vec3 start, float fogEnd) { return tap.r + tap.g * (fogEnd - fogAt(start, tap.b)); }

vec4 volumetric() {
    vec2 cell = floor(gl_FragCoord.xy);
    vec3 start, dir;
    float rayLength;
    volumetricRay(depthPixelUV(cell), start, dir, rayLength);
    // Gölge kademelerinin sonuna kadar yürünür; ötesinde (ve gölgesiz güneşte)
    // görünürlük 1: ∫ dF analitiktir.
    int count = int(sp.params[3].z + 0.5);
    float lastSplit = count > 0 ? sp.shadowRect[count - 1].z : 0.0;
    float marchLength = 0.0;
    if (count > 0) marchLength = dir.z < -1e-6 ? clamp((lastSplit + start.z) / -dir.z, 0.0, rayLength) : rayLength;
    float previous = fogAmount(length(start));
    float visible = max(fogAmount(length(start + dir * rayLength)) - fogAmount(length(start + dir * marchLength)), 0.0);
    float endVisible = 1.0;
    if (marchLength > 0.0) {
        // Kademelerin atlas koordinatları ışın boyunca doğrusaldır.
        vec3 base[4], delta[4];
        for (int c = 0; c < 4; ++c) {
            base[c] = (sp.shadowMatrix[c] * vec4(start, 1.0)).xyz;
            delta[c] = (sp.shadowMatrix[c] * vec4(dir, 0.0)).xyz;
        }
        int steps = max(int(sp.params[2].y + 0.5), 1);
        float stepLength = marchLength / float(steps);
        ivec2 pixel = ivec2(cell);
        float jitter = (kVolumetricJitter[(pixel.x & 3) + ((pixel.y & 3) << 2)] + 0.5) * (1.0 / 16.0);
        // ∫ görünürlük dF: adım başına sis çarpanının artışı × adımın içindeki
        // (titreşimli) noktanın görünürlüğü. Perspektifte üstel siste artış
        // geçirgenliğin adım başına sabit oranla azalmasıdır (exp'siz).
        bool exponential = sp.projection.z < 0.5 && sp.params[2].z > 0.5;
        float decay = exponential ? exp(-sp.params[2].w * stepLength) : 1.0;
        float transmit = 1.0;
        for (int i = 0; i < steps; ++i) {
            float weight;
            if (exponential) {
                weight = transmit * (1.0 - decay);
                transmit *= decay;
            } else {
                float next = fogAmount(length(start + dir * (float(i + 1) * stepLength)));
                weight = max(next - previous, 0.0);
                previous = next;
            }
            if (weight <= 0.0 && i < steps - 1) continue;
            float t = (float(i) + jitter) * stepLength;
            float viewDepth = -(start.z + dir.z * t);
            int c = 0;
            while (c < count - 1 && viewDepth > sp.shadowRect[c].z) ++c;
            vec3 p = base[c] + delta[c] * t;
            float v = 1.0;
            if (viewDepth < lastSplit && p.z < 1.0) {
                vec2 low = sp.shadowRect[c].xy;
                v = texture(uShadow, vec3(clamp(p.xy, low, low + sp.params[3].w), p.z));
            }
            visible += weight * v;
            endVisible = v;
        }
        if (marchLength < rayLength) endVisible = 1.0;   // gölge uzaklığının ötesi
    }
    return vec4(visible, endVisible, rayLength, 0.0);
}

vec4 volumetricTexel(vec2 cell) { return textureLod(uSource, (cell + 0.5) * sp.texel.xy, 0.0); }

// Uzunluğu bu ışınınkine yakın komşular (gök gökle) taşınarak ortalanır.
float volumetricTolerance(float rayLength) { return 0.1 * rayLength + 0.1; }

vec4 volumetricBlur() {
    vec2 cell = floor(gl_FragCoord.xy);
    float rayLength = volumetricTexel(cell).b;
    vec3 start = sp.projection.z > 0.5 ? viewPosition(depthPixelUV(cell), 0.0) : vec3(0.0);
    float fogEnd = fogAt(start, rayLength);
    float tolerance = volumetricTolerance(rayLength);
    float scatter = 0.0, endVisible = 0.0, weight = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec4 tap = volumetricTexel(cell + vec2(float(x), float(y)));
            float k = (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            float w = k * max(0.0, 1.0 - abs(tap.b - rayLength) / tolerance);
            scatter += carryScatter(tap, start, fogEnd) * w;
            endVisible += tap.g * w;
            weight += w;
        }
    return vec4(scatter / weight, endVisible / weight, rayLength, 0.0);
}

// Seyrek sonucu tam boya: dört komşu texel'in çift doğrusal ağırlığı, uzunluğu
// pikselinkinden uzak olanlar söner (kenarda ön ve arka plan karışmaz); hepsi
// uzaksa uzunluğu en yakın olan. Faz ve güneşin rengi pikselin kendi yönüyle.
vec4 volumetricApply() {
    vec2 cell = floor(gl_FragCoord.xy);
    vec3 start, dir;
    float rayLength;
    volumetricRay((cell + 0.5) * sp.texel.zw, start, dir, rayLength);
    float fogEnd = fogAt(start, rayLength);
    float tolerance = volumetricTolerance(rayLength);
    float scale = max(sp.params[2].x, 1.0);
    vec2 coord = cell / scale;
    vec2 base = floor(coord);
    vec2 f = coord - base;
    float sum = 0.0, weight = 0.0, nearest = 0.0, best = 1e30;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            vec4 tap = textureLod(uSource, (base + vec2(float(i), float(j)) + 0.5) * sp.texel.xy, 0.0);
            float scatter = carryScatter(tap, start, fogEnd);
            float distance = abs(tap.b - rayLength);
            float bilinear = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y);
            float w = bilinear * max(0.0, 1.0 - distance / tolerance);
            sum += scatter * w;
            weight += w;
            if (distance < best) {
                best = distance;
                nearest = scatter;
            }
        }
    float scattered = clamp(weight > 1e-4 ? sum / weight : nearest, 0.0, fogEnd - fogAt(start, 0.0));
    float phase = phaseHG(dot(dir, sp.params[0].xyz), sp.params[0].w);
    return vec4(sp.params[1].rgb * (phase * scattered), 0.0);
}

// ── Zamansal kenar yumuşatma (TAA) ───────────────────────────────────────────
// Parlaklıkla ağırlıklı ortalama (Karis 2014): her örnek 1 / (1 + L)
// ağırlığını alır; c / (1 + L) uzayında süzülüp kırpılır, karışır ve geri
// açılır. HDR'deki tek parlak piksel (güneş diski) kutuyu ve geçmişi uzun
// süre boyamaz. Renk ön-çarpılmıştır (saydam arka plan): ağırlık örtüye de
// uygulanır; boş örnek kenarı karartmaz, örtüsüz (toplamsal) ışık korunur.
// Opak örnekte sıkıştırılmış örtü + L = 1'dir; doğrusal karışımlar ve
// 4 boyutlu kırpma bunu korur, açılan örtü 1 kalır.
vec4 taaCompress(vec4 c) {
    c = max(c, vec4(0.0));   // Catmull-Rom'un eksi lobu: 1 + L ≤ 0 olmasın
    return c / (1.0 + luminance(c.rgb));
}
// Tersi; 1 / 32768 sınırı sonucu half float'ın içinde tutar.
vec4 taaExpand(vec4 c) { return c / max(1.0 - luminance(c.rgb), 1.0 / 32768.0); }
vec3 toYCoCg(vec3 c) {
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}
vec3 fromYCoCg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Geçmiş: 5 çift doğrusal örnekli Catmull-Rom (köşe örnekleri atlanır,
// ağırlıklar yeniden ölçeklenir). Taşıma her karede yeniden örnekler;
// çift doğrusal süzgecin bulanıklığı birikmesin diye keskin süzgeç.
vec4 historySample(vec2 uv) {
    vec2 position = uv / sp.texel.xy;
    vec2 center = floor(position - 0.5) + 0.5;
    vec2 f = position - center;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 p0 = (center - 1.0) * sp.texel.xy;
    vec2 p3 = (center + 2.0) * sp.texel.xy;
    vec2 p12 = (center + w2 / w12) * sp.texel.xy;
    vec4 sum = textureLod(uAux0, vec2(p12.x, p0.y), 0.0) * (w12.x * w0.y) +
               textureLod(uAux0, vec2(p0.x, p12.y), 0.0) * (w0.x * w12.y) +
               textureLod(uAux0, p12, 0.0) * (w12.x * w12.y) +
               textureLod(uAux0, vec2(p3.x, p12.y), 0.0) * (w3.x * w12.y) +
               textureLod(uAux0, vec2(p12.x, p3.y), 0.0) * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / weight, vec4(0.0));
}

vec4 temporal() {
    ivec2 size = textureSize(uSource, 0);
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec2 uv = (vec2(pixel) + 0.5) * sp.texel.xy;
    vec2 jitter = sp.params[0].xy;
    // Çıktı pikselinin titremeli girdi ızgarasındaki en yakın merkezi ve
    // oraya alt piksel uzaklığı. Geçmiş ve hız UV uzayında, derinlik ve
    // anlık renk girdi ızgarasında kalır. Tek sayılı boylarda da aynı kural.
    bool upscale = sp.params[1].w > 0.5;
    float kernel = 2.29;
    if (upscale) {
        vec2 p = uv * vec2(size) + jitter;
        pixel = ivec2(floor(p));
        jitter = fract(p) - 0.5;
        kernel = sp.params[2].x;
    }
    // 3 × 3 komşuluk: YCoCg momentleri, örtü aralığı, titremeye göre süzülmüş
    // yeni örnek (komşu q'nun örneği sahnenin q − titreme noktasıdır) ve
    // kameraya en yakın piksel (hız onun: kenarda öndeki yüzey taşınır).
    vec4 m1 = vec4(0.0), m2 = vec4(0.0);   // (Y, Co, Cg, örtü)
    vec4 filtered = vec4(0.0);
    float filterWeight = 0.0;
    float closest = 2.0;
    ivec2 closestPixel = pixel;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            ivec2 q = clamp(pixel + ivec2(i, j), ivec2(0), size - 1);
            vec4 c = taaCompress(texelFetch(uSource, q, 0));
            vec4 v = vec4(toYCoCg(c.rgb), c.a);
            m1 += v;
            m2 += v * v;
            vec2 d = vec2(float(i), float(j)) - jitter;
            float w = exp(-kernel * dot(d, d));   // Blackman-Harris'in Gauss yaklaşımı
            filtered += c * w;
            filterWeight += w;
            float depth = texelFetch(uDepth, q, 0).r;
            if (depth < closest) {
                closest = depth;
                closestPixel = q;
            }
        }
    filtered /= filterWeight;
    vec2 velocity;
    if (closest >= 1.0) {   // gök: yalnız kameranın dönüşüyle
        vec4 previous = sp.invProjection * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
        velocity = previous.w > 1e-6 ? uv - (previous.xy / previous.w * 0.5 + 0.5) : vec2(2.0);
    } else {
        velocity = texelFetch(uAux1, closestPixel, 0).rg;
    }
    vec2 historyUV = uv - velocity;
    bool valid = sp.params[0].w > 0.5 && all(greaterThanEqual(historyUV, vec2(0.0))) &&
                 all(lessThanEqual(historyUV, vec2(1.0)));
    vec4 result = filtered;
    if (valid) {
        vec4 history = taaCompress(historySample(historyUV));
        // Geçmiş, komşuluğun ortalama ± γσ kutusuna (YCoCg ve örtü) merkezine
        // doğru kırpılır (kutunun dışındaysa yüzeyine; γ = params[1].x).
        vec4 mean = m1 / 9.0;
        vec4 sigma = sqrt(max(m2 / 9.0 - mean * mean, vec4(0.0))) * sp.params[1].x;
        vec4 offset = vec4(toYCoCg(history.rgb), history.a) - mean;
        // Taban 1e-7: tümüyle siyah komşulukta geçmiş sıfıra kırpılır (1e-5
        // doğrusal, ekranın 2.2 üssünde 1-2 birimlik iz bırakırdı).
        vec4 units = abs(offset) / max(sigma, vec4(1e-7));
        float t = max(max(units.x, units.y), max(units.z, units.w));
        if (t > 1.0) {
            vec4 clipped = mean + offset / t;
            history = vec4(fromYCoCg(clipped.xyz), clipped.w);
        }
        // Yeni örneğin payı: durağanda params[0].z, hızlı harekette params[1].y'ye
        // kadar (yeniden örneklenen geçmiş bulanıklaşmasın diye).
        float speed = length(upscale ? velocity / sp.texel.xy : velocity * vec2(size));
        float blend = max(sp.params[0].z, sp.params[1].y * clamp(speed * sp.params[1].z, 0.0, 1.0));
        if (upscale) blend = min(blend * clamp(1.5 - 3.0 * dot(jitter, jitter), 0.3, 1.5), 1.0);
        result = mix(history, filtered, blend);
    }
    return taaExpand(max(result, vec4(0.0)));
}

void main() {
    int pass = int(sp.info.x + 0.5);
    if (pass == 0) outColor = occlusion();
    else if (pass == 1) outColor = occlusionBlur();
    else if (pass == 2) outColor = antialias();
    else if (pass == 3) outColor = textureLod(uSource, vUV, 0.0);
    else if (pass == 4) outColor = bloomDown();
    else if (pass == 5) outColor = bloomUp();
    else if (pass == 6) outColor = luminanceReduce();
    else if (pass == 7) outColor = adapt();
    else if (pass == 9) outColor = volumetric();
    else if (pass == 10) outColor = volumetricBlur();
    else if (pass == 11) outColor = volumetricApply();
    else if (pass == 12) outColor = temporal();
    else outColor = resolve();
}

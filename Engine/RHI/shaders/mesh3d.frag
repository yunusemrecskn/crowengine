#version 450
#extension GL_GOOGLE_include_directive : require
// 3D mesh parça aşaması: metalik-pürüzlülük PBR (GGX), yarım küre ortam ışığı
// ya da gökten ortam ışığı ve yansıma (renk geçişi / panorama), yönlü/noktasal/
// spot ışıklar (Frame3D'dekiler her pikselde; kümelenmiş yerel ışıklar
// Lights3D bloğundan, yalnız pikselin karosu ve derinlik kovasındakiler),
// güneşin kademeli gölgesi (yumuşak PCF) ve nokta/spot gölge atlası (PCF),
// ekran uzayı ortam gölgesi (GTAO; yalnız dolaylı ışığa), ekran uzayı
// yansımaları (SSR; ön geçişin derinliğinde ışın yürüyüşü, önceki karenin
// rengi), sis, pozlama ve ton eşleme.
// Renk hesabı doğrusal uzayda yapılır, çıkış sRGB'dir (2D katmanıyla aynı uzay).
#include "three_d_common.glsl"
#include "tone3d.glsl"

layout(set = 1, binding = 0) uniform sampler2D uBaseColor;
layout(set = 1, binding = 1) uniform sampler2D uNormalMap;
layout(set = 1, binding = 2) uniform sampler2D uMetallicRoughness;
layout(set = 1, binding = 3) uniform sampler2D uEmissive;
layout(set = 1, binding = 4) uniform sampler2DShadow uShadowMap;
layout(set = 1, binding = 5) uniform sampler2DShadow uLocalShadowMap;
layout(set = 1, binding = 6) uniform sampler2D uEnvironment;
layout(set = 1, binding = 7) uniform sampler2D uOcclusion;
layout(set = 1, binding = 8) uniform sampler2D uReflectionDepth;   // ön geçişin derinliği (0..1, GL kuralı)
layout(set = 1, binding = 9) uniform sampler2D uReflection;        // önceki karenin rengi (mip zincirli)
layout(set = 1, binding = 10) uniform sampler2D uProbes;

// Kümelenmiş yerel ışıklar (RHI3D.h: Lights3DUniforms; yalnız bu shader okur).
#define MAX_CLUSTERED_LIGHTS_3D 128
#define LIGHT_TILES_X 24
#define LIGHT_TILES_Y 16
#define LIGHT_BINS 64
layout(std140, set = 3, binding = 0) uniform Lights3D {
    vec4 info;                                   // x ışık sayısı, z/w derinlik kovası ölçeği/kayması
    uvec4 bins[LIGHT_BINS / 4];                  // kova başına ilk | son << 16
    uvec4 tiles[LIGHT_TILES_X * LIGHT_TILES_Y];  // karo başına 128 bitlik ışık maskesi
    Light3D items[MAX_CLUSTERED_LIGHTS_3D];      // görüş derinliğine göre sıralı (yalnız ilk x'i yüklü)
} clustered;

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vTangent;
layout(location = 3) in vec2 vUV;
layout(location = 4) in vec4 vColor;
#ifdef INSTANCED
layout(location = 5) flat in int vInstance;
#define OBJECT_INDEX vInstance
#endif

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265;

// Ekran renginden sahne rengine: fiziksel gökün dokusu pozlanmış ve ton
// eşlenmiş ekran renklerini tutar. 2.2 üssü, acesFilm'in tersi, pozlamaya bölme.
vec3 displayToScene(vec3 c) {
    vec3 y = min(srgbToLinear(c), vec3(1.0));
    if (acesToneMap()) y = inverseAces(y);
    return y / frame.ambientSky.w;
}

float distributionGGX(float NoH, float a) {
    float a2 = a * a;
    float f = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * f * f);
}

float visibilitySmithGGX(float NoV, float NoL, float a) {
    float a2 = a * a;
    float ggxL = NoV * sqrt((-NoL * a2 + NoL) * NoL + a2);
    float ggxV = NoL * sqrt((-NoV * a2 + NoV) * NoV + a2);
    return 0.5 / max(ggxV + ggxL, 1e-5);
}

vec3 fresnelSchlick(vec3 f0, float VoH) {
    float f = pow(1.0 - VoH, 5.0);
    return f0 + (vec3(1.0) - f0) * f;
}

// Karis'in analitik çevre BRDF yaklaşımı (yansıma ortam ışığı için).
vec2 envBRDFApprox(float NoV, float roughness) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}

vec3 hemisphere(vec3 dir) {
    return mix(frame.ambientGround.rgb, frame.ambientSky.rgb, clamp(dir.y * 0.5 + 0.5, 0.0, 1.0));
}

float shadowFactor(vec3 worldPos, vec3 N) {
    vec4 sc = frame.shadowMatrix * vec4(worldPos + N * frame.shadowParams.w, 1.0);
    vec3 ndc = sc.xyz / sc.w;
    vec2 uv = ndc.xy * 0.5 + 0.5;
    float depth = ndc.z * 0.5 + 0.5 - frame.shadowParams.y;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || depth >= 1.0) return 1.0;
    float texel = frame.shadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += texture(uShadowMap, vec3(uv + vec2(float(x), float(y)) * texel, depth));
    return sum / 9.0;
}

// Kademeli güneş gölgesinin bir karşılaştırmalı (bilinear) örneği; karonun
// sınırına kıstırılır (komşu kademenin karosu okunmaz).
float cascadeTap(vec2 baseUV, vec2 offset, float depth, vec4 rect) {
    vec2 uv = clamp(baseUV + offset * frame.shadowParams.z, rect.xy, rect.zw);
    return texture(uShadowMap, vec3(uv, depth));
}

// Castaño'nun en iyilenmiş PCF'si (The Witness): bilinear karşılaştırmalı
// örneklerin ağırlıklı toplamı 3 × 3, 5 × 5 ya da 7 × 7 texel'lik yumuşak bir
// çekirdektir; gürültüsüzdür ve alıcı kaydıkça sıçramaz.
float filteredShadow(vec2 uv, float depth, vec4 rect, int taps) {
    float texel = frame.shadowParams.z;
    vec2 tc = uv / texel;
    vec2 base = floor(tc + 0.5);
    float s = tc.x + 0.5 - base.x;
    float t = tc.y + 0.5 - base.y;
    vec2 baseUV = (base - 0.5) * texel;
    float sum = 0.0;
    if (taps <= 3) {
        vec2 uw = vec2(3.0 - 2.0 * s, 1.0 + 2.0 * s);
        vec2 u = vec2((2.0 - s) / uw.x - 1.0, s / uw.y + 1.0);
        vec2 vw = vec2(3.0 - 2.0 * t, 1.0 + 2.0 * t);
        vec2 v = vec2((2.0 - t) / vw.x - 1.0, t / vw.y + 1.0);
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i)
                sum += uw[i] * vw[j] * cascadeTap(baseUV, vec2(u[i], v[j]), depth, rect);
        return sum * (1.0 / 16.0);
    }
    if (taps <= 5) {
        vec3 uw = vec3(4.0 - 3.0 * s, 7.0, 1.0 + 3.0 * s);
        vec3 u = vec3((3.0 - 2.0 * s) / uw.x - 2.0, (3.0 + s) / uw.y, s / uw.z + 2.0);
        vec3 vw = vec3(4.0 - 3.0 * t, 7.0, 1.0 + 3.0 * t);
        vec3 v = vec3((3.0 - 2.0 * t) / vw.x - 2.0, (3.0 + t) / vw.y, t / vw.z + 2.0);
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i)
                sum += uw[i] * vw[j] * cascadeTap(baseUV, vec2(u[i], v[j]), depth, rect);
        return sum * (1.0 / 144.0);
    }
    vec4 uw = vec4(5.0 * s - 6.0, 11.0 * s - 28.0, -(11.0 * s + 17.0), -(5.0 * s + 1.0));
    vec4 u = vec4((4.0 * s - 5.0) / uw.x - 3.0, (4.0 * s - 16.0) / uw.y - 1.0, -(7.0 * s + 5.0) / uw.z + 1.0,
                  -s / uw.w + 3.0);
    vec4 vw = vec4(5.0 * t - 6.0, 11.0 * t - 28.0, -(11.0 * t + 17.0), -(5.0 * t + 1.0));
    vec4 v = vec4((4.0 * t - 5.0) / vw.x - 3.0, (4.0 * t - 16.0) / vw.y - 1.0, -(7.0 * t + 5.0) / vw.z + 1.0,
                  -t / vw.w + 3.0);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            sum += uw[i] * vw[j] * cascadeTap(baseUV, vec2(u[i], v[j]), depth, rect);
    return sum * (1.0 / 2704.0);
}

// Bir kademenin gölgesi: konum yüzey normali yönünde kaydırılır (kademenin
// texel boyuna göre), derinlik sapmayla karşılaştırılır.
float cascadeShadow(int c, vec3 worldPos, vec3 N) {
    vec4 texel = frame.cascadeTexel[c];
    vec4 sc = frame.cascadeMatrix[c] * vec4(worldPos + N * texel.x, 1.0);
    vec3 p = sc.xyz / sc.w;
    float size = frame.cascadeParams.w;
    if (p.z >= 1.0 || any(lessThan(p.xy, texel.zw)) || any(greaterThan(p.xy, texel.zw + size))) return 1.0;
    float margin = frame.shadowParams.z * 0.5;
    vec4 rect = vec4(texel.zw + margin, texel.zw + size - margin);
    return filteredShadow(p.xy, p.z - texel.y, rect, int(frame.cascadeParams.z + 0.5));
}

// Güneşin gölgesi: kameraya uzaklığa göre kademe seçilir; kademe sonuna yakın
// bantta sonrakiyle karışır, son kademenin sonunda gölge söner.
float sunShadow(vec3 worldPos, vec3 N) {
    int count = int(frame.cascadeParams.x + 0.5);
    if (count <= 0) return shadowFactor(worldPos, N);
    float depth = -(frame.view * vec4(worldPos, 1.0)).z;
    if (depth >= frame.cascadeSplits[count - 1]) return 1.0;
    int c = 0;
    while (c < count - 1 && depth > frame.cascadeSplits[c]) ++c;
    float shadow = cascadeShadow(c, worldPos, N);
    float end = frame.cascadeSplits[c];
    float begin = c > 0 ? frame.cascadeSplits[c - 1] : 0.0;
    float band = max((end - begin) * frame.cascadeParams.y, 1e-4);
    float t = (end - depth) / band;
    if (t < 1.0) {
        float next = c + 1 < count ? cascadeShadow(c + 1, worldPos, N) : 1.0;
        shadow = mix(next, shadow, clamp(t, 0.0, 1.0));
    }
    return shadow;
}

// GTAO çoklu sekme (Jimenez 2016): açık renkli yüzeylerde ışık köşeden
// sekerek geri gelir; ortam gölgesi yüzeyin rengine göre hafifler.
vec3 occlusionMultiBounce(float visibility, vec3 albedo) {
    vec3 a = 2.0404 * albedo - 0.3324;
    vec3 b = -4.7951 * albedo + 0.6417;
    vec3 c = 2.7552 * albedo + 0.6903;
    return max(vec3(visibility), ((visibility * a + b) * visibility + c) * visibility);
}

// Yansımanın ortam gölgesi (Lagarde ve de Rousiers 2014; alpha = pürüzlülük²).
float specularOcclusion(float NoV, float visibility, float alpha) {
    return clamp(pow(NoV + visibility, exp2(-16.0 * alpha - 1.0)) - 1.0 + visibility, 0.0, 1.0);
}

// Nokta/spot ışık gölgesi: atlasın karosunda 3×3 PCF. Konum yüzeyin normali ve
// ışık yönünde, uzaklıkla büyüyen karo pikseli kadar kaydırılır (perspektif
// haritada sabit derinlik sapması uzakta yetmez, yakında fazla gelir).
float localShadowFactor(int tile, vec3 worldPos, vec3 N, vec3 L, float dist, float texelPerMeter) {
    float texelWorld = dist * texelPerMeter;
    vec3 p = worldPos + N * (texelWorld * 1.5) + L * (texelWorld + dist * frame.localShadowParams.y);
    vec4 sc = frame.localShadowMatrix[tile] * vec4(p, 1.0);
    if (sc.w <= 1e-6) return 1.0;
    vec3 c = sc.xyz / sc.w;
    if (c.z <= 0.0 || c.z >= 1.0) return 1.0;
    vec4 r = frame.localShadowRect[tile];
    if (any(lessThan(c.xy, r.xy)) || any(greaterThan(c.xy, r.zw))) return 1.0;   // karonun dışı (geniş spot)
    float texel = frame.localShadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += texture(uLocalShadowMap, vec3(clamp(c.xy + vec2(float(x), float(y)) * texel, r.xy, r.zw), c.z));
    return sum / 9.0;
}

// Nokta ışığın küp yüzü (+X -X +Y -Y +Z -Z): ışıktan parçaya yönün baskın ekseni.
int cubeFace(vec3 d) {
    vec3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x > 0.0 ? 0 : 1;
    if (a.y >= a.z) return d.y > 0.0 ? 2 : 3;
    return d.z > 0.0 ? 4 : 5;
}

// Panorama uzayına (gökyüzünün Y çevresindeki dönüşü).
vec3 panoramaDir(vec3 d) {
    return vec3(frame.envRotation.x * d.x - frame.envRotation.y * d.z, d.y,
                frame.envRotation.y * d.x + frame.envRotation.x * d.z);
}

// Eşdikdörtgen panorama: u boylam (-Z ortada), v enlem (dokuda satır 0 = resmin altı).
vec2 panoramaUV(vec3 r) {
    return vec2(atan(r.x, -r.z) * (0.5 / PI) + 0.5, 1.0 - acos(clamp(r.y, -1.0, 1.0)) / PI);
}

vec3 skyGradient(vec3 d) {
    return d.y >= 0.0 ? mix(frame.skyHorizon.rgb, frame.skyTop.rgb, pow(clamp(d.y, 0.0, 1.0), 0.6))
                      : mix(frame.skyHorizon.rgb, frame.skyGround.rgb, pow(clamp(-d.y, 0.0, 1.0), 0.4));
}

// Gök renk geçişinin yarım küre ortalaması (pürüzlü yansıma, dağınık ışık).
vec3 skyHemisphere(vec3 d) {
    return mix(frame.skyGround.rgb, mix(frame.skyHorizon.rgb, frame.skyTop.rgb, 0.5), clamp(d.y * 0.5 + 0.5, 0.0, 1.0));
}

// Panoramanın SH9 ışınımı (kosinüsle evrişilmiş, π'ye bölünmüş: yansıtma × bu).
vec3 shIrradiance(vec3 n) {
    return frame.irradiance[0].rgb * 0.282095
         + frame.irradiance[1].rgb * (0.488603 * n.y)
         + frame.irradiance[2].rgb * (0.488603 * n.z)
         + frame.irradiance[3].rgb * (0.488603 * n.x)
         + frame.irradiance[4].rgb * (1.092548 * n.x * n.y)
         + frame.irradiance[5].rgb * (1.092548 * n.y * n.z)
         + frame.irradiance[6].rgb * (0.315392 * (3.0 * n.z * n.z - 1.0))
         + frame.irradiance[7].rgb * (1.092548 * n.x * n.z)
         + frame.irradiance[8].rgb * (0.546274 * (n.x * n.x - n.y * n.y));
}

vec3 ambientDiffuse(vec3 N) {
    int mode = int(frame.envParams.x + 0.5);
    if (frame.envParams.w < 0.5 || mode == 0) return hemisphere(N);
    if (mode >= 2) return max(shIrradiance(panoramaDir(N)), vec3(0.0)) * frame.envParams.z;
    return skyHemisphere(N) * frame.envParams.z;
}

// LightProbes.cpp ile aynı atlas düzeni. Uzaklık momentleri karşı
// taraftaki probun ince bir duvarın içinden ışık sızdırmasını sınırlar.
vec4 probeColor(ivec2 base, int side) {
    vec4 c = texelFetch(uProbes, base + ivec2(side, 0), 0);
    return vec4(c.rgb * c.rgb * 16.0, c.a);
}

vec3 probeDiffuse(vec3 P, vec3 N, vec3 Ng, vec3 ambient) {
    vec3 pos = (P - frame.probeOrigin.xyz) * frame.probeOrigin.w + 0.12 * Ng;
    vec3 high = frame.probeGrid.xyz - 1.0;
    vec3 edge = min(pos, high - pos);
    float fade = clamp(min(edge.x, min(edge.y, edge.z)) + 0.5, 0.0, 1.0);
    if (fade <= 0.0) return ambient;
    vec3 corner = clamp(floor(pos), vec3(0.0), high - 1.0);
    vec3 f = clamp(pos - corner, vec3(0.0), vec3(1.0));
    vec3 n2 = N * N;
    vec4 sum = vec4(0.0);
    float total = 0.0;
    for (int i = 0; i < 8; ++i) {
        vec3 delta = vec3(i & 1, (i >> 1) & 1, i >> 2);
        vec3 coord = corner + delta;
        vec3 direction = pos - coord;
        vec3 d = abs(direction);
        int axis = d.x >= d.y && d.x >= d.z ? 0 : (d.y >= d.z ? 1 : 2);
        int face = 2 * axis + (direction[axis] < 0.0 ? 1 : 0);
        vec2 uv = vec2(direction[(axis + 1) % 3], direction[(axis + 2) % 3]) / max(d[axis], 1e-6);
        ivec2 bin = ivec2(clamp((uv + 1.0) * 1.5, vec2(0.0), vec2(2.0)));
        int k = int(coord.x + frame.probeGrid.x * (coord.y + frame.probeGrid.y * coord.z));
        ivec2 base = ivec2(k & 63, k >> 6) * 8;
        int cell = 8 + face * 9 + bin.x + bin.y * 3;
        vec2 moments = texelFetch(uProbes, base + ivec2(cell & 7, cell >> 3), 0).rg * 2.0;
        float dist = length(direction);
        float diff = max(dist - moments.x - 0.04, 0.0);
        float variance = moments.y * moments.y + 0.0004;
        float visibility = variance / (variance + diff * diff);
        vec3 tri = mix(1.0 - f, f, delta);
        float wrap = clamp(0.5 - 0.5 * dot(direction, Ng) / max(dist, 1e-5), 0.0, 1.0);
        float weight = tri.x * tri.y * tri.z * (0.02 + wrap * wrap) * visibility * visibility * visibility;
        vec4 cx = probeColor(base, N.x < 0.0 ? 1 : 0);
        vec4 cy = probeColor(base, N.y < 0.0 ? 3 : 2);
        vec4 cz = probeColor(base, N.z < 0.0 ? 5 : 4);
        sum += (cx * n2.x + cy * n2.y + cz * n2.z) * weight;
        total += weight;
    }
    vec4 c = sum / max(total, 0.0001);
    vec3 diffuse = ambient * c.a + c.rgb * frame.probeGrid.w;
    return mix(ambient, diffuse, fade * smoothstep(0.0, 0.005, total));
}

vec3 ambientSpecular(vec3 R, float roughness) {
    int mode = int(frame.envParams.x + 0.5);
    if (mode == 0) return hemisphere(R);
    if (mode >= 2) {   // 2: panorama resmi, 3: fiziksel gök (ekran renkleri)
        vec3 c = textureLod(uEnvironment, panoramaUV(panoramaDir(R)), roughness * frame.envParams.y).rgb;
        if (mode == 3) return displayToScene(c) * frame.envParams.z;
        return srgbToLinear(c * frame.envRotation.z) * frame.envParams.z;
    }
    return mix(skyGradient(R), skyHemisphere(R), roughness) * frame.envParams.z;
}

// Dört yönlü derin su dalgası. Eğimin analitik türevi dünya XZ düzleminde
// sabittir. Ayrı mesh'lerde UV dikişi üretmez. Pikselden küçük dalgaların
// varyansı pürüzlülüğe aktarılır, uzakta parıltı titreşimi azalır.
vec3 waterNormal(vec3 N, vec3 P, vec4 water, float time, inout float roughness) {
    vec4 ratios = vec4(1.0, 1.87, 3.91, 8.93);
    vec4 dx = vec4(1.0, 0.799, 0.448, -0.884);
    vec4 dz = vec4(0.0, 0.601, -0.894, 0.467);
    vec4 axisX = water.y * dx - water.z * dz;
    vec4 axisZ = water.z * dx + water.y * dz;
    vec4 distance = (axisX * P.x + axisZ * P.z) * ratios;
    // Shader saati bir saatte devreder. Açısal hızı tam devirlere yuvarla.
    vec4 rate = round(sqrt(ratios) * (water.w * 572.957795)) * 0.00174532925;
    vec4 phase = distance - time * rate + vec4(0.0, 1.83, 3.92, 0.57);
    vec4 footprint = abs(dFdx(distance)) + abs(dFdy(distance));
    vec4 keep = 1.0 - smoothstep(vec4(0.65), vec4(3.15), footprint);
    vec4 strength = vec4(1.0, 0.63, 0.42, 0.23) * water.x;
    vec4 slope = cos(phase) * strength * keep / max(length(water.yz), 0.0001);
    vec3 gradient = vec3(dot(slope, axisX), 0.0, dot(slope, axisZ));
    float variance = 0.5 * dot(strength * strength, 1.0 - keep * keep);
    float alpha = roughness * roughness;
    roughness = min(1.0, sqrt(sqrt(alpha * alpha + variance)));
    return normalize(N - (gradient - N * dot(N, gradient)));
}

// ── Ekran uzayı yansımaları (SSR) ───────────────────────────────────────────
// Ön geçişin derinliği (0..1, GL kuralı) → görüş uzaklığı (m; bakış ekseni
// boyunca). İzdüşümün z satırı: perspektifte z = −P22 + P32 / d, ortografikte
// z = P32 − P22 · d.
float reflectionDistance(float depth) {
    float z = depth * 2.0 - 1.0;
    vec4 p = frame.reflectionProjection;
    return p.z > 0.5 ? (p.y - z) / p.x : p.y / (z + p.x);
}

// Yüzeyin görüş uzaklığı: derinliği olmayan (gök, boş) piksel sonsuz uzakta.
float reflectionScene(vec2 s) {
    float depth = textureLod(uReflectionDepth, s * frame.reflectionTarget.zw, 0.0).r;
    return depth >= 1.0 ? 1e30 : reflectionDistance(depth);
}

#define MAX_REFLECTION_STEPS 64
#define REFLECTION_REFINE 5

// R yönündeki yansıma ışını ekranda (titremeli izdüşümle, ön geçişin
// ızgarasında) yürür: her adımda ışının ve o pikseldeki yüzeyin görüş
// uzaklığı. Çarpma: ışın bir önceki adımda yüzeyin önündeyken bu adımda
// ardına geçer ve önceki konumu bu yüzeyin kalınlık payı içindedir (ince
// cismin arkasından geçen ve cismin içine arkadan giren ışın sayılmaz).
// Çarpma aralığı ikiye bölünerek inceltilir; nokta önceki karenin ekranına
// taşınıp (kaynağın viewProj'u) renk oradan, pürüzlülüğün koni izinin
// mip düzeyinden okunur. Dönüş: rgb sahne biriminde renk, a güven (0..1:
// pürüzlülük, ekran kenarı, ışın boyu ve kameraya dönük ışınla söner).
vec4 screenReflection(vec3 P, vec3 R, vec3 Ng, float roughness, vec2 fragCoord) {
    vec4 rp = frame.reflectionParams;
    float fade = 1.0 - smoothstep(rp.w * 0.7, rp.w, roughness);
    // Normal haritasıyla yüzeyin altına dönen ışın yüzeyin kendisine çarpar.
    fade *= smoothstep(0.0, 0.02, dot(R, Ng));
    if (fade <= 0.0) return vec4(0.0);
    float rayLength = rp.y;
    vec3 Pe = P + R * rayLength;
    vec4 c0 = frame.viewProj * vec4(P, 1.0);
    vec4 c1 = frame.viewProj * vec4(Pe, 1.0);
    // Yakın düzlemin ardına geçen ışın orada kesilir (kırpma uzayında doğrusal).
    float e0 = c0.z + c0.w, e1 = c1.z + c1.w;
    float kept = 1.0;
    if (e1 < 0.0) {
        kept = 0.999 * e0 / max(e0 - e1, 1e-12);
        c1 = mix(c0, c1, kept);
        Pe = P + R * (rayLength * kept);
    }
    if (c0.w <= 0.0 || c1.w <= 0.0) return vec4(0.0);
    vec2 size = frame.reflectionTarget.xy;
    vec2 s0 = (c0.xy / c0.w * 0.5 + 0.5) * size;
    vec2 s1 = (c1.xy / c1.w * 0.5 + 0.5) * size;
    float z0 = c0.z / c0.w, z1 = c1.z / c1.w;
    // Önceki karenin kırpma konumu / w ekranda doğrusaldır (perspektif doğru).
    vec4 q0 = (frame.previousViewProj * vec4(P, 1.0)) / c0.w;
    vec4 q1 = (frame.previousViewProj * vec4(Pe, 1.0)) / c1.w;
    vec2 delta = s1 - s0;
    // Ekrandan çıktığı yerde biter.
    float uMax = 1.0;
    if (delta.x > 1e-6) uMax = min(uMax, (size.x - s0.x) / delta.x);
    else if (delta.x < -1e-6) uMax = min(uMax, -s0.x / delta.x);
    if (delta.y > 1e-6) uMax = min(uMax, (size.y - s0.y) / delta.y);
    else if (delta.y < -1e-6) uMax = min(uMax, -s0.y / delta.y);
    float pixels = length(delta) * uMax;
    if (pixels < 1.0) return vec4(0.0);
    // Adımlar başta birer piksel, sonra karesel büyür (k. adım ışının
    // (k / (n + 1))² kadarı): temas ve yakın yansıma hassas, uzun ışın aynı
    // adım sayısıyla ekranın sonuna kadar. Adımların başı piksel başına titrer
    // (araya düşen ince cisimler; TAA'da kareyle değişir).
    float steps = min(frame.reflectionSource.y, floor(pixels));
    float stepsEnd = steps + 1.0;
    vec2 nc = fragCoord + frame.reflectionSource.z;
    float noise = fract(52.9829189 * fract(dot(nc, vec2(0.06711056, 0.00583715))));
    float thickness = rp.z;

    float uPrev = 0.0, rayPrev = reflectionDistance(z0 * 0.5 + 0.5), uHit = -1.0;
    bool behindPrev = false;
    // Dört bağımsız derinlik isteği birlikte başlatılır. İlk geçişi seçerken
    // grubun önceki son adımını da kullan. Son kısmi gruptaki fazla örnekler
    // kırpılır ve asla çarpma veya aralık başlangıcı sayılmaz.
    for (int i = 1; i <= MAX_REFLECTION_STEPS; i += 4) {
        if (float(i) > steps) break;
        vec4 indices = vec4(i) + vec4(0.0, 1.0, 2.0, 3.0);
        vec4 k = indices + noise;
        vec4 u = uMax * max(k * k / (stepsEnd * stepsEnd), k / pixels);
        vec4 sceneZ = vec4(reflectionScene(s0 + delta * u.x),
                               reflectionScene(s0 + delta * u.y),
                               reflectionScene(s0 + delta * u.z),
                               reflectionScene(s0 + delta * u.w));
        vec4 z = (mix(vec4(z0), vec4(z1), u) * 0.5 + 0.5) * 2.0 - 1.0;
        vec4 p = frame.reflectionProjection;
        vec4 rayZ = p.z > 0.5 ? (p.y - z) / p.x : p.y / (z + p.x);
        bvec4 behind = greaterThan(rayZ - sceneZ, rayZ * 5e-4);
        bvec4 inRange = lessThanEqual(vec4(rayPrev, rayZ.xyz), sceneZ + thickness);
        bvec4 hit = bvec4(behind.x && !behindPrev && inRange.x && indices.x <= steps && u.x <= uMax,
                          behind.y && !behind.x   && inRange.y && indices.y <= steps && u.y <= uMax,
                          behind.z && !behind.y   && inRange.z && indices.z <= steps && u.z <= uMax,
                          behind.w && !behind.z   && inRange.w && indices.w <= steps && u.w <= uMax);
        if (any(hit)) {
            uHit  = hit.x ? u.x : hit.y ? u.y : hit.z ? u.z : u.w;
            uPrev = hit.x ? uPrev : hit.y ? u.x : hit.z ? u.y : u.z;
            break;
        }
        behindPrev = behind.w;
        rayPrev = rayZ.w;
        uPrev = u.w;
    }
    if (uHit < 0.0) return vec4(0.0);
    // İkiye bölme: başlangıç pikselinin derinliği yüzeyin kendisidir (ışın
    // oradan çıkar); oraya düşen ara nokta önünde sayılır (temas çizgisinde
    // çarpma zemine kaymaz).
    float lo = uPrev, hi = uHit;
    vec2 startPixel = floor(s0);
    for (int k = 0; k < REFLECTION_REFINE; ++k) {
        float mid = 0.5 * (lo + hi);
        vec2 s = s0 + delta * mid;
        float rayZ = reflectionDistance(mix(z0, z1, mid) * 0.5 + 0.5);
        if (any(notEqual(floor(s), startPixel)) && rayZ > reflectionScene(s)) hi = mid;
        else lo = mid;
    }
    uHit = hi;

    vec4 q = mix(q0, q1, uHit);
    if (q.w <= 0.0) return vec4(0.0);
    vec2 previous = q.xy / q.w * 0.5 + 0.5;
    vec2 hitPixel = s0 + delta * uHit;
    vec2 hit = hitPixel * frame.reflectionTarget.zw;
    vec2 edge = min(min(hit, 1.0 - hit), min(previous, 1.0 - previous));
    fade *= clamp(min(edge.x, edge.y) / max(frame.reflectionSource.w, 1e-4), 0.0, 1.0);
    // Işın boyunun sonuna doğru söner (dünya uzunluğunun oranı; 1/w ekranda doğrusal).
    float k = mix(1.0 / c0.w, 1.0 / c1.w, uHit);
    float travelled = (uHit / c1.w) / k * kept;
    fade *= 1.0 - smoothstep(0.75, 1.0, travelled);
    if (fade <= 0.0) return vec4(0.0);
    // Pürüzlülüğün konisi: yarı açının tanjantı ≈ α; izi ekranda ışının boyuyla.
    float cone = 2.0 * roughness * roughness * pixels * (uHit / uMax);
    float lod = clamp(log2(max(cone, 1.0)), 0.0, frame.reflectionProjection.w);
    // Renk, derinliği çarpılan pikselin merkezinden (önceki kareye aynı
    // kaymayla): çarpma noktası iki pikselin sınırındayken komşunun (temas
    // çizgisinde zeminin) rengi karışmaz.
    vec2 center = (floor(hitPixel) + 0.5) * frame.reflectionTarget.zw;
    vec4 c = textureLod(uReflection, previous + (center - hit), lod);
    if (c.a <= 1e-4) return vec4(0.0);
    // Ön-çarpılmış ve kaynağın pozlamasıyla: rengine ve sahne birimine.
    return vec4(c.rgb / c.a * frame.reflectionSource.x, fade * min(c.a, 1.0));
}

// Işığın yüzeye doğrudan katkısı: GGX + Lambert, gölgesiyle.
struct Surface {
    vec3 P;            // dünya konumu
    vec3 N;            // gölgelendirme normali
    vec3 Ng;           // geometrik normal (gölge kaydırması)
    vec3 V;            // kameraya
    vec3 f0;
    vec3 diffuseColor;
    float alpha;
    float NoV;
    bool receive;      // güneşin gölgesi
    bool receiveLocal; // nokta/spot gölge atlası
};

vec3 shadeLight(Light3D l, Surface s) {
    int type = int(l.position.w + 0.5);
    vec3 L;
    float attenuation = 1.0;
    float dist = 0.0;
    if (type == 0) {
        L = -normalize(l.direction.xyz);
    } else {
        vec3 d = l.position.xyz - s.P;
        dist = length(d);
        L = d / max(dist, 1e-4);
        float x = clamp(dist / max(l.direction.w, 1e-4), 0.0, 1.0);
        float window = 1.0 - x * x;
        attenuation = window * window;
        if (type == 2)
            attenuation *= smoothstep(l.spot.y, l.spot.x, dot(-L, normalize(l.direction.xyz)));
    }
    float NoL = dot(s.N, L);
    if (NoL <= 0.0 || attenuation <= 0.0) return vec3(0.0);
    if (s.receive && l.color.w > 0.5 && l.color.w < 1.5) attenuation *= sunShadow(s.P, s.Ng);
    if (s.receiveLocal && l.color.w > 1.5 && type != 0) {
        int tile = int(l.color.w + 0.5) - 2 + (type == 1 ? cubeFace(-L) : 0);
        if (tile < MAX_LOCAL_SHADOW_TILES) attenuation *= localShadowFactor(tile, s.P, s.Ng, L, dist, l.spot.z);
    }
    if (attenuation <= 0.0) return vec3(0.0);
    vec3 H = normalize(L + s.V);
    float NoH = max(dot(s.N, H), 0.0);
    float VoH = max(dot(s.V, H), 0.0);
    vec3 F = fresnelSchlick(s.f0, VoH);
    vec3 specular = F * (distributionGGX(NoH, s.alpha) * visibilitySmithGGX(s.NoV, NoL, s.alpha) * PI);
    vec3 diffuse = (vec3(1.0) - F) * s.diffuseColor;
    return (diffuse + specular) * l.color.rgb * (attenuation * NoL);
}

// Kümelenmiş yerel ışıklar: pikselin karosu (frame.viewProj ile NDC) ve
// derinlik kovası; karonun maskesi kovanın [ilk, son] aralığıyla kesilir, bitler
// artan sırayla dolaşılır. En düşük bitin numarası 2'nin kuvvetinin log2'sidir
// (findLSB GLSL 330'da yok).
vec3 clusteredLights(Surface s) {
    vec3 sum = vec3(0.0);
    if (clustered.info.x < 0.5) return sum;
    vec4 clip = frame.viewProj * vec4(s.P, 1.0);
    vec2 ndc = clip.xy / max(clip.w, 1e-6);
    ivec2 tile = clamp(ivec2(floor((ndc * 0.5 + 0.5) * vec2(LIGHT_TILES_X, LIGHT_TILES_Y))), ivec2(0),
                       ivec2(LIGHT_TILES_X - 1, LIGHT_TILES_Y - 1));
    float depth = -(frame.view * vec4(s.P, 1.0)).z;
    int bin = clamp(int(floor(log2(max(depth, 1e-6)) * clustered.info.z + clustered.info.w)), 0, LIGHT_BINS - 1);
    uint range = clustered.bins[bin >> 2][bin & 3];
    uint first = range & 0xFFFFu;
    uint last = range >> 16;
    if (first > last) return sum;
    uvec4 mask = clustered.tiles[tile.y * LIGHT_TILES_X + tile.x];
    for (uint w = first >> 5; w <= (last >> 5); ++w) {
        uint bits = mask[w];
        if (w == (first >> 5)) bits &= 0xFFFFFFFFu << (first & 31u);
        if (w == (last >> 5)) bits &= 0xFFFFFFFFu >> (31u - (last & 31u));
        while (bits != 0u) {
            uint low = bits & (~bits + 1u);
            bits ^= low;
            sum += shadeLight(clustered.items[int(w) * 32 + int(log2(float(low)) + 0.5)], s);
        }
    }
    return sum;
}

void main() {
    uint flags = uint(obj.material.w + 0.5);
    vec4 base = obj.baseColor;
    if ((flags & F_VERTEX_COLOR) != 0u) base *= vColor;
    if ((flags & F_BASE_TEX) != 0u) {
        vec4 t = texture(uBaseColor, vUV);
        base *= vec4(srgbToLinear(t.rgb), t.a);
    }
    if ((flags & F_CUTOUT) != 0u && base.a < obj.material.z) discard;

    vec3 color;
    vec3 toCamera = frame.cameraPos.xyz - vWorldPos;
    float viewDistance = length(toCamera);
    if ((flags & F_UNLIT) != 0u) {
        color = base.rgb;
    } else {
        // Ortografikte bakış ışınları paraleldir: kameraya yön her yerde bakış
        // ekseninin tersi (görüş matrisinin z satırı).
        vec3 V = frame.reflectionProjection.z > 0.5
                     ? normalize(vec3(frame.view[0][2], frame.view[1][2], frame.view[2][2]))
                     : toCamera / max(viewDistance, 1e-5);
        vec3 N = normalize(vNormal);
        if ((flags & F_DOUBLE_SIDED) != 0u && !gl_FrontFacing) N = -N;
        vec3 Ng = N;   // yüzeyin geometrik normali (gölge kaydırması)
        if ((flags & F_NORMAL_TEX) != 0u && dot(vTangent.xyz, vTangent.xyz) > 1e-8) {
            vec3 T = normalize(vTangent.xyz - N * dot(N, vTangent.xyz));
            vec3 B = cross(N, T) * (vTangent.w < 0.0 ? -1.0 : 1.0);
            vec3 tn = texture(uNormalMap, vUV).xyz * 2.0 - 1.0;
            tn.xy *= obj.emissive.w;
            N = normalize(T * tn.x + B * tn.y + N * tn.z);
        }
        float metallic = clamp(obj.material.x, 0.0, 1.0);
        float roughness = clamp(obj.material.y, 0.04, 1.0);
        if ((flags & F_MR_TEX) != 0u) {
            vec4 mr = texture(uMetallicRoughness, vUV);
            roughness = clamp(roughness * mr.g, 0.04, 1.0);
            metallic = clamp(metallic * mr.b, 0.0, 1.0);
        }
        if (obj.water.x > 0.0) N = waterNormal(N, vWorldPos, obj.water, frame.cameraPos.w, roughness);
        float alpha = roughness * roughness;
        vec3 diffuseColor = base.rgb * (1.0 - metallic);
        vec3 f0 = mix(vec3(obj.water.x > 0.0 ? 0.0204 : 0.04), base.rgb, metallic);
        float NoV = max(dot(N, V), 1e-4);

        Surface s;
        s.P = vWorldPos;
        s.N = N;
        s.Ng = Ng;
        s.V = V;
        s.f0 = f0;
        s.diffuseColor = diffuseColor;
        s.alpha = alpha;
        s.NoV = NoV;
        s.receive = (flags & F_RECEIVE_SHADOW) != 0u && frame.shadowParams.x > 0.5;
        s.receiveLocal = (flags & F_RECEIVE_SHADOW) != 0u && frame.localShadowParams.x > 0.5;
        vec3 lit = vec3(0.0);
        int count = int(frame.fogParams.w + 0.5);
        for (int i = 0; i < MAX_LIGHTS_3D; ++i) {
            if (i >= count) break;
            lit += shadeLight(frame.lights[i], s);
        }
        lit += clusteredLights(s);
        vec2 ab = envBRDFApprox(NoV, roughness);
        vec3 R = reflect(-V, N);
        // Ortam gölgesi yalnız dolaylı (ortam) ışığa uygulanır; saydam ve kesik
        // yüzeyler ön geçişte yoktur: arkalarındaki derinliğin gölgesini almazlar.
        vec3 diffuseAO = vec3(1.0);
        float specularAO = 1.0;
        if (frame.occlusionParams.x > 0.5 && (flags & (F_BLEND | F_CUTOUT)) == 0u) {
            float visibility = texture(uOcclusion, (gl_FragCoord.xy + frame.occlusionParams.w) * frame.occlusionParams.yz).r;
            diffuseAO = occlusionMultiBounce(visibility, base.rgb);
            specularAO = specularOcclusion(NoV, visibility, alpha);
        }
        // Yansıyan ortam: gök / panorama (ortam gölgesiyle); ekran uzayı
        // yansıması çarptığı yerde onun yerine geçer (yakındaki cisimlerin
        // gölgesi zaten onda).
        vec3 reflected = ambientSpecular(R, roughness) * specularAO;
        if (frame.reflectionParams.x > 0.5) {
            vec4 ssr = screenReflection(vWorldPos, R, Ng, roughness, gl_FragCoord.xy);
            reflected = mix(reflected, ssr.rgb, ssr.a);
        }
        vec3 ambient = ambientDiffuse(N);
        if (frame.probeOrigin.w > 0.0) ambient = probeDiffuse(vWorldPos, N, Ng, ambient);
        lit += diffuseColor * ambient * diffuseAO + reflected * (f0 * ab.x + ab.y);
        color = lit;
    }

    vec3 emissive = obj.emissive.rgb;
    if ((flags & F_EMISSIVE_TEX) != 0u) emissive *= srgbToLinear(texture(uEmissive, vUV).rgb);
    color += emissive;

    if (frame.fogColor.w > 0.5) {
        float f = frame.fogParams.z > 0.0
            ? 1.0 - exp(-frame.fogParams.z * viewDistance)
            : clamp((viewDistance - frame.fogParams.x) / max(frame.fogParams.y - frame.fogParams.x, 1e-4), 0.0, 1.0);
        vec3 fogColor = frame.fogColor.rgb;
        if (frame.fogColor.w > 1.5) {
            // Fiziksel gök: sis göğün o yöndeki rengidir (ufkun hemen üstü; en
            // yakın satırlar yerin değil göğün) — uzaktaki cisimler göğe karışır.
            vec3 d = -toCamera / max(viewDistance, 1e-5);
            d.y = max(d.y, 0.025);
            fogColor = displayToScene(textureLod(uEnvironment, panoramaUV(panoramaDir(normalize(d))), 0.0).rgb);
        }
        color = mix(color, fogColor, f);
    }
    if (hdrOutput()) {
        // Ton eşleme Resolve geçişinde. Işıksız renk ekran rengidir.
        if ((flags & F_UNLIT) == 0u) color *= frame.ambientSky.w;
        else color = displayToHdr(color);
    } else {
        if ((flags & F_UNLIT) == 0u) {
            color *= frame.ambientSky.w;
            if (acesToneMap()) color = acesFilm(color);
        }
        color = linearToSrgb(color);
    }
    float a = (flags & F_BLEND) != 0u ? clamp(base.a, 0.0, 1.0) : 1.0;
    outColor = vec4(color * a, a);
}

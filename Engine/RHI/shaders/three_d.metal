// ══════════════════════════════════════════════════════════════════════════════
//  3D shader'ları — Metal. Kaynak hesaplar mesh3d/sky3d/line3d.* (GLSL 450)
//  dosyalarındadır; burası onların birebir karşılığıdır (bağlama düzeni
//  RHI/RHI3D.h ve MetalDevice 3D bölümüyle aynı):
//      buffer(0) Frame3D, buffer(1) Object3D / Sky3D, buffer(2) köşeler,
//      buffer(3) Skin3D (giydirmeli köşe aşaması); parça aşamasında buffer(2)
//      Lights3D (kümelenmiş yerel ışıklar)
//      texture(0..3) materyal dokuları, texture(4) güneş gölge haritası,
//      texture(5) nokta/spot gölge atlası, texture(6) gök panoraması,
//      texture(7) ortam gölgesi (AO)
//      sampler(0) materyal, sampler(1) gölge (karşılaştırmalı), sampler(2) panorama
//  Ekran uzayı geçişleri (screen3d.*): buffer(0) Screen3D, texture(0) kaynak,
//  texture(1) derinlik, texture(2..3) ek girişler, texture(4) güneşin gölge
//  atlası (hacimsel ışık; karşılaştırmalı örnekleyici shader'da).
// ══════════════════════════════════════════════════════════════════════════════
#include <metal_stdlib>
#ifdef CROWENGINE_RAY_TRACING
#include <metal_raytracing>
#endif
using namespace metal;

constant int MAX_LIGHTS_3D = 16;
constant int MAX_LOCAL_SHADOW_TILES = 16;
constant int MAX_SHADOW_CASCADES = 4;
constant int MAX_JOINTS_3D = 128;
constant int MAX_CLUSTERED_LIGHTS_3D = 128;
constant int LIGHT_TILES_X = 24;
constant int LIGHT_TILES_Y = 16;
constant int LIGHT_BINS = 64;

struct Light3D {
    float4 position;
    float4 direction;
    float4 color;
    float4 spot;
};

struct Frame3D {
    float4x4 viewProj;
    float4x4 view;
    float4 cameraPos;
    float4 ambientSky;
    float4 ambientGround;
    float4 fogColor;
    float4 fogParams;
    float4 clipParams;
    float4x4 shadowMatrix;
    float4 shadowParams;
    Light3D lights[MAX_LIGHTS_3D];
    float4x4 localShadowMatrix[MAX_LOCAL_SHADOW_TILES];
    float4 localShadowRect[MAX_LOCAL_SHADOW_TILES];
    float4 localShadowParams;
    float4 skyTop;
    float4 skyHorizon;
    float4 skyGround;
    float4 envParams;
    float4 envRotation;
    float4 irradiance[9];
    float4x4 cascadeMatrix[MAX_SHADOW_CASCADES];
    float4 cascadeSplits;
    float4 cascadeTexel[MAX_SHADOW_CASCADES];
    float4 cascadeParams;
    float4 occlusionParams;
    float4x4 previousViewProj;   // hız geçişi: önceki karenin titremesiz VP'si (ana geçişte yansıma kaynağınınki)
    float4 jitter;               // hız geçişi: xy viewProj'a eklenmiş NDC titremesi
    float4 reflectionParams;     // SSR: x açık, y en uzun ışın (m), z kalınlık (m), w söndüğü pürüzlülük
    float4 reflectionTarget;     // xy hedefin boyu (piksel), zw 1 / boy
    float4 reflectionProjection; // x P[2][2], y P[3][2], z 1 → ortografik, w kaynağın en büyük mip'i
    float4 reflectionSource;     // x 1 / kaynağın pozlaması, y adım sayısı, z titreme kayması, w kenar sönmesi (UV)
    float4 probeOrigin;
    float4 probeGrid;
    float4 rayParams;
};

// Kümelenmiş yerel ışıklar (RHI3D.h: Lights3DUniforms).
struct Lights3D {
    float4 info;                                   // x ışık sayısı, z/w derinlik kovası ölçeği/kayması
    uint4 bins[LIGHT_BINS / 4];                    // kova başına ilk | son << 16
    uint4 tiles[LIGHT_TILES_X * LIGHT_TILES_Y];    // karo başına 128 bitlik ışık maskesi
    Light3D items[MAX_CLUSTERED_LIGHTS_3D];        // görüş derinliğine göre sıralı (yalnız ilk x'i yüklü)
};

struct Skin3D {
    float4 info;
    float4x4 joints[MAX_JOINTS_3D + 1];
};

struct Object3D {
    float4x4 model;
    float4x4 normalMatrix;
    float4 baseColor;
    float4 emissive;
    float4 material;
    float4 uvTransform;
    float4 water;
};

struct Sky3D {
    float4x4 invViewProj;
    float4 top;
    float4 horizon;
    float4 ground;
    float4 sunDir;
    float4 sunColor;
    float4 panorama;
};

constant uint F_UNLIT          = 1u;
constant uint F_BASE_TEX       = 2u;
constant uint F_NORMAL_TEX     = 4u;
constant uint F_MR_TEX         = 8u;
constant uint F_EMISSIVE_TEX   = 16u;
constant uint F_VERTEX_COLOR   = 32u;
constant uint F_RECEIVE_SHADOW = 64u;
constant uint F_CUTOUT         = 128u;
constant uint F_BLEND          = 256u;
constant uint F_DOUBLE_SIDED   = 512u;
constant float PI = 3.14159265;

static float4 toClip(float4 clip, constant Frame3D& frame) {
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5) clip.z = (clip.z + clip.w) * 0.5;
    return clip;
}

static float3x3 upper3x3(float4x4 m) { return float3x3(m[0].xyz, m[1].xyz, m[2].xyz); }

// ── Mesh ─────────────────────────────────────────────────────────────────────
struct MeshIn {
    float3 position [[attribute(0)]];
    float3 normal   [[attribute(1)]];
    float2 uv       [[attribute(2)]];
    float4 tangent  [[attribute(3)]];
    float4 color    [[attribute(4)]];
};

struct SkinnedMeshIn {
    float3 position [[attribute(0)]];
    float3 normal   [[attribute(1)]];
    float2 uv       [[attribute(2)]];
    float4 tangent  [[attribute(3)]];
    float4 color    [[attribute(4)]];
    uchar4 joints   [[attribute(5)]];
    float4 weights  [[attribute(6)]];
};

// Doğrusal harmanlama (mesh3d.vert SKINNED ve ModelPose::skin ile aynı).
static float4x4 skinMatrix(uchar4 joints, float4 weights, constant Skin3D& skin) {
    uint count = uint(skin.info.x + 0.5);
    float4x4 m = float4x4(0.0);
    float total = 0.0;
    for (int k = 0; k < 4; ++k) {
        float w = weights[k];
        uint j = uint(joints[k]);
        if (w > 0.0 && j < count) {
            m = m + skin.joints[j] * w;
            total += w;
        }
    }
    return total > 1e-6 ? m * (1.0 / total) : skin.joints[count];
}

struct MeshOut {
    float4 position [[position]];
    float3 worldPos;
    float3 normal;
    float4 tangent;
    float2 uv;
    float4 color;
    uint instance [[flat]];   // kopyalı çizimde nesne bloğunun sırası (tekli çizimde 0)
};

static MeshOut meshOut(float3 position, float3 normal, float3 tangent, float tangentW, float2 uv, float4 color,
                       constant Frame3D& frame, constant Object3D& obj) {
    MeshOut out;
    float4 world = obj.model * float4(position, 1.0);
    out.worldPos = world.xyz;
    out.normal = upper3x3(obj.normalMatrix) * normal;
    out.tangent = float4(upper3x3(obj.model) * tangent, tangentW);
    out.uv = uv * obj.uvTransform.xy + obj.uvTransform.zw;
    out.color = color;
    out.position = toClip(frame.viewProj * world, frame);
    out.instance = 0;
    return out;
}

vertex MeshOut vs_mesh3d(MeshIn in [[stage_in]],
                         constant Frame3D& frame [[buffer(0)]],
                         constant Object3D& obj [[buffer(1)]]) {
    return meshOut(in.position, in.normal, in.tangent.xyz, in.tangent.w, in.uv, in.color, frame, obj);
}

// Kopyalı çizim (mesh3d.vert INSTANCED): nesne blokları dizide, sırası instance_id.
vertex MeshOut vs_mesh3d_instanced(MeshIn in [[stage_in]],
                                   uint iid [[instance_id]],
                                   constant Frame3D& frame [[buffer(0)]],
                                   constant Object3D* objs [[buffer(1)]]) {
    MeshOut out = meshOut(in.position, in.normal, in.tangent.xyz, in.tangent.w, in.uv, in.color, frame, objs[iid]);
    out.instance = iid;
    return out;
}

vertex MeshOut vs_mesh3d_skinned(SkinnedMeshIn in [[stage_in]],
                                 constant Frame3D& frame [[buffer(0)]],
                                 constant Object3D& obj [[buffer(1)]],
                                 constant Skin3D& skin [[buffer(3)]]) {
    float4x4 m = skinMatrix(in.joints, in.weights, skin);
    float3x3 r = upper3x3(m);
    return meshOut((m * float4(in.position, 1.0)).xyz, r * in.normal, r * in.tangent.xyz, in.tangent.w, in.uv,
                   in.color, frame, obj);
}

// Gölge haritası: yalnız konum (parça aşaması yok).
vertex float4 vs_shadow3d(MeshIn in [[stage_in]],
                          constant Frame3D& frame [[buffer(0)]],
                          constant Object3D& obj [[buffer(1)]]) {
    return toClip(frame.viewProj * (obj.model * float4(in.position, 1.0)), frame);
}

vertex float4 vs_shadow3d_instanced(MeshIn in [[stage_in]],
                                    uint iid [[instance_id]],
                                    constant Frame3D& frame [[buffer(0)]],
                                    constant Object3D* objs [[buffer(1)]]) {
    return toClip(frame.viewProj * (objs[iid].model * float4(in.position, 1.0)), frame);
}

vertex float4 vs_shadow3d_skinned(SkinnedMeshIn in [[stage_in]],
                                  constant Frame3D& frame [[buffer(0)]],
                                  constant Object3D& obj [[buffer(1)]],
                                  constant Skin3D& skin [[buffer(3)]]) {
    float4x4 m = skinMatrix(in.joints, in.weights, skin);
    return toClip(frame.viewProj * (obj.model * (m * float4(in.position, 1.0))), frame);
}

// Hız geçişi (createVelocityTarget; mesh3d.vert VELOCITY, velocity3d.frag):
// bu karenin titremesiz ve önceki karenin kırpma konumu; bu geçişte
// normalMatrix önceki karenin model matrisidir.
struct VelocityOut {
    float4 position [[position]];
    float3 current;    // titremesiz kırpma (x, y, w)
    float3 previous;   // önceki karenin kırpması (x, y, w)
};

static VelocityOut velocityOut(float3 position, constant Frame3D& frame, constant Object3D& obj) {
    VelocityOut out;
    float4 clip = frame.viewProj * (obj.model * float4(position, 1.0));
    out.current = float3(clip.xy - frame.jitter.xy * clip.w, clip.w);
    float4 previous = frame.previousViewProj * (obj.normalMatrix * float4(position, 1.0));
    out.previous = float3(previous.xy, previous.w);
    out.position = toClip(clip, frame);
    return out;
}

vertex VelocityOut vs_velocity3d(MeshIn in [[stage_in]],
                                 constant Frame3D& frame [[buffer(0)]],
                                 constant Object3D& obj [[buffer(1)]]) {
    return velocityOut(in.position, frame, obj);
}

vertex VelocityOut vs_velocity3d_instanced(MeshIn in [[stage_in]],
                                           uint iid [[instance_id]],
                                           constant Frame3D& frame [[buffer(0)]],
                                           constant Object3D* objs [[buffer(1)]]) {
    return velocityOut(in.position, frame, objs[iid]);
}

vertex VelocityOut vs_velocity3d_skinned(SkinnedMeshIn in [[stage_in]],
                                         constant Frame3D& frame [[buffer(0)]],
                                         constant Object3D& obj [[buffer(1)]],
                                         constant Skin3D& skin [[buffer(3)]]) {
    float4x4 m = skinMatrix(in.joints, in.weights, skin);
    return velocityOut((m * float4(in.position, 1.0)).xyz, frame, obj);
}

// UV farkı = (bu karenin titremesiz NDC'si − önceki karenin NDC'si) / 2.
// Önceki karede kameranın arkasındaki nokta: geçmişi olmayan hız (2, 2).
fragment float4 fs_velocity3d(VelocityOut in [[stage_in]]) {
    float2 current = in.current.xy / in.current.z;
    float2 velocity = in.previous.z > 1e-6 ? (current - in.previous.xy / in.previous.z) * 0.5 : float2(2.0);
    return float4(velocity, 0.0, 0.0);
}

static float3 srgbToLinear(float3 c) { return pow(max(c, float3(0.0)), float3(2.2)); }
static float3 linearToSrgb(float3 c) { return pow(max(c, float3(0.0)), float3(1.0 / 2.2)); }

static float3 acesFilm(float3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// tone3d.glsl ile aynı: ambientGround.w ton eşleme kipi (0 doğrusal, 1 ACES;
// +2 → HDR çıkışı, ton eşleme Resolve geçişinde).
static bool hdrOutput(constant Frame3D& frame) { return frame.ambientGround.w > 1.5; }
static bool acesToneMap(constant Frame3D& frame) {
    return frame.ambientGround.w - (hdrOutput(frame) ? 2.0 : 0.0) > 0.5;
}

static float3 inverseAces(float3 y) {
    float3 a = 2.43 * y - 2.51;
    float3 b = 0.59 * y - 0.03;
    return (-b - sqrt(max(b * b - 4.0 * a * (0.14 * y), float3(0.0)))) / (2.0 * a);
}

static float3 displayToHdr(float3 y, constant Frame3D& frame) {
    return acesToneMap(frame) ? inverseAces(min(y, float3(1.0))) : y;
}

// mesh3d.frag displayToScene ile aynı (fiziksel gökün ekran renkleri → sahne).
static float3 displayToScene(float3 c, constant Frame3D& frame) {
    float3 y = min(srgbToLinear(c), float3(1.0));
    if (acesToneMap(frame)) y = inverseAces(y);
    return y / frame.ambientSky.w;
}

static float distributionGGX(float NoH, float a) {
    float a2 = a * a;
    float f = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * f * f);
}

static float visibilitySmithGGX(float NoV, float NoL, float a) {
    float a2 = a * a;
    float ggxL = NoV * sqrt((-NoL * a2 + NoL) * NoL + a2);
    float ggxV = NoL * sqrt((-NoV * a2 + NoV) * NoV + a2);
    return 0.5 / max(ggxV + ggxL, 1e-5);
}

static float3 fresnelSchlick(float3 f0, float VoH) {
    float f = pow(1.0 - VoH, 5.0);
    return f0 + (float3(1.0) - f0) * f;
}

static float2 envBRDFApprox(float NoV, float roughness) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

static float3 hemisphere(float3 dir, constant Frame3D& frame) {
    return mix(frame.ambientGround.rgb, frame.ambientSky.rgb, clamp(dir.y * 0.5 + 0.5, 0.0, 1.0));
}

static float shadowFactor(float3 worldPos, float3 N, constant Frame3D& frame,
                          depth2d<float> shadowMap, sampler shadowSmp) {
    float4 sc = frame.shadowMatrix * float4(worldPos + N * frame.shadowParams.w, 1.0);
    float3 ndc = sc.xyz / sc.w;
    float2 uv = ndc.xy * 0.5 + 0.5;
    float depth = ndc.z * 0.5 + 0.5 - frame.shadowParams.y;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || depth >= 1.0) return 1.0;
    float texel = frame.shadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += shadowMap.sample_compare(shadowSmp, uv + float2(float(x), float(y)) * texel, depth);
    return sum / 9.0;
}

// Kademeli güneş gölgesi (mesh3d.frag ile aynı): Castaño'nun en iyilenmiş PCF'si.
static float cascadeTap(float2 baseUV, float2 offset, float depth, float4 rect, constant Frame3D& frame,
                        depth2d<float> shadowMap, sampler shadowSmp) {
    float2 uv = clamp(baseUV + offset * frame.shadowParams.z, rect.xy, rect.zw);
    return shadowMap.sample_compare(shadowSmp, uv, depth);
}

static float filteredShadow(float2 uv, float depth, float4 rect, int taps, constant Frame3D& frame,
                            depth2d<float> shadowMap, sampler shadowSmp) {
    float texel = frame.shadowParams.z;
    float2 tc = uv / texel;
    float2 base = floor(tc + 0.5);
    float s = tc.x + 0.5 - base.x;
    float t = tc.y + 0.5 - base.y;
    float2 baseUV = (base - 0.5) * texel;
    float sum = 0.0;
    if (taps <= 3) {
        float2 uw = float2(3.0 - 2.0 * s, 1.0 + 2.0 * s);
        float2 u = float2((2.0 - s) / uw.x - 1.0, s / uw.y + 1.0);
        float2 vw = float2(3.0 - 2.0 * t, 1.0 + 2.0 * t);
        float2 v = float2((2.0 - t) / vw.x - 1.0, t / vw.y + 1.0);
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i)
                sum += uw[i] * vw[j] * cascadeTap(baseUV, float2(u[i], v[j]), depth, rect, frame, shadowMap, shadowSmp);
        return sum * (1.0 / 16.0);
    }
    if (taps <= 5) {
        float3 uw = float3(4.0 - 3.0 * s, 7.0, 1.0 + 3.0 * s);
        float3 u = float3((3.0 - 2.0 * s) / uw.x - 2.0, (3.0 + s) / uw.y, s / uw.z + 2.0);
        float3 vw = float3(4.0 - 3.0 * t, 7.0, 1.0 + 3.0 * t);
        float3 v = float3((3.0 - 2.0 * t) / vw.x - 2.0, (3.0 + t) / vw.y, t / vw.z + 2.0);
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i)
                sum += uw[i] * vw[j] * cascadeTap(baseUV, float2(u[i], v[j]), depth, rect, frame, shadowMap, shadowSmp);
        return sum * (1.0 / 144.0);
    }
    float4 uw = float4(5.0 * s - 6.0, 11.0 * s - 28.0, -(11.0 * s + 17.0), -(5.0 * s + 1.0));
    float4 u = float4((4.0 * s - 5.0) / uw.x - 3.0, (4.0 * s - 16.0) / uw.y - 1.0, -(7.0 * s + 5.0) / uw.z + 1.0,
                      -s / uw.w + 3.0);
    float4 vw = float4(5.0 * t - 6.0, 11.0 * t - 28.0, -(11.0 * t + 17.0), -(5.0 * t + 1.0));
    float4 v = float4((4.0 * t - 5.0) / vw.x - 3.0, (4.0 * t - 16.0) / vw.y - 1.0, -(7.0 * t + 5.0) / vw.z + 1.0,
                      -t / vw.w + 3.0);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            sum += uw[i] * vw[j] * cascadeTap(baseUV, float2(u[i], v[j]), depth, rect, frame, shadowMap, shadowSmp);
    return sum * (1.0 / 2704.0);
}

static float cascadeShadow(int c, float3 worldPos, float3 N, constant Frame3D& frame,
                           depth2d<float> shadowMap, sampler shadowSmp) {
    float4 texel = frame.cascadeTexel[c];
    float4 sc = frame.cascadeMatrix[c] * float4(worldPos + N * texel.x, 1.0);
    float3 p = sc.xyz / sc.w;
    float size = frame.cascadeParams.w;
    if (p.z >= 1.0 || any(p.xy < texel.zw) || any(p.xy > texel.zw + size)) return 1.0;
    float margin = frame.shadowParams.z * 0.5;
    float4 rect = float4(texel.zw + margin, texel.zw + size - margin);
    return filteredShadow(p.xy, p.z - texel.y, rect, int(frame.cascadeParams.z + 0.5), frame, shadowMap, shadowSmp);
}

static float sunShadow(float3 worldPos, float3 N, constant Frame3D& frame, depth2d<float> shadowMap,
                       sampler shadowSmp) {
    int count = int(frame.cascadeParams.x + 0.5);
    if (count <= 0) return shadowFactor(worldPos, N, frame, shadowMap, shadowSmp);
    float depth = -(frame.view * float4(worldPos, 1.0)).z;
    if (depth >= frame.cascadeSplits[count - 1]) return 1.0;
    int c = 0;
    while (c < count - 1 && depth > frame.cascadeSplits[c]) ++c;
    float shadow = cascadeShadow(c, worldPos, N, frame, shadowMap, shadowSmp);
    float end = frame.cascadeSplits[c];
    float begin = c > 0 ? frame.cascadeSplits[c - 1] : 0.0;
    float band = max((end - begin) * frame.cascadeParams.y, 1e-4);
    float t = (end - depth) / band;
    if (t < 1.0) {
        float next = c + 1 < count ? cascadeShadow(c + 1, worldPos, N, frame, shadowMap, shadowSmp) : 1.0;
        shadow = mix(next, shadow, clamp(t, 0.0, 1.0));
    }
    return shadow;
}

static float3 occlusionMultiBounce(float visibility, float3 albedo) {
    float3 a = 2.0404 * albedo - 0.3324;
    float3 b = -4.7951 * albedo + 0.6417;
    float3 c = 2.7552 * albedo + 0.6903;
    return max(float3(visibility), ((visibility * a + b) * visibility + c) * visibility);
}

static float specularOcclusion(float NoV, float visibility, float alpha) {
    return clamp(pow(NoV + visibility, exp2(-16.0 * alpha - 1.0)) - 1.0 + visibility, 0.0, 1.0);
}

static float localShadowFactor(int tile, float3 worldPos, float3 N, float3 L, float dist, float texelPerMeter,
                               constant Frame3D& frame, depth2d<float> atlas, sampler shadowSmp) {
    float texelWorld = dist * texelPerMeter;
    float3 p = worldPos + N * (texelWorld * 1.5) + L * (texelWorld + dist * frame.localShadowParams.y);
    float4 sc = frame.localShadowMatrix[tile] * float4(p, 1.0);
    if (sc.w <= 1e-6) return 1.0;
    float3 c = sc.xyz / sc.w;
    if (c.z <= 0.0 || c.z >= 1.0) return 1.0;
    float4 r = frame.localShadowRect[tile];
    if (any(c.xy < r.xy) || any(c.xy > r.zw)) return 1.0;   // karonun dışı (geniş spot)
    float texel = frame.localShadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += atlas.sample_compare(shadowSmp, clamp(c.xy + float2(float(x), float(y)) * texel, r.xy, r.zw), c.z);
    return sum / 9.0;
}

static int cubeFace(float3 d) {
    float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x > 0.0 ? 0 : 1;
    if (a.y >= a.z) return d.y > 0.0 ? 2 : 3;
    return d.z > 0.0 ? 4 : 5;
}

static float3 panoramaDir(float3 d, float4 rotation) {
    return float3(rotation.x * d.x - rotation.y * d.z, d.y, rotation.y * d.x + rotation.x * d.z);
}

static float2 panoramaUV(float3 r) {
    return float2(atan2(r.x, -r.z) * (0.5 / PI) + 0.5, 1.0 - acos(clamp(r.y, -1.0, 1.0)) / PI);
}

static float3 skyGradient(float3 d, constant Frame3D& frame) {
    return d.y >= 0.0 ? mix(frame.skyHorizon.rgb, frame.skyTop.rgb, pow(clamp(d.y, 0.0, 1.0), 0.6))
                      : mix(frame.skyHorizon.rgb, frame.skyGround.rgb, pow(clamp(-d.y, 0.0, 1.0), 0.4));
}

static float3 skyHemisphere(float3 d, constant Frame3D& frame) {
    return mix(frame.skyGround.rgb, mix(frame.skyHorizon.rgb, frame.skyTop.rgb, 0.5), clamp(d.y * 0.5 + 0.5, 0.0, 1.0));
}

static float3 shIrradiance(float3 n, constant Frame3D& frame) {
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

static float3 ambientDiffuse(float3 N, constant Frame3D& frame) {
    int mode = int(frame.envParams.x + 0.5);
    if (frame.envParams.w < 0.5 || mode == 0) return hemisphere(N, frame);
    if (mode >= 2) return max(shIrradiance(panoramaDir(N, frame.envRotation), frame), float3(0.0)) * frame.envParams.z;
    return skyHemisphere(N, frame) * frame.envParams.z;
}

// LightProbes.cpp ile aynı atlas düzeni. Uzaklık momentleri karşı
// taraftaki probun ince bir duvarın içinden ışık sızdırmasını sınırlar.
static float4 probeColor(texture2d<float> probes, int2 base, int side) {
    float4 c = probes.read(uint2(base + int2(side, 0)));
    return float4(c.rgb * c.rgb * 16.0, c.a);
}

static float3 probeDiffuse(float3 P, float3 N, float3 Ng, float3 ambient, constant Frame3D& frame,
                          texture2d<float> probes) {
    float3 pos = (P - frame.probeOrigin.xyz) * frame.probeOrigin.w + 0.12 * Ng;
    float3 high = frame.probeGrid.xyz - 1.0;
    float3 edge = min(pos, high - pos);
    float fade = clamp(min(edge.x, min(edge.y, edge.z)) + 0.5, 0.0, 1.0);
    if (fade <= 0.0) return ambient;
    float3 corner = clamp(floor(pos), float3(0.0), high - 1.0);
    float3 f = clamp(pos - corner, float3(0.0), float3(1.0));
    float3 n2 = N * N;
    float4 sum = float4(0.0);
    float total = 0.0;
    for (int i = 0; i < 8; ++i) {
        float3 delta = float3(int3(i & 1, (i >> 1) & 1, i >> 2));
        float3 coord = corner + delta;
        float3 direction = pos - coord;
        float3 d = abs(direction);
        int axis = d.x >= d.y && d.x >= d.z ? 0 : (d.y >= d.z ? 1 : 2);
        int face = 2 * axis + (direction[axis] < 0.0 ? 1 : 0);
        float2 uv = float2(direction[(axis + 1) % 3], direction[(axis + 2) % 3]) / max(d[axis], 1e-6);
        int2 bin = int2(clamp((uv + 1.0) * 1.5, float2(0.0), float2(2.0)));
        int k = int(coord.x + frame.probeGrid.x * (coord.y + frame.probeGrid.y * coord.z));
        int2 base = int2(k & 63, k >> 6) * 8;
        int cell = 8 + face * 9 + bin.x + bin.y * 3;
        float2 moments = probes.read(uint2(base + int2(cell & 7, cell >> 3))).rg * 2.0;
        float dist = length(direction);
        float diff = max(dist - moments.x - 0.04, 0.0);
        float variance = moments.y * moments.y + 0.0004;
        float visibility = variance / (variance + diff * diff);
        float3 tri = mix(1.0 - f, f, delta);
        float wrap = clamp(0.5 - 0.5 * dot(direction, Ng) / max(dist, 1e-5), 0.0, 1.0);
        float weight = tri.x * tri.y * tri.z * (0.02 + wrap * wrap) * visibility * visibility * visibility;
        float4 cx = probeColor(probes, base, N.x < 0.0 ? 1 : 0);
        float4 cy = probeColor(probes, base, N.y < 0.0 ? 3 : 2);
        float4 cz = probeColor(probes, base, N.z < 0.0 ? 5 : 4);
        sum += (cx * n2.x + cy * n2.y + cz * n2.z) * weight;
        total += weight;
    }
    float4 c = sum / max(total, 0.0001);
    float3 diffuse = ambient * c.a + c.rgb * frame.probeGrid.w;
    return mix(ambient, diffuse, fade * smoothstep(0.0, 0.005, total));
}

static float3 ambientSpecular(float3 R, float roughness, constant Frame3D& frame,
                              texture2d<float> envTex, sampler envSmp) {
    int mode = int(frame.envParams.x + 0.5);
    if (mode == 0) return hemisphere(R, frame);
    if (mode >= 2) {   // 2: panorama resmi, 3: fiziksel gök (ekran renkleri)
        float3 c = envTex.sample(envSmp, panoramaUV(panoramaDir(R, frame.envRotation)),
                                 level(roughness * frame.envParams.y)).rgb;
        if (mode == 3) return displayToScene(c, frame) * frame.envParams.z;
        return srgbToLinear(c * frame.envRotation.z) * frame.envParams.z;
    }
    return mix(skyGradient(R, frame), skyHemisphere(R, frame), roughness) * frame.envParams.z;
}

// Dört yönlü derin su dalgası. Eğimin analitik türevi dünya XZ düzleminde
// sabittir. Ayrı mesh'lerde UV dikişi üretmez. Pikselden küçük dalgaların
// varyansı pürüzlülüğe aktarılır, uzakta parıltı titreşimi azalır.
static float3 waterNormal(float3 N, float3 P, float4 water, float time, thread float& roughness) {
    float4 ratios = float4(1.0, 1.87, 3.91, 8.93);
    float4 dx = float4(1.0, 0.799, 0.448, -0.884);
    float4 dz = float4(0.0, 0.601, -0.894, 0.467);
    float4 axisX = water.y * dx - water.z * dz;
    float4 axisZ = water.z * dx + water.y * dz;
    float4 distance = (axisX * P.x + axisZ * P.z) * ratios;
    // Shader saati bir saatte devreder. Açısal hızı tam devirlere yuvarla.
    float4 rate = round(sqrt(ratios) * (water.w * 572.957795)) * 0.00174532925;
    float4 phase = distance - time * rate + float4(0.0, 1.83, 3.92, 0.57);
    float4 footprint = abs(dfdx(distance)) + abs(dfdy(distance));
    float4 keep = 1.0 - smoothstep(float4(0.65), float4(3.15), footprint);
    float4 strength = float4(1.0, 0.63, 0.42, 0.23) * water.x;
    float4 slope = cos(phase) * strength * keep / max(length(water.yz), 0.0001);
    float3 gradient = float3(dot(slope, axisX), 0.0, dot(slope, axisZ));
    float variance = 0.5 * dot(strength * strength, 1.0 - keep * keep);
    float alpha = roughness * roughness;
    roughness = min(1.0, sqrt(sqrt(alpha * alpha + variance)));
    return normalize(N - (gradient - N * dot(N, gradient)));
}

// ── Ekran uzayı yansımaları (SSR; mesh3d.frag: screenReflection) ────────────
static float reflectionDistance(float depth, constant Frame3D& frame) {
    float z = depth * 2.0 - 1.0;
    float4 p = frame.reflectionProjection;
    return p.z > 0.5 ? (p.y - z) / p.x : p.y / (z + p.x);
}

static float reflectionScene(float2 s, constant Frame3D& frame, depth2d<float> depthTex) {
    constexpr sampler nearest(coord::normalized, filter::nearest, address::clamp_to_edge);
    float depth = depthTex.sample(nearest, s * frame.reflectionTarget.zw, level(0.0));
    return depth >= 1.0 ? 1e30 : reflectionDistance(depth, frame);
}

#define MAX_REFLECTION_STEPS 64
#define REFLECTION_REFINE 5

static float4 screenReflection(float3 P, float3 R, float3 Ng, float roughness, float2 fragCoord,
                               constant Frame3D& frame, depth2d<float> depthTex, texture2d<float> source) {
    constexpr sampler trilinear(coord::normalized, filter::linear, mip_filter::linear, address::clamp_to_edge);
    float4 rp = frame.reflectionParams;
    float fade = 1.0 - smoothstep(rp.w * 0.7, rp.w, roughness);
    fade *= smoothstep(0.0, 0.02, dot(R, Ng));
    if (fade <= 0.0) return float4(0.0);
    float rayLength = rp.y;
    float3 Pe = P + R * rayLength;
    float4 c0 = frame.viewProj * float4(P, 1.0);
    float4 c1 = frame.viewProj * float4(Pe, 1.0);
    float e0 = c0.z + c0.w, e1 = c1.z + c1.w;
    float kept = 1.0;
    if (e1 < 0.0) {
        kept = 0.999 * e0 / max(e0 - e1, 1e-12);
        c1 = mix(c0, c1, kept);
        Pe = P + R * (rayLength * kept);
    }
    if (c0.w <= 0.0 || c1.w <= 0.0) return float4(0.0);
    float2 size = frame.reflectionTarget.xy;
    float2 s0 = (c0.xy / c0.w * 0.5 + 0.5) * size;
    float2 s1 = (c1.xy / c1.w * 0.5 + 0.5) * size;
    float z0 = c0.z / c0.w, z1 = c1.z / c1.w;
    float4 q0 = (frame.previousViewProj * float4(P, 1.0)) / c0.w;
    float4 q1 = (frame.previousViewProj * float4(Pe, 1.0)) / c1.w;
    float2 delta = s1 - s0;
    float uMax = 1.0;
    if (delta.x > 1e-6) uMax = min(uMax, (size.x - s0.x) / delta.x);
    else if (delta.x < -1e-6) uMax = min(uMax, -s0.x / delta.x);
    if (delta.y > 1e-6) uMax = min(uMax, (size.y - s0.y) / delta.y);
    else if (delta.y < -1e-6) uMax = min(uMax, -s0.y / delta.y);
    float pixels = length(delta) * uMax;
    if (pixels < 1.0) return float4(0.0);
    // Adımlar başta birer piksel, sonra karesel büyür (mesh3d.frag).
    float steps = min(frame.reflectionSource.y, floor(pixels));
    float stepsEnd = steps + 1.0;
    float2 nc = fragCoord + frame.reflectionSource.z;
    float noise = fract(52.9829189 * fract(dot(nc, float2(0.06711056, 0.00583715))));
    float thickness = rp.z;

    float uPrev = 0.0, rayPrev = reflectionDistance(z0 * 0.5 + 0.5, frame), uHit = -1.0;
    bool behindPrev = false;
    // Dört bağımsız derinlik isteği birlikte başlatılır. İlk geçişi seçerken
    // grubun önceki son adımını da kullan. Son kısmi gruptaki fazla örnekler
    // kırpılır ve asla çarpma veya aralık başlangıcı sayılmaz.
    for (int i = 1; i <= MAX_REFLECTION_STEPS; i += 4) {
        if (float(i) > steps) break;
        float4 step = float4(i) + float4(0.0, 1.0, 2.0, 3.0);
        float4 k = step + noise;
        float4 u = uMax * max(k * k / (stepsEnd * stepsEnd), k / pixels);
        float4 sceneZ = float4(reflectionScene(s0 + delta * u.x, frame, depthTex),
                               reflectionScene(s0 + delta * u.y, frame, depthTex),
                               reflectionScene(s0 + delta * u.z, frame, depthTex),
                               reflectionScene(s0 + delta * u.w, frame, depthTex));
        float4 z = (mix(float4(z0), float4(z1), u) * 0.5 + 0.5) * 2.0 - 1.0;
        float4 p = frame.reflectionProjection;
        float4 rayZ = p.z > 0.5 ? (p.y - z) / p.x : p.y / (z + p.x);
        bool4 behind = rayZ - sceneZ > rayZ * 5e-4;
        bool4 hit = behind & !bool4(behindPrev, behind.xyz) & (float4(rayPrev, rayZ.xyz) <= sceneZ + thickness)
                           & (step <= steps) & (u <= uMax);
        if (any(hit)) {
            uHit  = hit.x ? u.x : hit.y ? u.y : hit.z ? u.z : u.w;
            uPrev = hit.x ? uPrev : hit.y ? u.x : hit.z ? u.y : u.z;
            break;
        }
        behindPrev = behind.w;
        rayPrev = rayZ.w;
        uPrev = u.w;
    }
    if (uHit < 0.0) return float4(0.0);
    // İkiye bölme: başlangıç pikselinin derinliği yüzeyin kendisi (mesh3d.frag).
    float lo = uPrev, hi = uHit;
    float2 startPixel = floor(s0);
    for (int k = 0; k < REFLECTION_REFINE; ++k) {
        float mid = 0.5 * (lo + hi);
        float2 s = s0 + delta * mid;
        float rayZ = reflectionDistance(mix(z0, z1, mid) * 0.5 + 0.5, frame);
        if (any(floor(s) != startPixel) && rayZ > reflectionScene(s, frame, depthTex)) hi = mid;
        else lo = mid;
    }
    uHit = hi;

    float4 q = mix(q0, q1, uHit);
    if (q.w <= 0.0) return float4(0.0);
    float2 previous = q.xy / q.w * 0.5 + 0.5;
    float2 hitPixel = s0 + delta * uHit;
    float2 hit = hitPixel * frame.reflectionTarget.zw;
    float2 edge = min(min(hit, 1.0 - hit), min(previous, 1.0 - previous));
    fade *= clamp(min(edge.x, edge.y) / max(frame.reflectionSource.w, 1e-4), 0.0, 1.0);
    float k = mix(1.0 / c0.w, 1.0 / c1.w, uHit);
    float travelled = (uHit / c1.w) / k * kept;
    fade *= 1.0 - smoothstep(0.75, 1.0, travelled);
    if (fade <= 0.0) return float4(0.0);
    float cone = 2.0 * roughness * roughness * pixels * (uHit / uMax);
    float lod = clamp(log2(max(cone, 1.0)), 0.0, frame.reflectionProjection.w);
    // Renk, derinliği çarpılan pikselin merkezinden (mesh3d.frag).
    float2 center = (floor(hitPixel) + 0.5) * frame.reflectionTarget.zw;
    float4 c = source.sample(trilinear, previous + (center - hit), level(lod));
    if (c.a <= 1e-4) return float4(0.0);
    return float4(c.rgb / c.a * frame.reflectionSource.x, fade * min(c.a, 1.0));
}

// Işığın yüzeye doğrudan katkısı: GGX + Lambert, gölgesiyle (mesh3d.frag: shadeLight).
struct LightSurface {
    float3 P;
    float3 N;
    float3 Ng;
    float3 V;
    float3 f0;
    float3 diffuseColor;
    float alpha;
    float NoV;
    bool receive;
    bool receiveLocal;
};

static float3 shadeLight(Light3D l, thread const LightSurface& s, constant Frame3D& frame,
                         depth2d<float> shadowMap, depth2d<float> localShadowMap, sampler shadowSmp) {
    int type = int(l.position.w + 0.5);
    float3 L;
    float attenuation = 1.0;
    float dist = 0.0;
    if (type == 0) {
        L = -normalize(l.direction.xyz);
    } else {
        float3 d = l.position.xyz - s.P;
        dist = length(d);
        L = d / max(dist, 1e-4);
        float x = clamp(dist / max(l.direction.w, 1e-4), 0.0, 1.0);
        float window = 1.0 - x * x;
        attenuation = window * window;
        if (type == 2)
            attenuation *= smoothstep(l.spot.y, l.spot.x, dot(-L, normalize(l.direction.xyz)));
    }
    float NoL = dot(s.N, L);
    if (NoL <= 0.0 || attenuation <= 0.0) return float3(0.0);
    if (s.receive && l.color.w > 0.5 && l.color.w < 1.5)
        attenuation *= sunShadow(s.P, s.Ng, frame, shadowMap, shadowSmp);
    if (s.receiveLocal && l.color.w > 1.5 && type != 0) {
        int tile = int(l.color.w + 0.5) - 2 + (type == 1 ? cubeFace(-L) : 0);
        if (tile < MAX_LOCAL_SHADOW_TILES)
            attenuation *= localShadowFactor(tile, s.P, s.Ng, L, dist, l.spot.z, frame, localShadowMap, shadowSmp);
    }
    if (attenuation <= 0.0) return float3(0.0);
    float3 H = normalize(L + s.V);
    float NoH = max(dot(s.N, H), 0.0);
    float VoH = max(dot(s.V, H), 0.0);
    float3 F = fresnelSchlick(s.f0, VoH);
    float3 specular = F * (distributionGGX(NoH, s.alpha) * visibilitySmithGGX(s.NoV, NoL, s.alpha) * PI);
    float3 diffuse = (float3(1.0) - F) * s.diffuseColor;
    return (diffuse + specular) * l.color.rgb * (attenuation * NoL);
}

// Kümelenmiş yerel ışıklar (mesh3d.frag: clusteredLights).
static float3 clusteredLights(thread const LightSurface& s, constant Frame3D& frame, constant Lights3D& clustered,
                              depth2d<float> shadowMap, depth2d<float> localShadowMap, sampler shadowSmp) {
    float3 sum = float3(0.0);
    if (clustered.info.x < 0.5) return sum;
    float4 clip = frame.viewProj * float4(s.P, 1.0);
    float2 ndc = clip.xy / max(clip.w, 1e-6);
    int2 tile = clamp(int2(floor((ndc * 0.5 + 0.5) * float2(LIGHT_TILES_X, LIGHT_TILES_Y))), int2(0),
                      int2(LIGHT_TILES_X - 1, LIGHT_TILES_Y - 1));
    float depth = -(frame.view * float4(s.P, 1.0)).z;
    int bin = clamp(int(floor(log2(max(depth, 1e-6)) * clustered.info.z + clustered.info.w)), 0, LIGHT_BINS - 1);
    uint range = clustered.bins[bin >> 2][bin & 3];
    uint first = range & 0xFFFFu;
    uint last = range >> 16;
    if (first > last) return sum;
    uint4 mask = clustered.tiles[tile.y * LIGHT_TILES_X + tile.x];
    for (uint w = first >> 5; w <= (last >> 5); ++w) {
        uint bits = mask[w];
        if (w == (first >> 5)) bits &= 0xFFFFFFFFu << (first & 31u);
        if (w == (last >> 5)) bits &= 0xFFFFFFFFu >> (31u - (last & 31u));
        while (bits != 0u) {
            uint low = bits & (~bits + 1u);
            bits ^= low;
            sum += shadeLight(clustered.items[int(w) * 32 + int(log2(float(low)) + 0.5)], s, frame, shadowMap,
                              localShadowMap, shadowSmp);
        }
    }
    return sum;
}

#ifdef CROWENGINE_RAY_TRACING
// Işınlar yalnız opak, katı üçgenler içeren sahneye gider. Yansıyan
// yüzeyin rengi o anki ışıklardan ve malzemeden, kamera dışında da hesaplanır.
struct RayTriangle { float4 normal; uint4 colors; };
struct RayObject { float4x4 normal; float4 base; float4 emission; uint4 info; };

static float rayOffset(float3 p) {
    float3 v = abs(p);
    return max(0.0002, max(v.x, max(v.y, v.z)) * 0.000002);
}

static bool blocked(float3 P, float3 N, float3 L, float distance,
                    raytracing::instance_acceleration_structure scene) {
    float bias = rayOffset(P);
    raytracing::ray ray(P + N * bias, L, bias, max(distance - 2.0 * bias, bias));
    raytracing::intersector<raytracing::triangle_data, raytracing::instancing> query;
    query.assume_geometry_type(raytracing::geometry_type::triangle);
    query.accept_any_intersection(true);
    return query.intersect(ray, scene, 2u).type != raytracing::intersection_type::none;
}

// Güneş diskinden kare başına bir örnek. TAA kapalıyken sabit merkez
// kullanılır. Uzak sınırda görünürlük yavaşça gölgesiz değere döner.
static float raySunVisibility(thread const LightSurface& s, Light3D sun, float2 pixel,
                              constant Frame3D& frame, raytracing::instance_acceleration_structure scene) {
    float limit = frame.rayParams.w;
    float z = -(frame.view * float4(s.P, 1.0)).z;
    float3 L = -sun.direction.xyz;
    if (z >= limit || dot(s.N, L) <= 0.0) return 1.0;
    if (frame.rayParams.z > 0.0 && sun.spot.w > 0.0) {
        float seed = fract(52.982 * fract(dot(floor(pixel), float2(0.06711056, 0.00583715))));
        float r = sun.spot.w * sqrt(fract(seed + frame.rayParams.z * 0.754877666));
        float phi = 2.0 * PI * fract(seed * 37.0 + frame.rayParams.z * 0.569840296);
        float3 T = normalize(cross(abs(L.y) < 0.95 ? float3(0,1,0) : float3(1,0,0), L));
        L = normalize(L + r * (T * cos(phi) + cross(L, T) * sin(phi)));
    }
    return blocked(s.P, s.Ng, L, limit, scene) ? smoothstep(limit * 0.9, limit, z) : 1.0;
}

static float3 hitLight(float3 P, float3 N, Light3D light, raytracing::instance_acceleration_structure scene) {
    int type = int(light.position.w + 0.5);
    float3 L = -light.direction.xyz;
    float attenuation = 1.0, limit = 1e6;
    if (type != 0) {
        float3 delta = light.position.xyz - P;
        limit = length(delta);
        if (limit >= light.direction.w || limit < 1e-5) return float3(0);
        L = delta / limit;
        float x = limit / light.direction.w;
        attenuation = (1.0 - x * x) * (1.0 - x * x);
        if (type == 2) attenuation *= smoothstep(light.spot.y, light.spot.x, dot(-L, light.direction.xyz));
    }
    float cosTheta = dot(L, N);
    if (cosTheta <= 0.0 || attenuation <= 0.0) return float3(0);
    if (light.color.w > 0.5 && blocked(P, N, L, limit, scene)) return float3(0);
    return light.color.rgb * (cosTheta * attenuation);
}

static float3 rayVertexColor(uint packed) {
    return float3(packed & 255u, (packed >> 8u) & 255u, (packed >> 16u) & 255u) / 255.0;
}

static float4 worldReflection(thread const LightSurface& s, float3 R, float roughness, float2 pixel,
                              constant Frame3D& frame, constant Lights3D& lights,
                              raytracing::instance_acceleration_structure scene,
                              device const RayObject* objects, device const RayTriangle* triangles) {
    float maxDistance = frame.rayParams.x, cutoff = frame.rayParams.y;
    if (roughness >= cutoff || maxDistance <= 0.0) return float4(0);
    float weight = 1.0 - smoothstep(cutoff * 0.6, cutoff, roughness);
    if (frame.rayParams.z > 0.0 && roughness > 0.08) {
        // Pürüzlü yüzeylerde GGX mikro yüzey normalinden bir yön seç.
        // Aynı pikselin kareler arasındaki örneklerini TAA biriktirir.
        float f = frame.rayParams.z;
        float seed = fract(52.982 * fract(dot(floor(pixel), float2(0.06711056, 0.00583715))));
        float u = fract(seed + f * 0.754877666);
        float phi = 2.0 * PI * fract(seed * 37.0 + f * 0.569840296);
        float slope = s.alpha * sqrt(u / max(1.0 - u, 0.001));
        float3 T = normalize(cross(abs(s.N.y) < 0.95 ? float3(0,1,0) : float3(1,0,0), s.N));
        float3 H = normalize(s.N + slope * (T * cos(phi) + cross(s.N, T) * sin(phi)));
        float3 candidate = reflect(-s.V, H);
        if (dot(candidate, s.Ng) > 0.001) R = candidate;
    }
    float bias = rayOffset(s.P);
    if (dot(R, s.Ng) <= 0.0 || maxDistance <= bias) return float4(0);
    raytracing::ray ray(s.P + bias * s.Ng, R, bias, maxDistance);
    raytracing::intersector<raytracing::triangle_data, raytracing::instancing> query;
    query.assume_geometry_type(raytracing::geometry_type::triangle);
    auto hit = query.intersect(ray, scene, 1u);
    if (hit.type == raytracing::intersection_type::none) return float4(0);
    RayObject m = objects[hit.instance_id];
    if (hit.primitive_id >= m.info.y) return float4(0);
    RayTriangle t = triangles[m.info.x + hit.primitive_id];
    float3 N = normalize((m.normal * t.normal).xyz);
    if (dot(R, N) > 0.0) N = -N;
    float3 P = ray.origin + hit.distance * R;
    float3 base = m.base.xyz;
    uint flags = uint(m.emission.w + 0.5);
    if ((flags & F_VERTEX_COLOR) != 0u) {
        float2 uv = hit.triangle_barycentric_coord;
        base *= rayVertexColor(t.colors.x) * (1.0 - uv.x - uv.y)
              + rayVertexColor(t.colors.y) * uv.x + rayVertexColor(t.colors.z) * uv.y;
    }
    float3 result;
    if ((flags & F_UNLIT) != 0u) {
        result = displayToHdr(base + m.emission.rgb, frame) / frame.ambientSky.w;
    } else {
        float3 light = ambientDiffuse(N, frame);
        for (int i = 0; i < int(frame.fogParams.w + 0.5); ++i)
            light += hitLight(P, N, frame.lights[i], scene);
        for (int i = 0; i < int(lights.info.x + 0.5); ++i)
            light += hitLight(P, N, lights.items[i], scene);
        result = m.emission.rgb + base * (1.0 - saturate(m.base.w)) * light;
    }
    weight *= 1.0 - smoothstep(maxDistance * 0.9, maxDistance, hit.distance);
    return float4(result, weight);
}
#endif

// buffer(1): tekli çizimde tek nesne bloğu (in.instance = 0), kopyalı çizimde dizi.
#ifdef CROWENGINE_RAY_TRACING
fragment float4 fs_mesh3d_rt(MeshOut in [[stage_in]],
                          raytracing::instance_acceleration_structure rayScene [[buffer(3)]],
                          device const RayObject* rayObjects [[buffer(4)]],
                          device const RayTriangle* rayTriangles [[buffer(5)]],
#else
fragment float4 fs_mesh3d(MeshOut in [[stage_in]],
#endif
                          bool frontFacing [[front_facing]],
                          constant Frame3D& frame [[buffer(0)]],
                          constant Object3D* objs [[buffer(1)]],
                          constant Lights3D& clustered [[buffer(2)]],
                          texture2d<float> baseTex [[texture(0)]],
                          texture2d<float> normalTex [[texture(1)]],
                          texture2d<float> mrTex [[texture(2)]],
                          texture2d<float> emissiveTex [[texture(3)]],
                          depth2d<float> shadowMap [[texture(4)]],
                          depth2d<float> localShadowMap [[texture(5)]],
                          texture2d<float> envTex [[texture(6)]],
                          texture2d<float> occlusionTex [[texture(7)]],
                          depth2d<float> reflectionDepth [[texture(8)]],
                          texture2d<float> reflectionTex [[texture(9)]],
                          texture2d<float> probes [[texture(10)]],
                          sampler smp [[sampler(0)]],
                          sampler shadowSmp [[sampler(1)]],
                          sampler envSmp [[sampler(2)]]) {
    constexpr sampler occlusionSmp(coord::normalized, filter::linear, address::clamp_to_edge);
    constant Object3D& obj = objs[in.instance];
    uint flags = uint(obj.material.w + 0.5);
    float4 base = obj.baseColor;
    if ((flags & F_VERTEX_COLOR) != 0u) base *= in.color;
    if ((flags & F_BASE_TEX) != 0u) {
        float4 t = baseTex.sample(smp, in.uv);
        base *= float4(srgbToLinear(t.rgb), t.a);
    }
    if ((flags & F_CUTOUT) != 0u && base.a < obj.material.z) discard_fragment();

    float3 color;
    float3 toCamera = frame.cameraPos.xyz - in.worldPos;
    float viewDistance = length(toCamera);
    if ((flags & F_UNLIT) != 0u) {
        color = base.rgb;
    } else {
        // Ortografikte bakış ışınları paraleldir (mesh3d.frag).
        float3 V = frame.reflectionProjection.z > 0.5
                       ? normalize(float3(frame.view[0][2], frame.view[1][2], frame.view[2][2]))
                       : toCamera / max(viewDistance, 1e-5);
        float3 N = normalize(in.normal);
        if ((flags & F_DOUBLE_SIDED) != 0u && !frontFacing) N = -N;
        float3 Ng = N;   // yüzeyin geometrik normali (gölge kaydırması)
        if ((flags & F_NORMAL_TEX) != 0u && dot(in.tangent.xyz, in.tangent.xyz) > 1e-8) {
            float3 T = normalize(in.tangent.xyz - N * dot(N, in.tangent.xyz));
            float3 B = cross(N, T) * (in.tangent.w < 0.0 ? -1.0 : 1.0);
            float3 tn = normalTex.sample(smp, in.uv).xyz * 2.0 - 1.0;
            tn.xy *= obj.emissive.w;
            N = normalize(T * tn.x + B * tn.y + N * tn.z);
        }
        float metallic = clamp(obj.material.x, 0.0, 1.0);
        float roughness = clamp(obj.material.y, 0.04, 1.0);
        if ((flags & F_MR_TEX) != 0u) {
            float4 mr = mrTex.sample(smp, in.uv);
            roughness = clamp(roughness * mr.g, 0.04, 1.0);
            metallic = clamp(metallic * mr.b, 0.0, 1.0);
        }
        if (obj.water.x > 0.0) N = waterNormal(N, in.worldPos, obj.water, frame.cameraPos.w, roughness);
        float alpha = roughness * roughness;
        float3 diffuseColor = base.rgb * (1.0 - metallic);
        float3 f0 = mix(float3(obj.water.x > 0.0 ? 0.0204 : 0.04), base.rgb, metallic);
        float NoV = max(dot(N, V), 1e-4);

        LightSurface s;
        s.P = in.worldPos;
        s.N = N;
        s.Ng = Ng;
        s.V = V;
        s.f0 = f0;
        s.diffuseColor = diffuseColor;
        s.alpha = alpha;
        s.NoV = NoV;
        s.receive = (flags & F_RECEIVE_SHADOW) != 0u && frame.shadowParams.x > 0.5;
        s.receiveLocal = (flags & F_RECEIVE_SHADOW) != 0u && frame.localShadowParams.x > 0.5;
        float3 lit = float3(0.0);
        int count = int(frame.fogParams.w + 0.5);
        for (int i = 0; i < MAX_LIGHTS_3D; ++i) {
            if (i >= count) break;
#ifdef CROWENGINE_RAY_TRACING
            if (frame.rayParams.w > 0.0 && (flags & F_RECEIVE_SHADOW) != 0u && frame.lights[i].color.w > 0.5) {
                float visibility = raySunVisibility(s, frame.lights[i], in.position.xy, frame, rayScene);
                if (visibility > 0.0) {
                    LightSurface withShadow = s;
                    withShadow.receive = s.receive && frame.lights[i].spot.z > 0.5;
                    lit += visibility * shadeLight(frame.lights[i], withShadow, frame, shadowMap, localShadowMap, shadowSmp);
                }
                continue;
            }
#endif
            lit += shadeLight(frame.lights[i], s, frame, shadowMap, localShadowMap, shadowSmp);
        }
        lit += clusteredLights(s, frame, clustered, shadowMap, localShadowMap, shadowSmp);
        float2 ab = envBRDFApprox(NoV, roughness);
        float3 R = reflect(-V, N);
        float3 diffuseAO = float3(1.0);
        float specularAO = 1.0;
        if (frame.occlusionParams.x > 0.5 && (flags & (F_BLEND | F_CUTOUT)) == 0u) {
            float visibility = occlusionTex.sample(occlusionSmp, (in.position.xy + frame.occlusionParams.w) * frame.occlusionParams.yz).r;
            diffuseAO = occlusionMultiBounce(visibility, base.rgb);
            specularAO = specularOcclusion(NoV, visibility, alpha);
        }
        // Yansıyan ortam (ortam gölgesiyle); ekran uzayı yansıması çarptığı yerde onun yerine.
        float3 reflected = ambientSpecular(R, roughness, frame, envTex, envSmp) * specularAO;
#ifdef CROWENGINE_RAY_TRACING
        if (frame.rayParams.x > 0.0) {
            float4 rt = worldReflection(s, R, roughness, in.position.xy, frame, clustered,
                                        rayScene, rayObjects, rayTriangles);
            reflected = mix(reflected, rt.rgb, rt.a);
        }
#endif
        if (frame.reflectionParams.x > 0.5) {
            float4 ssr = screenReflection(in.worldPos, R, Ng, roughness, in.position.xy, frame, reflectionDepth,
                                          reflectionTex);
            reflected = mix(reflected, ssr.rgb, ssr.a);
        }
        float3 ambient = ambientDiffuse(N, frame);
        if (frame.probeOrigin.w > 0.0) ambient = probeDiffuse(in.worldPos, N, Ng, ambient, frame, probes);
        lit += diffuseColor * ambient * diffuseAO + reflected * (f0 * ab.x + ab.y);
        color = lit;
    }

    float3 emissive = obj.emissive.rgb;
    if ((flags & F_EMISSIVE_TEX) != 0u) emissive *= srgbToLinear(emissiveTex.sample(smp, in.uv).rgb);
    color += emissive;

    if (frame.fogColor.w > 0.5) {
        float f = frame.fogParams.z > 0.0
            ? 1.0 - exp(-frame.fogParams.z * viewDistance)
            : clamp((viewDistance - frame.fogParams.x) / max(frame.fogParams.y - frame.fogParams.x, 1e-4), 0.0, 1.0);
        float3 fogColor = frame.fogColor.rgb;
        if (frame.fogColor.w > 1.5) {   // fiziksel gök: sis göğün o yöndeki rengi
            float3 d = -toCamera / max(viewDistance, 1e-5);
            d.y = max(d.y, 0.025);
            fogColor = displayToScene(envTex.sample(envSmp, panoramaUV(panoramaDir(normalize(d), frame.envRotation)),
                                                    level(0.0)).rgb, frame);
        }
        color = mix(color, fogColor, f);
    }
    if (hdrOutput(frame)) {
        // Ton eşleme Resolve geçişinde. Işıksız renk ekran rengidir.
        if ((flags & F_UNLIT) == 0u) color *= frame.ambientSky.w;
        else color = displayToHdr(color, frame);
    } else {
        if ((flags & F_UNLIT) == 0u) {
            color *= frame.ambientSky.w;
            if (acesToneMap(frame)) color = acesFilm(color);
        }
        color = linearToSrgb(color);
    }
    float a = (flags & F_BLEND) != 0u ? clamp(base.a, 0.0, 1.0) : 1.0;
    return float4(color * a, a);
}

// ── Gökyüzü ──────────────────────────────────────────────────────────────────
struct SkyOut {
    float4 position [[position]];
    float2 ndc;
};

vertex SkyOut vs_sky3d(uint vid [[vertex_id]], constant Frame3D& frame [[buffer(0)]]) {
    float2 p = float2(float((vid << 1) & 2), float(vid & 2)) * 2.0 - 1.0;
    SkyOut out;
    out.ndc = p;
    out.position = float4(p.x, p.y * frame.clipParams.x, 1.0, 1.0);
    return out;
}

fragment float4 fs_sky3d(SkyOut in [[stage_in]], constant Frame3D& frame [[buffer(0)]],
                         constant Sky3D& sky [[buffer(1)]],
                         texture2d<float> envTex [[texture(6)]], sampler envSmp [[sampler(2)]]) {
    float4 nearP = sky.invViewProj * float4(in.ndc, -1.0, 1.0);
    float4 farP = sky.invViewProj * float4(in.ndc, 1.0, 1.0);
    float3 dir = normalize(farP.xyz / farP.w - nearP.xyz / nearP.w);
    bool hdr = hdrOutput(frame);
    // HDR çıkışında güneş diski gerçek ışınımıyla (sky3d.frag ile aynı).
    float3 sunHdr = srgbToLinear(sky.sunColor.rgb) * sky.top.w;
    if (sky.panorama.x > 0.5) {
        float3 r = panoramaDir(dir, float4(sky.panorama.y, sky.panorama.z, 0.0, 0.0));
        float3 p = envTex.sample(envSmp, panoramaUV(r), level(0.0)).rgb * sky.panorama.w;
        float disk = 0.0;
        if (sky.sunColor.w > 0.5) {   // fiziksel gök: disk panoramanın üstünde, ufkun altında görünmez
            float d = dot(dir, sky.sunDir.xyz);
            float edge = 1.0 - sky.sunDir.w;
            disk = smoothstep(sky.sunDir.w - edge * 0.35, sky.sunDir.w, d) * clamp((dir.y + 0.008) * 400.0, 0.0, 1.0);
            if (!hdr) p = mix(p, sky.sunColor.rgb, disk);
        }
        if (hdr) p = mix(displayToHdr(srgbToLinear(p), frame), sunHdr, disk);
        return float4(p, 1.0);
    }
    float t = dir.y;
    float3 c = t >= 0.0 ? mix(sky.horizon.rgb, sky.top.rgb, pow(clamp(t, 0.0, 1.0), 0.6))
                        : mix(sky.horizon.rgb, sky.ground.rgb, pow(clamp(-t, 0.0, 1.0), 0.4));
    float disk = 0.0;
    if (sky.sunColor.w > 0.5) {
        float d = dot(dir, sky.sunDir.xyz);
        float edge = 1.0 - sky.sunDir.w;
        disk = smoothstep(sky.sunDir.w - edge * 0.35, sky.sunDir.w, d);
        float halo = pow(max(d, 0.0), 64.0) * 0.25;
        c = mix(c, sky.sunColor.rgb, clamp(disk + halo, 0.0, 1.0));
    }
    if (hdr) c = mix(displayToHdr(srgbToLinear(c), frame), sunHdr, disk);
    return float4(c, 1.0);
}

// ── Çizgiler ─────────────────────────────────────────────────────────────────
struct LineIn {
    float3 position [[attribute(0)]];
    float4 color    [[attribute(1)]];
};

struct LineOut {
    float4 position [[position]];
    float4 color;
};

vertex LineOut vs_line3d(LineIn in [[stage_in]], constant Frame3D& frame [[buffer(0)]]) {
    LineOut out;
    out.color = in.color;
    out.position = toClip(frame.viewProj * float4(in.position, 1.0), frame);
    return out;
}

fragment float4 fs_line3d(LineOut in [[stage_in]]) {
    return float4(in.color.rgb * in.color.a, in.color.a);
}

// ── Ekran uzayı 3D geçişleri (screen3d.vert/.frag ile aynı) ───────────────────
struct Screen3D {
    float4x4 invProjection;
    float4 projection;
    float4 texel;
    float4 params[4];
    float4 info;
    float4x4 shadowMatrix[4];   // Volumetric: görüş uzayı → gölge atlası (kademe başına)
    float4 shadowRect[4];       // Volumetric: xy karonun kıstırma köşesi, z kademenin sonu
};

struct ScreenOut {
    float4 position [[position]];
    float2 uv;
};

vertex ScreenOut vs_screen3d(uint vid [[vertex_id]], constant Screen3D& sp [[buffer(0)]]) {
    float2 pos = float2(float((vid << 1) & 2), float(vid & 2)) * 2.0 - 1.0;
    ScreenOut out;
    out.uv = pos * 0.5 + 0.5;
    out.position = float4(pos.x, pos.y * sp.info.y, 0.0, 1.0);
    return out;
}

constant float kHalfPI = 1.57079633;
constant float kBayer[16] = { 0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0 };
constant float kFxaaStep[12] = { 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0 };
constexpr sampler kScreenLinear(coord::normalized, filter::linear, address::clamp_to_edge);
constexpr sampler kScreenNearest(coord::normalized, filter::nearest, address::clamp_to_edge);
// Mesh geçişinin gölge örnekleyicisiyle aynı (MetalDevice: LessEqual, doğrusal).
constexpr sampler kScreenShadow(coord::normalized, filter::linear, address::clamp_to_edge,
                                compare_func::less_equal);

static float screenDepth(depth2d<float> depthTex, float2 uv) { return depthTex.sample(kScreenNearest, uv, level(0.0)); }

// Çıktı pikselinin temsil ettiği derinlik pikselinin UV'si (texel.zw = 1 / derinlik boyu).
static float2 screenDepthPixelUV(float2 cell, constant Screen3D& sp) {
    return (cell * max(sp.params[2].x, 1.0) + 0.5) * sp.texel.zw;
}

static float3 screenViewPosition(float2 uv, float depth, constant Screen3D& sp) {
    float4 p = sp.invProjection * float4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}

static float4 screenOcclusion(ScreenOut in, constant Screen3D& sp, depth2d<float> depthTex) {
    float2 cell = floor(in.position.xy);
    float2 uv = screenDepthPixelUV(cell, sp);
    float depth = screenDepth(depthTex, uv);
    if (depth >= 1.0) return float4(1.0);
    float3 P = screenViewPosition(uv, depth, sp);
    float2 t = sp.texel.zw;
    float3 Pl = screenViewPosition(uv - float2(t.x, 0.0), screenDepth(depthTex, uv - float2(t.x, 0.0)), sp);
    float3 Pr = screenViewPosition(uv + float2(t.x, 0.0), screenDepth(depthTex, uv + float2(t.x, 0.0)), sp);
    float3 Pd = screenViewPosition(uv - float2(0.0, t.y), screenDepth(depthTex, uv - float2(0.0, t.y)), sp);
    float3 Pu = screenViewPosition(uv + float2(0.0, t.y), screenDepth(depthTex, uv + float2(0.0, t.y)), sp);
    float3 dx = abs(Pr.z - P.z) < abs(P.z - Pl.z) ? Pr - P : P - Pl;
    float3 dy = abs(Pu.z - P.z) < abs(P.z - Pd.z) ? Pu - P : P - Pd;
    bool ortho = sp.projection.z > 0.5;
    float3 V = ortho ? float3(0.0, 0.0, 1.0) : normalize(-P);
    float3 N = cross(dx, dy);
    float nn = dot(N, N);
    N = nn > 1e-20 ? N * rsqrt(nn) : V;
    if (dot(N, V) < 0.0) N = -N;

    float radius = sp.params[0].x;
    float invDepth = ortho ? 1.0 : 1.0 / max(-P.z, 1e-4);
    float2 radiusUV = 0.5 * sp.projection.xy * (radius * invDepth);
    if (radiusUV.y > sp.params[0].z) radiusUV *= sp.params[0].z / radiusUV.y;
    float radiusPx = radiusUV.y / t.y;
    if (radiusPx < 1.5) return float4(1.0);

    float falloffRange = max(sp.params[0].w * radius, 1e-4);
    float falloffMul = -1.0 / falloffRange;
    float falloffAdd = (radius - falloffRange) / falloffRange + 1.0;

    int2 pixel = int2(cell);
    int index = (pixel.x & 3) + ((pixel.y & 3) << 2);
    float noiseSlice = (kBayer[index] + 0.5) * (1.0 / 16.0);
    float noiseStep = (kBayer[(index * 7 + 5) & 15] + 0.5) * (1.0 / 16.0);
    int slices = max(int(sp.params[1].x + 0.5), 1);
    int steps = max(int(sp.params[1].y + 0.5), 1);

    float visibility = 0.0;
    for (int slice = 0; slice < slices; ++slice) {
        float phi = (float(slice) + noiseSlice) * (PI / float(slices));
        float2 omega = float2(cos(phi), sin(phi));
        float3 direction = float3(omega, 0.0);
        float3 orthoDirection = direction - dot(direction, V) * V;
        float3 axis = normalize(cross(orthoDirection, V));
        float3 projectedN = N - axis * dot(N, axis);
        float projectedLength = length(projectedN);
        float signN = dot(orthoDirection, projectedN) < 0.0 ? -1.0 : 1.0;
        float cosN = clamp(dot(projectedN, V) / max(projectedLength, 1e-5), 0.0, 1.0);
        float n = signN * acos(cosN);
        float lowCos0 = cos(n + kHalfPI);
        float lowCos1 = cos(n - kHalfPI);
        float horizon0 = lowCos0, horizon1 = lowCos1;
        for (int j = 0; j < steps; ++j) {
            float s = (float(j) + noiseStep) / float(steps);
            s *= s;
            float2 offset = floor(omega * mix(1.0, radiusPx, s) + 0.5) * t;
            float2 uv0 = uv + offset, uv1 = uv - offset;
            float3 delta0 = screenViewPosition(uv0, screenDepth(depthTex, uv0), sp) - P;
            float3 delta1 = screenViewPosition(uv1, screenDepth(depthTex, uv1), sp) - P;
            float dist0 = length(delta0), dist1 = length(delta1);
            float cos0 = dot(delta0, V) / max(dist0, 1e-5);
            float cos1 = dot(delta1, V) / max(dist1, 1e-5);
            float w0 = clamp(dist0 * falloffMul + falloffAdd, 0.0, 1.0);
            float w1 = clamp(dist1 * falloffMul + falloffAdd, 0.0, 1.0);
            horizon0 = max(horizon0, mix(lowCos0, cos0, w0));
            horizon1 = max(horizon1, mix(lowCos1, cos1, w1));
        }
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
    return float4(pow(visibility, sp.params[0].y), 0.0, 0.0, 1.0);
}

static float4 screenOcclusionBlur(ScreenOut in, constant Screen3D& sp, texture2d<float> source,
                                  depth2d<float> depthTex) {
    float2 cell = floor(in.position.xy);
    float2 uv = screenDepthPixelUV(cell, sp);
    float depth = screenDepth(depthTex, uv);
    if (depth >= 1.0) return float4(1.0);
    float2 t = sp.texel.zw;
    float scale = max(sp.params[2].x, 1.0);
    float z = screenViewPosition(uv, depth, sp).z;
    float zl = screenViewPosition(uv - float2(t.x, 0.0), screenDepth(depthTex, uv - float2(t.x, 0.0)), sp).z;
    float zr = screenViewPosition(uv + float2(t.x, 0.0), screenDepth(depthTex, uv + float2(t.x, 0.0)), sp).z;
    float zd = screenViewPosition(uv - float2(0.0, t.y), screenDepth(depthTex, uv - float2(0.0, t.y)), sp).z;
    float zu = screenViewPosition(uv + float2(0.0, t.y), screenDepth(depthTex, uv + float2(0.0, t.y)), sp).z;
    float gx = abs(zr - z) < abs(z - zl) ? zr - z : z - zl;
    float gy = abs(zu - z) < abs(z - zd) ? zu - z : z - zd;
    float tolerance = 0.02 * abs(z) + 0.02;
    float sum = 0.0, weight = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            float2 o = float2(float(x), float(y));
            float2 tap = screenDepthPixelUV(cell + o, sp);
            float k = (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            float zi = screenViewPosition(tap, screenDepth(depthTex, tap), sp).z;
            float expected = z + (gx * o.x + gy * o.y) * scale;
            float w = k * max(0.0, 1.0 - abs(zi - expected) / tolerance);
            sum += source.sample(kScreenLinear, (cell + o + 0.5) * sp.texel.xy, level(0.0)).r * w;
            weight += w;
        }
    float center = source.sample(kScreenLinear, (cell + 0.5) * sp.texel.xy, level(0.0)).r;
    return float4(weight > 1e-4 ? sum / weight : center, 0.0, 0.0, 1.0);
}

static float screenLuma(float4 c) { return dot(c.rgb, float3(0.299, 0.587, 0.114)); }

static float4 screenAntialias(ScreenOut in, constant Screen3D& sp, texture2d<float> source) {
    float2 rcpFrame = sp.texel.zw;
    float subpixQuality = sp.params[0].x;
    float edgeThreshold = sp.params[0].y;
    float edgeThresholdMin = sp.params[0].z;
    float2 posM = in.uv;
    float4 rgbyM = source.sample(kScreenLinear, posM, level(0.0));
    float lumaM = screenLuma(rgbyM);
    float lumaS = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(0, 1)));
    float lumaE = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(1, 0)));
    float lumaN = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(0, -1)));
    float lumaW = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(-1, 0)));
    float rangeMax = max(max(lumaN, lumaW), max(lumaE, max(lumaS, lumaM)));
    float rangeMin = min(min(lumaN, lumaW), min(lumaE, min(lumaS, lumaM)));
    float range = rangeMax - rangeMin;
    if (range < max(edgeThresholdMin, rangeMax * edgeThreshold)) return rgbyM;

    float lumaNW = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(-1, -1)));
    float lumaSE = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(1, 1)));
    float lumaNE = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(1, -1)));
    float lumaSW = screenLuma(source.sample(kScreenLinear, posM, level(0.0), int2(-1, 1)));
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

    float2 posB = posM;
    float2 offNP = horzSpan ? float2(rcpFrame.x, 0.0) : float2(0.0, rcpFrame.y);
    if (!horzSpan) posB.x += lengthSign * 0.5;
    else posB.y += lengthSign * 0.5;

    if (!pairN) lumaNN = lumaSS;
    float gradientScaled = gradient * 0.25;
    float lumaMM = lumaM - lumaNN * 0.5;
    bool lumaMLTZero = lumaMM < 0.0;
    float2 posN = posB - offNP * kFxaaStep[0];
    float2 posP = posB + offNP * kFxaaStep[0];
    float lumaEndN = screenLuma(source.sample(kScreenLinear, posN, level(0.0))) - lumaNN * 0.5;
    float lumaEndP = screenLuma(source.sample(kScreenLinear, posP, level(0.0))) - lumaNN * 0.5;
    bool doneN = abs(lumaEndN) >= gradientScaled;
    bool doneP = abs(lumaEndP) >= gradientScaled;
    for (int i = 1; i < 12; ++i) {
        if (doneN && doneP) break;
        if (!doneN) {
            posN -= offNP * kFxaaStep[i];
            lumaEndN = screenLuma(source.sample(kScreenLinear, posN, level(0.0))) - lumaNN * 0.5;
            doneN = abs(lumaEndN) >= gradientScaled;
        }
        if (!doneP) {
            posP += offNP * kFxaaStep[i];
            lumaEndP = screenLuma(source.sample(kScreenLinear, posP, level(0.0))) - lumaNN * 0.5;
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
    return source.sample(kScreenLinear, posM, level(0.0));
}

// ── HDR hattı (screen3d.frag ile aynı) ────────────────────────────────────────
static float screenLuminance(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

static float4 screenSample(texture2d<float> tex, float2 uv) { return tex.sample(kScreenLinear, uv, level(0.0)); }

static float4 screenBloomDown(ScreenOut in, constant Screen3D& sp, texture2d<float> source) {
    float2 t = sp.texel.zw;
    float2 uv = in.uv;
    float4 a = screenSample(source, uv + t * float2(-2.0, 2.0));
    float4 b = screenSample(source, uv + t * float2(0.0, 2.0));
    float4 c = screenSample(source, uv + t * float2(2.0, 2.0));
    float4 d = screenSample(source, uv + t * float2(-2.0, 0.0));
    float4 e = screenSample(source, uv);
    float4 f = screenSample(source, uv + t * float2(2.0, 0.0));
    float4 g = screenSample(source, uv + t * float2(-2.0, -2.0));
    float4 h = screenSample(source, uv + t * float2(0.0, -2.0));
    float4 i = screenSample(source, uv + t * float2(2.0, -2.0));
    float4 j = screenSample(source, uv + t * float2(-1.0, 1.0));
    float4 k = screenSample(source, uv + t * float2(1.0, 1.0));
    float4 l = screenSample(source, uv + t * float2(-1.0, -1.0));
    float4 m = screenSample(source, uv + t * float2(1.0, -1.0));
    float4 box0 = (a + b + d + e) * 0.25;
    float4 box1 = (b + c + e + f) * 0.25;
    float4 box2 = (d + e + g + h) * 0.25;
    float4 box3 = (e + f + h + i) * 0.25;
    float4 box4 = (j + k + l + m) * 0.25;
    float4 w = float4(0.125);
    float wc = 0.5;
    if (sp.params[0].x > 0.5) {   // ilk düzey: Karis ortalaması
        w /= float4(1.0) + float4(screenLuminance(box0.rgb), screenLuminance(box1.rgb), screenLuminance(box2.rgb),
                                  screenLuminance(box3.rgb));
        wc /= 1.0 + screenLuminance(box4.rgb);
        float sum = w.x + w.y + w.z + w.w + wc;
        w /= sum;
        wc /= sum;
    }
    return box0 * w.x + box1 * w.y + box2 * w.z + box3 * w.w + box4 * wc;
}

static float4 screenTent(texture2d<float> tex, float2 uv, float2 t) {
    float4 s = screenSample(tex, uv) * 4.0;
    s += (screenSample(tex, uv + float2(t.x, 0.0)) + screenSample(tex, uv - float2(t.x, 0.0)) +
          screenSample(tex, uv + float2(0.0, t.y)) + screenSample(tex, uv - float2(0.0, t.y))) * 2.0;
    s += screenSample(tex, uv + t) + screenSample(tex, uv - t) + screenSample(tex, uv + float2(t.x, -t.y)) +
         screenSample(tex, uv + float2(-t.x, t.y));
    return s * (1.0 / 16.0);
}

static float2 screenLogLuminance(float4 c, float2 range) {
    float w = clamp(c.a, 0.0, 1.0);
    float L = screenLuminance(c.rgb) / clamp(c.a, 1e-4, 1.0);
    return float2(w * clamp(log2(max(L, 1e-9)), range.x, range.y), w);
}

static float4 screenLuminanceReduce(ScreenOut in, constant Screen3D& sp, texture2d<float> source) {
    float2 t = sp.texel.zw;
    float4 s0 = screenSample(source, in.uv + float2(-t.x, -t.y));
    float4 s1 = screenSample(source, in.uv + float2(t.x, -t.y));
    float4 s2 = screenSample(source, in.uv + float2(-t.x, t.y));
    float4 s3 = screenSample(source, in.uv + float2(t.x, t.y));
    if (sp.params[0].x > 0.5) {
        float2 range = sp.params[0].yz;
        float2 r = screenLogLuminance(s0, range) + screenLogLuminance(s1, range) + screenLogLuminance(s2, range) +
                   screenLogLuminance(s3, range);
        return float4(r * 0.25, 0.0, 1.0);
    }
    return float4((s0.rg + s1.rg + s2.rg + s3.rg) * 0.25, 0.0, 1.0);
}

static float4 screenAdapt(constant Screen3D& sp, texture2d<float> source, texture2d<float> previous) {
    float4 m = screenSample(source, float2(0.5));
    float prev = screenSample(previous, float2(0.5)).r;
    float lo = sp.params[0].y, hi = sp.params[0].z, rate = sp.params[0].w;
    float target = m.g > 1e-4 ? clamp(sp.params[0].x - m.r / m.g, lo, hi) : (rate >= 1.0 ? clamp(0.0, lo, hi) : prev);
    float ev = rate >= 1.0 ? target : mix(prev, target, rate);
    return float4(clamp(ev, lo, hi), 0.0, 0.0, 1.0);
}

static float3 screenToDisplay(float3 x, constant Screen3D& sp) {
    if (sp.params[0].w > 0.5) x = acesFilm(x);
    return pow(max(x, float3(0.0)), float3(1.0 / 2.2));
}

static float4 screenResolve(ScreenOut in, constant Screen3D& sp, texture2d<float> source, texture2d<float> bloom,
                            texture2d<float> adapted) {
    float4 c = screenSample(source, in.uv);
    if (sp.params[1].x > 0.0 && c.a >= 0.999) {
        float4 n = source.sample(kScreenLinear, in.uv, level(0.0), int2(0, 1));
        float4 s = source.sample(kScreenLinear, in.uv, level(0.0), int2(0, -1));
        float4 e = source.sample(kScreenLinear, in.uv, level(0.0), int2(1, 0));
        float4 w = source.sample(kScreenLinear, in.uv, level(0.0), int2(-1, 0));
        float4 lo = min(c, min(min(n, s), min(e, w)));
        float4 hi = max(c, max(max(n, s), max(e, w)));
        float contrast = screenLuminance(hi.rgb - lo.rgb) / max(screenLuminance(hi.rgb), 1e-4);
        float gain = sp.params[1].x * (1.5 - contrast) * step(0.999, lo.a);
        float3 detail = c.rgb - 0.25 * (n.rgb + s.rgb + e.rgb + w.rgb);
        c.rgb = clamp(c.rgb + detail * gain, lo.rgb, hi.rgb);
    }
    float amount = sp.params[0].x;
    float3 glow = float3(0.0);
    if (amount > 0.0) {
        glow = screenTent(bloom, in.uv, sp.texel.zw).rgb * amount;
        c.rgb = c.rgb * (1.0 - amount) + glow;
    }
    float exposure = sp.params[0].y;
    if (sp.params[0].z > 0.5) exposure *= exp2(screenSample(adapted, float2(0.5)).r);
    float a = clamp(c.a, 0.0, 1.0);
    float3 color = screenToDisplay(c.rgb / clamp(c.a, 1e-4, 1.0) * exposure, sp) * a;
    if (a < 1.0 && amount > 0.0) color += screenToDisplay(glow * exposure, sp) * (1.0 - a);
    return float4(color, a);
}

// ── Hacimsel güneş ışığı (screen3d.frag ile aynı) ────────────────────────────
static float screenFogAmount(float d, constant Screen3D& sp) {
    if (sp.params[2].z > 0.5) return 1.0 - exp(-sp.params[2].w * d);
    return clamp((d - sp.params[3].x) * sp.params[3].y, 0.0, 1.0);
}

static float screenPhaseHG(float cosTheta, float g) {
    float d = 1.0 + g * g - 2.0 * g * cosTheta;
    return (1.0 - g * g) / (4.0 * M_PI_F * d * sqrt(max(d, 1e-6)));
}

// 4 × 4 sihirli kare: her satır ve sütun dört çeyreği birer kez içerir.
constant float kVolumetricJitter[16] = { 0.0, 5.0, 10.0, 15.0, 6.0, 3.0, 12.0, 9.0,
                                         11.0, 14.0, 1.0, 4.0, 13.0, 8.0, 7.0, 2.0 };

static void screenVolumetricRay(float2 uv, constant Screen3D& sp, depth2d<float> depthTex, thread float3& start,
                                thread float3& dir, thread float& rayLength) {
    float depth = screenDepth(depthTex, uv);
    start = sp.projection.z > 0.5 ? screenViewPosition(uv, 0.0, sp) : float3(0.0);
    float3 toEnd = screenViewPosition(uv, min(depth, 1.0), sp) - start;
    float endLength = length(toEnd);
    dir = endLength > 1e-6 ? toEnd / endLength : float3(0.0, 0.0, -1.0);
    rayLength = depth >= 1.0 ? sp.params[1].w : min(endLength, sp.params[1].w);
}

static float screenFogAt(float3 start, float t, constant Screen3D& sp) {
    return screenFogAmount(length(start - float3(0.0, 0.0, t)), sp);
}

static float screenCarryScatter(float4 tap, float3 start, float fogEnd, constant Screen3D& sp) {
    return tap.r + tap.g * (fogEnd - screenFogAt(start, tap.b, sp));
}

static float4 screenVolumetric(ScreenOut in, constant Screen3D& sp, depth2d<float> depthTex,
                               depth2d<float> shadowMap) {
    float2 cell = floor(in.position.xy);
    float3 start, dir;
    float rayLength;
    screenVolumetricRay(screenDepthPixelUV(cell, sp), sp, depthTex, start, dir, rayLength);
    int count = int(sp.params[3].z + 0.5);
    float lastSplit = count > 0 ? sp.shadowRect[count - 1].z : 0.0;
    float marchLength = 0.0;
    if (count > 0) marchLength = dir.z < -1e-6 ? clamp((lastSplit + start.z) / -dir.z, 0.0, rayLength) : rayLength;
    float previous = screenFogAmount(length(start), sp);
    float visible = max(screenFogAmount(length(start + dir * rayLength), sp) -
                        screenFogAmount(length(start + dir * marchLength), sp), 0.0);
    float endVisible = 1.0;
    if (marchLength > 0.0) {
        float3 base[4], delta[4];
        for (int c = 0; c < 4; ++c) {
            base[c] = (sp.shadowMatrix[c] * float4(start, 1.0)).xyz;
            delta[c] = (sp.shadowMatrix[c] * float4(dir, 0.0)).xyz;
        }
        int steps = max(int(sp.params[2].y + 0.5), 1);
        float stepLength = marchLength / float(steps);
        int2 pixel = int2(cell);
        float jitter = (kVolumetricJitter[(pixel.x & 3) + ((pixel.y & 3) << 2)] + 0.5) * (1.0 / 16.0);
        bool exponential = sp.projection.z < 0.5 && sp.params[2].z > 0.5;
        float decay = exponential ? exp(-sp.params[2].w * stepLength) : 1.0;
        float transmit = 1.0;
        for (int i = 0; i < steps; ++i) {
            float weight;
            if (exponential) {
                weight = transmit * (1.0 - decay);
                transmit *= decay;
            } else {
                float next = screenFogAmount(length(start + dir * (float(i + 1) * stepLength)), sp);
                weight = max(next - previous, 0.0);
                previous = next;
            }
            if (weight <= 0.0 && i < steps - 1) continue;
            float t = (float(i) + jitter) * stepLength;
            float viewDepth = -(start.z + dir.z * t);
            int c = 0;
            while (c < count - 1 && viewDepth > sp.shadowRect[c].z) ++c;
            float3 p = base[c] + delta[c] * t;
            float v = 1.0;
            if (viewDepth < lastSplit && p.z < 1.0) {
                float2 low = sp.shadowRect[c].xy;
                v = shadowMap.sample_compare(kScreenShadow, clamp(p.xy, low, low + sp.params[3].w), p.z);
            }
            visible += weight * v;
            endVisible = v;
        }
        if (marchLength < rayLength) endVisible = 1.0;
    }
    return float4(visible, endVisible, rayLength, 0.0);
}

static float4 screenVolumetricTexel(texture2d<float> source, float2 cell, constant Screen3D& sp) {
    return source.sample(kScreenLinear, (cell + 0.5) * sp.texel.xy, level(0.0));
}

static float screenVolumetricTolerance(float rayLength) { return 0.1 * rayLength + 0.1; }

static float4 screenVolumetricBlur(ScreenOut in, constant Screen3D& sp, texture2d<float> source) {
    float2 cell = floor(in.position.xy);
    float rayLength = screenVolumetricTexel(source, cell, sp).b;
    float3 start = sp.projection.z > 0.5 ? screenViewPosition(screenDepthPixelUV(cell, sp), 0.0, sp) : float3(0.0);
    float fogEnd = screenFogAt(start, rayLength, sp);
    float tolerance = screenVolumetricTolerance(rayLength);
    float scatter = 0.0, endVisible = 0.0, weight = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            float4 tap = screenVolumetricTexel(source, cell + float2(float(x), float(y)), sp);
            float k = (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            float w = k * max(0.0, 1.0 - abs(tap.b - rayLength) / tolerance);
            scatter += screenCarryScatter(tap, start, fogEnd, sp) * w;
            endVisible += tap.g * w;
            weight += w;
        }
    return float4(scatter / weight, endVisible / weight, rayLength, 0.0);
}

static float4 screenVolumetricApply(ScreenOut in, constant Screen3D& sp, texture2d<float> source,
                                    depth2d<float> depthTex) {
    float2 cell = floor(in.position.xy);
    float3 start, dir;
    float rayLength;
    screenVolumetricRay((cell + 0.5) * sp.texel.zw, sp, depthTex, start, dir, rayLength);
    float fogEnd = screenFogAt(start, rayLength, sp);
    float tolerance = screenVolumetricTolerance(rayLength);
    float scale = max(sp.params[2].x, 1.0);
    float2 coord = cell / scale;
    float2 base = floor(coord);
    float2 f = coord - base;
    float sum = 0.0, weight = 0.0, nearest = 0.0, best = 1e30;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            float4 tap = source.sample(kScreenLinear, (base + float2(float(i), float(j)) + 0.5) * sp.texel.xy, level(0.0));
            float scatter = screenCarryScatter(tap, start, fogEnd, sp);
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
    float scattered = clamp(weight > 1e-4 ? sum / weight : nearest, 0.0, fogEnd - screenFogAt(start, 0.0, sp));
    float phase = screenPhaseHG(dot(dir, sp.params[0].xyz), sp.params[0].w);
    return float4(sp.params[1].rgb * (phase * scattered), 0.0);
}

// ── Zamansal kenar yumuşatma (TAA; screen3d.frag temporal) ───────────────────
static float4 taaCompress(float4 c) {
    c = max(c, float4(0.0));
    return c / (1.0 + screenLuminance(c.rgb));
}
static float4 taaExpand(float4 c) { return c / max(1.0 - screenLuminance(c.rgb), 1.0 / 32768.0); }
static float3 toYCoCg(float3 c) {
    return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0.0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25)));
}
static float3 fromYCoCg(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

static float4 screenHistorySample(float2 uv, constant Screen3D& sp, texture2d<float> history) {
    float2 position = uv / sp.texel.xy;
    float2 center = floor(position - 0.5) + 0.5;
    float2 f = position - center;
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2;
    float2 p0 = (center - 1.0) * sp.texel.xy;
    float2 p3 = (center + 2.0) * sp.texel.xy;
    float2 p12 = (center + w2 / w12) * sp.texel.xy;
    float4 sum = screenSample(history, float2(p12.x, p0.y)) * (w12.x * w0.y) +
                 screenSample(history, float2(p0.x, p12.y)) * (w0.x * w12.y) +
                 screenSample(history, p12) * (w12.x * w12.y) +
                 screenSample(history, float2(p3.x, p12.y)) * (w3.x * w12.y) +
                 screenSample(history, float2(p12.x, p3.y)) * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / weight, float4(0.0));
}

static float4 screenTemporal(ScreenOut in, constant Screen3D& sp, texture2d<float> source,
                             depth2d<float> depthTex, texture2d<float> history, texture2d<float> velocityTex) {
    int2 size = int2(source.get_width(), source.get_height());
    int2 pixel = int2(floor(in.position.xy));
    float2 uv = (float2(pixel) + 0.5) * sp.texel.xy;
    float2 jitter = sp.params[0].xy;
    bool upscale = sp.params[1].w > 0.5;
    float kernelWeight = 2.29;
    if (upscale) {
        float2 p = uv * float2(size) + jitter;
        pixel = int2(floor(p));
        jitter = fract(p) - 0.5;
        kernelWeight = sp.params[2].x;
    }
    float4 m1 = float4(0.0), m2 = float4(0.0);
    float4 filtered = float4(0.0);
    float filterWeight = 0.0;
    float closest = 2.0;
    int2 closestPixel = pixel;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            int2 q = clamp(pixel + int2(i, j), int2(0), size - 1);
            float4 c = taaCompress(source.read(uint2(q)));
            float4 v = float4(toYCoCg(c.rgb), c.a);
            m1 += v;
            m2 += v * v;
            float2 d = float2(float(i), float(j)) - jitter;
            float w = exp(-kernelWeight * dot(d, d));
            filtered += c * w;
            filterWeight += w;
            float depth = depthTex.read(uint2(q));
            if (depth < closest) {
                closest = depth;
                closestPixel = q;
            }
        }
    filtered /= filterWeight;
    float2 velocity;
    if (closest >= 1.0) {
        float4 previous = sp.invProjection * float4(uv * 2.0 - 1.0, 1.0, 1.0);
        velocity = previous.w > 1e-6 ? uv - (previous.xy / previous.w * 0.5 + 0.5) : float2(2.0);
    } else {
        velocity = velocityTex.read(uint2(closestPixel)).rg;
    }
    float2 historyUV = uv - velocity;
    bool valid = sp.params[0].w > 0.5 && all(historyUV >= float2(0.0)) && all(historyUV <= float2(1.0));
    float4 result = filtered;
    if (valid) {
        float4 past = taaCompress(screenHistorySample(historyUV, sp, history));
        float4 mean = m1 / 9.0;
        float4 sigma = sqrt(max(m2 / 9.0 - mean * mean, float4(0.0))) * sp.params[1].x;
        float4 offset = float4(toYCoCg(past.rgb), past.a) - mean;
        float4 units = abs(offset) / max(sigma, float4(1e-7));
        float t = max(max(units.x, units.y), max(units.z, units.w));
        if (t > 1.0) {
            float4 clipped = mean + offset / t;
            past = float4(fromYCoCg(clipped.xyz), clipped.w);
        }
        float speed = length(upscale ? velocity / sp.texel.xy : velocity * float2(size));
        float blend = max(sp.params[0].z, sp.params[1].y * clamp(speed * sp.params[1].z, 0.0, 1.0));
        if (upscale) blend = min(blend * clamp(1.5 - 3.0 * dot(jitter, jitter), 0.3, 1.5), 1.0);
        result = mix(past, filtered, blend);
    }
    return taaExpand(max(result, float4(0.0)));
}

fragment float4 fs_screen3d(ScreenOut in [[stage_in]], constant Screen3D& sp [[buffer(0)]],
                            texture2d<float> source [[texture(0)]], depth2d<float> depthTex [[texture(1)]],
                            texture2d<float> aux0 [[texture(2)]], texture2d<float> aux1 [[texture(3)]],
                            depth2d<float> shadowMap [[texture(4)]]) {
    int pass = int(sp.info.x + 0.5);
    if (pass == 0) return screenOcclusion(in, sp, depthTex);
    if (pass == 1) return screenOcclusionBlur(in, sp, source, depthTex);
    if (pass == 2) return screenAntialias(in, sp, source);
    if (pass == 3) return screenSample(source, in.uv);
    if (pass == 4) return screenBloomDown(in, sp, source);
    if (pass == 5) return mix(screenSample(aux0, in.uv), screenTent(source, in.uv, sp.texel.zw), sp.params[0].x);
    if (pass == 6) return screenLuminanceReduce(in, sp, source);
    if (pass == 7) return screenAdapt(sp, source, aux0);
    if (pass == 9) return screenVolumetric(in, sp, depthTex, shadowMap);
    if (pass == 10) return screenVolumetricBlur(in, sp, source);
    if (pass == 11) return screenVolumetricApply(in, sp, source, depthTex);
    if (pass == 12) return screenTemporal(in, sp, source, depthTex, aux0, aux1);
    return screenResolve(in, sp, source, aux0, aux1);
}

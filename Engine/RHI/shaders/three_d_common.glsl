// ══════════════════════════════════════════════════════════════════════════════
//  3D shader'larının ortak bildirimleri (RHI/RHI3D.h ile birebir).
//  Kaynak budur: Vulkan SPIR-V'si ve OpenGL GLSL 330'u bundan üretilir
//  (tools/compile_shaders.sh); Metal karşılığı three_d.metal'dedir.
// ══════════════════════════════════════════════════════════════════════════════
#define MAX_LIGHTS_3D 16
#define MAX_LOCAL_SHADOW_TILES 16
#define MAX_SHADOW_CASCADES 4
#define MAX_JOINTS_3D 128

struct Light3D {
    vec4 position;   // xyz dünya konumu, w = tür (0 yönlü, 1 noktasal, 2 spot)
    vec4 direction;  // xyz ışığın baktığı yön (birim), w = menzil
    vec4 color;      // rgb renk·şiddet (doğrusal), w: 0 gölgesiz, 1 güneş haritası, 2 + k atlas karosu
    vec4 spot;       // x = cos(iç açı), y = cos(dış açı), z = gölge karosu pikseli / metre
};

layout(std140, set = 0, binding = 0) uniform Frame3D {
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;      // xyz, w = zaman (saniye)
    vec4 ambientSky;     // rgb (doğrusal), w = pozlama
    vec4 ambientGround;  // rgb (doğrusal), w = ton eşleme (0 doğrusal, 1 ACES)
    vec4 fogColor;       // rgb (doğrusal), w = 1 → sis açık
    vec4 fogParams;      // x başlangıç, y bitiş, z yoğunluk (> 0 → üstel), w = ışık sayısı
    vec4 clipParams;     // x = flipY, y = 1 → kırpma z'si [0, w]'ye çevrilir
    mat4 shadowMatrix;   // gölge ışığının VP'si (GL kuralı)
    vec4 shadowParams;   // x = 1 açık, y = derinlik sapması, z = 1 / harita boyutu, w = normal kaydırma
    Light3D lights[MAX_LIGHTS_3D];
    mat4 localShadowMatrix[MAX_LOCAL_SHADOW_TILES];   // dünya → (atlas uv, derinlik) / w
    vec4 localShadowRect[MAX_LOCAL_SHADOW_TILES];     // karonun atlas UV sınırı
    vec4 localShadowParams;  // x açık, y ışığa kaydırma çarpanı, z 1 / atlas boyu
    vec4 skyTop;             // gök renk geçişi (doğrusal): yansıma kaynağı 1
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;          // x kaynak (0 ortam, 1 geçiş, 2 panorama), y en büyük LOD, z yansıma gücü, w gökten ortam
    vec4 envRotation;        // x cos, y sin (panorama dönüşü), z panorama parlaklığı
    vec4 irradiance[9];      // panoramanın SH9 ışınımı
    mat4 cascadeMatrix[MAX_SHADOW_CASCADES];   // kademeli güneş gölgesi: dünya → (atlas uv, derinlik)
    vec4 cascadeSplits;      // kademelerin görüş uzaklığındaki sonları (metre)
    vec4 cascadeTexel[MAX_SHADOW_CASCADES];    // x normal kaydırma (m), y derinlik sapması, zw karo UV kökü
    vec4 cascadeParams;      // x kademe sayısı (0: shadowMatrix), y geçiş payı, z PCF çekirdeği, w karo UV boyu
    vec4 occlusionParams;    // x 1 → AO dokusu, yz piksel → AO UV'si, w piksel kayması
    mat4 previousViewProj;   // hız geçişi: önceki karenin titremesiz VP'si (ana geçişte yansıma kaynağınınki)
    vec4 jitter;             // hız geçişi: xy viewProj'a eklenmiş NDC titremesi
    vec4 reflectionParams;     // SSR: x açık, y en uzun ışın (m), z kalınlık (m), w söndüğü pürüzlülük
    vec4 reflectionTarget;     // xy hedefin boyu (piksel), zw 1 / boy
    vec4 reflectionProjection; // x P[2][2], y P[3][2], z 1 → ortografik, w kaynağın en büyük mip'i
    vec4 reflectionSource;     // x 1 / kaynağın pozlaması, y adım sayısı, z titreme kayması, w kenar sönmesi (UV)
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

#ifdef INSTANCED
// Kopyalı çizim: aynı mesh'in en çok MAX_INSTANCES_3D kopyası tek çağrıda,
// her kopyanın nesne bloğu dizide. obj, kopyanın elemanına açılır; OBJECT_INDEX
// köşe aşamasında gl_InstanceIndex, parça aşamasında düz aktarılan numaradır.
#define MAX_INSTANCES_3D 64
struct Object3DData {
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
};
layout(std140, set = 0, binding = 1) uniform Instances3D {
    Object3DData items[MAX_INSTANCES_3D];
} instances;
#define obj instances.items[OBJECT_INDEX]
#else
// Çizim başına blok. Gökyüzü çiziminde aynı bağlama Sky3D bloğunu taşır.
layout(std140, set = 0, binding = 1) uniform Object3D {
    mat4 model;
    mat4 normalMatrix;   // ters-devrik (3×3, 4×4'e gömülü)
    vec4 baseColor;      // doğrusal rgb, a
    vec4 emissive;       // rgb·güç (doğrusal), w = normal map ölçeği
    vec4 material;       // x metalik, y pürüzlülük, z alfa eşiği, w bayraklar (tam sayı)
    vec4 uvTransform;    // xy ölçek, zw kaydırma
    vec4 water;          // eğim, dalga vektörü (XZ), açısal hız
} obj;
#endif

const uint F_UNLIT          = 1u;
const uint F_BASE_TEX       = 2u;
const uint F_NORMAL_TEX     = 4u;
const uint F_MR_TEX         = 8u;
const uint F_EMISSIVE_TEX   = 16u;
const uint F_VERTEX_COLOR   = 32u;
const uint F_RECEIVE_SHADOW = 64u;
const uint F_CUTOUT         = 128u;
const uint F_BLEND          = 256u;
const uint F_DOUBLE_SIDED   = 512u;

vec4 toClip(vec4 clip) {
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5) clip.z = (clip.z + clip.w) * 0.5;
    return clip;
}

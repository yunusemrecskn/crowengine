// OTOMATIK URETILDI — elle duzenlemeyin (SPIRV-Cross, GLSL 330).
// Kaynak: RHI/shaders/{mesh3d,sky3d,line3d,shadow3d,velocity3d,screen3d}.*, three_d_common.glsl, tone3d.glsl, screen3d_common.glsl
// Yeniden uretmek icin: ./tools/compile_shaders.sh
#pragma once

static const char* const kMesh3DVertGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aTangent;
out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vTangent;
out vec2 vUV;
layout(location = 2) in vec2 aUV;
out vec4 vColor;
layout(location = 4) in vec4 aColor;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    vec4 world = obj.model * vec4(position, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(obj.normalMatrix[0].xyz, obj.normalMatrix[1].xyz, obj.normalMatrix[2].xyz) * normal;
    vTangent = vec4(mat3(obj.model[0].xyz, obj.model[1].xyz, obj.model[2].xyz) * tangent, aTangent.w);
    vUV = (aUV * obj.uvTransform.xy) + obj.uvTransform.zw;
    vColor = aColor;
    vec4 param = frame.viewProj * world;
    vec4 _154 = toClip(param);
    gl_Position = _154;
}

)GLSL";

static const char* const kMesh3DSkinnedVertGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Skin3D
{
    vec4 info;
    mat4 joints[129];
} skin;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aTangent;
layout(location = 6) in vec4 aWeights;
layout(location = 5) in uvec4 aJoints;
out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vTangent;
out vec2 vUV;
layout(location = 2) in vec2 aUV;
out vec4 vColor;
layout(location = 4) in vec4 aColor;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    uint count = uint(skin.info.x + 0.5);
    mat4 m = mat4(vec4(0.0), vec4(0.0), vec4(0.0), vec4(0.0));
    float total = 0.0;
    for (int k = 0; k < 4; k++)
    {
        float w = aWeights[k];
        uint j = aJoints[k];
        if ((w > 0.0) && (j < count))
        {
            mat4 _129 = skin.joints[j] * w;
            m = mat4(m[0] + _129[0], m[1] + _129[1], m[2] + _129[2], m[3] + _129[3]);
            total += w;
        }
    }
    mat4 _152;
    if (total > 9.9999999747524270787835121154785e-07)
    {
        _152 = m * (1.0 / total);
    }
    else
    {
        _152 = skin.joints[count];
    }
    m = _152;
    position = (m * vec4(aPosition, 1.0)).xyz;
    normal = mat3(m[0].xyz, m[1].xyz, m[2].xyz) * aNormal;
    tangent = mat3(m[0].xyz, m[1].xyz, m[2].xyz) * aTangent.xyz;
    vec4 world = obj.model * vec4(position, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(obj.normalMatrix[0].xyz, obj.normalMatrix[1].xyz, obj.normalMatrix[2].xyz) * normal;
    vTangent = vec4(mat3(obj.model[0].xyz, obj.model[1].xyz, obj.model[2].xyz) * tangent, aTangent.w);
    vUV = (aUV * obj.uvTransform.xy) + obj.uvTransform.zw;
    vColor = aColor;
    vec4 param = frame.viewProj * world;
    vec4 _270 = toClip(param);
    gl_Position = _270;
}

)GLSL";

static const char* const kMesh3DFragGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

struct Surface
{
    vec3 P;
    vec3 N;
    vec3 Ng;
    vec3 V;
    vec3 f0;
    vec3 diffuseColor;
    float alpha;
    float NoV;
    bool receive;
    bool receiveLocal;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Lights3D
{
    vec4 info;
    uvec4 bins[16];
    uvec4 tiles[384];
    Light3D items[128];
} clustered;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

uniform sampler2DShadow uShadowMap;
uniform sampler2DShadow uLocalShadowMap;
uniform sampler2D uProbes;
uniform sampler2D uEnvironment;
uniform sampler2D uReflectionDepth;
uniform sampler2D uReflection;
uniform sampler2D uBaseColor;
uniform sampler2D uNormalMap;
uniform sampler2D uMetallicRoughness;
uniform sampler2D uOcclusion;
uniform sampler2D uEmissive;

in vec4 vColor;
in vec2 vUV;
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vTangent;
layout(location = 0) out vec4 outColor;

vec3 srgbToLinear(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(2.2000000476837158203125));
}

vec3 waterNormal(vec3 N, vec3 P, vec4 water, float time, inout float roughness)
{
    vec4 ratios = vec4(1.0, 1.87000000476837158203125, 3.9100000858306884765625, 8.93000030517578125);
    vec4 dx = vec4(1.0, 0.7990000247955322265625, 0.448000013828277587890625, -0.884000003337860107421875);
    vec4 dz = vec4(0.0, 0.601000010967254638671875, -0.893999993801116943359375, 0.46700000762939453125);
    vec4 axisX = (dx * water.y) - (dz * water.z);
    vec4 axisZ = (dx * water.z) + (dz * water.y);
    vec4 _distance = ((axisX * P.x) + (axisZ * P.z)) * ratios;
    vec4 rate = round(sqrt(ratios) * (water.w * 572.95782470703125)) * 0.001745329238474369049072265625;
    vec4 phase = (_distance - (rate * time)) + vec4(0.0, 1.83000004291534423828125, 3.9200000762939453125, 0.569999992847442626953125);
    vec4 footprint = abs(dFdx(_distance)) + abs(dFdy(_distance));
    vec4 keep = vec4(1.0) - smoothstep(vec4(0.64999997615814208984375), vec4(3.150000095367431640625), footprint);
    vec4 strength = vec4(1.0, 0.62999999523162841796875, 0.4199999868869781494140625, 0.23000000417232513427734375) * water.x;
    vec4 slope = ((cos(phase) * strength) * keep) / vec4(max(length(water.yz), 9.9999997473787516355514526367188e-05));
    vec3 gradient = vec3(dot(slope, axisX), 0.0, dot(slope, axisZ));
    float variance = 0.5 * dot(strength * strength, vec4(1.0) - (keep * keep));
    float alpha = roughness * roughness;
    roughness = min(1.0, sqrt(sqrt((alpha * alpha) + variance)));
    return normalize(N - (gradient - (N * dot(N, gradient))));
}

float shadowFactor(vec3 worldPos, vec3 N)
{
    vec4 sc = frame.shadowMatrix * vec4(worldPos + (N * frame.shadowParams.w), 1.0);
    vec3 ndc = sc.xyz / vec3(sc.w);
    vec2 uv = (ndc.xy * 0.5) + vec2(0.5);
    float depth = ((ndc.z * 0.5) + 0.5) - frame.shadowParams.y;
    bool _503 = uv.x < 0.0;
    bool _510;
    if (!_503)
    {
        _510 = uv.x > 1.0;
    }
    else
    {
        _510 = _503;
    }
    bool _517;
    if (!_510)
    {
        _517 = uv.y < 0.0;
    }
    else
    {
        _517 = _510;
    }
    bool _524;
    if (!_517)
    {
        _524 = uv.y > 1.0;
    }
    else
    {
        _524 = _517;
    }
    if (_524 || (depth >= 1.0))
    {
        return 1.0;
    }
    float texel = frame.shadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            vec3 _570 = vec3(uv + (vec2(float(x), float(y)) * texel), depth);
            sum += texture(uShadowMap, vec3(_570.xy, _570.z));
        }
    }
    return sum / 9.0;
}

float cascadeTap(vec2 baseUV, vec2 offset, float depth, vec4 rect)
{
    vec2 uv = clamp(baseUV + (offset * frame.shadowParams.z), rect.xy, rect.zw);
    vec3 _601 = vec3(uv, depth);
    return texture(uShadowMap, vec3(_601.xy, _601.z));
}

float filteredShadow(vec2 uv, float depth, vec4 rect, int taps)
{
    float texel = frame.shadowParams.z;
    vec2 tc = uv / vec2(texel);
    vec2 base = floor(tc + vec2(0.5));
    float s = (tc.x + 0.5) - base.x;
    float t = (tc.y + 0.5) - base.y;
    vec2 baseUV = (base - vec2(0.5)) * texel;
    float sum = 0.0;
    if (taps <= 3)
    {
        vec2 uw = vec2(3.0 - (2.0 * s), 1.0 + (2.0 * s));
        vec2 u = vec2(((2.0 - s) / uw.x) - 1.0, (s / uw.y) + 1.0);
        vec2 vw = vec2(3.0 - (2.0 * t), 1.0 + (2.0 * t));
        vec2 v = vec2(((2.0 - t) / vw.x) - 1.0, (t / vw.y) + 1.0);
        for (int j = 0; j < 2; j++)
        {
            for (int i = 0; i < 2; i++)
            {
                vec2 param = baseUV;
                vec2 param_1 = vec2(u[i], v[j]);
                float param_2 = depth;
                vec4 param_3 = rect;
                sum += ((uw[i] * vw[j]) * cascadeTap(param, param_1, param_2, param_3));
            }
        }
        return sum * 0.0625;
    }
    if (taps <= 5)
    {
        vec3 uw_1 = vec3(4.0 - (3.0 * s), 7.0, 1.0 + (3.0 * s));
        vec3 u_1 = vec3(((3.0 - (2.0 * s)) / uw_1.x) - 2.0, (3.0 + s) / uw_1.y, (s / uw_1.z) + 2.0);
        vec3 vw_1 = vec3(4.0 - (3.0 * t), 7.0, 1.0 + (3.0 * t));
        vec3 v_1 = vec3(((3.0 - (2.0 * t)) / vw_1.x) - 2.0, (3.0 + t) / vw_1.y, (t / vw_1.z) + 2.0);
        for (int j_1 = 0; j_1 < 3; j_1++)
        {
            for (int i_1 = 0; i_1 < 3; i_1++)
            {
                vec2 param_4 = baseUV;
                vec2 param_5 = vec2(u_1[i_1], v_1[j_1]);
                float param_6 = depth;
                vec4 param_7 = rect;
                sum += ((uw_1[i_1] * vw_1[j_1]) * cascadeTap(param_4, param_5, param_6, param_7));
            }
        }
        return sum * 0.0069444444961845874786376953125;
    }
    vec4 uw_2 = vec4((5.0 * s) - 6.0, (11.0 * s) - 28.0, -((11.0 * s) + 17.0), -((5.0 * s) + 1.0));
    vec4 u_2 = vec4((((4.0 * s) - 5.0) / uw_2.x) - 3.0, (((4.0 * s) - 16.0) / uw_2.y) - 1.0, ((-((7.0 * s) + 5.0)) / uw_2.z) + 1.0, ((-s) / uw_2.w) + 3.0);
    vec4 vw_2 = vec4((5.0 * t) - 6.0, (11.0 * t) - 28.0, -((11.0 * t) + 17.0), -((5.0 * t) + 1.0));
    vec4 v_2 = vec4((((4.0 * t) - 5.0) / vw_2.x) - 3.0, (((4.0 * t) - 16.0) / vw_2.y) - 1.0, ((-((7.0 * t) + 5.0)) / vw_2.z) + 1.0, ((-t) / vw_2.w) + 3.0);
    for (int j_2 = 0; j_2 < 4; j_2++)
    {
        for (int i_2 = 0; i_2 < 4; i_2++)
        {
            vec2 param_8 = baseUV;
            vec2 param_9 = vec2(u_2[i_2], v_2[j_2]);
            float param_10 = depth;
            vec4 param_11 = rect;
            sum += ((uw_2[i_2] * vw_2[j_2]) * cascadeTap(param_8, param_9, param_10, param_11));
        }
    }
    return sum * 0.000369822490029036998748779296875;
}

float cascadeShadow(int c, vec3 worldPos, vec3 N)
{
    vec4 texel = frame.cascadeTexel[c];
    vec4 sc = frame.cascadeMatrix[c] * vec4(worldPos + (N * texel.x), 1.0);
    vec3 p = sc.xyz / vec3(sc.w);
    float size = frame.cascadeParams.w;
    bool _1028 = p.z >= 1.0;
    bool _1039;
    if (!_1028)
    {
        _1039 = any(lessThan(p.xy, texel.zw));
    }
    else
    {
        _1039 = _1028;
    }
    bool _1052;
    if (!_1039)
    {
        _1052 = any(greaterThan(p.xy, texel.zw + vec2(size)));
    }
    else
    {
        _1052 = _1039;
    }
    if (_1052)
    {
        return 1.0;
    }
    float margin = frame.shadowParams.z * 0.5;
    vec4 rect = vec4(texel.zw + vec2(margin), (texel.zw + vec2(size)) - vec2(margin));
    vec2 param = p.xy;
    float param_1 = p.z - texel.y;
    vec4 param_2 = rect;
    int param_3 = int(frame.cascadeParams.z + 0.5);
    return filteredShadow(param, param_1, param_2, param_3);
}

float sunShadow(vec3 worldPos, vec3 N)
{
    int count = int(frame.cascadeParams.x + 0.5);
    if (count <= 0)
    {
        vec3 param = worldPos;
        vec3 param_1 = N;
        return shadowFactor(param, param_1);
    }
    float depth = -(frame.view * vec4(worldPos, 1.0)).z;
    if (depth >= frame.cascadeSplits[count - 1])
    {
        return 1.0;
    }
    int c = 0;
    for (;;)
    {
        bool _1143 = c < (count - 1);
        bool _1151;
        if (_1143)
        {
            _1151 = depth > frame.cascadeSplits[c];
        }
        else
        {
            _1151 = _1143;
        }
        if (_1151)
        {
            c++;
            continue;
        }
        else
        {
            break;
        }
    }
    int param_2 = c;
    vec3 param_3 = worldPos;
    vec3 param_4 = N;
    float shadow = cascadeShadow(param_2, param_3, param_4);
    float end = frame.cascadeSplits[c];
    float _1169;
    if (c > 0)
    {
        _1169 = frame.cascadeSplits[c - 1];
    }
    else
    {
        _1169 = 0.0;
    }
    float begin = _1169;
    float band = max((end - begin) * frame.cascadeParams.y, 9.9999997473787516355514526367188e-05);
    float t = (end - depth) / band;
    if (t < 1.0)
    {
        float _1202;
        if ((c + 1) < count)
        {
            int param_5 = c + 1;
            vec3 param_6 = worldPos;
            vec3 param_7 = N;
            _1202 = cascadeShadow(param_5, param_6, param_7);
        }
        else
        {
            _1202 = 1.0;
        }
        float next = _1202;
        shadow = mix(next, shadow, clamp(t, 0.0, 1.0));
    }
    return shadow;
}

int cubeFace(vec3 d)
{
    vec3 a = abs(d);
    bool _1419 = a.x >= a.y;
    bool _1427;
    if (_1419)
    {
        _1427 = a.x >= a.z;
    }
    else
    {
        _1427 = _1419;
    }
    if (_1427)
    {
        return (d.x > 0.0) ? 0 : 1;
    }
    if (a.y >= a.z)
    {
        return (d.y > 0.0) ? 2 : 3;
    }
    return (d.z > 0.0) ? 4 : 5;
}

float localShadowFactor(int tile, vec3 worldPos, vec3 N, vec3 L, float dist, float texelPerMeter)
{
    float texelWorld = dist * texelPerMeter;
    vec3 p = (worldPos + (N * (texelWorld * 1.5))) + (L * (texelWorld + (dist * frame.localShadowParams.y)));
    vec4 sc = frame.localShadowMatrix[tile] * vec4(p, 1.0);
    if (sc.w <= 9.9999999747524270787835121154785e-07)
    {
        return 1.0;
    }
    vec3 c = sc.xyz / vec3(sc.w);
    bool _1323 = c.z <= 0.0;
    bool _1330;
    if (!_1323)
    {
        _1330 = c.z >= 1.0;
    }
    else
    {
        _1330 = _1323;
    }
    if (_1330)
    {
        return 1.0;
    }
    vec4 r = frame.localShadowRect[tile];
    bool _1344 = any(lessThan(c.xy, r.xy));
    bool _1354;
    if (!_1344)
    {
        _1354 = any(greaterThan(c.xy, r.zw));
    }
    else
    {
        _1354 = _1344;
    }
    if (_1354)
    {
        return 1.0;
    }
    float texel = frame.localShadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            vec3 _1399 = vec3(clamp(c.xy + (vec2(float(x), float(y)) * texel), r.xy, r.zw), c.z);
            sum += texture(uLocalShadowMap, vec3(_1399.xy, _1399.z));
        }
    }
    return sum / 9.0;
}

vec3 fresnelSchlick(vec3 f0, float VoH)
{
    float f = pow(1.0 - VoH, 5.0);
    return f0 + ((vec3(1.0) - f0) * f);
}

float distributionGGX(float NoH, float a)
{
    float a2 = a * a;
    float f = (((NoH * a2) - NoH) * NoH) + 1.0;
    return a2 / ((3.1415927410125732421875 * f) * f);
}

float visibilitySmithGGX(float NoV, float NoL, float a)
{
    float a2 = a * a;
    float ggxL = NoV * sqrt(((((-NoL) * a2) + NoL) * NoL) + a2);
    float ggxV = NoL * sqrt(((((-NoV) * a2) + NoV) * NoV) + a2);
    return 0.5 / max(ggxV + ggxL, 9.9999997473787516355514526367188e-06);
}

vec3 shadeLight(Light3D l, Surface s)
{
    int type = int(l.position.w + 0.5);
    float attenuation = 1.0;
    float dist = 0.0;
    vec3 L;
    if (type == 0)
    {
        L = -normalize(l.direction.xyz);
    }
    else
    {
        vec3 d = l.position.xyz - s.P;
        dist = length(d);
        L = d / vec3(max(dist, 9.9999997473787516355514526367188e-05));
        float x = clamp(dist / max(l.direction.w, 9.9999997473787516355514526367188e-05), 0.0, 1.0);
        float window = 1.0 - (x * x);
        attenuation = window * window;
        if (type == 2)
        {
            attenuation *= smoothstep(l.spot.y, l.spot.x, dot(-L, normalize(l.direction.xyz)));
        }
    }
    float NoL = dot(s.N, L);
    if ((NoL <= 0.0) || (attenuation <= 0.0))
    {
        return vec3(0.0);
    }
    bool _3237;
    if (s.receive)
    {
        _3237 = l.color.w > 0.5;
    }
    else
    {
        _3237 = s.receive;
    }
    bool _3243;
    if (_3237)
    {
        _3243 = l.color.w < 1.5;
    }
    else
    {
        _3243 = _3237;
    }
    if (_3243)
    {
        vec3 param = s.P;
        vec3 param_1 = s.Ng;
        attenuation *= sunShadow(param, param_1);
    }
    bool _3262;
    if (s.receiveLocal)
    {
        _3262 = l.color.w > 1.5;
    }
    else
    {
        _3262 = s.receiveLocal;
    }
    if (_3262 && (type != 0))
    {
        int _3276;
        if (type == 1)
        {
            vec3 param_2 = -L;
            _3276 = cubeFace(param_2);
        }
        else
        {
            _3276 = 0;
        }
        int tile = (int(l.color.w + 0.5) - 2) + _3276;
        if (tile < 16)
        {
            int param_3 = tile;
            vec3 param_4 = s.P;
            vec3 param_5 = s.Ng;
            vec3 param_6 = L;
            float param_7 = dist;
            float param_8 = l.spot.z;
            attenuation *= localShadowFactor(param_3, param_4, param_5, param_6, param_7, param_8);
        }
    }
    if (attenuation <= 0.0)
    {
        return vec3(0.0);
    }
    vec3 H = normalize(L + s.V);
    float NoH = max(dot(s.N, H), 0.0);
    float VoH = max(dot(s.V, H), 0.0);
    vec3 param_9 = s.f0;
    float param_10 = VoH;
    vec3 F = fresnelSchlick(param_9, param_10);
    float param_11 = NoH;
    float param_12 = s.alpha;
    float param_13 = s.NoV;
    float param_14 = NoL;
    float param_15 = s.alpha;
    vec3 specular = F * ((distributionGGX(param_11, param_12) * visibilitySmithGGX(param_13, param_14, param_15)) * 3.1415927410125732421875);
    vec3 diffuse = (vec3(1.0) - F) * s.diffuseColor;
    return ((diffuse + specular) * l.color.xyz) * (attenuation * NoL);
}

vec3 clusteredLights(Surface s)
{
    vec3 sum = vec3(0.0);
    if (clustered.info.x < 0.5)
    {
        return sum;
    }
    vec4 clip = frame.viewProj * vec4(s.P, 1.0);
    vec2 ndc = clip.xy / vec2(max(clip.w, 9.9999999747524270787835121154785e-07));
    ivec2 tile = clamp(ivec2(floor(((ndc * 0.5) + vec2(0.5)) * vec2(24.0, 16.0))), ivec2(0), ivec2(23, 15));
    float depth = -(frame.view * vec4(s.P, 1.0)).z;
    int bin = clamp(int(floor((log2(max(depth, 9.9999999747524270787835121154785e-07)) * clustered.info.z) + clustered.info.w)), 0, 63);
    uint range = clustered.bins[bin >> 2][bin & 3];
    uint first = range & 65535u;
    uint last = range >> uint(16);
    if (first > last)
    {
        return sum;
    }
    uvec4 mask = clustered.tiles[(tile.y * 24) + tile.x];
    uint _3487 = first >> uint(5);
    Light3D param;
    for (uint w = _3487; w <= (last >> uint(5)); w++)
    {
        uint bits = mask[w];
        if (w == (first >> uint(5)))
        {
            bits &= (4294967295u << (first & 31u));
        }
        if (w == (last >> uint(5)))
        {
            bits &= (4294967295u >> (31u - (last & 31u)));
        }
        while (bits != 0u)
        {
            uint low = bits & ((~bits) + 1u);
            bits ^= low;
            int _3550 = (int(w) * 32) + int(log2(float(low)) + 0.5);
            param.position = clustered.items[_3550].position;
            param.direction = clustered.items[_3550].direction;
            param.color = clustered.items[_3550].color;
            param.spot = clustered.items[_3550].spot;
            Surface param_1 = s;
            sum += shadeLight(param, param_1);
        }
    }
    return sum;
}

vec2 envBRDFApprox(float NoV, float roughness)
{
    vec4 r = (vec4(-1.0, -0.0274999998509883880615234375, -0.572000026702880859375, 0.02199999988079071044921875) * roughness) + vec4(1.0, 0.0425000004470348358154296875, 1.03999996185302734375, -0.039999999105930328369140625);
    float a004 = (min(r.x * r.x, exp2((-9.27999973297119140625) * NoV)) * r.x) + r.y;
    return (vec2(-1.03999996185302734375, 1.03999996185302734375) * a004) + r.zw;
}

vec3 occlusionMultiBounce(float visibility, vec3 albedo)
{
    vec3 a = (albedo * 2.040400028228759765625) - vec3(0.3323999941349029541015625);
    vec3 b = (albedo * (-4.79510021209716796875)) + vec3(0.6417000293731689453125);
    vec3 c = (albedo * 2.755199909210205078125) + vec3(0.69029998779296875);
    return max(vec3(visibility), ((((a * visibility) + b) * visibility) + c) * visibility);
}

float specularOcclusion(float NoV, float visibility, float alpha)
{
    return clamp((pow(NoV + visibility, exp2(((-16.0) * alpha) - 1.0)) - 1.0) + visibility, 0.0, 1.0);
}

vec3 hemisphere(vec3 dir)
{
    return mix(frame.ambientGround.xyz, frame.ambientSky.xyz, vec3(clamp((dir.y * 0.5) + 0.5, 0.0, 1.0)));
}

vec3 panoramaDir(vec3 d)
{
    return vec3((frame.envRotation.x * d.x) - (frame.envRotation.y * d.z), d.y, (frame.envRotation.y * d.x) + (frame.envRotation.x * d.z));
}

vec2 panoramaUV(vec3 r)
{
    return vec2((atan(r.x, -r.z) * 0.15915493667125701904296875) + 0.5, 1.0 - (acos(clamp(r.y, -1.0, 1.0)) / 3.1415927410125732421875));
}

bool hdrOutput()
{
    return frame.ambientGround.w > 1.5;
}

bool acesToneMap()
{
    return (frame.ambientGround.w - (hdrOutput() ? 2.0 : 0.0)) > 0.5;
}

vec3 inverseAces(vec3 y)
{
    vec3 a = (y * 2.4300000667572021484375) - vec3(2.5099999904632568359375);
    vec3 b = (y * 0.589999973773956298828125) - vec3(0.02999999932944774627685546875);
    return ((-b) - sqrt(max((b * b) - ((a * 4.0) * (y * 0.14000000059604644775390625)), vec3(0.0)))) / (a * 2.0);
}

vec3 displayToScene(vec3 c)
{
    vec3 param = c;
    vec3 y = min(srgbToLinear(param), vec3(1.0));
    if (acesToneMap())
    {
        vec3 param_1 = y;
        y = inverseAces(param_1);
    }
    return y / vec3(frame.ambientSky.w);
}

vec3 skyGradient(vec3 d)
{
    vec3 _1502;
    if (d.y >= 0.0)
    {
        _1502 = mix(frame.skyHorizon.xyz, frame.skyTop.xyz, vec3(pow(clamp(d.y, 0.0, 1.0), 0.60000002384185791015625)));
    }
    else
    {
        _1502 = mix(frame.skyHorizon.xyz, frame.skyGround.xyz, vec3(pow(clamp(-d.y, 0.0, 1.0), 0.4000000059604644775390625)));
    }
    return _1502;
}

vec3 skyHemisphere(vec3 d)
{
    return mix(frame.skyGround.xyz, mix(frame.skyHorizon.xyz, frame.skyTop.xyz, vec3(0.5)), vec3(clamp((d.y * 0.5) + 0.5, 0.0, 1.0)));
}

vec3 ambientSpecular(vec3 R, float roughness)
{
    int mode = int(frame.envParams.x + 0.5);
    if (mode == 0)
    {
        vec3 param = R;
        return hemisphere(param);
    }
    if (mode >= 2)
    {
        vec3 param_1 = R;
        vec3 param_2 = panoramaDir(param_1);
        vec3 c = textureLod(uEnvironment, panoramaUV(param_2), roughness * frame.envParams.y).xyz;
        if (mode == 3)
        {
            vec3 param_3 = c;
            return displayToScene(param_3) * frame.envParams.z;
        }
        vec3 param_4 = c * frame.envRotation.z;
        return srgbToLinear(param_4) * frame.envParams.z;
    }
    vec3 param_5 = R;
    vec3 param_6 = R;
    return mix(skyGradient(param_5), skyHemisphere(param_6), vec3(roughness)) * frame.envParams.z;
}

float reflectionDistance(float depth)
{
    float z = (depth * 2.0) - 1.0;
    vec4 p = frame.reflectionProjection;
    float _2300;
    if (p.z > 0.5)
    {
        _2300 = (p.y - z) / p.x;
    }
    else
    {
        _2300 = p.y / (z + p.x);
    }
    return _2300;
}

float reflectionScene(vec2 s)
{
    float depth = textureLod(uReflectionDepth, s * frame.reflectionTarget.zw, 0.0).x;
    float _2334;
    if (depth >= 1.0)
    {
        _2334 = 1000000015047466219876688855040.0;
    }
    else
    {
        float param = depth;
        _2334 = reflectionDistance(param);
    }
    return _2334;
}

vec4 screenReflection(vec3 P, vec3 R, vec3 Ng, float roughness, vec2 fragCoord)
{
    vec4 rp = frame.reflectionParams;
    float fade = 1.0 - smoothstep(rp.w * 0.699999988079071044921875, rp.w, roughness);
    fade *= smoothstep(0.0, 0.0199999995529651641845703125, dot(R, Ng));
    if (fade <= 0.0)
    {
        return vec4(0.0);
    }
    float rayLength = rp.y;
    vec3 Pe = P + (R * rayLength);
    vec4 c0 = frame.viewProj * vec4(P, 1.0);
    vec4 c1 = frame.viewProj * vec4(Pe, 1.0);
    float e0 = c0.z + c0.w;
    float e1 = c1.z + c1.w;
    float kept = 1.0;
    if (e1 < 0.0)
    {
        kept = (0.999000012874603271484375 * e0) / max(e0 - e1, 9.9999999600419720025001879548654e-13);
        c1 = mix(c0, c1, vec4(kept));
        Pe = P + (R * (rayLength * kept));
    }
    bool _2437 = c0.w <= 0.0;
    bool _2444;
    if (!_2437)
    {
        _2444 = c1.w <= 0.0;
    }
    else
    {
        _2444 = _2437;
    }
    if (_2444)
    {
        return vec4(0.0);
    }
    vec2 size = frame.reflectionTarget.xy;
    vec2 s0 = (((c0.xy / vec2(c0.w)) * 0.5) + vec2(0.5)) * size;
    vec2 s1 = (((c1.xy / vec2(c1.w)) * 0.5) + vec2(0.5)) * size;
    float z0 = c0.z / c0.w;
    float z1 = c1.z / c1.w;
    vec4 q0 = (frame.previousViewProj * vec4(P, 1.0)) / vec4(c0.w);
    vec4 q1 = (frame.previousViewProj * vec4(Pe, 1.0)) / vec4(c1.w);
    vec2 delta = s1 - s0;
    float uMax = 1.0;
    if (delta.x > 9.9999999747524270787835121154785e-07)
    {
        uMax = min(uMax, (size.x - s0.x) / delta.x);
    }
    else
    {
        if (delta.x < (-9.9999999747524270787835121154785e-07))
        {
            uMax = min(uMax, (-s0.x) / delta.x);
        }
    }
    if (delta.y > 9.9999999747524270787835121154785e-07)
    {
        uMax = min(uMax, (size.y - s0.y) / delta.y);
    }
    else
    {
        if (delta.y < (-9.9999999747524270787835121154785e-07))
        {
            uMax = min(uMax, (-s0.y) / delta.y);
        }
    }
    float pixels = length(delta) * uMax;
    if (pixels < 1.0)
    {
        return vec4(0.0);
    }
    float steps = min(frame.reflectionSource.y, floor(pixels));
    float stepsEnd = steps + 1.0;
    vec2 nc = fragCoord + vec2(frame.reflectionSource.z);
    float _noise = fract(52.98291778564453125 * fract(dot(nc, vec2(0.067110560834407806396484375, 0.005837149918079376220703125))));
    float thickness = rp.z;
    float uPrev = 0.0;
    float param = (z0 * 0.5) + 0.5;
    float rayPrev = reflectionDistance(param);
    float uHit = -1.0;
    bool behindPrev = false;
    vec4 _2726;
    float _2877;
    float _2885;
    float _2893;
    float _2906;
    float _2913;
    float _2921;
    for (int i = 1; i <= 64; i += 4)
    {
        if (float(i) > steps)
        {
            break;
        }
        vec4 indices = vec4(float(i)) + vec4(0.0, 1.0, 2.0, 3.0);
        vec4 k = indices + vec4(_noise);
        vec4 u = max((k * k) / vec4(stepsEnd * stepsEnd), k / vec4(pixels)) * uMax;
        vec2 param_1 = s0 + (delta * u.x);
        vec2 param_2 = s0 + (delta * u.y);
        vec2 param_3 = s0 + (delta * u.z);
        vec2 param_4 = s0 + (delta * u.w);
        vec4 sceneZ = vec4(reflectionScene(param_1), reflectionScene(param_2), reflectionScene(param_3), reflectionScene(param_4));
        vec4 z = (((mix(vec4(z0), vec4(z1), u) * 0.5) + vec4(0.5)) * 2.0) - vec4(1.0);
        vec4 p = frame.reflectionProjection;
        if (p.z > 0.5)
        {
            _2726 = (vec4(p.y) - z) / vec4(p.x);
        }
        else
        {
            _2726 = vec4(p.y) / (z + vec4(p.x));
        }
        vec4 rayZ = _2726;
        bvec4 behind = greaterThan(rayZ - sceneZ, rayZ * 0.0005000000237487256526947021484375);
        bvec4 inRange = lessThanEqual(vec4(rayPrev, rayZ.xyz), sceneZ + vec4(thickness));
        bool _2780 = (behind.x && (!behindPrev)) && inRange.x;
        bool _2787;
        if (_2780)
        {
            _2787 = indices.x <= steps;
        }
        else
        {
            _2787 = _2780;
        }
        bool _2794;
        if (_2787)
        {
            _2794 = u.x <= uMax;
        }
        else
        {
            _2794 = _2787;
        }
        bool _2802;
        if (behind.y)
        {
            _2802 = !behind.x;
        }
        else
        {
            _2802 = behind.y;
        }
        bool _2805 = _2802 && inRange.y;
        bool _2812;
        if (_2805)
        {
            _2812 = indices.y <= steps;
        }
        else
        {
            _2812 = _2805;
        }
        bool _2819;
        if (_2812)
        {
            _2819 = u.y <= uMax;
        }
        else
        {
            _2819 = _2812;
        }
        bool _2827;
        if (behind.z)
        {
            _2827 = !behind.y;
        }
        else
        {
            _2827 = behind.z;
        }
        bool _2830 = _2827 && inRange.z;
        bool _2837;
        if (_2830)
        {
            _2837 = indices.z <= steps;
        }
        else
        {
            _2837 = _2830;
        }
        bool _2844;
        if (_2837)
        {
            _2844 = u.z <= uMax;
        }
        else
        {
            _2844 = _2837;
        }
        bool _2852;
        if (behind.w)
        {
            _2852 = !behind.z;
        }
        else
        {
            _2852 = behind.w;
        }
        bool _2855 = _2852 && inRange.w;
        bool _2862;
        if (_2855)
        {
            _2862 = indices.w <= steps;
        }
        else
        {
            _2862 = _2855;
        }
        bool _2869;
        if (_2862)
        {
            _2869 = u.w <= uMax;
        }
        else
        {
            _2869 = _2862;
        }
        bvec4 hit = bvec4(_2794, _2819, _2844, _2869);
        if (any(hit))
        {
            if (hit.x)
            {
                _2877 = u.x;
            }
            else
            {
                if (hit.y)
                {
                    _2885 = u.y;
                }
                else
                {
                    if (hit.z)
                    {
                        _2893 = u.z;
                    }
                    else
                    {
                        _2893 = u.w;
                    }
                    _2885 = _2893;
                }
                _2877 = _2885;
            }
            uHit = _2877;
            if (hit.x)
            {
                _2906 = uPrev;
            }
            else
            {
                if (hit.y)
                {
                    _2913 = u.x;
                }
                else
                {
                    if (hit.z)
                    {
                        _2921 = u.y;
                    }
                    else
                    {
                        _2921 = u.z;
                    }
                    _2913 = _2921;
                }
                _2906 = _2913;
            }
            uPrev = _2906;
            break;
        }
        behindPrev = behind.w;
        rayPrev = rayZ.w;
        uPrev = u.w;
    }
    if (uHit < 0.0)
    {
        return vec4(0.0);
    }
    float lo = uPrev;
    float hi = uHit;
    vec2 startPixel = floor(s0);
    for (int k_1 = 0; k_1 < 5; k_1++)
    {
        float mid = 0.5 * (lo + hi);
        vec2 s = s0 + (delta * mid);
        float param_5 = (mix(z0, z1, mid) * 0.5) + 0.5;
        float rayZ_1 = reflectionDistance(param_5);
        bool _2985 = any(notEqual(floor(s), startPixel));
        bool _2993;
        if (_2985)
        {
            vec2 param_6 = s;
            _2993 = rayZ_1 > reflectionScene(param_6);
        }
        else
        {
            _2993 = _2985;
        }
        if (_2993)
        {
            hi = mid;
        }
        else
        {
            lo = mid;
        }
    }
    uHit = hi;
    vec4 q = mix(q0, q1, vec4(uHit));
    if (q.w <= 0.0)
    {
        return vec4(0.0);
    }
    vec2 previous = ((q.xy / vec2(q.w)) * 0.5) + vec2(0.5);
    vec2 hitPixel = s0 + (delta * uHit);
    vec2 hit_1 = hitPixel * frame.reflectionTarget.zw;
    vec2 edge = min(min(hit_1, vec2(1.0) - hit_1), min(previous, vec2(1.0) - previous));
    fade *= clamp(min(edge.x, edge.y) / max(frame.reflectionSource.w, 9.9999997473787516355514526367188e-05), 0.0, 1.0);
    float k_2 = mix(1.0 / c0.w, 1.0 / c1.w, uHit);
    float travelled = ((uHit / c1.w) / k_2) * kept;
    fade *= (1.0 - smoothstep(0.75, 1.0, travelled));
    if (fade <= 0.0)
    {
        return vec4(0.0);
    }
    float cone = (((2.0 * roughness) * roughness) * pixels) * (uHit / uMax);
    float lod = clamp(log2(max(cone, 1.0)), 0.0, frame.reflectionProjection.w);
    vec2 center = (floor(hitPixel) + vec2(0.5)) * frame.reflectionTarget.zw;
    vec4 c = textureLod(uReflection, previous + (center - hit_1), lod);
    if (c.w <= 9.9999997473787516355514526367188e-05)
    {
        return vec4(0.0);
    }
    return vec4((c.xyz / vec3(c.w)) * frame.reflectionSource.x, fade * min(c.w, 1.0));
}

vec3 shIrradiance(vec3 n)
{
    vec3 _1657 = ((((((((frame.irradiance[0].xyz * 0.2820949852466583251953125) + (frame.irradiance[1].xyz * (0.48860299587249755859375 * n.y))) + (frame.irradiance[2].xyz * (0.48860299587249755859375 * n.z))) + (frame.irradiance[3].xyz * (0.48860299587249755859375 * n.x))) + (frame.irradiance[4].xyz * ((1.09254801273345947265625 * n.x) * n.y))) + (frame.irradiance[5].xyz * ((1.09254801273345947265625 * n.y) * n.z))) + (frame.irradiance[6].xyz * (0.3153919875621795654296875 * (((3.0 * n.z) * n.z) - 1.0)))) + (frame.irradiance[7].xyz * ((1.09254801273345947265625 * n.x) * n.z))) + (frame.irradiance[8].xyz * (0.546274006366729736328125 * ((n.x * n.x) - (n.y * n.y))));
    return _1657;
}

vec3 ambientDiffuse(vec3 N)
{
    int mode = int(frame.envParams.x + 0.5);
    if ((frame.envParams.w < 0.5) || (mode == 0))
    {
        vec3 param = N;
        return hemisphere(param);
    }
    if (mode >= 2)
    {
        vec3 param_1 = N;
        vec3 param_2 = panoramaDir(param_1);
        return max(shIrradiance(param_2), vec3(0.0)) * frame.envParams.z;
    }
    vec3 param_3 = N;
    return skyHemisphere(param_3) * frame.envParams.z;
}

vec4 probeColor(ivec2 base, int side)
{
    vec4 c = texelFetch(uProbes, base + ivec2(side, 0), 0);
    return vec4((c.xyz * c.xyz) * 16.0, c.w);
}

vec3 probeDiffuse(vec3 P, vec3 N, vec3 Ng, vec3 ambient)
{
    vec3 pos = ((P - frame.probeOrigin.xyz) * frame.probeOrigin.w) + (Ng * 0.119999997317790985107421875);
    vec3 high = frame.probeGrid.xyz - vec3(1.0);
    vec3 edge = min(pos, high - pos);
    float fade = clamp(min(edge.x, min(edge.y, edge.z)) + 0.5, 0.0, 1.0);
    if (fade <= 0.0)
    {
        return ambient;
    }
    vec3 corner = clamp(floor(pos), vec3(0.0), high - vec3(1.0));
    vec3 f = clamp(pos - corner, vec3(0.0), vec3(1.0));
    vec3 n2 = N * N;
    vec4 sum = vec4(0.0);
    float total = 0.0;
    int _1834;
    for (int i = 0; i < 8; i++)
    {
        vec3 delta = vec3(float(i & 1), float((i >> 1) & 1), float(i >> 2));
        vec3 coord = corner + delta;
        vec3 direction = pos - coord;
        vec3 d = abs(direction);
        bool _1825 = d.x >= d.y;
        bool _1833;
        if (_1825)
        {
            _1833 = d.x >= d.z;
        }
        else
        {
            _1833 = _1825;
        }
        if (_1833)
        {
            _1834 = 0;
        }
        else
        {
            _1834 = (d.y >= d.z) ? 1 : 2;
        }
        int axis = _1834;
        int face = (2 * axis) + int(direction[axis] < 0.0);
        vec2 uv = vec2(direction[(axis + 1) % 3], direction[(axis + 2) % 3]) / vec2(max(d[axis], 9.9999999747524270787835121154785e-07));
        ivec2 bin = ivec2(clamp((uv + vec2(1.0)) * 1.5, vec2(0.0), vec2(2.0)));
        int k = int(coord.x + (frame.probeGrid.x * (coord.y + (frame.probeGrid.y * coord.z))));
        ivec2 base = ivec2(k & 63, k >> 6) * ivec2(8);
        int cell = ((8 + (face * 9)) + bin.x) + (bin.y * 3);
        vec2 moments = texelFetch(uProbes, base + ivec2(cell & 7, cell >> 3), 0).xy * 2.0;
        float dist = length(direction);
        float diff = max((dist - moments.x) - 0.039999999105930328369140625, 0.0);
        float variance = (moments.y * moments.y) + 0.00039999998989515006542205810546875;
        float visibility = variance / (variance + (diff * diff));
        vec3 tri = mix(vec3(1.0) - f, f, delta);
        float wrap = clamp(0.5 - ((0.5 * dot(direction, Ng)) / max(dist, 9.9999997473787516355514526367188e-06)), 0.0, 1.0);
        float weight = (((((tri.x * tri.y) * tri.z) * (0.0199999995529651641845703125 + (wrap * wrap))) * visibility) * visibility) * visibility;
        ivec2 param = base;
        int param_1 = int(N.x < 0.0);
        vec4 cx = probeColor(param, param_1);
        ivec2 param_2 = base;
        int param_3 = (N.y < 0.0) ? 3 : 2;
        vec4 cy = probeColor(param_2, param_3);
        ivec2 param_4 = base;
        int param_5 = (N.z < 0.0) ? 5 : 4;
        vec4 cz = probeColor(param_4, param_5);
        sum += ((((cx * n2.x) + (cy * n2.y)) + (cz * n2.z)) * weight);
        total += weight;
    }
    vec4 c = sum / vec4(max(total, 9.9999997473787516355514526367188e-05));
    vec3 diffuse = (ambient * c.w) + (c.xyz * frame.probeGrid.w);
    return mix(ambient, diffuse, vec3(fade * smoothstep(0.0, 0.004999999888241291046142578125, total)));
}

vec3 displayToHdr(vec3 y)
{
    vec3 _298;
    if (acesToneMap())
    {
        vec3 param = min(y, vec3(1.0));
        _298 = inverseAces(param);
    }
    else
    {
        _298 = y;
    }
    return _298;
}

vec3 acesFilm(vec3 x)
{
    return clamp((x * ((x * 2.5099999904632568359375) + vec3(0.02999999932944774627685546875))) / ((x * ((x * 2.4300000667572021484375) + vec3(0.589999973773956298828125))) + vec3(0.14000000059604644775390625)), vec3(0.0), vec3(1.0));
}

vec3 linearToSrgb(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(0.4545454680919647216796875));
}

void main()
{
    uint flags = uint(obj.material.w + 0.5);
    vec4 base = obj.baseColor;
    if ((flags & 32u) != 0u)
    {
        base *= vColor;
    }
    if ((flags & 2u) != 0u)
    {
        vec4 t = texture(uBaseColor, vUV);
        vec3 param = t.xyz;
        base *= vec4(srgbToLinear(param), t.w);
    }
    bool _3621 = (flags & 128u) != 0u;
    bool _3629;
    if (_3621)
    {
        _3629 = base.w < obj.material.z;
    }
    else
    {
        _3629 = _3621;
    }
    if (_3629)
    {
        discard;
    }
    vec3 toCamera = frame.cameraPos.xyz - vWorldPos;
    float viewDistance = length(toCamera);
    vec3 color;
    if ((flags & 1u) != 0u)
    {
        color = base.xyz;
    }
    else
    {
        vec3 _3657;
        if (frame.reflectionProjection.z > 0.5)
        {
            _3657 = normalize(vec3(frame.view[0].z, frame.view[1].z, frame.view[2].z));
        }
        else
        {
            _3657 = toCamera / vec3(max(viewDistance, 9.9999997473787516355514526367188e-06));
        }
        vec3 V = _3657;
        vec3 N = normalize(vNormal);
        bool _3682 = (flags & 512u) != 0u;
        bool _3689;
        if (_3682)
        {
            _3689 = !gl_FrontFacing;
        }
        else
        {
            _3689 = _3682;
        }
        if (_3689)
        {
            N = -N;
        }
        vec3 Ng = N;
        bool _3698 = (flags & 4u) != 0u;
        bool _3709;
        if (_3698)
        {
            _3709 = dot(vTangent.xyz, vTangent.xyz) > 9.9999999392252902907785028219223e-09;
        }
        else
        {
            _3709 = _3698;
        }
        if (_3709)
        {
            vec3 T = normalize(vTangent.xyz - (N * dot(N, vTangent.xyz)));
            vec3 B = cross(N, T) * ((vTangent.w < 0.0) ? (-1.0) : 1.0);
            vec3 tn = (texture(uNormalMap, vUV).xyz * 2.0) - vec3(1.0);
            vec3 _3744 = tn;
            vec2 _3746 = _3744.xy * obj.emissive.w;
            tn.x = _3746.x;
            tn.y = _3746.y;
            N = normalize(((T * tn.x) + (B * tn.y)) + (N * tn.z));
        }
        float metallic = clamp(obj.material.x, 0.0, 1.0);
        float roughness = clamp(obj.material.y, 0.039999999105930328369140625, 1.0);
        if ((flags & 8u) != 0u)
        {
            vec4 mr = texture(uMetallicRoughness, vUV);
            roughness = clamp(roughness * mr.y, 0.039999999105930328369140625, 1.0);
            metallic = clamp(metallic * mr.z, 0.0, 1.0);
        }
        if (obj.water.x > 0.0)
        {
            vec3 param_1 = N;
            vec3 param_2 = vWorldPos;
            vec4 param_3 = obj.water;
            float param_4 = frame.cameraPos.w;
            float param_5 = roughness;
            vec3 _3812 = waterNormal(param_1, param_2, param_3, param_4, param_5);
            roughness = param_5;
            N = _3812;
        }
        float alpha = roughness * roughness;
        vec3 diffuseColor = base.xyz * (1.0 - metallic);
        vec3 f0 = mix(vec3((obj.water.x > 0.0) ? 0.02040000073611736297607421875 : 0.039999999105930328369140625), base.xyz, vec3(metallic));
        float NoV = max(dot(N, V), 9.9999997473787516355514526367188e-05);
        Surface s;
        s.P = vWorldPos;
        s.N = N;
        s.Ng = Ng;
        s.V = V;
        s.f0 = f0;
        s.diffuseColor = diffuseColor;
        s.alpha = alpha;
        s.NoV = NoV;
        bool _3861 = (flags & 64u) != 0u;
        bool _3867;
        if (_3861)
        {
            _3867 = frame.shadowParams.x > 0.5;
        }
        else
        {
            _3867 = _3861;
        }
        s.receive = _3867;
        bool _3871 = (flags & 64u) != 0u;
        bool _3877;
        if (_3871)
        {
            _3877 = frame.localShadowParams.x > 0.5;
        }
        else
        {
            _3877 = _3871;
        }
        s.receiveLocal = _3877;
        vec3 lit = vec3(0.0);
        int count = int(frame.fogParams.w + 0.5);
        Light3D param_6;
        for (int i = 0; i < 16; i++)
        {
            if (i >= count)
            {
                break;
            }
            param_6.position = frame.lights[i].position;
            param_6.direction = frame.lights[i].direction;
            param_6.color = frame.lights[i].color;
            param_6.spot = frame.lights[i].spot;
            Surface param_7 = s;
            lit += shadeLight(param_6, param_7);
        }
        Surface param_8 = s;
        lit += clusteredLights(param_8);
        float param_9 = NoV;
        float param_10 = roughness;
        vec2 ab = envBRDFApprox(param_9, param_10);
        vec3 R = reflect(-V, N);
        vec3 diffuseAO = vec3(1.0);
        float specularAO = 1.0;
        bool _3939 = frame.occlusionParams.x > 0.5;
        bool _3945;
        if (_3939)
        {
            _3945 = (flags & 384u) == 0u;
        }
        else
        {
            _3945 = _3939;
        }
        if (_3945)
        {
            float visibility = texture(uOcclusion, (gl_FragCoord.xy + vec2(frame.occlusionParams.w)) * frame.occlusionParams.yz).x;
            float param_11 = visibility;
            vec3 param_12 = base.xyz;
            diffuseAO = occlusionMultiBounce(param_11, param_12);
            float param_13 = NoV;
            float param_14 = visibility;
            float param_15 = alpha;
            specularAO = specularOcclusion(param_13, param_14, param_15);
        }
        vec3 param_16 = R;
        float param_17 = roughness;
        vec3 reflected = ambientSpecular(param_16, param_17) * specularAO;
        if (frame.reflectionParams.x > 0.5)
        {
            vec3 param_18 = vWorldPos;
            vec3 param_19 = R;
            vec3 param_20 = Ng;
            float param_21 = roughness;
            vec2 param_22 = gl_FragCoord.xy;
            vec4 ssr = screenReflection(param_18, param_19, param_20, param_21, param_22);
            reflected = mix(reflected, ssr.xyz, vec3(ssr.w));
        }
        vec3 param_23 = N;
        vec3 ambient = ambientDiffuse(param_23);
        if (frame.probeOrigin.w > 0.0)
        {
            vec3 param_24 = vWorldPos;
            vec3 param_25 = N;
            vec3 param_26 = Ng;
            vec3 param_27 = ambient;
            ambient = probeDiffuse(param_24, param_25, param_26, param_27);
        }
        lit += (((diffuseColor * ambient) * diffuseAO) + (reflected * ((f0 * ab.x) + vec3(ab.y))));
        color = lit;
    }
    vec3 emissive = obj.emissive.xyz;
    if ((flags & 16u) != 0u)
    {
        vec3 param_28 = texture(uEmissive, vUV).xyz;
        emissive *= srgbToLinear(param_28);
    }
    color += emissive;
    if (frame.fogColor.w > 0.5)
    {
        float _4077;
        if (frame.fogParams.z > 0.0)
        {
            _4077 = 1.0 - exp((-frame.fogParams.z) * viewDistance);
        }
        else
        {
            _4077 = clamp((viewDistance - frame.fogParams.x) / max(frame.fogParams.y - frame.fogParams.x, 9.9999997473787516355514526367188e-05), 0.0, 1.0);
        }
        float f = _4077;
        vec3 fogColor = frame.fogColor.xyz;
        if (frame.fogColor.w > 1.5)
        {
            vec3 d = (-toCamera) / vec3(max(viewDistance, 9.9999997473787516355514526367188e-06));
            d.y = max(d.y, 0.02500000037252902984619140625);
            vec3 param_29 = normalize(d);
            vec3 param_30 = panoramaDir(param_29);
            vec3 param_31 = textureLod(uEnvironment, panoramaUV(param_30), 0.0).xyz;
            fogColor = displayToScene(param_31);
        }
        color = mix(color, fogColor, vec3(f));
    }
    if (hdrOutput())
    {
        if ((flags & 1u) == 0u)
        {
            color *= frame.ambientSky.w;
        }
        else
        {
            vec3 param_32 = color;
            color = displayToHdr(param_32);
        }
    }
    else
    {
        if ((flags & 1u) == 0u)
        {
            color *= frame.ambientSky.w;
            if (acesToneMap())
            {
                vec3 param_33 = color;
                color = acesFilm(param_33);
            }
        }
        vec3 param_34 = color;
        color = linearToSrgb(param_34);
    }
    float _4178;
    if ((flags & 256u) != 0u)
    {
        _4178 = clamp(base.w, 0.0, 1.0);
    }
    else
    {
        _4178 = 1.0;
    }
    float a = _4178;
    outColor = vec4(color * a, a);
}

)GLSL";

static const char* const kMesh3DInstancedVertGL = R"GLSL(
#version 330
#ifdef GL_ARB_shader_draw_parameters
#extension GL_ARB_shader_draw_parameters : enable
#endif

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

struct Object3DData
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Instances3D
{
    Object3DData items[64];
} instances;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aTangent;
#ifdef GL_ARB_shader_draw_parameters
#define SPIRV_Cross_BaseInstance gl_BaseInstanceARB
#else
uniform int SPIRV_Cross_BaseInstance;
#endif
out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vTangent;
out vec2 vUV;
layout(location = 2) in vec2 aUV;
out vec4 vColor;
layout(location = 4) in vec4 aColor;
flat out int vInstance;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    vec4 world = instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].model * vec4(position, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].normalMatrix[0].xyz, instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].normalMatrix[1].xyz, instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].normalMatrix[2].xyz) * normal;
    vTangent = vec4(mat3(instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].model[0].xyz, instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].model[1].xyz, instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].model[2].xyz) * tangent, aTangent.w);
    vUV = (aUV * instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].uvTransform.xy) + instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].uvTransform.zw;
    vColor = aColor;
    vInstance = (gl_InstanceID + SPIRV_Cross_BaseInstance);
    vec4 param = frame.viewProj * world;
    vec4 _167 = toClip(param);
    gl_Position = _167;
}

)GLSL";

static const char* const kMesh3DInstancedFragGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

struct Surface
{
    vec3 P;
    vec3 N;
    vec3 Ng;
    vec3 V;
    vec3 f0;
    vec3 diffuseColor;
    float alpha;
    float NoV;
    bool receive;
    bool receiveLocal;
};

struct Object3DData
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Lights3D
{
    vec4 info;
    uvec4 bins[16];
    uvec4 tiles[384];
    Light3D items[128];
} clustered;

layout(std140) uniform Instances3D
{
    Object3DData items[64];
} instances;

uniform sampler2DShadow uShadowMap;
uniform sampler2DShadow uLocalShadowMap;
uniform sampler2D uProbes;
uniform sampler2D uEnvironment;
uniform sampler2D uReflectionDepth;
uniform sampler2D uReflection;
uniform sampler2D uBaseColor;
uniform sampler2D uNormalMap;
uniform sampler2D uMetallicRoughness;
uniform sampler2D uOcclusion;
uniform sampler2D uEmissive;

flat in int vInstance;
in vec4 vColor;
in vec2 vUV;
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vTangent;
layout(location = 0) out vec4 outColor;

vec3 srgbToLinear(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(2.2000000476837158203125));
}

vec3 waterNormal(vec3 N, vec3 P, vec4 water, float time, inout float roughness)
{
    vec4 ratios = vec4(1.0, 1.87000000476837158203125, 3.9100000858306884765625, 8.93000030517578125);
    vec4 dx = vec4(1.0, 0.7990000247955322265625, 0.448000013828277587890625, -0.884000003337860107421875);
    vec4 dz = vec4(0.0, 0.601000010967254638671875, -0.893999993801116943359375, 0.46700000762939453125);
    vec4 axisX = (dx * water.y) - (dz * water.z);
    vec4 axisZ = (dx * water.z) + (dz * water.y);
    vec4 _distance = ((axisX * P.x) + (axisZ * P.z)) * ratios;
    vec4 rate = round(sqrt(ratios) * (water.w * 572.95782470703125)) * 0.001745329238474369049072265625;
    vec4 phase = (_distance - (rate * time)) + vec4(0.0, 1.83000004291534423828125, 3.9200000762939453125, 0.569999992847442626953125);
    vec4 footprint = abs(dFdx(_distance)) + abs(dFdy(_distance));
    vec4 keep = vec4(1.0) - smoothstep(vec4(0.64999997615814208984375), vec4(3.150000095367431640625), footprint);
    vec4 strength = vec4(1.0, 0.62999999523162841796875, 0.4199999868869781494140625, 0.23000000417232513427734375) * water.x;
    vec4 slope = ((cos(phase) * strength) * keep) / vec4(max(length(water.yz), 9.9999997473787516355514526367188e-05));
    vec3 gradient = vec3(dot(slope, axisX), 0.0, dot(slope, axisZ));
    float variance = 0.5 * dot(strength * strength, vec4(1.0) - (keep * keep));
    float alpha = roughness * roughness;
    roughness = min(1.0, sqrt(sqrt((alpha * alpha) + variance)));
    return normalize(N - (gradient - (N * dot(N, gradient))));
}

float shadowFactor(vec3 worldPos, vec3 N)
{
    vec4 sc = frame.shadowMatrix * vec4(worldPos + (N * frame.shadowParams.w), 1.0);
    vec3 ndc = sc.xyz / vec3(sc.w);
    vec2 uv = (ndc.xy * 0.5) + vec2(0.5);
    float depth = ((ndc.z * 0.5) + 0.5) - frame.shadowParams.y;
    bool _503 = uv.x < 0.0;
    bool _510;
    if (!_503)
    {
        _510 = uv.x > 1.0;
    }
    else
    {
        _510 = _503;
    }
    bool _517;
    if (!_510)
    {
        _517 = uv.y < 0.0;
    }
    else
    {
        _517 = _510;
    }
    bool _524;
    if (!_517)
    {
        _524 = uv.y > 1.0;
    }
    else
    {
        _524 = _517;
    }
    if (_524 || (depth >= 1.0))
    {
        return 1.0;
    }
    float texel = frame.shadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            vec3 _570 = vec3(uv + (vec2(float(x), float(y)) * texel), depth);
            sum += texture(uShadowMap, vec3(_570.xy, _570.z));
        }
    }
    return sum / 9.0;
}

float cascadeTap(vec2 baseUV, vec2 offset, float depth, vec4 rect)
{
    vec2 uv = clamp(baseUV + (offset * frame.shadowParams.z), rect.xy, rect.zw);
    vec3 _601 = vec3(uv, depth);
    return texture(uShadowMap, vec3(_601.xy, _601.z));
}

float filteredShadow(vec2 uv, float depth, vec4 rect, int taps)
{
    float texel = frame.shadowParams.z;
    vec2 tc = uv / vec2(texel);
    vec2 base = floor(tc + vec2(0.5));
    float s = (tc.x + 0.5) - base.x;
    float t = (tc.y + 0.5) - base.y;
    vec2 baseUV = (base - vec2(0.5)) * texel;
    float sum = 0.0;
    if (taps <= 3)
    {
        vec2 uw = vec2(3.0 - (2.0 * s), 1.0 + (2.0 * s));
        vec2 u = vec2(((2.0 - s) / uw.x) - 1.0, (s / uw.y) + 1.0);
        vec2 vw = vec2(3.0 - (2.0 * t), 1.0 + (2.0 * t));
        vec2 v = vec2(((2.0 - t) / vw.x) - 1.0, (t / vw.y) + 1.0);
        for (int j = 0; j < 2; j++)
        {
            for (int i = 0; i < 2; i++)
            {
                vec2 param = baseUV;
                vec2 param_1 = vec2(u[i], v[j]);
                float param_2 = depth;
                vec4 param_3 = rect;
                sum += ((uw[i] * vw[j]) * cascadeTap(param, param_1, param_2, param_3));
            }
        }
        return sum * 0.0625;
    }
    if (taps <= 5)
    {
        vec3 uw_1 = vec3(4.0 - (3.0 * s), 7.0, 1.0 + (3.0 * s));
        vec3 u_1 = vec3(((3.0 - (2.0 * s)) / uw_1.x) - 2.0, (3.0 + s) / uw_1.y, (s / uw_1.z) + 2.0);
        vec3 vw_1 = vec3(4.0 - (3.0 * t), 7.0, 1.0 + (3.0 * t));
        vec3 v_1 = vec3(((3.0 - (2.0 * t)) / vw_1.x) - 2.0, (3.0 + t) / vw_1.y, (t / vw_1.z) + 2.0);
        for (int j_1 = 0; j_1 < 3; j_1++)
        {
            for (int i_1 = 0; i_1 < 3; i_1++)
            {
                vec2 param_4 = baseUV;
                vec2 param_5 = vec2(u_1[i_1], v_1[j_1]);
                float param_6 = depth;
                vec4 param_7 = rect;
                sum += ((uw_1[i_1] * vw_1[j_1]) * cascadeTap(param_4, param_5, param_6, param_7));
            }
        }
        return sum * 0.0069444444961845874786376953125;
    }
    vec4 uw_2 = vec4((5.0 * s) - 6.0, (11.0 * s) - 28.0, -((11.0 * s) + 17.0), -((5.0 * s) + 1.0));
    vec4 u_2 = vec4((((4.0 * s) - 5.0) / uw_2.x) - 3.0, (((4.0 * s) - 16.0) / uw_2.y) - 1.0, ((-((7.0 * s) + 5.0)) / uw_2.z) + 1.0, ((-s) / uw_2.w) + 3.0);
    vec4 vw_2 = vec4((5.0 * t) - 6.0, (11.0 * t) - 28.0, -((11.0 * t) + 17.0), -((5.0 * t) + 1.0));
    vec4 v_2 = vec4((((4.0 * t) - 5.0) / vw_2.x) - 3.0, (((4.0 * t) - 16.0) / vw_2.y) - 1.0, ((-((7.0 * t) + 5.0)) / vw_2.z) + 1.0, ((-t) / vw_2.w) + 3.0);
    for (int j_2 = 0; j_2 < 4; j_2++)
    {
        for (int i_2 = 0; i_2 < 4; i_2++)
        {
            vec2 param_8 = baseUV;
            vec2 param_9 = vec2(u_2[i_2], v_2[j_2]);
            float param_10 = depth;
            vec4 param_11 = rect;
            sum += ((uw_2[i_2] * vw_2[j_2]) * cascadeTap(param_8, param_9, param_10, param_11));
        }
    }
    return sum * 0.000369822490029036998748779296875;
}

float cascadeShadow(int c, vec3 worldPos, vec3 N)
{
    vec4 texel = frame.cascadeTexel[c];
    vec4 sc = frame.cascadeMatrix[c] * vec4(worldPos + (N * texel.x), 1.0);
    vec3 p = sc.xyz / vec3(sc.w);
    float size = frame.cascadeParams.w;
    bool _1028 = p.z >= 1.0;
    bool _1039;
    if (!_1028)
    {
        _1039 = any(lessThan(p.xy, texel.zw));
    }
    else
    {
        _1039 = _1028;
    }
    bool _1052;
    if (!_1039)
    {
        _1052 = any(greaterThan(p.xy, texel.zw + vec2(size)));
    }
    else
    {
        _1052 = _1039;
    }
    if (_1052)
    {
        return 1.0;
    }
    float margin = frame.shadowParams.z * 0.5;
    vec4 rect = vec4(texel.zw + vec2(margin), (texel.zw + vec2(size)) - vec2(margin));
    vec2 param = p.xy;
    float param_1 = p.z - texel.y;
    vec4 param_2 = rect;
    int param_3 = int(frame.cascadeParams.z + 0.5);
    return filteredShadow(param, param_1, param_2, param_3);
}

float sunShadow(vec3 worldPos, vec3 N)
{
    int count = int(frame.cascadeParams.x + 0.5);
    if (count <= 0)
    {
        vec3 param = worldPos;
        vec3 param_1 = N;
        return shadowFactor(param, param_1);
    }
    float depth = -(frame.view * vec4(worldPos, 1.0)).z;
    if (depth >= frame.cascadeSplits[count - 1])
    {
        return 1.0;
    }
    int c = 0;
    for (;;)
    {
        bool _1143 = c < (count - 1);
        bool _1151;
        if (_1143)
        {
            _1151 = depth > frame.cascadeSplits[c];
        }
        else
        {
            _1151 = _1143;
        }
        if (_1151)
        {
            c++;
            continue;
        }
        else
        {
            break;
        }
    }
    int param_2 = c;
    vec3 param_3 = worldPos;
    vec3 param_4 = N;
    float shadow = cascadeShadow(param_2, param_3, param_4);
    float end = frame.cascadeSplits[c];
    float _1169;
    if (c > 0)
    {
        _1169 = frame.cascadeSplits[c - 1];
    }
    else
    {
        _1169 = 0.0;
    }
    float begin = _1169;
    float band = max((end - begin) * frame.cascadeParams.y, 9.9999997473787516355514526367188e-05);
    float t = (end - depth) / band;
    if (t < 1.0)
    {
        float _1202;
        if ((c + 1) < count)
        {
            int param_5 = c + 1;
            vec3 param_6 = worldPos;
            vec3 param_7 = N;
            _1202 = cascadeShadow(param_5, param_6, param_7);
        }
        else
        {
            _1202 = 1.0;
        }
        float next = _1202;
        shadow = mix(next, shadow, clamp(t, 0.0, 1.0));
    }
    return shadow;
}

int cubeFace(vec3 d)
{
    vec3 a = abs(d);
    bool _1419 = a.x >= a.y;
    bool _1427;
    if (_1419)
    {
        _1427 = a.x >= a.z;
    }
    else
    {
        _1427 = _1419;
    }
    if (_1427)
    {
        return (d.x > 0.0) ? 0 : 1;
    }
    if (a.y >= a.z)
    {
        return (d.y > 0.0) ? 2 : 3;
    }
    return (d.z > 0.0) ? 4 : 5;
}

float localShadowFactor(int tile, vec3 worldPos, vec3 N, vec3 L, float dist, float texelPerMeter)
{
    float texelWorld = dist * texelPerMeter;
    vec3 p = (worldPos + (N * (texelWorld * 1.5))) + (L * (texelWorld + (dist * frame.localShadowParams.y)));
    vec4 sc = frame.localShadowMatrix[tile] * vec4(p, 1.0);
    if (sc.w <= 9.9999999747524270787835121154785e-07)
    {
        return 1.0;
    }
    vec3 c = sc.xyz / vec3(sc.w);
    bool _1323 = c.z <= 0.0;
    bool _1330;
    if (!_1323)
    {
        _1330 = c.z >= 1.0;
    }
    else
    {
        _1330 = _1323;
    }
    if (_1330)
    {
        return 1.0;
    }
    vec4 r = frame.localShadowRect[tile];
    bool _1344 = any(lessThan(c.xy, r.xy));
    bool _1354;
    if (!_1344)
    {
        _1354 = any(greaterThan(c.xy, r.zw));
    }
    else
    {
        _1354 = _1344;
    }
    if (_1354)
    {
        return 1.0;
    }
    float texel = frame.localShadowParams.z;
    float sum = 0.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            vec3 _1399 = vec3(clamp(c.xy + (vec2(float(x), float(y)) * texel), r.xy, r.zw), c.z);
            sum += texture(uLocalShadowMap, vec3(_1399.xy, _1399.z));
        }
    }
    return sum / 9.0;
}

vec3 fresnelSchlick(vec3 f0, float VoH)
{
    float f = pow(1.0 - VoH, 5.0);
    return f0 + ((vec3(1.0) - f0) * f);
}

float distributionGGX(float NoH, float a)
{
    float a2 = a * a;
    float f = (((NoH * a2) - NoH) * NoH) + 1.0;
    return a2 / ((3.1415927410125732421875 * f) * f);
}

float visibilitySmithGGX(float NoV, float NoL, float a)
{
    float a2 = a * a;
    float ggxL = NoV * sqrt(((((-NoL) * a2) + NoL) * NoL) + a2);
    float ggxV = NoL * sqrt(((((-NoV) * a2) + NoV) * NoV) + a2);
    return 0.5 / max(ggxV + ggxL, 9.9999997473787516355514526367188e-06);
}

vec3 shadeLight(Light3D l, Surface s)
{
    int type = int(l.position.w + 0.5);
    float attenuation = 1.0;
    float dist = 0.0;
    vec3 L;
    if (type == 0)
    {
        L = -normalize(l.direction.xyz);
    }
    else
    {
        vec3 d = l.position.xyz - s.P;
        dist = length(d);
        L = d / vec3(max(dist, 9.9999997473787516355514526367188e-05));
        float x = clamp(dist / max(l.direction.w, 9.9999997473787516355514526367188e-05), 0.0, 1.0);
        float window = 1.0 - (x * x);
        attenuation = window * window;
        if (type == 2)
        {
            attenuation *= smoothstep(l.spot.y, l.spot.x, dot(-L, normalize(l.direction.xyz)));
        }
    }
    float NoL = dot(s.N, L);
    if ((NoL <= 0.0) || (attenuation <= 0.0))
    {
        return vec3(0.0);
    }
    bool _3237;
    if (s.receive)
    {
        _3237 = l.color.w > 0.5;
    }
    else
    {
        _3237 = s.receive;
    }
    bool _3243;
    if (_3237)
    {
        _3243 = l.color.w < 1.5;
    }
    else
    {
        _3243 = _3237;
    }
    if (_3243)
    {
        vec3 param = s.P;
        vec3 param_1 = s.Ng;
        attenuation *= sunShadow(param, param_1);
    }
    bool _3262;
    if (s.receiveLocal)
    {
        _3262 = l.color.w > 1.5;
    }
    else
    {
        _3262 = s.receiveLocal;
    }
    if (_3262 && (type != 0))
    {
        int _3276;
        if (type == 1)
        {
            vec3 param_2 = -L;
            _3276 = cubeFace(param_2);
        }
        else
        {
            _3276 = 0;
        }
        int tile = (int(l.color.w + 0.5) - 2) + _3276;
        if (tile < 16)
        {
            int param_3 = tile;
            vec3 param_4 = s.P;
            vec3 param_5 = s.Ng;
            vec3 param_6 = L;
            float param_7 = dist;
            float param_8 = l.spot.z;
            attenuation *= localShadowFactor(param_3, param_4, param_5, param_6, param_7, param_8);
        }
    }
    if (attenuation <= 0.0)
    {
        return vec3(0.0);
    }
    vec3 H = normalize(L + s.V);
    float NoH = max(dot(s.N, H), 0.0);
    float VoH = max(dot(s.V, H), 0.0);
    vec3 param_9 = s.f0;
    float param_10 = VoH;
    vec3 F = fresnelSchlick(param_9, param_10);
    float param_11 = NoH;
    float param_12 = s.alpha;
    float param_13 = s.NoV;
    float param_14 = NoL;
    float param_15 = s.alpha;
    vec3 specular = F * ((distributionGGX(param_11, param_12) * visibilitySmithGGX(param_13, param_14, param_15)) * 3.1415927410125732421875);
    vec3 diffuse = (vec3(1.0) - F) * s.diffuseColor;
    return ((diffuse + specular) * l.color.xyz) * (attenuation * NoL);
}

vec3 clusteredLights(Surface s)
{
    vec3 sum = vec3(0.0);
    if (clustered.info.x < 0.5)
    {
        return sum;
    }
    vec4 clip = frame.viewProj * vec4(s.P, 1.0);
    vec2 ndc = clip.xy / vec2(max(clip.w, 9.9999999747524270787835121154785e-07));
    ivec2 tile = clamp(ivec2(floor(((ndc * 0.5) + vec2(0.5)) * vec2(24.0, 16.0))), ivec2(0), ivec2(23, 15));
    float depth = -(frame.view * vec4(s.P, 1.0)).z;
    int bin = clamp(int(floor((log2(max(depth, 9.9999999747524270787835121154785e-07)) * clustered.info.z) + clustered.info.w)), 0, 63);
    uint range = clustered.bins[bin >> 2][bin & 3];
    uint first = range & 65535u;
    uint last = range >> uint(16);
    if (first > last)
    {
        return sum;
    }
    uvec4 mask = clustered.tiles[(tile.y * 24) + tile.x];
    uint _3487 = first >> uint(5);
    Light3D param;
    for (uint w = _3487; w <= (last >> uint(5)); w++)
    {
        uint bits = mask[w];
        if (w == (first >> uint(5)))
        {
            bits &= (4294967295u << (first & 31u));
        }
        if (w == (last >> uint(5)))
        {
            bits &= (4294967295u >> (31u - (last & 31u)));
        }
        while (bits != 0u)
        {
            uint low = bits & ((~bits) + 1u);
            bits ^= low;
            int _3550 = (int(w) * 32) + int(log2(float(low)) + 0.5);
            param.position = clustered.items[_3550].position;
            param.direction = clustered.items[_3550].direction;
            param.color = clustered.items[_3550].color;
            param.spot = clustered.items[_3550].spot;
            Surface param_1 = s;
            sum += shadeLight(param, param_1);
        }
    }
    return sum;
}

vec2 envBRDFApprox(float NoV, float roughness)
{
    vec4 r = (vec4(-1.0, -0.0274999998509883880615234375, -0.572000026702880859375, 0.02199999988079071044921875) * roughness) + vec4(1.0, 0.0425000004470348358154296875, 1.03999996185302734375, -0.039999999105930328369140625);
    float a004 = (min(r.x * r.x, exp2((-9.27999973297119140625) * NoV)) * r.x) + r.y;
    return (vec2(-1.03999996185302734375, 1.03999996185302734375) * a004) + r.zw;
}

vec3 occlusionMultiBounce(float visibility, vec3 albedo)
{
    vec3 a = (albedo * 2.040400028228759765625) - vec3(0.3323999941349029541015625);
    vec3 b = (albedo * (-4.79510021209716796875)) + vec3(0.6417000293731689453125);
    vec3 c = (albedo * 2.755199909210205078125) + vec3(0.69029998779296875);
    return max(vec3(visibility), ((((a * visibility) + b) * visibility) + c) * visibility);
}

float specularOcclusion(float NoV, float visibility, float alpha)
{
    return clamp((pow(NoV + visibility, exp2(((-16.0) * alpha) - 1.0)) - 1.0) + visibility, 0.0, 1.0);
}

vec3 hemisphere(vec3 dir)
{
    return mix(frame.ambientGround.xyz, frame.ambientSky.xyz, vec3(clamp((dir.y * 0.5) + 0.5, 0.0, 1.0)));
}

vec3 panoramaDir(vec3 d)
{
    return vec3((frame.envRotation.x * d.x) - (frame.envRotation.y * d.z), d.y, (frame.envRotation.y * d.x) + (frame.envRotation.x * d.z));
}

vec2 panoramaUV(vec3 r)
{
    return vec2((atan(r.x, -r.z) * 0.15915493667125701904296875) + 0.5, 1.0 - (acos(clamp(r.y, -1.0, 1.0)) / 3.1415927410125732421875));
}

bool hdrOutput()
{
    return frame.ambientGround.w > 1.5;
}

bool acesToneMap()
{
    return (frame.ambientGround.w - (hdrOutput() ? 2.0 : 0.0)) > 0.5;
}

vec3 inverseAces(vec3 y)
{
    vec3 a = (y * 2.4300000667572021484375) - vec3(2.5099999904632568359375);
    vec3 b = (y * 0.589999973773956298828125) - vec3(0.02999999932944774627685546875);
    return ((-b) - sqrt(max((b * b) - ((a * 4.0) * (y * 0.14000000059604644775390625)), vec3(0.0)))) / (a * 2.0);
}

vec3 displayToScene(vec3 c)
{
    vec3 param = c;
    vec3 y = min(srgbToLinear(param), vec3(1.0));
    if (acesToneMap())
    {
        vec3 param_1 = y;
        y = inverseAces(param_1);
    }
    return y / vec3(frame.ambientSky.w);
}

vec3 skyGradient(vec3 d)
{
    vec3 _1502;
    if (d.y >= 0.0)
    {
        _1502 = mix(frame.skyHorizon.xyz, frame.skyTop.xyz, vec3(pow(clamp(d.y, 0.0, 1.0), 0.60000002384185791015625)));
    }
    else
    {
        _1502 = mix(frame.skyHorizon.xyz, frame.skyGround.xyz, vec3(pow(clamp(-d.y, 0.0, 1.0), 0.4000000059604644775390625)));
    }
    return _1502;
}

vec3 skyHemisphere(vec3 d)
{
    return mix(frame.skyGround.xyz, mix(frame.skyHorizon.xyz, frame.skyTop.xyz, vec3(0.5)), vec3(clamp((d.y * 0.5) + 0.5, 0.0, 1.0)));
}

vec3 ambientSpecular(vec3 R, float roughness)
{
    int mode = int(frame.envParams.x + 0.5);
    if (mode == 0)
    {
        vec3 param = R;
        return hemisphere(param);
    }
    if (mode >= 2)
    {
        vec3 param_1 = R;
        vec3 param_2 = panoramaDir(param_1);
        vec3 c = textureLod(uEnvironment, panoramaUV(param_2), roughness * frame.envParams.y).xyz;
        if (mode == 3)
        {
            vec3 param_3 = c;
            return displayToScene(param_3) * frame.envParams.z;
        }
        vec3 param_4 = c * frame.envRotation.z;
        return srgbToLinear(param_4) * frame.envParams.z;
    }
    vec3 param_5 = R;
    vec3 param_6 = R;
    return mix(skyGradient(param_5), skyHemisphere(param_6), vec3(roughness)) * frame.envParams.z;
}

float reflectionDistance(float depth)
{
    float z = (depth * 2.0) - 1.0;
    vec4 p = frame.reflectionProjection;
    float _2300;
    if (p.z > 0.5)
    {
        _2300 = (p.y - z) / p.x;
    }
    else
    {
        _2300 = p.y / (z + p.x);
    }
    return _2300;
}

float reflectionScene(vec2 s)
{
    float depth = textureLod(uReflectionDepth, s * frame.reflectionTarget.zw, 0.0).x;
    float _2334;
    if (depth >= 1.0)
    {
        _2334 = 1000000015047466219876688855040.0;
    }
    else
    {
        float param = depth;
        _2334 = reflectionDistance(param);
    }
    return _2334;
}

vec4 screenReflection(vec3 P, vec3 R, vec3 Ng, float roughness, vec2 fragCoord)
{
    vec4 rp = frame.reflectionParams;
    float fade = 1.0 - smoothstep(rp.w * 0.699999988079071044921875, rp.w, roughness);
    fade *= smoothstep(0.0, 0.0199999995529651641845703125, dot(R, Ng));
    if (fade <= 0.0)
    {
        return vec4(0.0);
    }
    float rayLength = rp.y;
    vec3 Pe = P + (R * rayLength);
    vec4 c0 = frame.viewProj * vec4(P, 1.0);
    vec4 c1 = frame.viewProj * vec4(Pe, 1.0);
    float e0 = c0.z + c0.w;
    float e1 = c1.z + c1.w;
    float kept = 1.0;
    if (e1 < 0.0)
    {
        kept = (0.999000012874603271484375 * e0) / max(e0 - e1, 9.9999999600419720025001879548654e-13);
        c1 = mix(c0, c1, vec4(kept));
        Pe = P + (R * (rayLength * kept));
    }
    bool _2437 = c0.w <= 0.0;
    bool _2444;
    if (!_2437)
    {
        _2444 = c1.w <= 0.0;
    }
    else
    {
        _2444 = _2437;
    }
    if (_2444)
    {
        return vec4(0.0);
    }
    vec2 size = frame.reflectionTarget.xy;
    vec2 s0 = (((c0.xy / vec2(c0.w)) * 0.5) + vec2(0.5)) * size;
    vec2 s1 = (((c1.xy / vec2(c1.w)) * 0.5) + vec2(0.5)) * size;
    float z0 = c0.z / c0.w;
    float z1 = c1.z / c1.w;
    vec4 q0 = (frame.previousViewProj * vec4(P, 1.0)) / vec4(c0.w);
    vec4 q1 = (frame.previousViewProj * vec4(Pe, 1.0)) / vec4(c1.w);
    vec2 delta = s1 - s0;
    float uMax = 1.0;
    if (delta.x > 9.9999999747524270787835121154785e-07)
    {
        uMax = min(uMax, (size.x - s0.x) / delta.x);
    }
    else
    {
        if (delta.x < (-9.9999999747524270787835121154785e-07))
        {
            uMax = min(uMax, (-s0.x) / delta.x);
        }
    }
    if (delta.y > 9.9999999747524270787835121154785e-07)
    {
        uMax = min(uMax, (size.y - s0.y) / delta.y);
    }
    else
    {
        if (delta.y < (-9.9999999747524270787835121154785e-07))
        {
            uMax = min(uMax, (-s0.y) / delta.y);
        }
    }
    float pixels = length(delta) * uMax;
    if (pixels < 1.0)
    {
        return vec4(0.0);
    }
    float steps = min(frame.reflectionSource.y, floor(pixels));
    float stepsEnd = steps + 1.0;
    vec2 nc = fragCoord + vec2(frame.reflectionSource.z);
    float _noise = fract(52.98291778564453125 * fract(dot(nc, vec2(0.067110560834407806396484375, 0.005837149918079376220703125))));
    float thickness = rp.z;
    float uPrev = 0.0;
    float param = (z0 * 0.5) + 0.5;
    float rayPrev = reflectionDistance(param);
    float uHit = -1.0;
    bool behindPrev = false;
    vec4 _2726;
    float _2877;
    float _2885;
    float _2893;
    float _2906;
    float _2913;
    float _2921;
    for (int i = 1; i <= 64; i += 4)
    {
        if (float(i) > steps)
        {
            break;
        }
        vec4 indices = vec4(float(i)) + vec4(0.0, 1.0, 2.0, 3.0);
        vec4 k = indices + vec4(_noise);
        vec4 u = max((k * k) / vec4(stepsEnd * stepsEnd), k / vec4(pixels)) * uMax;
        vec2 param_1 = s0 + (delta * u.x);
        vec2 param_2 = s0 + (delta * u.y);
        vec2 param_3 = s0 + (delta * u.z);
        vec2 param_4 = s0 + (delta * u.w);
        vec4 sceneZ = vec4(reflectionScene(param_1), reflectionScene(param_2), reflectionScene(param_3), reflectionScene(param_4));
        vec4 z = (((mix(vec4(z0), vec4(z1), u) * 0.5) + vec4(0.5)) * 2.0) - vec4(1.0);
        vec4 p = frame.reflectionProjection;
        if (p.z > 0.5)
        {
            _2726 = (vec4(p.y) - z) / vec4(p.x);
        }
        else
        {
            _2726 = vec4(p.y) / (z + vec4(p.x));
        }
        vec4 rayZ = _2726;
        bvec4 behind = greaterThan(rayZ - sceneZ, rayZ * 0.0005000000237487256526947021484375);
        bvec4 inRange = lessThanEqual(vec4(rayPrev, rayZ.xyz), sceneZ + vec4(thickness));
        bool _2780 = (behind.x && (!behindPrev)) && inRange.x;
        bool _2787;
        if (_2780)
        {
            _2787 = indices.x <= steps;
        }
        else
        {
            _2787 = _2780;
        }
        bool _2794;
        if (_2787)
        {
            _2794 = u.x <= uMax;
        }
        else
        {
            _2794 = _2787;
        }
        bool _2802;
        if (behind.y)
        {
            _2802 = !behind.x;
        }
        else
        {
            _2802 = behind.y;
        }
        bool _2805 = _2802 && inRange.y;
        bool _2812;
        if (_2805)
        {
            _2812 = indices.y <= steps;
        }
        else
        {
            _2812 = _2805;
        }
        bool _2819;
        if (_2812)
        {
            _2819 = u.y <= uMax;
        }
        else
        {
            _2819 = _2812;
        }
        bool _2827;
        if (behind.z)
        {
            _2827 = !behind.y;
        }
        else
        {
            _2827 = behind.z;
        }
        bool _2830 = _2827 && inRange.z;
        bool _2837;
        if (_2830)
        {
            _2837 = indices.z <= steps;
        }
        else
        {
            _2837 = _2830;
        }
        bool _2844;
        if (_2837)
        {
            _2844 = u.z <= uMax;
        }
        else
        {
            _2844 = _2837;
        }
        bool _2852;
        if (behind.w)
        {
            _2852 = !behind.z;
        }
        else
        {
            _2852 = behind.w;
        }
        bool _2855 = _2852 && inRange.w;
        bool _2862;
        if (_2855)
        {
            _2862 = indices.w <= steps;
        }
        else
        {
            _2862 = _2855;
        }
        bool _2869;
        if (_2862)
        {
            _2869 = u.w <= uMax;
        }
        else
        {
            _2869 = _2862;
        }
        bvec4 hit = bvec4(_2794, _2819, _2844, _2869);
        if (any(hit))
        {
            if (hit.x)
            {
                _2877 = u.x;
            }
            else
            {
                if (hit.y)
                {
                    _2885 = u.y;
                }
                else
                {
                    if (hit.z)
                    {
                        _2893 = u.z;
                    }
                    else
                    {
                        _2893 = u.w;
                    }
                    _2885 = _2893;
                }
                _2877 = _2885;
            }
            uHit = _2877;
            if (hit.x)
            {
                _2906 = uPrev;
            }
            else
            {
                if (hit.y)
                {
                    _2913 = u.x;
                }
                else
                {
                    if (hit.z)
                    {
                        _2921 = u.y;
                    }
                    else
                    {
                        _2921 = u.z;
                    }
                    _2913 = _2921;
                }
                _2906 = _2913;
            }
            uPrev = _2906;
            break;
        }
        behindPrev = behind.w;
        rayPrev = rayZ.w;
        uPrev = u.w;
    }
    if (uHit < 0.0)
    {
        return vec4(0.0);
    }
    float lo = uPrev;
    float hi = uHit;
    vec2 startPixel = floor(s0);
    for (int k_1 = 0; k_1 < 5; k_1++)
    {
        float mid = 0.5 * (lo + hi);
        vec2 s = s0 + (delta * mid);
        float param_5 = (mix(z0, z1, mid) * 0.5) + 0.5;
        float rayZ_1 = reflectionDistance(param_5);
        bool _2985 = any(notEqual(floor(s), startPixel));
        bool _2993;
        if (_2985)
        {
            vec2 param_6 = s;
            _2993 = rayZ_1 > reflectionScene(param_6);
        }
        else
        {
            _2993 = _2985;
        }
        if (_2993)
        {
            hi = mid;
        }
        else
        {
            lo = mid;
        }
    }
    uHit = hi;
    vec4 q = mix(q0, q1, vec4(uHit));
    if (q.w <= 0.0)
    {
        return vec4(0.0);
    }
    vec2 previous = ((q.xy / vec2(q.w)) * 0.5) + vec2(0.5);
    vec2 hitPixel = s0 + (delta * uHit);
    vec2 hit_1 = hitPixel * frame.reflectionTarget.zw;
    vec2 edge = min(min(hit_1, vec2(1.0) - hit_1), min(previous, vec2(1.0) - previous));
    fade *= clamp(min(edge.x, edge.y) / max(frame.reflectionSource.w, 9.9999997473787516355514526367188e-05), 0.0, 1.0);
    float k_2 = mix(1.0 / c0.w, 1.0 / c1.w, uHit);
    float travelled = ((uHit / c1.w) / k_2) * kept;
    fade *= (1.0 - smoothstep(0.75, 1.0, travelled));
    if (fade <= 0.0)
    {
        return vec4(0.0);
    }
    float cone = (((2.0 * roughness) * roughness) * pixels) * (uHit / uMax);
    float lod = clamp(log2(max(cone, 1.0)), 0.0, frame.reflectionProjection.w);
    vec2 center = (floor(hitPixel) + vec2(0.5)) * frame.reflectionTarget.zw;
    vec4 c = textureLod(uReflection, previous + (center - hit_1), lod);
    if (c.w <= 9.9999997473787516355514526367188e-05)
    {
        return vec4(0.0);
    }
    return vec4((c.xyz / vec3(c.w)) * frame.reflectionSource.x, fade * min(c.w, 1.0));
}

vec3 shIrradiance(vec3 n)
{
    vec3 _1657 = ((((((((frame.irradiance[0].xyz * 0.2820949852466583251953125) + (frame.irradiance[1].xyz * (0.48860299587249755859375 * n.y))) + (frame.irradiance[2].xyz * (0.48860299587249755859375 * n.z))) + (frame.irradiance[3].xyz * (0.48860299587249755859375 * n.x))) + (frame.irradiance[4].xyz * ((1.09254801273345947265625 * n.x) * n.y))) + (frame.irradiance[5].xyz * ((1.09254801273345947265625 * n.y) * n.z))) + (frame.irradiance[6].xyz * (0.3153919875621795654296875 * (((3.0 * n.z) * n.z) - 1.0)))) + (frame.irradiance[7].xyz * ((1.09254801273345947265625 * n.x) * n.z))) + (frame.irradiance[8].xyz * (0.546274006366729736328125 * ((n.x * n.x) - (n.y * n.y))));
    return _1657;
}

vec3 ambientDiffuse(vec3 N)
{
    int mode = int(frame.envParams.x + 0.5);
    if ((frame.envParams.w < 0.5) || (mode == 0))
    {
        vec3 param = N;
        return hemisphere(param);
    }
    if (mode >= 2)
    {
        vec3 param_1 = N;
        vec3 param_2 = panoramaDir(param_1);
        return max(shIrradiance(param_2), vec3(0.0)) * frame.envParams.z;
    }
    vec3 param_3 = N;
    return skyHemisphere(param_3) * frame.envParams.z;
}

vec4 probeColor(ivec2 base, int side)
{
    vec4 c = texelFetch(uProbes, base + ivec2(side, 0), 0);
    return vec4((c.xyz * c.xyz) * 16.0, c.w);
}

vec3 probeDiffuse(vec3 P, vec3 N, vec3 Ng, vec3 ambient)
{
    vec3 pos = ((P - frame.probeOrigin.xyz) * frame.probeOrigin.w) + (Ng * 0.119999997317790985107421875);
    vec3 high = frame.probeGrid.xyz - vec3(1.0);
    vec3 edge = min(pos, high - pos);
    float fade = clamp(min(edge.x, min(edge.y, edge.z)) + 0.5, 0.0, 1.0);
    if (fade <= 0.0)
    {
        return ambient;
    }
    vec3 corner = clamp(floor(pos), vec3(0.0), high - vec3(1.0));
    vec3 f = clamp(pos - corner, vec3(0.0), vec3(1.0));
    vec3 n2 = N * N;
    vec4 sum = vec4(0.0);
    float total = 0.0;
    int _1834;
    for (int i = 0; i < 8; i++)
    {
        vec3 delta = vec3(float(i & 1), float((i >> 1) & 1), float(i >> 2));
        vec3 coord = corner + delta;
        vec3 direction = pos - coord;
        vec3 d = abs(direction);
        bool _1825 = d.x >= d.y;
        bool _1833;
        if (_1825)
        {
            _1833 = d.x >= d.z;
        }
        else
        {
            _1833 = _1825;
        }
        if (_1833)
        {
            _1834 = 0;
        }
        else
        {
            _1834 = (d.y >= d.z) ? 1 : 2;
        }
        int axis = _1834;
        int face = (2 * axis) + int(direction[axis] < 0.0);
        vec2 uv = vec2(direction[(axis + 1) % 3], direction[(axis + 2) % 3]) / vec2(max(d[axis], 9.9999999747524270787835121154785e-07));
        ivec2 bin = ivec2(clamp((uv + vec2(1.0)) * 1.5, vec2(0.0), vec2(2.0)));
        int k = int(coord.x + (frame.probeGrid.x * (coord.y + (frame.probeGrid.y * coord.z))));
        ivec2 base = ivec2(k & 63, k >> 6) * ivec2(8);
        int cell = ((8 + (face * 9)) + bin.x) + (bin.y * 3);
        vec2 moments = texelFetch(uProbes, base + ivec2(cell & 7, cell >> 3), 0).xy * 2.0;
        float dist = length(direction);
        float diff = max((dist - moments.x) - 0.039999999105930328369140625, 0.0);
        float variance = (moments.y * moments.y) + 0.00039999998989515006542205810546875;
        float visibility = variance / (variance + (diff * diff));
        vec3 tri = mix(vec3(1.0) - f, f, delta);
        float wrap = clamp(0.5 - ((0.5 * dot(direction, Ng)) / max(dist, 9.9999997473787516355514526367188e-06)), 0.0, 1.0);
        float weight = (((((tri.x * tri.y) * tri.z) * (0.0199999995529651641845703125 + (wrap * wrap))) * visibility) * visibility) * visibility;
        ivec2 param = base;
        int param_1 = int(N.x < 0.0);
        vec4 cx = probeColor(param, param_1);
        ivec2 param_2 = base;
        int param_3 = (N.y < 0.0) ? 3 : 2;
        vec4 cy = probeColor(param_2, param_3);
        ivec2 param_4 = base;
        int param_5 = (N.z < 0.0) ? 5 : 4;
        vec4 cz = probeColor(param_4, param_5);
        sum += ((((cx * n2.x) + (cy * n2.y)) + (cz * n2.z)) * weight);
        total += weight;
    }
    vec4 c = sum / vec4(max(total, 9.9999997473787516355514526367188e-05));
    vec3 diffuse = (ambient * c.w) + (c.xyz * frame.probeGrid.w);
    return mix(ambient, diffuse, vec3(fade * smoothstep(0.0, 0.004999999888241291046142578125, total)));
}

vec3 displayToHdr(vec3 y)
{
    vec3 _298;
    if (acesToneMap())
    {
        vec3 param = min(y, vec3(1.0));
        _298 = inverseAces(param);
    }
    else
    {
        _298 = y;
    }
    return _298;
}

vec3 acesFilm(vec3 x)
{
    return clamp((x * ((x * 2.5099999904632568359375) + vec3(0.02999999932944774627685546875))) / ((x * ((x * 2.4300000667572021484375) + vec3(0.589999973773956298828125))) + vec3(0.14000000059604644775390625)), vec3(0.0), vec3(1.0));
}

vec3 linearToSrgb(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(0.4545454680919647216796875));
}

void main()
{
    uint flags = uint(instances.items[vInstance].material.w + 0.5);
    vec4 base = instances.items[vInstance].baseColor;
    if ((flags & 32u) != 0u)
    {
        base *= vColor;
    }
    if ((flags & 2u) != 0u)
    {
        vec4 t = texture(uBaseColor, vUV);
        vec3 param = t.xyz;
        base *= vec4(srgbToLinear(param), t.w);
    }
    bool _3628 = (flags & 128u) != 0u;
    bool _3637;
    if (_3628)
    {
        _3637 = base.w < instances.items[vInstance].material.z;
    }
    else
    {
        _3637 = _3628;
    }
    if (_3637)
    {
        discard;
    }
    vec3 toCamera = frame.cameraPos.xyz - vWorldPos;
    float viewDistance = length(toCamera);
    vec3 color;
    if ((flags & 1u) != 0u)
    {
        color = base.xyz;
    }
    else
    {
        vec3 _3665;
        if (frame.reflectionProjection.z > 0.5)
        {
            _3665 = normalize(vec3(frame.view[0].z, frame.view[1].z, frame.view[2].z));
        }
        else
        {
            _3665 = toCamera / vec3(max(viewDistance, 9.9999997473787516355514526367188e-06));
        }
        vec3 V = _3665;
        vec3 N = normalize(vNormal);
        bool _3690 = (flags & 512u) != 0u;
        bool _3697;
        if (_3690)
        {
            _3697 = !gl_FrontFacing;
        }
        else
        {
            _3697 = _3690;
        }
        if (_3697)
        {
            N = -N;
        }
        vec3 Ng = N;
        bool _3706 = (flags & 4u) != 0u;
        bool _3717;
        if (_3706)
        {
            _3717 = dot(vTangent.xyz, vTangent.xyz) > 9.9999999392252902907785028219223e-09;
        }
        else
        {
            _3717 = _3706;
        }
        if (_3717)
        {
            vec3 T = normalize(vTangent.xyz - (N * dot(N, vTangent.xyz)));
            vec3 B = cross(N, T) * ((vTangent.w < 0.0) ? (-1.0) : 1.0);
            vec3 tn = (texture(uNormalMap, vUV).xyz * 2.0) - vec3(1.0);
            vec3 _3753 = tn;
            vec2 _3755 = _3753.xy * instances.items[vInstance].emissive.w;
            tn.x = _3755.x;
            tn.y = _3755.y;
            N = normalize(((T * tn.x) + (B * tn.y)) + (N * tn.z));
        }
        float metallic = clamp(instances.items[vInstance].material.x, 0.0, 1.0);
        float roughness = clamp(instances.items[vInstance].material.y, 0.039999999105930328369140625, 1.0);
        if ((flags & 8u) != 0u)
        {
            vec4 mr = texture(uMetallicRoughness, vUV);
            roughness = clamp(roughness * mr.y, 0.039999999105930328369140625, 1.0);
            metallic = clamp(metallic * mr.z, 0.0, 1.0);
        }
        if (instances.items[vInstance].water.x > 0.0)
        {
            vec3 param_1 = N;
            vec3 param_2 = vWorldPos;
            vec4 param_3 = instances.items[vInstance].water;
            float param_4 = frame.cameraPos.w;
            float param_5 = roughness;
            vec3 _3825 = waterNormal(param_1, param_2, param_3, param_4, param_5);
            roughness = param_5;
            N = _3825;
        }
        float alpha = roughness * roughness;
        vec3 diffuseColor = base.xyz * (1.0 - metallic);
        vec3 f0 = mix(vec3((instances.items[vInstance].water.x > 0.0) ? 0.02040000073611736297607421875 : 0.039999999105930328369140625), base.xyz, vec3(metallic));
        float NoV = max(dot(N, V), 9.9999997473787516355514526367188e-05);
        Surface s;
        s.P = vWorldPos;
        s.N = N;
        s.Ng = Ng;
        s.V = V;
        s.f0 = f0;
        s.diffuseColor = diffuseColor;
        s.alpha = alpha;
        s.NoV = NoV;
        bool _3874 = (flags & 64u) != 0u;
        bool _3880;
        if (_3874)
        {
            _3880 = frame.shadowParams.x > 0.5;
        }
        else
        {
            _3880 = _3874;
        }
        s.receive = _3880;
        bool _3884 = (flags & 64u) != 0u;
        bool _3890;
        if (_3884)
        {
            _3890 = frame.localShadowParams.x > 0.5;
        }
        else
        {
            _3890 = _3884;
        }
        s.receiveLocal = _3890;
        vec3 lit = vec3(0.0);
        int count = int(frame.fogParams.w + 0.5);
        Light3D param_6;
        for (int i = 0; i < 16; i++)
        {
            if (i >= count)
            {
                break;
            }
            param_6.position = frame.lights[i].position;
            param_6.direction = frame.lights[i].direction;
            param_6.color = frame.lights[i].color;
            param_6.spot = frame.lights[i].spot;
            Surface param_7 = s;
            lit += shadeLight(param_6, param_7);
        }
        Surface param_8 = s;
        lit += clusteredLights(param_8);
        float param_9 = NoV;
        float param_10 = roughness;
        vec2 ab = envBRDFApprox(param_9, param_10);
        vec3 R = reflect(-V, N);
        vec3 diffuseAO = vec3(1.0);
        float specularAO = 1.0;
        bool _3952 = frame.occlusionParams.x > 0.5;
        bool _3958;
        if (_3952)
        {
            _3958 = (flags & 384u) == 0u;
        }
        else
        {
            _3958 = _3952;
        }
        if (_3958)
        {
            float visibility = texture(uOcclusion, (gl_FragCoord.xy + vec2(frame.occlusionParams.w)) * frame.occlusionParams.yz).x;
            float param_11 = visibility;
            vec3 param_12 = base.xyz;
            diffuseAO = occlusionMultiBounce(param_11, param_12);
            float param_13 = NoV;
            float param_14 = visibility;
            float param_15 = alpha;
            specularAO = specularOcclusion(param_13, param_14, param_15);
        }
        vec3 param_16 = R;
        float param_17 = roughness;
        vec3 reflected = ambientSpecular(param_16, param_17) * specularAO;
        if (frame.reflectionParams.x > 0.5)
        {
            vec3 param_18 = vWorldPos;
            vec3 param_19 = R;
            vec3 param_20 = Ng;
            float param_21 = roughness;
            vec2 param_22 = gl_FragCoord.xy;
            vec4 ssr = screenReflection(param_18, param_19, param_20, param_21, param_22);
            reflected = mix(reflected, ssr.xyz, vec3(ssr.w));
        }
        vec3 param_23 = N;
        vec3 ambient = ambientDiffuse(param_23);
        if (frame.probeOrigin.w > 0.0)
        {
            vec3 param_24 = vWorldPos;
            vec3 param_25 = N;
            vec3 param_26 = Ng;
            vec3 param_27 = ambient;
            ambient = probeDiffuse(param_24, param_25, param_26, param_27);
        }
        lit += (((diffuseColor * ambient) * diffuseAO) + (reflected * ((f0 * ab.x) + vec3(ab.y))));
        color = lit;
    }
    vec3 emissive = instances.items[vInstance].emissive.xyz;
    if ((flags & 16u) != 0u)
    {
        vec3 param_28 = texture(uEmissive, vUV).xyz;
        emissive *= srgbToLinear(param_28);
    }
    color += emissive;
    if (frame.fogColor.w > 0.5)
    {
        float _4091;
        if (frame.fogParams.z > 0.0)
        {
            _4091 = 1.0 - exp((-frame.fogParams.z) * viewDistance);
        }
        else
        {
            _4091 = clamp((viewDistance - frame.fogParams.x) / max(frame.fogParams.y - frame.fogParams.x, 9.9999997473787516355514526367188e-05), 0.0, 1.0);
        }
        float f = _4091;
        vec3 fogColor = frame.fogColor.xyz;
        if (frame.fogColor.w > 1.5)
        {
            vec3 d = (-toCamera) / vec3(max(viewDistance, 9.9999997473787516355514526367188e-06));
            d.y = max(d.y, 0.02500000037252902984619140625);
            vec3 param_29 = normalize(d);
            vec3 param_30 = panoramaDir(param_29);
            vec3 param_31 = textureLod(uEnvironment, panoramaUV(param_30), 0.0).xyz;
            fogColor = displayToScene(param_31);
        }
        color = mix(color, fogColor, vec3(f));
    }
    if (hdrOutput())
    {
        if ((flags & 1u) == 0u)
        {
            color *= frame.ambientSky.w;
        }
        else
        {
            vec3 param_32 = color;
            color = displayToHdr(param_32);
        }
    }
    else
    {
        if ((flags & 1u) == 0u)
        {
            color *= frame.ambientSky.w;
            if (acesToneMap())
            {
                vec3 param_33 = color;
                color = acesFilm(param_33);
            }
        }
        vec3 param_34 = color;
        color = linearToSrgb(param_34);
    }
    float _4192;
    if ((flags & 256u) != 0u)
    {
        _4192 = clamp(base.w, 0.0, 1.0);
    }
    else
    {
        _4192 = 1.0;
    }
    float a = _4192;
    outColor = vec4(color * a, a);
}

)GLSL";

static const char* const kSky3DVertGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

out vec2 vNdc;

void main()
{
    vec2 p = (vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0) - vec2(1.0);
    vNdc = p;
    gl_Position = vec4(p.x, p.y * frame.clipParams.x, 1.0, 1.0);
}

)GLSL";

static const char* const kSky3DFragGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Sky3D
{
    mat4 invViewProj;
    vec4 top;
    vec4 horizon;
    vec4 ground;
    vec4 sunDir;
    vec4 sunColor;
    vec4 panorama;
} sky;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

uniform sampler2D uEnvironment;

in vec2 vNdc;
layout(location = 0) out vec4 outColor;

bool hdrOutput()
{
    return frame.ambientGround.w > 1.5;
}

vec3 srgbToLinear(vec3 c)
{
    return pow(max(c, vec3(0.0)), vec3(2.2000000476837158203125));
}

bool acesToneMap()
{
    return (frame.ambientGround.w - (hdrOutput() ? 2.0 : 0.0)) > 0.5;
}

vec3 inverseAces(vec3 y)
{
    vec3 a = (y * 2.4300000667572021484375) - vec3(2.5099999904632568359375);
    vec3 b = (y * 0.589999973773956298828125) - vec3(0.02999999932944774627685546875);
    return ((-b) - sqrt(max((b * b) - ((a * 4.0) * (y * 0.14000000059604644775390625)), vec3(0.0)))) / (a * 2.0);
}

vec3 displayToHdr(vec3 y)
{
    vec3 _106;
    if (acesToneMap())
    {
        vec3 param = min(y, vec3(1.0));
        _106 = inverseAces(param);
    }
    else
    {
        _106 = y;
    }
    return _106;
}

void main()
{
    vec4 nearP = sky.invViewProj * vec4(vNdc, -1.0, 1.0);
    vec4 farP = sky.invViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize((farP.xyz / vec3(farP.w)) - (nearP.xyz / vec3(nearP.w)));
    if (sky.panorama.x > 0.5)
    {
        vec3 r = vec3((sky.panorama.y * dir.x) - (sky.panorama.z * dir.z), dir.y, (sky.panorama.z * dir.x) + (sky.panorama.y * dir.z));
        vec2 uv = vec2((atan(r.x, -r.z) * 0.15915493667125701904296875) + 0.5, 1.0 - (acos(clamp(r.y, -1.0, 1.0)) / 3.1415927410125732421875));
        vec3 p = textureLod(uEnvironment, uv, 0.0).xyz * sky.panorama.w;
        float disk = 0.0;
        if (sky.sunColor.w > 0.5)
        {
            float d = dot(dir, sky.sunDir.xyz);
            float edge = 1.0 - sky.sunDir.w;
            disk = smoothstep(sky.sunDir.w - (edge * 0.3499999940395355224609375), sky.sunDir.w, d) * clamp((dir.y + 0.008000000379979610443115234375) * 400.0, 0.0, 1.0);
            if (!hdrOutput())
            {
                p = mix(p, sky.sunColor.xyz, vec3(disk));
            }
        }
        if (hdrOutput())
        {
            vec3 param = p;
            vec3 param_1 = srgbToLinear(param);
            vec3 param_2 = sky.sunColor.xyz;
            p = mix(displayToHdr(param_1), srgbToLinear(param_2) * sky.top.w, vec3(disk));
        }
        outColor = vec4(p, 1.0);
        return;
    }
    float t = dir.y;
    vec3 _309;
    if (t >= 0.0)
    {
        _309 = mix(sky.horizon.xyz, sky.top.xyz, vec3(pow(clamp(t, 0.0, 1.0), 0.60000002384185791015625)));
    }
    else
    {
        _309 = mix(sky.horizon.xyz, sky.ground.xyz, vec3(pow(clamp(-t, 0.0, 1.0), 0.4000000059604644775390625)));
    }
    vec3 c = _309;
    float disk_1 = 0.0;
    if (sky.sunColor.w > 0.5)
    {
        float d_1 = dot(dir, sky.sunDir.xyz);
        float edge_1 = 1.0 - sky.sunDir.w;
        disk_1 = smoothstep(sky.sunDir.w - (edge_1 * 0.3499999940395355224609375), sky.sunDir.w, d_1);
        float halo = pow(max(d_1, 0.0), 64.0) * 0.25;
        c = mix(c, sky.sunColor.xyz, vec3(clamp(disk_1 + halo, 0.0, 1.0)));
    }
    if (hdrOutput())
    {
        vec3 param_3 = c;
        vec3 param_4 = srgbToLinear(param_3);
        vec3 param_5 = sky.sunColor.xyz;
        c = mix(displayToHdr(param_4), srgbToLinear(param_5) * sky.top.w, vec3(disk_1));
    }
    outColor = vec4(c, 1.0);
}

)GLSL";

static const char* const kLine3DVertGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

out vec4 vColor;
layout(location = 1) in vec4 aColor;
layout(location = 0) in vec3 aPosition;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vColor = aColor;
    vec4 param = frame.viewProj * vec4(aPosition, 1.0);
    vec4 _83 = toClip(param);
    gl_Position = _83;
}

)GLSL";

static const char* const kLine3DFragGL = R"GLSL(
#version 330

layout(location = 0) out vec4 outColor;
in vec4 vColor;

void main()
{
    outColor = vec4(vColor.xyz * vColor.w, vColor.w);
}

)GLSL";

static const char* const kShadow3DFragGL = R"GLSL(
#version 330

void main()
{
}

)GLSL";

static const char* const kMesh3DVelocityVertGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aTangent;
out vec3 vCurrent;
out vec3 vPrevious;
layout(location = 2) in vec2 aUV;
layout(location = 4) in vec4 aColor;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    vec4 world = obj.model * vec4(position, 1.0);
    vec4 clip = frame.viewProj * world;
    vCurrent = vec3(clip.xy - (frame.jitter.xy * clip.w), clip.w);
    vec4 previous = frame.previousViewProj * (obj.normalMatrix * vec4(position, 1.0));
    vPrevious = vec3(previous.xy, previous.w);
    vec4 param = clip;
    vec4 _140 = toClip(param);
    gl_Position = _140;
}

)GLSL";

static const char* const kMesh3DVelocitySkinnedVertGL = R"GLSL(
#version 330

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Skin3D
{
    vec4 info;
    mat4 joints[129];
} skin;

layout(std140) uniform Object3D
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
} obj;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aTangent;
layout(location = 6) in vec4 aWeights;
layout(location = 5) in uvec4 aJoints;
out vec3 vCurrent;
out vec3 vPrevious;
layout(location = 2) in vec2 aUV;
layout(location = 4) in vec4 aColor;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    uint count = uint(skin.info.x + 0.5);
    mat4 m = mat4(vec4(0.0), vec4(0.0), vec4(0.0), vec4(0.0));
    float total = 0.0;
    for (int k = 0; k < 4; k++)
    {
        float w = aWeights[k];
        uint j = aJoints[k];
        if ((w > 0.0) && (j < count))
        {
            mat4 _129 = skin.joints[j] * w;
            m = mat4(m[0] + _129[0], m[1] + _129[1], m[2] + _129[2], m[3] + _129[3]);
            total += w;
        }
    }
    mat4 _152;
    if (total > 9.9999999747524270787835121154785e-07)
    {
        _152 = m * (1.0 / total);
    }
    else
    {
        _152 = skin.joints[count];
    }
    m = _152;
    position = (m * vec4(aPosition, 1.0)).xyz;
    normal = mat3(m[0].xyz, m[1].xyz, m[2].xyz) * aNormal;
    tangent = mat3(m[0].xyz, m[1].xyz, m[2].xyz) * aTangent.xyz;
    vec4 world = obj.model * vec4(position, 1.0);
    vec4 clip = frame.viewProj * world;
    vCurrent = vec3(clip.xy - (frame.jitter.xy * clip.w), clip.w);
    vec4 previous = frame.previousViewProj * (obj.normalMatrix * vec4(position, 1.0));
    vPrevious = vec3(previous.xy, previous.w);
    vec4 param = clip;
    vec4 _258 = toClip(param);
    gl_Position = _258;
}

)GLSL";

static const char* const kMesh3DVelocityInstancedVertGL = R"GLSL(
#version 330
#ifdef GL_ARB_shader_draw_parameters
#extension GL_ARB_shader_draw_parameters : enable
#endif

struct Light3D
{
    vec4 position;
    vec4 direction;
    vec4 color;
    vec4 spot;
};

struct Object3DData
{
    mat4 model;
    mat4 normalMatrix;
    vec4 baseColor;
    vec4 emissive;
    vec4 material;
    vec4 uvTransform;
    vec4 water;
};

layout(std140) uniform Frame3D
{
    mat4 viewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 fogColor;
    vec4 fogParams;
    vec4 clipParams;
    mat4 shadowMatrix;
    vec4 shadowParams;
    Light3D lights[16];
    mat4 localShadowMatrix[16];
    vec4 localShadowRect[16];
    vec4 localShadowParams;
    vec4 skyTop;
    vec4 skyHorizon;
    vec4 skyGround;
    vec4 envParams;
    vec4 envRotation;
    vec4 irradiance[9];
    mat4 cascadeMatrix[4];
    vec4 cascadeSplits;
    vec4 cascadeTexel[4];
    vec4 cascadeParams;
    vec4 occlusionParams;
    mat4 previousViewProj;
    vec4 jitter;
    vec4 reflectionParams;
    vec4 reflectionTarget;
    vec4 reflectionProjection;
    vec4 reflectionSource;
    vec4 probeOrigin;
    vec4 probeGrid;
    vec4 rayParams;
} frame;

layout(std140) uniform Instances3D
{
    Object3DData items[64];
} instances;

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aTangent;
#ifdef GL_ARB_shader_draw_parameters
#define SPIRV_Cross_BaseInstance gl_BaseInstanceARB
#else
uniform int SPIRV_Cross_BaseInstance;
#endif
out vec3 vCurrent;
out vec3 vPrevious;
layout(location = 2) in vec2 aUV;
layout(location = 4) in vec4 aColor;

vec4 toClip(inout vec4 clip)
{
    clip.y *= frame.clipParams.x;
    if (frame.clipParams.y > 0.5)
    {
        clip.z = (clip.z + clip.w) * 0.5;
    }
    return clip;
}

void main()
{
    vec3 position = aPosition;
    vec3 normal = aNormal;
    vec3 tangent = aTangent.xyz;
    vec4 world = instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].model * vec4(position, 1.0);
    vec4 clip = frame.viewProj * world;
    vCurrent = vec3(clip.xy - (frame.jitter.xy * clip.w), clip.w);
    vec4 previous = frame.previousViewProj * (instances.items[(gl_InstanceID + SPIRV_Cross_BaseInstance)].normalMatrix * vec4(position, 1.0));
    vPrevious = vec3(previous.xy, previous.w);
    vec4 param = clip;
    vec4 _147 = toClip(param);
    gl_Position = _147;
}

)GLSL";

static const char* const kVelocity3DFragGL = R"GLSL(
#version 330

in vec3 vCurrent;
layout(location = 0) out vec2 outVelocity;
in vec3 vPrevious;

void main()
{
    vec2 current = vCurrent.xy / vec2(vCurrent.z);
    vec2 _30;
    if (vPrevious.z > 9.9999999747524270787835121154785e-07)
    {
        _30 = (current - (vPrevious.xy / vec2(vPrevious.z))) * 0.5;
    }
    else
    {
        _30 = vec2(2.0);
    }
    outVelocity = _30;
}

)GLSL";

static const char* const kScreen3DVertGL = R"GLSL(
#version 330

layout(std140) uniform Screen3D
{
    mat4 invProjection;
    vec4 projection;
    vec4 texel;
    vec4 params[4];
    vec4 info;
    mat4 shadowMatrix[4];
    vec4 shadowRect[4];
} sp;

out vec2 vUV;

void main()
{
    vec2 pos = (vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0) - vec2(1.0);
    vUV = (pos * 0.5) + vec2(0.5);
    gl_Position = vec4(pos.x, pos.y * sp.info.y, 0.0, 1.0);
}

)GLSL";

static const char* const kScreen3DFragGL = R"GLSL(
#version 330

const float _487[16] = float[](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
const float _1453[12] = float[](1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);
const float _2657[16] = float[](0.0, 5.0, 10.0, 15.0, 6.0, 3.0, 12.0, 9.0, 11.0, 14.0, 1.0, 4.0, 13.0, 8.0, 7.0, 2.0);

layout(std140) uniform Screen3D
{
    mat4 invProjection;
    vec4 projection;
    vec4 texel;
    vec4 params[4];
    vec4 info;
    mat4 shadowMatrix[4];
    vec4 shadowRect[4];
} sp;

uniform sampler2D uDepth;
uniform sampler2D uSource;
uniform sampler2D uAux0;
uniform sampler2D uAux1;
uniform sampler2DShadow uShadow;

in vec2 vUV;
layout(location = 0) out vec4 outColor;

vec2 depthPixelUV(vec2 cell)
{
    return ((cell * max(sp.params[2].x, 1.0)) + vec2(0.5)) * sp.texel.zw;
}

float depthAt(vec2 uv)
{
    return textureLod(uDepth, uv, 0.0).x;
}

vec3 viewPosition(vec2 uv, float depth)
{
    vec4 p = sp.invProjection * vec4((uv * 2.0) - vec2(1.0), (depth * 2.0) - 1.0, 1.0);
    return p.xyz / vec3(p.w);
}

vec4 occlusion()
{
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 param = cell;
    vec2 uv = depthPixelUV(param);
    vec2 param_1 = uv;
    float depth = depthAt(param_1);
    if (depth >= 1.0)
    {
        return vec4(1.0);
    }
    vec2 param_2 = uv;
    float param_3 = depth;
    vec3 P = viewPosition(param_2, param_3);
    vec2 t = sp.texel.zw;
    vec2 param_4 = uv - vec2(t.x, 0.0);
    vec2 param_5 = uv - vec2(t.x, 0.0);
    float param_6 = depthAt(param_4);
    vec3 Pl = viewPosition(param_5, param_6);
    vec2 param_7 = uv + vec2(t.x, 0.0);
    vec2 param_8 = uv + vec2(t.x, 0.0);
    float param_9 = depthAt(param_7);
    vec3 Pr = viewPosition(param_8, param_9);
    vec2 param_10 = uv - vec2(0.0, t.y);
    vec2 param_11 = uv - vec2(0.0, t.y);
    float param_12 = depthAt(param_10);
    vec3 Pd = viewPosition(param_11, param_12);
    vec2 param_13 = uv + vec2(0.0, t.y);
    vec2 param_14 = uv + vec2(0.0, t.y);
    float param_15 = depthAt(param_13);
    vec3 Pu = viewPosition(param_14, param_15);
    vec3 _306;
    if (abs(Pr.z - P.z) < abs(P.z - Pl.z))
    {
        _306 = Pr - P;
    }
    else
    {
        _306 = P - Pl;
    }
    vec3 dx = _306;
    vec3 _331;
    if (abs(Pu.z - P.z) < abs(P.z - Pd.z))
    {
        _331 = Pu - P;
    }
    else
    {
        _331 = P - Pd;
    }
    vec3 dy = _331;
    bool ortho = sp.projection.z > 0.5;
    vec3 _350;
    if (ortho)
    {
        _350 = vec3(0.0, 0.0, 1.0);
    }
    else
    {
        _350 = normalize(-P);
    }
    vec3 V = _350;
    vec3 N = cross(dx, dy);
    float nn = dot(N, N);
    vec3 _370;
    if (nn > 9.9999996826552253889678874634872e-21)
    {
        _370 = N * inversesqrt(nn);
    }
    else
    {
        _370 = V;
    }
    N = _370;
    if (dot(N, V) < 0.0)
    {
        N = -N;
    }
    float radius = sp.params[0].x;
    float _393;
    if (ortho)
    {
        _393 = 1.0;
    }
    else
    {
        _393 = 1.0 / max(-P.z, 9.9999997473787516355514526367188e-05);
    }
    float invDepth = _393;
    vec2 radiusUV = (sp.projection.xy * 0.5) * (radius * invDepth);
    if (radiusUV.y > sp.params[0].z)
    {
        radiusUV *= (sp.params[0].z / radiusUV.y);
    }
    float radiusPx = radiusUV.y / t.y;
    if (radiusPx < 1.5)
    {
        return vec4(1.0);
    }
    float falloffRange = max(sp.params[0].w * radius, 9.9999997473787516355514526367188e-05);
    float falloffMul = (-1.0) / falloffRange;
    float falloffAdd = ((radius - falloffRange) / falloffRange) + 1.0;
    ivec2 pixel = ivec2(cell);
    int index = (pixel.x & 3) + ((pixel.y & 3) << 2);
    float noiseSlice = (_487[index] + 0.5) * 0.0625;
    float noiseStep = (_487[((index * 7) + 5) & 15] + 0.5) * 0.0625;
    int slices = max(int(sp.params[1].x + 0.5), 1);
    int steps = max(int(sp.params[1].y + 0.5), 1);
    float visibility = 0.0;
    for (int slice = 0; slice < slices; slice++)
    {
        float phi = (float(slice) + noiseSlice) * (3.1415927410125732421875 / float(slices));
        vec2 omega = vec2(cos(phi), sin(phi));
        vec3 direction = vec3(omega, 0.0);
        vec3 orthoDirection = direction - (V * dot(direction, V));
        vec3 axis = normalize(cross(orthoDirection, V));
        vec3 projectedN = N - (axis * dot(N, axis));
        float projectedLength = length(projectedN);
        float signN = (dot(orthoDirection, projectedN) < 0.0) ? (-1.0) : 1.0;
        float cosN = clamp(dot(projectedN, V) / max(projectedLength, 9.9999997473787516355514526367188e-06), 0.0, 1.0);
        float n = signN * acos(cosN);
        float lowCos0 = cos(n + 1.57079637050628662109375);
        float lowCos1 = cos(n - 1.57079637050628662109375);
        float horizon0 = lowCos0;
        float horizon1 = lowCos1;
        for (int j = 0; j < steps; j++)
        {
            float s = (float(j) + noiseStep) / float(steps);
            s *= s;
            vec2 offset = floor((omega * mix(1.0, radiusPx, s)) + vec2(0.5)) * t;
            vec2 uv0 = uv + offset;
            vec2 uv1 = uv - offset;
            vec2 param_16 = uv0;
            vec2 param_17 = uv0;
            float param_18 = depthAt(param_16);
            vec3 delta0 = viewPosition(param_17, param_18) - P;
            vec2 param_19 = uv1;
            vec2 param_20 = uv1;
            float param_21 = depthAt(param_19);
            vec3 delta1 = viewPosition(param_20, param_21) - P;
            float dist0 = length(delta0);
            float dist1 = length(delta1);
            float cos0 = dot(delta0, V) / max(dist0, 9.9999997473787516355514526367188e-06);
            float cos1 = dot(delta1, V) / max(dist1, 9.9999997473787516355514526367188e-06);
            float w0 = clamp((dist0 * falloffMul) + falloffAdd, 0.0, 1.0);
            float w1 = clamp((dist1 * falloffMul) + falloffAdd, 0.0, 1.0);
            horizon0 = max(horizon0, mix(lowCos0, cos0, w0));
            horizon1 = max(horizon1, mix(lowCos1, cos1, w1));
        }
        float h0 = -acos(clamp(horizon1, -1.0, 1.0));
        float h1 = acos(clamp(horizon0, -1.0, 1.0));
        h0 = n + clamp(h0 - n, -1.57079637050628662109375, 1.57079637050628662109375);
        h1 = n + clamp(h1 - n, -1.57079637050628662109375, 1.57079637050628662109375);
        float sinN = sin(n);
        float arc0 = ((cosN + ((2.0 * h0) * sinN)) - cos((2.0 * h0) - n)) * 0.25;
        float arc1 = ((cosN + ((2.0 * h1) * sinN)) - cos((2.0 * h1) - n)) * 0.25;
        visibility += (projectedLength * (arc0 + arc1));
    }
    visibility = clamp(visibility / float(slices), 0.0, 1.0);
    return vec4(pow(visibility, sp.params[0].y), 0.0, 0.0, 1.0);
}

vec4 occlusionBlur()
{
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 param = cell;
    vec2 uv = depthPixelUV(param);
    vec2 param_1 = uv;
    float depth = depthAt(param_1);
    if (depth >= 1.0)
    {
        return vec4(1.0);
    }
    vec2 t = sp.texel.zw;
    float scale = max(sp.params[2].x, 1.0);
    vec2 param_2 = uv;
    float param_3 = depth;
    float z = viewPosition(param_2, param_3).z;
    vec2 param_4 = uv - vec2(t.x, 0.0);
    vec2 param_5 = uv - vec2(t.x, 0.0);
    float param_6 = depthAt(param_4);
    float zl = viewPosition(param_5, param_6).z;
    vec2 param_7 = uv + vec2(t.x, 0.0);
    vec2 param_8 = uv + vec2(t.x, 0.0);
    float param_9 = depthAt(param_7);
    float zr = viewPosition(param_8, param_9).z;
    vec2 param_10 = uv - vec2(0.0, t.y);
    vec2 param_11 = uv - vec2(0.0, t.y);
    float param_12 = depthAt(param_10);
    float zd = viewPosition(param_11, param_12).z;
    vec2 param_13 = uv + vec2(0.0, t.y);
    vec2 param_14 = uv + vec2(0.0, t.y);
    float param_15 = depthAt(param_13);
    float zu = viewPosition(param_14, param_15).z;
    float _901;
    if (abs(zr - z) < abs(z - zl))
    {
        _901 = zr - z;
    }
    else
    {
        _901 = z - zl;
    }
    float gx = _901;
    float _922;
    if (abs(zu - z) < abs(z - zd))
    {
        _922 = zu - z;
    }
    else
    {
        _922 = z - zd;
    }
    float gy = _922;
    float tolerance = (0.0199999995529651641845703125 * abs(z)) + 0.0199999995529651641845703125;
    float sum = 0.0;
    float weight = 0.0;
    for (int y = -2; y <= 2; y++)
    {
        for (int x = -2; x <= 2; x++)
        {
            vec2 o = vec2(float(x), float(y));
            vec2 param_16 = cell + o;
            vec2 tap = depthPixelUV(param_16);
            float k = ((abs(x) == 2) ? 0.5 : 1.0) * ((abs(y) == 2) ? 0.5 : 1.0);
            vec2 param_17 = tap;
            vec2 param_18 = tap;
            float param_19 = depthAt(param_17);
            float zi = viewPosition(param_18, param_19).z;
            float expected = z + (((gx * o.x) + (gy * o.y)) * scale);
            float w = k * max(0.0, 1.0 - (abs(zi - expected) / tolerance));
            sum += (textureLod(uSource, ((cell + o) + vec2(0.5)) * sp.texel.xy, 0.0).x * w);
            weight += w;
        }
    }
    float center = textureLod(uSource, (cell + vec2(0.5)) * sp.texel.xy, 0.0).x;
    float _1051;
    if (weight > 9.9999997473787516355514526367188e-05)
    {
        _1051 = sum / weight;
    }
    else
    {
        _1051 = center;
    }
    return vec4(_1051, 0.0, 0.0, 1.0);
}

float luma(vec4 c)
{
    return dot(c.xyz, vec3(0.2989999949932098388671875, 0.58700001239776611328125, 0.114000000059604644775390625));
}

vec4 antialias()
{
    vec2 rcpFrame = sp.texel.zw;
    float subpixQuality = sp.params[0].x;
    float edgeThreshold = sp.params[0].y;
    float edgeThresholdMin = sp.params[0].z;
    vec2 posM = vUV;
    vec4 rgbyM = textureLod(uSource, posM, 0.0);
    vec4 param = rgbyM;
    float lumaM = luma(param);
    vec4 param_1 = textureLodOffset(uSource, posM, 0.0, ivec2(0, 1));
    float lumaS = luma(param_1);
    vec4 param_2 = textureLodOffset(uSource, posM, 0.0, ivec2(1, 0));
    float lumaE = luma(param_2);
    vec4 param_3 = textureLodOffset(uSource, posM, 0.0, ivec2(0, -1));
    float lumaN = luma(param_3);
    vec4 param_4 = textureLodOffset(uSource, posM, 0.0, ivec2(-1, 0));
    float lumaW = luma(param_4);
    float rangeMax = max(max(lumaN, lumaW), max(lumaE, max(lumaS, lumaM)));
    float rangeMin = min(min(lumaN, lumaW), min(lumaE, min(lumaS, lumaM)));
    float range = rangeMax - rangeMin;
    if (range < max(edgeThresholdMin, rangeMax * edgeThreshold))
    {
        return rgbyM;
    }
    vec4 param_5 = textureLodOffset(uSource, posM, 0.0, ivec2(-1));
    float lumaNW = luma(param_5);
    vec4 param_6 = textureLodOffset(uSource, posM, 0.0, ivec2(1));
    float lumaSE = luma(param_6);
    vec4 param_7 = textureLodOffset(uSource, posM, 0.0, ivec2(1, -1));
    float lumaNE = luma(param_7);
    vec4 param_8 = textureLodOffset(uSource, posM, 0.0, ivec2(-1, 1));
    float lumaSW = luma(param_8);
    float lumaNS = lumaN + lumaS;
    float lumaWE = lumaW + lumaE;
    float subpixRcpRange = 1.0 / range;
    float subpixNSWE = lumaNS + lumaWE;
    float edgeHorz1 = ((-2.0) * lumaM) + lumaNS;
    float edgeVert1 = ((-2.0) * lumaM) + lumaWE;
    float lumaNESE = lumaNE + lumaSE;
    float lumaNWNE = lumaNW + lumaNE;
    float edgeHorz2 = ((-2.0) * lumaE) + lumaNESE;
    float edgeVert2 = ((-2.0) * lumaN) + lumaNWNE;
    float lumaNWSW = lumaNW + lumaSW;
    float lumaSWSE = lumaSW + lumaSE;
    float edgeHorz4 = (abs(edgeHorz1) * 2.0) + abs(edgeHorz2);
    float edgeVert4 = (abs(edgeVert1) * 2.0) + abs(edgeVert2);
    float edgeHorz3 = ((-2.0) * lumaW) + lumaNWSW;
    float edgeVert3 = ((-2.0) * lumaS) + lumaSWSE;
    float edgeHorz = abs(edgeHorz3) + edgeHorz4;
    float edgeVert = abs(edgeVert3) + edgeVert4;
    float subpixNWSWNESE = lumaNWSW + lumaNESE;
    float lengthSign = rcpFrame.x;
    bool horzSpan = edgeHorz >= edgeVert;
    float subpixA = (subpixNSWE * 2.0) + subpixNWSWNESE;
    if (!horzSpan)
    {
        lumaN = lumaW;
        lumaS = lumaE;
    }
    else
    {
        lengthSign = rcpFrame.y;
    }
    float subpixB = (subpixA * 0.083333335816860198974609375) - lumaM;
    float gradientN = lumaN - lumaM;
    float gradientS = lumaS - lumaM;
    float lumaNN = lumaN + lumaM;
    float lumaSS = lumaS + lumaM;
    bool pairN = abs(gradientN) >= abs(gradientS);
    float gradient = max(abs(gradientN), abs(gradientS));
    if (pairN)
    {
        lengthSign = -lengthSign;
    }
    float subpixC = clamp(abs(subpixB) * subpixRcpRange, 0.0, 1.0);
    vec2 posB = posM;
    vec2 _1349;
    if (horzSpan)
    {
        _1349 = vec2(rcpFrame.x, 0.0);
    }
    else
    {
        _1349 = vec2(0.0, rcpFrame.y);
    }
    vec2 offNP = _1349;
    if (!horzSpan)
    {
        posB.x += (lengthSign * 0.5);
    }
    else
    {
        posB.y += (lengthSign * 0.5);
    }
    if (!pairN)
    {
        lumaNN = lumaSS;
    }
    float gradientScaled = gradient * 0.25;
    float lumaMM = lumaM - (lumaNN * 0.5);
    bool lumaMLTZero = lumaMM < 0.0;
    vec2 posN = posB - (offNP * 1.0);
    vec2 posP = posB + (offNP * 1.0);
    vec4 param_9 = textureLod(uSource, posN, 0.0);
    float lumaEndN = luma(param_9) - (lumaNN * 0.5);
    vec4 param_10 = textureLod(uSource, posP, 0.0);
    float lumaEndP = luma(param_10) - (lumaNN * 0.5);
    bool doneN = abs(lumaEndN) >= gradientScaled;
    bool doneP = abs(lumaEndP) >= gradientScaled;
    for (int i = 1; i < 12; i++)
    {
        if (doneN && doneP)
        {
            break;
        }
        if (!doneN)
        {
            posN -= (offNP * _1453[i]);
            vec4 param_11 = textureLod(uSource, posN, 0.0);
            lumaEndN = luma(param_11) - (lumaNN * 0.5);
            doneN = abs(lumaEndN) >= gradientScaled;
        }
        if (!doneP)
        {
            posP += (offNP * _1453[i]);
            vec4 param_12 = textureLod(uSource, posP, 0.0);
            lumaEndP = luma(param_12) - (lumaNN * 0.5);
            doneP = abs(lumaEndP) >= gradientScaled;
        }
    }
    float _1502;
    if (horzSpan)
    {
        _1502 = posM.x - posN.x;
    }
    else
    {
        _1502 = posM.y - posN.y;
    }
    float dstN = _1502;
    float _1519;
    if (horzSpan)
    {
        _1519 = posP.x - posM.x;
    }
    else
    {
        _1519 = posP.y - posM.y;
    }
    float dstP = _1519;
    bool goodSpanN = (lumaEndN < 0.0) != lumaMLTZero;
    bool goodSpanP = (lumaEndP < 0.0) != lumaMLTZero;
    float spanLength = dstP + dstN;
    bool directionN = dstN < dstP;
    float dst = min(dstN, dstP);
    bool goodSpan = directionN ? goodSpanN : goodSpanP;
    float pixelOffset = 0.5 - (dst / spanLength);
    float subpixD = ((-2.0) * subpixC) + 3.0;
    float subpixE = subpixC * subpixC;
    float subpixF = subpixD * subpixE;
    float subpixH = (subpixF * subpixF) * subpixQuality;
    float pixelOffsetSubpix = max(goodSpan ? pixelOffset : 0.0, subpixH);
    if (!horzSpan)
    {
        posM.x += (pixelOffsetSubpix * lengthSign);
    }
    else
    {
        posM.y += (pixelOffsetSubpix * lengthSign);
    }
    return textureLod(uSource, posM, 0.0);
}

float luminance(vec3 c)
{
    return dot(c, vec3(0.2125999927520751953125, 0.715200006961822509765625, 0.072200000286102294921875));
}

vec4 bloomDown()
{
    vec2 t = sp.texel.zw;
    vec4 a = textureLod(uSource, vUV + (t * vec2(-2.0, 2.0)), 0.0);
    vec4 b = textureLod(uSource, vUV + (t * vec2(0.0, 2.0)), 0.0);
    vec4 c = textureLod(uSource, vUV + (t * vec2(2.0)), 0.0);
    vec4 d = textureLod(uSource, vUV + (t * vec2(-2.0, 0.0)), 0.0);
    vec4 e = textureLod(uSource, vUV, 0.0);
    vec4 f = textureLod(uSource, vUV + (t * vec2(2.0, 0.0)), 0.0);
    vec4 g = textureLod(uSource, vUV + (t * vec2(-2.0)), 0.0);
    vec4 h = textureLod(uSource, vUV + (t * vec2(0.0, -2.0)), 0.0);
    vec4 i = textureLod(uSource, vUV + (t * vec2(2.0, -2.0)), 0.0);
    vec4 j = textureLod(uSource, vUV + (t * vec2(-1.0, 1.0)), 0.0);
    vec4 k = textureLod(uSource, vUV + (t * vec2(1.0)), 0.0);
    vec4 l = textureLod(uSource, vUV + (t * vec2(-1.0)), 0.0);
    vec4 m = textureLod(uSource, vUV + (t * vec2(1.0, -1.0)), 0.0);
    vec4 box0 = (((a + b) + d) + e) * 0.25;
    vec4 box1 = (((b + c) + e) + f) * 0.25;
    vec4 box2 = (((d + e) + g) + h) * 0.25;
    vec4 box3 = (((e + f) + h) + i) * 0.25;
    vec4 box4 = (((j + k) + l) + m) * 0.25;
    vec4 w = vec4(0.125);
    float wc = 0.5;
    if (sp.params[0].x > 0.5)
    {
        vec3 param = box0.xyz;
        vec3 param_1 = box1.xyz;
        vec3 param_2 = box2.xyz;
        vec3 param_3 = box3.xyz;
        w /= (vec4(1.0) + vec4(luminance(param), luminance(param_1), luminance(param_2), luminance(param_3)));
        vec3 param_4 = box4.xyz;
        wc /= (1.0 + luminance(param_4));
        float sum = (((w.x + w.y) + w.z) + w.w) + wc;
        w /= vec4(sum);
        wc /= sum;
    }
    return ((((box0 * w.x) + (box1 * w.y)) + (box2 * w.z)) + (box3 * w.w)) + (box4 * wc);
}

vec4 tent(sampler2D tex, vec2 uv, vec2 t)
{
    vec4 s = textureLod(tex, uv, 0.0) * 4.0;
    s += ((((textureLod(tex, uv + vec2(t.x, 0.0), 0.0) + textureLod(tex, uv - vec2(t.x, 0.0), 0.0)) + textureLod(tex, uv + vec2(0.0, t.y), 0.0)) + textureLod(tex, uv - vec2(0.0, t.y), 0.0)) * 2.0);
    s += (((textureLod(tex, uv + t, 0.0) + textureLod(tex, uv - t, 0.0)) + textureLod(tex, uv + vec2(t.x, -t.y), 0.0)) + textureLod(tex, uv + vec2(-t.x, t.y), 0.0));
    return s * 0.0625;
}

vec4 bloomUp()
{
    vec2 param = vUV;
    vec2 param_1 = sp.texel.zw;
    return mix(textureLod(uAux0, vUV, 0.0), tent(uSource, param, param_1), vec4(sp.params[0].x));
}

vec2 logLuminance(vec4 c, vec2 range)
{
    float w = clamp(c.w, 0.0, 1.0);
    vec3 param = c.xyz;
    float L = luminance(param) / clamp(c.w, 9.9999997473787516355514526367188e-05, 1.0);
    return vec2(w * clamp(log2(max(L, 9.999999717180685365747194737196e-10)), range.x, range.y), w);
}

vec4 luminanceReduce()
{
    vec2 t = sp.texel.zw;
    vec4 s0 = textureLod(uSource, vUV + vec2(-t.x, -t.y), 0.0);
    vec4 s1 = textureLod(uSource, vUV + vec2(t.x, -t.y), 0.0);
    vec4 s2 = textureLod(uSource, vUV + vec2(-t.x, t.y), 0.0);
    vec4 s3 = textureLod(uSource, vUV + vec2(t.x, t.y), 0.0);
    if (sp.params[0].x > 0.5)
    {
        vec2 range = sp.params[0].yz;
        vec4 param = s0;
        vec2 param_1 = range;
        vec4 param_2 = s1;
        vec2 param_3 = range;
        vec4 param_4 = s2;
        vec2 param_5 = range;
        vec4 param_6 = s3;
        vec2 param_7 = range;
        vec2 r = ((logLuminance(param, param_1) + logLuminance(param_2, param_3)) + logLuminance(param_4, param_5)) + logLuminance(param_6, param_7);
        return vec4(r * 0.25, 0.0, 1.0);
    }
    return vec4((((s0.xy + s1.xy) + s2.xy) + s3.xy) * 0.25, 0.0, 1.0);
}

vec4 adapt()
{
    vec4 m = textureLod(uSource, vec2(0.5), 0.0);
    float prev = textureLod(uAux0, vec2(0.5), 0.0).x;
    float lo = sp.params[0].y;
    float hi = sp.params[0].z;
    float rate = sp.params[0].w;
    float _2126;
    if (m.y > 9.9999997473787516355514526367188e-05)
    {
        _2126 = clamp(sp.params[0].x - (m.x / m.y), lo, hi);
    }
    else
    {
        float _2143;
        if (rate >= 1.0)
        {
            _2143 = clamp(0.0, lo, hi);
        }
        else
        {
            _2143 = prev;
        }
        _2126 = _2143;
    }
    float target = _2126;
    float _2156;
    if (rate >= 1.0)
    {
        _2156 = target;
    }
    else
    {
        _2156 = mix(prev, target, rate);
    }
    float ev = _2156;
    return vec4(clamp(ev, lo, hi), 0.0, 0.0, 1.0);
}

void volumetricRay(vec2 uv, inout vec3 start, out vec3 dir, out float rayLength)
{
    vec2 param = uv;
    float depth = depthAt(param);
    vec3 _2442;
    if (sp.projection.z > 0.5)
    {
        vec2 param_1 = uv;
        float param_2 = 0.0;
        _2442 = viewPosition(param_1, param_2);
    }
    else
    {
        _2442 = vec3(0.0);
    }
    start = _2442;
    vec2 param_3 = uv;
    float param_4 = min(depth, 1.0);
    vec3 toEnd = viewPosition(param_3, param_4) - start;
    float endLength = length(toEnd);
    vec3 _2465;
    if (endLength > 9.9999999747524270787835121154785e-07)
    {
        _2465 = toEnd / vec3(endLength);
    }
    else
    {
        _2465 = vec3(0.0, 0.0, -1.0);
    }
    dir = _2465;
    float _2477;
    if (depth >= 1.0)
    {
        _2477 = sp.params[1].w;
    }
    else
    {
        _2477 = min(endLength, sp.params[1].w);
    }
    rayLength = _2477;
}

float fogAmount(float d)
{
    if (sp.params[2].z > 0.5)
    {
        return 1.0 - exp((-sp.params[2].w) * d);
    }
    return clamp((d - sp.params[3].x) * sp.params[3].y, 0.0, 1.0);
}

vec4 volumetric()
{
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 param = cell;
    vec2 param_1 = depthPixelUV(param);
    vec3 param_2;
    vec3 param_3;
    float param_4;
    volumetricRay(param_1, param_2, param_3, param_4);
    vec3 start = param_2;
    vec3 dir = param_3;
    float rayLength = param_4;
    int count = int(sp.params[3].z + 0.5);
    float _2539;
    if (count > 0)
    {
        _2539 = sp.shadowRect[count - 1].z;
    }
    else
    {
        _2539 = 0.0;
    }
    float lastSplit = _2539;
    float marchLength = 0.0;
    if (count > 0)
    {
        float _2558;
        if (dir.z < (-9.9999999747524270787835121154785e-07))
        {
            _2558 = clamp((lastSplit + start.z) / (-dir.z), 0.0, rayLength);
        }
        else
        {
            _2558 = rayLength;
        }
        marchLength = _2558;
    }
    float param_5 = length(start);
    float previous = fogAmount(param_5);
    float param_6 = length(start + (dir * rayLength));
    float param_7 = length(start + (dir * marchLength));
    float visible = max(fogAmount(param_6) - fogAmount(param_7), 0.0);
    float endVisible = 1.0;
    if (marchLength > 0.0)
    {
        vec3 base[4];
        vec3 delta[4];
        for (int c = 0; c < 4; c++)
        {
            base[c] = (sp.shadowMatrix[c] * vec4(start, 1.0)).xyz;
            delta[c] = (sp.shadowMatrix[c] * vec4(dir, 0.0)).xyz;
        }
        int steps = max(int(sp.params[2].y + 0.5), 1);
        float stepLength = marchLength / float(steps);
        ivec2 pixel = ivec2(cell);
        float jitter = (_2657[(pixel.x & 3) + ((pixel.y & 3) << 2)] + 0.5) * 0.0625;
        bool _2674 = sp.projection.z < 0.5;
        bool _2680;
        if (_2674)
        {
            _2680 = sp.params[2].z > 0.5;
        }
        else
        {
            _2680 = _2674;
        }
        bool exponential = _2680;
        float _2683;
        if (exponential)
        {
            _2683 = exp((-sp.params[2].w) * stepLength);
        }
        else
        {
            _2683 = 1.0;
        }
        float decay = _2683;
        float transmit = 1.0;
        float weight;
        for (int i = 0; i < steps; i++)
        {
            if (exponential)
            {
                weight = transmit * (1.0 - decay);
                transmit *= decay;
            }
            else
            {
                float param_8 = length(start + (dir * (float(i + 1) * stepLength)));
                float next = fogAmount(param_8);
                weight = max(next - previous, 0.0);
                previous = next;
            }
            bool _2735 = weight <= 0.0;
            bool _2742;
            if (_2735)
            {
                _2742 = i < (steps - 1);
            }
            else
            {
                _2742 = _2735;
            }
            if (_2742)
            {
                continue;
            }
            float t = (float(i) + jitter) * stepLength;
            float viewDepth = -(start.z + (dir.z * t));
            int c_1 = 0;
            for (;;)
            {
                bool _2771 = c_1 < (count - 1);
                bool _2779;
                if (_2771)
                {
                    _2779 = viewDepth > sp.shadowRect[c_1].z;
                }
                else
                {
                    _2779 = _2771;
                }
                if (_2779)
                {
                    c_1++;
                    continue;
                }
                else
                {
                    break;
                }
            }
            vec3 p = base[c_1] + (delta[c_1] * t);
            float v = 1.0;
            bool _2795 = viewDepth < lastSplit;
            bool _2801;
            if (_2795)
            {
                _2801 = p.z < 1.0;
            }
            else
            {
                _2801 = _2795;
            }
            if (_2801)
            {
                vec2 low = sp.shadowRect[c_1].xy;
                vec3 _2827 = vec3(clamp(p.xy, low, low + vec2(sp.params[3].w)), p.z);
                v = texture(uShadow, vec3(_2827.xy, _2827.z));
            }
            visible += (weight * v);
            endVisible = v;
        }
        if (marchLength < rayLength)
        {
            endVisible = 1.0;
        }
    }
    return vec4(visible, endVisible, rayLength, 0.0);
}

vec4 volumetricTexel(vec2 cell)
{
    return textureLod(uSource, (cell + vec2(0.5)) * sp.texel.xy, 0.0);
}

float fogAt(vec3 start, float t)
{
    float param = length(start - vec3(0.0, 0.0, t));
    return fogAmount(param);
}

float volumetricTolerance(float rayLength)
{
    return (0.100000001490116119384765625 * rayLength) + 0.100000001490116119384765625;
}

float carryScatter(vec4 tap, vec3 start, float fogEnd)
{
    vec3 param = start;
    float param_1 = tap.z;
    return tap.x + (tap.y * (fogEnd - fogAt(param, param_1)));
}

vec4 volumetricBlur()
{
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 param = cell;
    float rayLength = volumetricTexel(param).z;
    vec3 _2879;
    if (sp.projection.z > 0.5)
    {
        vec2 param_1 = cell;
        vec2 param_2 = depthPixelUV(param_1);
        float param_3 = 0.0;
        _2879 = viewPosition(param_2, param_3);
    }
    else
    {
        _2879 = vec3(0.0);
    }
    vec3 start = _2879;
    vec3 param_4 = start;
    float param_5 = rayLength;
    float fogEnd = fogAt(param_4, param_5);
    float param_6 = rayLength;
    float tolerance = volumetricTolerance(param_6);
    float scatter = 0.0;
    float endVisible = 0.0;
    float weight = 0.0;
    for (int y = -2; y <= 2; y++)
    {
        for (int x = -2; x <= 2; x++)
        {
            vec2 param_7 = cell + vec2(float(x), float(y));
            vec4 tap = volumetricTexel(param_7);
            float k = ((abs(x) == 2) ? 0.5 : 1.0) * ((abs(y) == 2) ? 0.5 : 1.0);
            float w = k * max(0.0, 1.0 - (abs(tap.z - rayLength) / tolerance));
            vec4 param_8 = tap;
            vec3 param_9 = start;
            float param_10 = fogEnd;
            scatter += (carryScatter(param_8, param_9, param_10) * w);
            endVisible += (tap.y * w);
            weight += w;
        }
    }
    return vec4(scatter / weight, endVisible / weight, rayLength, 0.0);
}

float phaseHG(float cosTheta, float g)
{
    float d = (1.0 + (g * g)) - ((2.0 * g) * cosTheta);
    return (1.0 - (g * g)) / ((12.56637096405029296875 * d) * sqrt(max(d, 9.9999999747524270787835121154785e-07)));
}

vec4 volumetricApply()
{
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 param = (cell + vec2(0.5)) * sp.texel.zw;
    vec3 param_1;
    vec3 param_2;
    float param_3;
    volumetricRay(param, param_1, param_2, param_3);
    vec3 start = param_1;
    vec3 dir = param_2;
    float rayLength = param_3;
    vec3 param_4 = start;
    float param_5 = rayLength;
    float fogEnd = fogAt(param_4, param_5);
    float param_6 = rayLength;
    float tolerance = volumetricTolerance(param_6);
    float scale = max(sp.params[2].x, 1.0);
    vec2 coord = cell / vec2(scale);
    vec2 base = floor(coord);
    vec2 f = coord - base;
    float sum = 0.0;
    float weight = 0.0;
    float nearest = 0.0;
    float best = 1000000015047466219876688855040.0;
    float _3087;
    float _3099;
    for (int j = 0; j < 2; j++)
    {
        for (int i = 0; i < 2; i++)
        {
            vec4 tap = textureLod(uSource, ((base + vec2(float(i), float(j))) + vec2(0.5)) * sp.texel.xy, 0.0);
            vec4 param_7 = tap;
            vec3 param_8 = start;
            float param_9 = fogEnd;
            float scatter = carryScatter(param_7, param_8, param_9);
            float _distance = abs(tap.z - rayLength);
            if (i == 0)
            {
                _3087 = 1.0 - f.x;
            }
            else
            {
                _3087 = f.x;
            }
            if (j == 0)
            {
                _3099 = 1.0 - f.y;
            }
            else
            {
                _3099 = f.y;
            }
            float bilinear = _3087 * _3099;
            float w = bilinear * max(0.0, 1.0 - (_distance / tolerance));
            sum += (scatter * w);
            weight += w;
            if (_distance < best)
            {
                best = _distance;
                nearest = scatter;
            }
        }
    }
    float _3140;
    if (weight > 9.9999997473787516355514526367188e-05)
    {
        _3140 = sum / weight;
    }
    else
    {
        _3140 = nearest;
    }
    vec3 param_10 = start;
    float param_11 = 0.0;
    float scattered = clamp(_3140, 0.0, fogEnd - fogAt(param_10, param_11));
    float param_12 = dot(dir, sp.params[0].xyz);
    float param_13 = sp.params[0].w;
    float phase = phaseHG(param_12, param_13);
    return vec4(sp.params[1].xyz * (phase * scattered), 0.0);
}

vec4 taaCompress(inout vec4 c)
{
    c = max(c, vec4(0.0));
    vec3 param = c.xyz;
    return c / vec4(1.0 + luminance(param));
}

vec3 toYCoCg(vec3 c)
{
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}

vec4 historySample(vec2 uv)
{
    vec2 position = uv / sp.texel.xy;
    vec2 center = floor(position - vec2(0.5)) + vec2(0.5);
    vec2 f = position - center;
    vec2 w0 = f * (vec2(-0.5) + (f * (vec2(1.0) - (f * 0.5))));
    vec2 w1 = vec2(1.0) + ((f * f) * (vec2(-2.5) + (f * 1.5)));
    vec2 w2 = f * (vec2(0.5) + (f * (vec2(2.0) - (f * 1.5))));
    vec2 w3 = (f * f) * (vec2(-0.5) + (f * 0.5));
    vec2 w12 = w1 + w2;
    vec2 p0 = (center - vec2(1.0)) * sp.texel.xy;
    vec2 p3 = (center + vec2(2.0)) * sp.texel.xy;
    vec2 p12 = (center + (w2 / w12)) * sp.texel.xy;
    vec4 sum = ((((textureLod(uAux0, vec2(p12.x, p0.y), 0.0) * (w12.x * w0.y)) + (textureLod(uAux0, vec2(p0.x, p12.y), 0.0) * (w0.x * w12.y))) + (textureLod(uAux0, p12, 0.0) * (w12.x * w12.y))) + (textureLod(uAux0, vec2(p3.x, p12.y), 0.0) * (w3.x * w12.y))) + (textureLod(uAux0, vec2(p12.x, p3.y), 0.0) * (w12.x * w3.y));
    float weight = ((((w12.x * w0.y) + (w0.x * w12.y)) + (w12.x * w12.y)) + (w3.x * w12.y)) + (w12.x * w3.y);
    return max(sum / vec4(weight), vec4(0.0));
}

vec3 fromYCoCg(vec3 c)
{
    return vec3((c.x + c.y) - c.z, c.x + c.z, (c.x - c.y) - c.z);
}

vec4 taaExpand(vec4 c)
{
    vec3 param = c.xyz;
    return c / vec4(max(1.0 - luminance(param), 3.0517578125e-05));
}

vec4 temporal()
{
    ivec2 size = textureSize(uSource, 0);
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec2 uv = (vec2(pixel) + vec2(0.5)) * sp.texel.xy;
    vec2 jitter = sp.params[0].xy;
    bool upscale = sp.params[1].w > 0.5;
    float kernel = 2.28999996185302734375;
    if (upscale)
    {
        vec2 p = (uv * vec2(size)) + jitter;
        pixel = ivec2(floor(p));
        jitter = fract(p) - vec2(0.5);
        kernel = sp.params[2].x;
    }
    vec4 m1 = vec4(0.0);
    vec4 m2 = vec4(0.0);
    vec4 filtered = vec4(0.0);
    float filterWeight = 0.0;
    float closest = 2.0;
    ivec2 closestPixel = pixel;
    for (int j = -1; j <= 1; j++)
    {
        for (int i = -1; i <= 1; i++)
        {
            ivec2 q = clamp(pixel + ivec2(i, j), ivec2(0), size - ivec2(1));
            vec4 param = texelFetch(uSource, q, 0);
            vec4 _3522 = taaCompress(param);
            vec4 c = _3522;
            vec3 param_1 = c.xyz;
            vec4 v = vec4(toYCoCg(param_1), c.w);
            m1 += v;
            m2 += (v * v);
            vec2 d = vec2(float(i), float(j)) - jitter;
            float w = exp((-kernel) * dot(d, d));
            filtered += (c * w);
            filterWeight += w;
            float depth = texelFetch(uDepth, q, 0).x;
            if (depth < closest)
            {
                closest = depth;
                closestPixel = q;
            }
        }
    }
    filtered /= vec4(filterWeight);
    vec2 velocity;
    if (closest >= 1.0)
    {
        vec4 previous = sp.invProjection * vec4((uv * 2.0) - vec2(1.0), 1.0, 1.0);
        vec2 _3606;
        if (previous.w > 9.9999999747524270787835121154785e-07)
        {
            _3606 = uv - (((previous.xy / vec2(previous.w)) * 0.5) + vec2(0.5));
        }
        else
        {
            _3606 = vec2(2.0);
        }
        velocity = _3606;
    }
    else
    {
        velocity = texelFetch(uAux1, closestPixel, 0).xy;
    }
    vec2 historyUV = uv - velocity;
    bool _3635 = sp.params[0].w > 0.5;
    bool _3643;
    if (_3635)
    {
        _3643 = all(greaterThanEqual(historyUV, vec2(0.0)));
    }
    else
    {
        _3643 = _3635;
    }
    bool _3649;
    if (_3643)
    {
        _3649 = all(lessThanEqual(historyUV, vec2(1.0)));
    }
    else
    {
        _3649 = _3643;
    }
    bool valid = _3649;
    vec4 result = filtered;
    if (valid)
    {
        vec2 param_2 = historyUV;
        vec4 param_3 = historySample(param_2);
        vec4 _3660 = taaCompress(param_3);
        vec4 history = _3660;
        vec4 mean = m1 / vec4(9.0);
        vec4 sigma = sqrt(max((m2 / vec4(9.0)) - (mean * mean), vec4(0.0))) * sp.params[1].x;
        vec3 param_4 = history.xyz;
        vec4 offset = vec4(toYCoCg(param_4), history.w) - mean;
        vec4 units = abs(offset) / max(sigma, vec4(1.0000000116860974230803549289703e-07));
        float t = max(max(units.x, units.y), max(units.z, units.w));
        if (t > 1.0)
        {
            vec4 clipped = mean + (offset / vec4(t));
            vec3 param_5 = clipped.xyz;
            history = vec4(fromYCoCg(param_5), clipped.w);
        }
        vec2 _3734;
        if (upscale)
        {
            _3734 = velocity / sp.texel.xy;
        }
        else
        {
            _3734 = velocity * vec2(size);
        }
        float speed = length(_3734);
        float blend = max(sp.params[0].z, sp.params[1].y * clamp(speed * sp.params[1].z, 0.0, 1.0));
        if (upscale)
        {
            blend = min(blend * clamp(1.5 - (3.0 * dot(jitter, jitter)), 0.300000011920928955078125, 1.5), 1.0);
        }
        result = mix(history, filtered, vec4(blend));
    }
    vec4 param_6 = max(result, vec4(0.0));
    return taaExpand(param_6);
}

vec3 acesFilm(vec3 x)
{
    return clamp((x * ((x * 2.5099999904632568359375) + vec3(0.02999999932944774627685546875))) / ((x * ((x * 2.4300000667572021484375) + vec3(0.589999973773956298828125))) + vec3(0.14000000059604644775390625)), vec3(0.0), vec3(1.0));
}

vec3 toDisplay(inout vec3 x)
{
    if (sp.params[0].w > 0.5)
    {
        vec3 param = x;
        x = acesFilm(param);
    }
    return pow(max(x, vec3(0.0)), vec3(0.4545454680919647216796875));
}

vec4 resolve()
{
    vec4 c = textureLod(uSource, vUV, 0.0);
    bool _2195 = sp.params[1].x > 0.0;
    bool _2202;
    if (_2195)
    {
        _2202 = c.w >= 0.999000012874603271484375;
    }
    else
    {
        _2202 = _2195;
    }
    if (_2202)
    {
        vec4 n = textureLodOffset(uSource, vUV, 0.0, ivec2(0, 1));
        vec4 s = textureLodOffset(uSource, vUV, 0.0, ivec2(0, -1));
        vec4 e = textureLodOffset(uSource, vUV, 0.0, ivec2(1, 0));
        vec4 w = textureLodOffset(uSource, vUV, 0.0, ivec2(-1, 0));
        vec4 lo = min(c, min(min(n, s), min(e, w)));
        vec4 hi = max(c, max(max(n, s), max(e, w)));
        vec3 param = hi.xyz - lo.xyz;
        vec3 param_1 = hi.xyz;
        float contrast = luminance(param) / max(luminance(param_1), 9.9999997473787516355514526367188e-05);
        float gain = (sp.params[1].x * (1.5 - contrast)) * step(0.999000012874603271484375, lo.w);
        vec3 detail = c.xyz - ((((n.xyz + s.xyz) + e.xyz) + w.xyz) * 0.25);
        vec4 _2281 = c;
        vec3 _2291 = clamp(_2281.xyz + (detail * gain), lo.xyz, hi.xyz);
        c.x = _2291.x;
        c.y = _2291.y;
        c.z = _2291.z;
    }
    float amount = sp.params[0].x;
    vec3 glow = vec3(0.0);
    if (amount > 0.0)
    {
        vec2 param_2 = vUV;
        vec2 param_3 = sp.texel.zw;
        glow = tent(uAux0, param_2, param_3).xyz * amount;
        vec4 _2316 = c;
        vec3 _2322 = (_2316.xyz * (1.0 - amount)) + glow;
        c.x = _2322.x;
        c.y = _2322.y;
        c.z = _2322.z;
    }
    float exposure = sp.params[0].y;
    if (sp.params[0].z > 0.5)
    {
        exposure *= exp2(textureLod(uAux1, vec2(0.5), 0.0).x);
    }
    float a = clamp(c.w, 0.0, 1.0);
    vec3 param_4 = (c.xyz / vec3(clamp(c.w, 9.9999997473787516355514526367188e-05, 1.0))) * exposure;
    vec3 _2359 = toDisplay(param_4);
    vec3 color = _2359 * a;
    if ((a < 1.0) && (amount > 0.0))
    {
        vec3 param_5 = glow * exposure;
        vec3 _2373 = toDisplay(param_5);
        color += (_2373 * (1.0 - a));
    }
    return vec4(color, a);
}

void main()
{
    int pass = int(sp.info.x + 0.5);
    if (pass == 0)
    {
        outColor = occlusion();
    }
    else
    {
        if (pass == 1)
        {
            outColor = occlusionBlur();
        }
        else
        {
            if (pass == 2)
            {
                outColor = antialias();
            }
            else
            {
                if (pass == 3)
                {
                    outColor = textureLod(uSource, vUV, 0.0);
                }
                else
                {
                    if (pass == 4)
                    {
                        outColor = bloomDown();
                    }
                    else
                    {
                        if (pass == 5)
                        {
                            outColor = bloomUp();
                        }
                        else
                        {
                            if (pass == 6)
                            {
                                outColor = luminanceReduce();
                            }
                            else
                            {
                                if (pass == 7)
                                {
                                    outColor = adapt();
                                }
                                else
                                {
                                    if (pass == 9)
                                    {
                                        outColor = volumetric();
                                    }
                                    else
                                    {
                                        if (pass == 10)
                                        {
                                            outColor = volumetricBlur();
                                        }
                                        else
                                        {
                                            if (pass == 11)
                                            {
                                                outColor = volumetricApply();
                                            }
                                            else
                                            {
                                                if (pass == 12)
                                                {
                                                    outColor = temporal();
                                                }
                                                else
                                                {
                                                    outColor = resolve();
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

)GLSL";

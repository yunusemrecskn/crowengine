#include "Scene/Reflection/ComponentRegistry.h"
#include "Scene/Reflection/JsonFields.h"
#include "Scene/Components/Components.h"
#include "Scene/Scene.h"
#include "Assets/AssetManager.h"
#include "Core/Log.h"
#include <algorithm>
#include <cmath>

// ══════════════════════════════════════════════════════════════════════════════
//  Yerleşik bileşenlerin kaydı (Faz B8)
//
//  Her bileşen burada bir kez tanımlanır: sahne dosyasındaki anahtarı, yükleme
//  sırası ve alanları (describe<T>). Alanlara sığmayan kısımlar (UI kutu
//  stilleri, shader parametreleri, animasyon izleri, script özellikleri)
//  afterWrite/afterRead ya da özel write/read kancalarıdır. Serializer bu
//  listeyi dolaşır; yeni bileşen = buraya bir girdi.
// ══════════════════════════════════════════════════════════════════════════════
using namespace SceneJson;

namespace {

// ── Animasyon adları ───────────────────────────────────────────────────────
const char* easeName(AnimEase e) {
    switch (e) {
    case AnimEase::In:     return "in";
    case AnimEase::Out:    return "out";
    case AnimEase::InOut:  return "inout";
    case AnimEase::Step:   return "step";
    case AnimEase::Back:   return "back";
    case AnimEase::Bounce: return "bounce";
    default:               return "linear";
    }
}
AnimEase readEase(const json& object, const std::string& ctx) {
    const std::string v = readString(object, "ease", "linear", ctx);
    for (AnimEase e : { AnimEase::Linear, AnimEase::In, AnimEase::Out, AnimEase::InOut,
                        AnimEase::Step, AnimEase::Back, AnimEase::Bounce })
        if (sameName(v, easeName(e))) return e;
    schemaError(ctx + ".ease", "unknown ease '" + v + "'");
}
const char* loopName(AnimLoop l) {
    return l == AnimLoop::Loop ? "loop" : (l == AnimLoop::PingPong ? "pingpong" : "none");
}

// ── Arayüz kutu stili (UIStyle) ─────────────────────────────────────────────
json uiStyleToJson(const UIStyle& s) {
    json j = {
        {"color", json::array({ s.color.r, s.color.g, s.color.b, s.color.a })},
        {"borderColor", json::array({ s.borderColor.r, s.borderColor.g, s.borderColor.b, s.borderColor.a })},
        {"borderWidth", s.borderWidth},
        {"cornerRadius", s.cornerRadius},
    };
    if (!s.texturePath.empty()) {
        j["texturePath"] = s.texturePath;
        j["slice"] = json::array({ s.slice.x, s.slice.y, s.slice.z, s.slice.w });
    }
    return j;
}
UIStyle readUIStyle(const json& parent, const char* key, const UIStyle& fallback,
                    const std::string& ctx) {
    const json* j = optionalObject(parent, key, ctx);
    if (!j) return fallback;
    const std::string c = ctx + "." + key;
    UIStyle s = fallback;
    s.color = readOptionalVector<4>(*j, "color", s.color, c);
    s.borderColor = readOptionalVector<4>(*j, "borderColor", s.borderColor, c);
    s.borderWidth = std::max(0.f, readFloat(*j, "borderWidth", s.borderWidth, c));
    s.cornerRadius = std::max(0.f, readFloat(*j, "cornerRadius", s.cornerRadius, c));
    s.texturePath = readString(*j, "texturePath", s.texturePath, c);
    s.slice = glm::max(readOptionalVector<4>(*j, "slice", s.slice, c), glm::vec4(0.f));
    s.textureID = s.texturePath.empty() ? 0u : AssetManager::loadTexture(s.texturePath);
    return s;
}


// Shader materyali: parametre yalnız x ise tek sayı, değilse 4'lü dizi.
void shaderParamsToJson(const ShaderMaterial& m, json& out) {
    if (!m.params.empty()) {
        json params = json::object();
        for (const auto& [name, v] : m.params)
            params[name] = (v.y == 0.f && v.z == 0.f && v.w == 0.f) ? json(v.x) : vec4ToJson(v);
        out["params"] = params;
    }
    if (!m.textures.empty()) out["textures"] = m.textures;
}
void readShaderParams(const json& jm, ShaderMaterial& m) {
    const std::string ctx = "entity.ShaderMaterial";
    if (const auto* params = optionalObject(jm, "params", ctx)) {
        for (auto it = params->begin(); it != params->end(); ++it) {
            const std::string pctx = ctx + ".params." + it.key();
            glm::vec4 v(0.f);
            if (it->is_number()) {
                v.x = it->get<float>();
            } else if (it->is_array() && !it->empty() && it->size() <= 4) {
                for (std::size_t i = 0; i < it->size(); ++i) {
                    if (!(*it)[i].is_number()) schemaError(pctx, "expected numbers");
                    v[static_cast<glm::length_t>(i)] = (*it)[i].get<float>();
                }
            } else {
                schemaError(pctx, "expected a number or an array of 1-4 numbers");
            }
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
                !std::isfinite(v.w))
                schemaError(pctx, "must be finite");
            m.params[it.key()] = v;
        }
    }
    if (const auto* textures = optionalObject(jm, "textures", ctx)) {
        for (auto it = textures->begin(); it != textures->end(); ++it) {
            if (!it->is_string()) schemaError(ctx + ".textures." + it.key(), "expected a string");
            m.textures[it.key()] = it->get<std::string>();
        }
    }
    ++m.revision;
}

// AnimationPlayer klipleri ve izleri
json animationsToJson(const std::vector<AnimationClip>& animations) {
    json anims = json::array();
    for (const AnimationClip& clip : animations) {
        json tracks = json::array();
        for (const AnimTrack& track : clip.tracks) {
            json keys = json::array();
            for (const AnimKey& key : track.keys) {
                json jk = { {"t", key.time} };
                if (track.events) jk["name"] = key.name;
                else {
                    jk["v"] = vec4ToJson(key.value);
                    if (key.ease != AnimEase::Linear) jk["ease"] = easeName(key.ease);
                }
                keys.push_back(std::move(jk));
            }
            json jt = { {"target", track.target}, {"keys", std::move(keys)} };
            if (track.events) jt["events"] = true;
            else jt["property"] = track.property;
            if (!track.enabled) jt["enabled"] = false;
            tracks.push_back(std::move(jt));
        }
        anims.push_back({ {"name", clip.name}, {"length", clip.length},
                          {"loop", loopName(clip.loop)}, {"tracks", std::move(tracks)} });
    }
    return anims;
}
void readAnimations(const json& ja, std::vector<AnimationClip>& animations) {
    const std::string ctx = "entity.AnimationPlayer";
    const auto it = ja.find("animations");
    if (it == ja.end()) return;
    if (!it->is_array()) schemaError(ctx + ".animations", "expected an array");
    for (size_t i = 0; i < it->size(); ++i) {
        const std::string actx = ctx + ".animations[" + std::to_string(i) + "]";
        const json& jclip = requireObject((*it)[i], actx);
        AnimationClip clip;
        clip.name = readString(jclip, "name", clip.name, actx);
        clip.length = std::max(0.01f, readFloat(jclip, "length", clip.length, actx));
        const std::string loop = readString(jclip, "loop", "none", actx);
        if (sameName(loop, "loop")) clip.loop = AnimLoop::Loop;
        else if (sameName(loop, "pingpong")) clip.loop = AnimLoop::PingPong;
        else if (sameName(loop, "none")) clip.loop = AnimLoop::None;
        else schemaError(actx + ".loop", "unknown loop mode '" + loop + "'");
        if (const auto jt = jclip.find("tracks"); jt != jclip.end()) {
            if (!jt->is_array()) schemaError(actx + ".tracks", "expected an array");
            for (size_t k = 0; k < jt->size(); ++k) {
                const std::string tctx = actx + ".tracks[" + std::to_string(k) + "]";
                const json& jtrack = requireObject((*jt)[k], tctx);
                AnimTrack track;
                track.target = readString(jtrack, "target", "", tctx);
                track.events = readBool(jtrack, "events", false, tctx);
                track.property = readString(jtrack, "property", "", tctx);
                track.enabled = readBool(jtrack, "enabled", true, tctx);
                if (const auto jk = jtrack.find("keys"); jk != jtrack.end()) {
                    if (!jk->is_array()) schemaError(tctx + ".keys", "expected an array");
                    for (size_t n = 0; n < jk->size(); ++n) {
                        const std::string kctx = tctx + ".keys[" + std::to_string(n) + "]";
                        const json& jkey = requireObject((*jk)[n], kctx);
                        AnimKey key;
                        key.time = std::max(0.f, readFloat(jkey, "t", 0.f, kctx));
                        key.value = readOptionalVector<4>(jkey, "v", key.value, kctx);
                        key.ease = readEase(jkey, kctx);
                        key.name = readString(jkey, "name", "", kctx);
                        track.keys.push_back(std::move(key));
                    }
                }
                track.sortKeys();
                clip.tracks.push_back(std::move(track));
            }
        }
        animations.push_back(std::move(clip));
    }
}

// Script
void writeScript([[maybe_unused]] entt::registry& reg, entt::entity e, json& ej) {
    // NativeScript — ad ve nesneye özel ayarlar (script henüz seçilmemişse ad boş)
    if (reg.all_of<NativeScriptComponent>(e)) {
        auto& ns = reg.get<NativeScriptComponent>(e);
        json script = { {"name", ns.scriptName} };
        if (!ns.propertyValues.empty()) {
            json props = json::object();
            for (const auto& [key, value] : ns.propertyValues) {
                switch (value.kind) {
                case ScriptValue::Kind::Bool:   props[key] = value.number.x > 0.5f; break;
                case ScriptValue::Kind::Number: props[key] = value.number.x; break;
                case ScriptValue::Kind::String: props[key] = value.text; break;
                case ScriptValue::Kind::Vec2:   props[key] = { value.number.x, value.number.y }; break;
                case ScriptValue::Kind::Vec4:
                    props[key] = { value.number.x, value.number.y, value.number.z, value.number.w };
                    break;
                }
            }
            script["properties"] = std::move(props);
        }
        ej["Script"] = std::move(script);
    }
}
void readScript([[maybe_unused]] Scene& scene, Entity e, const json& ej) {
    [[maybe_unused]] auto& reg = scene.getRegistry();
    // NativeScript — yalnız ad yüklenir; script ilk başlatılışında adıyla
    // bağlanır (Gameplay/ScriptSystem). Ad boşsa script henüz seçilmemiştir.
    if (const auto* js = optionalObject(ej, "Script", "entity")) {
        if (!js->contains("name"))
            schemaError("entity.Script", "missing script name");
        const std::string sname = readString(*js, "name", {}, "entity.Script");
        reg.emplace_or_replace<NativeScriptComponent>(e.getHandle()).scriptName = sname;
        if (const auto it = js->find("properties"); it != js->end()) {
            if (!it->is_object()) schemaError("entity.Script.properties", "expected an object");
            auto& ns = reg.get_or_emplace<NativeScriptComponent>(e.getHandle());
            for (const auto& [key, value] : it->items()) {
                ScriptValue v;
                if (value.is_boolean()) {
                    v.kind = ScriptValue::Kind::Bool;
                    v.number.x = value.get<bool>() ? 1.f : 0.f;
                } else if (value.is_number()) {
                    v.kind = ScriptValue::Kind::Number;
                    v.number.x = value.get<float>();
                } else if (value.is_string()) {
                    v.kind = ScriptValue::Kind::String;
                    v.text = value.get<std::string>();
                } else if (value.is_array() && (value.size() == 2 || value.size() == 4) &&
                           std::all_of(value.begin(), value.end(),
                                       [](const json& n) { return n.is_number(); })) {
                    v.kind = value.size() == 2 ? ScriptValue::Kind::Vec2 : ScriptValue::Kind::Vec4;
                    for (std::size_t i = 0; i < value.size(); ++i) v.number[static_cast<int>(i)] = value[i].get<float>();
                } else {
                    continue;   // bilinmeyen biçim: o ayar varsayılanda kalır
                }
                ns.propertyValues[key] = std::move(v);
            }
        }
    }
}

// Sahne dosyasındaki ad tabloları (genel alanların enum'ları).
std::vector<EnumName> blendNames() {
    return { { int(BlendMode::Mix), "mix" }, { int(BlendMode::Add), "add" },
             { int(BlendMode::Subtract), "subtract" }, { int(BlendMode::Multiply), "multiply" } };
}

std::vector<EnumName> filterNames() {
    return { { int(SamplerFilter::Default), "default" }, { int(SamplerFilter::Nearest), "nearest" },
             { int(SamplerFilter::Linear), "linear" } };
}
std::vector<EnumName> wrapNames() {
    return { { int(TextureWrap::Clamp), "clamp" }, { int(TextureWrap::Repeat), "repeat" },
             { int(TextureWrap::Mirror), "mirror" } };
}
std::vector<EnumName> alphaModeNames() {
    return { { int(AlphaMode3D::Opaque), "opaque" }, { int(AlphaMode3D::Cutout), "cutout" },
             { int(AlphaMode3D::Blend), "blend" }, { int(AlphaMode3D::Additive), "additive" } };
}
std::vector<EnumName> primitiveNames() {
    std::vector<EnumName> out;
    for (int i = 0; i < kPrimitiveShapeCount; ++i)
        out.push_back({ i, Primitives::key(static_cast<PrimitiveShape>(i)) });
    return out;
}

} // namespace

namespace ComponentRegistry {

std::vector<ComponentInfo> builtins() {
    // Sıra yükleme sırasıdır: fizik gövdesi çarpıştırıcılardan önce kurulur,
    // script en sona yakın bağlanır. Yazılan JSON'da anahtarlar sıralıdır.
    std::vector<ComponentInfo> out;
    int order = 0;
    // Etkin / görünür / işleme modu (C1.1): yalnız varsayılandan farklıysa bulunur.
    // "Bileşen ekle" menüsünde yoktur (adı yok); Inspector başlığından değişir.
    out.push_back(describe<EntityStateComponent>("State", order += 10, {
        CROWENGINE_FIELD(EntityStateComponent, enabled, "enabled").ifNotDefault(),
        CROWENGINE_FIELD(EntityStateComponent, visible, "visible").ifNotDefault(),
        CROWENGINE_FIELD(EntityStateComponent, processMode, "processMode").names({
            { int(ProcessMode::Inherit), "inherit" }, { int(ProcessMode::Pausable), "pausable" },
            { int(ProcessMode::Always), "always" }, { int(ProcessMode::WhenPaused), "whenPaused" },
            { int(ProcessMode::Disabled), "disabled" } }, "process mode").ifNotDefault(),
    }));
    {
        ComponentInfo info = describe<SpriteComponent>("Sprite", order += 10, {
            CROWENGINE_FIELD(SpriteComponent, texturePath, "texturePath"),
            CROWENGINE_FIELD(SpriteComponent, color, "color").animatable("Sprite rengi"),
            CROWENGINE_FIELD(SpriteComponent, size, "size"),
            CROWENGINE_FIELD(SpriteComponent, uvOffset, "uvOffset"),
            CROWENGINE_FIELD(SpriteComponent, uvSize, "uvSize"),
            CROWENGINE_FIELD(SpriteComponent, layer, "layer"),
            CROWENGINE_FIELD(SpriteComponent, flipX, "flipX").animatable("Yatay çevir"),
            CROWENGINE_FIELD(SpriteComponent, flipY, "flipY").animatable("Dikey çevir"),
            // Malzeme ayarları yalnız varsayılandan farklıysa yazılır: eski sahne
            // dosyaları kaydedilince değişmez.
            CROWENGINE_FIELD(SpriteComponent, blend, "blend").names(blendNames(), "blend mode").ifNotDefault(),
            CROWENGINE_FIELD(SpriteComponent, filter, "filter").names(filterNames(), "texture filter").ifNotDefault(),
            CROWENGINE_FIELD(SpriteComponent, wrap, "wrap").names(wrapNames(), "texture wrap").ifNotDefault(),
            CROWENGINE_FIELD(SpriteComponent, tiling, "tiling").ifNotDefault(),
            CROWENGINE_FIELD(SpriteComponent, normalMapPath, "normalMap").ifNotDefault(),
            CROWENGINE_FIELD(SpriteComponent, unshaded, "unshaded").ifNotDefault(),
            CROWENGINE_FIELD(SpriteComponent, sortOffset, "sortOffset").ifNotDefault(),
        });
        // "nineSlice" iki alanı taşır: anahtar varsa dokuz parça açık, değeri kenar payları.
        info.afterWrite = [](const void* c, json& out) {
            const auto& s = *static_cast<const SpriteComponent*>(c);
            if (s.nineSlice) out["nineSlice"] = vec4ToJson(s.sliceMargins);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& s = *static_cast<SpriteComponent*>(c);
            if (object.contains("nineSlice")) {
                s.nineSlice = true;
                s.sliceMargins = readOptionalVector<4>(object, "nineSlice", s.sliceMargins, "entity.Sprite");
            }
            if (!s.texturePath.empty()) s.textureID = AssetManager::loadTexture(s.texturePath);
            if (!s.normalMapPath.empty()) s.normalMapID = AssetManager::loadTexture(s.normalMapPath);
        };
        info.menu("Görünüm", "Sprite", "sprite", "sprite görsel resim image").entityIcon(30);
        info.animation("sprite", "Sprite");
        out.push_back(std::move(info));
    }
    out.push_back(describe<Light2DComponent>("Light2D", order += 10, {
        CROWENGINE_FIELD(Light2DComponent, color, "color").animatable("Işık rengi"),
        CROWENGINE_FIELD(Light2DComponent, energy, "energy").clampOnLoad(0.f).animatable("Işık gücü"),
        CROWENGINE_FIELD(Light2DComponent, radius, "radius").clampOnLoad(0.f).animatable("Işık yarıçapı"),
        CROWENGINE_FIELD(Light2DComponent, falloff, "falloff").clampOnLoad(0.01f),
        CROWENGINE_FIELD(Light2DComponent, height, "height").clampOnLoad(0.f),
        CROWENGINE_FIELD(Light2DComponent, shadows, "shadows"),
        CROWENGINE_FIELD(Light2DComponent, shadowSoftness, "shadowSoftness").clampOnLoad(0.f),
        CROWENGINE_FIELD(Light2DComponent, enabled, "enabled").animatable("Işık açık"),
        CROWENGINE_FIELD(Light2DComponent, layerMask, "layerMask").ifNotDefault(),
    }).menu("Işık", "Işık 2D", "light", "light ışık lamba aydınlatma gölge").entityIcon(60)
      .animation("light", "Işık"));
    out.push_back(describe<CanvasLayerComponent>("CanvasLayer", order += 10, {
        CROWENGINE_FIELD(CanvasLayerComponent, layer, "layer"),
        CROWENGINE_FIELD(CanvasLayerComponent, followCamera, "followCamera").ifNotDefault(),
    }).menu("Görünüm", "Tuval Katmanı", "layers", "canvas layer tuval katman hud ekran sabit ön plan"));
    {
        using Update = SubViewportComponent::Update;
        using Background = SubViewportComponent::Background;
        out.push_back(describe<SubViewportComponent>("SubViewport", order += 10, {
            CROWENGINE_FIELD(SubViewportComponent, width, "width").clampOnLoad(1.f, 4096.f),
            CROWENGINE_FIELD(SubViewportComponent, height, "height").clampOnLoad(1.f, 4096.f),
            CROWENGINE_FIELD(SubViewportComponent, camera, "camera").ifNotDefault(),
            CROWENGINE_FIELD(SubViewportComponent, zoom, "zoom").clampOnLoad(0.001f),
            CROWENGINE_FIELD(SubViewportComponent, update, "update").names({
                { int(Update::Always), "always" }, { int(Update::Once), "once" },
                { int(Update::Disabled), "disabled" } }, "viewport update").ifNotDefault(),
            CROWENGINE_FIELD(SubViewportComponent, background, "background").names({
                { int(Background::Scene), "scene" }, { int(Background::Transparent), "transparent" },
                { int(Background::Color), "color" } }, "viewport background").ifNotDefault(),
            CROWENGINE_FIELD(SubViewportComponent, clearColor, "clearColor").ifNotDefault(),
            CROWENGINE_FIELD(SubViewportComponent, postEffects, "postEffects").ifNotDefault(),
            CROWENGINE_FIELD(SubViewportComponent, drawUI, "drawUI").ifNotDefault(),
        }).menu("Görünüm", "Alt Görüntü", "camera", "subviewport viewport alt görüntü mini harita ayna ekran render doku"));
    }
    out.push_back(describe<ParallaxComponent>("Parallax", order += 10, {
        CROWENGINE_FIELD(ParallaxComponent, scrollScale, "scrollScale"),
        CROWENGINE_FIELD(ParallaxComponent, repeatSize, "repeatSize").clampOnLoad(0.f),
        CROWENGINE_FIELD(ParallaxComponent, autoScroll, "autoScroll"),
        CROWENGINE_FIELD(ParallaxComponent, relative, "relative").ifNotDefault(),
    }).menu("Görünüm", "Parallax", "move", "parallax arka plan katman derinlik kayma"));
    {
        ComponentInfo info = describe<ShaderMaterialComponent>("ShaderMaterial", order += 10, {
            CROWENGINE_FIELD(ShaderMaterialComponent, shaderPath, "shader"),
        });
        info.afterWrite = [](const void* c, json& out) {
            shaderParamsToJson(*static_cast<const ShaderMaterialComponent*>(c), out);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            readShaderParams(object, *static_cast<ShaderMaterialComponent*>(c));
        };
        info.menu("Görünüm", "Shader Materyali", "shader", "shader materyal material efekt dalga parlama");
        out.push_back(std::move(info));
    }
    {
        ComponentInfo info = describe<Polygon2DComponent>("Polygon2D", order += 10, {
            CROWENGINE_FIELD(Polygon2DComponent, points, "points"),
            CROWENGINE_FIELD(Polygon2DComponent, color, "color").animatable("Çokgen rengi"),
            CROWENGINE_FIELD(Polygon2DComponent, texturePath, "texturePath"),
            CROWENGINE_FIELD(Polygon2DComponent, textureOffset, "textureOffset"),
            CROWENGINE_FIELD(Polygon2DComponent, textureScale, "textureScale"),
            CROWENGINE_FIELD(Polygon2DComponent, textureRotation, "textureRotation"),
            CROWENGINE_FIELD(Polygon2DComponent, layer, "layer"),
            CROWENGINE_FIELD(Polygon2DComponent, blend, "blend").names(blendNames(), "blend mode"),
            CROWENGINE_FIELD(Polygon2DComponent, filter, "filter").names(filterNames(), "texture filter"),
            CROWENGINE_FIELD(Polygon2DComponent, wrap, "wrap").names(wrapNames(), "texture wrap"),
            CROWENGINE_FIELD(Polygon2DComponent, unshaded, "unshaded"),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& p = *static_cast<Polygon2DComponent*>(c);
            if (!p.texturePath.empty()) p.textureID = AssetManager::loadTexture(p.texturePath);
        };
        info.menu("Görünüm", "Çokgen", "polygon", "polygon çokgen şekil arazi").entityIcon(20);
        info.animation("polygon", "Şekil");
        out.push_back(std::move(info));
    }
    {
        using Joint = Line2DComponent::Joint;
        using Cap = Line2DComponent::Cap;
        const std::vector<EnumName> caps = { { int(Cap::None), "none" }, { int(Cap::Box), "box" },
                                             { int(Cap::Round), "round" } };
        ComponentInfo info = describe<Line2DComponent>("Line2D", order += 10, {
            CROWENGINE_FIELD(Line2DComponent, points, "points"),
            CROWENGINE_FIELD(Line2DComponent, width, "width").clampOnLoad(0.f).animatable("Çizgi kalınlığı"),
            CROWENGINE_FIELD(Line2DComponent, color, "color").animatable("Çizgi rengi"),
            CROWENGINE_FIELD(Line2DComponent, gradient, "gradient"),
            CROWENGINE_FIELD(Line2DComponent, endColor, "endColor"),
            CROWENGINE_FIELD(Line2DComponent, joint, "joint").names({ { int(Joint::Sharp), "sharp" },
                { int(Joint::Bevel), "bevel" }, { int(Joint::Round), "round" } }, "joint"),
            CROWENGINE_FIELD(Line2DComponent, beginCap, "beginCap").names(caps, "cap"),
            CROWENGINE_FIELD(Line2DComponent, endCap, "endCap").names(caps, "cap"),
            CROWENGINE_FIELD(Line2DComponent, closed, "closed"),
            CROWENGINE_FIELD(Line2DComponent, sharpLimit, "sharpLimit").clampOnLoad(1.f),
            CROWENGINE_FIELD(Line2DComponent, texturePath, "texturePath"),
            CROWENGINE_FIELD(Line2DComponent, textureMode, "textureMode").names({
                { int(Line2DComponent::TextureMode::Stretch), "stretch" },
                { int(Line2DComponent::TextureMode::Tile), "tile" } }, "texture mode"),
            CROWENGINE_FIELD(Line2DComponent, layer, "layer"),
            CROWENGINE_FIELD(Line2DComponent, blend, "blend").names(blendNames(), "blend mode"),
            CROWENGINE_FIELD(Line2DComponent, unshaded, "unshaded"),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& l = *static_cast<Line2DComponent*>(c);
            if (!l.texturePath.empty()) l.textureID = AssetManager::loadTexture(l.texturePath);
        };
        info.menu("Görünüm", "Çizgi", "line", "line çizgi yol ip lazer").entityIcon(10);
        info.animation("line", "Şekil");
        out.push_back(std::move(info));
    }
    out.push_back(describe<LightOccluder2DComponent>("LightOccluder2D", order += 10, {
        CROWENGINE_FIELD(LightOccluder2DComponent, points, "points"),
        CROWENGINE_FIELD(LightOccluder2DComponent, closed, "closed"),
        CROWENGINE_FIELD(LightOccluder2DComponent, frontLit, "frontLit"),
    }).menu("Işık", "Işık Engelleyici", "box", "occluder gölge engel duvar"));
    out.push_back(describe<CameraComponent>("Camera", order += 10, {
        CROWENGINE_FIELD(CameraComponent, zoom, "zoom").animatable("Kamera yakınlığı", 0.01f),
        CROWENGINE_FIELD(CameraComponent, nearPlane, "near"),
        CROWENGINE_FIELD(CameraComponent, farPlane, "far"),
        CROWENGINE_FIELD(CameraComponent, primary, "primary"),
        CROWENGINE_FIELD(CameraComponent, followTag, "followTag"),
        CROWENGINE_FIELD(CameraComponent, followOffset, "followOffset").animatable("Kamera kayması"),
        CROWENGINE_FIELD(CameraComponent, followSmoothing, "followSmoothing"),
        CROWENGINE_FIELD(CameraComponent, lookAhead, "lookAhead").ifNotDefault(),
        CROWENGINE_FIELD(CameraComponent, lookAheadSpeed, "lookAheadSpeed").clampOnLoad(1.f).ifNotDefault(),
        CROWENGINE_FIELD(CameraComponent, lookAheadSmoothing, "lookAheadSmoothing").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(CameraComponent, deadZone, "deadZone").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(CameraComponent, useLimits, "useLimits"),
        CROWENGINE_FIELD(CameraComponent, limits, "limits"),
    }).menu("Görünüm", "Kamera", "camera", "camera").entityIcon(80).animation("camera", "Kamera"));
    {
        ComponentInfo info = describe<TextComponent>("Text", order += 10, {
            CROWENGINE_FIELD(TextComponent, text, "text"),
            CROWENGINE_FIELD(TextComponent, fontPath, "fontPath"),
            CROWENGINE_FIELD(TextComponent, fontSize, "fontSize"),
            CROWENGINE_FIELD(TextComponent, color, "color").animatable("Metin rengi"),
            CROWENGINE_FIELD(TextComponent, scale, "scale").animatable("Metin ölçeği"),
            CROWENGINE_FIELD(TextComponent, layer, "layer"),
            CROWENGINE_FIELD(TextComponent, centered, "centered"),
            CROWENGINE_FIELD(TextComponent, screenSpace, "screenSpace"),
            CROWENGINE_FIELD(TextComponent, anchor, "anchor"),
            CROWENGINE_FIELD(TextComponent, unshaded, "unshaded").ifNotDefault(),
            CROWENGINE_FIELD(TextComponent, rich, "rich").ifNotDefault(),
            CROWENGINE_FIELD(TextComponent, wrapWidth, "wrapWidth").ifNotDefault().clampOnLoad(0.f),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& t = *static_cast<TextComponent*>(c);
            if (!t.fontPath.empty()) t.font = AssetManager::loadFont(t.fontPath, t.fontSize);
        };
        info.menu("Görünüm", "Metin", "text", "text yazı font").entityIcon(40);
        info.animation("text", "Metin");
        out.push_back(std::move(info));
    }
    // ── Arayüz. Kutu stilleri (UIStyle) iç içe nesnedir: kancayla yazılır. ──
    const std::vector<EnumName> aligns = { { int(UIAlign::Begin), "begin" },
                                           { int(UIAlign::Center), "center" },
                                           { int(UIAlign::End), "end" } };
    out.push_back(describe<UIRectComponent>("UIRect", order += 10, {
        CROWENGINE_FIELD(UIRectComponent, anchorMin, "anchorMin"),
        CROWENGINE_FIELD(UIRectComponent, anchorMax, "anchorMax"),
        CROWENGINE_FIELD(UIRectComponent, offsetMin, "offsetMin"),
        CROWENGINE_FIELD(UIRectComponent, offsetMax, "offsetMax"),
        CROWENGINE_FIELD(UIRectComponent, minSize, "minSize").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(UIRectComponent, expandX, "expandX").ifNotDefault(),
        CROWENGINE_FIELD(UIRectComponent, expandY, "expandY").ifNotDefault(),
        CROWENGINE_FIELD(UIRectComponent, visible, "visible").ifNotDefault(),
        CROWENGINE_FIELD(UIRectComponent, mouseFilter, "mouseFilter").names({
            { int(UIMouseFilter::Stop), "stop" }, { int(UIMouseFilter::Pass), "pass" },
            { int(UIMouseFilter::Ignore), "ignore" } }, "mouse filter").ifNotDefault(),
        CROWENGINE_FIELD(UIRectComponent, autoFocus, "autoFocus").ifNotDefault(),
        CROWENGINE_FIELD(UIRectComponent, tooltip, "tooltip").ifNotDefault(),
    }).menu("Arayüz", "Arayüz Yerleşimi", "ui-panel", "ui arayüz rect kutu çapa anchor").entityIcon(92));
    {
        ComponentInfo info = describe<UIPanelComponent>("UIPanel", order += 10, {});
        info.afterWrite = [](const void* c, json& out) {
            out["style"] = uiStyleToJson(static_cast<const UIPanelComponent*>(c)->style);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& p = *static_cast<UIPanelComponent*>(c);
            p.style = readUIStyle(object, "style", p.style, "entity.UIPanel");
        };
        info.menu("Arayüz", "Panel", "ui-panel", "ui panel zemin pencere kart").entityIcon(93);
        out.push_back(std::move(info));
    }
    out.push_back(describe<UILabelComponent>("UILabel", order += 10, {
        CROWENGINE_FIELD(UILabelComponent, text, "text"),
        CROWENGINE_FIELD(UILabelComponent, fontPath, "fontPath"),
        CROWENGINE_FIELD(UILabelComponent, fontSize, "fontSize").clampOnLoad(1.f),
        CROWENGINE_FIELD(UILabelComponent, color, "color"),
        CROWENGINE_FIELD(UILabelComponent, hAlign, "hAlign").names(aligns, "alignment"),
        CROWENGINE_FIELD(UILabelComponent, vAlign, "vAlign").names(aligns, "alignment"),
        CROWENGINE_FIELD(UILabelComponent, wrap, "wrap"),
        CROWENGINE_FIELD(UILabelComponent, rich, "rich").ifNotDefault(),
        CROWENGINE_FIELD(UILabelComponent, fit, "fit").ifNotDefault(),
    }).menu("Arayüz", "Etiket", "text", "ui label etiket yazı").entityIcon(94));
    {
        ComponentInfo info = describe<UIImageComponent>("UIImage", order += 10, {
            CROWENGINE_FIELD(UIImageComponent, texturePath, "texturePath"),
            CROWENGINE_FIELD(UIImageComponent, color, "color"),
            CROWENGINE_FIELD(UIImageComponent, keepAspect, "keepAspect"),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& im = *static_cast<UIImageComponent*>(c);
            if (!im.texturePath.empty()) im.textureID = AssetManager::loadTexture(im.texturePath);
        };
        info.menu("Arayüz", "Arayüz Resmi", "ui-image", "ui image resim ikon logo").entityIcon(95);
        out.push_back(std::move(info));
    }
    {
        ComponentInfo info = describe<UIButtonComponent>("UIButton", order += 10, {
            CROWENGINE_FIELD(UIButtonComponent, text, "text"),
            CROWENGINE_FIELD(UIButtonComponent, fontPath, "fontPath"),
            CROWENGINE_FIELD(UIButtonComponent, fontSize, "fontSize").clampOnLoad(1.f),
            CROWENGINE_FIELD(UIButtonComponent, textColor, "textColor"),
            CROWENGINE_FIELD(UIButtonComponent, focusColor, "focusColor"),
            CROWENGINE_FIELD(UIButtonComponent, disabled, "disabled"),
            CROWENGINE_FIELD(UIButtonComponent, toggleMode, "toggleMode"),
            CROWENGINE_FIELD(UIButtonComponent, toggled, "toggled"),
            CROWENGINE_FIELD(UIButtonComponent, clickSound, "clickSound").ifNotDefault(),
            CROWENGINE_FIELD(UIButtonComponent, action, "action").ifNotDefault(),
        });
        info.afterWrite = [](const void* c, json& out) {
            const auto& b = *static_cast<const UIButtonComponent*>(c);
            out["normal"] = uiStyleToJson(b.normal);
            out["hover"] = uiStyleToJson(b.hover);
            out["pressed"] = uiStyleToJson(b.pressed);
            out["disabledStyle"] = uiStyleToJson(b.disabledStyle);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& b = *static_cast<UIButtonComponent*>(c);
            const std::string ctx = "entity.UIButton";
            b.normal = readUIStyle(object, "normal", b.normal, ctx);
            b.hover = readUIStyle(object, "hover", b.hover, ctx);
            b.pressed = readUIStyle(object, "pressed", b.pressed, ctx);
            b.disabledStyle = readUIStyle(object, "disabledStyle", b.disabledStyle, ctx);
        };
        info.menu("Arayüz", "Düğme", "ui-button", "ui button düğme buton tıkla").entityIcon(100);
        out.push_back(std::move(info));
    }
    {
        ComponentInfo info = describe<UIProgressBarComponent>("UIProgressBar", order += 10, {
            CROWENGINE_FIELD(UIProgressBarComponent, value, "value"),
            CROWENGINE_FIELD(UIProgressBarComponent, minValue, "min"),
            CROWENGINE_FIELD(UIProgressBarComponent, maxValue, "max"),
            CROWENGINE_FIELD(UIProgressBarComponent, fillColor, "fillColor"),
            CROWENGINE_FIELD(UIProgressBarComponent, vertical, "vertical"),
            CROWENGINE_FIELD(UIProgressBarComponent, showPercent, "showPercent"),
            CROWENGINE_FIELD(UIProgressBarComponent, fontPath, "fontPath"),
            CROWENGINE_FIELD(UIProgressBarComponent, fontSize, "fontSize").clampOnLoad(1.f),
            CROWENGINE_FIELD(UIProgressBarComponent, textColor, "textColor"),
        });
        info.afterWrite = [](const void* c, json& out) {
            out["background"] = uiStyleToJson(static_cast<const UIProgressBarComponent*>(c)->background);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& pb = *static_cast<UIProgressBarComponent*>(c);
            pb.background = readUIStyle(object, "background", pb.background, "entity.UIProgressBar");
        };
        info.menu("Arayüz", "İlerleme Çubuğu", "ui-progress", "ui progress bar can yükleme çubuk").entityIcon(97);
        out.push_back(std::move(info));
    }
    out.push_back(describe<UISliderComponent>("UISlider", order += 10, {
        CROWENGINE_FIELD(UISliderComponent, value, "value"),
        CROWENGINE_FIELD(UISliderComponent, minValue, "min"),
        CROWENGINE_FIELD(UISliderComponent, maxValue, "max"),
        CROWENGINE_FIELD(UISliderComponent, step, "step").clampOnLoad(0.f),
        CROWENGINE_FIELD(UISliderComponent, trackColor, "trackColor"),
        CROWENGINE_FIELD(UISliderComponent, fillColor, "fillColor"),
        CROWENGINE_FIELD(UISliderComponent, knobColor, "knobColor"),
        CROWENGINE_FIELD(UISliderComponent, disabled, "disabled"),
    }).menu("Arayüz", "Kaydırıcı", "ui-slider", "ui slider kaydırıcı ses değer").entityIcon(99));
    out.push_back(describe<UICheckBoxComponent>("UICheckBox", order += 10, {
        CROWENGINE_FIELD(UICheckBoxComponent, text, "text"),
        CROWENGINE_FIELD(UICheckBoxComponent, fontPath, "fontPath"),
        CROWENGINE_FIELD(UICheckBoxComponent, fontSize, "fontSize").clampOnLoad(1.f),
        CROWENGINE_FIELD(UICheckBoxComponent, textColor, "textColor"),
        CROWENGINE_FIELD(UICheckBoxComponent, boxColor, "boxColor"),
        CROWENGINE_FIELD(UICheckBoxComponent, checkColor, "checkColor"),
        CROWENGINE_FIELD(UICheckBoxComponent, checked, "checked"),
        CROWENGINE_FIELD(UICheckBoxComponent, disabled, "disabled"),
    }).menu("Arayüz", "Onay Kutusu", "ui-check", "ui checkbox onay kutusu seçenek").entityIcon(98));
    {
        using Shape = GPUParticlesComponent::Shape;
        ComponentInfo info = describe<GPUParticlesComponent>("GPUParticles", order += 10, {
            CROWENGINE_FIELD(GPUParticlesComponent, emitting, "emitting"),
            CROWENGINE_FIELD(GPUParticlesComponent, amount, "amount").clampOnLoad(1.f, 200000.f),
            CROWENGINE_FIELD(GPUParticlesComponent, lifetime, "lifetime").clampOnLoad(0.01f),
            CROWENGINE_FIELD(GPUParticlesComponent, explosiveness, "explosiveness").clampOnLoad(0.f, 1.f),
            CROWENGINE_FIELD(GPUParticlesComponent, oneShot, "oneShot"),
            CROWENGINE_FIELD(GPUParticlesComponent, preprocess, "preprocess").clampOnLoad(0.f),
            CROWENGINE_FIELD(GPUParticlesComponent, speedScale, "speedScale"),
            CROWENGINE_FIELD(GPUParticlesComponent, seed, "seed"),
            CROWENGINE_FIELD(GPUParticlesComponent, shape, "shape").names({ { int(Shape::Point), "point" },
                { int(Shape::Circle), "circle" }, { int(Shape::Box), "box" } }, "shape"),
            CROWENGINE_FIELD(GPUParticlesComponent, extents, "extents"),
            CROWENGINE_FIELD(GPUParticlesComponent, direction, "direction"),
            CROWENGINE_FIELD(GPUParticlesComponent, spread, "spread"),
            CROWENGINE_FIELD(GPUParticlesComponent, speedMin, "speedMin"),
            CROWENGINE_FIELD(GPUParticlesComponent, speedMax, "speedMax"),
            CROWENGINE_FIELD(GPUParticlesComponent, gravity, "gravity"),
            CROWENGINE_FIELD(GPUParticlesComponent, damping, "damping").clampOnLoad(0.f),
            CROWENGINE_FIELD(GPUParticlesComponent, spinMin, "spinMin"),
            CROWENGINE_FIELD(GPUParticlesComponent, spinMax, "spinMax"),
            CROWENGINE_FIELD(GPUParticlesComponent, alignToVelocity, "alignToVelocity"),
            CROWENGINE_FIELD(GPUParticlesComponent, sizeStart, "sizeStart"),
            CROWENGINE_FIELD(GPUParticlesComponent, sizeEnd, "sizeEnd"),
            CROWENGINE_FIELD(GPUParticlesComponent, sizeRandom, "sizeRandom").clampOnLoad(0.f, 1.f),
            CROWENGINE_FIELD(GPUParticlesComponent, aspect, "aspect").clampOnLoad(0.01f, 100.f),
            CROWENGINE_FIELD(GPUParticlesComponent, colorStart, "colorStart"),
            CROWENGINE_FIELD(GPUParticlesComponent, colorEnd, "colorEnd"),
            CROWENGINE_FIELD(GPUParticlesComponent, texturePath, "texturePath"),
            CROWENGINE_FIELD(GPUParticlesComponent, layer, "layer").clampOnLoad(0.f, 15.f),
            CROWENGINE_FIELD(GPUParticlesComponent, blend, "blend").names(blendNames(), "blend mode"),
            CROWENGINE_FIELD(GPUParticlesComponent, unshaded, "unshaded"),
            CROWENGINE_FIELD(GPUParticlesComponent, preview, "preview"),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& gp = *static_cast<GPUParticlesComponent*>(c);
            if (!gp.texturePath.empty()) gp.textureID = AssetManager::loadTexture(gp.texturePath);
        };
        info.menu("Görünüm", "GPU Parçacıkları", "spark",
                  "gpu particles parçacık yağmur kar ateş patlama binlerce").entityIcon(50);
        out.push_back(std::move(info));
    }
    {
        ComponentInfo info = describe<AnimationPlayerComponent>("AnimationPlayer", order += 10, {
            CROWENGINE_FIELD(AnimationPlayerComponent, autoplay, "autoplay"),
            CROWENGINE_FIELD(AnimationPlayerComponent, speed, "speed"),
        });
        info.afterWrite = [](const void* c, json& out) {
            out["animations"] = animationsToJson(static_cast<const AnimationPlayerComponent*>(c)->animations);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            readAnimations(object, static_cast<AnimationPlayerComponent*>(c)->animations);
        };
        info.menu("Görünüm", "Animasyon Oynatıcı", "play",
                  "animation player zaman çizelgesi timeline anahtar kare keyframe");
        out.push_back(std::move(info));
    }
    out.push_back(describe<UILineEditComponent>("UILineEdit", order += 10, {
        CROWENGINE_FIELD(UILineEditComponent, text, "text"),
        CROWENGINE_FIELD(UILineEditComponent, placeholder, "placeholder"),
        CROWENGINE_FIELD(UILineEditComponent, fontPath, "fontPath"),
        CROWENGINE_FIELD(UILineEditComponent, fontSize, "fontSize").clampOnLoad(1.f),
        CROWENGINE_FIELD(UILineEditComponent, textColor, "textColor").ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, placeholderColor, "placeholderColor").ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, boxColor, "boxColor").ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, borderColor, "borderColor").ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, focusColor, "focusColor").ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, cornerRadius, "cornerRadius").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, maxLength, "maxLength").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, secret, "secret").ifNotDefault(),
        CROWENGINE_FIELD(UILineEditComponent, disabled, "disabled").ifNotDefault(),
    }).menu("Arayüz", "Metin Kutusu", "text", "ui line edit input metin kutusu yazı girişi isim parola").entityIcon(98));
    out.push_back(describe<UIThemeComponent>("UITheme", order += 10, {
        CROWENGINE_FIELD(UIThemeComponent, themePath, "themePath"),
    }).menu("Arayüz", "Arayüz Teması", "ui-panel", "ui theme tema stil görünüm yazı tipi renk").entityIcon(91));
    out.push_back(describe<UIDropdownComponent>("UIDropdown", order += 10, {
        CROWENGINE_FIELD(UIDropdownComponent, items, "items"),
        CROWENGINE_FIELD(UIDropdownComponent, selected, "selected"),
        CROWENGINE_FIELD(UIDropdownComponent, fontPath, "fontPath"),
        CROWENGINE_FIELD(UIDropdownComponent, fontSize, "fontSize").clampOnLoad(1.f),
        CROWENGINE_FIELD(UIDropdownComponent, textColor, "textColor").ifNotDefault(),
        CROWENGINE_FIELD(UIDropdownComponent, boxColor, "boxColor").ifNotDefault(),
        CROWENGINE_FIELD(UIDropdownComponent, hoverColor, "hoverColor").ifNotDefault(),
        CROWENGINE_FIELD(UIDropdownComponent, listColor, "listColor").ifNotDefault(),
        CROWENGINE_FIELD(UIDropdownComponent, highlightColor, "highlightColor").ifNotDefault(),
        CROWENGINE_FIELD(UIDropdownComponent, cornerRadius, "cornerRadius").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(UIDropdownComponent, disabled, "disabled").ifNotDefault(),
    }).menu("Arayüz", "Açılır Liste", "ui-button", "ui dropdown option açılır liste seçenek zorluk").entityIcon(98));
    out.push_back(describe<UITabsComponent>("UITabs", order += 10, {
        CROWENGINE_FIELD(UITabsComponent, current, "current").ifNotDefault(),
        CROWENGINE_FIELD(UITabsComponent, fontPath, "fontPath"),
        CROWENGINE_FIELD(UITabsComponent, fontSize, "fontSize").clampOnLoad(1.f),
        CROWENGINE_FIELD(UITabsComponent, textColor, "textColor").ifNotDefault(),
        CROWENGINE_FIELD(UITabsComponent, tabColor, "tabColor").ifNotDefault(),
        CROWENGINE_FIELD(UITabsComponent, activeColor, "activeColor").ifNotDefault(),
        CROWENGINE_FIELD(UITabsComponent, hoverColor, "hoverColor").ifNotDefault(),
        CROWENGINE_FIELD(UITabsComponent, tabHeight, "tabHeight").clampOnLoad(8.f).ifNotDefault(),
    }).menu("Arayüz", "Sekmeler", "ui-layout", "ui tabs sekme sayfa tab container ayarlar").entityIcon(96));
    out.push_back(describe<UIScrollComponent>("UIScroll", order += 10, {
        CROWENGINE_FIELD(UIScrollComponent, vertical, "vertical"),
        CROWENGINE_FIELD(UIScrollComponent, horizontal, "horizontal"),
        CROWENGINE_FIELD(UIScrollComponent, wheelStep, "wheelStep").clampOnLoad(1.f).ifNotDefault(),
        CROWENGINE_FIELD(UIScrollComponent, barWidth, "barWidth").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(UIScrollComponent, barColor, "barColor").ifNotDefault(),
        CROWENGINE_FIELD(UIScrollComponent, followFocus, "followFocus").ifNotDefault(),
    }).menu("Arayüz", "Kaydırma Kutusu", "ui-layout", "ui scroll kaydır liste kaydırma kutusu").entityIcon(97));
    {
        using Type = UIContainerComponent::Type;
        out.push_back(describe<UIContainerComponent>("UIContainer", order += 10, {
            CROWENGINE_FIELD(UIContainerComponent, type, "type").names({ { int(Type::VBox), "vbox" },
                { int(Type::HBox), "hbox" }, { int(Type::Grid), "grid" },
                { int(Type::Center), "center" }, { int(Type::Margin), "margin" } }, "container type"),
            CROWENGINE_FIELD(UIContainerComponent, spacing, "spacing").clampOnLoad(0.f),
            CROWENGINE_FIELD(UIContainerComponent, padding, "padding").clampOnLoad(0.f),
            CROWENGINE_FIELD(UIContainerComponent, columns, "columns").clampOnLoad(1.f),
            CROWENGINE_FIELD(UIContainerComponent, align, "align").names(aligns, "alignment"),
        }).menu("Arayüz", "Kapsayıcı", "ui-layout", "ui container vbox hbox grid kutu dizi").entityIcon(96));
    }
    out.push_back(describe<AudioSourceComponent>("AudioSource", order += 10, {
        CROWENGINE_FIELD(AudioSourceComponent, filePath, "filePath"),
        CROWENGINE_FIELD(AudioSourceComponent, volume, "volume").animatable("Ses düzeyi", 0.f),
        CROWENGINE_FIELD(AudioSourceComponent, loop, "loop"),
        CROWENGINE_FIELD(AudioSourceComponent, playOnStart, "playOnStart"),
        CROWENGINE_FIELD(AudioSourceComponent, bus, "bus").names({
            { int(AudioBus::Master), "master" }, { int(AudioBus::Music), "music" },
            { int(AudioBus::SFX), "sfx" }, { int(AudioBus::UI), "ui" },
            { int(AudioBus::Ambient), "ambient" } }, "audio bus").ifNotDefault(),
        CROWENGINE_FIELD(AudioSourceComponent, positional, "positional").ifNotDefault(),
        CROWENGINE_FIELD(AudioSourceComponent, minDistance, "minDistance").ifNotDefault().clampOnLoad(0.f),
        CROWENGINE_FIELD(AudioSourceComponent, maxDistance, "maxDistance").ifNotDefault().clampOnLoad(0.f),
    }).menu("Ses", "Ses Kaynağı", "sound", "audio sound müzik").entityIcon(5).animation("audio", "Ses"));
    out.push_back(describe<RigidBodyComponent>("RigidBody", order += 10, {
        CROWENGINE_FIELD(RigidBodyComponent, type, "type").names({
            { int(RigidBodyComponent::BodyType::Static), "Static" },
            { int(RigidBodyComponent::BodyType::Dynamic), "Dynamic" },
            { int(RigidBodyComponent::BodyType::Kinematic), "Kinematic" } }, "body type"),
        CROWENGINE_FIELD(RigidBodyComponent, gravityScale, "gravityScale"),
        CROWENGINE_FIELD(RigidBodyComponent, fixedRotation, "fixedRotation"),
        CROWENGINE_FIELD(RigidBodyComponent, linearDamping, "linearDamping"),
        CROWENGINE_FIELD(RigidBodyComponent, angularDamping, "angularDamping"),
        CROWENGINE_FIELD(RigidBodyComponent, bullet, "bullet"),
        CROWENGINE_FIELD(RigidBodyComponent, canSleep, "canSleep"),
    }).menu("Fizik", "Fizik Gövdesi", "box", "rigidbody physics gövde"));
    out.push_back(describe<BoxColliderComponent>("BoxCollider", order += 10, {
        CROWENGINE_FIELD(BoxColliderComponent, offset, "offset"),
        CROWENGINE_FIELD(BoxColliderComponent, size, "size"),
        CROWENGINE_FIELD(BoxColliderComponent, density, "density"),
        CROWENGINE_FIELD(BoxColliderComponent, friction, "friction"),
        CROWENGINE_FIELD(BoxColliderComponent, restitution, "restitution"),
        CROWENGINE_FIELD(BoxColliderComponent, isSensor, "isSensor"),
        CROWENGINE_FIELD(BoxColliderComponent, categoryBits, "category"),
        CROWENGINE_FIELD(BoxColliderComponent, maskBits, "mask"),
        CROWENGINE_FIELD(BoxColliderComponent, oneWay, "oneWay").ifNotDefault(),
    }).menu("Fizik", "Kutu Çarpıştırıcı", "box", "box collider çarpışma"));
    out.push_back(describe<CircleColliderComponent>("CircleCollider", order += 10, {
        CROWENGINE_FIELD(CircleColliderComponent, offset, "offset"),
        CROWENGINE_FIELD(CircleColliderComponent, radius, "radius"),
        CROWENGINE_FIELD(CircleColliderComponent, density, "density"),
        CROWENGINE_FIELD(CircleColliderComponent, friction, "friction"),
        CROWENGINE_FIELD(CircleColliderComponent, restitution, "restitution"),
        CROWENGINE_FIELD(CircleColliderComponent, isSensor, "isSensor"),
        CROWENGINE_FIELD(CircleColliderComponent, categoryBits, "category"),
        CROWENGINE_FIELD(CircleColliderComponent, maskBits, "mask"),
    }).menu("Fizik", "Daire Çarpıştırıcı", "crosshair", "circle collider çarpışma"));
    out.push_back(describe<CapsuleColliderComponent>("CapsuleCollider", order += 10, {
        CROWENGINE_FIELD(CapsuleColliderComponent, offset, "offset"),
        CROWENGINE_FIELD(CapsuleColliderComponent, radius, "radius"),
        CROWENGINE_FIELD(CapsuleColliderComponent, height, "height"),
        CROWENGINE_FIELD(CapsuleColliderComponent, horizontal, "horizontal"),
        CROWENGINE_FIELD(CapsuleColliderComponent, density, "density"),
        CROWENGINE_FIELD(CapsuleColliderComponent, friction, "friction"),
        CROWENGINE_FIELD(CapsuleColliderComponent, restitution, "restitution"),
        CROWENGINE_FIELD(CapsuleColliderComponent, isSensor, "isSensor"),
        CROWENGINE_FIELD(CapsuleColliderComponent, categoryBits, "category"),
        CROWENGINE_FIELD(CapsuleColliderComponent, maskBits, "mask"),
    }).menu("Fizik", "Kapsül Çarpıştırıcı", "capsule", "capsule kapsül karakter collider çarpışma"));
    out.push_back(describe<PolygonColliderComponent>("PolygonCollider", order += 10, {
        CROWENGINE_FIELD(PolygonColliderComponent, points, "points"),
        CROWENGINE_FIELD(PolygonColliderComponent, density, "density"),
        CROWENGINE_FIELD(PolygonColliderComponent, friction, "friction"),
        CROWENGINE_FIELD(PolygonColliderComponent, restitution, "restitution"),
        CROWENGINE_FIELD(PolygonColliderComponent, isSensor, "isSensor"),
        CROWENGINE_FIELD(PolygonColliderComponent, oneWay, "oneWay"),
        CROWENGINE_FIELD(PolygonColliderComponent, categoryBits, "category"),
        CROWENGINE_FIELD(PolygonColliderComponent, maskBits, "mask"),
    }).menu("Fizik", "Çokgen Çarpıştırıcı", "polygon", "polygon çokgen collider çarpışma şekil"));
    out.push_back(describe<ChainColliderComponent>("ChainCollider", order += 10, {
        CROWENGINE_FIELD(ChainColliderComponent, points, "points"),
        CROWENGINE_FIELD(ChainColliderComponent, closed, "closed"),
        CROWENGINE_FIELD(ChainColliderComponent, friction, "friction"),
        CROWENGINE_FIELD(ChainColliderComponent, restitution, "restitution"),
        CROWENGINE_FIELD(ChainColliderComponent, oneWay, "oneWay"),
        CROWENGINE_FIELD(ChainColliderComponent, categoryBits, "category"),
        CROWENGINE_FIELD(ChainColliderComponent, maskBits, "mask"),
    }).menu("Fizik", "Kenar Çarpıştırıcı", "line", "chain edge kenar zincir arazi zemin collider"));
    out.push_back(describe<NavigationAgentComponent>("NavigationAgent", order += 10, {
        CROWENGINE_FIELD(NavigationAgentComponent, speed, "speed"),
        CROWENGINE_FIELD(NavigationAgentComponent, arriveDistance, "arriveDistance"),
        CROWENGINE_FIELD(NavigationAgentComponent, repathInterval, "repathInterval"),
        CROWENGINE_FIELD(NavigationAgentComponent, autoMove, "autoMove"),
        CROWENGINE_FIELD(NavigationAgentComponent, followTarget, "followTarget"),
        CROWENGINE_FIELD(NavigationAgentComponent, avoidance, "avoidance").ifNotDefault(),
        CROWENGINE_FIELD(NavigationAgentComponent, radius, "radius").ifNotDefault().clampOnLoad(0.f),
    }).menu("Davranış", "Yol Bulma Ajanı", "move", "navigation yol bulma pathfinding ajan kovala takip a*"));
    out.push_back(describe<NavigationObstacleComponent>("NavigationObstacle", order += 10, {
        CROWENGINE_FIELD(NavigationObstacleComponent, size, "size"),
        CROWENGINE_FIELD(NavigationObstacleComponent, radius, "radius").ifNotDefault().clampOnLoad(0.f),
        CROWENGINE_FIELD(NavigationObstacleComponent, enabled, "enabled").ifNotDefault(),
    }).menu("Davranış", "Yol Bulma Engeli", "box", "navigation obstacle engel yol bulma kapı sandık"));
    out.push_back(describe<PersistComponent>("Persist", order += 10, {
        CROWENGINE_FIELD(PersistComponent, id, "id").ifNotDefault(),
        CROWENGINE_FIELD(PersistComponent, transform, "transform").ifNotDefault(),
        CROWENGINE_FIELD(PersistComponent, components, "components").ifNotDefault(),
        CROWENGINE_FIELD(PersistComponent, removal, "removal").ifNotDefault(),
    }).menu("Davranış", "Kalıcı (kayda girer)", "box", "persist save kayıt kalıcı sandık kapı toplanan altın"));
    {
        ComponentInfo info = describe<Path2DComponent>("Path2D", order += 10, {
            CROWENGINE_FIELD(Path2DComponent, points, "points"),
            CROWENGINE_FIELD(Path2DComponent, closed, "closed").ifNotDefault(),
            CROWENGINE_FIELD(Path2DComponent, smooth, "smooth").ifNotDefault(),
        });
        // Bezier tutamaçları (C3.3): yalnız varsa, nokta başına [giriş.x, giriş.y, çıkış.x, çıkış.y].
        info.afterWrite = [](const void* c, json& out) {
            const auto& path = *static_cast<const Path2DComponent*>(c);
            if (!path.hasHandles()) return;
            json handles = json::array();
            for (const glm::vec4& h : path.handles) handles.push_back(vec4ToJson(h));
            out["handles"] = std::move(handles);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& path = *static_cast<Path2DComponent*>(c);
            const auto it = object.find("handles");
            if (it == object.end()) return;
            if (!it->is_array()) schemaError("entity.Path2D.handles", "expected an array");
            for (size_t i = 0; i < it->size(); ++i)
                path.handles.push_back(readVector<4>((*it)[i], "entity.Path2D.handles[" + std::to_string(i) + "]"));
            if (path.handles.size() != path.points.size()) path.handles.clear();   // eşleşmeyen: düz/yumuşak yol
        };
        info.menu("Davranış", "Yol", "line", "path yol rota devriye eğri hareketli platform ray");
        out.push_back(std::move(info));
    }
    {
        using EndMode = PathFollow2DComponent::EndMode;
        out.push_back(describe<PathFollow2DComponent>("PathFollow2D", order += 10, {
            CROWENGINE_FIELD(PathFollow2DComponent, progress, "progress").animatable("Yol ilerlemesi"),
            CROWENGINE_FIELD(PathFollow2DComponent, speed, "speed"),
            CROWENGINE_FIELD(PathFollow2DComponent, endMode, "endMode").names({
                { int(EndMode::Loop), "loop" }, { int(EndMode::PingPong), "pingPong" },
                { int(EndMode::Stop), "stop" } }, "path end mode").ifNotDefault(),
            CROWENGINE_FIELD(PathFollow2DComponent, rotate, "rotate").ifNotDefault(),
            CROWENGINE_FIELD(PathFollow2DComponent, offset, "offset").ifNotDefault(),
            CROWENGINE_FIELD(PathFollow2DComponent, path, "path").ifNotDefault(),
        }).menu("Davranış", "Yol Takipçisi", "move", "path follow yol takip rota devriye platform ilerle")
          .animation("path", "Yol"));
    }
    out.push_back(describe<CharacterBodyComponent>("CharacterBody", order += 10, {
        CROWENGINE_FIELD(CharacterBodyComponent, gravityScale, "gravityScale"),
        CROWENGINE_FIELD(CharacterBodyComponent, floorMaxAngle, "floorMaxAngle"),
        CROWENGINE_FIELD(CharacterBodyComponent, floorSnap, "floorSnap"),
        CROWENGINE_FIELD(CharacterBodyComponent, stopOnSlope, "stopOnSlope"),
        CROWENGINE_FIELD(CharacterBodyComponent, pushForce, "pushForce"),
    }).menu("Fizik", "Karakter Gövdesi", "capsule", "character karakter oyuncu move slide yürüme platform"));
    {
        using T = JointComponent::Type;
        out.push_back(describe<JointComponent>("Joint", order += 10, {
            CROWENGINE_FIELD(JointComponent, type, "type").names({ { int(T::Pin), "pin" },
                { int(T::Spring), "spring" }, { int(T::Rope), "rope" }, { int(T::Slider), "slider" },
                { int(T::Weld), "weld" }, { int(T::Wheel), "wheel" } }, "joint type"),
            CROWENGINE_FIELD(JointComponent, connectedTo, "connectedTo"),
            CROWENGINE_FIELD(JointComponent, anchor, "anchor"),
            CROWENGINE_FIELD(JointComponent, connectedAnchor, "connectedAnchor"),
            CROWENGINE_FIELD(JointComponent, collideConnected, "collideConnected"),
            CROWENGINE_FIELD(JointComponent, useLimits, "useLimits"),
            CROWENGINE_FIELD(JointComponent, lower, "lower"),
            CROWENGINE_FIELD(JointComponent, upper, "upper"),
            CROWENGINE_FIELD(JointComponent, motor, "motor"),
            CROWENGINE_FIELD(JointComponent, motorSpeed, "motorSpeed"),
            CROWENGINE_FIELD(JointComponent, maxMotorForce, "maxMotorForce"),
            CROWENGINE_FIELD(JointComponent, length, "length"),
            CROWENGINE_FIELD(JointComponent, stiffness, "stiffness"),
            CROWENGINE_FIELD(JointComponent, damping, "damping"),
            CROWENGINE_FIELD(JointComponent, axis, "axis"),
        }).menu("Fizik", "Eklem", "joint", "joint eklem menteşe yay ip ray tekerlek kaynak"));
    }
    out.push_back(describe<JointChainComponent>("JointChain", order += 10, {
        CROWENGINE_FIELD(JointChainComponent, end, "end"),
        CROWENGINE_FIELD(JointChainComponent, links, "links").clampOnLoad(1.f, 200.f),
        CROWENGINE_FIELD(JointChainComponent, slack, "slack").clampOnLoad(0.f, 2.f),
        CROWENGINE_FIELD(JointChainComponent, thickness, "thickness").clampOnLoad(1.f),
        CROWENGINE_FIELD(JointChainComponent, density, "density").clampOnLoad(0.f),
        CROWENGINE_FIELD(JointChainComponent, startAttach, "startAttach").ifNotDefault(),
        CROWENGINE_FIELD(JointChainComponent, endAttach, "endAttach").ifNotDefault(),
        CROWENGINE_FIELD(JointChainComponent, endFree, "endFree"),
        CROWENGINE_FIELD(JointChainComponent, linkTexture, "linkTexture").ifNotDefault(),
        CROWENGINE_FIELD(JointChainComponent, linkPrefab, "linkPrefab").ifNotDefault(),
        CROWENGINE_FIELD(JointChainComponent, line, "line"),
        CROWENGINE_FIELD(JointChainComponent, lineWidth, "lineWidth").clampOnLoad(0.f),
        CROWENGINE_FIELD(JointChainComponent, lineColor, "lineColor"),
        CROWENGINE_FIELD(JointChainComponent, layer, "layer"),
    }).menu("Fizik", "Zincir / İp köprü", "joint", "chain rope bridge zincir ip köprü halka sarkaç"));
    {
        // Aralık dışı değerler düzeltilir: tek bir alan bütün sahneyi açılmaz yapmasın.
        ComponentInfo info = describe<SpriteAnimationComponent>("SpriteAnimation", order += 10, {
            CROWENGINE_FIELD(SpriteAnimationComponent, frameCount, "frameCount").clampOnLoad(1.f),
            CROWENGINE_FIELD(SpriteAnimationComponent, currentFrame, "currentFrame"),
            CROWENGINE_FIELD(SpriteAnimationComponent, fps, "fps").clampOnLoad(0.f),
            CROWENGINE_FIELD(SpriteAnimationComponent, loop, "loop"),
            CROWENGINE_FIELD(SpriteAnimationComponent, playing, "playing"),
            CROWENGINE_FIELD(SpriteAnimationComponent, columns, "columns").clampOnLoad(1.f),
            CROWENGINE_FIELD(SpriteAnimationComponent, rows, "rows").clampOnLoad(1.f),
            CROWENGINE_FIELD(SpriteAnimationComponent, clip, "clip").ifNotDefault(),
            CROWENGINE_FIELD(SpriteAnimationComponent, margin, "margin").clampOnLoad(0.f).ifNotDefault(),
            CROWENGINE_FIELD(SpriteAnimationComponent, spacing, "spacing").clampOnLoad(0.f).ifNotDefault(),
        });
        // Adlı klipler (C0-2): klipsiz bileşende anahtar yazılmaz.
        info.afterWrite = [](const void* c, json& out) {
            const auto& a = *static_cast<const SpriteAnimationComponent*>(c);
            if (a.clips.empty()) return;
            json clips = json::array();
            for (const SpriteClip& clip : a.clips)
                clips.push_back({ {"name", clip.name}, {"frames", clip.frames},
                                  {"fps", clip.fps}, {"loop", clip.loop} });
            out["clips"] = std::move(clips);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& a = *static_cast<SpriteAnimationComponent*>(c);
            a.currentFrame = std::clamp(a.currentFrame, 0, a.frameCount - 1);
            a.clips.clear();
            const auto it = object.find("clips");
            if (it == object.end()) return;
            if (!it->is_array()) schemaError("entity.SpriteAnimation.clips", "expected an array");
            for (const json& jc : *it) {
                const std::string ctx = "entity.SpriteAnimation.clips";
                requireObject(jc, ctx);
                SpriteClip clip;
                clip.name = readString(jc, "name", clip.name, ctx);
                clip.frames = readIntArray(jc, "frames", ctx);
                for (int& f : clip.frames) f = std::max(0, f);
                clip.fps = std::max(0.f, readFloat(jc, "fps", clip.fps, ctx));
                clip.loop = readBool(jc, "loop", clip.loop, ctx);
                a.clips.push_back(std::move(clip));
            }
        };
        info.menu("Görünüm", "Animasyon", "play", "animation sprite sheet kare");
        out.push_back(std::move(info));
    }
    {
        // Özel kancalar: ad zorunlu, özellikler türünü dosyadan alır.
        ComponentInfo info = describe<NativeScriptComponent>("Script", order += 10, {});
        info.write = &writeScript;
        info.read = &readScript;
        info.menu("Davranış", "Script", "code", "script kod davranış");
        out.push_back(std::move(info));
    }
    {
        // Karolar alan tanımına sığmaz: boyu haritanın boyutuna uydurulur.
        ComponentInfo info = describe<TilemapComponent>("Tilemap", order += 10, {
            CROWENGINE_FIELD(TilemapComponent, tilesetPath, "tilesetPath"),
            CROWENGINE_FIELD(TilemapComponent, tilesetColumns, "tilesetColumns").clampOnLoad(1.f),
            CROWENGINE_FIELD(TilemapComponent, tilesetRows, "tilesetRows").clampOnLoad(1.f),
            CROWENGINE_FIELD(TilemapComponent, width, "width").clampOnLoad(1.f),
            CROWENGINE_FIELD(TilemapComponent, height, "height").clampOnLoad(1.f),
            CROWENGINE_FIELD(TilemapComponent, cellSize, "cellSize"),
            CROWENGINE_FIELD(TilemapComponent, layer, "layer"),
            CROWENGINE_FIELD(TilemapComponent, tint, "tint"),
            CROWENGINE_FIELD(TilemapComponent, generateColliders, "generateColliders"),
            CROWENGINE_FIELD(TilemapComponent, filter, "filter").names(filterNames(), "texture filter").ifNotDefault(),
            CROWENGINE_FIELD(TilemapComponent, castShadows, "castShadows").ifNotDefault(),
        });
        info.afterWrite = [](const void* c, json& out) {
            out["tiles"] = static_cast<const TilemapComponent*>(c)->tiles;   // vector<int> → JSON dizisi
        };
        info.afterRead = [](Scene&, Entity e, void* c, const json& object) {
            auto& tm = *static_cast<TilemapComponent*>(c);
            constexpr std::size_t maxTileCount = 16u * 1024u * 1024u;
            if (tm.cellSize <= 0.f) tm.cellSize = 32.f;
            const auto tileCount = static_cast<std::size_t>(tm.width)
                                 * static_cast<std::size_t>(tm.height);
            if (tileCount > maxTileCount)
                schemaError("entity.Tilemap", "tile count exceeds safety limit");

            tm.tiles = readIntArray(object, "tiles", "entity.Tilemap");
            // Boş dizi "henüz boyanmamış harita"dır. Boyu uymayan dizi (elle
            // düzenlenmiş dosya) kırpılır ya da boş hücrelerle tamamlanır.
            if (!tm.tiles.empty() && tm.tiles.size() != tileCount)
                LOG_WARN("Tilemap '" << e.getComponent<TagComponent>().name << "': hücre sayısı " << tm.tiles.size()
                         << ", beklenen " << tileCount << " — fazlası atıldı / eksiği boş");
            tm.tiles.resize(tileCount, 0);
            if (!tm.tilesetPath.empty())
                tm.tilesetTexture = AssetManager::loadTexture(tm.tilesetPath);
        };
        info.menu("Efekt ve harita", "Tilemap", "grid", "tilemap karo harita").entityIcon(70);
        out.push_back(std::move(info));
    }
    {
        ComponentInfo info = describe<ParticleEmitterComponent>("ParticleEmitter", order += 10, {
            CROWENGINE_FIELD(ParticleEmitterComponent, emitting, "emitting"),
            CROWENGINE_FIELD(ParticleEmitterComponent, emissionRate, "emissionRate").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitterComponent, maxParticles, "maxParticles").clampOnLoad(0.f, 1000000.f),
            CROWENGINE_FIELD(ParticleEmitterComponent, spawnRadius, "spawnRadius"),
            CROWENGINE_FIELD(ParticleEmitterComponent, lifeMin, "lifeMin").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitterComponent, lifeMax, "lifeMax"),
            CROWENGINE_FIELD(ParticleEmitterComponent, velMin, "velMin"),
            CROWENGINE_FIELD(ParticleEmitterComponent, velMax, "velMax"),
            CROWENGINE_FIELD(ParticleEmitterComponent, gravity, "gravity"),
            CROWENGINE_FIELD(ParticleEmitterComponent, sizeStart, "sizeStart"),
            CROWENGINE_FIELD(ParticleEmitterComponent, sizeEnd, "sizeEnd"),
            CROWENGINE_FIELD(ParticleEmitterComponent, colorStart, "colorStart"),
            CROWENGINE_FIELD(ParticleEmitterComponent, colorEnd, "colorEnd"),
            CROWENGINE_FIELD(ParticleEmitterComponent, texturePath, "texturePath"),
            CROWENGINE_FIELD(ParticleEmitterComponent, layer, "layer"),
            CROWENGINE_FIELD(ParticleEmitterComponent, preview, "preview"),
            CROWENGINE_FIELD(ParticleEmitterComponent, autoDestroy, "autoDestroy"),
            CROWENGINE_FIELD(ParticleEmitterComponent, blend, "blend").names(blendNames(), "blend mode").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitterComponent, unshaded, "unshaded").ifNotDefault(),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& p = *static_cast<ParticleEmitterComponent*>(c);
            p.lifeMax = std::max(p.lifeMin, p.lifeMax);
            if (!p.texturePath.empty()) p.textureID = AssetManager::loadTexture(p.texturePath);
        };
        info.menu("Efekt ve harita", "Parçacık Yayıcı", "spark", "particle efekt ateş").entityIcon(50);
        out.push_back(std::move(info));
    }
    {
        // Animasyon durum makinesi (C3.2): geçişler durum adlarıyla yazılır ("*" = herhangi biri).
        ComponentInfo info = describe<AnimationTreeComponent>("AnimationTree", order += 10, {
            CROWENGINE_FIELD(AnimationTreeComponent, start, "start"),
            CROWENGINE_FIELD(AnimationTreeComponent, active, "active").ifNotDefault(),
        });
        info.afterWrite = [](const void* c, json& out) {
            const auto& tree = *static_cast<const AnimationTreeComponent*>(c);
            json params = json::array(), states = json::array(), transitions = json::array();
            for (const AnimParam& p : tree.params)
                params.push_back({ {"name", p.name}, {"type", animParamTypeName(p.type)}, {"value", p.value} });
            for (const AnimState& st : tree.states) {
                json js = { {"name", st.name}, {"animation", st.animation}, {"pos", vec2ToJson(st.position)} };
                if (st.speed != 1.f) js["speed"] = st.speed;
                if (!st.blendParam.empty()) {
                    json points = json::array();
                    for (const AnimBlendPoint& bp : st.points) points.push_back({ {"at", bp.at}, {"animation", bp.animation} });
                    js["blend"] = st.blendParam;
                    js["points"] = std::move(points);
                }
                states.push_back(std::move(js));
            }
            auto stateName = [&](int i) -> std::string {
                return i >= 0 && i < static_cast<int>(tree.states.size()) ? tree.states[static_cast<size_t>(i)].name : "*";
            };
            for (const AnimTransition& tr : tree.transitions) {
                if (tr.to < 0 || tr.to >= static_cast<int>(tree.states.size())) continue;
                json conditions = json::array();
                for (const AnimCondition& cond : tr.conditions) {
                    json jc = { {"param", cond.param}, {"op", animCompareName(cond.op)} };
                    if (cond.op != AnimCompare::IsTrue && cond.op != AnimCompare::IsFalse) jc["value"] = cond.value;
                    conditions.push_back(std::move(jc));
                }
                json jt = { {"from", stateName(tr.from)}, {"to", stateName(tr.to)}, {"fade", tr.fade} };
                if (!conditions.empty()) jt["conditions"] = std::move(conditions);
                if (tr.atEnd) jt["atEnd"] = true;
                transitions.push_back(std::move(jt));
            }
            out["params"] = std::move(params);
            out["states"] = std::move(states);
            out["transitions"] = std::move(transitions);
        };
        info.afterRead = [](Scene&, Entity, void* c, const json& object) {
            auto& tree = *static_cast<AnimationTreeComponent*>(c);
            const std::string ctx = "entity.AnimationTree";
            auto array = [&](const char* key) -> const json* {
                const auto it = object.find(key);
                if (it == object.end()) return nullptr;
                if (!it->is_array()) schemaError(ctx + "." + key, "expected an array");
                return &*it;
            };
            if (const json* params = array("params"))
                for (size_t i = 0; i < params->size(); ++i) {
                    const std::string pctx = ctx + ".params[" + std::to_string(i) + "]";
                    const json& jp = requireObject((*params)[i], pctx);
                    AnimParam p;
                    p.name = readString(jp, "name", "", pctx);
                    const std::string type = readString(jp, "type", "bool", pctx);
                    if (!animParamTypeFromName(type, p.type)) schemaError(pctx + ".type", "unknown parameter type '" + type + "'");
                    p.value = readFloat(jp, "value", 0.f, pctx);
                    tree.params.push_back(std::move(p));
                }
            if (const json* states = array("states"))
                for (size_t i = 0; i < states->size(); ++i) {
                    const std::string sctx = ctx + ".states[" + std::to_string(i) + "]";
                    const json& js = requireObject((*states)[i], sctx);
                    AnimState st;
                    st.name = readString(js, "name", st.name, sctx);
                    st.animation = readString(js, "animation", "", sctx);
                    st.speed = readFloat(js, "speed", 1.f, sctx);
                    st.position = readOptionalVector<2>(js, "pos", st.position, sctx);
                    st.blendParam = readString(js, "blend", "", sctx);
                    if (const auto pts = js.find("points"); pts != js.end()) {
                        if (!pts->is_array()) schemaError(sctx + ".points", "expected an array");
                        for (size_t k = 0; k < pts->size(); ++k) {
                            const std::string bctx = sctx + ".points[" + std::to_string(k) + "]";
                            const json& jb = requireObject((*pts)[k], bctx);
                            st.points.push_back({ readFloat(jb, "at", 0.f, bctx), readString(jb, "animation", "", bctx) });
                        }
                        std::stable_sort(st.points.begin(), st.points.end(),
                                         [](const AnimBlendPoint& a, const AnimBlendPoint& b) { return a.at < b.at; });
                    }
                    tree.states.push_back(std::move(st));
                }
            if (const json* transitions = array("transitions"))
                for (size_t i = 0; i < transitions->size(); ++i) {
                    const std::string tctx = ctx + ".transitions[" + std::to_string(i) + "]";
                    const json& jt = requireObject((*transitions)[i], tctx);
                    AnimTransition tr;
                    const std::string from = readString(jt, "from", "*", tctx);
                    tr.from = from == "*" ? -1 : tree.findState(from);
                    tr.to = tree.findState(readString(jt, "to", "", tctx));
                    if ((from != "*" && tr.from < 0) || tr.to < 0) continue;   // silinmiş durum: geçiş atılır
                    tr.fade = std::max(0.f, readFloat(jt, "fade", tr.fade, tctx));
                    tr.atEnd = readBool(jt, "atEnd", false, tctx);
                    if (const auto conds = jt.find("conditions"); conds != jt.end()) {
                        if (!conds->is_array()) schemaError(tctx + ".conditions", "expected an array");
                        for (size_t k = 0; k < conds->size(); ++k) {
                            const std::string cctx = tctx + ".conditions[" + std::to_string(k) + "]";
                            const json& jc = requireObject((*conds)[k], cctx);
                            AnimCondition cond;
                            cond.param = readString(jc, "param", "", cctx);
                            const std::string op = readString(jc, "op", "true", cctx);
                            if (!animCompareFromName(op, cond.op)) schemaError(cctx + ".op", "unknown comparison '" + op + "'");
                            cond.value = readFloat(jc, "value", 0.f, cctx);
                            tr.conditions.push_back(std::move(cond));
                        }
                    }
                    tree.transitions.push_back(std::move(tr));
                }
        };
        info.menu("Görünüm", "Animasyon Ağacı", "play",
                  "animation tree state machine durum makinesi geçiş blend karışım");
        out.push_back(std::move(info));
    }

    // ── 3D ────────────────────────────────────────────────────────────────
    {
        ComponentInfo info = describe<MeshRendererComponent>("MeshRenderer", order += 10, {
            CROWENGINE_FIELD(MeshRendererComponent, source, "source").names({
                { int(MeshSource::Primitive), "primitive" }, { int(MeshSource::Model), "model" } }, "mesh source"),
            CROWENGINE_FIELD(MeshRendererComponent, primitive, "primitive").names(primitiveNames(), "primitive shape"),
            CROWENGINE_FIELD(MeshRendererComponent, modelPath, "modelPath").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, meshIndex, "meshIndex").clampOnLoad(-1.f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, modelMaterials, "modelMaterials").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, color, "color").animatable("Mesh rengi"),
            CROWENGINE_FIELD(MeshRendererComponent, texturePath, "texturePath").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, normalMapPath, "normalMap").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, metallicRoughnessPath, "metallicRoughnessMap").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, emissivePath, "emissiveMap").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, metallic, "metallic").clampOnLoad(0.f, 1.f).animatable("Metaliklik"),
            CROWENGINE_FIELD(MeshRendererComponent, roughness, "roughness").clampOnLoad(0.f, 1.f).animatable("Pürüzlülük"),
            CROWENGINE_FIELD(MeshRendererComponent, emissive, "emissive").ifNotDefault().animatable("Işıma rengi"),
            CROWENGINE_FIELD(MeshRendererComponent, emissiveStrength, "emissiveStrength").clampOnLoad(0.f).ifNotDefault()
                .animatable("Işıma gücü", 0.f),
            CROWENGINE_FIELD(MeshRendererComponent, normalStrength, "normalStrength").clampOnLoad(0.f, 8.f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, waterStrength, "waterStrength").clampOnLoad(0.f, 0.5f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, waterLength, "waterLength").clampOnLoad(0.05f, 100.f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, waterSpeed, "waterSpeed").clampOnLoad(0.f, 4.f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, waterDirection, "waterDirection").clampOnLoad(-180.f, 180.f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, alphaMode, "alphaMode").names(alphaModeNames(), "alpha mode").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, alphaCutoff, "alphaCutoff").clampOnLoad(0.f, 1.f).ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, doubleSided, "doubleSided").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, unlit, "unlit").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, uvScale, "uvScale").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, uvOffset, "uvOffset").ifNotDefault().animatable("Doku kayması"),
            CROWENGINE_FIELD(MeshRendererComponent, filter, "filter").names(filterNames(), "texture filter").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, wrap, "wrap").names(wrapNames(), "texture wrap").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, castShadows, "castShadows").ifNotDefault(),
            CROWENGINE_FIELD(MeshRendererComponent, receiveShadows, "receiveShadows").ifNotDefault(),
        });
        info.menu("3D", "Mesh", "cube", "mesh model 3d küp küre kutu cube sphere gltf obj nesne").entityIcon(35);
        info.animation("mesh", "Mesh");
        out.push_back(std::move(info));
    }
    out.push_back(describe<Camera3DComponent>("Camera3D", order += 10, {
        CROWENGINE_FIELD(Camera3DComponent, projection, "projection").names({
            { int(Projection3D::Perspective), "perspective" }, { int(Projection3D::Orthographic), "orthographic" } },
            "projection"),
        CROWENGINE_FIELD(Camera3DComponent, fov, "fov").clampOnLoad(1.f, 179.f).animatable("Görüş açısı", 1.f),
        CROWENGINE_FIELD(Camera3DComponent, orthoSize, "orthoSize").clampOnLoad(0.001f).animatable("Ortografik boy", 0.001f),
        CROWENGINE_FIELD(Camera3DComponent, nearPlane, "near").clampOnLoad(0.0001f),
        CROWENGINE_FIELD(Camera3DComponent, farPlane, "far").clampOnLoad(0.001f),
        CROWENGINE_FIELD(Camera3DComponent, primary, "primary"),
        CROWENGINE_FIELD(Camera3DComponent, followTag, "followTag").ifNotDefault(),
        CROWENGINE_FIELD(Camera3DComponent, followOffset, "followOffset").ifNotDefault().animatable("Takip uzaklığı").vector(),
        CROWENGINE_FIELD(Camera3DComponent, followSmoothing, "followSmoothing").clampOnLoad(0.f).ifNotDefault(),
        CROWENGINE_FIELD(Camera3DComponent, lookAtTarget, "lookAtTarget").ifNotDefault(),
    }).menu("3D", "Kamera 3D", "camera", "camera kamera 3d perspektif ortografik izometrik").entityIcon(81)
      .animation("camera3d", "Kamera 3D"));
    out.push_back(describe<Light3DComponent>("Light3D", order += 10, {
        CROWENGINE_FIELD(Light3DComponent, type, "type").names({
            { int(LightType3D::Directional), "directional" }, { int(LightType3D::Point), "point" },
            { int(LightType3D::Spot), "spot" } }, "light type"),
        CROWENGINE_FIELD(Light3DComponent, color, "color").animatable("Işık rengi"),
        CROWENGINE_FIELD(Light3DComponent, intensity, "intensity").clampOnLoad(0.f).animatable("Işık gücü", 0.f),
        CROWENGINE_FIELD(Light3DComponent, range, "range").clampOnLoad(0.01f).animatable("Işık menzili", 0.01f),
        CROWENGINE_FIELD(Light3DComponent, spotAngle, "spotAngle").clampOnLoad(0.1f, 89.f).animatable("Spot açısı", 0.1f),
        CROWENGINE_FIELD(Light3DComponent, spotBlend, "spotBlend").clampOnLoad(0.f, 1.f),
        CROWENGINE_FIELD(Light3DComponent, castShadows, "castShadows"),
        CROWENGINE_FIELD(Light3DComponent, shadowIgnoresParent, "shadowIgnoresParent").ifNotDefault(),
        CROWENGINE_FIELD(Light3DComponent, enabled, "enabled").animatable("Işık açık"),
    }).menu("3D", "Işık 3D", "light", "light ışık 3d güneş lamba spot nokta gölge sun").entityIcon(61)
      .animation("light3d", "Işık 3D"));
    out.push_back(describe<Sprite3DComponent>("Sprite3D", order += 10, {
        CROWENGINE_FIELD(Sprite3DComponent, billboard, "billboard").names({
            { int(Billboard3D::None), "none" }, { int(Billboard3D::Full), "full" },
            { int(Billboard3D::AxisY), "axisY" } }, "billboard mode"),
        CROWENGINE_FIELD(Sprite3DComponent, pixelSize, "pixelSize").clampOnLoad(0.00001f),
        CROWENGINE_FIELD(Sprite3DComponent, offset, "offset").ifNotDefault(),
        CROWENGINE_FIELD(Sprite3DComponent, shaded, "shaded").ifNotDefault(),
        CROWENGINE_FIELD(Sprite3DComponent, alphaMode, "alphaMode").names(alphaModeNames(), "alpha mode").ifNotDefault(),
        CROWENGINE_FIELD(Sprite3DComponent, alphaCutoff, "alphaCutoff").clampOnLoad(0.f, 1.f).ifNotDefault(),
        CROWENGINE_FIELD(Sprite3DComponent, doubleSided, "doubleSided").ifNotDefault(),
        CROWENGINE_FIELD(Sprite3DComponent, castShadows, "castShadows").ifNotDefault(),
    }).menu("3D", "Sprite 3D", "sprite", "sprite 3d billboard 2.5d karakter ağaç"));
    {
        ComponentInfo info = describe<ParticleEmitter3DComponent>("ParticleEmitter3D", order += 10, {
            CROWENGINE_FIELD(ParticleEmitter3DComponent, emitting, "emitting"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, rate, "rate").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, maxParticles, "maxParticles").clampOnLoad(0.f, 100000.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, lifeMin, "lifeMin").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, lifeMax, "lifeMax").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, shape, "shape").names({
                { int(EmitShape3D::Point), "point" }, { int(EmitShape3D::Sphere), "sphere" },
                { int(EmitShape3D::Box), "box" } }, "emission shape").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, radius, "radius").clampOnLoad(0.f).ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, boxSize, "boxSize").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, direction, "direction"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, spread, "spread").clampOnLoad(0.f, 180.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, speedMin, "speedMin"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, speedMax, "speedMax"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, gravity, "gravity"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, drag, "drag").clampOnLoad(0.f).ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, sizeStart, "sizeStart").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, sizeEnd, "sizeEnd").clampOnLoad(0.f),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, colorStart, "colorStart"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, colorEnd, "colorEnd"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, texturePath, "texture").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, additive, "additive"),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, lit, "lit").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, worldSpace, "worldSpace").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, preview, "preview").ifNotDefault(),
            CROWENGINE_FIELD(ParticleEmitter3DComponent, autoDestroy, "autoDestroy").ifNotDefault(),
        });
        info.afterRead = [](Scene&, Entity, void* c, const json&) {
            auto& p = *static_cast<ParticleEmitter3DComponent*>(c);
            p.lifeMax = std::max(p.lifeMin, p.lifeMax);
            if (p.speedMax < p.speedMin) std::swap(p.speedMin, p.speedMax);
        };
        info.menu("3D", "Parçacık 3D", "spark", "particle parçacık 3d ateş duman kıvılcım toz büyü efekt fx")
            .entityIcon(50);
        out.push_back(std::move(info));
    }

    // ── 3D fizik (Jolt) ──────────────────────────────────────────────────
    {
        using T = RigidBody3DComponent::BodyType;
        out.push_back(describe<RigidBody3DComponent>("RigidBody3D", order += 10, {
            CROWENGINE_FIELD(RigidBody3DComponent, type, "type").names({
                { int(T::Static), "static" }, { int(T::Dynamic), "dynamic" }, { int(T::Kinematic), "kinematic" } },
                "body type"),
            CROWENGINE_FIELD(RigidBody3DComponent, mass, "mass").clampOnLoad(0.001f),
            CROWENGINE_FIELD(RigidBody3DComponent, gravityScale, "gravityScale"),
            CROWENGINE_FIELD(RigidBody3DComponent, linearDamping, "linearDamping").clampOnLoad(0.f),
            CROWENGINE_FIELD(RigidBody3DComponent, angularDamping, "angularDamping").clampOnLoad(0.f),
            CROWENGINE_FIELD(RigidBody3DComponent, lockRotationX, "lockRotationX").ifNotDefault(),
            CROWENGINE_FIELD(RigidBody3DComponent, lockRotationY, "lockRotationY").ifNotDefault(),
            CROWENGINE_FIELD(RigidBody3DComponent, lockRotationZ, "lockRotationZ").ifNotDefault(),
            CROWENGINE_FIELD(RigidBody3DComponent, continuous, "continuous").ifNotDefault(),
            CROWENGINE_FIELD(RigidBody3DComponent, canSleep, "canSleep").ifNotDefault(),
        }).menu("3D", "Fizik Gövdesi 3D", "box", "rigidbody physics fizik gövde 3d düşme yerçekimi jolt"));
    }
    {
        using S = Collider3DComponent::Shape;
        out.push_back(describe<Collider3DComponent>("Collider3D", order += 10, {
            CROWENGINE_FIELD(Collider3DComponent, shape, "shape").names({
                { int(S::Box), "box" }, { int(S::Sphere), "sphere" }, { int(S::Capsule), "capsule" },
                { int(S::Cylinder), "cylinder" }, { int(S::ConvexHull), "convexHull" }, { int(S::Mesh), "mesh" } },
                "collider shape"),
            CROWENGINE_FIELD(Collider3DComponent, size, "size").clampOnLoad(0.f),
            CROWENGINE_FIELD(Collider3DComponent, radius, "radius").clampOnLoad(0.f),
            CROWENGINE_FIELD(Collider3DComponent, height, "height").clampOnLoad(0.f),
            CROWENGINE_FIELD(Collider3DComponent, offset, "offset").ifNotDefault(),
            CROWENGINE_FIELD(Collider3DComponent, friction, "friction").clampOnLoad(0.f),
            CROWENGINE_FIELD(Collider3DComponent, restitution, "restitution").clampOnLoad(0.f, 1.f),
            CROWENGINE_FIELD(Collider3DComponent, isTrigger, "isTrigger").ifNotDefault(),
            CROWENGINE_FIELD(Collider3DComponent, categoryBits, "category").ifNotDefault(),
            CROWENGINE_FIELD(Collider3DComponent, maskBits, "mask").ifNotDefault(),
        }).menu("3D", "Çarpıştırıcı 3D", "box", "collider çarpışma 3d kutu küre kapsül mesh tetik trigger"));
    }
    out.push_back(describe<CharacterBody3DComponent>("CharacterBody3D", order += 10, {
        CROWENGINE_FIELD(CharacterBody3DComponent, gravityScale, "gravityScale"),
        CROWENGINE_FIELD(CharacterBody3DComponent, floorMaxAngle, "floorMaxAngle").clampOnLoad(1.f, 89.f),
        CROWENGINE_FIELD(CharacterBody3DComponent, stepHeight, "stepHeight").clampOnLoad(0.f),
        CROWENGINE_FIELD(CharacterBody3DComponent, floorSnap, "floorSnap").clampOnLoad(0.f),
        CROWENGINE_FIELD(CharacterBody3DComponent, mass, "mass").clampOnLoad(0.f),
        CROWENGINE_FIELD(CharacterBody3DComponent, pushForce, "pushForce").clampOnLoad(0.f),
    }).menu("3D", "Karakter Gövdesi 3D", "capsule",
            "character karakter oyuncu 3d fps üçüncü şahıs yürüme move slide basamak"));
    {
        using T = JointType3D;
        out.push_back(describe<Joint3DComponent>("Joint3D", order += 10, {
            CROWENGINE_FIELD(Joint3DComponent, type, "type").names({ { int(T::Hinge), "hinge" },
                { int(T::Ball), "ball" }, { int(T::Slider), "slider" }, { int(T::Fixed), "fixed" },
                { int(T::Spring), "spring" }, { int(T::Rope), "rope" } }, "joint type"),
            CROWENGINE_FIELD(Joint3DComponent, connectedTo, "connectedTo"),
            CROWENGINE_FIELD(Joint3DComponent, anchor, "anchor"),
            CROWENGINE_FIELD(Joint3DComponent, connectedAnchor, "connectedAnchor").ifNotDefault(),
            CROWENGINE_FIELD(Joint3DComponent, axis, "axis"),
            CROWENGINE_FIELD(Joint3DComponent, collideConnected, "collideConnected").ifNotDefault(),
            CROWENGINE_FIELD(Joint3DComponent, useLimits, "useLimits"),
            CROWENGINE_FIELD(Joint3DComponent, lower, "lower"),
            CROWENGINE_FIELD(Joint3DComponent, upper, "upper"),
            CROWENGINE_FIELD(Joint3DComponent, motor, "motor"),
            CROWENGINE_FIELD(Joint3DComponent, motorSpeed, "motorSpeed"),
            CROWENGINE_FIELD(Joint3DComponent, maxMotorForce, "maxMotorForce").clampOnLoad(0.f),
            CROWENGINE_FIELD(Joint3DComponent, length, "length").clampOnLoad(0.f).ifNotDefault(),
            CROWENGINE_FIELD(Joint3DComponent, stiffness, "stiffness").clampOnLoad(0.f),
            CROWENGINE_FIELD(Joint3DComponent, damping, "damping").clampOnLoad(0.f),
            CROWENGINE_FIELD(Joint3DComponent, breakForce, "breakForce").clampOnLoad(0.f).ifNotDefault(),
        }).menu("3D", "Eklem 3D", "joint",
                "joint eklem 3d menteşe kapı sarkaç bilye ray asansör kaynak yay ip hinge ball slider spring rope"));
    }
    out.push_back(describe<Animator3DComponent>("Animator3D", order += 10, {
        CROWENGINE_FIELD(Animator3DComponent, clip, "clip").ifNotDefault(),
        CROWENGINE_FIELD(Animator3DComponent, playing, "playing"),
        CROWENGINE_FIELD(Animator3DComponent, loop, "loop"),
        CROWENGINE_FIELD(Animator3DComponent, speed, "speed").ifNotDefault(),
        CROWENGINE_FIELD(Animator3DComponent, blendTime, "blendTime").clampOnLoad(0.f).ifNotDefault(),
    }).menu("3D", "Model Animasyonu", "play",
            "animation animasyon iskelet skeleton kemik bone gltf karakter yürüme oynat 3d"));
    out.push_back(describe<BoneAttachment3DComponent>("BoneAttachment3D", order += 10, {
        CROWENGINE_FIELD(BoneAttachment3DComponent, bone, "bone"),
    }).menu("3D", "Kemiğe Bağla", "joint", "bone attachment kemik bağla el kılıç şapka socket 3d"));
    return out;
}

} // namespace ComponentRegistry

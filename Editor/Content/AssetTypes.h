#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>

// ══════════════════════════════════════════════════════════════════════════════
//  AssetTypes — editörün tanıdığı dosya türleri (tek liste)
//
//  Proje paneli, Inspector'ın dosya seçicisi, sahneye sürükle-bırak ve dışa
//  aktarıcı aynı listeyi kullanır: editörde çalışan bir dosya dışa aktarılan
//  oyunda da bulunur (eskiden .tga seçilebiliyor ama pakete girmiyordu).
//  Uzantılar küçük harfle ve noktasıyla verilir (".png").
// ══════════════════════════════════════════════════════════════════════════════
namespace AssetTypes {

inline std::string lowerExtension(const std::filesystem::path& path) {
    std::string ext = path.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

// Her iki yeni sahne penceresi de aynı taşınabilir dosya adını kullanır.
// JSON veri dosyaları ve prefab'lar sahne listesine girmez.
inline std::string sceneFilename(const std::string& name) {
    if (name.empty() || name.front() == '.' || name.front() == ' ' ||
        name.find_first_of("/\\:*?\"<>|") != std::string::npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; })) return {};
    auto file = std::filesystem::u8path(name);
    if (file.has_extension() && lowerExtension(file) != ".json") return {};
    auto stem = file.stem().u8string();
    if (stem.empty() || stem.size() > 240 || stem.back() == '.' || stem.back() == ' ') return {};
    std::string folded = stem;
    std::transform(folded.begin(), folded.end(), folded.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (folded == "project" || folded == "input" || folded == "game_boot" || folded == "template" ||
        lowerExtension(std::filesystem::u8path(folded)) == ".prefab") return {};
    const auto base = folded.substr(0, folded.find('.'));
    if (base == "aux" || base == "con" || base == "nul" || base == "prn" ||
        (base.size() == 4 && (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) &&
         base[3] >= '1' && base[3] <= '9')) return {};
    return stem + ".json";
}

// Aynı uzantının hangi düzenleyicide açılacağı, sözdizimi ve pakete
// girişi bağımsız kararlardır. Yardım tablosu da bu kayıtlardan üretilir.
enum class Kind {
    Source, Header, CText, Shader, Glsl, Metal, Json, TiledMap, TiledSet,
    Csv, Text, Note, Image, Audio, Font, Model, ModelPart, Meta, Binary, Unknown
};
enum class Syntax { None, PlainText, Cpp, Glsl, Metal, Json };
struct Format {
    Kind kind;
    const char* extensions;
    Syntax syntax;
    bool packaged;
};
inline constexpr Format formats[] = {
    {Kind::Source,    ".cpp .cc .cxx",                     Syntax::Cpp,       false},
    {Kind::Header,    ".h .hpp .hh .hxx .inl .ipp",        Syntax::Cpp,       false},
    {Kind::CText,     ".c",                                Syntax::Cpp,       false},
    {Kind::Shader,    ".shader",                           Syntax::Glsl,      true},
    {Kind::Glsl,      ".glsl .vert .frag",                 Syntax::Glsl,      true},
    {Kind::Metal,     ".metal",                            Syntax::Metal,     true},
    {Kind::Json,      ".json",                             Syntax::Json,      true},
    {Kind::TiledMap,  ".tmj",                              Syntax::Json,      true},
    {Kind::TiledSet,  ".tsj",                              Syntax::Json,      true},
    {Kind::Csv,       ".csv",                              Syntax::PlainText, true},
    {Kind::Text,      ".txt",                              Syntax::PlainText, true},
    {Kind::Note,      ".md .ini .cfg .xml .yaml .yml .toml .log .tmx .tsx .cmake", Syntax::PlainText, false},
    {Kind::Image,     ".png .jpg .jpeg .bmp .tga .gif",    Syntax::None,      true},
    {Kind::Audio,     ".wav .mp3 .ogg .flac",              Syntax::None,      true},
    {Kind::Font,      ".ttf .otf",                         Syntax::None,      true},
    {Kind::Model,     ".gltf .glb .obj",                   Syntax::None,      true},
    {Kind::ModelPart, ".bin .mtl",                         Syntax::None,      true},
    {Kind::Meta,      ".meta",                             Syntax::None,      true},
    {Kind::Binary,    ".metallib .spv",                    Syntax::None,      true}
};
inline constexpr Format unsupported{Kind::Unknown, "", Syntax::None, false};
inline constexpr std::size_t maxTextBytes = 4u * 1024u * 1024u;
inline constexpr std::size_t maxLineBytes = 1024u * 1024u;

inline const Format& format(std::string_view ext) {
    if (ext.size() < 2 || ext.front() != '.' || ext.find(' ') != std::string_view::npos) return unsupported;
    for (const auto& type : formats) {
        const std::string_view list = type.extensions;
        for (auto i = list.find(ext); i != std::string_view::npos; i = list.find(ext, i + 1)) {
            if ((i == 0 || list[i - 1] == ' ') &&
                (i + ext.size() == list.size() || list[i + ext.size()] == ' ')) return type;
        }
    }
    return unsupported;
}

inline bool isImage(const std::string& ext)        { return format(ext).kind == Kind::Image; }
inline bool isAudio(const std::string& ext)        { return format(ext).kind == Kind::Audio; }
inline bool isFont(const std::string& ext)         { return format(ext).kind == Kind::Font; }
inline bool isModel(const std::string& ext)        { return format(ext).kind == Kind::Model; }
inline bool isModelPart(const std::string& ext)    { return format(ext).kind == Kind::ModelPart; }
inline bool isScriptSource(const std::string& ext) { return format(ext).kind == Kind::Source; }
inline bool isScriptHeader(const std::string& ext) { return format(ext).kind == Kind::Header; }
inline bool isText(const std::string& ext)         { return format(ext).syntax != Syntax::None; }
inline bool isGameAsset(const std::string& ext)    { return format(ext).packaged; }
inline bool isShader(const std::string& ext) {
    const auto kind = format(ext).kind;
    return kind == Kind::Shader || kind == Kind::Glsl || kind == Kind::Metal;
}

// Yolların tümü proje köküne göreli. Çeviri yükleyicisi ve Scripts/
// taraması gibi dizin adları tam yazılmalı, alt klasörler desteklenir.
inline bool isTranslationTable(const std::filesystem::path& relative) {
    if (relative.is_absolute() || lowerExtension(relative) != ".csv") return false;
    const auto path = relative.lexically_normal();
    return path == "translations.csv" || (!path.empty() && *path.begin() == "translations");
}

inline bool inScripts(const std::filesystem::path& relative) {
    const auto path = relative.lexically_normal();
    if (path.empty() || *path.begin() != "Scripts") return false;
    for (const auto& part : path) {
        const auto& name = part.native();
        if (!name.empty() && name.front() == '.') return false;
    }
    return true;
}
enum class OpenAs { Scene, Table, Tilemap, Text, Audio, Reveal };
inline OpenAs openAs(const std::filesystem::path& relative, bool sceneOrPrefab) {
    const auto& type = format(lowerExtension(relative));
    if (type.kind == Kind::Json && sceneOrPrefab) return OpenAs::Scene;
    if (type.kind == Kind::Csv && isTranslationTable(relative)) return OpenAs::Table;
    if (type.kind == Kind::TiledMap) return OpenAs::Tilemap;
    if (type.kind == Kind::Audio) return OpenAs::Audio;
    return type.syntax != Syntax::None ? OpenAs::Text : OpenAs::Reveal;
}
} // namespace AssetTypes

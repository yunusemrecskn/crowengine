#include "Editor/Tools/ModelRefs.h"
#include "Core/VirtualFS.h"
#include "Editor/Content/AssetTypes.h"
#include "Renderer3D/ModelLoader.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>

namespace ModelRefs {

namespace {

// Dosyada yazan (kaçışları çözülmüş) göreli yol → yenisi; değişmiyorsa boş.
using Edit = std::function<std::string(const std::string&)>;

std::string extensionOf(const std::string& path) {
    return AssetTypes::lowerExtension(std::filesystem::u8path(path));
}

std::string directoryOf(const std::string& path) {
    const std::size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

// Yalnız modelin klasörüne göreli yollar: "data:" ve adres değil, mutlak değil.
bool isRelative(const std::string& uri) {
    return !uri.empty() && uri.compare(0, 5, "data:") != 0 && uri.find("://") == std::string::npos &&
           uri[0] != '/' && uri[0] != '\\' && !(uri.size() > 1 && uri[1] == ':');
}

std::string relativeTo(const std::string& target, const std::string& directory) {
    if (directory.empty()) return target;
    const std::string rel = std::filesystem::u8path(target).lexically_relative(
        std::filesystem::u8path(directory).parent_path()).generic_u8string();
    return rel.empty() ? target : rel;
}

std::string encodeUri(const std::string& path) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const char c : path) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 128 && (std::isalnum(u) || c == '-' || c == '.' || c == '_' || c == '~' || c == '/')) out += c;
        else { out += '%'; out += hex[u >> 4]; out += hex[u & 15]; }
    }
    return out;
}

// text[at] açılış tırnağı: kapanışın bir sonrası (kapanmıyorsa npos).
std::size_t endOfString(const std::string& text, std::size_t at) {
    for (std::size_t i = at + 1; i < text.size(); ++i) {
        if (text[i] == '\\') ++i;
        else if (text[i] == '"') return i + 1;
    }
    return std::string::npos;
}

int editJson(std::string& text, const Edit& edit) {
    std::string out;
    std::size_t copied = 0;
    int count = 0;
    const auto skipSpace = [&](std::size_t i) {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r')) ++i;
        return i;
    };
    for (std::size_t i = text.find('"'); i != std::string::npos; i = text.find('"', i)) {
        const std::size_t keyEnd = endOfString(text, i);
        if (keyEnd == std::string::npos) break;
        const bool uriKey = text.compare(i, keyEnd - i, "\"uri\"") == 0;
        i = keyEnd;
        if (!uriKey) continue;
        std::size_t value = skipSpace(keyEnd);
        if (value >= text.size() || text[value] != ':') continue;
        value = skipSpace(value + 1);
        if (value >= text.size() || text[value] != '"') continue;
        const std::size_t valueEnd = endOfString(text, value);
        if (valueEnd == std::string::npos) break;
        i = valueEnd;
        if (text.compare(value + 1, 5, "data:") == 0) continue;
        const auto parsed = nlohmann::json::parse(text.begin() + static_cast<std::ptrdiff_t>(value),
                                                  text.begin() + static_cast<std::ptrdiff_t>(valueEnd), nullptr, false);
        if (!parsed.is_string() || !isRelative(parsed.get_ref<const std::string&>())) continue;
        const std::string now = edit(ModelLoader::decodeUri(parsed.get<std::string>()));
        if (now.empty()) continue;
        out.append(text, copied, value - copied);
        out += '"' + encodeUri(now) + '"';
        copied = valueEnd;
        ++count;
    }
    if (count) {
        out.append(text, copied, std::string::npos);
        text = std::move(out);
    }
    return count;
}

// GLB: 12 baytlık başlık, sonra parçalar. İlk parça JSON'dur ve 4'e boşlukla
// tamamlanır; boyu değişince iki uzunluk alanı da yenilenir.
int editGlb(std::string& bytes, const Edit& edit) {
    const auto u32 = [&](std::size_t at) {
        std::uint32_t v = 0;
        for (int i = 3; i >= 0; --i) v = v << 8 | static_cast<unsigned char>(bytes[at + static_cast<std::size_t>(i)]);
        return v;
    };
    const auto le = [](std::size_t v) {
        std::string out;
        for (int i = 0; i < 4; ++i) out += static_cast<char>((v >> (8 * i)) & 0xff);
        return out;
    };
    if (bytes.size() < 20 || bytes.compare(0, 4, "glTF") != 0 || bytes.compare(16, 4, "JSON") != 0) return 0;
    const std::size_t length = u32(12);
    if (length > bytes.size() - 20) return 0;
    std::string text = bytes.substr(20, length);
    const int count = editJson(text, edit);
    if (!count) return 0;
    while (text.size() % 4) text += ' ';
    const std::size_t rest = std::min(bytes.size(), 20 + ((length + 3) & ~std::size_t(3)));
    const std::size_t newTotal = std::max<std::size_t>(u32(8), rest) - (rest - 20) + text.size();
    if (newTotal > 0xffffffffull) return 0;
    bytes = bytes.substr(0, 8) + le(newTotal) + le(text.size()) + "JSON" + text + bytes.substr(rest);
    return count;
}

// Satır biçimleri: pathIn, satırın (kırpılmış) değer kısmındaki dosya adını döndürür.
int editLines(std::string& text, const std::function<std::string(const std::string& key, const std::string& value)>& pathIn,
              const Edit& edit) {
    std::string out;
    std::size_t copied = 0;
    int count = 0;
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    for (std::size_t line = 0; line < text.size();) {
        std::size_t end = text.find('\n', line);
        if (end == std::string::npos) end = text.size();
        const std::size_t next = end + 1;
        std::size_t key = line;
        while (key < end && space(text[key])) ++key;
        while (end > key && space(text[end - 1])) --end;
        line = next;
        // Köşe ve yüz satırları (v, vt, f...) ilk harften elenir: OBJ'ler büyüktür.
        const char first = key < end ? static_cast<char>(std::tolower(static_cast<unsigned char>(text[key]))) : '\0';
        if (!first || !std::strchr("mbndr", first)) continue;
        std::size_t keyEnd = key;
        while (keyEnd < end && !space(text[keyEnd])) ++keyEnd;
        std::size_t value = keyEnd;
        while (value < end && space(text[value])) ++value;
        if (value == end) continue;
        const std::string rest = text.substr(value, end - value);
        const std::string path = pathIn(text.substr(key, keyEnd - key), rest);
        if (!isRelative(path) || rest.size() < path.size() ||
            rest.compare(rest.size() - path.size(), std::string::npos, path) != 0) continue;
        const std::string now = edit(path);
        if (now.empty()) continue;
        out.append(text, copied, end - path.size() - copied);
        out += now;
        copied = end;
        ++count;
    }
    if (count) {
        out.append(text, copied, std::string::npos);
        text = std::move(out);
    }
    return count;
}

int editFile(std::string& bytes, const std::string& extension, const Edit& edit) {
    if (extension == ".gltf") return editJson(bytes, edit);
    if (extension == ".glb") return editGlb(bytes, edit);
    if (extension == ".obj")
        return editLines(bytes, [](const std::string& key, const std::string& value) {
            return key == "mtllib" ? value : std::string();
        }, edit);
    if (extension == ".mtl")
        return editLines(bytes, [](std::string key, const std::string& value) {
            for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            const bool texture = key.compare(0, 4, "map_") == 0 || key == "bump" || key == "norm" || key == "disp" ||
                                 key == "decal" || key == "refl";
            return texture ? ModelLoader::mtlTexture(value) : std::string();
        }, edit);
    return 0;
}

} // namespace

bool supports(const std::string& path) {
    const std::string ext = extensionOf(path);
    return ext == ".gltf" || ext == ".glb" || ext == ".obj" || ext == ".mtl";
}

int rewrite(std::string& bytes, const std::string& from, const std::string& to, const Remap& remap) {
    const std::string oldDir = directoryOf(from), newDir = directoryOf(to);
    return editFile(bytes, extensionOf(from), [&](const std::string& written) -> std::string {
        const std::string target = VirtualFS::normalize(oldDir + written);
        std::string now = remap(target);
        if (now.empty()) now = target;
        // Yeni klasörden bakınca hâlâ aynı dosyayı gösteriyorsa yazıldığı gibi kalır.
        return VirtualFS::normalize(newDir + written) == now ? std::string() : relativeTo(now, newDir);
    });
}

void list(const std::string& bytes, const std::string& path, const std::function<void(const std::string&)>& visit) {
    std::string copy = bytes;
    const std::string dir = directoryOf(path);
    editFile(copy, extensionOf(path), [&](const std::string& written) {
        visit(VirtualFS::normalize(dir + written));
        return std::string();
    });
}

} // namespace ModelRefs

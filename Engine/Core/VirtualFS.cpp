#include "Core/VirtualFS.h"
#include "Core/Digest.h"
#include <cctype>
#include "Core/FileUtil.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

constexpr char kMagic[8]    = { 'M', 'E', 'P', 'A', 'K', '0', '0', '1' };
constexpr char kSealed[8]   = { 'M', 'E', 'P', 'A', 'K', '0', '0', '2' };
constexpr char kEndMagic[8] = { 'M', 'E', 'P', 'A', 'K', 'E', 'N', 'D' };
constexpr std::uint64_t kMaxIndex = 64u * 1024u * 1024u;
constexpr std::uint64_t kMaxAsset = 1024u * 1024u * 1024u;
constexpr std::size_t kMaxCount = 500000;
constexpr std::size_t kMaxName = 4096;

struct PakEntry {
    std::uint64_t offset = 0;   // dosya başına göre (mutlak)
    std::uint64_t size = 0;
    Digest::Sha256 digest{};
};

std::mutex g_mutex;
fs::path g_file;
std::unordered_map<std::string, PakEntry> g_entries;
bool g_sealed = false;

// Çağıran g_mutex'i tutar. Yayın sürümünde bağlantı kurulmadan önce veya
// bağlantı çözüldükten sonra da çalışma dizininden varlık yüklenemez.
bool packOnly() {
#if defined(CROWENGINE_SHIPPING)
    return true;
#else
    return g_sealed;
#endif
}

std::string indexRoot(const std::string& index) {
    const auto digest = Digest::sha256(index);
    return Digest::hex(digest.data(), digest.size());
}

// Mühürlü paketin (MEPAK002) adları göreli, normalize edilmiş ve taşınabilir
// karakterlidir. MEPAK001 eski kuralını korur: boş olmayan normalize edilmiş
// yol (macOS ve Linux'ta ':' geçerli bir dosya adı karakteridir).
bool canonicalName(const std::string& name, bool sealed) {
    if (name.empty() || name.size() > kMaxName) return false;
    if (!sealed) return true;
    if (name.front() == '/' || name == ".." || name.compare(0, 3, "../") == 0) return false;
    for (unsigned char c : name)
        if (c < 32 || c == 127 || c == ':' || c == '\\') return false;
    return name == VirtualFS::normalize(name);
}

bool readEntry(std::ifstream& in, const PakEntry& entry, bool verify, std::string& out) {
    out.clear();
    in.seekg(static_cast<std::streamoff>(entry.offset));
    if (!in) return false;
    out.resize(static_cast<std::size_t>(entry.size));
    in.read(out.data(), static_cast<std::streamsize>(entry.size));
    if (!in || (verify && Digest::sha256(out) != entry.digest)) {
        out.clear();
        return false;
    }
    return true;
}

template <typename T> void putLE(std::string& out, T value) {
    for (size_t i = 0; i < sizeof(T); ++i)
        out += static_cast<char>((static_cast<std::uint64_t>(value) >> (8 * i)) & 0xFF);
}

template <typename T> T getLE(const unsigned char* p) {
    std::uint64_t v = 0;
    for (size_t i = 0; i < sizeof(T); ++i) v |= static_cast<std::uint64_t>(p[i]) << (8 * i);
    return static_cast<T>(v);
}

} // namespace

namespace VirtualFS {

std::string normalize(const std::string& path) {
    std::string p = path;
    std::replace(p.begin(), p.end(), '\\', '/');
    if (!p.empty() && (p[0] == '/' || (p.size() > 1 && p[1] == ':'))) return p;   // mutlak
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= p.size()) {
        const size_t slash = p.find('/', start);
        const std::string part = p.substr(start, slash == std::string::npos ? std::string::npos
                                                                            : slash - start);
        if (part == "..") {
            if (!parts.empty() && parts.back() != "..") parts.pop_back();
            else parts.push_back(part);
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    std::string out;
    for (const std::string& part : parts) {
        if (!out.empty()) out += '/';
        out += part;
    }
    return out;
}

static bool mountImpl(const fs::path& file, const std::string* expectedRoot, std::string& error) {
    error.clear();
    const bool verified = expectedRoot != nullptr;
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) { error = "paket açılamadı: " + file.u8string(); return false; }
    const auto length = in.tellg();
    if (length < 28) { error = "paket boyutu geçersiz"; return false; }
    const auto fileSize = static_cast<std::uint64_t>(length);
    unsigned char tail[16];
    in.seekg(static_cast<std::streamoff>(fileSize - 16));
    in.read(reinterpret_cast<char*>(tail), 16);
    if (!in || std::memcmp(tail + 8, kEndMagic, 8) != 0) {
        error = "paket imzası yok";
        return false;
    }
    const std::uint64_t indexOffset = getLE<std::uint64_t>(tail);   // mutlak
    // Taşmaya dayanıklı denetim: bozuk bir paket dev bir ayırmaya yol açmasın.
    if (indexOffset < 8 || indexOffset > fileSize - 20 || fileSize - 16 - indexOffset > kMaxIndex) {
        error = "paket dizini bozuk";
        return false;
    }
    std::string index(static_cast<size_t>(fileSize - 16 - indexOffset), '\0');
    in.seekg(static_cast<std::streamoff>(indexOffset));
    in.read(index.data(), static_cast<std::streamsize>(index.size()));
    if (!in) { error = "paket dizini okunamadı"; return false; }
    if (verified && indexRoot(index) != *expectedRoot) {
        error = "paket dizini bu oyun derlemesiyle eşleşmiyor";
        return false;
    }

    const auto* p = reinterpret_cast<const unsigned char*>(index.data());
    const unsigned char* end = p + index.size();
    const std::uint32_t count = getLE<std::uint32_t>(p);
    p += 4;
    const std::size_t digestBytes = verified ? Digest::Sha256{}.size() : 0;
    if (count > kMaxCount || count > (index.size() - 4) / (19 + digestBytes)) {
        error = "paket girdi sayısı geçersiz";
        return false;
    }
    std::unordered_map<std::string, PakEntry> entries;
    entries.reserve(count);
    std::uint64_t begin = indexOffset, next = indexOffset, lowest = indexOffset;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (end - p < 2) { error = "paket dizini kısa"; return false; }
        const std::uint16_t len = getLE<std::uint16_t>(p);
        p += 2;
        if (len > kMaxName || static_cast<std::size_t>(end - p) < len + 16 + digestBytes) {
            error = "paket dizini kısa veya yol çok uzun";
            return false;
        }
        std::string name(reinterpret_cast<const char*>(p), len);
        p += len;
        PakEntry e;
        e.offset = getLE<std::uint64_t>(p);
        e.size = getLE<std::uint64_t>(p + 8);
        p += 16;
        if (verified) {
            std::memcpy(e.digest.data(), p, digestBytes);
            p += digestBytes;
        }
        if (!i) begin = next = e.offset;
        if (e.offset < 8 || e.offset > indexOffset || e.size > indexOffset - e.offset ||
            (verified && (e.offset != next || e.size > kMaxAsset))) {
            error = "paket girdisi sınırları geçersiz";
            return false;
        }
        next += e.size;
        lowest = std::min(lowest, e.offset);
        if (verified) {
            // Mühürlü paket: girdiler bitişik ve dizin sırasında, her ad bir kez.
            if (!canonicalName(name, true) || !entries.emplace(std::move(name), e).second) {
                error = "geçersiz veya yinelenen paket yolu";
                return false;
            }
        } else {
            // MEPAK001: eski okuyucu gibi; ad normalize edilir, yinelenen adın sonuncusu geçerli.
            std::string key = normalize(name);
            if (!canonicalName(key, false)) {
                error = "geçersiz paket yolu";
                return false;
            }
            entries[std::move(key)] = e;
        }
    }
    if (verified && (p != end || next != indexOffset || begin != 8)) {
        error = "paket düzeni geçersiz";
        return false;
    }
    // Başlık imzası, paketin başında (dosyanın sonuna eklenmişse ortasında).
    const std::uint64_t base = (verified ? begin : lowest) - 8;
    char head[8];
    in.seekg(static_cast<std::streamoff>(base));
    in.read(head, 8);
    if (!in || std::memcmp(head, verified ? kSealed : kMagic, 8) != 0) {
        error = "paket başlığı veya sürümü geçersiz";
        return false;
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    g_file = file;
    g_entries = std::move(entries);
    g_sealed = verified;
    return true;
}

bool mount(const fs::path& file, std::string& error) {
#if defined(CROWENGINE_SHIPPING)
    (void)file;
    error = "yayın sürümü yalnız doğrulanan paketi kabul eder";
    return false;
#else
    return mountImpl(file, nullptr, error);
#endif
}

bool mountSealed(const fs::path& file, const std::string& expectedRoot, std::string& error) {
    if (expectedRoot.size() != 64) { error = "eksik paket özeti"; return false; }
    return mountImpl(file, &expectedRoot, error);
}

bool sealed() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return packOnly();
}

bool verifyAll(std::string& error) {
    std::lock_guard<std::mutex> lock(g_mutex);
    error.clear();
    if (!g_sealed) { error = "doğrulanmış paket bağlı değil"; return false; }
    std::ifstream in(g_file, std::ios::binary);
    if (!in) { error = "paket açılamadı"; return false; }
    std::string data;
    for (const auto& [name, e] : g_entries) {
        if (!readEntry(in, e, true, data)) {
            error = "paket girdisi doğrulanamadı: " + name;
            return false;
        }
    }
    return true;
}

void unmount() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_file.clear();
    g_entries.clear();
    g_sealed = false;
}

bool mounted() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return !g_file.empty();
}

std::size_t entryCount() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_entries.size();
}

bool inPack(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return !g_file.empty() && g_entries.count(normalize(path)) > 0;
}

bool readFile(const std::string& path, std::string& out) {
    PakEntry entry;
    fs::path file;
    bool verify;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        verify = packOnly();
        if (!g_file.empty()) {
            const auto it = g_entries.find(normalize(path));
            if (it != g_entries.end()) {
                entry = it->second;
                file = g_file;
            }
        }
    }
    if (!file.empty()) {
        // Her okuma kendi akışını açar: ses iş parçacığı ile ana iş parçacığı
        // aynı anda okuyabilir.
        std::ifstream in(file, std::ios::binary);
        return readEntry(in, entry, verify, out);
    }
    if (verify) { out.clear(); return false; }
    return FileUtil::readFile(fs::u8path(path), out);
}

bool exists(const std::string& path) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_entries.count(normalize(path))) return true;
        if (packOnly()) return false;
    }
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(path), ec);
}

std::vector<std::string> list(const std::string& directory, const std::string& extension) {
    std::string prefix = normalize(directory);
    if (prefix == "." ) prefix.clear();
    if (!prefix.empty() && prefix.back() != '/') prefix += '/';
    auto matches = [&](const std::string& path) {
        if (path.compare(0, prefix.size(), prefix) != 0) return false;
        if (extension.empty()) return true;
        if (path.size() < extension.size()) return false;
        std::string tail = path.substr(path.size() - extension.size());
        std::transform(tail.begin(), tail.end(), tail.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return tail == extension;
    };
    std::vector<std::string> out;
    bool disk;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        disk = !packOnly();
        for (const auto& [path, entry] : g_entries)
            if (matches(path)) out.push_back(path);
    }
    std::error_code ec;
    const fs::path dir = prefix.empty() ? fs::path(".") : fs::u8path(prefix);
    if (disk && fs::is_directory(dir, ec)) {
        for (auto it = fs::recursive_directory_iterator(dir, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string path = normalize(it->path().generic_u8string());
            if (matches(path)) out.push_back(path);
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

} // namespace VirtualFS

namespace PakWriter {

static bool writeImpl(const fs::path& target, const std::vector<Entry>& entries, std::string& error,
                      bool append, std::uint64_t* bytesWritten, std::string* root) {
    error.clear();
    if (root) root->clear();
    if (bytesWritten) *bytesWritten = 0;
    if (entries.size() > kMaxCount) { error = "pakette çok fazla dosya"; return false; }
    std::error_code ec;
    std::unordered_set<std::string> seen;
    std::size_t indexSize = 4;
    for (const Entry& e : entries) {
        const std::string name = VirtualFS::normalize(e.name);
        if (!canonicalName(name, root != nullptr) || (root && e.name != name) || !seen.insert(name).second) {
            error = "geçersiz veya yinelenen paket yolu: " + e.name;
            return false;
        }
        indexSize += name.size() + 18 + (root ? Digest::Sha256{}.size() : 0);
        if (indexSize > kMaxIndex) { error = "paket dizini çok büyük"; return false; }
        const auto size = e.source.empty() ? e.data.size() : fs::file_size(e.source, ec);
        if (ec) { error = "varlık okunamadı: " + name; return false; }
        if (root && size > kMaxAsset) { error = "varlık 1 GiB sınırını aşıyor: " + name; return false; }
    }
    std::uint64_t base = 0;
    if (append) {
        base = fs::exists(target, ec) ? static_cast<std::uint64_t>(fs::file_size(target, ec)) : 0;
        if (ec) { error = "hedef okunamadı: " + target.string(); return false; }
    }
    std::ofstream out(target, append ? (std::ios::binary | std::ios::app)
                                     : (std::ios::binary | std::ios::trunc));
    if (!out) { error = "paket yazılamadı: " + target.string(); return false; }
    out.write(root ? kSealed : kMagic, 8);
    std::uint64_t pos = base + 8;

    std::string index;
    index.reserve(indexSize);
    putLE<std::uint32_t>(index, static_cast<std::uint32_t>(entries.size()));
    for (const Entry& e : entries) {
        const std::string name = VirtualFS::normalize(e.name);
        std::string buffer;
        if (!e.source.empty() && !FileUtil::readFile(e.source, buffer)) {
            error = "okunamadı: " + e.source.u8string();
            return false;
        }
        const auto& data = e.source.empty() ? e.data : buffer;
        if (root && data.size() > kMaxAsset) { error = "varlık 1 GiB sınırını aşıyor: " + name; return false; }
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!out) { error = "paket yazılamadı (disk dolu olabilir)"; return false; }
        putLE<std::uint16_t>(index, static_cast<std::uint16_t>(name.size()));
        index += name;
        putLE<std::uint64_t>(index, pos);
        putLE<std::uint64_t>(index, static_cast<std::uint64_t>(data.size()));
        if (root) {
            const auto digest = Digest::sha256(data);
            index.append(reinterpret_cast<const char*>(digest.data()), digest.size());
        }
        pos += data.size();
    }
    const std::uint64_t indexOffset = pos;
    out.write(index.data(), static_cast<std::streamsize>(index.size()));
    std::string tail;
    putLE<std::uint64_t>(tail, indexOffset);
    tail.append(kEndMagic, 8);
    out.write(tail.data(), static_cast<std::streamsize>(tail.size()));
    out.close();
    if (!out) { error = "paket tamamlanamadı (disk dolu olabilir)"; return false; }
    if (bytesWritten) *bytesWritten = pos + index.size() + tail.size() - base;
    if (root) *root = indexRoot(index);
    return true;
}

bool write(const fs::path& target, const std::vector<Entry>& entries, std::string& error,
           bool append, std::uint64_t* bytesWritten) {
    return writeImpl(target, entries, error, append, bytesWritten, nullptr);
}

bool writeSealed(const fs::path& target, const std::vector<Entry>& entries,
                 std::string& root, std::string& error, std::uint64_t* bytesWritten) {
    return writeImpl(target, entries, error, false, bytesWritten, &root);
}

} // namespace PakWriter

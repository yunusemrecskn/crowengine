#include "Editor/Tools/Export/ZipArchive.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include "stb/stb_image.h"
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <fstream>

namespace fs = std::filesystem;

// stb_image_write'ın zlib sıkıştırıcısı (Renderer/ScreenCapture.cpp'de derlenir).
extern "C" unsigned char* stbi_zlib_compress(unsigned char* data, int data_len, int* out_len, int quality);

namespace ZipArchive {
namespace {

std::uint32_t crc32(const unsigned char* p, std::size_t n) {
    static std::uint32_t table[256];
    static const bool ready = [] {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        return true;
    }();
    (void)ready;
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void put16(std::vector<unsigned char>& b, std::uint16_t v) {
    b.push_back(static_cast<unsigned char>(v & 0xFF));
    b.push_back(static_cast<unsigned char>(v >> 8));
}
void put32(std::vector<unsigned char>& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<unsigned char>((v >> (8 * i)) & 0xFF));
}
std::uint16_t get16(const std::string& d, std::size_t at) {
    return static_cast<std::uint16_t>(static_cast<unsigned char>(d[at]) |
                                      (static_cast<unsigned char>(d[at + 1]) << 8));
}
std::uint32_t get32(const std::string& d, std::size_t at) {
    return static_cast<std::uint32_t>(get16(d, at)) | (static_cast<std::uint32_t>(get16(d, at + 2)) << 16);
}

// Zip'teki ad güvenli mi (klasör dışına çıkmaz, mutlak değil)?
bool safeName(const std::string& name) {
    if (name.empty() || name[0] == '/' || name.find(':') != std::string::npos) return false;
    std::size_t start = 0;
    while (start <= name.size()) {
        const std::size_t end = std::min(name.find('/', start), name.size());
        if (name.compare(start, end - start, "..") == 0 && end - start == 2) return false;
        start = end + 1;
    }
    return true;
}

} // namespace

bool looksExecutable(const std::string& head) {
    if (head.size() >= 2 && head[0] == '#' && head[1] == '!') return true;
    if (head.size() < 4) return false;
    const auto b = [&](int i) { return static_cast<unsigned char>(head[static_cast<std::size_t>(i)]); };
    const std::uint32_t be = (std::uint32_t(b(0)) << 24) | (std::uint32_t(b(1)) << 16) | (std::uint32_t(b(2)) << 8) | b(3);
    return be == 0xFEEDFACEu || be == 0xFEEDFACFu || be == 0xCEFAEDFEu || be == 0xCFFAEDFEu ||
           be == 0xCAFEBABEu || be == 0x7F454C46u;
}

bool writeFolder(const fs::path& zipPath, const fs::path& folder, std::string& error) {
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) { error = tr("Klasör yok: ") + folder.u8string(); return false; }
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(folder, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file()) files.push_back(it->path());
    if (ec) { error = tr("Klasör okunamadı: ") + ec.message(); return false; }
    std::sort(files.begin(), files.end());
    if (files.size() >= 0xFFFF) { error = tr("Zip için çok fazla dosya"); return false; }

    // MS-DOS saati (yalnız bilgi amaçlı).
    const std::time_t now = std::time(nullptr);
    std::tm t{};
#if defined(_WIN32)
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    const std::uint16_t dosTime = static_cast<std::uint16_t>((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec / 2));
    const std::uint16_t dosDate = static_cast<std::uint16_t>(((t.tm_year - 80) << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);

    std::vector<unsigned char> central;
    std::ofstream out(zipPath, std::ios::binary | std::ios::trunc);
    if (!out) { error = tr("Zip yazılamadı: ") + zipPath.u8string(); return false; }
    std::uint64_t offset = 0;
    for (const fs::path& file : files) {
        const std::string name = (folder.filename() / file.lexically_relative(folder)).generic_u8string();
        std::string data;
        if (!FileUtil::readFile(file, data)) { error = tr("Okunamadı: ") + file.u8string(); return false; }
        if (data.size() > 0x7FFFFFFFu) { error = tr("Zip için çok büyük dosya: ") + name; return false; }
        bool exec = looksExecutable(data.substr(0, 4));
#if !defined(_WIN32)
        exec = exec || (fs::status(file, ec).permissions() & fs::perms::owner_exec) != fs::perms::none;
#endif
        const std::uint32_t mode = 0100000u | (exec ? 0755u : 0644u);
        auto* raw = reinterpret_cast<unsigned char*>(data.data());
        const std::uint32_t crc = crc32(raw, data.size());
        std::uint16_t method = 0;
        const unsigned char* payload = raw;
        std::uint32_t payloadSize = static_cast<std::uint32_t>(data.size());
        int compressedLength = 0;
        unsigned char* compressed = data.empty() ? nullptr
            : stbi_zlib_compress(raw, static_cast<int>(data.size()), &compressedLength, 8);
        // zlib akışı = 2 bayt başlık + ham deflate + 4 bayt adler32; zip ham deflate ister.
        if (compressed && compressedLength > 6 &&
            static_cast<std::uint32_t>(compressedLength - 6) < payloadSize) {
            method = 8;
            payload = compressed + 2;
            payloadSize = static_cast<std::uint32_t>(compressedLength - 6);
        }
        std::vector<unsigned char> header;
        put32(header, 0x04034b50u);
        put16(header, 20); put16(header, 0x0800);   // sürüm 2.0, adlar UTF-8
        put16(header, method); put16(header, dosTime); put16(header, dosDate);
        put32(header, crc); put32(header, payloadSize); put32(header, static_cast<std::uint32_t>(data.size()));
        put16(header, static_cast<std::uint16_t>(name.size())); put16(header, 0);
        header.insert(header.end(), name.begin(), name.end());
        out.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
        out.write(reinterpret_cast<const char*>(payload), payloadSize);
        std::free(compressed);

        put32(central, 0x02014b50u);
        put16(central, (3u << 8) | 20u);   // yapan: UNIX (izinler dış özniteliğin üst 16 bitinde)
        put16(central, 20); put16(central, 0x0800);
        put16(central, method); put16(central, dosTime); put16(central, dosDate);
        put32(central, crc); put32(central, payloadSize); put32(central, static_cast<std::uint32_t>(data.size()));
        put16(central, static_cast<std::uint16_t>(name.size()));
        put16(central, 0); put16(central, 0); put16(central, 0); put16(central, 0);
        put32(central, mode << 16);
        put32(central, static_cast<std::uint32_t>(offset));
        central.insert(central.end(), name.begin(), name.end());
        offset += header.size() + payloadSize;
        if (offset > 0xFFFFFFF0u) { error = tr("Zip 4 GB sınırını aşıyor"); return false; }
    }
    std::vector<unsigned char> end;
    put32(end, 0x06054b50u);
    put16(end, 0); put16(end, 0);
    put16(end, static_cast<std::uint16_t>(files.size())); put16(end, static_cast<std::uint16_t>(files.size()));
    put32(end, static_cast<std::uint32_t>(central.size())); put32(end, static_cast<std::uint32_t>(offset));
    put16(end, 0);
    out.write(reinterpret_cast<const char*>(central.data()), static_cast<std::streamsize>(central.size()));
    out.write(reinterpret_cast<const char*>(end.data()), static_cast<std::streamsize>(end.size()));
    if (!out) { error = tr("Zip yazılamadı: ") + zipPath.u8string(); return false; }
    return true;
}

bool Reader::open(const fs::path& zip, std::string& error) {
    m_entries.clear();
    if (!FileUtil::readFile(zip, m_data)) { error = tr("Okunamadı: ") + zip.u8string(); return false; }
    const std::string& d = m_data;
    // Merkez dizinin sonu: dosyanın son 64 KB'ı içinde, sondan geriye aranır.
    if (d.size() < 22) { error = tr("Zip dosyası değil: ") + zip.filename().u8string(); return false; }
    std::size_t eocd = std::string::npos;
    const std::size_t lowest = d.size() > 22 + 0xFFFF ? d.size() - 22 - 0xFFFF : 0;
    for (std::size_t at = d.size() - 22 + 1; at-- > lowest;)
        if (get32(d, at) == 0x06054b50u) { eocd = at; break; }
    if (eocd == std::string::npos) { error = tr("Zip dosyası değil: ") + zip.filename().u8string(); return false; }
    const std::uint16_t count = get16(d, eocd + 10);
    const std::uint32_t dirSize = get32(d, eocd + 12), dirOffset = get32(d, eocd + 16);
    if (dirOffset == 0xFFFFFFFFu || static_cast<std::uint64_t>(dirOffset) + dirSize > d.size()) {
        error = tr("Zip dizini okunamadı (ZIP64 desteklenmez)");
        return false;
    }
    std::size_t p = dirOffset;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (p + 46 > d.size() || get32(d, p) != 0x02014b50u) { error = tr("Zip dizini bozuk"); return false; }
        Entry e;
        const std::uint16_t madeBy = get16(d, p + 4);
        e.method = get16(d, p + 10);
        e.crc = get32(d, p + 16);
        e.compressedSize = get32(d, p + 20);
        e.size = get32(d, p + 24);
        const std::uint16_t nameLen = get16(d, p + 28), extraLen = get16(d, p + 30), commentLen = get16(d, p + 32);
        const std::uint32_t external = get32(d, p + 38);
        e.localHeader = get32(d, p + 42);
        if (p + 46 + nameLen > d.size()) { error = tr("Zip dizini bozuk"); return false; }
        e.name = d.substr(p + 46, nameLen);
        std::replace(e.name.begin(), e.name.end(), '\\', '/');
        if ((madeBy >> 8) == 3) e.mode = external >> 16;
        e.directory = !e.name.empty() && e.name.back() == '/';
        if (e.directory) e.name.pop_back();
        p += 46u + nameLen + extraLen + commentLen;
        if (safeName(e.name)) m_entries.push_back(std::move(e));
    }
    return true;
}

bool Reader::read(const Entry& e, std::string& out, std::string& error) const {
    const std::string& d = m_data;
    out.clear();
    if (e.directory) return true;
    const std::uint64_t h = e.localHeader;
    if (h + 30 > d.size() || get32(d, static_cast<std::size_t>(h)) != 0x04034b50u) {
        error = tr("Zip girdisi bozuk: ") + e.name;
        return false;
    }
    const std::uint64_t start = h + 30 + get16(d, static_cast<std::size_t>(h + 26)) + get16(d, static_cast<std::size_t>(h + 28));
    if (start + e.compressedSize > d.size()) { error = tr("Zip girdisi bozuk: ") + e.name; return false; }
    const char* src = d.data() + start;
    if (e.method == 0) {
        out.assign(src, static_cast<std::size_t>(e.compressedSize));
    } else if (e.method == 8) {
        int length = 0;
        char* inflated = stbi_zlib_decode_noheader_malloc(src, static_cast<int>(e.compressedSize), &length);
        if (!inflated) { error = tr("Zip girdisi açılamadı: ") + e.name; return false; }
        out.assign(inflated, static_cast<std::size_t>(length));
        std::free(inflated);
    } else {
        error = tr("Desteklenmeyen zip sıkıştırması: ") + e.name;
        return false;
    }
    if (out.size() != e.size ||
        crc32(reinterpret_cast<const unsigned char*>(out.data()), out.size()) != e.crc) {
        error = tr("Zip girdisi bozuk (CRC): ") + e.name;
        return false;
    }
    return true;
}

} // namespace ZipArchive

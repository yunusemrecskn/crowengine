// Çapraz platform dışa aktarma testi (GL'siz). Godot tarzı dışa aktarma
// şablonları: her iki hedefin oyun çalıştırıcısı yapay olarak üretilir
// (küçük bir PE ve küçük bir Mach-O), zip'ten kurulur ve proje iki platforma
// da aynı bilgisayardan dışa aktarılır. Hem macOS'ta hem Windows'ta çalışır.
#include "Platform/PlatformPaths.h"
#include "TestHarness.h"
#include "Editor/Tools/GameExporter.h"
#include "Editor/Tools/ScriptBuilder.h"
#include "Editor/Tools/Export/AppIcons.h"
#include "Core/Digest.h"
#include "Editor/Tools/Export/ExportTemplates.h"
#include "Editor/Tools/Export/MachOSigner.h"
#include "Editor/Tools/Export/PeResources.h"
#include "Editor/Tools/Export/ZipArchive.h"
#include "Core/FileUtil.h"
#include "Core/VirtualFS.h"
#include "Scene/ProjectSettings.h"
#include "stb/stb_image_write.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

void put16(std::string& s, std::size_t at, std::uint32_t v) {
    s[at] = static_cast<char>(v & 0xFF);
    s[at + 1] = static_cast<char>((v >> 8) & 0xFF);
}
void put32(std::string& s, std::size_t at, std::uint32_t v) {
    put16(s, at, v & 0xFFFF);
    put16(s, at + 2, v >> 16);
}
void put64(std::string& s, std::size_t at, std::uint64_t v) {
    put32(s, at, static_cast<std::uint32_t>(v));
    put32(s, at + 4, static_cast<std::uint32_t>(v >> 32));
}
void putBe32(std::string& s, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s[at + i] = static_cast<char>((v >> (24 - 8 * i)) & 0xFF);
}
std::uint32_t le32(const std::string& s, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(s[at + i]);
    return v;
}
void putName(std::string& s, std::size_t at, const char* name) {
    for (std::size_t i = 0; name[i]; ++i) s[at + i] = name[i];
}

// Küçük bir PE32+ (x64): .text, boş kaynak dizinli .rsrc ve .reloc.
// Gerçek çalıştırıcının bölüm düzeniyle aynı (.reloc en sonda).
std::string makePe() {
    std::string pe(0x800, '\0');
    pe[0] = 'M'; pe[1] = 'Z';
    put32(pe, 0x3C, 0x80);
    putName(pe, 0x80, "PE");
    put16(pe, 0x84, 0x8664);          // Machine: x64
    put16(pe, 0x86, 3);               // bölüm sayısı
    put16(pe, 0x94, 240);             // SizeOfOptionalHeader
    put16(pe, 0x96, 0x22);            // EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE
    const std::size_t opt = 0x98;
    put16(pe, opt, 0x20b);            // PE32+
    put32(pe, opt + 16, 0x1000);      // AddressOfEntryPoint
    put64(pe, opt + 24, 0x140000000ull);
    put32(pe, opt + 32, 0x1000);      // SectionAlignment
    put32(pe, opt + 36, 0x200);       // FileAlignment
    put16(pe, opt + 40, 6);           // OS sürümü
    put16(pe, opt + 48, 6);           // alt sistem sürümü
    put32(pe, opt + 56, 0x4000);      // SizeOfImage
    put32(pe, opt + 60, 0x200);       // SizeOfHeaders
    put16(pe, opt + 68, 2);           // GUI
    put32(pe, opt + 108, 16);         // veri dizini sayısı
    const std::size_t dirs = opt + 112;
    put32(pe, dirs + 8 * 2, 0x2000);  // kaynaklar
    put32(pe, dirs + 8 * 2 + 4, 16);
    put32(pe, dirs + 8 * 5, 0x3000);  // taban yer değiştirmeleri
    put32(pe, dirs + 8 * 5 + 4, 12);
    const std::size_t table = opt + 240;
    struct Sec { const char* name; std::uint32_t va, raw, chars; };
    const Sec secs[] = { { ".text", 0x1000, 0x200, 0x60000020u },
                         { ".rsrc", 0x2000, 0x400, 0x40000040u },
                         { ".reloc", 0x3000, 0x600, 0x42000040u } };
    for (int i = 0; i < 3; ++i) {
        const std::size_t h = table + 40 * i;
        putName(pe, h, secs[i].name);
        put32(pe, h + 8, 0x200);
        put32(pe, h + 12, secs[i].va);
        put32(pe, h + 16, 0x200);
        put32(pe, h + 20, secs[i].raw);
        put32(pe, h + 36, secs[i].chars);
    }
    pe[0x200] = static_cast<char>(0xC3);   // ret
    // .reloc: tek blok (sayfa 0x1000, 12 bayt, bir dolgu girdisi)
    put32(pe, 0x600, 0x1000);
    put32(pe, 0x604, 12);
    return pe;
}

// Küçük bir Mach-O (MH_EXECUTE): __TEXT (bir __text bölümüyle) + __LINKEDIT.
std::string makeMachO(bool arm64) {
    const std::uint64_t page = arm64 ? 0x4000 : 0x1000;
    const std::uint64_t textSize = 2 * page;
    std::string m(static_cast<std::size_t>(textSize + 0x40), '\0');
    put32(m, 0, 0xfeedfacf);
    put32(m, 4, arm64 ? 0x0100000c : 0x01000007);
    put32(m, 8, arm64 ? 0 : 3);
    put32(m, 12, 2);                       // MH_EXECUTE
    put32(m, 16, 2);                       // ncmds
    put32(m, 20, 152 + 72);                // sizeofcmds
    std::size_t p = 32;
    put32(m, p, 0x19); put32(m, p + 4, 152);
    putName(m, p + 8, "__TEXT");
    put64(m, p + 24, 0x100000000ull); put64(m, p + 32, textSize);
    put64(m, p + 40, 0); put64(m, p + 48, textSize);
    put32(m, p + 56, 5); put32(m, p + 60, 5); put32(m, p + 64, 1);
    const std::size_t sect = p + 72;
    putName(m, sect, "__text"); putName(m, sect + 16, "__TEXT");
    put64(m, sect + 32, 0x100000000ull + page); put64(m, sect + 40, 0x100);
    put32(m, sect + 48, static_cast<std::uint32_t>(page)); put32(m, sect + 52, 2);
    put32(m, sect + 64, 0x80000400u);
    p += 152;
    put32(m, p, 0x19); put32(m, p + 4, 72);
    putName(m, p + 8, "__LINKEDIT");
    put64(m, p + 24, 0x100000000ull + textSize); put64(m, p + 32, page);
    put64(m, p + 40, textSize); put64(m, p + 48, 0x40);
    put32(m, p + 56, 1); put32(m, p + 60, 1);
    for (std::size_t i = 0; i < 0x100; ++i) m[static_cast<std::size_t>(page) + i] = static_cast<char>(i * 7);
    return m;
}

// Saklanan (sıkıştırmasız) girdilerle elle zip. `link` girdisi Unix sembolik
// bağlantısıdır (veri = hedef); şablon paketleyici böyle girdi yazmaz.
struct ZipItem {
    std::string name, data;
    bool link = false;
};
std::string makeZip(const std::vector<ZipItem>& items) {
    const auto crc = [](const std::string& s) {
        std::uint32_t c = 0xFFFFFFFFu;
        for (unsigned char b : s) {
            c ^= b;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
        return ~c;
    };
    const auto add = [](std::string& s, std::size_t bytes, std::uint32_t v) {
        for (std::size_t i = 0; i < bytes; ++i) s += static_cast<char>((v >> (8 * i)) & 0xFF);
    };
    std::string out, dir;
    for (const ZipItem& item : items) {
        const std::uint32_t offset = static_cast<std::uint32_t>(out.size()), sum = crc(item.data);
        const std::uint32_t size = static_cast<std::uint32_t>(item.data.size());
        const std::uint32_t nameLen = static_cast<std::uint32_t>(item.name.size());
        add(out, 4, 0x04034b50u); add(out, 2, 20); add(out, 2, 0); add(out, 2, 0); add(out, 4, 0);
        add(out, 4, sum); add(out, 4, size); add(out, 4, size); add(out, 2, nameLen); add(out, 2, 0);
        out += item.name;
        out += item.data;
        add(dir, 4, 0x02014b50u); add(dir, 2, (3u << 8) | 20u); add(dir, 2, 20); add(dir, 2, 0); add(dir, 2, 0);
        add(dir, 4, 0); add(dir, 4, sum); add(dir, 4, size); add(dir, 4, size); add(dir, 2, nameLen);
        add(dir, 2, 0); add(dir, 2, 0); add(dir, 2, 0); add(dir, 2, 0);
        add(dir, 4, (item.link ? 0120777u : 0100644u) << 16);
        add(dir, 4, offset);
        dir += item.name;
    }
    const std::uint32_t dirOffset = static_cast<std::uint32_t>(out.size());
    const std::uint32_t count = static_cast<std::uint32_t>(items.size());
    out += dir;
    add(out, 4, 0x06054b50u); add(out, 2, 0); add(out, 2, 0); add(out, 2, count); add(out, 2, count);
    add(out, 4, static_cast<std::uint32_t>(dir.size())); add(out, 4, dirOffset); add(out, 2, 0);
    return out;
}

std::string makeFat(const std::string& a, const std::string& b) {
    const std::uint32_t align = 14, step = 1u << align;
    const std::uint32_t offA = step;
    const std::uint32_t offB = (offA + static_cast<std::uint32_t>(a.size()) + step - 1) / step * step;
    std::string fat(offB + b.size(), '\0');
    putBe32(fat, 0, 0xcafebabe);
    putBe32(fat, 4, 2);
    const std::string* slices[] = { &a, &b };
    const std::uint32_t offsets[] = { offA, offB };
    for (int i = 0; i < 2; ++i) {
        const std::size_t h = 8 + 20 * i;
        putBe32(fat, h, le32(*slices[i], 4));
        putBe32(fat, h + 4, le32(*slices[i], 8));
        putBe32(fat, h + 8, offsets[i]);
        putBe32(fat, h + 12, static_cast<std::uint32_t>(slices[i]->size()));
        putBe32(fat, h + 16, align);
        fat.replace(offsets[i], slices[i]->size(), *slices[i]);
    }
    return fat;
}

void writeFile(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << contents;
}

void writePng(const fs::path& path, int size) {
    fs::create_directories(path.parent_path());
    std::vector<unsigned> px(static_cast<std::size_t>(size) * size, 0xFF3366CCu);
    px[0] = 0xFF00FF00u;
    stbi_write_png(path.string().c_str(), size, size, 4, px.data(), size * 4);
}

std::string infoPlist(const std::string& version) {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>\n"
           "<key>CFBundleExecutable</key><string>CrowEnginePlayer</string>\n"
           "<key>CFBundleIdentifier</key><string>com.crowengine.player</string>\n"
           "<key>CFBundleShortVersionString</key><string>" + version + "</string>\n"
           "</dict></plist>\n";
}

void setEnv(const char* key, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(key, value.c_str());
#else
    setenv(key, value.c_str(), 1);
#endif
}

const ZipArchive::Entry* findEntry(const ZipArchive::Reader& zip, const std::string& name) {
    for (const ZipArchive::Entry& e : zip.entries())
        if (e.name == name) return &e;
    return nullptr;
}

int countType(const std::vector<PeResources::Resource>& res, std::uint16_t type) {
    return static_cast<int>(std::count_if(res.begin(), res.end(),
                                          [type](const PeResources::Resource& r) { return r.type == type; }));
}

} // namespace

int main() {
    const TestHarness::Init harness("CrossExport");
    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const fs::path sandbox = fs::temp_directory_path() / ("crowengine_cross_test_" + std::to_string(stamp));
    fs::create_directories(sandbox);
    // Kurulan şablonlar yalnız bu testin klasörüne gider.
    setEnv("CROWENGINE_USER_ROOT", (sandbox / "user").u8string());
    const std::string engine = ProjectSettings::engineVersion();

    TestHarness::section("Özetler");
    {
        const Digest::Sha256 a = Digest::sha256("abc");
        const Digest::Sha1 b = Digest::sha1("abc");
        CHECK(Digest::hex(a.data(), a.size()) ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256(abc)");
        CHECK(Digest::hex(b.data(), b.size()) == "a9993e364706816aba3e25717850c26c9cd0d89d", "sha1(abc)");
        const std::string million(1000000, 'a');
        const Digest::Sha256 m = Digest::sha256(million);
        CHECK(Digest::hex(m.data(), m.size()) ==
                  "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256(1M a): çok blok");
        const std::string foobar = "foobar";
        CHECK(Digest::base64(reinterpret_cast<const std::uint8_t*>(foobar.data()), 6) == "Zm9vYmFy" &&
                  Digest::base64(reinterpret_cast<const std::uint8_t*>(foobar.data()), 4) == "Zm9vYg==",
              "base64 (dolgu dahil)");
    }

    TestHarness::section("Zip: Unix izinleri ve gidiş-dönüş");
    {
        const fs::path dir = sandbox / "zip" / u8"Oyun Klasörü";
        writeFile(dir / "run", makeMachO(true));
        writeFile(dir / "script.sh", "#!/bin/sh\necho hi\n");
        writeFile(dir / u8"veri/şarkı.txt", std::string(5000, 'x'));
        writeFile(dir / "bos.dat", "");
        const fs::path zip = sandbox / "zip" / "out.zip";
        std::string error;
        CHECK(ZipArchive::writeFolder(zip, dir, error), "zip yazılır");
        ZipArchive::Reader reader;
        CHECK(reader.open(zip, error), "zip okunur");
        const std::string root = u8"Oyun Klasörü/";
        const ZipArchive::Entry* run = findEntry(reader, root + "run");
        const ZipArchive::Entry* sh = findEntry(reader, root + "script.sh");
        const ZipArchive::Entry* txt = findEntry(reader, root + u8"veri/şarkı.txt");
        const ZipArchive::Entry* empty = findEntry(reader, root + "bos.dat");
        CHECK(run && sh && txt && empty, "girdiler UTF-8 adlarıyla");
        CHECK(run && (run->mode & 0777) == 0755 && sh && (sh->mode & 0777) == 0755,
              "Mach-O ve #! dosyaları çalıştırılabilir (0755)");
        CHECK(txt && (txt->mode & 0777) == 0644, "veri dosyası 0644");
        std::string back;
        CHECK(txt && reader.read(*txt, back, error) && back == std::string(5000, 'x') && txt->method == 8,
              "sıkıştırılmış girdi CRC ile geri okunur");
        CHECK(empty && reader.read(*empty, back, error) && back.empty(), "boş dosya");
        // Verisi değişen girdi (CRC tutmaz) okunmaz.
        std::string raw;
        FileUtil::readFile(zip, raw);
        const std::size_t local = static_cast<std::size_t>(sh->localHeader);
        const std::size_t data = local + 30 + (static_cast<unsigned char>(raw[local + 26]) |
                                               static_cast<unsigned char>(raw[local + 27]) << 8) +
                                 (static_cast<unsigned char>(raw[local + 28]) |
                                  static_cast<unsigned char>(raw[local + 29]) << 8);
        raw[data + 2] = static_cast<char>(raw[data + 2] ^ 0x01);
        writeFile(sandbox / "zip" / "bad.zip", raw);
        ZipArchive::Reader bad;
        const ZipArchive::Entry* badEntry = nullptr;
        if (bad.open(sandbox / "zip" / "bad.zip", error)) badEntry = findEntry(bad, root + "script.sh");
        CHECK(badEntry && !bad.read(*badEntry, back, error) && !error.empty(), "bozuk girdi okunmaz");
    }

    TestHarness::section("Windows çalıştırıcısı: ikon ve sürüm kaynakları");
    {
        AppIcons::Image icon;
        icon.size = 64;
        icon.rgba.assign(64 * 64 * 4, 200);
        const std::vector<AppIcons::IconEntry> icons = AppIcons::windowsIcons(icon);
        CHECK(icons.size() == 7, "7 ikon boyutu (16-256)");
        std::string pe = makePe();
        const std::string original = pe;
        PeResources::VersionInfo info{ u8"Kara Fener — Gölge", "2.3.4", u8"Kara Fener" };
        std::string error;
        CHECK(PeResources::apply(pe, icons, &info, error), "kaynaklar yazılır");
        std::vector<PeResources::Resource> res;
        CHECK(PeResources::list(pe, res, error), "kaynak ağacı yeniden okunur");
        CHECK(countType(res, 3) == 7 && countType(res, 14) == 1 && countType(res, 16) == 1,
              "ICON ×7, GROUP_ICON ×1, VERSION ×1");
        CHECK(PeResources::fileVersion(pe) == "2.3.4", "dosya sürümü");
        CHECK(PeResources::versionString(pe, "FileDescription") == info.title &&
                  PeResources::versionString(pe, "OriginalFilename") == u8"Kara Fener.exe",
              "sürüm dizeleri (UTF-16, Türkçe karakter)");
        CHECK(pe.compare(0x200, 0x200, original, 0x200, 0x200) == 0, ".text değişmez");
        const std::uint32_t relocVa = le32(pe, 0x98 + 240 + 80 + 12);
        const std::uint32_t relocRaw = le32(pe, 0x98 + 240 + 80 + 20);
        CHECK(relocVa > 0x2000 && le32(pe, 0x98 + 112 + 8 * 5) == relocVa &&
                  pe.compare(relocRaw, 12, original, 0x600, 12) == 0,
              ".reloc kaynakların arkasına taşınır, veri dizini güncellenir");
        CHECK(le32(pe, 0x98 + 56) == relocVa + 0x1000, "SizeOfImage");
        // İkinci uygulama birikmez (aynı kaynaklar yer değiştirir).
        CHECK(PeResources::apply(pe, icons, &info, error) && PeResources::list(pe, res, error) &&
                  countType(res, 3) == 7 && countType(res, 14) == 1, "yeniden yazma birikmez");
    }

    TestHarness::section("Mach-O ad-hoc imza");
    {
        std::string error;
        for (bool arm : { true, false }) {
            std::string bin = makeMachO(arm);
            std::vector<MachOSigner::SliceHash> hashes, verified;
            MachOSigner::SignInput in;
            in.identifier = "com.ornek.test";
            CHECK(MachOSigner::signBinary(bin, in, hashes, error) && hashes.size() == 1,
                  arm ? "arm64 imzalanır (LC_CODE_SIGNATURE eklenir)" : "x86_64 imzalanır");
            CHECK(MachOSigner::verifyBinary(bin, &verified, error) && verified.size() == 1 &&
                      verified[0].cdhash == hashes[0].cdhash, "imza doğrulanır, cdhash aynı");
            std::string resigned = bin;
            CHECK(MachOSigner::signBinary(resigned, in, hashes, error) && resigned == bin,
                  "yeniden imzalamak aynı baytları verir");
            bin[(arm ? 0x4000 : 0x1000) + 3] ^= 0x01;
            CHECK(!MachOSigner::verifyBinary(bin, nullptr, error), "değişen kod sayfası yakalanır");
        }
        std::string fat = makeFat(makeMachO(false), makeMachO(true));
        std::vector<MachOSigner::SliceHash> hashes;
        MachOSigner::SignInput in;
        in.identifier = "GameScripts";
        CHECK(MachOSigner::signBinary(fat, in, hashes, error) && hashes.size() == 2 &&
                  MachOSigner::verifyBinary(fat, nullptr, error),
              "evrensel (x86_64 + arm64) ikili imzalanır");
        // Bozuk şablon ikilisi başlığı kesmeden reddedilir (önceden imza konumu
        // başlığın içini gösterince yazmalar dizginin dışına taşıyordu).
        std::string cut = makeMachO(true);
        put32(cut, 16, 3);
        put32(cut, 20, 152 + 72 + 16);
        put32(cut, 256, 0x1d); put32(cut, 260, 16); put32(cut, 264, 0); put32(cut, 268, 0);
        put64(cut, 32 + 152 + 40, 0);                            // __LINKEDIT fileoff
        std::string wrap = makeMachO(true);
        put64(wrap, 32 + 152 + 40, ~std::uint64_t(0) - 0x45);     // sonu 16'ya yuvarlanınca taşar
        CHECK(!MachOSigner::signBinary(cut, in, hashes, error) && !MachOSigner::signBinary(wrap, in, hashes, error),
              "başlığı kesecek imza konumu reddedilir");
    }

    TestHarness::section("Şablonlar: zip'ten kurulum ve sürüm denetimi");
    const fs::path tpl = sandbox / "tpl";
    {
        // Windows şablonu: çalıştırıcı + DLL; sürüm version.txt'den.
        writeFile(tpl / "win/templates/version.txt", engine + "\n");
        writeFile(tpl / "win/templates/windows/CrowEnginePlayer.exe", makePe());
        writeFile(tpl / "win/templates/windows/SDL2.dll", makePe());
        // macOS şablonu: .app; sürüm Info.plist'ten.
        const fs::path app = tpl / "mac/templates/macos/CrowEnginePlayer.app/Contents";
        writeFile(app / "Info.plist", infoPlist(engine));
        writeFile(app / "MacOS/CrowEnginePlayer", makeFat(makeMachO(false), makeMachO(true)));
        writeFile(app / "Resources/AppIcon.icns", "icns");
        // Başka sürümün şablonu.
        writeFile(tpl / "old/templates/version.txt", "0.0.1\n");
        writeFile(tpl / "old/templates/windows/CrowEnginePlayer.exe", makePe());
        std::string error;
        CHECK(ZipArchive::writeFolder(tpl / "win.zip", tpl / "win/templates", error) &&
                  ZipArchive::writeFolder(tpl / "mac.zip", tpl / "mac/templates", error) &&
                  ZipArchive::writeFolder(tpl / "old.zip", tpl / "old/templates", error),
              "şablon zip'leri hazır");

        std::vector<RenderPlatform> installed;
        CHECK(ExportTemplates::install(tpl / "win.zip", installed, error) && installed.size() == 1 &&
                  installed[0] == RenderPlatform::Windows, "Windows şablonu kurulur");
        const ExportTemplates::Status win = ExportTemplates::find(RenderPlatform::Windows);
        if (RHI::hostPlatform() != RenderPlatform::Windows)
            CHECK(win.source == ExportTemplates::Source::Installed &&
                      fs::exists(win.player.parent_path() / "SDL2.dll"), "kurulu şablon bulunur (DLL'iyle)");
        installed.clear();
        CHECK(ExportTemplates::install(tpl / "mac.zip", installed, error) && installed.size() == 1 &&
                  installed[0] == RenderPlatform::MacOS, "macOS şablonu kurulur");
#if !defined(_WIN32)
        const fs::path exe = ExportTemplates::installDirectory(RenderPlatform::MacOS) /
                             "CrowEnginePlayer.app/Contents/MacOS/CrowEnginePlayer";
        CHECK((fs::status(exe).permissions() & fs::perms::owner_exec) != fs::perms::none,
              "kurulan Mac çalıştırıcısı çalıştırılabilir");
#endif
        installed.clear();
        error.clear();
        CHECK(!ExportTemplates::install(tpl / "old.zip", installed, error) &&
                  error.find("0.0.1") != std::string::npos && error.find(engine) != std::string::npos,
              "başka sürümün şablonu iki sürüm de söylenerek reddedilir");
        std::string player;
        FileUtil::readFile(ExportTemplates::installDirectory(RenderPlatform::Windows) / "CrowEnginePlayer.exe", player);
        CHECK(player == makePe(), "reddedilen kurulum mevcut şablonu bozmaz");
        // Sembolik bağlantılı şablon: bağlantı kurulmaz; sonraki girdi onun içinden
        // dışarı yazamaz, Windows DLL'i de kullanıcının bir dosyasını göstermez.
        const fs::path outside = sandbox / "disari";
        writeFile(outside / "gizli.txt", "gizli");
        const std::string contents = "templates/macos/CrowEnginePlayer.app/Contents/";
        writeFile(tpl / "link-mac.zip", makeZip({ { contents + "Info.plist", infoPlist(engine) },
                                                  { contents + "x", outside.u8string(), true },
                                                  { contents + "x/kotu.txt", "kotu" } }));
        writeFile(tpl / "link-win.zip",
                  makeZip({ { "templates/version.txt", engine + "\n" },
                            { "templates/windows/CrowEnginePlayer.exe", makePe() },
                            { "templates/windows/SDL2.dll", (outside / "gizli.txt").u8string(), true } }));
        const fs::path macPlayer = ExportTemplates::installDirectory(RenderPlatform::MacOS) /
                                   "CrowEnginePlayer.app/Contents/MacOS/CrowEnginePlayer";
        const fs::path winDll = ExportTemplates::installDirectory(RenderPlatform::Windows) / "SDL2.dll";
        installed.clear();
        error.clear();
        CHECK(!ExportTemplates::install(tpl / "link-mac.zip", installed, error) &&
                  error.find("Contents/x") != std::string::npos && !fs::exists(outside / "kotu.txt") &&
                  fs::exists(macPlayer), "bağlantılı Mac şablonu reddedilir, dışarı yazılmaz");
        error.clear();
        CHECK(!ExportTemplates::install(tpl / "link-win.zip", installed, error) &&
                  error.find("SDL2.dll") != std::string::npos && !fs::is_symlink(winDll) && fs::exists(winDll),
              "bağlantılı Windows şablonu reddedilir");
#if !defined(_WIN32)
        // Eski şablonun bir dosyası silinemiyor: yenisi yine de yerine oturur,
        // yarısı silinmiş bir şablon kalmaz.
        const fs::path locked = ExportTemplates::installDirectory(RenderPlatform::MacOS) / "CrowEnginePlayer.app/Contents/Resources";
        fs::permissions(locked, fs::perms::owner_read | fs::perms::owner_exec);
        error.clear();
        CHECK(ExportTemplates::install(tpl / "mac.zip", installed, error) && fs::exists(macPlayer) &&
                  fs::exists(locked / "AppIcon.icns"), "silinemeyen dosyası olan şablon güncellenir");
        for (const auto& entry : fs::recursive_directory_iterator(locked.parent_path().parent_path().parent_path().parent_path()))
            if (entry.is_directory()) fs::permissions(entry.path(), fs::perms::owner_all);
#endif
        CHECK(ExportTemplates::packFileName(RenderPlatform::Windows) ==
                  "CrowEngine-" + engine + "-templates-Windows.zip", "paket adı");
    }

    TestHarness::section("Script modülü planı");
    {
        const fs::path project = sandbox / "scripted";
        writeFile(project / "Scripts/Oyuncu.cpp", "// kod\n");
        const RenderPlatform other = RHI::hostPlatform() == RenderPlatform::MacOS ? RenderPlatform::Windows
                                                                                 : RenderPlatform::MacOS;
        CHECK(GameExporter::scriptPlan(sandbox / "zip", other) == GameExporter::ScriptPlan::None,
              "script'siz proje");
        CHECK(GameExporter::scriptPlan(project, RHI::hostPlatform()) == GameExporter::ScriptPlan::Build,
              "bu sistem için derlenir");
        CHECK(GameExporter::scriptPlan(project, other) == GameExporter::ScriptPlan::Missing,
              "öbür sistemin modülü yoksa eksik");
        const fs::path module = ScriptBuilder::buildDirectory(project, ScriptBuilder::Config::Debug) /
                                (other == RenderPlatform::Windows ? "GameScripts.dll" : "GameScripts.dylib");
        const auto recordInputs = [&] {
            writeFile(ScriptBuilder::moduleInputsFile(module), ScriptBuilder::inputManifest(project));
        };
        recordInputs();
        writeFile(module, other == RenderPlatform::Windows ? makePe() : makeMachO(true));
        CHECK(GameExporter::scriptPlan(project, other) == GameExporter::ScriptPlan::Missing,
              "motor sürümü damgası olmayan modül kullanılmaz");
        ScriptBuilder::writeModuleEngineVersion(module);
        fs::remove(ScriptBuilder::moduleInputsFile(module));
        CHECK(GameExporter::scriptPlan(project, other) == GameExporter::ScriptPlan::Missing,
              "hangi script'lerden derlendiği bilinmeyen modül kullanılmaz");
        recordInputs();
        fs::path chosen;
        CHECK(GameExporter::scriptPlan(project, other, &chosen) == GameExporter::ScriptPlan::Prebuilt &&
                  chosen == module, "o sistemde derlenmiş, yeni modül kullanılır");
        {
            // Hepsi modülden eski görünür: proje başka bilgisayardan gelince zamanlar anlamsızdır.
            const auto old = fs::last_write_time(module) - std::chrono::hours(1);
            const auto plan = [&] { return GameExporter::scriptPlan(project, other); };
            const fs::path header = project / "Scripts/Ortak.hpp", second = project / "Scripts/Dusman.cpp";
            writeFile(header, "#pragma once\n");
            fs::last_write_time(header, old);
            CHECK(plan() == GameExporter::ScriptPlan::Missing, "eklenen başlık modülü eskitir");
            fs::remove(header);
            writeFile(second, "// ikinci\n");
            fs::last_write_time(second, old);
            recordInputs();
            CHECK(plan() == GameExporter::ScriptPlan::Prebuilt, "iki script'ten derlenmiş modül kullanılır");
            fs::remove(second);
            CHECK(plan() == GameExporter::ScriptPlan::Missing, "silinen script modülü eskitir");
            writeFile(project / "Scripts/Yeni.cpp", "// ikinci\n");
            fs::last_write_time(project / "Scripts/Yeni.cpp", old);
            CHECK(plan() == GameExporter::ScriptPlan::Missing, "yeniden adlandırılan script modülü eskitir");
            fs::remove(project / "Scripts/Yeni.cpp");
            recordInputs();
            const fs::path source = project / "Scripts/Oyuncu.cpp";
            writeFile(source, "// başka kod\n");
            fs::last_write_time(source, old);
            CHECK(plan() == GameExporter::ScriptPlan::Missing, "içeriği değişen script modülü eskitir");
            writeFile(source, "// kod\r\n");
            fs::last_write_time(source, fs::last_write_time(module) + std::chrono::seconds(5));
            CHECK(plan() == GameExporter::ScriptPlan::Prebuilt, "yalnız satır sonu ve zamanı değişen script eskitmez");
        }
        writeFile(module, other == RenderPlatform::Windows ? makeMachO(true) : makePe());
        CHECK(GameExporter::scriptPlan(project, other) == GameExporter::ScriptPlan::Missing,
              "yanlış biçimdeki modül kullanılmaz");
    }

    TestHarness::section("Çapraz dışa aktarma: iki platform tek bilgisayardan");
    {
        const fs::path project = sandbox / "proje";
        writeFile(project / "Scenes/Main.json", "{\"scene\":true}");
        writePng(project / "art/icon.png", 96);
        const bool macHost = RHI::hostPlatform() == RenderPlatform::MacOS;
        for (RenderPlatform platform : ExportTemplates::platforms()) {
            // Kurulu şablon, geliştirme derlemesinin çalıştırıcısından önce gelir:
            // bu sistemin hedefi de yapay şablonla sınanır (gerçeği game_exporter'da).
            if (ExportTemplates::find(platform).source != ExportTemplates::Source::Installed) {
                std::printf("%s: kurulumla gelen çalıştırıcı önde, atlandı\n", ExportTemplates::displayName(platform));
                continue;
            }
            ExportOptions o;
            o.platform = platform;
            o.projectRoot = project.u8string();
            o.outDir = "export";
            o.exeName = u8"Kara Fener";
            o.scene = "Scenes/Main.json";
            o.title = u8"Kara Fener — Gölge";
            o.version = "1.4.2";
            o.bundleId = "com.ornek.karafener";
            o.icon = "art/icon.png";
            o.zip = false;   // Mac hedefi başka sistemde yine de zip üretir
            o.outDir = std::string("export/") + RHI::platformKey(platform);
            o.atlas = false;
            std::string summary, error;
            ExportReport rep;
            const bool ok = GameExporter::run(o, summary, error, &rep);
            std::printf("%s: %d  %s  %s\n", ExportTemplates::displayName(platform), ok ? 1 : 0, summary.c_str(),
                        error.c_str());
            CHECK(ok && rep.platform == platform, "dışa aktarma başarılı");
            const fs::path out = project / o.outDir;
            if (platform == RenderPlatform::Windows) {
                const fs::path exe = out / u8"Kara Fener" / u8"Kara Fener.exe";
                CHECK(fs::exists(exe) && fs::exists(exe.parent_path() / "SDL2.dll"), ".exe ve DLL'ler");
                std::string bin, perr;
                FileUtil::readFile(exe, bin);
                std::vector<PeResources::Resource> res;
                CHECK(PeResources::list(bin, res, perr) && countType(res, 3) == 7 && countType(res, 14) == 1,
                      "oyunun ikonu exe'ye yazıldı");
                CHECK(PeResources::versionString(bin, "FileDescription") == o.title &&
                          PeResources::fileVersion(bin) == "1.4.2", "sürüm bilgisi oyunun adı ve sürümü");
                std::string mountError;
                CHECK(VirtualFS::mount(exe, mountError) && VirtualFS::inPack("Scenes/Main.json"),
                      "paket exe'nin sonunda");
                VirtualFS::unmount();
                CHECK(!fs::exists(out / u8"Kara Fener-Windows.zip"), "zip istenmedi");
            } else {
                // Uygulama paketinin dosyaları: Mac'te diskten, başka sistemde zip'ten.
                const fs::path zip = out / u8"Kara Fener-macOS.zip";
                CHECK(fs::exists(zip) == !macHost, macHost ? "zip istenmedi" : "başka sistemde Mac oyunu için zip her zaman üretilir");
                ZipArchive::Reader reader;
                std::string zerr;
                if (!macHost) CHECK(reader.open(zip, zerr), "zip okunur");
                const std::string app = u8"Kara Fener.app/Contents/";
                auto readApp = [&](const std::string& rel, std::string& bytes, bool* executable = nullptr) {
                    if (macHost) {
                        const fs::path file = out / fs::u8path(app + rel);
                        if (executable)
                            *executable = (fs::status(file).permissions() & fs::perms::owner_exec) != fs::perms::none;
                        return FileUtil::readFile(file, bytes);
                    }
                    const ZipArchive::Entry* e = findEntry(reader, app + rel);
                    if (executable) *executable = e && (e->mode & 0111) != 0;
                    return e && reader.read(*e, bytes, zerr);
                };
                std::string bytes, text, pak, icns, sig;
                bool executable = false;
                CHECK(readApp(u8"MacOS/Kara Fener", bytes, &executable) && readApp("Info.plist", text) &&
                          readApp("Resources/game.pak", pak) && readApp("Resources/AppIcon.icns", icns) &&
                          readApp("_CodeSignature/CodeResources", sig), "uygulama paketi eksiksiz (imza dahil)");
                CHECK(executable, "çalıştırıcı çalıştırılabilir");
                CHECK(MachOSigner::verifyBinary(bytes, nullptr, zerr), "çalıştırıcının imzası geçerli");
                CHECK(MachOSigner::plistString(text, "CFBundleExecutable") == u8"Kara Fener" &&
                          MachOSigner::plistString(text, "CFBundleIdentifier") == "com.ornek.karafener" &&
                          MachOSigner::plistString(text, "CFBundleShortVersionString") == "1.4.2",
                      "Info.plist: çalıştırıcı, kimlik, sürüm");
                CHECK(icns.compare(0, 4, "icns") == 0 && icns.size() > 1000, "oyunun ikonu icns olarak");
                CHECK(sig.find("Resources/game.pak") != std::string::npos, "paket imzanın kaynak listesinde");
#if defined(__APPLE__)
                // Apple'ın kendi aracı da imzayı geçerli saymalı.
                const std::string cmd = "/usr/bin/codesign --verify --strict '" +
                                        (out / u8"Kara Fener.app").u8string() + "' 2>&1";
                CHECK(std::system(cmd.c_str()) == 0, "codesign --verify --strict");
#endif
            }
        }
    }

#if !defined(_WIN32)
    TestHarness::section("Eski ad altındaki kullanıcı verisi");
    {
        const char* oldHome = std::getenv("HOME");
        const std::string home = oldHome ? oldHome : "";
        unsetenv("CROWENGINE_USER_ROOT");
        setEnv("HOME", (sandbox / "ev").u8string());
        const fs::path support = sandbox / "ev/Library/Application Support", legacy = support / "MyEngine";
        writeFile(legacy / "Tam/ayar.json", "1");
        writeFile(legacy / "Tam/kayit/1.json", "2");
        writeFile(legacy / "Eksik/ayar.json", "1");
        writeFile(legacy / "Eksik/kayit/1.json", "2");
        writeFile(support / "CrowEngine/Tam.incoming/kayit.json", "diger oyun");
        writeFile(support / "CrowEngine/Eksik.incoming/kayit.json", "silinmesin");
        fs::permissions(legacy / "Eksik/kayit", fs::perms::none);                          // kopyalanamaz
        fs::permissions(legacy, fs::perms::owner_read | fs::perms::owner_exec);            // yerinden oynatılamaz
        const fs::path full = PlatformPaths::userDataDirectory("Tam");
        CHECK(full == support / "CrowEngine/Tam" && fs::exists(full / "kayit/1.json"), "taşınamayan klasör kopyalanır");
        const fs::path partial = PlatformPaths::userDataDirectory("Eksik");
        CHECK(partial == legacy / "Eksik" && !fs::exists(support / "CrowEngine/Eksik"),
              "yarım kalan kopya kullanılmaz: eski klasör sürer, taşıma yeniden denenebilir");
        std::string saved;
        CHECK(FileUtil::readFile(support / "CrowEngine/Tam.incoming/kayit.json", saved) && saved == "diger oyun" &&
              FileUtil::readFile(support / "CrowEngine/Eksik.incoming/kayit.json", saved) && saved == "silinmesin",
              "başarılı ve yarım kalan taşımalar aynı ön ekli oyunların kayıtlarını korur");
        for (const auto& entry : fs::directory_iterator(support / "CrowEngine"))
            CHECK(entry.path().filename().string().find(".crow-migrate-") != 0, "geçici kopya temizlendi");
        fs::permissions(legacy, fs::perms::owner_all);
        fs::permissions(legacy / "Eksik/kayit", fs::perms::owner_all);
        setEnv("HOME", home);
    }
#endif

    std::error_code ec;
    fs::remove_all(sandbox, ec);
    return TestHarness::finish("CrossExport");
}

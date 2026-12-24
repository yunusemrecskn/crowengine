#include "Editor/Tools/Export/MachOSigner.h"
#include "Core/Digest.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace MachOSigner {
namespace {

constexpr std::uint32_t kMagic64 = 0xfeedfacfu;          // küçük sonlu okunur
constexpr std::uint32_t kFatMagic = 0xcafebabeu;         // büyük sonlu
constexpr std::uint32_t kSegment64 = 0x19, kCodeSignature = 0x1d;
constexpr std::uint32_t kCpuArm64 = 0x0100000Cu;
constexpr std::uint32_t kExecute = 2;                    // MH_EXECUTE
constexpr std::uint32_t kSuperBlob = 0xfade0cc0u, kCodeDirectory = 0xfade0c02u;
constexpr std::uint32_t kRequirements = 0xfade0c01u, kCmsWrapper = 0xfade0b01u;
constexpr std::size_t kCdHeader = 88;                    // CodeDirectory v0x20400 başlığı

std::uint32_t le32(const std::string& s, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<unsigned char>(s[at + static_cast<std::size_t>(i)]);
    return v;
}
std::uint64_t le64(const std::string& s, std::size_t at) {
    return static_cast<std::uint64_t>(le32(s, at)) | (static_cast<std::uint64_t>(le32(s, at + 4)) << 32);
}
void setLe32(std::string& s, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s[at + static_cast<std::size_t>(i)] = static_cast<char>((v >> (8 * i)) & 0xFF);
}
void setLe64(std::string& s, std::size_t at, std::uint64_t v) {
    setLe32(s, at, static_cast<std::uint32_t>(v));
    setLe32(s, at + 4, static_cast<std::uint32_t>(v >> 32));
}
std::uint32_t be32(const std::string& s, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v = (v << 8) | static_cast<unsigned char>(s[at + static_cast<std::size_t>(i)]);
    return v;
}
void putBe32(std::string& s, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) s += static_cast<char>((v >> (8 * i)) & 0xFF);
}
void putBe64(std::string& s, std::uint64_t v) {
    putBe32(s, static_cast<std::uint32_t>(v >> 32));
    putBe32(s, static_cast<std::uint32_t>(v));
}
void setBe32(std::string& s, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s[at + static_cast<std::size_t>(i)] = static_cast<char>((v >> (24 - 8 * i)) & 0xFF);
}
std::uint64_t alignUp(std::uint64_t v, std::uint64_t a) { return (v + a - 1) / a * a; }

std::string emptyRequirements() {
    std::string r;
    putBe32(r, kRequirements);
    putBe32(r, 12);
    putBe32(r, 0);
    return r;
}

// Mach-O başlığından imza için gerekenler.
struct Layout {
    std::uint32_t cpuType = 0, fileType = 0;
    std::size_t signatureCommand = std::string::npos;   // LC_CODE_SIGNATURE konumu
    std::size_t linkeditCommand = std::string::npos;
    std::uint64_t textOffset = 0, textSize = 0;
    std::uint64_t firstSection = UINT64_MAX;            // başlık için boş yer sınırı
};

bool parse(const std::string& s, Layout& out, std::string& error) {
    if (s.size() < 32 || le32(s, 0) != kMagic64) {
        error = tr("64 bit Mach-O değil");
        return false;
    }
    out.cpuType = le32(s, 4);
    out.fileType = le32(s, 12);
    const std::uint32_t ncmds = le32(s, 16), sizeofcmds = le32(s, 20);
    const std::size_t end = 32u + sizeofcmds;
    if (end > s.size()) { error = tr("Mach-O başlığı bozuk"); return false; }
    std::size_t p = 32;
    for (std::uint32_t i = 0; i < ncmds; ++i) {
        if (p + 8 > end) { error = tr("Mach-O başlığı bozuk"); return false; }
        const std::uint32_t cmd = le32(s, p), size = le32(s, p + 4);
        if (size < 8 || p + size > end) { error = tr("Mach-O başlığı bozuk"); return false; }
        if (cmd == kSegment64 && size >= 72) {
            const std::string name = s.substr(p + 8, 16).c_str();
            if (name == "__TEXT") { out.textOffset = le64(s, p + 40); out.textSize = le64(s, p + 48); }
            if (name == "__LINKEDIT") out.linkeditCommand = p;
            const std::uint32_t nsects = le32(s, p + 64);
            for (std::uint32_t k = 0; k < nsects && p + 72 + 80 * (k + 1) <= p + size; ++k) {
                const std::size_t sect = p + 72 + 80 * k;
                const std::uint32_t offset = le32(s, sect + 48), type = le32(s, sect + 64) & 0xFF;
                const bool zerofill = type == 0x1 || type == 0xC || type == 0x12;
                if (offset != 0 && le64(s, sect + 40) != 0 && !zerofill)
                    out.firstSection = std::min<std::uint64_t>(out.firstSection, offset);
            }
        } else if (cmd == kCodeSignature && size >= 16) {
            out.signatureCommand = p;
        }
        p += size;
    }
    if (out.linkeditCommand == std::string::npos) { error = tr("Mach-O'da __LINKEDIT yok"); return false; }
    return true;
}

bool signSlice(std::string& s, const SignInput& in, SliceHash& hash, std::string& error) {
    Layout L;
    if (!parse(s, L, error)) return false;
    const std::uint64_t linkeditOffset = le64(s, L.linkeditCommand + 40);
    const std::uint64_t linkeditSize = le64(s, L.linkeditCommand + 48);
    const std::uint64_t linkeditVm = le64(s, L.linkeditCommand + 32);
    // __LINKEDIT, başlıktan ve yük komutlarından sonra gelir. Kod imzanın başına
    // kadar sürer; başlık kesilirse aşağıdaki yazmalar dizginin dışına taşar.
    const std::uint64_t headerEnd = 32u + static_cast<std::uint64_t>(le32(s, 20));
    if (linkeditOffset < headerEnd || linkeditSize > UINT64_MAX - linkeditOffset) {
        error = tr("Mach-O __LINKEDIT konumu bozuk");
        return false;
    }
    std::uint64_t codeLimit = 0;
    if (L.signatureCommand != std::string::npos) {
        codeLimit = le32(s, L.signatureCommand + 8);
        if (codeLimit < linkeditOffset || codeLimit > s.size()) { error = tr("Mach-O imza konumu bozuk"); return false; }
    } else {
        // İmzasız (x86_64 bağlayıcısı imzalamaz): yük komutu başlıktaki boşluğa eklenir.
        const std::uint32_t sizeofcmds = le32(s, 20);
        if (headerEnd + 16u > std::min<std::uint64_t>({ L.firstSection, linkeditOffset, s.size() })) {
            error = tr("Mach-O başlığında imza için yer yok");
            return false;
        }
        const std::uint64_t linkeditEnd = linkeditOffset + linkeditSize;
        if (linkeditEnd < s.size()) { error = tr("Mach-O __LINKEDIT sonrasında veri var"); return false; }
        if (linkeditEnd > 0xFFFFFFF0u) { error = tr("Mach-O çok büyük"); return false; }
        L.signatureCommand = static_cast<std::size_t>(headerEnd);
        setLe32(s, L.signatureCommand, kCodeSignature);
        setLe32(s, L.signatureCommand + 4, 16);
        setLe32(s, 16, le32(s, 16) + 1);
        setLe32(s, 20, sizeofcmds + 16);
        codeLimit = alignUp(linkeditEnd, 16);
    }
    if (codeLimit > 0xFFFFFFF0u) { error = tr("Mach-O çok büyük"); return false; }
    s.resize(static_cast<std::size_t>(codeLimit), '\0');   // eski imza atılır

    const std::uint32_t pageBits = L.cpuType == kCpuArm64 ? 14 : 12;
    const std::uint64_t pageSize = 1ull << pageBits;
    const std::uint32_t nCode = static_cast<std::uint32_t>((codeLimit + pageSize - 1) / pageSize);
    const std::uint32_t nSpecial = in.codeResources ? 3 : 2;
    const std::size_t identLen = in.identifier.size() + 1;
    const std::size_t cdLen = kCdHeader + identLen + 32u * (nSpecial + nCode);
    const std::string requirements = emptyRequirements();
    const std::size_t superLen = 12 + 3 * 8 + cdLen + requirements.size() + 8;
    const std::uint64_t dataSize = alignUp(superLen, 16);

    // Başlık sayfa özetlerine girer: önce imzanın son yeri ve boyutu yazılır.
    setLe32(s, L.signatureCommand + 8, static_cast<std::uint32_t>(codeLimit));
    setLe32(s, L.signatureCommand + 12, static_cast<std::uint32_t>(dataSize));
    const std::uint64_t newLinkedit = codeLimit + dataSize - linkeditOffset;
    setLe64(s, L.linkeditCommand + 48, newLinkedit);
    setLe64(s, L.linkeditCommand + 32, std::max(linkeditVm, alignUp(newLinkedit, pageSize)));

    std::string cd;
    cd.reserve(cdLen);
    putBe32(cd, kCodeDirectory);
    putBe32(cd, static_cast<std::uint32_t>(cdLen));
    putBe32(cd, 0x20400);                                   // sürüm (execSeg alanlarıyla)
    putBe32(cd, 0x2);                                       // ad-hoc
    putBe32(cd, static_cast<std::uint32_t>(kCdHeader + identLen + 32u * nSpecial));   // hashOffset
    putBe32(cd, static_cast<std::uint32_t>(kCdHeader));    // identOffset
    putBe32(cd, nSpecial);
    putBe32(cd, nCode);
    putBe32(cd, static_cast<std::uint32_t>(codeLimit));
    cd += static_cast<char>(32);                            // hashSize
    cd += static_cast<char>(2);                             // SHA-256
    cd += static_cast<char>(0);                             // platform
    cd += static_cast<char>(pageBits);
    putBe32(cd, 0);                                         // spare2
    putBe32(cd, 0);                                         // scatterOffset
    putBe32(cd, 0);                                         // teamOffset
    putBe32(cd, 0);                                         // spare3
    putBe64(cd, 0);                                         // codeLimit64
    putBe64(cd, L.textOffset);                              // execSegBase
    putBe64(cd, L.textSize);                                // execSegLimit
    putBe64(cd, L.fileType == kExecute ? 1 : 0);            // execSegFlags: ana çalıştırıcı
    cd += in.identifier;
    cd += '\0';
    // Özel yuvalar bellekte -n … -1 sırasıyla durur.
    const Digest::Sha256 zero{};
    for (std::uint32_t slot = nSpecial; slot >= 1; --slot) {
        Digest::Sha256 h = zero;
        if (slot == 1 && in.infoPlist) h = Digest::sha256(*in.infoPlist);
        if (slot == 2) h = Digest::sha256(requirements);
        if (slot == 3 && in.codeResources) h = Digest::sha256(*in.codeResources);
        cd.append(reinterpret_cast<const char*>(h.data()), h.size());
    }
    for (std::uint32_t i = 0; i < nCode; ++i) {
        const std::uint64_t begin = i * pageSize;
        const std::uint64_t length = std::min<std::uint64_t>(pageSize, codeLimit - begin);
        const Digest::Sha256 h = Digest::sha256(s.data() + begin, static_cast<std::size_t>(length));
        cd.append(reinterpret_cast<const char*>(h.data()), h.size());
    }
    const Digest::Sha256 full = Digest::sha256(cd);
    hash.cpuType = L.cpuType;
    std::copy(full.begin(), full.begin() + 20, hash.cdhash.begin());

    std::string blob;
    putBe32(blob, kSuperBlob);
    putBe32(blob, static_cast<std::uint32_t>(superLen));
    putBe32(blob, 3);
    putBe32(blob, 0);       putBe32(blob, 36);
    putBe32(blob, 2);       putBe32(blob, static_cast<std::uint32_t>(36 + cdLen));
    putBe32(blob, 0x10000); putBe32(blob, static_cast<std::uint32_t>(36 + cdLen + requirements.size()));
    blob += cd;
    blob += requirements;
    putBe32(blob, kCmsWrapper);
    putBe32(blob, 8);
    blob.resize(static_cast<std::size_t>(dataSize), '\0');
    s += blob;
    return true;
}

struct FatArch { std::uint32_t cpuType, cpuSubtype, offset, size, align; };

bool readFat(const std::string& bin, std::vector<FatArch>& out, std::string& error) {
    const std::uint32_t n = be32(bin, 4);
    if (n == 0 || n > 16 || 8u + 20u * n > bin.size()) { error = tr("Evrensel Mach-O başlığı bozuk"); return false; }
    for (std::uint32_t i = 0; i < n; ++i) {
        const std::size_t p = 8 + 20 * i;
        FatArch a{ be32(bin, p), be32(bin, p + 4), be32(bin, p + 8), be32(bin, p + 12), be32(bin, p + 16) };
        if (static_cast<std::uint64_t>(a.offset) + a.size > bin.size() || a.align > 16) {
            error = tr("Evrensel Mach-O başlığı bozuk");
            return false;
        }
        out.push_back(a);
    }
    return true;
}

bool verifySlice(const std::string& s, SliceHash& hash, std::string& error) {
    Layout L;
    if (!parse(s, L, error)) return false;
    if (L.signatureCommand == std::string::npos) { error = tr("imza yok"); return false; }
    const std::uint32_t dataoff = le32(s, L.signatureCommand + 8), datasize = le32(s, L.signatureCommand + 12);
    if (static_cast<std::uint64_t>(dataoff) + datasize > s.size() || datasize < 12) { error = tr("imza bozuk"); return false; }
    const std::string sb = s.substr(dataoff, datasize);
    if (be32(sb, 0) != kSuperBlob) { error = tr("imza bozuk"); return false; }
    const std::uint32_t count = be32(sb, 8);
    for (std::uint32_t i = 0; i < count && 12 + 8 * (i + 1) <= sb.size(); ++i) {
        if (be32(sb, 12 + 8 * i) != 0) continue;
        const std::uint32_t at = be32(sb, 16 + 8 * i);
        if (static_cast<std::uint64_t>(at) + 44u > sb.size() || be32(sb, at) != kCodeDirectory) break;
        const std::uint32_t len = be32(sb, at + 4);
        if (len < 44u || at + static_cast<std::uint64_t>(len) > sb.size()) break;
        const std::string cd = sb.substr(at, len);
        const std::uint32_t hashOffset = be32(cd, 16), nCode = be32(cd, 28), codeLimit = be32(cd, 32);
        const unsigned pageBits = static_cast<unsigned char>(cd[39]);
        if (codeLimit != dataoff || pageBits < 9 || pageBits > 16 ||
            hashOffset + 32ull * nCode > cd.size()) { error = tr("imza bozuk"); return false; }
        const std::uint64_t pageSize = 1ull << pageBits;
        if ((codeLimit + pageSize - 1) / pageSize != nCode) { error = tr("imza sayfa sayısı yanlış"); return false; }
        for (std::uint32_t k = 0; k < nCode; ++k) {
            const std::uint64_t begin = k * pageSize;
            const std::uint64_t length = std::min<std::uint64_t>(pageSize, codeLimit - begin);
            const Digest::Sha256 h = Digest::sha256(s.data() + begin, static_cast<std::size_t>(length));
            if (cd.compare(hashOffset + 32 * k, 32, reinterpret_cast<const char*>(h.data()), 32) != 0) {
                error = tr("kod sayfası özeti tutmuyor");
                return false;
            }
        }
        const Digest::Sha256 full = Digest::sha256(cd);
        hash.cpuType = L.cpuType;
        std::copy(full.begin(), full.begin() + 20, hash.cdhash.begin());
        return true;
    }
    error = tr("imzada CodeDirectory yok");
    return false;
}

std::string xmlEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            default: out += c;
        }
    }
    return out;
}

bool startsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

// codesign'ın rules2 "nested" kuralı: bu klasörlerdeki Mach-O'lar ayrı imzalı koddur.
bool nestedLocation(const std::string& rel) {
    static const char* prefixes[] = { "Frameworks/", "SharedFrameworks/", "PlugIns/", "Plug-ins/",
                                      "XPCServices/", "Helpers/", "MacOS/", "Library/Automator/",
                                      "Library/Spotlight/", "Library/LoginItems/" };
    for (const char* p : prefixes) if (startsWith(rel, p)) return true;
    return rel.find('/') == std::string::npos;
}

bool lproj(const std::string& rel) {
    return startsWith(rel, "Resources/") && rel.find(".lproj/") != std::string::npos;
}

// codesign'ın varsayılan kuralları (rules / rules2), anahtar sırasıyla.
const char* kRules =
    "\t<key>rules</key>\n\t<dict>\n"
    "\t\t<key>^Resources/</key>\n\t\t<true/>\n"
    "\t\t<key>^Resources/.*\\.lproj/</key>\n\t\t<dict>\n\t\t\t<key>optional</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>1000</real>\n\t\t</dict>\n"
    "\t\t<key>^Resources/.*\\.lproj/locversion.plist$</key>\n\t\t<dict>\n\t\t\t<key>omit</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>1100</real>\n\t\t</dict>\n"
    "\t\t<key>^Resources/Base\\.lproj/</key>\n\t\t<dict>\n\t\t\t<key>weight</key>\n\t\t\t<real>1010</real>\n\t\t</dict>\n"
    "\t\t<key>^version.plist$</key>\n\t\t<true/>\n"
    "\t</dict>\n"
    "\t<key>rules2</key>\n\t<dict>\n"
    "\t\t<key>.*\\.dSYM($|/)</key>\n\t\t<dict>\n\t\t\t<key>weight</key>\n\t\t\t<real>11</real>\n\t\t</dict>\n"
    "\t\t<key>^(.*/)?\\.DS_Store$</key>\n\t\t<dict>\n\t\t\t<key>omit</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>2000</real>\n\t\t</dict>\n"
    "\t\t<key>^(Frameworks|SharedFrameworks|PlugIns|Plug-ins|XPCServices|Helpers|MacOS|Library/(Automator|Spotlight|LoginItems))/</key>\n\t\t<dict>\n\t\t\t<key>nested</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>10</real>\n\t\t</dict>\n"
    "\t\t<key>^.*</key>\n\t\t<true/>\n"
    "\t\t<key>^Info\\.plist$</key>\n\t\t<dict>\n\t\t\t<key>omit</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>20</real>\n\t\t</dict>\n"
    "\t\t<key>^PkgInfo$</key>\n\t\t<dict>\n\t\t\t<key>omit</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>20</real>\n\t\t</dict>\n"
    "\t\t<key>^Resources/</key>\n\t\t<dict>\n\t\t\t<key>weight</key>\n\t\t\t<real>20</real>\n\t\t</dict>\n"
    "\t\t<key>^Resources/.*\\.lproj/</key>\n\t\t<dict>\n\t\t\t<key>optional</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>1000</real>\n\t\t</dict>\n"
    "\t\t<key>^Resources/.*\\.lproj/locversion.plist$</key>\n\t\t<dict>\n\t\t\t<key>omit</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>1100</real>\n\t\t</dict>\n"
    "\t\t<key>^Resources/Base\\.lproj/</key>\n\t\t<dict>\n\t\t\t<key>weight</key>\n\t\t\t<real>1010</real>\n\t\t</dict>\n"
    "\t\t<key>^[^/]+$</key>\n\t\t<dict>\n\t\t\t<key>nested</key>\n\t\t\t<true/>\n\t\t\t<key>weight</key>\n\t\t\t<real>10</real>\n\t\t</dict>\n"
    "\t\t<key>^embedded\\.provisionprofile$</key>\n\t\t<dict>\n\t\t\t<key>weight</key>\n\t\t\t<real>20</real>\n\t\t</dict>\n"
    "\t\t<key>^version\\.plist$</key>\n\t\t<dict>\n\t\t\t<key>weight</key>\n\t\t\t<real>20</real>\n\t\t</dict>\n"
    "\t</dict>\n";

} // namespace

bool isMachO(const std::string& head) {
    if (head.size() < 4) return false;
    return le32(head, 0) == kMagic64 || be32(head, 0) == kFatMagic;
}

bool signBinary(std::string& bin, const SignInput& in, std::vector<SliceHash>& hashes, std::string& error) {
    hashes.clear();
    if (bin.size() >= 8 && be32(bin, 0) == kFatMagic) {
        std::vector<FatArch> arches;
        if (!readFat(bin, arches, error)) return false;
        std::vector<std::string> slices;
        for (const FatArch& a : arches) {
            slices.push_back(bin.substr(a.offset, a.size));
            SliceHash h;
            if (!signSlice(slices.back(), in, h, error)) return false;
            hashes.push_back(h);
        }
        std::string out(8 + 20 * arches.size(), '\0');
        setBe32(out, 0, kFatMagic);
        setBe32(out, 4, static_cast<std::uint32_t>(arches.size()));
        for (std::size_t i = 0; i < arches.size(); ++i) {
            const std::uint64_t offset = alignUp(out.size(), 1ull << arches[i].align);
            if (offset + slices[i].size() > 0xFFFFFFFFull) { error = tr("Mach-O çok büyük"); return false; }
            out.resize(static_cast<std::size_t>(offset), '\0');
            const std::size_t p = 8 + 20 * i;
            setBe32(out, p, arches[i].cpuType);
            setBe32(out, p + 4, arches[i].cpuSubtype);
            setBe32(out, p + 8, static_cast<std::uint32_t>(offset));
            setBe32(out, p + 12, static_cast<std::uint32_t>(slices[i].size()));
            setBe32(out, p + 16, arches[i].align);
            out += slices[i];
        }
        bin.swap(out);
        return true;
    }
    SliceHash h;
    if (!signSlice(bin, in, h, error)) return false;
    hashes.push_back(h);
    return true;
}

bool signFile(const fs::path& file, const SignInput& in, std::vector<SliceHash>& hashes, std::string& error) {
    std::string bin;
    if (!FileUtil::readFile(file, bin)) { error = tr("Okunamadı: ") + file.u8string(); return false; }
    if (!signBinary(bin, in, hashes, error)) { error = file.filename().u8string() + ": " + error; return false; }
    // Yerinde yazılır: dosyanın izinleri (çalıştırma biti) korunur.
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bin.data(), static_cast<std::streamsize>(bin.size()));
    if (!out) { error = tr("Yazılamadı: ") + file.u8string(); return false; }
    return true;
}

bool verifyBinary(const std::string& bin, std::vector<SliceHash>* hashes, std::string& error) {
    if (hashes) hashes->clear();
    std::vector<std::string> slices;
    if (bin.size() >= 8 && be32(bin, 0) == kFatMagic) {
        std::vector<FatArch> arches;
        if (!readFat(bin, arches, error)) return false;
        for (const FatArch& a : arches) slices.push_back(bin.substr(a.offset, a.size));
    } else {
        slices.push_back(bin);
    }
    for (const std::string& s : slices) {
        SliceHash h;
        if (!verifySlice(s, h, error)) return false;
        if (hashes) hashes->push_back(h);
    }
    return true;
}

std::string plistString(const std::string& xml, const std::string& key) {
    const std::string tag = "<key>" + key + "</key>";
    std::size_t at = xml.find(tag);
    if (at == std::string::npos) return {};
    at += tag.size();
    while (at < xml.size() && std::isspace(static_cast<unsigned char>(xml[at]))) ++at;
    if (xml.compare(at, 8, "<string>") != 0) return {};
    at += 8;
    const std::size_t end = xml.find("</string>", at);
    if (end == std::string::npos) return {};
    std::string v = xml.substr(at, end - at), out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '&') {
            static const std::pair<const char*, char> entities[] = {
                { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
            bool matched = false;
            for (const auto& [name, ch] : entities)
                if (v.compare(i, std::strlen(name), name) == 0) { out += ch; i += std::strlen(name) - 1; matched = true; break; }
            if (matched) continue;
        }
        out += v[i];
    }
    return out;
}

bool signBundle(const fs::path& app, const std::string& bundleId, std::string& error) {
    std::error_code ec;
    const fs::path contents = app / "Contents";
    std::string info;
    if (!FileUtil::readFile(contents / "Info.plist", info)) { error = tr("Info.plist okunamadı"); return false; }
    const std::string mainExe = plistString(info, "CFBundleExecutable");
    if (mainExe.empty()) { error = tr("Info.plist'te CFBundleExecutable yok"); return false; }
    const std::string mainRel = "MacOS/" + mainExe;
    fs::remove_all(contents / "_CodeSignature", ec);

    std::vector<std::string> files;
    for (auto it = fs::recursive_directory_iterator(contents, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        files.push_back(it->path().lexically_relative(contents).generic_u8string());
    }
    if (ec) { error = tr("Uygulama klasörü okunamadı: ") + ec.message(); return false; }
    std::sort(files.begin(), files.end());

    std::map<std::string, std::string> v1, v2;   // anahtar → plist değeri (sıralı)
    for (const std::string& rel : files) {
        const std::string name = rel.substr(rel.find_last_of('/') + 1);
        if (rel == mainRel || rel == "Info.plist" || rel == "PkgInfo" || name == ".DS_Store") continue;
        if (lproj(rel) && name == "locversion.plist") continue;
        const fs::path path = contents / fs::u8path(rel);
        std::string data;
        if (!FileUtil::readFile(path, data)) { error = tr("Okunamadı: ") + rel; return false; }
        if (nestedLocation(rel) && isMachO(data.substr(0, 4))) {
            // İç içe kod: kendi imzası; mühür onun cdhash'ini ve gereksinimini taşır.
            SignInput nested;
            nested.identifier = fs::u8path(name).stem().u8string();
            std::vector<SliceHash> hashes;
            if (!signFile(path, nested, hashes, error)) return false;
            std::stable_partition(hashes.begin(), hashes.end(),
                                  [](const SliceHash& h) { return h.cpuType == kCpuArm64; });
            std::string requirement;
            for (const SliceHash& h : hashes) {
                if (!requirement.empty()) requirement += " or ";
                requirement += "cdhash H\"" + Digest::hex(h.cdhash.data(), h.cdhash.size()) + "\"";
            }
            v2[rel] = "\t\t<dict>\n\t\t\t<key>cdhash</key>\n\t\t\t<data>\n\t\t\t" +
                      Digest::base64(hashes.front().cdhash.data(), hashes.front().cdhash.size()) +
                      "\n\t\t\t</data>\n\t\t\t<key>requirement</key>\n\t\t\t<string>" + xmlEscape(requirement) +
                      "</string>\n\t\t</dict>\n";
            continue;
        }
        const Digest::Sha1 h1 = Digest::sha1(data);
        const Digest::Sha256 h2 = Digest::sha256(data);
        const std::string optional = lproj(rel) ? "\t\t\t<key>optional</key>\n\t\t\t<true/>\n" : "";
        v2[rel] = "\t\t<dict>\n\t\t\t<key>hash2</key>\n\t\t\t<data>\n\t\t\t" + Digest::base64(h2.data(), h2.size()) +
                  "\n\t\t\t</data>\n" + optional + "\t\t</dict>\n";
        if (startsWith(rel, "Resources/") || rel == "version.plist") {
            const std::string b64 = Digest::base64(h1.data(), h1.size());
            v1[rel] = optional.empty()
                ? "\t\t<data>\n\t\t" + b64 + "\n\t\t</data>\n"
                : "\t\t<dict>\n\t\t\t<key>hash</key>\n\t\t\t<data>\n\t\t\t" + b64 + "\n\t\t\t</data>\n" + optional + "\t\t</dict>\n";
        }
    }
    std::string resources =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n<dict>\n\t<key>files</key>\n\t<dict>\n";
    for (const auto& [key, value] : v1) resources += "\t\t<key>" + xmlEscape(key) + "</key>\n" + value;
    resources += "\t</dict>\n\t<key>files2</key>\n\t<dict>\n";
    for (const auto& [key, value] : v2) resources += "\t\t<key>" + xmlEscape(key) + "</key>\n" + value;
    resources += "\t</dict>\n";
    resources += kRules;
    resources += "</dict>\n</plist>\n";

    fs::create_directories(contents / "_CodeSignature", ec);
    if (!FileUtil::writeFileAtomically(contents / "_CodeSignature" / "CodeResources", resources, &error)) return false;

    SignInput main;
    main.identifier = bundleId;
    main.infoPlist = &info;
    main.codeResources = &resources;
    std::vector<SliceHash> hashes;
    return signFile(contents / "MacOS" / fs::u8path(mainExe), main, hashes, error);
}

} // namespace MachOSigner

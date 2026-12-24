#include "Editor/Tools/Export/PeResources.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>

namespace PeResources {
namespace {

constexpr std::uint16_t kIcon = 3, kGroupIcon = 14, kVersion = 16;
constexpr std::uint16_t kEnglishUS = 1033;

std::uint16_t le16(const std::string& s, std::size_t at) {
    return static_cast<std::uint16_t>(static_cast<unsigned char>(s[at]) | (static_cast<unsigned char>(s[at + 1]) << 8));
}
std::uint32_t le32(const std::string& s, std::size_t at) {
    return static_cast<std::uint32_t>(le16(s, at)) | (static_cast<std::uint32_t>(le16(s, at + 2)) << 16);
}
void set16(std::string& s, std::size_t at, std::uint32_t v) {
    s[at] = static_cast<char>(v & 0xFF);
    s[at + 1] = static_cast<char>((v >> 8) & 0xFF);
}
void set32(std::string& s, std::size_t at, std::uint32_t v) {
    set16(s, at, v & 0xFFFF);
    set16(s, at + 2, v >> 16);
}
void put16(std::string& s, std::uint32_t v) { s += static_cast<char>(v & 0xFF); s += static_cast<char>((v >> 8) & 0xFF); }
void put32(std::string& s, std::uint32_t v) { put16(s, v & 0xFFFF); put16(s, v >> 16); }
std::uint32_t alignUp(std::uint32_t v, std::uint32_t a) { return (v + a - 1) / a * a; }

// ── PE başlıkları ───────────────────────────────────────────────────────────
struct Section {
    std::string name;
    std::uint32_t virtualSize = 0, va = 0, rawSize = 0, rawPtr = 0, characteristics = 0;
    std::size_t header = 0;       // bölüm başlığının dosyadaki yeri
};

struct Image {
    std::size_t optional = 0;     // isteğe bağlı başlığın yeri
    std::size_t directories = 0;  // veri dizinleri tablosunun yeri
    std::uint32_t directoryCount = 0;
    std::uint32_t sectionAlign = 0, fileAlign = 0;
    std::vector<Section> sections;
    int resourceSection = -1;

    std::uint32_t dirRva(std::size_t i, const std::string& s) const { return i < directoryCount ? le32(s, directories + 8 * i) : 0; }
    std::uint32_t dirSize(std::size_t i, const std::string& s) const { return i < directoryCount ? le32(s, directories + 8 * i + 4) : 0; }
    // RVA → dosya konumu; bölüm dışındaysa npos.
    std::size_t offset(std::uint32_t rva, std::uint32_t length) const {
        for (const Section& sec : sections)
            if (rva >= sec.va && static_cast<std::uint64_t>(rva) + length <= static_cast<std::uint64_t>(sec.va) + sec.rawSize)
                return static_cast<std::size_t>(sec.rawPtr) + (rva - sec.va);
        return std::string::npos;
    }
};

bool parseImage(const std::string& s, Image& img, std::string& error) {
    error = tr("Windows çalıştırıcısı (PE) okunamadı");
    if (s.size() < 0x40 || s[0] != 'M' || s[1] != 'Z') return false;
    const std::uint32_t pe = le32(s, 0x3C);
    if (static_cast<std::uint64_t>(pe) + 24 > s.size() || s.compare(pe, 4, std::string("PE\0\0", 4)) != 0) return false;
    const std::uint16_t nSections = le16(s, pe + 6), optSize = le16(s, pe + 20);
    img.optional = pe + 24;
    if (img.optional + optSize > s.size() || optSize < 96) return false;
    const std::uint16_t magic = le16(s, img.optional);
    if (magic != 0x10b && magic != 0x20b) return false;
    img.sectionAlign = le32(s, img.optional + 32);
    img.fileAlign = le32(s, img.optional + 36);
    const std::size_t countAt = img.optional + (magic == 0x20b ? 108 : 92);
    img.directories = countAt + 4;
    img.directoryCount = le32(s, countAt);
    if (img.directories + 8ull * img.directoryCount > img.optional + optSize) return false;
    if (img.sectionAlign == 0 || img.fileAlign == 0) return false;
    const std::size_t table = img.optional + optSize;
    if (table + 40ull * nSections > s.size()) return false;
    for (std::uint16_t i = 0; i < nSections; ++i) {
        const std::size_t h = table + 40u * i;
        Section sec;
        sec.name = s.substr(h, 8).c_str();
        sec.virtualSize = le32(s, h + 8);
        sec.va = le32(s, h + 12);
        sec.rawSize = le32(s, h + 16);
        sec.rawPtr = le32(s, h + 20);
        sec.characteristics = le32(s, h + 36);
        sec.header = h;
        if (static_cast<std::uint64_t>(sec.rawPtr) + sec.rawSize > s.size()) return false;
        img.sections.push_back(sec);
    }
    const std::uint32_t rsrc = img.dirRva(2, s);
    for (std::size_t i = 0; i < img.sections.size(); ++i)
        if (rsrc != 0 && img.sections[i].va == rsrc) img.resourceSection = static_cast<int>(i);
    error.clear();
    return true;
}

// ── Kaynak ağacı ────────────────────────────────────────────────────────────
struct Name {
    bool text = false;
    std::uint16_t id = 0;
    std::u16string str;
    bool operator==(const Name& o) const { return text == o.text && id == o.id && str == o.str; }
};
struct Leaf { std::uint16_t language = 0; std::uint32_t codePage = 0; std::string data; };
struct NameNode { Name name; std::vector<Leaf> leaves; };
struct TypeNode { Name name; std::vector<NameNode> names; };
using Tree = std::vector<TypeNode>;

// Adlılar önce (özgün sıralarıyla), sonra sayılar artan sırayla.
template <typename T>
void sortEntries(std::vector<T>& v) {
    std::stable_sort(v.begin(), v.end(), [](const T& a, const T& b) {
        if (a.name.text != b.name.text) return a.name.text;
        return !a.name.text && a.name.id < b.name.id;
    });
}

bool readTree(const std::string& s, const Image& img, Tree& tree, std::string& error) {
    error = tr("Windows çalıştırıcısının kaynakları okunamadı");
    if (img.resourceSection < 0) { error.clear(); return true; }   // kaynak yok: boş ağaç
    const Section& sec = img.sections[static_cast<std::size_t>(img.resourceSection)];
    const std::size_t base = sec.rawPtr;
    const std::size_t limit = static_cast<std::size_t>(sec.rawPtr) + sec.rawSize;
    struct Entry { Name name; bool dir; std::uint32_t offset; };
    auto entries = [&](std::uint32_t dirOffset, std::vector<Entry>& out) {
        const std::size_t at = base + dirOffset;
        if (at + 16 > limit) return false;
        const std::uint32_t count = static_cast<std::uint32_t>(le16(s, at + 12)) + le16(s, at + 14);
        if (at + 16 + 8ull * count > limit) return false;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t nameField = le32(s, at + 16 + 8 * i), offField = le32(s, at + 20 + 8 * i);
            Entry e;
            if (nameField & 0x80000000u) {
                const std::size_t str = base + (nameField & 0x7FFFFFFFu);
                if (str + 2 > limit) return false;
                const std::uint16_t len = le16(s, str);
                if (str + 2 + 2ull * len > limit) return false;
                e.name.text = true;
                for (std::uint16_t k = 0; k < len; ++k) e.name.str += static_cast<char16_t>(le16(s, str + 2 + 2 * k));
            } else {
                e.name.id = static_cast<std::uint16_t>(nameField & 0xFFFF);
            }
            e.dir = (offField & 0x80000000u) != 0;
            e.offset = offField & 0x7FFFFFFFu;
            out.push_back(std::move(e));
        }
        return true;
    };
    std::vector<Entry> types;
    if (!entries(0, types)) return false;
    for (const Entry& t : types) {
        if (!t.dir) return false;
        TypeNode type{ t.name, {} };
        std::vector<Entry> names;
        if (!entries(t.offset, names)) return false;
        for (const Entry& n : names) {
            if (!n.dir) return false;
            NameNode node{ n.name, {} };
            std::vector<Entry> langs;
            if (!entries(n.offset, langs)) return false;
            for (const Entry& l : langs) {
                if (l.dir || l.name.text || base + l.offset + 16 > limit) return false;
                const std::uint32_t rva = le32(s, base + l.offset), size = le32(s, base + l.offset + 4);
                const std::size_t at = img.offset(rva, size);
                if (at == std::string::npos) return false;
                node.leaves.push_back({ l.name.id, le32(s, base + l.offset + 8), s.substr(at, size) });
            }
            type.names.push_back(std::move(node));
        }
        tree.push_back(std::move(type));
    }
    error.clear();
    return true;
}

std::string writeTree(Tree tree, std::uint32_t sectionRva) {
    sortEntries(tree);
    for (TypeNode& t : tree) {
        sortEntries(t.names);
        for (NameNode& n : t.names)
            std::stable_sort(n.leaves.begin(), n.leaves.end(),
                             [](const Leaf& a, const Leaf& b) { return a.language < b.language; });
    }
    // Yerleşim: dizinler (kök, türler, adlar) → adların dizgeleri → veri girdileri → veriler.
    auto dirSize = [](std::size_t entries) { return static_cast<std::uint32_t>(16 + 8 * entries); };
    std::uint32_t cursor = dirSize(tree.size());
    std::vector<std::uint32_t> typeDir, nameDirStart;
    for (const TypeNode& t : tree) { typeDir.push_back(cursor); cursor += dirSize(t.names.size()); }
    std::vector<std::vector<std::uint32_t>> nameDir(tree.size());
    for (std::size_t i = 0; i < tree.size(); ++i)
        for (const NameNode& n : tree[i].names) { nameDir[i].push_back(cursor); cursor += dirSize(n.leaves.size()); }
    // Dizgeler (tür ve ad adları).
    std::string strings;
    const std::uint32_t stringBase = cursor;
    auto addString = [&](const std::u16string& str) {
        const std::uint32_t at = stringBase + static_cast<std::uint32_t>(strings.size());
        put16(strings, static_cast<std::uint32_t>(str.size()));
        for (char16_t c : str) put16(strings, c);
        return at;
    };
    std::vector<std::uint32_t> typeNameAt(tree.size(), 0);
    std::vector<std::vector<std::uint32_t>> nameNameAt(tree.size());
    for (std::size_t i = 0; i < tree.size(); ++i) {
        if (tree[i].name.text) typeNameAt[i] = addString(tree[i].name.str);
        for (const NameNode& n : tree[i].names) nameNameAt[i].push_back(n.name.text ? addString(n.name.str) : 0);
    }
    cursor = alignUp(stringBase + static_cast<std::uint32_t>(strings.size()), 8);
    const std::uint32_t dataEntryBase = cursor;
    std::size_t leafCount = 0;
    for (const TypeNode& t : tree) for (const NameNode& n : t.names) leafCount += n.leaves.size();
    cursor += static_cast<std::uint32_t>(16 * leafCount);

    std::string out(cursor, '\0');
    out.replace(stringBase, strings.size(), strings);
    auto writeDir = [&](std::uint32_t at, std::size_t named, std::size_t ids) {
        set16(out, at + 12, static_cast<std::uint32_t>(named));
        set16(out, at + 14, static_cast<std::uint32_t>(ids));
    };
    auto nameField = [](const Name& n, std::uint32_t textAt) { return n.text ? (0x80000000u | textAt) : n.id; };
    std::size_t typeNamed = 0;
    for (const TypeNode& t : tree) typeNamed += t.name.text ? 1 : 0;
    writeDir(0, typeNamed, tree.size() - typeNamed);
    std::uint32_t leafIndex = 0;
    for (std::size_t i = 0; i < tree.size(); ++i) {
        set32(out, 16 + 8 * i, nameField(tree[i].name, typeNameAt[i]));
        set32(out, 20 + 8 * i, 0x80000000u | typeDir[i]);
        std::size_t named = 0;
        for (const NameNode& n : tree[i].names) named += n.name.text ? 1 : 0;
        writeDir(typeDir[i], named, tree[i].names.size() - named);
        for (std::size_t j = 0; j < tree[i].names.size(); ++j) {
            const NameNode& n = tree[i].names[j];
            set32(out, typeDir[i] + 16 + 8 * j, nameField(n.name, nameNameAt[i][j]));
            set32(out, typeDir[i] + 20 + 8 * j, 0x80000000u | nameDir[i][j]);
            writeDir(nameDir[i][j], 0, n.leaves.size());
            for (std::size_t k = 0; k < n.leaves.size(); ++k) {
                const Leaf& leaf = n.leaves[k];
                const std::uint32_t entry = dataEntryBase + 16 * leafIndex++;
                set32(out, nameDir[i][j] + 16 + 8 * k, leaf.language);
                set32(out, nameDir[i][j] + 20 + 8 * k, entry);
                out.resize(alignUp(static_cast<std::uint32_t>(out.size()), 8), '\0');
                set32(out, entry, sectionRva + static_cast<std::uint32_t>(out.size()));
                set32(out, entry + 4, static_cast<std::uint32_t>(leaf.data.size()));
                set32(out, entry + 8, leaf.codePage);
                out += leaf.data;
            }
        }
    }
    return out;
}

TypeNode* findType(Tree& tree, std::uint16_t id) {
    for (TypeNode& t : tree) if (!t.name.text && t.name.id == id) return &t;
    return nullptr;
}
TypeNode& ensureType(Tree& tree, std::uint16_t id) {
    if (TypeNode* t = findType(tree, id)) return *t;
    tree.push_back(TypeNode{ Name{ false, id, {} }, {} });
    return tree.back();
}

// ── Sürüm bilgisi (VS_VERSIONINFO) ─────────────────────────────────────────
std::u16string utf16(const std::string& s) {
    std::u16string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::uint32_t cp = 0xFFFD;
        std::size_t n = 1;
        if (c < 0x80) cp = c;
        else if ((c >> 5) == 0x6 && i + 1 < s.size()) { cp = ((c & 0x1Fu) << 6) | (s[i + 1] & 0x3F); n = 2; }
        else if ((c >> 4) == 0xE && i + 2 < s.size()) { cp = ((c & 0x0Fu) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); n = 3; }
        else if ((c >> 3) == 0x1E && i + 3 < s.size()) {
            cp = ((c & 0x07u) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
            n = 4;
        }
        i += n;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out += static_cast<char16_t>(0xD800 + (cp >> 10));
            out += static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
        } else {
            out += static_cast<char16_t>(cp);
        }
    }
    return out;
}

std::string utf8(const std::u16string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        std::uint32_t cp = s[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size()) cp = 0x10000 + ((cp - 0xD800) << 10) + (s[++i] - 0xDC00);
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

// Düğüm: wLength, wValueLength, wType, szKey, hizalama, değer, hizalama, çocuklar.
std::string node(const std::u16string& key, const std::string& value, std::size_t valueLength, bool text,
                 const std::vector<std::string>& children) {
    auto pad = [](std::string& b) { while (b.size() % 4) b += '\0'; };
    std::string b(6, '\0');
    for (char16_t c : key) put16(b, c);
    put16(b, 0);
    pad(b);
    b += value;
    for (const std::string& child : children) { pad(b); b += child; }
    set16(b, 0, static_cast<std::uint32_t>(b.size()));
    set16(b, 2, static_cast<std::uint32_t>(valueLength));
    set16(b, 4, text ? 1 : 0);
    return b;
}

std::string textNode(const std::u16string& key, const std::u16string& value) {
    std::string v;
    for (char16_t c : value) put16(v, c);
    put16(v, 0);
    return node(key, v, value.size() + 1, true, {});
}

std::string versionBlob(const VersionInfo& info) {
    unsigned parts[4] = { 0, 0, 0, 0 };
    std::sscanf(info.version.c_str(), "%u.%u.%u.%u", &parts[0], &parts[1], &parts[2], &parts[3]);
    const std::uint32_t ms = (std::min(parts[0], 0xFFFFu) << 16) | std::min(parts[1], 0xFFFFu);
    const std::uint32_t ls = (std::min(parts[2], 0xFFFFu) << 16) | std::min(parts[3], 0xFFFFu);
    const std::uint32_t fixed[13] = {
        0xFEEF04BD, 0x00010000, ms, ls, ms, ls,
        0x3F /*FILEFLAGSMASK*/, 0, 0x00040004 /*VOS_NT_WINDOWS32*/, 0x1 /*VFT_APP*/, 0, 0, 0 };
    std::string fixedBlob;
    for (std::uint32_t v : fixed) put32(fixedBlob, v);
    const std::u16string title = utf16(info.title), version = utf16(info.version);
    const std::string table = node(u"040904B0", {}, 0, true, {
        textNode(u"FileDescription", title),
        textNode(u"FileVersion", version),
        textNode(u"InternalName", utf16(info.fileName)),
        textNode(u"OriginalFilename", utf16(info.fileName + ".exe")),
        textNode(u"ProductName", title),
        textNode(u"ProductVersion", version),
    });
    const std::string strings = node(u"StringFileInfo", {}, 0, true, { table });
    const std::string translation = node(u"Translation", std::string("\x09\x04\xB0\x04", 4), 4, false, {});
    const std::string vars = node(u"VarFileInfo", {}, 0, true, { translation });
    return node(u"VS_VERSION_INFO", fixedBlob, fixedBlob.size(), false, { strings, vars });
}

void setIcons(Tree& tree, const std::vector<AppIcons::IconEntry>& icons) {
    std::vector<std::uint16_t> langs;
    std::set<std::uint16_t> oldIcons;
    TypeNode& groups = ensureType(tree, kGroupIcon);
    sortEntries(groups.names);
    if (groups.names.empty()) groups.names.push_back(NameNode{ Name{ false, 1, {} }, {} });
    NameNode& group = groups.names.front();   // Gezgin ilk grubu gösterir
    for (const Leaf& leaf : group.leaves) {
        langs.push_back(leaf.language);
        const std::string& d = leaf.data;
        if (d.size() < 6) continue;
        const std::uint16_t count = le16(d, 4);
        for (std::uint16_t i = 0; i < count && 6u + 14u * (i + 1u) <= d.size(); ++i)
            oldIcons.insert(le16(d, 6 + 14 * i + 12));
    }
    if (langs.empty()) langs.push_back(kEnglishUS);
    TypeNode& images = ensureType(tree, kIcon);
    images.names.erase(std::remove_if(images.names.begin(), images.names.end(), [&](const NameNode& n) {
        return !n.name.text && oldIcons.count(n.name.id);
    }), images.names.end());
    std::set<std::uint16_t> used;
    for (const NameNode& n : images.names) if (!n.name.text) used.insert(n.name.id);
    std::string dir;
    put16(dir, 0); put16(dir, 1); put16(dir, static_cast<std::uint32_t>(icons.size()));
    std::uint16_t next = 1;
    for (const AppIcons::IconEntry& icon : icons) {
        while (used.count(next)) ++next;
        used.insert(next);
        dir += static_cast<char>(icon.size >= 256 ? 0 : icon.size);
        dir += static_cast<char>(icon.size >= 256 ? 0 : icon.size);
        dir += '\0'; dir += '\0';
        put16(dir, 1); put16(dir, 32);
        put32(dir, static_cast<std::uint32_t>(icon.png.size()));
        put16(dir, next);
        NameNode image{ Name{ false, next, {} }, {} };
        for (std::uint16_t lang : langs) image.leaves.push_back({ lang, 0, icon.png });
        images.names.push_back(std::move(image));
    }
    group.leaves.clear();
    for (std::uint16_t lang : langs) group.leaves.push_back({ lang, 0, dir });
}

void setVersion(Tree& tree, const VersionInfo& info) {
    TypeNode& type = ensureType(tree, kVersion);
    NameNode* target = nullptr;
    for (NameNode& n : type.names) if (!n.name.text && n.name.id == 1) target = &n;
    if (!target) { type.names.push_back(NameNode{ Name{ false, 1, {} }, {} }); target = &type.names.back(); }
    const std::string blob = versionBlob(info);
    if (target->leaves.empty()) target->leaves.push_back({ kEnglishUS, 0, {} });
    for (Leaf& leaf : target->leaves) leaf.data = blob;
}

std::uint32_t checksum(const std::string& s, std::size_t skip) {
    std::uint64_t sum = 0;
    for (std::size_t i = 0; i < s.size(); i += 2) {
        if (i == skip || i == skip + 2) continue;
        std::uint32_t word = static_cast<unsigned char>(s[i]);
        if (i + 1 < s.size()) word |= static_cast<std::uint32_t>(static_cast<unsigned char>(s[i + 1])) << 8;
        sum += word;
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    sum = (sum & 0xFFFF) + (sum >> 16);
    return static_cast<std::uint32_t>(sum + s.size());
}

const std::string* versionData(const std::string& pe, std::vector<Resource>& all) {
    std::string error;
    if (!list(pe, all, error)) return nullptr;
    for (const Resource& r : all) if (r.type == kVersion) return &r.data;
    return nullptr;
}

} // namespace

bool list(const std::string& pe, std::vector<Resource>& out, std::string& error) {
    out.clear();
    Image img;
    Tree tree;
    if (!parseImage(pe, img, error) || !readTree(pe, img, tree, error)) return false;
    for (const TypeNode& t : tree) {
        if (t.name.text) continue;
        for (const NameNode& n : t.names)
            for (const Leaf& l : n.leaves) out.push_back({ t.name.id, n.name.text ? std::uint16_t(0) : n.name.id, l.language, l.data });
    }
    return true;
}

std::string fileVersion(const std::string& pe) {
    std::vector<Resource> all;
    const std::string* data = versionData(pe, all);
    if (!data) return {};
    const std::string sig("\xBD\x04\xEF\xFE", 4);
    const std::size_t at = data->find(sig);
    if (at == std::string::npos || at + 16 > data->size()) return {};
    const std::uint32_t ms = le32(*data, at + 8), ls = le32(*data, at + 12);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u", ms >> 16, ms & 0xFFFF, ls >> 16);
    return buf;
}

std::string versionString(const std::string& pe, const std::string& key) {
    std::vector<Resource> all;
    const std::string* data = versionData(pe, all);
    if (!data) return {};
    std::string needle;
    for (char16_t c : utf16(key)) put16(needle, c);
    put16(needle, 0);
    std::size_t at = data->find(needle);
    if (at == std::string::npos) return {};
    at += needle.size();
    while (at % 4) ++at;   // değer 32 bit hizalı (düğüm başı 4'e hizalı)
    std::u16string value;
    for (; at + 1 < data->size(); at += 2) {
        const char16_t c = le16(*data, at);
        if (c == 0) break;
        value += c;
    }
    return utf8(value);
}

bool apply(std::string& pe, const std::vector<AppIcons::IconEntry>& icons, const VersionInfo* version,
           std::string& error) {
    Image img;
    Tree tree;
    if (!parseImage(pe, img, error) || !readTree(pe, img, tree, error)) return false;
    if (img.resourceSection < 0) { error = tr("Windows çalıştırıcısında kaynak bölümü (.rsrc) yok"); return false; }
    const std::size_t ri = static_cast<std::size_t>(img.resourceSection);
    const Section rsrc = img.sections[ri];
    // .rsrc'den sonra yalnız .reloc gelebilir: o bölümün içeriği kendi yerine bağlı değildir.
    for (std::size_t j = ri + 1; j < img.sections.size(); ++j)
        if (img.sections[j].name != ".reloc" || img.sections[j].rawPtr < rsrc.rawPtr + rsrc.rawSize ||
            img.sections[j].va < rsrc.va) {
            error = tr("Windows çalıştırıcısının bölüm düzeni desteklenmiyor (.rsrc'den sonra ") +
                    img.sections[j].name + ")";
            return false;
        }
    if (icons.size()) setIcons(tree, icons);
    if (version) setVersion(tree, *version);

    const std::string data = writeTree(std::move(tree), rsrc.va);
    const std::uint32_t newRaw = alignUp(static_cast<std::uint32_t>(data.size()), img.fileAlign);
    std::string out = pe.substr(0, rsrc.rawPtr);
    out += data;
    out.resize(static_cast<std::size_t>(rsrc.rawPtr) + newRaw, '\0');
    set32(out, rsrc.header + 8, static_cast<std::uint32_t>(data.size()));
    set32(out, rsrc.header + 16, newRaw);
    set32(out, img.directories + 8 * 2 + 4, static_cast<std::uint32_t>(data.size()));

    std::uint32_t vaCursor = alignUp(rsrc.va + static_cast<std::uint32_t>(data.size()), img.sectionAlign);
    std::uint32_t rawEnd = rsrc.rawPtr + rsrc.rawSize;
    for (std::size_t j = ri + 1; j < img.sections.size(); ++j) {
        const Section& sec = img.sections[j];
        const std::uint32_t delta = vaCursor - sec.va;   // işaretsiz sarma toplamda doğru sonuç verir
        for (std::uint32_t d = 0; d < img.directoryCount; ++d) {
            if (d == 4) continue;   // sertifika tablosu RVA değil, dosya konumudur
            const std::uint32_t rva = img.dirRva(d, pe);
            if (rva != 0 && rva >= sec.va && rva < sec.va + std::max(sec.virtualSize, sec.rawSize))
                set32(out, img.directories + 8 * d, rva + delta);
        }
        set32(out, sec.header + 12, vaCursor);
        set32(out, sec.header + 20, static_cast<std::uint32_t>(out.size()));
        out += pe.substr(sec.rawPtr, sec.rawSize);
        rawEnd = std::max(rawEnd, sec.rawPtr + sec.rawSize);
        vaCursor = alignUp(vaCursor + std::max(sec.virtualSize, 1u), img.sectionAlign);
    }
    // Bölümlerden sonra gelen veri korunur; imza (sertifika tablosu) atılır.
    std::size_t overlayEnd = pe.size();
    if (const std::uint32_t cert = img.dirRva(4, pe); cert != 0 && cert >= rawEnd && cert < pe.size()) {
        overlayEnd = cert;
        set32(out, img.directories + 8 * 4, 0);
        set32(out, img.directories + 8 * 4 + 4, 0);
    }
    if (rawEnd < overlayEnd) out += pe.substr(rawEnd, overlayEnd - rawEnd);

    set32(out, img.optional + 56, vaCursor);   // SizeOfImage
    std::uint32_t initialized = 0;
    for (std::size_t j = 0; j < img.sections.size(); ++j)
        if (img.sections[j].characteristics & 0x40) initialized += le32(out, img.sections[j].header + 16);
    set32(out, img.optional + 8, initialized);   // SizeOfInitializedData
    set32(out, img.optional + 64, 0);
    set32(out, img.optional + 64, checksum(out, img.optional + 64));
    pe.swap(out);
    return true;
}

bool applyFile(const std::filesystem::path& exe, const std::vector<AppIcons::IconEntry>& icons,
               const VersionInfo* version, std::string& error) {
    std::string pe;
    if (!FileUtil::readFile(exe, pe)) { error = tr("Okunamadı: ") + exe.u8string(); return false; }
    if (!apply(pe, icons, version, error)) return false;
    return FileUtil::writeFileAtomically(exe, pe, &error);
}

} // namespace PeResources

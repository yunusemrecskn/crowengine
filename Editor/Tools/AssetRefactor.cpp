#include "Editor/Tools/AssetRefactor.h"
#include "Editor/UI/EditorLang.h"
#include "Assets/AssetMeta.h"
#include "Core/FileUtil.h"
#include "Editor/Content/AssetTypes.h"
#include "Editor/Tools/ModelRefs.h"
#include "Editor/Tools/TextSearch.h"
#include "Scene/Autotile.h"
#include <algorithm>
#include <fstream>

namespace fs = std::filesystem;

namespace AssetRefactor {

namespace {

// Tırnaklı başvuruları sayar; out verilirse yeni yollu metni yazar. Dosyada
// yalnız tam yol ("art/a.png"), klasörde yalnız önek ("art/...) eşleşir:
// "art" adında bir nesne adı klasör başvurusu sayılmaz.
int scan(const std::string& text, const Move& move, std::string* out) {
    const std::string needle = "\"" + move.from + (move.directory ? "/" : "\"");
    int count = 0;
    std::size_t pos = 0, copied = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        ++count;
        if (out) {
            out->append(text, copied, pos + 1 - copied);
            out->append(move.to);
            copied = pos + 1 + move.from.size();
        }
        pos += needle.size();
    }
    if (out && count) out->append(text, copied, std::string::npos);
    return count;
}

// Taşınan dosyanın yan dosyaları: (eski, yeni) köke göreli.
std::vector<std::pair<std::string, std::string>> sidecarMoves(const fs::path& root, const Move& move) {
    std::vector<std::pair<std::string, std::string>> out;
    if (move.directory) return out;   // klasörün içindekiler zaten onunla gider
    std::error_code ec;
    const auto add = [&](const std::string& from, const std::string& to) {
        if (!from.empty() && from != move.from && fs::is_regular_file(root / fs::u8path(from), ec))
            out.emplace_back(from, to);
    };
    add(AssetMeta::metaPath(move.from), AssetMeta::metaPath(move.to));
    if (AssetTypes::isImage(fs::u8path(move.from).extension().u8string()))
        add(Autotile::sidecarPath(move.from), Autotile::sidecarPath(move.to));
    return out;
}

// Modelin başvurularını saymaya yeten içerik. GLB'de yalnız baştaki JSON parçası
// okunur: gerisi (köşeler, gömülü dokular) yüzlerce MB olabilir.
bool readModelRefs(const fs::path& path, std::string& bytes) {
    if (AssetTypes::lowerExtension(path) != ".glb") return FileUtil::readFile(path, bytes);
    std::ifstream in(path, std::ios::binary);
    bytes.assign(20, '\0');
    if (!in.read(bytes.data(), 20)) return false;
    std::size_t length = 0;
    for (std::size_t i = 4; i-- > 0;) length = length << 8 | static_cast<unsigned char>(bytes[12 + i]);
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec || size < 20 || length > size - 20) return false;
    bytes.resize(20 + length);
    return length == 0 || static_cast<bool>(in.read(&bytes[20], static_cast<std::streamsize>(length)));
}

bool present(const fs::path& path) {
    std::error_code ec;
    return fs::exists(fs::symlink_status(path, ec));
}

// Hedef boş mu? Yalnız harf büyüklüğü değişen ad (macOS/Windows'ta aynı dosya) da boş sayılır.
bool targetFree(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    return !present(to) || fs::equivalent(from, to, ec);
}

} // namespace

int rewrite(std::string& text, const Move& move) {
    if (move.from.empty()) return 0;
    std::string out;
    const int count = scan(text, move, &out);
    if (count) text = std::move(out);
    return count;
}

std::string remap(const std::string& path, const Move& move) {
    if (path == move.from) return move.to;
    const std::size_t n = move.from.size();
    if (move.directory && path.size() > n && path.compare(0, n, move.from) == 0 && path[n] == '/')
        return move.to + path.substr(n);
    return {};
}

std::vector<std::string> sidecars(const fs::path& root, const std::string& rel) {
    std::vector<std::string> out;
    for (const auto& [from, to] : sidecarMoves(root, { rel, rel, false })) out.push_back(from);
    return out;
}

std::vector<FileRefs> findReferences(const fs::path& root, const std::string& rel, bool directory) {
    std::vector<FileRefs> out;
    if (rel.empty()) return out;
    const Move probe{ rel, rel, directory };
    for (const std::string& file : TextSearch::listProjectFiles(root)) {
        const fs::path path = root / fs::u8path(file);
        std::string text;
        if (ModelRefs::supports(file)) {
            // Klasörün içindeki model klasörle birlikte gider; göreli yolu bozulmaz.
            if ((directory && !remap(file, probe).empty()) || !readModelRefs(path, text)) continue;
            int count = 0;
            ModelRefs::list(text, file, [&](const std::string& target) { count += !remap(target, probe).empty(); });
            if (count) out.push_back({ file, count });
            continue;
        }
        if (!TextSearch::isTextFile(path)) continue;
        if (!FileUtil::readFile(path, text) || text.size() > 4u * 1024u * 1024u) continue;
        if (const int count = scan(text, probe, nullptr)) out.push_back({ file, count });
    }
    return out;
}

int totalReferences(const std::vector<FileRefs>& refs) {
    int total = 0;
    for (const FileRefs& r : refs) total += r.count;
    return total;
}

Result move(const fs::path& root, const Move& move, bool updateReferences) {
    Result result;
    const auto fail = [&](std::string why) {
        result.error = std::move(why);
        return result;
    };
    if (move.from.empty() || move.to.empty() || move.from == move.to) return fail(tr("Yeni yer eskisiyle aynı."));
    const fs::path from = root / fs::u8path(move.from);
    const fs::path to = root / fs::u8path(move.to);
    if (!FileUtil::isInside(from, root) || !FileUtil::isInside(to, root) ||
        from.lexically_normal() == root.lexically_normal())
        return fail(tr("Proje klasörünün dışına taşınamaz."));
    std::error_code ec;
    if (!present(from)) return fail(tr("Bulunamadı: ") + move.from);
    if (move.directory && !remap(move.to, move).empty())
        return fail(tr("Klasör kendi içine taşınamaz."));
    if (!fs::is_directory(to.parent_path(), ec)) return fail(tr("Hedef klasör yok."));
    if (!targetFree(from, to)) return fail(tr("Bu adda bir öğe zaten var: ") + to.filename().u8string());

    const auto sides = sidecarMoves(root, move);
    for (const auto& [sideFrom, sideTo] : sides)
        if (!targetFree(root / fs::u8path(sideFrom), root / fs::u8path(sideTo)))
            return fail(tr("Yan dosya zaten var: ") + sideTo);

    // Başvurular taşımadan önce eski yerlerinde bulunur.
    std::vector<FileRefs> refs =
        updateReferences ? findReferences(root, move.from, move.directory) : std::vector<FileRefs>{};
    // Taşınan model de başka klasöre gidince kendi dosyalarını (.bin, .mtl, doku) bulabilmeli.
    if (updateReferences)
        for (const std::string& file : TextSearch::listProjectFiles(root))
            if (ModelRefs::supports(file) && !remap(file, move).empty() &&
                std::none_of(refs.begin(), refs.end(), [&](const FileRefs& r) { return r.path == file; }))
                refs.push_back({ file, 0 });

    fs::rename(from, to, ec);
    if (ec) return fail(tr("Taşınamadı: ") + ec.message());
    result.ok = true;
    result.moved.emplace_back(move.from, move.to);
    for (const auto& [sideFrom, sideTo] : sides) {
        fs::rename(root / fs::u8path(sideFrom), root / fs::u8path(sideTo), ec);
        if (ec) result.warnings.push_back(sideFrom + tr(" taşınamadı: ") + ec.message());
        else result.moved.emplace_back(sideFrom, sideTo);
    }

    for (const FileRefs& ref : refs) {
        std::string now = remap(ref.path, move);
        for (const auto& [sideFrom, sideTo] : sides)
            if (ref.path == sideFrom) now = sideTo;
        if (now.empty()) now = ref.path;
        const fs::path path = root / fs::u8path(now);
        std::string text, error;
        if (!FileUtil::readFile(path, text)) {
            result.warnings.push_back(now + tr(" okunamadı"));
            continue;
        }
        const auto before = Digest::sha256(text);
        const int count = ModelRefs::supports(now)
            ? ModelRefs::rewrite(text, ref.path, now, [&](const std::string& target) { return remap(target, move); })
            : rewrite(text, move);
        if (count == 0) continue;
        if (!FileUtil::writeFileAtomically(path, text, &error)) {
            result.warnings.push_back(now + tr(" yazılamadı: ") + error);
            continue;
        }
        result.rewritten.emplace(now, Result::Rewrite{before, Digest::sha256(text), text.size()});
        result.references += count;
    }
    return result;
}

} // namespace AssetRefactor

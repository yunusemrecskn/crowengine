#include "Editor/Content/EditableText.h"
#include "Editor/Content/AssetTypes.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include "Core/Utf8.h"
#include <fstream>

namespace EditableText {
namespace fs = std::filesystem;

std::string tableError(const Localization::TableIssue& issue) {
    if (issue.code == Localization::TableIssue::Ok) return {};
    return tr("Satır ") + std::to_string(issue.row) + tr(", sütun ") + std::to_string(issue.column) +
           " — " + tr(issue.description());
}

bool validate(std::string_view bytes, std::string& error) {
    error.clear();
    if (bytes.size() > AssetTypes::maxTextBytes) {
        error = tr("Dosya 4 MiB güvenli düzenleme sınırını aşıyor.");
        return false;
    }
    if (bytes.find('\0') != std::string_view::npos || !Utf8::valid(bytes)) {
        error = tr("Dosya geçerli bir UTF-8 metni olmalı. İkili veriler düzenlenemez.");
        return false;
    }
    std::size_t line = 1;
    for (std::size_t start = 0; start < bytes.size(); ++line) {
        const auto end = bytes.find('\n', start);
        if ((end == std::string_view::npos ? bytes.size() : end) - start > AssetTypes::maxLineBytes) {
            error = tr("Satır ") + std::to_string(line) + tr(" 1 MiB sınırını aşıyor; güvenli görüntüleme için dosya açılmadı.");
            return false;
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return true;
}

bool read(const fs::path& file, std::string& text, std::string& error, const fs::path& project) {
    error.clear();
    if (!AssetTypes::isText(AssetTypes::lowerExtension(file))) {
        error = tr("Bu tür kod editöründe açılamaz. Yardım menüsündeki Dosya türleri bölümüne bakın.");
        return false;
    }
    std::error_code ec;
    const auto target = fs::canonical(file, ec);
    if (ec || !fs::is_regular_file(target, ec)) {
        error = tr("Dosya açılamadı: ") + file.u8string();
        return false;
    }
    if (!project.empty()) {
        const auto root = fs::canonical(project, ec);
        if (ec || !FileUtil::isInside(target, root) || !AssetTypes::isText(AssetTypes::lowerExtension(target))) {
            error = tr("Yalnızca açık projedeki desteklenen metin dosyaları düzenlenebilir.");
            return false;
        }
    }
    std::ifstream input(target, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size < 0) {
        error = tr("Dosya boyutu okunamadı: ") + file.u8string();
        return false;
    }
    if (static_cast<std::uintmax_t>(size) > AssetTypes::maxTextBytes) {
        error = tr("Dosya 4 MiB güvenli düzenleme sınırını aşıyor: ") + file.u8string();
        return false;
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    input.seekg(0);
    if (!input || !input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) {
        error = tr("Dosya eksiksiz okunamadı: ") + file.u8string();
        return false;
    }
    if (!validate(bytes, error)) { error += "\n" + file.u8string(); return false; }
    text = std::move(bytes);
    return true;
}

bool unchanged(const fs::path& file, const Digest::Sha256& original, std::string& error, const fs::path& project) {
    std::string disk;
    if (!read(file, disk, error, project)) return false;
    if (Digest::sha256(disk) == original) return true;
    error = tr("Dosya açıldıktan sonra diskte değişti. Çalışmanız korundu. Değişiklikleri karşılaştırmak için dosyayı yeniden açın.");
    return false;
}
} // namespace EditableText

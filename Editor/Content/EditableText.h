#pragma once
#include "Core/Digest.h"
#include "Core/Localization.h"
#include <filesystem>
#include <string>
#include <string_view>

// Kod sekmeleri, dosya araması ve çeviri tablosu aynı dosyaları okuyabilmeli.
// Boyut ve kodlama ImGui'ye metin vermeden önce kontrol edilir.
namespace EditableText {
std::string tableError(const Localization::TableIssue& issue);
bool validate(std::string_view bytes, std::string& error);
bool read(const std::filesystem::path& file, std::string& text, std::string& error,
          const std::filesystem::path& project = {});
bool unchanged(const std::filesystem::path& file, const Digest::Sha256& original, std::string& error,
               const std::filesystem::path& project = {});
} // namespace EditableText

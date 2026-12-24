#pragma once
#include "Editor/Content/AssetTypes.h"

namespace FileGuide {
const char* title(AssetTypes::Kind kind);
const char* usage(AssetTypes::Kind kind);
const char* unsupportedFormat(std::string_view extension);
const char* context(const std::filesystem::path& relative, bool sceneOrPrefab);
} // namespace FileGuide

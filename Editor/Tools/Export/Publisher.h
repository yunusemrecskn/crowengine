#pragma once
#include "Editor/Tools/GameExporter.h"

// Kurulu editör ile kaynak derlemesi aynı ship_game aracını kullanır.
// Bu yol sadece bu makinenin platformu için statik oyuncu üretir.
namespace Publisher {
enum class Mode { Standard, Sealed, Steam };
struct Settings {
    Mode mode = Mode::Standard;
    std::string appId, depotId, steamSdk;
    bool preview = true;
};
bool available();
bool validate(const ExportOptions& options, const Settings& settings, std::string& error);
bool run(const ExportOptions& options, const Settings& settings, std::string& summary,
         std::string& error, ExportReport& report);
} // namespace Publisher

#include "Editor/UI/EditorLang.h"
#include "Core/Localization.h"
#include "Core/Utf8.h"
#include <SDL2/SDL.h>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string_view>
#include <unordered_map>

namespace EditorLang {
namespace {

struct Pair { const char* tr; const char* en; };

// Katalog: Türkçe kaynak metni → İngilizce karşılığı. Anahtarlar kaynaktaki
// dizgelerle birebir aynıdır (kaçış dizileri dahil); tools/lang/catalog.py
// eksik ve kullanılmayan girdileri raporlar.
constexpr Pair kEnglish[] = {
#include "Editor/Lang/English.inc"
};

std::atomic<Lang> g_lang{ Lang::Turkish };

const std::unordered_map<std::string_view, const char*>& englishMap() {
    static const auto map = [] {
        std::unordered_map<std::string_view, const char*> m;
        m.reserve(sizeof(kEnglish) / sizeof(kEnglish[0]));
        for (const Pair& p : kEnglish) m.emplace(p.tr, p.en);
        return m;
    }();
    return map;
}

// "Etiket##kimlik" → çevrilmiş etiket + aynı sonek. Birleştirilen metinler
// içerikle saklanır; dönen gösterici program boyunca geçerli kalır.
const char* composed(std::string_view label, const char* translated, std::string_view suffix) {
    static std::mutex mutex;
    static std::unordered_map<std::string, std::string> cache;
    std::string key;
    key.reserve(label.size() + suffix.size() + 1);
    key.append(label).append(suffix);
    std::lock_guard<std::mutex> lock(mutex);
    auto it = cache.find(key);
    if (it == cache.end())
        it = cache.emplace(std::move(key), std::string(translated).append(suffix)).first;
    return it->second.c_str();
}

const char* lookup(std::string_view text) {
    const auto& map = englishMap();
    const auto it = map.find(text);
    return it == map.end() ? nullptr : it->second;
}

} // namespace

void setLanguage(Lang lang) { g_lang.store(lang); }
Lang language() { return g_lang.load(); }

Lang resolve(const std::string& preference) {
    if (preference == "tr") return Lang::Turkish;
    if (preference == "en") return Lang::English;
    std::string system = Localization::systemLanguage();
    if (system.empty()) {
        if (SDL_Locale* locales = SDL_GetPreferredLocales()) {
            if (locales[0].language) system = locales[0].language;
            SDL_free(locales);
        }
    }
    // Sistem dili hiç bilinmiyorsa editörün kendi dili (Türkçe) kalır.
    if (system.empty() || system.rfind("tr", 0) == 0) return Lang::Turkish;
    return Lang::English;
}

const char* tr(const char* text) {
    if (!text || !text[0] || g_lang.load() == Lang::Turkish) return text;
    const std::string_view all(text);
    if (const char* hit = lookup(all)) return hit;
    // "Etiket##kimlik": yalnız etiket çevrilir.
    const std::size_t hash = all.find("##");
    if (hash != std::string_view::npos && hash > 0) {
        const std::string_view label = all.substr(0, hash);
        if (const char* hit = lookup(label)) return composed(label, hit, all.substr(hash));
    }
    return text;
}

std::string tr(const std::string& text) {
    if (g_lang.load() == Lang::Turkish) return text;
    return tr(text.c_str());
}

std::string upper(const char* text) {
    if (!text) return {};
    if (g_lang.load() == Lang::Turkish) return Utf8::toUpperTr(text);
    std::string out(text);
    for (char& c : out)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return Utf8::toUpperTr(out);   // ASCII dışı harfler (ör. ü) yine büyür
}

std::size_t catalogSize() { return sizeof(kEnglish) / sizeof(kEnglish[0]); }
bool hasTranslation(const char* text) { return text && lookup(text) != nullptr; }

} // namespace EditorLang

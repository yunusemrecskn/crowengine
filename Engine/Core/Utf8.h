#pragma once
#include <cstdint>
#include <string>
#include <string_view>

// ══════════════════════════════════════════════════════════════════════════════
//  Utf8 — metin kod noktalarına ayrıştırma
//
//  Motordaki bütün metinler (sahne dosyaları, editör, script'ler) UTF-8'dir.
//  Çizim ve ölçüm bayt bayt değil kod noktası kod noktası ilerler; aksi halde
//  "ş" gibi iki baytlık harfler iki bozuk karaktere dönüşür.
// ══════════════════════════════════════════════════════════════════════════════
namespace Utf8 {

constexpr uint32_t kReplacement = 0xFFFD;

// text[i]'den bir kod noktası okur ve i'yi sonraki karaktere ilerletir.
// Geçersiz ya da yarım dizide U+FFFD döner ve yalnız bir bayt ilerler; böylece
// bozuk bir bayt sonraki geçerli harfleri yutmaz.
inline uint32_t next(std::string_view text, std::size_t& i) {
    const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(text[k]); };
    const unsigned char lead = byte(i);
    if (lead < 0x80) { ++i; return lead; }

    int extra = 0;
    uint32_t cp = 0, minimum = 0;
    if      ((lead & 0xE0) == 0xC0) { extra = 1; cp = lead & 0x1Fu; minimum = 0x80; }
    else if ((lead & 0xF0) == 0xE0) { extra = 2; cp = lead & 0x0Fu; minimum = 0x800; }
    else if ((lead & 0xF8) == 0xF0) { extra = 3; cp = lead & 0x07u; minimum = 0x10000; }
    else { ++i; return kReplacement; }

    if (i + static_cast<std::size_t>(extra) >= text.size()) {   // yarım kalmış dizi
        ++i;
        return kReplacement;
    }
    for (int k = 1; k <= extra; ++k) {
        const unsigned char cont = byte(i + static_cast<std::size_t>(k));
        if ((cont & 0xC0) != 0x80) { ++i; return kReplacement; }
        cp = (cp << 6) | (cont & 0x3Fu);
    }
    // Aşırı uzun kodlama, vekil çiftler ve Unicode dışı değerler geçersizdir.
    if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        ++i;
        return kReplacement;
    }
    i += static_cast<std::size_t>(extra) + 1;
    return cp;
}

// Kod düzenleyici ve CSV ızgarası bozuk bir baytı U+FFFD'ye dönüştürüp
// kaydetmemeli. Geçerli bir U+FFFD üç bayttır, bozuk dizi bir bayt ilerler.
inline bool valid(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        if (static_cast<unsigned char>(text[i]) < 0x80) { ++i; continue; }
        const auto before = i;
        if (next(text, i) == kReplacement && i == before + 1) return false;
    }
    return true;
}

// Kod noktasını UTF-8 olarak ekler (geçersiz değer U+FFFD olur).
inline void append(std::string& out, uint32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = kReplacement;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// ── Türkçe kurallarla büyük/küçük harf ──────────────────────────────────
//  I ↔ ı ve İ ↔ i ayrı harflerdir (std::tolower bunları bilmez, çok baytlı
//  harfleri de bayt bayt bozar). Latin-1 ve Latin Genişletilmiş-A kapsanır.
inline uint32_t lowerTr(uint32_t cp) {
    if (cp == 'I') return 0x131;                        // I → ı
    if (cp == 0x130) return 'i';                        // İ → i
    if (cp >= 'A' && cp <= 'Z') return cp + 32;
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 32;
    if ((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14A && cp <= 0x177))
        return (cp % 2 == 0) ? cp + 1 : cp;
    if ((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E))
        return (cp % 2 == 1) ? cp + 1 : cp;
    if (cp == 0x178) return 0xFF;
    return cp;
}
inline uint32_t upperTr(uint32_t cp) {
    if (cp == 'i') return 0x130;                        // i → İ
    if (cp == 0x131) return 'I';                        // ı → I
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
    if (cp == 0xFF) return 0x178;
    if ((cp >= 0x101 && cp <= 0x137) || (cp >= 0x14B && cp <= 0x177))
        return (cp % 2 == 1) ? cp - 1 : cp;
    if ((cp >= 0x13A && cp <= 0x148) || (cp >= 0x17A && cp <= 0x17E))
        return (cp % 2 == 0) ? cp - 1 : cp;
    return cp;
}
inline std::string toUpperTr(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 4);
    for (std::size_t i = 0; i < text.size();) append(out, upperTr(next(text, i)));
    return out;
}
inline std::string toLowerTr(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 4);
    for (std::size_t i = 0; i < text.size();) append(out, lowerTr(next(text, i)));
    return out;
}

// Arama anahtarı: küçük harf ve aksansız. "kivilcim" araması "Kıvılcım"ı,
// "GÖZLER" araması "gözler"i bulur; iki taraf da bu anahtardan geçirilir.
inline std::string searchKey(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        uint32_t cp = lowerTr(next(text, i));
        switch (cp) {
            case 0x131: case 0xEC: case 0xED: case 0xEE: case 0xEF: cp = 'i'; break;   // ı ì í î ï
            case 0x15F: cp = 's'; break;                                                // ş
            case 0x11F: cp = 'g'; break;                                                // ğ
            case 0xE7:  cp = 'c'; break;                                                // ç
            case 0xF1:  cp = 'n'; break;                                                // ñ
            case 0xFD: case 0xFF: cp = 'y'; break;
            default:
                if (cp >= 0xE0 && cp <= 0xE5) cp = 'a';
                else if (cp >= 0xE8 && cp <= 0xEB) cp = 'e';
                else if ((cp >= 0xF2 && cp <= 0xF6) || cp == 0xF8) cp = 'o';
                else if (cp >= 0xF9 && cp <= 0xFC) cp = 'u';
                break;
        }
        append(out, cp);
    }
    return out;
}

// hay, needle'ı (büyük/küçük harf ve aksan gözetmeden) içeriyor mu?
inline bool containsLoose(const std::string& hay, const std::string& needle) {
    return needle.empty() || searchKey(hay).find(searchKey(needle)) != std::string::npos;
}

} // namespace Utf8

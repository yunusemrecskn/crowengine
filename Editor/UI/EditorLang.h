#pragma once
#include <cstddef>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  EditorLang — editörün arayüz dili (Türkçe / English)
//
//  Kaynaktaki arayüz metinleri Türkçedir ve aynı zamanda çeviri anahtarıdır:
//  tr("Kaydet") Türkçede olduğu gibi döner, İngilizcede kataloğdaki karşılığı
//  (Editor/Lang/English.inc). Karşılığı olmayan metin Türkçe kalır.
//
//  Kullanıcının verdiği adlar (nesne, dosya, sahne, katman, animasyon...)
//  tr()'den GEÇMEZ: dil değişince hiyerarşideki adlar olduğu gibi kalır.
//
//  "Etiket##kimlik" biçiminde yalnız etiket çevrilir. Panel pencerelerinin
//  ImGui adları çevrilmez (yerleşim ve odak onlara bağlıdır); başlıkta
//  görünen ad çizilirken çevrilir.
//
//  Dil anında değişir: arayüz her karede yeniden çizildiği için tr() bir
//  sonraki karede yeni dili döndürür. Bu yüzden tr() sonucu static bir
//  değişkende ya da kurucuda saklanmaz; gösterildiği yerde çağrılır.
// ══════════════════════════════════════════════════════════════════════════════
namespace EditorLang {

enum class Lang { Turkish, English };

void setLanguage(Lang lang);
Lang language();
inline bool english() { return language() == Lang::English; }

// Tercih: "auto" (işletim sisteminin dili; Türkçe değilse İngilizce), "tr", "en".
Lang resolve(const std::string& preference);

#if defined(__GNUC__) || defined(__clang__)
#  define CROWENGINE_FORMAT_ARG(n) __attribute__((format_arg(n)))
#else
#  define CROWENGINE_FORMAT_ARG(n)
#endif

// Biçim dizgesi olarak da kullanılabilir: ImGui::Text(tr("%d nesne"), n).
// Dönen gösterici program boyunca geçerlidir.
const char* tr(const char* text) CROWENGINE_FORMAT_ARG(1);
std::string tr(const std::string& text);

// Büyük harf: Türkçede i→İ, ı→I (Utf8::toUpperTr); İngilizcede i→I.
std::string upper(const char* text);

// Testler ve katalog denetimi için.
std::size_t catalogSize();
bool hasTranslation(const char* text);

} // namespace EditorLang

using EditorLang::tr;

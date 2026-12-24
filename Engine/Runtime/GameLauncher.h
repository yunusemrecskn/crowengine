#pragma once
#include "Platform/AppConfig.h"
#include <optional>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  GameLauncher — oyunu başlatan ortak giriş (Faz B10d)
//
//  Oyun çalıştırıcısı (Apps/Player/main.cpp) ve editör (Apps/Editor/main.cpp)
//  ikisi de kullanır; editör uygulaması da şu durumlarda oyun olarak açılır:
//    --project <klasör>  editörün "Ayrı pencerede oyna"sı (dışa aktarmadan dene)
//    game.pak            dışa aktarılmış oyunun paketi (.app'in içinde, exe'nin
//                        yanında ya da sonuna eklenmiş)
//    game_boot.json      dışa aktarılmış oyunun kimliği (sahne, pencere, dil)
//
//  Motor hiçbir oyunu tanımaz: oyunun davranışı sahne dosyalarındaki
//  script'lerden (Scripts/) gelir, sahneler arası geçişi script'ler yapar.
// ══════════════════════════════════════════════════════════════════════════════
namespace GameLauncher {

struct Options {
    // Script'leri uygulamaya gömülü derleme (script host'suz Windows): proje
    // seçilmemişse bu şablon açılır. Adını CMake verir (CROWENGINE_EMBEDDED_GAME).
    std::string embeddedTemplate;
};

// Süreç başı: satır tamponlu stdout, güvenli DLL arama yolları, SDL main.
void prepareProcess();
// Pencere varsayılanları ve otomasyon ezmeleri (CROWENGINE_WINDOW_SIZE, CROWENGINE_VSYNC).
AppConfig windowDefaults();
// Ayardaki çizim arka ucu ("auto" ya da tanınmayan ad: platformun varsayılanı).
std::optional<RenderBackend> rendererFromSetting(const std::string& name);

#if defined(CROWENGINE_SHIPPING)
// Paket özeti uygulamaya derlenir. Doğrulama modu pencere açmaz.
int runSealed(const std::string& root, bool verifyOnly, void (*platformCallbacks)() = nullptr);
#else
// Oyun olarak açılacaksa oyunu oynatır, çıkış kodunu exitCode'a yazar ve true
// döner. Değilse çalışma dizinini içerik köküne (proje klasörü ya da dışa
// aktarılan oyun) alır ve false döner: çağıran editörü ya da geliştirme
// oyununu açar.
bool runIfGame(int argc, char** argv, int& exitCode, const Options& options = {});
// Çalışma dizinindeki projeyi oynatır (oyun çalıştırıcısının geliştirme
// modu). Proje yoksa hata penceresi gösterir ve 1 döner.
int runWorkingDirectoryProject();
#endif

} // namespace GameLauncher

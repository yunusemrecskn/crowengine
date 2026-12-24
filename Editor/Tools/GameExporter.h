#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include "Audio/AudioMix.h"
#include "Core/ScreenFit.h"
#include "RHI/RenderCaps.h"

// ══════════════════════════════════════════════════════════════════════════════
//  GameExporter — "Oyunu Dışa Aktar" (tek dosya oyun), macOS ve Windows için
//
//  Endüstri motorlarının (Godot, GameMaker...) yaklaşımı: oyun için yeni bir
//  motor DERLENMEZ; hedef platformun hazır oyun çalıştırıcısı (dışa aktarma
//  şablonu, Editor/Tools/Export/ExportTemplates.h) kopyalanır ve projenin
//  içeriği ona eklenir. Hedef, editörün çalıştığı sistemden bağımsızdır: Mac'te
//  Windows oyunu, Windows'ta Mac oyunu üretilir (o platformun şablonu kuruluysa).
//
//    macOS   Oyun.app (tek dosya gibi taşınır) + paylaşım için Oyun-macOS.zip
//              Contents/MacOS/Oyun                 çalıştırıcı (editörsüz)
//              Contents/Resources/game.pak         bütün varlıklar + açılış ayarı
//              Contents/Frameworks/GameScripts.dylib  projenin script'leri (Release)
//              Contents/Resources/AppIcon.icns     projenin ikonu (varsa)
//              Info.plist (ad, kimlik, sürüm), ad-hoc imza (MachOSigner)
//            Zip Unix izinlerini taşır: Windows'ta üretilen Mac oyunu da açılınca çalışır.
//    Windows Oyun/Oyun.exe (paket .exe'nin sonuna eklenir) + yanında DLL'ler
//              ikon ve sürüm bilgisi .exe'nin kaynaklarına (PeResources) + Oyun-Windows.zip
//
//  Script'ler: hedef bu bilgisayarın platformuysa Release derlenir. Başka
//  platform için derlenemez (Mac kodu Apple'ın SDK'sını, Windows kodu MSVC'yi
//  ister); projede o platformda şimdiki script'lerden derlenmiş bir
//  modül (.crowengine/build/*/GameScripts.dll|.dylib) varsa o kullanılır.
//
//  Varlıklar: proje kökündeki oyun dosyaları (json/tmj/png/wav/ttf/shader...)
//  klasör yapısını koruyarak pakete girer; build/, export/, .crowengine/ gibi
//  klasörler ve kaynak kod girmez. Başlangıç sahnesi proje içinde olmalıdır.
// ══════════════════════════════════════════════════════════════════════════════

struct ExportOptions {
    // Hedef platform (varsayılan: editörün çalıştığı sistem).
    RenderPlatform platform = RHI::hostPlatform();
    // Boşsa geriye dönük uyumluluk için process çalışma dizini kullanılır.
    std::string projectRoot;
    std::string outDir   = "export/Oyunum";  // hedef klasör (göreli: proje köküne göre)
    std::string exeName  = "Oyunum";         // uygulama/dosya adı (uzantısız)
    std::string scene    = "level1.json";    // başlangıç sahnesi
    std::string title    = "Oyunum";         // pencere başlığı
    int  width  = 1600;
    int  height = 900;
    bool fullscreen = false;
    std::string version  = "1.0.0";          // oyunun sürümü
    std::string bundleId;                    // boşsa com.crowengine.<ad>
    std::string icon;                        // proje içi PNG (boşsa motorun ikonu)
    std::string language = "auto";           // çeviri dili ("auto" = oyuncunun sistem dili)
    std::string renderer = "auto";           // hedef platformun çizim arka ucu ("auto", "metal", "opengl", "vulkan")
    std::string scriptUnits = "pixels";      // Script hız birimi ("pixels" / "meters")
    bool interpolation = true;               // fizik interpolasyonu (proje ayarı)
    AudioMix audio{};                        // ses veri yolları (proje ayarı)
    ScreenScaling screen{};                  // ekran ölçekleme (taban = width × height)
    int  windowWidth = 0, windowHeight = 0;  // açılış penceresi; 0 = taban
    bool zip = true;                         // paylaşım için .zip de üret (Mac hedefi başka sistemde hep üretilir)
    bool atlas = true;                       // küçük sprite görsellerini atlasa paketle (C3.4b)
    // İlerleme ve derleme çıktısı (arka plan iş parçacığından çağrılabilir).
    std::function<void(const std::string&)> onLine;
};

struct ExportReport {
    RenderPlatform platform = RenderPlatform::MacOS;
    std::filesystem::path app;     // oynanacak dosya (.app / .exe)
    std::filesystem::path zip;     // paylaşılacak dosya (boşsa yok)
    std::filesystem::path steamDirectory; // doğrulanmış yerel SteamPipe girdileri
    int           assets = 0;
    std::uint64_t packBytes = 0;
    bool          scripts = false; // script modülü eklendi
    bool          prebuiltScripts = false; // başka sistemde derlenmiş hazır modül kullanıldı
    int           atlasSprites = 0; // atlasa paketlenen görsel
    int           atlasPages = 0;
};

struct ProjectInfo;

class GameExporter {
public:
    static bool validName(const std::string& name);
    // Projenin ayarlarından (project.json) dışa aktarma seçenekleri: oyun
    // penceresi, başlangıç sahnesi, çizim arka ucu, script hız birimi, fizik
    // interpolasyonu, ses yolları, ekran ölçekleme. Editörün dışa aktarma
    // penceresi ve komut satırı (--export) aynı kaynağı kullanır; pencere
    // kendi alanlarını sonra üstüne yazar. Çizim arka ucu hedef platformun seçimidir.
    static ExportOptions optionsFromProject(const std::string& projectRoot, const ProjectInfo& info,
                                            RenderPlatform platform = RHI::hostPlatform());

    // Script modülünün nereden geleceği. None: proje script'siz. Build: hedef
    // bu sistem, Release derlenir. Prebuilt: hedef başka sistem ve o sistemde
    // şimdiki script'lerden derlenmiş bir modül var (.crowengine/build; yolu
    // module'e yazılır). Missing: hedef başka sistem ve uygun modül yok.
    enum class ScriptPlan { None, Build, Prebuilt, Missing };
    static ScriptPlan scriptPlan(const std::filesystem::path& projectRoot, RenderPlatform platform,
                                 std::filesystem::path* module = nullptr);

    // Başarıda true; summary insan-okur özet, err hata açıklaması alır.
    static bool run(const ExportOptions& opt, std::string& summary, std::string& err,
                    ExportReport* report = nullptr);

    // Yayın oyuncusu için doğrulamalı paket ve derleme bilgisi. Hedef yeni
    // bir klasör olmalı. Çalıştırıcı şablonu veya script modülü gerekmez.
    static bool cook(const ExportOptions& opt, const std::filesystem::path& destination,
                     std::string& root, std::string& error);

    // Pakete girecek varlıklar: (paketteki yol, diskteki dosya). Tarama
    // yarıda kalırsa liste boştur ve error doldurulur. sealed: sembolik
    // bağlantı ve okunamayan klasör de hatadır (mühürlü paket).
    static std::vector<std::pair<std::string, std::filesystem::path>>
    collectAssets(const std::filesystem::path& projectRoot,
                  const std::filesystem::path& excludeDir = {}, std::string* error = nullptr,
                  bool sealed = false);

    // Çalışan yürütülebilirin platformdan bağımsız tam yolu.
    static std::string selfExePath();
    // Bu sistemin oyun çalıştırıcısı (macOS: CrowEnginePlayer.app). Yoksa boş.
    static std::filesystem::path playerTemplate();

    // Klasörü içindekilerle birlikte zip'e yazar ("<klasör>/..." adlarıyla;
    // adlar UTF-8, Unix izinleriyle). Ayrıntı: Editor/Tools/Export/ZipArchive.h.
    static bool writeZip(const std::filesystem::path& zip, const std::filesystem::path& folder,
                         std::string& error);
};

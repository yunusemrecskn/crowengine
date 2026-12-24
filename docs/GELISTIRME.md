# CrowEngine — Geliştirici kılavuzu

Motoru kaynaktan derlemek, test etmek, paketlemek ve ölçmek için. Editörü kullanmak
için [kullanım kılavuzu](KULLANIM.md); katmanlar ve tasarım kararları için
[mimari](MIMARI.md); güncel durum ve kalan işler için [DURUM](DURUM.md).

## Kaynaktan derleme

Bu bölüm motoru geliştirenler içindir; motoru kullanmak için [İndir ve kur](../README.md#indir-ve-kur) yeterlidir.

### Dağıtım paketlerini üretmek

#### Windows'ta yerel doğrulama ve paketleme

Windows 10/11 x64 üzerinde Visual Studio C++ masaüstü araçlarını, CMake bileşenini, Python 3'ü ve Inno Setup 6.3 veya üzerini kurun. Ardından proje kökünden çalıştırın.

```bat
tools\windows\Test-ve-Paketle.bat
```

Komut, Release testlerini iki CTest süreciyle çalıştırır. Başarısız bir test paketlemeyi durdurur. Test ve dağıtım derlemeleri farklı CMake dizinlerini kullanır. Tekrar çalıştırırken `build` klasörünü koruyun. İlk çalıştırma vcpkg ve bağımlılıkları indirebilir. GitHub Actions dakikası kullanılmaz.

Başarılı çalışmada `dist` altında Setup.exe, taşınabilir ZIP, Windows şablon ZIP'i ve hangi commit'ten derlendiklerini yazan `…-Windows-kaynak.txt` bulunur. Aynı sürümün macOS şablon ZIP'i önceden `dist` altındaysa pakete eklenir. Kurulumu gerçek Windows bilgisayarında açıp örnek proje çalıştırarak son kontrolü yapın. Bu komut sisteme editör kurmaz ve yayın yüklemez.

Yalnızca test için `powershell -NoProfile -ExecutionPolicy Bypass -File tools\windows\CrowEngine.ps1 -Mode test -Config Release` yeterlidir.

#### Platform paketleri

```bash
./tools/package_mac.sh          # dist/CrowEngine-<sürüm>-macOS.dmg
```

Betik bağımlılıkları (SDL2, GLM, GLEW, glslang, SPIRV-Cross; Box2D depodadır) bir kez kaynaktan statik ve evrensel derler (`tools/build_deps_mac.sh`), `mac-dist` ön ayarıyla macOS 12+ için evrensel Release derler, uygulamaya şablonları, fontları, oyun çalıştırıcısını, script SDK'sını (`tools/make_script_sdk.py`) ve örnek projenin hazır script modülünü yerleştirir, imzalar ve kendini dener: paketlenmiş editör açılır, şablondan proje dışa aktarılır (derleyiciyle ve derleyicisiz), çıkan oyun çalıştırılır. Apple Developer ID ile imza ve notarizasyon için `CROWENGINE_SIGN_ID` ve `CROWENGINE_NOTARY_PROFILE` ortam değişkenleri (betiğin başında anlatılır).

`.dmg` penceresi (arka plan, ok, simge yerleri) `tools/make_dmg_background.cpp` ve `tools/dmg_settings.py` ile [dmgbuild](https://pypi.org/project/dmgbuild/) kullanılarak üretilir; dmgbuild ilk çalıştırmada `build/dmg-venv` altına kurulur.

Windows paketi `tools\windows\CrowEngine.ps1 -Mode package` (ya da **tools\windows\Paketle-Windows.bat**, ya da GitHub Actions **Windows paketi** iş akışı) ile üretilir: `dist\CrowEngine-<sürüm>-Windows-x64-Setup.exe` kurulum programı ([Inno Setup](https://jrsoftware.org/isinfo.php) 6.3+, betik `tools/windows/CrowEngine.iss`) ve kurulumsuz kullanım için `dist\CrowEngine-<sürüm>-Windows-x64.zip`. Aynı doğrulamayı (SDK, hazır script'ler, dışa aktarma) yapar; GitHub Actions ayrıca Setup.exe'yi sessizce kurar, kurulan editörle örnek projeyi dışa aktarır ve kaldırır. Authenticode imzası için `CROWENGINE_SIGN_PFX` (ve gerekirse `CROWENGINE_SIGN_PASSWORD`) ortam değişkenleri: exe/dll'ler ve kurulum programı imzalanır.

**Sürüm yayınlamak:** `CMakeLists.txt`'teki `project(CrowEngine VERSION …)` değerini artırıp gönderin. Bir Windows bilgisayarında aynı commit'ten `tools\windows\Test-ve-Paketle.bat` çalıştırın, oradaki `dist\CrowEngine-*` dosyalarını Mac'te `dist/windows/` altına kopyalayın, sonra `./tools/release.sh` (taslak) ya da `./tools/release.sh --publish`. Betik GitHub Actions kullanmaz: Windows dosyalarının aynı commit'ten geldiğini `…-Windows-kaynak.txt` ile denetler, gerekirse dmg'yi üretir ve hepsini iki platformun şablon ZIP'leriyle birlikte, notlarıyla (`CHANGELOG.md`) bir GitHub sürümüne yükler. Editörlerin güncelleme denetimi `CROWENGINE_UPDATE_URL` adresine (varsayılan: bu deponun `releases/latest`'i) bakar; GitHub bu adresi gizli depolarda yalnız oturum açmış kişilere verdiği için bildirimin kullanıcılara ulaşması için deponun (ya da yalnız sürümlerin tutulduğu ayrı bir deponun) herkese açık olması gerekir.

### Windows 10/11

**En kolay yol:** Proje klasöründeki **CrowEngine.bat** dosyasına çift tıklayın. Betik sırasıyla:

1. Visual Studio C++ araçlarını bulur (2019, 2022 ya da 2026; Community veya yalnız Build Tools yeterli). Bulamazsa `winget` ile Build Tools'u kurmayı önerir.
2. Bağımlılıkları (SDL2, GLEW, GLM, Box2D 3.1.1) `vcpkg.json` listesinden, sürümü sabitlenmiş vcpkg ile `%LOCALAPPDATA%\CrowEngine\vcpkg` altına kurar. İlk açılış bu yüzden birkaç dakika sürer, sonrakiler hızlıdır.
3. Editörü `build\windows` altında derler ve bu pencereden bağımsız başlatır. Günlük `build\windows\CrowEngine.log` dosyasına yazılır.

Bir adım başarısız olursa pencere hatayı gösterir ve Enter'a basılmasını bekler.

**Paylaşmak için paket:** **tools\windows\Paketle-Windows.bat** Release derler; `dist\` altına kurulum programını (`CrowEngine-<sürüm>-Windows-x64-Setup.exe`, Inno Setup gerekir; yoksa betik `winget` ile kurmayı önerir) ve zip'i üretir. İkisinin içeriği aynıdır: `CrowEngine.exe`, motor (`CrowEngineCore.dll`), bütün DLL'ler (Visual C++ çalışma zamanı dahil) ve `engine\` klasörü (şablonlar, oyun çalıştırıcısı, script SDK'sı). Alan kişinin başka hiçbir şey kurması gerekmez.

Mac'ten Windows paketi için yerel bir Windows 10/11 x64 bilgisayarında aynı kaynağı açıp `tools\windows\Test-ve-Paketle.bat` çalıştırın. GitHub'a gönderilen commit'ler Windows işini otomatik başlatmaz. CI kotası varsa **Actions > Windows paketi > Run workflow** ile elle başlatılabilir.

**Visual Studio ile geliştirme:** CrowEngine.bat bir kez çalıştıktan sonra `build\windows\CrowEngine.sln` çözümünü açın; F5 editörü proje kökünde başlatır. Derleme sistemi CMake'tir.

Komut isteminden:

```powershell
powershell -ExecutionPolicy Bypass -File tools\windows\CrowEngine.ps1 -Mode run      # derle ve aç (Debug)
powershell -ExecutionPolicy Bypass -File tools\windows\CrowEngine.ps1 -Mode test     # derle ve testleri çalıştır
powershell -ExecutionPolicy Bypass -File tools\windows\CrowEngine.ps1 -Mode package  # dist\ altında Setup.exe ve zip
```

Kendi vcpkg kurulumunuzu kullanmak için `CROWENGINE_VCPKG_ROOT` ortam değişkenini ayarlayın. CMake, araç zinciri verilmediğinde vcpkg'yi bu değişkende, `%LOCALAPPDATA%\CrowEngine\vcpkg` altında ve `VCPKG_ROOT`'ta kendisi arar; bu yüzden `cmake --preset windows-vs2022` de ek seçenek istemez. Vulkan SDK kuruluysa Vulkan arka ucu da derlenir, yoksa OpenGL kullanılır.

### macOS

Temel bağımlılıklar:

```bash
brew install cmake ninja sdl2 glew glm glslang spirv-cross
```

Motoru Launchpad'den, Spotlight'tan ya da Dock'tan açmak için Uygulamalar klasörüne kurun:

```bash
./tools/install_mac.sh    # Release derler, /Applications/CrowEngine.app olarak kurar
```

Betiği yeniden çalıştırmak kurulumu kaynağın son haliyle günceller (editör açıksa kurmaz). Bu bir geliştirme kurulumudur: şablonları ve script başlıklarını kaynak klasöründen okur. Başka bir bilgisayar için `tools/package_mac.sh` ile .dmg üretin. Uygulamalar'da daha önce başka bir CrowEngine varsa (ör. eski bir .dmg'den) silinmez, Çöp Sepeti'ne taşınır. Hangi commit'in kurulu olduğu `CrowEngine.app/Contents/Resources/dev_install.txt` dosyasında yazar.

Bağımlılıklar kurulduktan sonra motoru elle derlemeden açmak için Finder'da **CrowEngine.command** dosyasına çift tıklayın. Betik proje klasörüne geçer, `mac-debug` ön ayarını yapılandırıp derler ve editörü başlatır.

Editör Terminal'den bağımsız çalışır: açılış penceresini kapatmak motoru kapatmaz. Motor günlükleri `build/<ön ayar>/CrowEngine.log` dosyasına yazılır ve betik çıkarken yolu bildirir. Canlı izlemek için:

```bash
tail -f build/mac-debug/CrowEngine.log
```

Derleme başarısız olursa ya da motor açılır açılmaz kapanırsa pencere hatayı ve günlüğün son satırlarını gösterip Enter bekler; çıktıyı okumadan pencere kapanmaz.

Terminal'den çalıştırırken davranışı ortam değişkenleriyle ayarlayabilirsiniz:

```bash
CROWENGINE_PRESET=mac-release ./CrowEngine.command   # Release derlemesi
CROWENGINE_RHI=opengl ./CrowEngine.command           # arka uç seçimi
CROWENGINE_VSYNC=0 ./CrowEngine.command              # VSync kapalı
```

Elle derlemeyi tercih ederseniz, yalnızca OpenGL ve Metal ile yapılandırmak için:

```bash
cmake --preset mac-debug -DCROWENGINE_ENABLE_VULKAN=OFF
cmake --build --preset mac-debug --parallel
ctest --preset mac-debug
open build/mac-debug/CrowEngine.app
```

Vulkan arka ucunu da derlemek isterseniz MoltenVK/Vulkan loader, headers ve shaderc paketlerini kurup `CROWENGINE_ENABLE_VULKAN=OFF` seçeneğini kaldırın:

```bash
brew install molten-vk vulkan-loader vulkan-headers shaderc
```

### Linux

Dağıtımınızın SDL2, GLEW ve GLM geliştirme paketlerini kurun (Box2D depodadır). Vulkan SDK yoksa arka ucu yapılandırma sırasında kapatın:

```bash
cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release -DCROWENGINE_ENABLE_VULKAN=OFF -DBUILD_TESTING=ON
cmake --build build/linux --parallel
ctest --test-dir build/linux --output-on-failure
```

Paket adları dağıtıma göre değişir.

## CMake seçenekleri

| Seçenek | Varsayılan | Açıklama |
|---|---:|---|
| `CROWENGINE_BUILD_EDITOR` | `ON` | Editör arayüzünü derler |
| `CROWENGINE_DIST` | `OFF` | Dağıtım derlemesi: motor verileri yalnız uygulamanın içinden okunur, kaynak ağacı yolu ikili dosyaya girmez (`mac-dist` ön ayarı açar) |
| `CROWENGINE_UPDATE_URL` | GitHub `releases/latest` | Yeni sürüm denetiminin JSON adresi; boş bırakılırsa denetim kapalı |
| `CROWENGINE_ENABLE_OPENGL` | `ON` | OpenGL arka ucunu etkinleştirir |
| `CROWENGINE_ENABLE_METAL` | Apple’da `ON` | Metal arka ucunu etkinleştirir |
| `CROWENGINE_ENABLE_VULKAN` | `ON` | Vulkan arka ucunu etkinleştirir; Vulkan SDK gerektirir |
| `CROWENGINE_WARNINGS` | `ON` | Proje uyarı seçeneklerini etkinleştirir |
| `CROWENGINE_ENABLE_SANITIZERS` | `OFF` | Desteklenen Clang/GCC yapılarında ASan/UBSan kullanır (`mac-asan` ön ayarı, `tools/sanitize.sh`) |
| `CROWENGINE_SYSTEM_BOX2D` | Windows'ta `ON` | Box2D'yi sistemden/vcpkg'den alır (sürüm 3.1 denetlenir). Kapalıyken depodaki `ThirdParty/box2d` (3.1.1) derlenir; macOS ve Linux varsayılanı budur, Homebrew'un daha yeni Box2D'si derlemeyi bozamaz |
| `CROWENGINE_LIBFUZZER` | `OFF` | Fuzz hedeflerini clang libFuzzer'ıyla derler (yoksa her derleyicide çalışan sürücüyle) |
| `BUILD_TESTING` | `ON` | CTest hedeflerini oluşturur |

Arka uç editörde **Ayarlar → Editör → Çizim**, oyun için **Ayarlar → Proje → Grafik** üzerinden (platform başına) seçilir. Editör seçimi yeniden başlatınca uygulanır. Komut satırında `--rhi metal` / `--rhi vulkan` / `--rhi opengl` / `--rhi auto` kullanılabilir. Öncelik: komut satırı → `CROWENGINE_RHI` → kayıtlı tercih → platform sırası (macOS: Metal → OpenGL → Vulkan; Windows/Linux: Vulkan → OpenGL). Özellik tablosu ve platform sırası `Engine/RHI/RenderCaps.h`'dedir; seçenekleri aynı binary ile karşılaştırmak için `tools/render_ab.py` (eşli turlar, ısı ve güç kapısı).

Ortam değişkeni örnekleri:

```bash
CROWENGINE_RHI=opengl ./CrowEngine
CROWENGINE_RHI=metal ./CrowEngine    # yalnızca macOS
CROWENGINE_RHI=vulkan ./CrowEngine
```

Windows PowerShell örneği:

```powershell
$env:CROWENGINE_RHI="vulkan"
.\CrowEngine.exe
```

İstenen arka uç derlenmemiş veya başlatılamamışsa motor uygun bir arka uca geri dönmeyi dener ve nedeni gösterir. Ölçüm ve grafik testleri geri dönüş yapmaz. Kalıcı sprite paketleri, GPU culling/indirect çizim, kaynak ömrü ve doğrulama protokolü: [Render backend'leri](RENDER.md).

## Testler

Birleşik kalite taraması: `python3 tools/qa.py --build build/mac-debug --profile smoke`.
Tam editör, dışa aktarma, sanitizer/fuzz ve uzun kararlılık koşuları için
[test yönergesine](../tests/README.md#birleşik-kalite-doğrulaması) bakın.

Etkin testlerin tam listesini görmek için `ctest --test-dir <derleme-klasörü> -N` çalıştırın. 18 Aralık 2026 tarihli paket kontrolünde macOS'ta 48, Windows'ta 47 test kayıtlıydı. `game_purity` macOS'a özgüdür.

| Test grubu | Kapsam |
|---|---|
| `engine_core`, `gameplay_layer`, `scene_correctness`, `runtime_lifecycle` | Sahne, varlıklar, fizik, oyun döngüsü, girdi ve kayıtlar |
| `editor_tools`, `editor_documents` | Kod ve çeviri düzenleme, sahne sekmeleri, kayıt çakışması, kurtarma, içe aktarma, sprite dilimleme ve dışa aktarma pencereleri |
| `game_exporter`, `cross_export`, `script_builder`, `shipping` | Paket, hedef platform şablonları, yerel C++ derleme ve yayın doğrulaması |
| `world3d`, `skeletal3d`, `physics3d`, `render_*` | Model yükleme, iskelet animasyonu, 3D fizik, çizim altyapısı ve raporlar |
| `sonfener`, `kristal3d`, `mahzen25d` | Örnek oyunları kendi script'leriyle çalıştırma |
| `fuzz_scene`, `fuzz_pak`, `fuzz_project` | Bozuk sahne, prefab, oyun paketi ve proje ayarları |
| `editor_language_catalog`, `architecture_layers`, `api_doc`, `game_purity` | Dil anahtarları, katman bağımlılıkları, API belgesi ve oyuncu ikilisinin içeriği |

Gerçek pencerede tarama için `bash tools/editor_sweep.sh --build build/mac-debug --backends "metal" --sizes "1000x700 1600x1000"` komutunu kullanın. Şablonlar geçici kopyalarda açılır. Panel taraması her düğmenin sonucunu doğrulamaz. Proje oluşturma, kayıt, dil değiştirme, oyun ve dışa aktarma akışlarını [canlı gösterim adımlarıyla](SUNUM.md) da sınayın.

```bash
cmake --preset mac-debug && cmake --build --preset mac-debug && ctest --preset mac-debug
```

- **Bellek ve tanımsız davranış:** `tools/sanitize.sh` her şeyi AddressSanitizer + UndefinedBehaviorSanitizer ile derler (`build/mac-asan`), bütün testleri ve fuzz hedeflerini çalıştırır. Taşma, serbest bırakılmış belleğe erişim, işaretli taşma, sınır dışı float→int çevirisi gibi bir hata o satırda yığın iziyle durdurur.
- **Fuzz:** `CrowEngineFuzz_scene|pak|project [--seconds N] [--seed S] <çekirdek dosya/klasör>` güvenilmeyen içerik okuyucularını bozuk girdiyle dener (bayt düzeyinde ve JSON ağacında). Hedefler libFuzzer biçimindedir; clang'in libFuzzer'ı varsa `-DCROWENGINE_LIBFUZZER=ON` ile onunla derlenir.
- **Çökme raporu:** editör, oyun ve testler çökünce yığın izini yazar (editör `~/Library/Logs/CrowEngine/crash.log`, dışa aktarılan oyun kendi günlük klasöründe `crash.log`); editör ve oyun bir pencereyle haber verir.
- Yeni test: `tests/TestHarness.h` (`CHECK(koşul, "açıklama")`, `TestHarness::finish`). Ayrıntılar: [tests/README.md](../tests/README.md).
- Grafik arka uç karşılaştırması (`tools/rhi_parity.sh`) ve render ölçümü (`tools/compare_godot.sh`) pencere gerektirdiği için CTest'in dışındadır.

## Mimari

Motor katmanlara ayrılmıştır (Core → RHI → Platform → Renderer/Audio → Assets → Scene → Physics → Systems → SceneRender → Gameplay → Runtime); bir katman yalnız altındakileri kullanır ve kural testle denetlenir. Süreç düzeyindeki sistemler (pencere, GPU, doku önbelleği, ses aygıtı) `EngineContext`'te, oyunun değiştirdiği durum (sahne yığını, GameData, girdi, dil, sesler) `GameSession`'dadır. Her bileşen tek yerde tanımlıdır; sahne dosyası, editör menüsü ve animasyon izleri bu tanımdan üretilir. Ayrıntılar ve "yeni bileşen/sistem nasıl eklenir": [`docs/MIMARI.md`](MIMARI.md). Bütün özelliklerin mekanizmalarıyla anlatımı: [`docs/rapor/BITIRME.md`](rapor/BITIRME.md) (Word sürümü `docs/rapor/BITIRME.docx`, `python3 tools/md_to_docx.py docs/rapor/BITIRME.md docs/rapor/BITIRME.docx` ile üretilir).

## Depo yapısı

```text
CrowEngine/
├── Engine/           Motor (oyun çalıştırıcısına giren her şey); include kökü, klasör = katman:
│   ├── Core/         Günlük, matematik, sinyal, JobSystem, sanal dosya sistemi, UTF-8, çeviri
│   ├── Platform/     Pencere, giriş, girdi haritası, süreç, platform yolları
│   ├── RHI/          Grafik arka uçları (OpenGL, Metal, Vulkan)
│   ├── Renderer/     Renderer2D, fontlar, shader derleyicisi, ekran efektleri, 2D ışık çekirdeği
│   ├── Audio/        miniaudio tabanlı ses
│   ├── Assets/       Varlık yönetimi
│   ├── Scene/        Sahne, bileşenler (Components/), serileştirme, prefab, GameData, Tiled içe aktarma
│   ├── Physics/      Box2D 3.1 sarmalayıcısı, CharacterBody, sorgular
│   ├── Systems/      Yol bulma, animasyon, parçacıklar, arayüz
│   ├── SceneRender/  Sahne, tilemap, arayüz ve hata ayıklama çizimi, parallax
│   ├── Gameplay/     Script tabanı (Script.h), script kaydı, hot reload modülü
│   ├── Runtime/      Application, EngineContext, GameSession, GameLauncher, SceneManager
│   └── Engine.h      Script'lerin tek include'u (<Engine.h>)
├── Editor/           Editör (oyuna girmez):
│   ├── App/          EditorApp, eylem kaydı (EditorActions), tercihler, geri alma geçmişi
│   ├── Shell/        Başlık çubuğu, çalışma alanları ve kilitli yerleşim, durum çubuğu, pencere geometrisi
│   ├── Panels/       Hiyerarşi, Inspector, Proje, Kod, Konsol, Animasyon, Profiler, Ayarlar, açılış ekranı...
│   ├── Viewport/     Sahne görünümü: seçim, gizmo, cetvel ve kılavuzlar, nokta düzenleme
│   ├── Document/     Sahne belgeleri ve sekmeleri, varlık işlemleri
│   ├── Tools/        Script derleyici, hot reload, dışa aktarma, kod tamamlama, güncelleme denetimi
│   ├── UI/           Widget'lar, Fener teması ve diğer temalar, gizmo, simgeler
│   ├── Content/      Hazır nesne/sahne şablonları, script şablonları, dosya türleri
│   └── ImGuiBackend/ Dear ImGui'nin OpenGL/Metal/Vulkan arka uçları
├── Apps/             Giriş noktaları: Editor/main.cpp (CrowEngine), Player/main.cpp (oyun çalıştırıcısı)
├── Assets/fonts/     Editör fontları ve simge fontu (motor verisi)
├── templates/        Proje şablonları: sonfener/ (örnek oyun), empty/
├── tests/            Başlıksız testler, RHI paritesi, render ölçüm aracı, fuzz hedefleri
├── tools/            Paketleme (package_mac.sh, build_deps_mac.sh, make_script_sdk.py, make_icon.cpp,
│                     make_icons.sh), kalite (qa.py, sanitize.sh, editor_sweep.sh), ölçüm araçları,
│                     windows/ (başlatıcı ve paketleyici), sonfener/ (örnek oyun üreticileri),
│                     godot_bench/ (ölçüm senaryolarının Godot 4 karşılığı)
├── cmake/            Info.plist, uygulama simgeleri, Windows manifesti, üçüncü taraf lisansları
├── docs/             DURUM.md (durum ve kalan işler), KULLANIM.md, GELISTIRME.md, MIMARI.md, API.md,
│                     RENDER.md, rapor/ (bitirme raporu ve Bitirme I belgesi), plan/ (gelecek tasarımları),
│                     kanit/ (doğrulama kayıtları)
├── ThirdParty/       Box2D 3.1.1, Dear ImGui, EnTT, nlohmann/json, stb, miniaudio
├── CMakeLists.txt, CMakePresets.json, vcpkg.json
├── CrowEngine.command  macOS başlatıcısı (Finder'dan çift tıklama)
└── CrowEngine.bat      Windows başlatıcısı (Explorer'dan çift tıklama)
```

Derleme çıktıları (`build/`), paketler (`dist/`), dışa aktarılan oyunlar (`export/`) ve yerel ölçüm
sonuçları (`bench/results/`) depoya girmez.

## Ölçüm araçları ve karşılaştırma

### Render ölçüm aracı

`CrowEngineRenderBench`, oyunun ve editörün kullandığı sahne çizim yolunu (`SceneRenderer`) deterministik sahnelerle ölçer: 10.000 sprite (dönüşsüz, ölçekli, dönen, 24 dokulu), 200×200 tilemap, 10.000 parçacık, dünya içi metin ve collider çizgileri. Release yapıda, depo kökünden çalıştırın:

```bash
cmake --preset mac-release && cmake --build --preset mac-release --parallel
./build/mac-release/CrowEngineRenderBench metal
./build/mac-release/CrowEngineRenderBench opengl --only rotated --frames 1200
./build/mac-release/CrowEngineRenderBench vulkan --shots cikti/vk     # son kareleri PNG yazar
./build/mac-release/CrowEngineRenderBench compare once.png sonra.png 2  # piksel farkı (tolerans 2)
```

Senaryo başına CPU/GPU süreleri, p50/p95/p99, `beginFrame`/`endFrame` beklemeleri, draw call, upload, tahsis ve descriptor sayaçları raporlanır. Varsayılan offscreen yol Metal drawable/Vulkan swapchain edinmez ve sunum yapmaz. Toplam süre GPU kuyruğunun tamamlanmasını içerir; ekran okuma ve dosya yazımı ölçüm dışındadır. Kontrollü önce/sonra karşılaştırması, ham kare kayıtları ve görüntü delilleri için [render protokolünü](RENDER.md) kullanın.

`--window` sahneyi offscreen hedef yerine 1280×720 piksellik pencereye doğrudan çizer (gerçek oyun döngüsü), `--count N` sprite/gövde sayısını değiştirir. Ek senaryolar: `empty`, `glow` (ekran efektleri), `hierarchy` (100 dönen ebeveyn × 100 çocuk), `overdraw` (300 adet 512×512 yarı saydam katman), `physics_boxes`/`physics_circles` (kaba dökülen gövdeler; her kare bir 1/60 sn fizik adımı).

### Godot ile karşılaştırma

`tools/godot_bench`, ölçüm senaryolarının Godot 4 karşılığıdır: aynı sayılar, boyutlar, konumlar, dokular, kamera ve çizim sırası. Son ölçüm (2026-10-20, Apple M4, prizde, Godot 4.7.2, Metal; ayrıntılar ve bütün koşular [`docs/OLCUM_GODOT.md`](OLCUM_GODOT.md)):

- **10 bin sprite:** iki motor da macOS'un pencere sunum tabanında (~2,1 ms); çizim senaryolarının çoğunda fark ölçülemiyor. 24 dokulu sahnede CrowEngine 1,55× hızlı.
- **100 bin sprite:** CrowEngine 5,7–6,1× hızlı, 24 dokulu sahnede 8,4× (Godot'da her sprite bir `Sprite2D` düğümü; `MultiMeshInstance2D` yolu kapsam dışı).
- **Fizik, 1000 gövde:** kutularda CrowEngine 1,32×, dairelerde Godot 1,12× hızlı. 3000 gövdede Godot'nun çözücüsü yığını sızdırdığı için o test eşit şartlı değildir.

Kanıtlı ölçüm betiği koşulları denetler (pilde ya da düşük güç modunda ölçmez), ortamı kaydeder, iki motoru sırası her turda değişerek çalıştırır, her koşunun ham sonucunu saklar ve son kareleri piksel piksel karşılaştırır:

```bash
cmake --build --preset mac-release --parallel
caffeinate -d -i -m ./tools/bench_suite.sh --out bench/results/<tarih>-godot --reps 5
caffeinate -d -i -m ./tools/bench_suite.sh --out bench/results/<tarih>-godot-100k \
    --scenarios "static glow lights scaled rotated multitex" --physics "" --frames 600 --count 100000
python3 tools/bench_report.py bench/results/<tarih>-godot     # report.md: bütün koşuların dağılımı
./tools/compare_godot.sh                                       # hızlı göz atma (yalnız en iyi koşular)
```

Godot `~/Desktop/Godot.app` (ya da `GODOT=/yol/Godot`). Fizik senaryolarında iki motorda da uyku kapalıdır; Godot `--fixed-fps 60` ile her kare tam bir fizik adımı atar. Ölçüm sırasında bilgisayar kullanılmamalı ve video oynatılmamalıdır (pencere sunucusunu meşgul eder; arka plana düşen pencere 60 Hz'e kısılır).

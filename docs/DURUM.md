# Durum ve kalan işler

## Sunum adayı · 18 Aralık 2026

CrowEngine 5.2.0 için aday dalı `codex/bitirme2-rc-20261218`. Aynı sürüm numarasını taşıyan paketleri ayırt etmek için aşağıdaki kaynak kayıtlarını kullanın.

| Kaynak | Kapsam | Doğrulama |
|---|---|---|
| `da39839` | Aynı kaynakla üretilmiş Windows x64 kurulumu, taşınabilir arşiv ve evrensel macOS uygulaması | Windows MSVC Debug ve Release için ayrı ayrı 47/47 CTest. Mac Release için 48/48 CTest. |
| `7426bdb` | Son editör ve çalışma zamanı düzeltmeleri | Mac üzerinde 240/240 editör belge kontrolü. Yeni Windows ikilisinin yerel MSVC ile üretilmesi gerekiyor. |
| `a3979f5` | Kod incelemesinde bulunan 14 hatanın düzeltmesi: 3D fizik, çizim, editör, dışa aktarma ([ayrıntı](../CHANGELOG.md)) | Mac üzerinde 48/48 CTest, 3D denetimleri Metal'de 619/619, OpenGL ve Vulkan'da 609/609. Paketi üretilmedi, Windows'ta derlenmedi. |
| `7335024` | İkinci incelemede bulunan 22 hatanın düzeltmesi: 3D fizik, model başvuruları, editör, dışa aktarma ([ayrıntı](../CHANGELOG.md)) | Mac üzerinde 48/48 CTest, 2D ve 3D render denetimleri, ASan/UBSan ile testler ve editör taraması. |
| `1a18cb6` | **Güncel macOS paketi.** Arka plan işinde `GameData` çökmesi ve Metal'de bellek sızıntısı düzeltmeleri | Mac üzerinde 48/48 CTest, ThreadSanitizer, Metal 3D denetimleri 619/619. Paket kaynak klasörü ve Homebrew olmadan arm64 ve x86_64 (Rosetta) olarak sınandı: ilk açılış, dört şablonun editör taraması, derleyicili ve derleyicisiz dışa aktarma, çıkan oyunlar. Üç oyun ve editör üçer dakika sabit bellekle çalıştı. |

**Windows paketleri hâlâ `da39839` kaynağından.** Sonraki düzeltmeleri içermezler; Mac paketindeki Windows oyun şablonu da aynı eski sürümdür. Güncellemek için bir Windows bilgisayarında aynı commit'ten `tools\windows\Test-ve-Paketle.bat` çalıştırılıp çıkan dosyalar Mac'te `dist/windows/` altına konur, sonra Mac paketi yeniden üretilir.

[Tamamlanan Windows çalışmasında](https://github.com/MemoryHearth/CrowEngine/actions/runs/50190840866) kurulum, örnek dışa aktarma, yerel SteamPipe önizlemesi ve kaldırma sınandı. 3D denetimleri Debug ve Release'te OpenGL ve Vulkan için ayrı ayrı 603/603 geçti. Bunlar yazılım sürücüsüyle çalıştı. Fiziksel Windows ekran kartında FPS ölçümü yapılmadı.

Mac'te Son Fener, Fener Mahzeni ve Kristal Vadisi örnekleri kurulumla gelen hazır modülle ve yerel derleyiciyle ayrı ayrı açıldı. Kristal Vadisi için yerel SteamPipe önizlemesi üretildi. Bir kopyada tek bayt değiştirildiğinde hem oyun hem yayın doğrulayıcısı bozulmayı yakaladı. Steam'e yükleme yapılmadı.

`7426bdb` ile sahne kaydında dış değişiklik denetimi, sekme başına 2D/3D kamera, model ve doku grubunun içe aktarılması, sprite dilimleyicisinin küçük ekran düzeni ve gerçek kare süresi ölçümü geldi. Kullanıcı adımları [sunum rehberinde](SUNUM.md). Actions kotası kullanmadan yerel Windows paketi üretmek için [geliştirici kılavuzunu](GELISTIRME.md#windows%27ta-yerel-doğrulama-ve-paketleme) izleyin.

**Kamuya açık dağıtımdan önce** fiziksel Windows ekran kartında ve Intel Mac'te deneme, Windows Authenticode imzası ve Apple Developer ID ile imza ve noter onayı bekliyor. Universal pakette iki mimarinin bulunması Intel donanımında açılış testinin yerini tutmaz.

## Önceki geliştirme kayıtları · 13 Aralık 2026

Aşağıdaki ölçümler ve eski adla üretilmiş dosyalar `bitirme2/teslim` dalının o tarihteki durumunu anlatır.

Eski planlar ve durum belgeleri (`docs/arsiv/`) ile Ekim–Kasım 2026 ölçüm ve doğrulama kayıtları
(`docs/kanit/`) güncelliğini yitirdiği için 18 Aralık 2026'da depodan kaldırıldı. Önceki durum
belgelerinin açık maddeleri buraya taşınmıştı; belgelerin kendisi git geçmişinde `1cfd44e`
commit'indedir.

## Yapılanlar (5.2.0)

- **Derleme kırılması:** Homebrew Box2D 3.2'ye geçmişti ve API'si değiştiği için temiz
  checkout derlenmiyordu. Box2D 3.1.1 artık `ThirdParty/box2d` altında; başlık koruması
  yanlış sürümün karışmasını derleme anında yakalar.
- **Arayüz (ilk aşama):** Kemik tema ailesi (Kemik, Kül, Fildişi) ve karga simgesi, Türkçe/İngilizce editör dili, Kemik kod şeması, Sahne · Animasyon · Kod
  çalışma alanları, kilitli yerleşim, gizlenebilen bölgeler ve odak kipi, hatırlanan
  pencere, iki adımlı açılış ekranı, açılan sahnenin oyun ekranına sığdırılması.
- **Arayüz (ikinci aşama, panel dili):** bütün panellerde ortak başlık (sekmeler + kayan
  çizgi, sağda arama · + · ⋯), panel içi araç çubukları kaldırıldı; Hiyerarşi, Inspector,
  Proje, Konsol, Sahne (araç rayı, cetvel), Tile Paleti, Animasyon, Kod, Profiler, Geçmiş,
  Durum Makinesi ve Canlı Oyun bu dile geçti; ortak boş durum ve geçiş animasyonları.
  Ayrıntı: CHANGELOG v5.2, KULLANIM "Arayüz düzeni", rapor §13.1.
- **Arayüz (üçüncü aşama, görsel dil):** IBM Plex Sans; degrade, gölge, parıltı ve hap
  biçimleri kaldırıldı; doğal pigment paletleri, 3–4 px köşeler, her yerde aynı 2 px
  "huzme" etkinlik işareti, nötr seçim, Inspector'da tipografik bölüm başlıkları, köşeli
  anahtar. Ayrıntı: CHANGELOG v5.2, KULLANIM "Görsel dil", rapor §13.1.
- **Grafik API'si ve render özellikleri:** oyunun API'si platform başına seçilir (**Ayarlar ›
  Proje › Grafik**: macOS/Windows sekmeleri, API satırları, API'leri karşılaştıran özellik
  tablosu); **Editör › Çizim** bu bilgisayarın cihazını gösterir; durum çubuğunda çalışan API.
  Otomatik sıra macOS'ta Metal, Windows'ta Vulkan önce. Ölçümle seçilen varsayılanlar: GPU
  sırası (Metal/Vulkan, hareketli sprite +%21), gölge açısı polinomu (ışıklı sahne Metal
  +%22–24, Vulkan +%18–21), Metal hızlı sprite yolu ve çözünürlüğe göre bloom. Eski ölçümlerin
  denetimi ve sayılar: [kanıt](kanit/2026-12-10-render-graphics/RESULTS.md).
- **UTF-8 adlar:** Son Fener nesneleri Türkçe harfli adlarla (üretici ad tablosu), Türkçe
  kurallı ve aksansız arama, Windows'ta UTF-8 dosya adından nesne/prefab adı düzeltmesi.
- **Hatalar:** kapalı Tile Paleti'yle gizli karo boyama; çoklu seçimde vektör dışı okuma;
  konsolda ImGui imleç doğrulaması; takılı kalan sekme çizgisi (anahtar çakışması).
- **Depo ve belgeler** yeniden düzenlendi (README, KULLANIM, GELISTIRME, rapor, arşiv).

## Önceki doğrulama (macOS, Apple Silicon)

| Kontrol | Sonuç |
|---|---|
| Debug CTest / ASan+UBSan CTest | 39/39 · 39/39 |
| Editör taraması (ASan, Metal+OpenGL, 2 şablon × 2 boy) | 8/8 temiz (Son Fener 751 adım) |
| Statik analiz (clang-tidy, analyzer + bugprone) | 1 gerçek bulgu düzeltildi, gerisi zararsız |
| Script derleme ve canlı hot reload (ABI 17) | 8/8 → değişen 1 dosya, 21 script yeniden kayıt |
| Eski 4.0.0 modülü | Çökmeden reddedildi, çalıştırıcı hata koduyla çıktı |

## 9 Aralık paketlerinin geçmişi

5.1.0 paketleri **aynı değildi**: macOS DMG `4f779a0`, Windows `9977fa6` commit'inden üretilmişti
(yol bulma durdurma düzeltmesi yalnız Windows'ta; GLM 1.0.1 / 1.0.3). Sürüm, ABI, Box2D 3.1.1,
SDL 2.32.10 ve şablonlar aynıydı; arka uçlar platforma göre farklıdır (macOS: Metal+OpenGL,
Windows: OpenGL+Vulkan). 5.2.0'da iki paket **aynı commit'ten** (`d1aba21`) üretildi:
Windows Actions çalıştırması 48321836439 (9 Aralık 2026) Debug ve Release testlerini geçti,
`MyEngine2D-5.2.0-Windows-x64-Setup.exe` ve `.zip` üretildi (motorun o zamanki adıyla). macOS DMG'si (evrensel, ad-hoc imzalı)
aynı kaynaklardan `tools/package_mac.sh` ile; kendi doğrulaması geçti (editör açıldı, Son Fener dışa
aktarıldı, oyun çalıştı). Betik artık dmgbuild için Python 3.10+ seçiyor: macOS'un 3.9'uyla
dmgbuild kurulamıyor, pencere düzensiz düz görüntü çıkıyordu.

## Kalan işler

- [x] Panel tasarımı (ikinci aşama) — `bitirme2/teslim` üzerinde tamamlandı. Gereksiz dallar
  silindi (`wip/panel-basliklari`, `wip/subviewport`, `codex/quality-audit-20261029`); uçları
  yerel `refs/arsiv/*` altında duruyor. PR #1 (`codex/release-5.1-packages-20261105` → `main`)
  kapatıldı ve dalı silindi; commit'lerinin tamamı bu dalda.
- [x] macOS 5.2.0 DMG'si ve Windows 5.2.0 paketi aynı commit'ten (`d1aba21`), eski adla.
- [x] Yeni ad ve işaret: **CrowEngine**, dalda tünemiş karga (`Editor/UI/CrowMark.h`); depo, hedefler,
  ortam değişkenleri ve belgeler yeni adda; eski ayar/proje klasörleri kendiliğinden taşınır.
- [x] 3D eksikleri: nokta ve spot ışık gölgeleri (paylaşılan gölge atlası), gök panoraması,
  gökten ortam ışığı ve yansıma, ekran kartında giydirme, 3D parçacıklar, 3D eklemler (Jolt
  kısıtları). Ayrıntı: CHANGELOG "3D dünya" bölümü, KULLANIM "3D ve 2.5D oyunlar". macOS'ta
  Debug CTest 46/46, `CrowEngineRender3DTests` Metal/OpenGL/Vulkan 210/210.
- [x] 3D görüntü kalitesi: ortam gölgesi (GTAO, yarım çözünürlük), FXAA kenar yumuşatma,
  kademeli güneş gölgesi (CSM, 1–4 kademe) ve yumuşak gölge kenarı (PCF 3/5/7). Sahne ayarı
  "3D ortam"; sahne dosyası, editör kartı ve İngilizce katalog güncel. macOS'ta Debug CTest
  46/46, `CrowEngineRender3DTests` Metal/OpenGL/Vulkan 258/258 (doğrulama katmanları açık).
  Ayrıntı: CHANGELOG "3D görüntü kalitesi".
- [x] Fiziksel gökyüzü: atmosfer saçılması (Rayleigh, Mie, ozon, Hillaire çoklu saçılması),
  güneşin yüksekliğine göre gök, atmosferden geçen güneş ışığı, sahne birimiyle gökten ışık ve
  yansıma, göğün rengini alan sis. macOS'ta Debug CTest 46/46, `CrowEngineRender3DTests`
  Metal/OpenGL/Vulkan 288/288 (doğrulama katmanları açık). Ayrıntı: CHANGELOG "Fiziksel gökyüzü".
- [x] 3D kopyalı çizim (instancing): aynı mesh'in nesneleri gölge, ön geçiş ve ana geçişte
  64'lük tek çağrılarla; OpenGL'de nesne bloğu yüklemesi eşitlemesiz (macOS'ta 8000 nesnede
  1553 ms → 4,2 ms); 3D ölçüm aracı `CrowEngineRender3DBench`. 8000 nesnede çağrılar
  19.247 → 309. `CrowEngineRender3DTests` Metal/OpenGL/Vulkan 305/305 (doğrulama katmanları
  açık, kopyalı ↔ tekli görüntü farkı 0). Ayrıntı: CHANGELOG "3D kopyalı çizim".
- [x] 3D HDR hattı: bloom (Jimenez 13 dokunuşlu küçültme + çadır büyütme, 6 düzey, eşiksiz)
  ve otomatik pozlama (GPU'da log-ortalama parlaklık, EV uzayında göz uyumu, görüş başına
  durum); nötr ayarda görüntü LDR ile aynı (en büyük fark 1/255). Sahne dosyası, editör
  kartı ve İngilizce katalog güncel. macOS'ta Debug CTest 46/46, `CrowEngineRender3DTests`
  Metal/OpenGL/Vulkan 372/372 (doğrulama katmanları açık). Ayrıntı: CHANGELOG "3D HDR hattı".
- [x] 3D kümelenmiş aydınlatma: nokta/spot ışık sınırı 16 → 128 (Drobot z-kovası + 24 × 16
  karo maskesi; görüntü kaba kuvvetle birebir aynı). 16 ışıkta kare %11–16 kısa, 128 ışık
  eski yolun 16 ışığından ucuz. OpenGL'de geçişin ortasında halka sarınca kaybolan kare bloğu
  düzeltildi. macOS'ta Debug CTest 47/47, `CrowEngineRender3DTests` Metal/OpenGL/Vulkan
  402/402 (doğrulama katmanları açık). Ayrıntı: CHANGELOG "3D kümelenmiş aydınlatma".
- [x] 3D hacimsel güneş ışığı (huzmeler): sis güneşi saçar, gölgeler havada karanlık kalır.
  Yarım çözünürlükte gölge kademeleri içinden 16 adımlı yürüyüş, komşu sonuçları ışın
  uzunluğuna taşıyan bulanıklık ve büyütme, saydam arka planda örtüyle ekleme. 1080p'de payı
  ~1,0 ms (Metal) – 1,3 ms (OpenGL). Sahne dosyası, editör kartı ve İngilizce katalog güncel.
  macOS'ta Debug CTest 47/47, `CrowEngineRender3DTests` Metal/OpenGL/Vulkan 452/452
  (doğrulama katmanları açık, sonuçlar analitik integralle karşılaştırılır). Ayrıntı:
  CHANGELOG "3D hacimsel güneş ışığı".
- [x] 3D zamansal kenar yumuşatma (TAA): Halton titremesi, ön geçişte hız hedefi, Catmull-Rom
  geçmiş, YCoCg + örtü varyans kırpması, parlaklıkla ağırlıklı karışım (saydam arka planda
  koyu saçaksız), görüş başına geçmiş (sahne kimliğine bağlı). Durağan kenar 4 × 4 süper
  örneklemeye 84,6 → 24,7 yaklaşır, hareket eden nesne iz bırakmaz. 1080p'de FXAA'ya göre
  ~0,85 ms (Metal) – 1,2 ms (OpenGL), HDR'ye geçiş dahil. Sahne dosyası, editör ve İngilizce
  katalog güncel. macOS'ta Debug CTest 47/47, `CrowEngineRender3DTests` Metal/OpenGL/Vulkan
  482/482 (doğrulama katmanları açık). Ayrıntı: CHANGELOG "3D zamansal kenar yumuşatma".
- [x] 3D ekran uzayı yansımaları (SSR): ana geçişte ön geçişin derinliğinde ışın yürütme
  (karesel büyüyen adımlar, kalınlık paylı çarpma, ikiye bölme), önceki karenin mip zincirli
  HDR rengi (kamera hareketiyle taşınır), pürüzlülükte koni mip'i. Ortografik kamerada bakış
  yönü düzeltildi. En kötü durumda (her piksel ışın yürütür) 1080p'de ~6 ms; kapalıyken
  %0,3–2. Sahne dosyası, editör ve İngilizce katalog güncel. `CrowEngineRender3DTests`
  Metal/OpenGL/Vulkan 509/509 (doğrulama katmanları açık). Ayrıntı: CHANGELOG "3D ekran
  uzayı yansımaları".
- [x] `da39839` kaydı Windows'ta MSVC ile derlendi. Vulkan ve OpenGL için yazılım sürücüsü kullanıldı.
- [x] CrowEngine adıyla `da39839` paketleri Windows ve macOS için üretildi.
- [ ] Rapor §13 güncellendi; ekran görüntüleri (`docs/img`) yeni arayüz ve karga işaretiyle yenilendi; demo videosu ve prova.
- [ ] Fiziksel Windows ve Intel/macOS 12 cihazda açılış denemesi. Windows'ta Otomatik artık
  önce Vulkan'ı dener ve GPU sırası Vulkan'da da varsayılan: NVIDIA/AMD/Intel kartta açılış,
  Proje › Grafik sayfası ve kısa ölçüm (`render_suite.py`; gerekirse `CROWENGINE_GPU_ORDER=0`).
- [ ] Bitirme sonrası: Renderer V2 / 4K ([plan](plan/FRONTIER_RENDERER_V2_PLAN.md)), imza/notarizasyon.

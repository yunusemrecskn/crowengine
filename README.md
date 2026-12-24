# CrowEngine

<img src="docs/img/crowengine_simge.png" alt="CrowEngine simgesi: dalda tünemiş karga" width="96" align="right">

C++17 ile yazılmış, masaüstü odaklı bir 2D ve 3D (2.5D dahil) oyun motoru ve görsel
editörü. Bitirme projesi olarak geliştirildi: veri odaklı bir ECS çekirdeği, ortak bir
RHI üzerinden OpenGL, Metal ve Vulkan çizimi (2D sprite'lar ve PBR 3D mesh'ler), Box2D
(2D) ve Jolt (3D) fiziği, C++ script'leri ve anında yeniden yükleme, tek dosyalık oyun
dışa aktarma. Motorun işareti dalda tünemiş siyah bir karga silüetidir; editörün görsel
dili **Fener**'dir; örnek oyun *Son Fener* motorun 2D özelliklerini, *Kristal Vadisi*
3D dünyayı, 3D fiziği ve iskelet animasyonunu, *Fener Mahzeni* 2.5D'yi (3D dünyada piksel
sprite'lar) oynanışın içinde kullanır.

> Motorun eski adı **MyEngine 2D**'ydi. Eski ayarlar, son projeler ve projelerdeki
> `.myengine/` klasörü ilk açılışta kendiliğinden yeni ada taşınır; eski adla yazılmış
> script'ler (`MYENGINE_FIELD`, `MYENGINE_REGISTER_SCRIPT`) değiştirilmeden derlenir.

**Sürüm 5.2.0** · macOS 12+ (Apple Silicon / Intel) · Windows 10/11 x64 · [Paketlerin doğrulama durumu](docs/DURUM.md)

**Bitirme Projesi II (Aralık 2026)** · Fatih Sultan Mehmet Vakıf Üniversitesi, Bilgisayar Mühendisliği<br>
Yunus Emre Coşkun · Mehmet Fatih Okur · Danışman: Dr. Öğr. Üyesi Kadir Aram

**İçindekiler:** [Tanıtım videosu](#tanıtım-videosu) · [Örnek oyunlar](#örnek-oyunlar) · [Öne çıkanlar](#öne-çıkanlar) · [Bitirme I'den II'ye](#bitirme-iden-iiye) · [Test ve ölçüm sonuçları](#test-ve-ölçüm-sonuçları) · [Rapor, sunum ve poster](#rapor-sunum-ve-poster) · [İndir ve kur](#i%CC%87ndir-ve-kur) · [Kaynaktan derleme](#kaynaktan-derleme) · [Belgeler](#belgeler)

## Tanıtım videosu

https://github.com/user-attachments/assets/12c02cf2-9456-405f-94be-2ffca026592b

Yüksek kaliteli sürüm (1080p60, 35 MB): **[videoyu indir](https://github.com/yunusemrecskn/crowengine/raw/gelistirme/docs/video/CrowEngine_Tanitim_60sn.mp4)**

Videodaki oyun, editör ve fizik görüntüleri motorun kendisiyle çizildi.

## Örnek oyunlar

Üçü de motorun kendi editörü ve script API'siyle yapıldı; kaynakları `templates/` altındadır.

| Son Fener (2D) | Fener Mahzeni (2.5D) | Kristal Vadisi (3D) |
|---|---|---|
| ![Son Fener](docs/img/oyun_son_fener.jpg) | ![Fener Mahzeni](docs/img/oyun_fener_mahzeni.jpg) | ![Kristal Vadisi](docs/img/oyun_kristal_vadisi.jpg) |
| Üç bölümlük aksiyon-platform: ışık ve gölge, fizik bulmacaları, düşmanlar | 3D dünyada piksel karakterlerle, ışığa dayalı keşif | Üçüncü şahıs kamera, iskelet animasyonu, 3D fizik |
| [`templates/sonfener`](templates/sonfener) | [`templates/mahzen25d`](templates/mahzen25d) | [`templates/kristal3d`](templates/kristal3d) |

## Editör

![Sahne çalışma alanı: hiyerarşi, sahne görünümü ve Inspector](docs/img/editor_sahne.jpg)

| 3D sahne düzenleme | Fizik: 6.336 kutu | Gerçek zamanlı ışık ve yansıma |
|---|---|---|
| ![3D sahne](docs/img/editor_3d.jpg) | ![Fizik yıkımı](docs/img/fizik_yikimi.jpg) | ![Vitrin sahnesi](docs/img/vitrin_sahnesi.jpg) |

## Öne çıkanlar

- **Editör:** çalışma alanları (Sahne · Animasyon · Kod), panellerin kaybolmadığı kilitli
  yerleşim, gizlenebilen bölgeler ve odak kipi, sahne sekmeleri, çoklu seçim, geri alma
  geçmişi, komut paleti, kod tamamlamalı ve hata işaretli kod editörü, hatırlanan pencere.
- **Sahne:** Entity/Component yapısı (EnTT), ebeveyn-çocuk dönüşümleri, bağlı prefab'lar,
  JSON sahne dosyaları; her bileşen tek tanımdan dosyaya, Inspector'a ve animasyona açılır.
- **Çizim:** Metal, Vulkan ve OpenGL; oyunun API'si platform başına seçilir, editör API'lerin
  çizim yollarını yan yana gösterir. Sprite toplu çizimi, Y-sıralama, 2D ışıklar ve yumuşak gölgeler, normal map,
  ekran efektleri (HDR, parlama, renk ayarı), özel `.shader` dosyaları (üç arka uçta aynı
  derlenmiş kod), GPU parçacıkları, mesafe alanlı yazı, kalıcı tilemap parçaları.
- **3D ve 2.5D:** PBR mesh'ler (ilkel şekiller, glTF, OBJ), güneş/nokta/spot ışık ve gölge,
  gök, sis, ton eşleme; glTF iskelet animasyonu (yumuşak geçiş, kemiğe bağlama, Animasyon
  Ağacı ile karışım); Jolt fiziği ve 3D karakter gövdesi; kameraya dönen 3D sprite'lar ve
  ortografik kamerayla 2.5D; 3D sahne görünümü ve tutamaçlar.
- **Oyun sistemleri:** Box2D 3.1 fiziği (sabit adım), karakter gövdesi, eklemler, A* yol bulma,
  yollar ve yol takipçileri, anahtar kareli animasyon ve durum makinesi, konumsal ses,
  çapalı arayüz (düğme, kaydırıcı, metin kutusu, sekmeler), çok dilli oyunlar.
- **Script:** projeye özel C++ script'leri; kaydedince yalnız değişen dosya derlenir ve
  modül oyun durmadan yeniden yüklenir. Motorun kaynak kodu ya da CMake gerekmez.
- **Dağıtım:** indir-aç kurulum, şablondan proje, motordan ayrı proje klasörleri; oyun tek
  `.app`/klasör + `.zip` olarak dışa aktarılır, oynayan kişi hiçbir şey kurmaz.
- [Otomatik testler](docs/GELISTIRME.md#testler) sahne ve belge işlemlerini, animasyonları, dışa aktarımı ve hatalı dosya girdilerini kapsar. Grafik ve editör pencereleri ayrıca sınanır.

## Bitirme I'den II'ye

| | Bitirme Projesi I | Bitirme Projesi II |
|---|---|---|
| Editör | Yok | Var |
| Grafik arayüzü | OpenGL | OpenGL, Vulkan, Metal |
| Oyun türü | 2D | 2D, 2.5D ve 3D |
| Fizik | 2D (Box2D) | 2D (Box2D) ve 3D (Jolt) |
| Işık ve gölge | Yok | Var |
| Script değişince | Programı yeniden derlemek | Editör açıkken yenileme |
| Otomatik test | Yok | 47 hedef, 2.734 kontrol |
| Oyunu paylaşma | Proje klasörüyle | Oyun klasörü ve zip |
| Örnek oyun | Mini Platformer | Üç oyun |

## Test ve ölçüm sonuçları

Sayılar [final raporundan](docs/teslim/CrowEngine_Final_Raporu.pdf) alınmıştır. Hız ölçümleri tek bir
bilgisayarda yapıldı (Core i5-12500H, RTX 3050 Ti Laptop, Windows 11); başka donanımda değişebilir.

- **Testler:** Windows'ta 47/47 hedef (2.734 kontrol), macOS'ta 48/48 hedef (2.830 kontrol). 3D
  görüntü testinin 609 kontrolü OpenGL ve Vulkan'da ayrı ayrı geçti.
- **Çok çekirdek:** 10.000 kutuda bir fizik adımı 16,7 ms'den 6,7 ms'ye indi.
- **Örnek oyunlar** (Vulkan, beş koşunun ortancası):

| Oyun | Kare süresi | FPS |
|---|---|---|
| Son Fener, 1. / 2. / 3. bölüm | 0,39 / 0,47 / 0,44 ms | 2.587 / 2.106 / 2.294 |
| Fener Mahzeni | 0,83 ms | 1.210 |
| Kristal Vadisi | 0,65 ms | 1.535 |

- **Godot 4.8 ile aynı sahnelerde:** 28 ortak testin 20'sinde CrowEngine, 3'ünde Godot hızlı, 5'i başa baş.

| Test | CrowEngine | Godot 4.8 |
|---|---|---|
| 10.000 sabit sprite | **0,38 ms** | 1,09 ms |
| 10.000 hareketli sprite | **0,69 ms** | 4,26 ms |
| 2D fizik, 1.000 kutu | **0,44 ms** | 3,60 ms |
| 3D sahne, 8.000 nesne | 3,64 ms | 3,62 ms |
| 3D fizik, 3.000 kutu | 5,46 ms | **4,04 ms** |

Bu, CrowEngine'in genel olarak daha iyi bir motor olduğu anlamına gelmez: Godot 3D fizikte, sahne
yüklemede ve MultiMesh ile toplu çizimde öndedir; araç, platform ve belge bakımından da çok daha kapsamlıdır.

## Rapor, sunum ve poster

<a href="docs/teslim/CrowEngine_Poster.pdf"><img src="docs/img/poster.jpg" alt="CrowEngine bitirme projesi posteri" width="300" align="right"></a>

| Dosya | İçerik |
|---|---|
| [Final raporu](docs/teslim/CrowEngine_Final_Raporu.pdf) | Problem, yöntem, mimari, bulgular ve sonuç |
| [Sunum](docs/teslim/CrowEngine_Sunum.pdf) | Bitirme II sunumu, 22 slayt |
| [Poster](docs/teslim/CrowEngine_Poster.pdf) | 70×100 cm proje posteri |
| [Godot karşılaştırması](docs/teslim/CrowEngine_ve_Godot_Karsilastirma.pdf) | 20 Aralık ölçümünün ayrıntılı dökümü, 17 sayfa |
| [Teknik belge](docs/rapor/BITIRME.md) | Motorun 2D tarafındaki mekanizmalar; önceki bir ölçümün sayılarını içerir |
| [Bitirme I belgesi](docs/rapor/Bitirme1_Cozum_Tasarimi_ve_Teknik_Analiz.pdf) | Çözüm tasarımı ve teknik analiz |

Godot sayıları belgeler arasında biraz farklıdır: rapor, sunum ve karşılaştırma belgesi ayrı ölçüm
turlarına dayanır (sunumdaki tur GTX 1650 ve Godot 4.7.2 iledir).

<br clear="right">

## İndir ve kur

**Windows 10/11 (64 bit) için hazır dosyalar** ([sürüm notları](https://github.com/yunusemrecskn/crowengine/releases/tag/v5.2.0)):

| İndir | Boyut | Nasıl açılır |
|---|---|---|
| **[CrowEngine 5.2.0 kurulumu](https://github.com/yunusemrecskn/crowengine/raw/indirmeler/CrowEngine-5.2.0-Windows-x64-Setup.exe)** | 42 MB | Editör; çalıştırıp kurun |
| [Son Fener (2D)](https://github.com/yunusemrecskn/crowengine/raw/indirmeler/Son-Fener-Windows.zip) | 14 MB | Zip'i ayıklayın, `Son Fener.exe` |
| [Fener Mahzeni (2.5D)](https://github.com/yunusemrecskn/crowengine/raw/indirmeler/Fener-Mahzeni-Windows.zip) | 9 MB | Zip'i ayıklayın, `Fener Mahzeni 4.exe` |
| [Kristal Vadisi (3D)](https://github.com/yunusemrecskn/crowengine/raw/indirmeler/Kristal-Vadisi-Windows.zip) | 11 MB | Zip'i ayıklayın, `Kristal Vadisi 3.exe` |

Oyunlar için motoru kurmak gerekmez. SHA-256 özetleri: [SHA256SUMS.txt](https://github.com/yunusemrecskn/crowengine/blob/indirmeler/SHA256SUMS.txt).
macOS paketi burada yoktur; [kaynaktan derlenir](#kaynaktan-derleme).

Paketleme betiklerinin ürettiği dosyalar:

| Platform | Dosya | Kurulum |
|---|---|---|
| macOS 12+ (Apple Silicon ve Intel) | `CrowEngine-<sürüm>-macOS.dmg` | `.dmg`'yi açın, **CrowEngine**'i **Uygulamalar** klasörüne sürükleyin. |
| Windows 10 (1903+) / 11, 64 bit | `CrowEngine-<sürüm>-Windows-x64-Setup.exe` | Kurulum programını çalıştırın. Yönetici izni istemez; **Ayarlar > Uygulamalar**'dan kaldırılır. |
| Windows, kurulumsuz | `CrowEngine-<sürüm>-Windows-x64.zip` | Zip'e sağ tıklayıp **Tümünü ayıkla**, sonra `CrowEngine\CrowEngine.exe`. |

Sunum paketlerinde macOS için yerel imza var. Apple noter onayı ve Windows Authenticode imzası yok. İlk çalıştırmada bir uyarı görebilirsiniz. Paketin kaynağını ve SHA-256 özetini doğrulayın. Windows'ta `Get-FileHash <dosya>`, macOS'ta `shasum -a 256 <dosya>` kullanın. Özet eşleşmiyorsa paketi açmayın.

Yeni projelerde editör güven kararı ister. C++ script'leri kullanıcı yetkilerinizle çalışır. **Kısıtlı mod** ile tanımadığınız projeleri script'lerini çalıştırmadan inceleyin.

**C++ derleyicisi (isteğe bağlı):** örnek projenin script'leri hazır derlenmiş gelir; motoru
denemek ve oyun dışa aktarmak için derleyici gerekmez. Kendi script'lerinizi yazmak için
macOS'ta Xcode Komut Satırı Araçları (`xcode-select --install`, editör kendisi önerir),
Windows'ta [Visual Studio Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/)
(**C++ ile masaüstü geliştirme**).

## İlk adımlar

Canlı gösterim için [altı dakikalık sunum akışını](docs/SUNUM.md) izleyin. Editörde **Yardım > Kullanım rehberi** sahne, kod, yerelleştirme ve yayın işlemlerini açıklar. **Yardım > Dosya türleri** altında uzantıya göre düzenleyici ve oyun paketine dahil edilme durumunu arayabilirsiniz.

![Açılış ekranı](docs/img/acilis_ekrani.jpg)

1. **Açılış ekranı:** **Örnek oyunu dene** üç örneği listeler (Son Fener 2D, Kristal Vadisi
   3D, Fener Mahzeni 2.5D); seçilenin bir kopyası kurulup açılır. **Yeni proje** şablon, ad ve
   konum sorar. Projeler varsayılan olarak *Belgeler/CrowEngine Projeleri*
   altındadır ve motordan bağımsızdır.
2. **Sahne çalışma alanı:** solda hiyerarşi, ortada sahne, sağda Inspector, altta proje
   dosyaları ve konsol. Nesne eklemek için Hiyerarşi başlığındaki **+** ya da sahnede
   sağ tık. Her panelin başlığında yalnız kendi eylemleri vardır: arama, **+** ve **⋯**.
3. **Oynat** (`F5`): açık sahne, dışa aktarılan oyundakiyle aynı şekilde çalışır; Durdur
   oyunun değiştirdiği her şeyi geri alır.
4. **Kod çalışma alanı** (`Ctrl/⌘+3`): script'i yazıp kaydedin; değişen dosya derlenir ve
   yeni kod hemen yüklenir.
5. **Dosya > Oyunu dışa aktar:** oyun, editörsüz açılan tek bir uygulama olarak çıkar.

[Kullanım kılavuzunda](docs/KULLANIM.md) düzenlenebilir dosya türlerini ve [hazır 3D animasyon veya sprite kullanma adımlarını](docs/KULLANIM.md#hazır-model-ve-animasyon-kullanma) bulabilirsiniz. Script içermeyen projeler diğer platformun şablonuyla da paketlenebilir. C++ modülleri hedef platformda derlenir.

![Kod çalışma alanı: proje dosyaları, kod editörü ve konsol](docs/img/editor_kod.jpg)

## Kaynaktan derleme

Windows'ta test ve kurulum paketi için **`tools\windows\Test-ve-Paketle.bat`** çalıştırın. Yerel MSVC ve CTest kullanır. Gereken araçlar [geliştirici kılavuzunda](docs/GELISTIRME.md) listelenmiştir.

| Platform | Komut |
|---|---|
| macOS | `brew install cmake ninja sdl2 glew glm glslang spirv-cross` sonra `cmake --preset mac-debug && cmake --build --preset mac-debug` ya da Finder'da **CrowEngine.command** |
| Windows | **CrowEngine.bat**'a çift tıklayın (Visual Studio C++ araçlarını ve sabit sürümlü vcpkg bağımlılıklarını kendisi kurar) |

Box2D 3.1.1 depodadır (`ThirdParty/box2d`); bütün platformlar aynı fizik kodunu derler.
Testler: `ctest --preset mac-debug`. Paketler: `tools/package_mac.sh` (DMG) ve
`tools/windows/Paketle-Windows.bat` (Setup + zip). Ayrıntılar, CMake seçenekleri, testler
ve ölçüm araçları: **[Geliştirici kılavuzu](docs/GELISTIRME.md)**.

## Belgeler

| Belge | İçerik |
|---|---|
| [docs/DURUM.md](docs/DURUM.md) | Güncel durum, doğrulama kanıtları, platform eşitliği ve kalan işler |
| [docs/KULLANIM.md](docs/KULLANIM.md) | Kullanım kılavuzu: editör, sahne, script, fizik, çizim, ses, arayüz, dışa aktarma |
| [docs/GELISTIRME.md](docs/GELISTIRME.md) | Kaynaktan derleme, CMake seçenekleri, testler, paketleme, ölçüm |
| [docs/MIMARI.md](docs/MIMARI.md) | Katmanlar, bir karenin yaşam döngüsü, bileşen kaydı, tasarım kararları |
| [docs/API.md](docs/API.md) | Script API başvurusu (başlık yorumlarından üretilir) |
| [docs/RENDER.md](docs/RENDER.md) | Render arka uçları ve performans doğrulaması |
| [docs/teslim/](docs/teslim/) | Bitirme II final raporu, sunum, poster ve Godot karşılaştırması (PDF) |
| [docs/rapor/](docs/rapor/) | Ayrıntılı teknik belge (Markdown + Word) ve Bitirme I çözüm tasarımı belgesi |
| [CHANGELOG.md](CHANGELOG.md) | Sürüm notları |

## Depo yapısı

```text
Engine/      Motor: Core, Platform, RHI, Renderer, Audio, Assets, Scene, Physics, Systems,
             SceneRender, Gameplay, Runtime (klasör = katman)
Editor/      Editör: App, Shell (çalışma alanları), Panels, Viewport, Document, Tools, UI
Apps/        Giriş noktaları: editör ve oyun çalıştırıcısı
templates/   Proje şablonları: Son Fener, Fener Mahzeni, Kristal Vadisi ve boş proje
tests/       Otomatik testler, fuzz hedefleri, render ölçüm aracı
tools/       Paketleme, kalite denetimleri, ölçüm araçları, Windows betikleri
docs/        Belgeler (yukarıdaki tablo), kanıt kayıtları ve arşiv
ThirdParty/  Box2D, Dear ImGui, EnTT, nlohmann/json, stb, miniaudio
arsiv/       Motordan önceki denemeler (derlemeye girmez)
cmake/       Uygulama simgeleri, Info.plist, Windows manifesti, lisanslar
```

## Lisans

Bu proje eğitim ve portföy amaçlı geliştirilmektedir. Üçüncü taraf kütüphanelerin lisansları
`cmake/licenses/` ve `cmake/THIRD_PARTY.txt` altındadır; paketlerle birlikte dağıtılır.

# CrowEngine — Kullanım kılavuzu

Editörün ve motorun özelliklerinin kullanıcı gözünden anlatımı. Kurulum ve ilk
açılış için [README](../README.md); kaynaktan derleme, testler ve ölçüm araçları
için [geliştirici kılavuzu](GELISTIRME.md); script API'sinin tamamı için
[API başvurusu](API.md); motorun iç yapısı için [mimari](MIMARI.md).

## İçindekiler

- [İlk proje](#ilk-proje)
- [Editör kullanımı](#editör-kullanımı)
- [Ayarlar](#ayarlar)
- [Proje paneli ve içerik akışı](#proje-paneli-ve-içerik-akışı)
- [Kod editörü](#kod-editörü)
- [Oyun scripti yazma](#oyun-scripti-yazma)
- [Sahne ağacı (ebeveyn ve çocuk nesneler)](#sahne-ağacı-ebeveyn-ve-çocuk-nesneler)
- [Prefab'lar (iç içe sahneler)](#prefablar-iç-içe-sahneler)
- [Karo haritaları ve otomatik karo](#karo-haritaları-ve-otomatik-karo)
- [Çizim sırası ve ışık katmanları](#çizim-sırası-ve-ışık-katmanları)
- [Alt görüntü: mini harita, ayna, ekran](#alt-görüntü-mini-harita-ayna-ekran)
- [Yollar ve hareketli platformlar](#yollar-ve-hareketli-platformlar)
- [Kamera](#kamera)
- [Fizik](#fizik)
- [3D ve 2.5D oyunlar](#3d-ve-25d-oyunlar)
- [Yol bulma](#yol-bulma)
- [Girdi: tuş atama ve dokunmatik](#girdi-tuş-atama-ve-dokunmatik)
- [Arayüz (UI): menüler, HUD, ayar ekranları](#arayüz-ui-menüler-hud-ayar-ekranları)
- [GPU parçacıkları](#gpu-parçacıkları)
- [Animasyon: kare klipleri, zaman çizelgesi, durum makinesi](#animasyon-kare-klipleri-zaman-çizelgesi-durum-makinesi)
- [Ses](#ses)
- [Çeviri (çok dilli oyun)](#çeviri-çok-dilli-oyun)
- [Görüntü: malzeme ve ekran efektleri](#görüntü-malzeme-ve-ekran-efektleri)
- [Sahneler ve sahne geçişleri](#sahneler-ve-sahne-geçişleri)
- [FPS ve Profiler](#fps-ve-profiler)
- [Oyunu dışa aktarma](#oyunu-dışa-aktarma)
- [Güncelleme ve veri güvenliği](#güncelleme-ve-veri-güvenliği)
- [Başka motorlardan gelenler için](#başka-motorlardan-gelenler-için)

## İlk proje

CrowEngine her açıldığında önce derli toplu bir **açılış ekranı** (Proje Yöneticisi) gelir. Solda **Başla** kartı (Yeni proje, Proje aç..., Örnek oyunu dene), sağda aranabilir **Son projeler** listesi durur. Proje buradan seçilince pencere editörün son konumu ve boyutuyla açılır. Yalnız **Ayarlar** içindeki "Şimdi yeniden başlat" editörü aynı proje ve sahneyle yeniden açar.

- **Örnek oyunu dene:** altında örnek oyunlar açılır: Son Fener (2D), Kristal Vadisi (3D) ve Fener Mahzeni (2.5D). Birine tıklayınca kopyası projeler klasörüne kurulur ve açılır. Örnek listesi şablonların `template.json` dosyasından gelir (`"sample": true`, sağda görünen tür `"kind"`).
- **Yeni proje:** ikinci adımda bir şablon seçin, ad ve konum verin (`Esc` ya da **Vazgeç** açılış ekranına döner). *Son Fener (örnek oyun)* üç bölümlük, menüsü, ayarları ve sonu olan oynanabilir bir aksiyon-platform oyunudur. Işık, gölge, fizik bulmacaları, düşman yapay zekâsı, shader, ses ve arayüz gibi motorun bütün özelliklerini kullanır; motoru tanımanın en hızlı yolu. *Boş proje* ilk sahneyi hazır bir sahne şablonundan oluşturur.
- **Yazı tipleri:** boş proje `fonts/` klasöründe dört OFL lisanslı yazı tipiyle gelir. Hepsi Türkçe harfleri kapsar ve lisans metinleri yanlarındadır.
  - Inter: oyun arayüzü (menüler, düğmeler).
  - Pixelify Sans: piksel sanatlı oyunlar.
  - PT Serif: masal, macera.
  - Patrick Hand: el yazısı, defter, çocuk oyunları.

  Yazı tipi alanının seçici listesinde her dosya kendi biçimiyle görünür; alanın küçük resmi seçili yazı tipiyle "Aa" gösterir.
- **Son projeler:** tıklayınca açılır; bulunamayan projeler soluk görünür, listeden kaldırmak dosyalara dokunmaz.
- **Klasörden aç:** `project.json` içeren bir proje klasörü seçin. Sahneleri olan ama `project.json`'u olmayan eski bir klasör projeye çevrilir.
- **Güven sorusu:** projenin C++ script'leri editörün içinde sizin kullanıcı yetkinizle çalışır. Bu yüzden bu bilgisayarda ilk kez açılan ve script'i olan bir proje (ör. internetten indirilmiş) açılmadan önce sorulur:
  - **Güven ve aç:** script'ler her zamanki gibi derlenip çalışır.
  - **Kısıtlı modda aç:** sahneler ve dosyalar incelenip düzenlenebilir, ama hiçbir proje kodu derlenmez ya da yüklenmez (hazır derlenmiş modül dahil); Oynat, ayrı pencerede oynatma ve dışa aktarma kapalıdır. Üstteki şeritteki **Bu projeye güven** düğmesiyle sonradan güvenebilirsiniz.

  Kendi oluşturduğunuz projeler ve script'i olmayan projeler sorulmaz. Güven **Dosya > Güveni kaldır** ile geri alınır. Liste ayar klasöründeki `trusted_projects.json` dosyasındadır; proje kendini güvenilir ilan edemez.

Projeler varsayılan olarak **Belgeler/CrowEngine Projeleri** altında oluşturulur. Proje klasörü tamamen sizindir: motoru silmek, taşımak ya da güncellemek projelerinize dokunmaz. Klasörü olduğu gibi kopyalayıp başka bir bilgisayarda açabilir, sürüm kontrolüne koyabilirsiniz (`.crowengine/` klasörü derleme çıktısı ve yedeklerdir; dışarıda bırakılabilir).

Editör her zaman açılış ekranıyla başlar; son proje **Son projeler** listesinin en üstündedir. Proje açıkken başka bir projeye geçmek için başlıktaki karga simgesine tıklayın (açılış ekranı), ya da **Dosya > Proje Yöneticisi** / **Dosya > Proje aç**.

`project.json` projenin kimliğidir:

```json
{
  "name": "Uzay Macerası",
  "formatVersion": 1,
  "engineVersion": "5.1.0",
  "startScene": "Menu.json",
  "game": { "title": "Uzay Macerası", "width": 1280, "height": 720, "fullscreen": false,
            "version": "1.0.0", "bundleId": "com.crowengine.uzay-macerasi", "icon": "ikon.png" }
}
```

`game` bölümü dışa aktarma penceresinden düzenlenir. Bilinmeyen alanlar korunur.

## Editör kullanımı

**Sahne sekmeleri:** başka bir sahne ya da prefab açmak açık olanı kapatmaz, yeni bir sekmede açar (açıksa sekmesine geçer). Her sekmenin kendi geri alma geçmişi, seçimi ve görünümü vardır; kaydedilmemiş sekme noktayla işaretlenir ve kapatılırken sorulur. Çıkışta ve proje değişirken bütün sekmeler denetlenir.

Birden çok nesne seçiliyken sahnede sürüklemek ya da gizmo hepsini birlikte taşır, birincil nesnenin etrafında döndürür ve ölçekler. Inspector ortak alanları gösterir: farklı değerler "—" görünür, değiştirilen alan hepsine yazılır (dönüşüm, etkin/görünür ve hepsinde olan bileşenler). Çoğalt ve sil bütün seçime uygulanır.

### Temel kısayollar

Kısayollar **Ayarlar > Kısayollar**'dan (ya da komut paletinde "Kısayolları düzenle") değiştirilir:
- **Değiştir**'e basıp yeni tuş birleşimine basın. Birleşimi başka bir eylem kullanıyorsa kısayol o eylemden alınır ve size söylenir.
- **Kaldır** kısayolu siler, **Sıfırla** varsayılanına döndürür.
- Seçimler editörün ayar klasöründeki `shortcuts.json`'a yazılır.
- Oyun görünümünde de çalışan F5/F6/F7 sabittir.

| Kısayol | İşlem |
|---|---|
| `Ctrl/⌘+K` | Komut paletini aç |
| `Ctrl/⌘+P` | Hızlı Aç: dosya adının birkaç harfi ("lvl" → Level1.json); `@` ile açık sahnedeki nesne |
| `Ctrl/⌘+Shift+F` | Dosyalarda ara (sonuca tıklayınca kod editöründe o satır) |
| `Ctrl/⌘+F`, `Ctrl/⌘+G` (kod editöründe) | Bul / değiştir (Enter sonraki, Shift+Enter önceki, F3), satıra git |
| `Ctrl/⌘+N` | Yeni sahne |
| `Ctrl/⌘+O` | Sahne aç |
| `Ctrl/⌘+S` | Etkin belgeyi/sahneyi kaydet |
| `Ctrl/⌘+Z` | Geri al (bütün adımlar: **Görünüm > Geçmiş**) |
| `Ctrl/⌘+Y` veya `Ctrl/⌘+Shift+Z` | Yinele |
| `F5` | Play/Stop |
| `F6` / `F7` | Oynarken duraklat / tek kare ilerlet |
| `Delete` | Seçili nesneleri sil (Proje paneli odaktaysa seçili dosyayı Çöp Sepeti'ne taşı) |
| `F2` (Proje panelinde) | Seçili dosyayı / klasörü yeniden adlandır |
| `Ctrl/⌘+W` | Sahne sekmesini kapat |
| `Ctrl/⌘+C`, `Ctrl/⌘+X`, `Ctrl/⌘+V` | Seçili nesneleri kopyala / kes / yapıştır (başka sahneye ve başka editör penceresine de; sağ tık "Buraya yapıştır") |
| Shift/⌘ + tık (sahnede), Ctrl/⌘ + tık (hiyerarşide) | Seçime ekle / çıkar |
| Shift + tık (hiyerarşide) | Aralık seç |
| Boş alandan sürükle (sahnede) | Kutu seçimi (Shift/⌘ ile seçime ekler) |
| `Q`, `W`, `E`, `R` | Seç, taşı, döndür, ölçekle araçları |
| Sağ tık (sahnede) | Tıklanan noktaya nesne ekle; nesnenin üstündeyse Çoğalt / Odaklan / Sil |
| Sağ ya da orta tuşla sürükle | Sahne görünümünü kaydır |
| `F` | Seçili nesneye odaklan |

Komut paleti; sahne, panel, düzen ve çalıştırma eylemlerini adlarıyla aramanızı sağlar. Bütün kısayolların listesi **Yardım > Kısayollar ve hakkında**'dadır (menüler, palet, kısayollar ve bu liste aynı eylem kaydından üretilir). Menüleri tanımadan önce de `Ctrl/⌘+K` ile bir komut yazıp çalıştırabilirsiniz.

### Play modu

`F5` veya başlığın ortasındaki **Oynat** düğmesi açık sahneyi (kaydedilmemiş değişiklikler dahil) dışa aktarılan oyundakiyle aynı şekilde çalıştırır; oynarken aynı düğme **Durdur** olur. Script'lerin yaptığı sahne geçişleri Oynat'ta da çalışır. Her Oynat taze bir oyun oturumudur: `GameData` boş başlar, rastgele tohum yenilenir; Durdur'da oyunun değiştirdiği her şey (sahne yığını, GameData, girdi bağlamaları, fare modu, dil, ses düzeyi, çalan sesler) Oynat'tan önceki haline döner. Yanındaki ▾ listesi oynarken müzik çalma tercihini ve sahne ayarlarını içerir. `ESC` oyuna aittir (ör. duraklatma menüsü); Oynat'tan çıkmak için `F5` ya da **Durdur** kullanılır. Play sırasında yapılan sahne değişiklikleri düzenleme kopyasına yazılmaz; bunu hatırlatmak için sahnenin çevresinde kırmızı bir çerçeve görünür. Stres testi düğmeleri Play sırasında devre dışıdır.

### Arayüz düzeni

Editörün görünümü **Kemik**'tir: karga işaretinin iki rengi — mürekkep zeminler ve kemik rengi vurgu (huzme, seçim, birincil düğmeler), yanında bir kademe soluk yazı ve ikinci renk olarak bakır pası. Aynı ailenin iki eşi daha vardır: daha yumuşak, bir kat açık zeminli **Kül** ve işaretin karosu gibi kemik zeminli, mürekkep vurgulu açık tema **Fildişi**.

- **Başlık (tek satır):** solda karga simgesi (açılış ekranı), Dosya · Düzen · Görünüm · Yardım menüleri ve **çalışma alanı** seçici; ortada **Oynat ▾** (oynarken Durdur · Duraklat · Tek kare); sağda açık **sahnenin adı ▾**, Geri al · Yinele, **Kaydet ▾** ve ⚙ (tema galerisi, editör dili, yerleşim, güncelleme, kısayollar). Kaydet düğmesi kaydedilmemiş değişiklik varken vurgu rengiyle dolar. Oynarken başlığın alt kenarında fener ışığı yanar.
- **Çalışma alanları:** paneller her alanda sabit bölgelere yerleşir; alanlar başlıktan ya da `Ctrl/⌘+1/2/3` ile değişir.
  - **Sahne** (varsayılan): solda Hiyerarşi; ortada Sahne · Oyun · Kod; sağda Inspector; altta Proje · Konsol.
  - **Animasyon:** zaman çizelgesi ve durum makinesi geniş alt bölgede, sahne üstte.
  - **Kod:** kod editörü ortada, proje dosyaları solda, konsol altta; Inspector bir tıkla açılır.
- **Kilitli yerleşim:** paneller sürüklenip yüzen pencereye dönüşmez, bölünüp kaybolmaz. Bölgelerin boyutu ayraçlardan değiştirilir, bir bölgedeki sekmeler sıralanabilir; oranlar her çalışma alanı için ayrı hatırlanır. **Yerleşimi sıfırla** yalnız etkin alanın oranlarını geri alır.
- **Bölgeleri gizle:** durum çubuğunun sağındaki dört düğme sol, alt ve sağ bölgeyi açıp kapatır ve **odak kipine** geçer (yalnız sahne ya da kod kalır). Kısayollar: `Ctrl/⌘+B` sol, `Ctrl/⌘+J` alt, `Ctrl/⌘+I` sağ bölge, `Ctrl/⌘+.` odak kipi. Gizli bölgedeki bir panel istenirse (ör. **Görünüm > Konsol**) bölge kendiliğinden açılır.
- **Pencere:** editör son konumu, boyutu ve büyütülmüş durumuyla açılır; ekran düzeni değiştiyse görünür alana sığdırılır. İlk açılışta ekranın kullanılabilir alanının çoğunu kaplar.
- **Panel başlıkları:** her panelin başlığı aynı dili konuşur. Solda bölgedeki panellerin sekmeleri (seçili olanın altında kayan vurgu çizgisi; ikincil paneller sağ tıkla kapatılır, Görünüm menüsünden geri açılır), sağda yalnız o panelin eylemleri: 🔍 arama (`Ctrl/⌘+F`, `Esc` temizler), **+** oluşturma, **⋯** diğer seçenekler. Bir özelliğe tek yoldan ulaşılır; panel öne gelince içeriği yumuşakça belirir, boş panel ne yapılacağını ortada söyler.
- **Sahne görünümü:** sol kenarda dikey araç rayı (seç `Q`, taşı `W`, döndür `E`, ölçekle `R`; seçili aracın zemini araçtan araca kayar) ve altında mıknatıs: tıklamak ızgaraya kenetlemeyi açar/kapar, sağ tık adımı seçer. Başlıkta yakınlaştırma çipi (**%84 ▾**: ön ayarlar, **Oyun ekranına sığdır**, seçiliye odaklan) ve **⋯** (ızgara, cetvel ve kılavuzlar, çarpıştırıcılar, oyun kamerasının çerçevesi, parçacık ve parallax önizlemesi). Nesne eklemek için sahnede sağ tık **Buraya ekle** ya da Hiyerarşi başlığındaki **+**. Açılan sahne oyun kamerasının gördüğü alanın tamamını gösterir. İmlecin altındaki nesnenin çerçevesi belirir; kamera, boş nesne, ses ve parçacık yayıcı gibi görünmeyen nesneler küçük bir simgeyle gösterilir. Sahne boşsa ortada bir **Nesne ekle** kartı çıkar.
- **Cetvel, kılavuzlar ve hizalama:** sahnenin üst ve sol kenarındaki ince cetvel dünya koordinatlarını gösterir (imlecin konumu cetvelde rozetle işaretlenir; sahne odakta değilken cetvel soluklaşır). Cetvelden sahneye sürükleyince kılavuz çizgisi oluşur: soldan dikey, üstten yatay. Kılavuz sürüklenerek taşınır, cetvele geri bırakılınca silinir. Kılavuzlar sahne başına `.crowengine/guides.json`'da saklanır. Nesne sürüklenirken yakındaki nesnelerin kenarlarına, merkezlerine ve kılavuzlara oturur; oturduğu hiza çizgiyle görünür (kenetleme ▾ > **Nesnelere ve kılavuzlara hizala**). Izgara, kenetleme adımı, cetvel ve hizalama ayarları editör kapanınca da hatırlanır.
- **Hiyerarşi:** girinti çizgileri, dönen açma okları ve satırdan satıra kayan seçim vurgusu. Başlıkta arama ve **+** (nesne ekle). Nesne adları UTF-8'dir: Türkçe harfler ve boşluk serbesttir ("Meşale 2", "Işık Taşı"); script'ler de bu adla bulur (`find("Işık Taşı")`). Arama büyük/küçük harf ve Türkçe aksan gözetmez: "kivilcim" yazmak "Kıvılcım 12"yi bulur (Proje, Konsol ve komut paletinde de).
- **Inspector:** üstte nesnenin kimlik kartı (ad, tür ve bileşen sayısı, etkin anahtarı, görünürlük gözü, gruplar); altında bileşenler açılıp kapanan kartlar hâlinde. Başlıkta **+** bileşen ekler, **⋯** çoğaltma, kopyalama, odaklanma, prefab olarak kaydetme, silme ve "Oyun duraklayınca" davranışını içerir. Hiçbir şey seçili değilken sahnenin ayarları: başlangıç sahnesi, yerçekimi (Platform · Ay · Yok), müzik.
- **Görsel dil:** editör IBM Plex Sans ile yazılır (kod ve konsol aynı ailenin eşit genişlikli üyesiyle). Yüzeyler düz ve degradesizdir; renkler doğal pigmentlerden (mürekkep, kemik, kireç, bakır pası) gelir. Köşeler hafifçe kırılmıştır, hap biçimi yoktur. Etkin olan her şey aynı işaretle gösterilir: altında ya da solunda yanan 2 piksellik **huzme** (seçili sekme, araç, hiyerarşi satırı, odaktaki alan, açık anahtar). Inspector'da bileşenler kutu yerine harita lejantı gibi büyük harfli bölüm başlıklarıyla ayrılır.
- **Editörün dili:** ⚙ menüsündeki **Editör dili** satırı: **Sistem** (işletim sisteminin dili Türkçeyse Türkçe, değilse İngilizce), **Türkçe** ya da **English**. Seçim anında uygulanır ve sonraki açılışta hatırlanır. Yalnız editörün kendi metinleri değişir; nesnelerin, grupların, sahnelerin ve dosyaların adları, script'ler ve oyunun çeviri tablosu sizin verdiğiniz gibi kalır. Yeni eklenen bir nesne o anki dilde bir ad alır ("Kamera" / "Camera") ve bu ad sonradan dil değişse de korunur.
- **Temalar:** Kemik (varsayılan), Kül, Fildişi ve Özel. Üçü aynı ailedir; renk kuralları ortaktır, yalnız zemin ve ışık değişir. Galeride her tema kendi renkleriyle çizilmiş küçük bir editör önizlemesidir; tıklamak anında uygular. **Özel** temanın renkleri **Görünüm ▸ Tema ▸ Özel temayı düzenle...** penceresinden seçilir: bir hazır temadan başlanır, zemin, yazı, vurgu ve sahne zemini anında uygulanır; seçim editörün ayar klasöründeki `custom_theme.json`'a yazılır.
- **Konsol:** günlük, kod editöründe seçilen fonttan bağımsız, okunaklı bir eşit genişlikli fontla (JetBrains Mono) gösterilir. Başlıktaki sayaçlar bilgi · uyarı · hata sayısıdır ve tıklanınca o düzeyi gizler/gösterir; satırın solundaki şerit düzeyin rengidir, yeni satır kısa bir parıltıyla gelir. Art arda aynı ileti tek satırda **×N** olarak toplanır (**⋯ > Tekrarları birleştir**). Yukarı kaydırılmışken gelen satırlar alttaki **yeni satır** etiketinde sayılır; tıklayınca sona iner.

## Ayarlar

**Dosya > Proje ayarları** (Ctrl/⌘+,) projenin bütün ayarlarını tek pencerede toplar:

- **Genel**: proje adı, oyun başlığı, sürüm, paket kimliği, simge, başlangıç sahnesi, oyun dili.
- **Görüntü**: oyun penceresinin boyutu, tam ekran ve ekran ölçekleme.
- **Grafik**: oyunun grafik API'si, her platform için ayrı. Üstteki **macOS** ve **Windows** sekmeleri platformu seçer; sağda bu bilgisayarın platformu yazar. Liste **Otomatik** ve o platformun API'leridir: satırda sürüm (ör. **OpenGL 4.1 Core**), sağda önerilen API ve Otomatik'in açacağı API (**→ Metal**). Seçili satır açılıp API'yi kısaca anlatır, ötekilerin açıklaması üzerine gelince çıkar; bu derlemede olmayan API soluk ve seçilemez. Altındaki **Özellikler** tablosu API'lerin farklı olduğu çizim yollarını yan yana gösterir (çizim başına doku, doğrudan sprite akışı, bölgesel ışık listesi, GPU'da ayıklama, kare kuyruğu, shader önbelleği; satır adının üzerine gelince ne olduğu yazar); oyunun kullanacağı API'nin sütunu vurgulanır. Seçim platform başına `project.json`'a yazılır: her platformda aynıysa tek değer (`"renderer": "metal"`), değilse `{"macos": "metal", "windows": "opengl"}`. Dışa aktarılan oyun ve "Ayrı pencerede oyna" bu bilgisayarın sekmesindeki seçimi kullanır; öteki sekmedeki seçim o platformdaki editörde dışa aktarırken geçerlidir. Otomatik'te ilk API açılamazsa oyun sessizce sıradakini dener; elle seçilen API açılamazsa nedenini gösterip diğerine geçer.
- **Girdi**: eylemler (`jump`, `fire`, `move_left`...) ve bağlantıları. "+" ile tuşa ya da oyun kolu düğmesine basarak atanır; fare ve çubuk yönleri listeden seçilir. Projenin `input.json` dosyasına yazılır. Varsayılan haritada zıplama Boşluk ve kolun A düğmesidir. W ve yukarı ok `move_up`'tadır; yukarı nişan alan ya da tırmanan oyunda W zıplatmaz. W ile zıplamak isteyen oyun bunu buradan ekler.
- **Fizik katmanları**: 16 çarpışma katmanının adı (Inspector'daki katman seçimi bu adları gösterir) ve script hız birimi.
- **Editör > Çizim**: **Bu bilgisayar** kartı editörün kullandığı API'yi ve sürümünü, ekran kartını, sunumu (VSync), kare kuyruğunu, çizim başına doku sayısını, doğrudan sprite akışını, bölgesel ışık listesini ve en büyük dokuyu gösterir; altında editörün kendi grafik API'si. Seçimden sonra "Şimdi yeniden başlat".

Durum çubuğunun sağ ucundaki API adı (ör. **Metal**) tıklanınca **Editör > Çizim**'i açar. Komut paletindeki **Grafik API'si...** proje açıksa **Grafik** sayfasına, değilse **Editör > Çizim**'e götürür.

Paketlerde bulunan API'ler: macOS'ta Metal ve OpenGL, Windows'ta Vulkan ve OpenGL. Otomatik sıra macOS'ta Metal → OpenGL, Windows'ta Vulkan → OpenGL.

Hiyerarşide **kardeş nesneler aynı adı taşımaz**: oluşturulan, çoğaltılan ya da taşınan nesne gerekiyorsa numaralanır ("Coin", "Coin 2"). Eski sahnelerdeki aynı adlar hiyerarşide işaretlenir ve tek tıkla numaralandırılır. Birden çok nesneyi birlikte bulmak için gruplar kullanılır (`findAllInGroup("coin")`).

## Hazır model ve animasyon kullanma

Proje klasörüne yalnızca kullanacağınız dosyaları kopyalayın. Çok dosyalı bir modelin alt klasör yapısını koruyun. Proje paneli yenilendiğinde ana dosyayı sahneye sürükleyin. Bir arşivden gelen modeli kullanırken önce arşivi açın.

| Elinizdeki dosya | Editörde yapılacak işlem | Sınırlar |
|---|---|---|
| `.glb`, `.gltf` | 3D görünüme sürükleyin. **Mesh** kartında klip ve kemik sayısını kontrol edin. **Model Animasyonu** kartından klibi seçip **Önizle** düğmesine basın. | Ayrı `.bin` ve dokular varsa modelle birlikte taşıyın. Draco sıkıştırması, seyrek erişimciler ve morph hedefi animasyonları desteklenmez. Bir deri en fazla 256 eklem taşır. |
| `.obj` | Sabit bir modeli 3D görünüme sürükleyin. Varsa `.mtl` ve doku dosyalarını beraberinde saklayın. | İskelet veya hareket klibi taşımaz. |
| `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tga`, `.gif` | Görseli 2D sahneye sürükleyince Sprite, 3D görünüme sürükleyince Sprite 3D oluşur. | GIF'in ilk karesi kullanılır. Saydam karakterler için PNG uygundur. |
| Kareleri tek görselde bulunan sprite sayfası | Proje panelinde sağ tıklayıp **Sprite sayfası olarak dilimle...** komutunu seçin. **Otomatik bul** sonucunu kontrol edin. Kareleri oynatma sırasıyla seçip **Seçili kareleri klip yap** ve **Uygula** düğmelerine basın. | Her satır ayrı hareketse **Her satırı klip yap** seçeneğini kullanın. Saydam ayraç yoksa sütun ve satır sayısını elle girin. |

FBX, BVH, DAE ve Blender proje dosyaları doğrudan açılmaz. Ayrı bir hareket dosyasını doğru karakter iskeletine bağlayıp model ve klipleri birlikte GLB (glTF 2.0) olarak dışa aktarın. Ayrı iskeletler arasında otomatik hareket aktarımı yoktur. Bir animasyon paketinde birden fazla PNG varsa önce kareleri düzenli bir sprite sayfasında birleştirin.

**Çalışan örnekler** için Kristal Vadisi'nde `Vadi.json` açıp **Oyuncu > Robot** nesnesine bakın. `Models/Robot.glb` içinde Bekle, Yürü, Koş, Zıpla, Düş ve Sevin klipleri bulunur. Son Fener'de `art/player.png` sayfası 15 sütun ve bir satırdan oluşur. Her kare 48 × 48 pikseldir.

## Proje paneli ve içerik akışı

**Yardım > Dosya türleri** tablosu Proje paneliyle aynı uzantı listesini kullanır. Arama alanına örneğin `.cpp`, `.csv` veya `.obj` yazın. **Yardım > Kullanım rehberi** üzerinden sahne ayarlarına, kod çalışma alanına, çeviri tablosuna ve dışa aktarmaya geçebilirsiniz.

Editördeki **Proje** paneli yalnızca etkin oyun projesinin içeriğini gösterir. Motorun kendi `core/`, `editor/`, `thirdparty/` gibi kaynak dizinleri bu panelde gezinilebilir içerik olarak sunulmaz. Bu ayrım, oyun içeriği üzerinde çalışırken motor kaynaklarının yanlışlıkla değiştirilmesini önler.

Panelin başlığında arama, **+** ve **⋯** vardır; altında açık klasörün yolu (konum çubuğu) durur.

- **+** menüsünden klasör, sahne, C++ script'i, shader ya da metin dosyası oluşturun; **Bilgisayardan dosya ekle...** diskteki bir dosyayı açık klasöre kopyalar (hedef varsa editör onay ister).
- **⋯** menüsü **Liste görünümü** ile **Küçük resimler** (görsellerin önizlemesiyle ızgara) arasında geçer, klasörü dosya yöneticisinde gösterir ve **Başka proje aç...** ile başka bir proje açar (Proje Yöneticisi'nin **Klasörden aç**'ıyla aynı). Açık proje; sahne açma, Play ve dışa aktarma işlemlerinin bağlamıdır.
- Konum çubuğundaki klasör adlarına tıklayarak ya da geri okuyla üst klasöre çıkın; arama etkin klasörü filtreler. Diskte değişen klasör kendiliğinden yenilenir.
- Dosyaya çift tıklayarak uygun editörde açın. Desteklenen varlıklar Sahne görünümüne veya Inspector’a sürüklenebilir.
- **Yeniden adlandır** (sağ tık ya da `F2`): pencere dosyanın hangi dosyalarda kaç kez kullanıldığını listeler. **Başvuruları güncelle** açıkken sahnelerdeki, prefab'lardaki, script'lerdeki (`spawn("prefabs/...")`) ve `project.json`'daki tırnaklı yollar yeni ada yazılır. Modellerin (`.gltf`, `.glb`, `.obj`, `.mtl`) kendi klasörlerine göre yazdığı `.bin`, `.mtl` ve doku yolları da sayılır ve güncellenir.
- **Taşı:** dosyayı ya da klasörü başka bir klasöre veya üstteki konum çubuğuna sürükleyin. Başvurular aynı şekilde güncellenir; klasör taşınınca içindeki her yolun başvurusu da. Başka klasöre taşınan model, geride kalan dosyalarını bulmaya devam eder.
- Dosyanın yan dosyaları onunla gider: `resim.png.meta` (kimlik ve içe aktarma ayarı) ve karo görselinin `resim.tileset.json`'u. Açık sahne sekmeleri, geri alma geçmişi ve kod editöründeki açık dosyalar yeni yolları alır; kaydedilmiş sahne kirli sayılmaz.
- **Çöp Sepeti'ne taşı** (sağ tık ya da `Delete`): dosya kalıcı silinmez, sistemin Çöp Sepeti'ne (Windows'ta Geri Dönüşüm Kutusu) gider. Kullanılıyorsa pencere nerede kullanıldığını kırmızıyla gösterir. Sahne sekmesinde açık ya da kaydedilmemiş bir dosya silinmez; oyun çalışırken dosya taşınmaz.
- Seçili dosyanın bilgisi panelin altındaki şeritte görünür: görselse küçük resmi, piksel boyutu, dosya boyutu ve içe aktarma ayarı (değiştirilebilir).

Panel proje kökünün dışına çıkmaz; sembolik bağlantılar izlenmez ve derleme çıktıları gibi proje içeriği olmayan dizinler filtrelenir. Başka bir oyun üzerinde çalışmak için motor klasörünü taşımak yerine **Proje Aç** ile yeni bir kök seçin. Proje panelini klavyeden `Ctrl/⌘+P` ile öne getirebilirsiniz.

## Kod editörü

Editör, UTF-8 metinleri dosya başına 4 MiB ve satır başına 1 MiB sınırıyla açar. Güvenilir projelerde `Scripts/` altındaki `.cpp`, `.cc` ve `.cxx` kaynakları C++17 ile derlenir. Mac'te Clang, Windows'ta MSVC kullanılır. Başlık dosyalarını kaynaklarınızdan `#include` ile ekleyin. `.c` dosyaları ve `Scripts/` dışındaki C++ dosyaları metin olarak düzenlenebilir. Materyal derleyicisini çalıştırmak için `.shader` kullanın.

**Ctrl/⌘+S** odaktaki belgeyi kaydeder. **Dosya > Tüm değişiklikleri kaydet** açık sahneleri, kod dosyalarını ve tabloyu kapsar. Aynı dosyada iki düzenleyicinin bekleyen değişikliği varsa bir kopyayı güvene alıp çakışmayı çözün. Dışarıda değişen dosyanın üzerine yazılması engellenirse taslağınızı kopyalayıp diskteki dosyayla karşılaştırın.

Sahne sekmeleri 2D veya 3D görünümü ve editör kamerasını ayrı tutar. Sahnenin diskteki içeriği değişirse normal kayıt durur. **Dosya > Farklı kaydet...** ile yeni bir ad seçin. Önceki dosyanın ve henüz kaydedilmemiş sekmenin içeriğini karşılaştırın. Başka sekmede açık sahnelerin, ayar dosyalarının ve sembolik bağlantıların üzerine yazılamaz.

Dahili kod editörü şu dosya aileleri için sözdizimi renklendirmesi sağlar:

- C ve C++ kaynak/başlık dosyaları
- GLSL shader dosyaları
- Metal shader dosyaları
- JSON ve JSON tabanlı proje verileri

Kod, eşit genişlikli (monospace) bir yüzle çizilir; anahtar sözcükler ve önişlemci satırları kalın gösterilir.

### Hata işaretleri

C++ script'i yazarken hatalar kaydetmeden görünür: yazmayı bıraktıktan kısa süre sonra dosya arka planda projenin derleyicisiyle denetlenir (yalnız sözdizimi ve anlam denetimi; modül üretilmez, diskteki dosyaya dokunulmaz).

- Hatalı satır kırmızı, uyarılı satır sarı boyanır; satır numarasının yanında işaret çıkar.
- Hatalı yerin (tanımsız ad, eksik `;` …) altı dalgalı çizilir, ileti satırın sonunda soluk yazılır. Fareyle üzerine gelince iletinin tamamı ve notları görünür.
- Alt şeritte hata ve uyarı sayısı, imlecin satırındaki ileti ve imleç konumu yer alır. Sayaca tıklamak ya da **F8** sonraki hataya götürür (**Shift**: önceki).
- Script'in kendi başlığındaki hata, o başlığı içeren `#include` satırında gösterilir.
- Kaydedince yapılan derlemenin sonuçları da aynı işaretlere yansır. **Konsol**'daki derleyici hatasına tıklamak dosyayı o satırda açar.
- Denetim için derleyici gerekir (macOS'ta Xcode Komut Satırı Araçları, Windows'ta Visual Studio Build Tools); yoksa alt şerit bunu söyler.

### Kod tamamlama

C++ script'i yazarken öneri listesi kendiliğinden açılır; **Ctrl+Boşluk** onu kelime boşken de açar. Öneriler motorun kendi başlıklarından okunur, bu yüzden liste hep API ile aynıdır: Script'in yöntemleri imzası ve açıklamasıyla, `Input::` / `GameData::` / `Math::` / `Random::` / `Physics::` kapsamları, `Tween::Ease::` gibi sayımlar, belgedeki adlar ve C++ anahtar sözcükleri.

Tırnak içinde bağlama göre öneri gelir: `action("…")` girdi eylemlerini, `playSound("…")` ses dosyalarını, `spawn("…")` prefab'ları, `loadScene("…")` sahneleri, `find("…")` açık sahnedeki nesne adlarını, `inGroup(…, "…")` grupları önerir.

- **↑ / ↓** listede gezer (liste açıkken imleç satır değiştirmez).
- **Tab** ya da **Enter** seçili öneriyi yazar; yöntemlerde imleç parantezin içine gelir.
- **Esc** listeyi kapatır. Seçili önerinin açıklaması listenin altında görünür.

### Görünüm: renk şeması ve font

Kod Editörü başlığındaki **⋯** menüsü renk şemasını, fontu ve puntoyu değiştirir (aynı menüde **Satıra git**, `Ctrl/⌘+G`). Başlıktaki diğer iki simge **Bul ve değiştir** (`Ctrl/⌘+F`) ile **Kaydet**'tir (`Ctrl/⌘+S`; kaydedilmemiş değişiklik varken vurgulanır). Seçim kullanıcı ayarlarına yazılır ve sonraki açılışta korunur.

On iki renk şeması gelir. Varsayılan **Kemik**, editör temasıyla aynı mürekkep zemin ve kemik rengi metinle (anahtar sözcükler kehribar) editörün kendi şemasıdır. Yaygın editörlerden tanıdık şemalar: One Dark, Dracula, Monokai, Solarized Dark, Nord, Gruvbox Dark, GitHub Light, Solarized Light. Retro monokrom şemalar: **CRT Yeşil Fosfor**, **CRT Kehribar** ve **Monokrom** — bu üçünde tek bir hüzme rengi vardır ve sözdizimi ayrımı dönemin monitörlerindeki gibi yalnız parlaklık kademeleriyle (ve kalın yüzle) yapılır. Listede her adın yanında o şemanın kendi renklerinden küçük bir örnek görünür. Şema yalnız kodu etkiler; editörün genel arayüz teması ayrıdır (**Görünüm ▸ Tema** menüsü), böylece arayüzü koyu tutup kodu açık şemada okuyabilirsiniz.

Font listesi iki kaynaktan gelir:

- **Projeyle gelenler (modern):** JetBrains Mono, Fira Code, Source Code Pro, Cascadia Code ve IBM Plex Mono — normal + kalın yüzleriyle, SIL OFL 1.1 lisans dosyalarıyla birlikte.
- **Projeyle gelenler (retro):** VT323 (DEC terminal), PxPlus IBM VGA (MS-DOS 8×16 metin modu, CC BY-SA 4.0) ve Fixedsys Excelsior. Bunların kalın yüzü yoktur; dönemin metin modlarında da yoktu. Piksel ızgarasına oturdukları için tam sayı puntolarda en iyi görünürler — VGA için 16 veya 32, VT323 için 16 veya 24 punto deneyin.
- **Sistemde kurulu olanlar:** macOS'ta Menlo, SF Mono, Monaco; Windows'ta Consolas, Courier New; Linux'ta DejaVu Sans Mono, Liberation Mono ve benzerleri. Yalnız gerçekten kurulu olanlar listelenir.

Başka bir font eklemek için `.ttf`/`.otf` dosyasını `Assets/fonts/` klasörüne koymanız yeterlidir; listede kendiliğinden çıkar. `AdıX-Regular.ttf` ile `AdıX-Bold.ttf` çifti otomatik eşlenir.

Kaydetme işlemi önce aynı dizinde geçici bir dosya oluşturur ve ardından hedefi atomik olarak değiştirir. Kaydedilmemiş bir sekmeyi kapatırken onay istenir. Oyun script'lerini editörün derleyicisi işler. Derleyici iletilerini Konsol'da açarak ilgili satıra atlayabilirsiniz. Motorun kendisini kaynaktan derlemek için [geliştirici kılavuzuna](GELISTIRME.md) bakın.

## Oyun scripti yazma

Oyun davranışları projenin `Scripts/` klasöründeki C++ dosyalarında yaşar. **Bir script eklemek için tek yapmanız gereken bu klasöre bir `.cpp` koymaktır**: CMake'e dosya eklemek, motoru derlemek veya scripti bir kayıt listesine yazmak gerekmez. Editör script'leri projenin kendi modülüne (`.crowengine/build/`) derler; motorun başlıkları uygulamayla gelir. Alt klasörler ve birbirini `#include` eden dosyalar desteklenir.

En kolay yol editörden geçer: nesneyi seçip Inspector'da **Bileşen ekle > Script > + Yeni script** deyin. Script nesnenin adıyla `Scripts/` altına yazılır, nesneye bağlanır ve kod editöründe açılır; kaydettikçe derlenir. **Kodu aç** bağlı script'in dosyasını açar. Proje panelindeki **Yeni ▸ Oyun scripti...** de aynı şablonu kullanır.

Bir script şöyle görünür (birimler piksel, saniye, derece):

```cpp
#include <Engine.h>

struct DusmanScript : Script {
    float hiz = 120.f;   // px/sn
    int   can = 3;

    // Inspector'da her nesne için ayrı ayarlanır (kodu değiştirmeden).
    void properties(ScriptProperties& p) override {
        p.add("hiz", hiz, 0.f, 600.f, "Yürüme hızı (px/sn)");
        p.add("can", can, 1, 20);
    }

    void onCreate() override {
        addToGroup("dusman");
        onCollision([this](Entity diger) {          // fizik teması ya da tetik
            if (inGroup(diger, "mermi")) { destroy(diger); if (--can <= 0) destroy(); }
        });
    }

    void onUpdate(float dt) override {
        Entity oyuncu = find("Player");
        if (oyuncu && isNear(oyuncu, 300.f)) moveToward(oyuncu, hiz * dt);
    }
};

// Motor scripti bu satır sayesinde tanır.
CROWENGINE_REGISTER_SCRIPT(DusmanScript, "Dusman");
```

Sık kullanılanlar:

- **Yaşam döngüsü:** `onCreate` (kurulunca), `onReady` (aynı karede başlayan bütün script'ler kurulunca bir kez; başka nesnelerin hazır olduğu yer), `onUpdate(dt)` (her kare), `onFixedUpdate(dt)` (her sabit fizik adımından önce, saniyede 60 kez; kuvvet ve hız için, kare hızından bağımsız), `onLateUpdate(dt)` (bütün güncellemelerden ve animasyondan sonra, kameradan önce), `onEnable`/`onDisable` (nesne açılınca/kapanınca), `onDestroy`.
- **Ayarlar (`properties`)**: bildirilen değişkenler Inspector'daki Script kartında kaydırıcı, onay kutusu, renk ya da yazı olarak görünür. Değer nesneye özel kaydedilir ve `onCreate`'ten önce konur; oynarken kart canlı değeri gösterir, değişiklik hemen uygulanır.
- **Çarpışma**: `onCollision(fn)` / `onCollisionEnd(fn)` bu nesnenin fizik gövdesi bir şeye çarpınca ya da bir Tetik alanına girince çağrılır. İki **kinematik** gövde (ör. CharacterBody'li oyuncu ve kinematik düşman) birbirine çarpmaz ve temas olayı üretmez (Box2D kuralı); böyle bir temas için birinde tetik (sensör) çarpıştırıcı kullanın ya da `overlaps(diger)` ile sınayın.
- **Nesne üretme**: `spawn("prefabs/mermi.prefab.json", konum)` prefab'dan nesne kurar; fizik gövdesi hemen hazırdır (`setVelocityOf(mermi, {600, 0})`).
- **Patlama**: `spawnBurst(konum, 24, renk, stil)` tek seferlik parçacık patlaması kurar, bitince kendini siler. `BurstStyle` karışımı (`BlendMode::Add`: karanlıkta parlayan kıvılcım), ışıktan etkilenmemeyi, yerçekimini, katmanı, her yöne saçılmayı (`radial`) ve parçacık görselini belirler. Editörde tasarlanmış bir yayıcı da patlatılabilir: `spawnBurst("prefabs/kivilcim.prefab.json", konum)`.
- **Silme**: `destroy()` ve `destroy(diger)` nesneyi kare sonunda siler; çağrıdan sonraki satırlar güvenlidir.
- **Tween**: `tween().moveBy({0, 40}, 0.3f)`, `scaleTo`, `rotateTo`, `colorTo`, `fadeTo`, `shake` ve her canlandırılabilir özellik için `propertyTo`. Özellik adları AnimationPlayer'ın **İz ekle** listesindekilerle aynıdır:
  ```cpp
  tween(fener).propertyTo("light.energy", 0.f, 1.5f);                 // ışık söner
  tween(yazi).ease(Tween::Ease::OutQuad).propertyTo("ui.color", glm::vec4(1, 1, 1, 0), 0.4f);
  tween(kamera).propertyTo("camera.zoom", 1.6f, 0.8f);                // ayrıca camera.followOffset
  tween(muzik).delay(2.f).propertyTo("audio.volume", 0.f, 3.f);
  ```
  Diğer adlar: `ui.position`, `ui.size`, `ui.value`, `light.color`, `light.radius`, `sprite.color`, `text.color`, `line.width`, `shader:<uniform>`... Nesnede özellik yoksa tween uyarıyla biter.
- **Nesne başına tek script**: ikinci bir davranış (ör. yükselme + öldürücü temas) bir çocuk nesneye konur. Script'i olan nesnede **Bileşen ekle > Script (çocuk nesneye)** çocuğu kurar ve seçer. Çocuk ebeveyniyle birlikte hareket eder, script'i `parent()` ile ebeveynine, ebeveyn de `findChild("ad")` ile çocuğuna ulaşır. İki script `scriptOf<T>` ya da olaylarla konuşur.
- **Başka nesnenin script'i**: `scriptOf<OyuncuScript>(diger)` ya da `scriptOf<KapiScript>("Kapi2")` o nesnenin script'ini verir; değişkenleri ve işlevleri doğrudan kullanılır (`if (auto* o = scriptOf<OyuncuScript>(diger)) o->hasarAl(1);`). Script henüz başlamadıysa (sahnenin ilk karesi) o anda başlatılır. Tür uymuyorsa ya da nesne yoksa `nullptr` döner. İşaretçiyi saklamak yerine her seferinde sorun: nesne silinince ve hot reload'da geçersiz olur. Gevşek bağlantı için olaylar (`emit`/`on<Olay>`) da kullanılabilir.
- **Fare**: `mouseWorldPosition()` imlecin oyun dünyasındaki yeri.
- **Ekran**: `isOnScreen(pay)` nesne kameranın gördüğü alanda mı (sprite boyutu dahil; ekrandan çıkan mermiyi silmek: `if (!isOnScreen(64.f)) destroy();`), `worldToScreen(nokta)` dünya noktasının ekrandaki yeri (0..1, sol alt köken; düşmanın üstünde can çubuğu).
- **Arka plan işi (çoklu iş parçacığı)**: `runInBackground(iş, bitti)` ağır bir hesabı (prosedürel harita, büyük kayıt dosyası) ana döngüyü dondurmadan ayrı bir iş parçacığında çalıştırır; `bitti` sonucu bir sonraki karede ana iş parçacığında alır (sahneye orada dokunulur; işin içinde sahneye ve script'in üyelerine dokunulmaz, girdiler değer olarak yakalanır). `GameData` değerleri işin içinden de okunup yazılabilir; `GameData::save` ve `load` ana iş parçacığında çağrılır. Script silinirse `bitti` çağrılmaz. Örnek: `runInBackground([w, h] { return labirentUret(w, h); }, [this](std::vector<int> harita) { kur(harita); });`. Motorun kendisi de çok çekirdek kullanır: fizik çözücüsü, ışık başına gölge haritaları ve aynı karede yol isteyen ajanların yol aramaları iş havuzunda paralel çalışır.
- Script'in kurduğu dinleyiciler (`onClick`, `onCollision`, `on<Olay>`) ve zamanlayıcılar (`after`, `every`) script silinince kendiliğinden kalkar.
- Hız ve itme (`setVelocity`, `velocity`, `applyImpulse`) piksel/sn'dir. 4.1'den önce oluşturulan projeler metre/sn ile çalışmaya devam eder; **Ayarlar > Fizik katmanları > Script hız birimi**'nden değiştirilebilir.

Son satırdaki ikinci değer scriptin **editörde görünen adıdır**. Sahne dosyaları da scriptleri bu adla saklar, bu yüzden bir scripti yayınladıktan sonra adını değiştirmek eski sahnelerdeki bağlantıyı koparır.

### Anında yeniden yükleme (hot reload)

Editörü kapatmanız gerekmez. Bir script dosyasını kaydettiğinizde, ister editörün kod editöründe ister VS Code gibi harici bir editörde, editör yalnız değişen dosyaları birkaç saniyede derler ve çalışan editöre yükler (Unreal'daki Live Coding gibi):

- Durum çubuğunda **SCRIPT DERLENİYOR** rozeti görünür; bitince yeni kod yüklenir. Yeni eklenen script Inspector'daki listeye kendiliğinden gelir.
- Oyun oynanırken kaydederseniz oyun yeni kodla baştan başlar.
- Derleme hatası olursa eski kod çalışmaya devam eder. Hatalar proje köküne göre yazılır (`Scripts/Dusman.cpp:12:5: error: ...`) ve Konsol'a düşer; **SCRIPT HATASI** rozetine tıklayınca Konsol açılır.
- Elle derlemek için **Dosya > Script'leri yeniden derle** ya da `Ctrl/⌘+R`.
- Derleme artımlıdır: yalnız kaynağı ya da include ettiği bir başlığı değişen dosyalar yeniden derlenir, dosyalar paralel derlenir.

Derleyici olarak macOS'ta Xcode Komut Satırı Araçları'nın `clang++`'ı, Windows'ta Visual Studio Build Tools'un `cl.exe`'si kullanılır; ikisi de kendiliğinden bulunur.

**Harici IDE (VS Code, CLion):** Editör her derlemede gerçek derleme komutlarını projenin `.crowengine/compile_commands.json` dosyasına yazar. Proje kökünde `.clangd` yoksa bu veritabanını gösteren bir tane oluşturur; varsa ona dokunmaz. Böylece VS Code'un clangd eklentisinde ya da CLion'da tamamlama ve hata işaretleri editördeki derlemeyle aynı olur. Komut satırından derlemek için: `CrowEngine --build-scripts <proje>`.

Bir nesneye script bağlamak için Inspector'da **Bileşen ekle > Script** deyip listeden adı seçin.

`Script` tabanı hareket, girdi eylemleri, gruplar, zamanlayıcılar, tween'ler, fizik sorguları, tetik alanları (`overlaps`), sahne geçişleri, kamera ve ses için kısayollar sunar; tamamı [Engine/Gameplay/Script.h](../Engine/Gameplay/Script.h) başlığında belgelidir.

### Sahnenin kare sırası ve kendi sistemleriniz

Sahne her karede sistemlerini sırayla çalıştırır: durum etiketleri → kalıcı nesnelerin geri konması → arayüz → script başlatma → zincir kurulumu → yol takipçileri → fizik (her sabit adımdan önce `onFixedUpdate`) → zincir çizgileri → parallax → script güncelleme (ilk karede önce `onReady`) → yol bulma → animasyon ağacı → sprite animasyonu → parçacıklar → ses kaynakları → zamanlayıcılar → tween'ler → AnimationPlayer → animasyon ağacı karışımı → `onLateUpdate` → kamera → silme kuyruğu. Oyun bu sıraya kendi sistemini ekleyebilir; her sistemin süresi editörün **Profiler** panelinde (oynarken) görünür:

```cpp
void onCreate() override {
    // Fizikten hemen sonra, bütün düşmanlara rüzgâr uygula.
    world().systems().insertAfter("physics", "ruzgar", [](Scene& s, float dt) {
        s.forEachInGroup("dusman", [&](Entity e) { /* ... */ });
    });
}
```

## Sahne ağacı (ebeveyn ve çocuk nesneler)

Bir nesne başka bir nesnenin çocuğu olabilir. Çocuğun konumu, açısı ve ölçeği **ebeveynine göredir**: ebeveyn hareket ettiğinde, döndüğünde ya da büyüdüğünde çocuklar da onunla gider. Oyuncunun elindeki silah, bir aracın tekerlekleri ya da oyuncuyu izleyen kamera için kullanılır.

- **Editörde:** Hiyerarşi'de bir satırı başka bir satırın üstüne sürükleyince onun çocuğu olur. Satırın üst ya da alt kenarına bırakınca kardeş olarak sıralanır. Listenin boş alanına bırakınca köke taşınır. Nesne sahnede yerinde kalır. Sağ tık menüsünde **Alt nesne ekle** ve **Ebeveynden ayır** vardır. Inspector'daki Dönüşüm kartı değerlerin hangi ebeveyne göre olduğunu yazar.
- **Silme ve çoğaltma** bütün alt ağaçla birlikte yapılır. Sahne dosyasında çocuklar ebeveynin içinde `"Children"` dizisi olarak saklanır; eski sahneler olduğu gibi açılır.
- **Fizik:** Dinamik gövdeler fizikle hareket eder, ebeveynlerini izlemez. Sabit ve kinematik gövdeler ebeveynleriyle birlikte taşınır; oyuncuya bağlı bir tetik alanı böyle yapılır. Tilemap'in ürettiği çarpıştırıcılar haritanın çocuklarıdır.
- **Script'ten:**

```cpp
Entity kilic = createChild("Kılıç");        // bu nesnenin çocuğu olarak oluştur
Entity kalkan = findChild("Kalkan");        // doğrudan çocuklar arasında ada göre
for (Entity cocuk : children()) { ... }
parent();                                   // ebeveyn (yoksa geçersiz Entity)
setParent(digerNesne);                      // başka bir nesneye bağla (dünyada yerinde kalır)
setParent(Entity{});                        // köke taşı

position();          // ebeveyne göre konum
globalPosition();    // dünyadaki konum
setGlobalPosition({ 100.f, 200.f });
```

`distanceTo`, `directionTo`, `moveToward`, `raycast` ve `overlapCircle` dünya konumlarıyla çalışır. Motor tarafında aynı işlemler `Engine/Scene/Hierarchy.h` içindedir (`Hierarchy::setParent`, `Hierarchy::world`...).

### Etkin, görünür ve duraklatma

Her nesne kapatılabilir ya da gizlenebilir. İkisi de alt ağaca geçer: kapalı ebeveynin çocukları da kapalıdır.
- **Kapalı:** çizilmez, script'i güncellenmez (henüz başlamadıysa açılınca başlar), fizik gövdesi devre dışıdır; animasyon, parçacık, yol bulma, tween ve zamanlayıcıları bekler. Inspector'da adın solundaki kutu, script'ten `setEnabled(false)`. Script'in `onDisable()` / `onEnable()` işlevleri çağrılır.
- **Gizli:** yalnız çizilmez, çalışmaya devam eder. Inspector'da ve hiyerarşi satırında göz düğmesi, script'ten `setVisible(false)`. Gizli nesne sahnede tıklanarak seçilmez (hiyerarşiden seçilir).
- **Duraklatma ve işleme modu**: `pauseGame()` fiziği durdurur ve nesneleri dondurur. Inspector'daki **İşleme** seçimi kimin çalışacağını belirler:
  - *Duraklatılabilir* (varsayılan): durur.
  - *Her zaman*: çalışır.
  - *Yalnız duraklatılınca*: yalnız duraklatmada çalışır; duraklatma menüsü için.
  - *Kapalı*: hiç işlemez ama görünür.
  - *Miras*: ebeveyninkini kullanır.

  Arayüz girdisi duraklatmada da çalışır. Böylece ayrı bir sahne açmadan duraklatma menüsü yapılır:

```cpp
if (action("pause").pressed()) { pauseGame(!isGamePaused()); setVisible(find("DuraklatMenu"), isGamePaused()); }
// DuraklatMenu nesnesinin İşleme modu: "Her zaman" (ya da "Yalnız duraklatılınca")
```

## Prefab'lar (iç içe sahneler)

Bir nesneyi (çocuklarıyla birlikte) prefab olarak kaydedip başka sahnelere **bağlı örnek** olarak koyabilirsiniz. Prefab'ı değiştirdiğinizde bütün örnekler bir sonraki yüklemede güncellenir.

- **Kaydetmek:** Nesneyi seçin, **Kaydet ▾ > Seçiliyi prefab olarak kaydet** (ya da sahnede sağ tık > Prefab olarak kaydet). Nesne `<ad>.prefab.json` olarak kaydedilir ve kendisi de o prefab'ın örneğine döner.
- **Sahneye koymak:** Proje panelinden prefab'ı sahneye sürükleyin ya da sağ tık > **Sahneye örnekle**.
- **Düzenlemek:** Proje panelinde prefab'a çift tıklayın ya da örneğin Inspector kartında **Prefab'ı aç**. Prefab tek köklü bir sahne olarak açılır; kaydedince bütün örnekler güncellenir.
- **Örnekte değişen ne?** Hiyerarşide örnek tek bir düğümdür; prefab'dan gelen iç nesneler gizlidir, sahnede onlara tıklamak örneğin kökünü seçer. Örneğin adı, dönüşümü ve grupları değişebilir; örneğe sonradan eklenen çocuklar da korunur.
- **Geçersiz kılma:** Örneğin kökündeki bileşenler Inspector'da yalnız o örnek için değiştirilebilir, eklenip kaldırılabilir. Örneğin her plakanın açtığı kapı farklı olabilir. Sahneye prefab'dan yalnız fark yazılır; bileşenin içinde de yalnız değişen alanlar yazılır. Prefab düzenlenince örnekte değiştirilmemiş alanlar yine güncellenir.
- Inspector'daki prefab kutusu bu örnekte değişen bileşenleri listeler. Çipe tıklamak o bileşeni, **Tümünü prefab'a döndür** hepsini prefab'daki haline döndürür. İç nesneler prefab açılarak düzenlenir.
- **Bağlantıyı koparmak:** Inspector'da **Bağlantıyı kopar**. Örnek sıradan nesnelere döner ve içi düzenlenebilir hâle gelir, ama prefab'daki değişiklikler artık gelmez. İç içe prefab'lar örnek olarak kalır.
- Prefab başka prefab'lar içerebilir. Kendini içeren bir prefab sonsuz döngüye girmez; kaynağı silinmiş bir örnek sahneyi bozmaz, yer tutucu olarak referansını korur.

Sahne dosyasında örnek yalnız bir referanstır:

```json
{ "Tag": { "name": "Plaka2" }, "Transform": { "position": [120, -120, 0], "rotation": [0, 0, 0], "scale": [1, 1, 1] },
  "Prefab": { "source": "plaka.prefab.json",
              "overrides": { "Script": { "properties": { "kapi": "Kapi2" } } },
              "removed": [ "AudioSource" ] } }
```

`overrides` ve `removed` isteğe bağlıdır. Prefab'dan bir bileşen sonradan silinirse ve örnek o bileşenin yalnız bazı alanlarını değiştirmişse, sahne yine açılır; o fark uyarıyla atlanır.

## Karo haritaları ve otomatik karo

Hiyerarşi başlığındaki **+ > Tilemap** (ya da sahnede sağ tık **Buraya ekle**) bir karo haritası ekler. Karo seti görselini Inspector'daki **Karo seti** alanına sürükleyin ve sütun × satır sayısını girin. Nesnenin konumu haritanın sol üst köşesidir; satır 0 en üsttedir. **Çarpışma üret** açıkken oyun başlarken dolu hücrelerden az sayıda birleşik statik çarpıştırıcı üretilir. **Gölge düşürür** açıkken dolu karoların dış kenarları ışığı keser.

**Tile Paleti** (Görünüm menüsü; Inspector'ın yanında sekme olur) seçili haritayı boyar. Başlıktaki fırça simgesi boyamayı açıp kapatır (bir karo ya da araç seçmek de açar); kapalıyken sahnede seçim ve taşıma çalışır. **⋯** menüsü harita boyutunu (içerik korunur) ve **Haritayı temizle**'yi içerir.

- **Araçlar** tek şeritte simgelerle:
  - **Fırça** sürükledikçe boyar.
  - **Çizgi** ve **Dikdörtgen** sürükleyip bırakınca uygulanır.
  - **Dolgu**, tıklanan hücreyle aynı karoyu taşıyan bitişik alanı doldurur.
- Sahnede imlecin altında etkilenecek hücreler gösterilir. **Shift** ya da şeridin yanındaki **Silgi** siler, önizleme kırmızıya döner. Bir sürükleme tek geri alma adımıdır.
- Fırça ve çizgi için kalınlık 1–4 hücredir (şeridin yanındaki kaydırıcı).

### Otomatik karo (terrain)

Bir terrain, komşuluğa göre hangi karonun konacağını bilir. Zemin boyandığında kenar, köşe ve iç karolar kendiliğinden seçilir; silinen hücrenin komşuları da düzelir.

- **Kenar 16:** dört komşuya bakar ve 16 karo ister. Basit kenar setleri içindir.
- **Blob 47:** köşeleri de sayar ve 47 karo ister. Bir köşe ancak iki yanındaki kenar da doluysa sayılır.
- Bir maskeye birden çok karo verilirse çeşit olarak kullanılır. Çeşit hücrenin konumundan seçilir; yeniden boyamada değişmez.
- Eksik maske en yakın tanımlı karoya düşer: Blob'da önce köşesiz hali, sonra dolu karo.

**Tile Paleti > Terrain > + Terrain** yeni bir terrain oluşturur. Kenar 16 seti sıralıysa (maske *m* → seçili karo + *m*) tek tıkla dolar; değilse yuvalara tek tek karo atanır. Paletteki terrain düğmesi fırçayı o terrain'e çevirir; araçların hepsi terrain ile de çalışır.

Terrain'ler karo görselinin yanındaki dosyada durur ve o görseli kullanan bütün haritalarda geçerlidir (`art/tiles.png` → `art/tiles.tileset.json`):

```json
{ "format": 1, "terrains": [ { "name": "Kaya", "mode": "sides",
    "tiles": { "0": [1], "1": [2], "15": [17, 18, 19] },
    "extraFull": [33, 34] } ] }
```

Maske bitleri şöyledir: kuzey 1, doğu 2, güney 4, batı 8. Blob'da kuzey 1, kuzeydoğu 2, doğu 4, güneydoğu 8, güney 16, güneybatı 32, batı 64, kuzeybatı 128. `extraFull` isteğe bağlıdır ve elle konan dolu karoları listeler (ör. derinlikte koyu iç dolgu). Bu karolar komşulukta terrain sayılır ve dolu kaldıkça korunur, ama boyama onları seçmez. `outsideIsTerrain: false` harita kenarını boşluk sayar; kenara dayanan zemin de kenar karosu alır.

Script'ten boyamak da aynı işlevlerle yapılır. Çizim değişikliği kendiliğinden görür; çarpıştırıcılar `TilemapRenderer::rebuildColliders` ile yeniden üretilir:

```cpp
#include <Engine.h>

struct KazmaScript : Script {
    void onUpdate(float) override {
        if (!Input::isActionPressed("kaz")) return;
        Entity zemin = find("Zemin");
        auto& harita = zemin.getComponent<TilemapComponent>();
        const glm::vec2 kose = Hierarchy::world(reg(), zemin.getHandle()).position;
        const glm::ivec2 hucre = harita.cellAt(kose, globalPosition() + glm::vec2(0.f, -40.f));
        if (const Autotile::Terrain* kaya = Autotile::tilesetFor(harita.tilesetPath).find("Kaya")) {
            Autotile::erase(harita, hucre.x, hucre.y, *kaya);   // komşular kendiliğinden düzelir
            TilemapRenderer::rebuildColliders(world(), zemin.getHandle());
        }
    }
};
CROWENGINE_REGISTER_SCRIPT(KazmaScript, "KazmaScript");
```

Diğer işlevler `Scene/Autotile.h`'tadır:
- `paint` / `erase`: tek hücre.
- `paintRect` / `eraseRect`: dikdörtgen.
- `lineCells`, `floodRegion`: araç bölgeleri.
- `paintCells` / `eraseCells`: hücre listesi.
- `refresh`: terrain değiştikten sonra bütün haritayı yeniden seçer.

### Karo ayarları

Paletten bir karo seçilince altında **Karo ayarları** açılır. Ayarlar terrain'lerle aynı `.tileset.json` dosyasına yazılır ve o karo setini kullanan bütün haritalarda geçerlidir:

- **Çarpışma:** *Dolu* (varsayılan), *Yok* (içinden geçilir: çimen, süs), *Tek yönlü platform* (yalnız üstten basılır, alttan zıplanıp geçilir), *Üst yarı*, *Alt yarı*, *Rampa* (sağa ya da sola yükselen üçgen). Dolu karolar yine birleşik az sayıda çarpıştırıcıya iner; tek yönlü ve yarım karolar satır boyunca birleşir. Yol bulma çarpışması olmayan ve tek yönlü karoları engel saymaz.
- **Gölge düşürür:** kapalı karolar haritanın gölgesine girmez.
- **Animasyon karesi:** karo ve karo setinde sağındaki karolar verilen hızda sırayla oynar (su, lav, meşale). Haritaya yalnız ilk karo konur; editörde de oynar.
- **Özellikler:** script'lerin okuduğu serbest ad = değer çiftleri (`tur = lav`, `hasar = 2`).

Palette ayarı olan karolar küçük işaretlerle görünür: sol altta çarpışma şekli, sağ altta animasyon, sağ üstte özellik noktası.

```cpp
// Oyuncunun ayağının altındaki karo (yukarıdaki KazmaScript gibi hücre bulunur):
Entity zemin = find("Zemin");
const auto& harita = zemin.getComponent<TilemapComponent>();
const glm::vec2 kose = Hierarchy::world(reg(), zemin.getHandle()).position;
const glm::ivec2 hucre = harita.cellAt(kose, globalPosition() + glm::vec2(0.f, -20.f));
if (Autotile::tileProperty(harita, hucre.x, hucre.y, "tur") == "lav") reloadScene();
can -= Autotile::tileNumber(harita, hucre.x, hucre.y, "hasar");
```

Tiled'dan aktarılan haritalarda karo setindeki karo animasyonları ve özellikleri bu ayarlara aktarılır; Tiled'da `shape` (`oneway`, `none`, `slopeRight`...) ve `shadow` özellikleri karo ayarı olarak okunur.

## Çizim sırası ve ışık katmanları

- Sprite, çokgen ve çizgilerin **Katman**ı (0–15) çizim sırasıdır; aynı katmanda sahne ağacı sırası geçerlidir.
- **Y sıralı katmanlar** (*Sahne → Görüntü*): işaretli katmanlarda aşağıdaki (y'si küçük) nesne önde çizilir; kuşbakışı oyunda karakter ağacın önünden ve arkasından geçer. Sprite'ın *Sıralama noktası* (ör. ayaklar için −boy/2) bu noktayı kaydırır.
- **Işığın katmanları**: Işık 2D'nin *Aydınlattığı katmanlar* alanı; yalnız işaretli katmanlar o ışıktan etkilenir (ör. fener uzak arka planı aydınlatmasın).
- **Tuval katmanı** (*Bileşen ekle → Görünüm → Tuval Katmanı*): nesnenin altındaki sprite, çokgen, çizgi ve metinler kameradan bağımsız, ekranın piksel uzayında (sol alt köken) ve nesnenin kendi konum/açı/ölçeğiyle çizilir: HUD'da canlı sprite'lar, ekrana yapışık ön plan, sinematik bantlar. Dünyanın ve ekran efektlerinin üstünde, arayüzün altındadır; *Sıra* birden çok katmanı dizer, *Kamerayla kay* içeriği dünyada tutar ama yine üstte çizer. Işıktan etkilenmez. Editörde içerik dünya kökenine yerleşmiş görünür.
- Ekranda aynı anda en çok **32 ışık** etkilidir; daha fazlası varsa görüş merkezine en yakın 32'si seçilir.

## Alt görüntü: mini harita, ayna, ekran

- **Alt Görüntü** (*Bileşen ekle → Görünüm → Alt Görüntü*): sahneyi ana çizimden önce kendi dokusuna çizer. *Kamera* boşsa nesnenin konumundan *Yakınlık* ile bakar (oyuncunun çocuğu yapılırsa onu izler); bir kameranın adı seçilirse o kameranın gözünden. *Güncelleme*: her kare, bir kez (script'te `refresh()` ile yeniden) ya da kapalı. Arka plan sahnenin rengi, saydam ya da seçilen renk; istenirse ekran efektleri ve arayüz de çizilir.
- Dokuyu göstermek için bir sprite'ın, çokgenin, arayüz resminin ya da materyal dokusunun görseline `viewport:<nesnenin adı>` yazılır (ör. `viewport:Mini Harita`). Inspector kartı yolu ve canlı önizlemeyi gösterir; sahnede görüntünün baktığı bölge çerçeveyle çizilir.
- **Mini harita** (*Ekle → Efekt ve harita → Mini harita*): geniş bakan bir alt görüntü + sağ üst köşede çerçeveli ekranı.
- Kendi dokusunu gösteren bir çizim kendi görüntüsünde saydam görünür (geri besleme olmaz); bir görüntünün içinde görünen başka görüntü bir önceki karesiyle görünür. Parçacıklar ve tilemap `viewport:` dokusu kullanamaz.

## Yollar ve hareketli platformlar

- **Yol** (*Bileşen ekle → Davranış → Yol*): nesneye göre noktalardan geçen bir rota. *Kapalı* son noktayı ilkine bağlar (tur atan devriye), *Yumuşak* noktalardan geçen bir eğri çizer. Editörde sahnede çizilir ve noktaları sahnede düzenlenir (aşağıda). **Bezier tutamaçları** her noktanın giriş/çıkış yönünü verir: noktayı Alt+sürükleyince tutamaç çıkar, sağ tık *Yumuşat* komşulara göre tutamaç koyar, *Köşe yap* kaldırır. Seçili noktanın iki tutamacı sürüklenir; biri döndürülünce öteki aynı doğrultuda kalır, Alt basılıyken bağımsız döner. Inspector'daki *Tutamaçlar* düğmeleri hepsini yumuşatır ya da kaldırır. Yumuşak bir yola tutamaç eklemek şeklini değiştirmez.
- **Sahnede nokta düzenleme:** Yol, Çokgen 2D, Çokgen çarpıştırıcı, Kenar çarpıştırıcı, Çizgi 2D ve Işık engelleyici seçilince noktaları sahnede kare tutamaçlarla görünür. Noktayı sürükleyin (ızgaraya kenetleme açıksa ona oturur); eğriye ya da kenara çift tıklamak oraya nokta ekler (Bezier yolda eğri bozulmaz); sağ tık menüsü ya da Delete seçili noktayı siler.
- **Yol Takipçisi** (*Davranış → Yol Takipçisi*): yol nesnesinin çocuğu olan nesne o yolda ilerler. *Yol* alanına bir yol nesnesinin adı yazılırsa ebeveyn gerekmez. *Hız* > 0 iken kendisi yürür; *Sonda*: başa dön, gidip gel ya da dur. *Yöne dön* nesneyi gidiş yönüne çevirir; *Kayma* yol boyunca ve yola dik kaydırır. Editörde takipçinin oyunda duracağı yer küçük bir baklavayla gösterilir.
- Hız 0 iken ilerlemeyi script ya da animasyon sürer (`path.progress` izi):

```cpp
auto& f = getComponent<PathFollow2DComponent>();
f.progress += 50.f * dt;                          // px; f.length yolun uzunluğu
if (f.finished) { f.progress = 0.f; f.finished = false; }   // Dur modunda baştan
```

- **Hareketli platform** (*Ekle → Fizik → Hareketli platform*): yol + yolda gidip gelen kinematik platform. Takipçiler fizikten önce yerleştiği için kinematik gövde hız kazanır ve üstündeki oyuncuyu ya da kutuyu taşır.

## Kamera

Oyun **Ana kamera** işaretli kameradan görünür. Kameranın yakınlaştırması, konumu ve açısı Inspector'dan ayarlanır.
- **Takip et:** bir nesnenin adı ya da grubu; kamera script'siz izler. **Takip kayması** ve **Yumuşaklık** (saniye, kare hızından bağımsız) ayarlanır.
- **Öne bakma:** hedefin gittiği yönde ilerisi gösterilir (px; x ve y ayrı). Hedef **Bakış hızı**'na varınca tam değere ulaşır; hız hedefin hareketinden ölçülür, hedef nasıl hareket ederse etsin çalışır.
- **Ölü bölge:** hedef kamera merkezinden bu yarı boyut içinde kaldıkça kamera kımıldamaz. Zıplamada ekran sallanmaz, dışına çıkınca kamera kenarından çekilir. Editörde kamera çerçevesinin içinde gösterilir.
- **Sınırlar:** kameranın gördüğü alan seviyenin dikdörtgeninin dışına taşmaz.
- Script'ten `shakeCamera(guc, sure)` kamerayı sarsar; `tween(kamera).propertyTo("camera.zoom", ...)` yakınlaşır.

### Ekran ölçekleme

*Ayarlar → Görüntü*'deki genişlik × yükseklik oyunun **taban çözünürlüğüdür**: arayüz bu boyuta göre tasarlanır, oyun penceresi bu boyutta açılır. Pencere farklı boyuttayken ne olacağını **Ekran ölçekleme** kartı belirler:

| Kip | Ne olur | Ne zaman |
|---|---|---|
| Kapalı | Kamera pencereyi doğrudan izler; pencere büyüyünce dünyanın daha çoğu görünür | Bu ayardan önceki projeler (varsayılan) |
| Tuval | Dünya ve arayüz pencereye ölçeklenir, pencerenin kendi çözünürlüğünde keskin çizilir | Çizim ya da yüksek çözünürlüklü görseller |
| Görüntü alanı | Oyun taban çözünürlükte çizilir, sonra en yakın komşuyla büyütülür | Pixel-art (ör. 320×180 taban) |

- **En-boy oranı:** *Koru* (artan yer siyah bant), *Genişlet* (uzun kenarda daha çok dünya görünür), *Ger* (pencereye gerilir).
- **Tam sayı ölçek:** yalnız 2×, 3×… büyütür; her oyun pikseli eşit boyda kalır.
- **Piksele oturt:** kamera ekran pikseline yuvarlanır; yavaş kayan sahne titremez.
- **Açılış penceresi:** küçük bir tabanı (320×180) büyük pencerede açmak için (0 = taban).

Kart, 1440×900'lük bir pencerede oyunun nereye oturacağını ve ne kadar dünya görüneceğini gösterir. Editörün Oynat görüntüsü ve Oyun önizlemesi de aynı kuralla çizilir; fare tıklamaları ve `mouseWorldPosition()` bantları hesaba katar.

## Fizik

Fizik Box2D v3 ile çalışır (1 metre = 32 piksel; editörde ve script'lerde her şey piksel cinsindendir). Bir nesneye **Fizik Gövdesi** (sabit, dinamik ya da kinematik) ve bir ya da daha çok çarpıştırıcı eklenir:

| Çarpıştırıcı | Kullanım |
|---|---|
| Kutu | Sandık, duvar, platform |
| Daire | Top, para, mermi |
| Kapsül | Karakterler: karo kenarlarına ve basamaklara takılmadan kayar |
| Çokgen | Herhangi bir kapalı şekil; içbükey çokgen kendiliğinden üçgenlere bölünür. Çokgen görseli olan nesnede "Çokgen görseli kopyala" ile tek tıkla |
| Kenar | Kalınlıksız çizgi: arazi, eğimli zemin, seviye sınırı; açık ya da kapalı. Çizgi görseli varsa "Çizgi görseli kopyala" |

**Tek yönlü platform:** kutu, çokgen ve kenar çarpıştırıcılarında *Tek yönlü platform* işaretlenirse platform yalnız üstten çarpışır: alttan zıplayan geçer, üstüne düşen durur. Platform döndürülmüşse "üst" onun yukarı yönüdür.

**Çarpışma katmanları:** her çarpıştırıcının bir katmanı ve çarpıştığı katmanlar vardır (Oyuncu, Düşman, Zemin, Mermi…). İki şekil ancak birbirinin listesindeyse çarpışır: mermi düşmana çarpar ama oyuncudan geçer.

**Fizik interpolasyonu:** Fizik saniyede 60 sabit adım atar. 120/144 Hz ekranda dinamik gövdeler çizimde son iki adımın arasında gösterilir; hareket akıcıdır, takılma görünmez. Oyun kodu her zaman gerçek fizik konumunu görür. Kamera takibi çizilen konumu izler. Ayarlar > Fizik'ten kapatılabilir.

**Eklemler:** *Eklem* bileşeni bu nesnenin gövdesini başka bir gövdeye (*Bağlı nesne*: adı ya da grubu) ya da boş bırakılırsa dünyaya bağlar:

| Tür | Ne yapar | Örnek |
|---|---|---|
| Menteşe | Bağlantı noktası etrafında döner; açı sınırı ve motor | Kapı, sarkaç, dönen engel |
| Yay | Dinlenme boyuna doğru çeker; sertlik (Hz) ve sönüm | Amortisör, lastik, zıplama tahtası |
| İp | En çok "boy" kadar uzaklaşabilir, gevşeyebilir | Avize, sallanan ip, zincir köprü |
| Ray | Yalnız bir eksen boyunca kayar; sınır ve motor | Asansör, piston, kayan kapı |
| Kaynak | İki gövde birlikte hareket eder | Birleşik parçalar |
| Tekerlek | Eksen boyunca yaylı süspansiyon ve dönme motoru | Araç tekerleği |

Sınırlar ve motor, bu nesnenin bağlı olduğu gövdeye göre hareketini anlatır: tekerlek araca göre döner, asansör dünyaya göre kayar. Eklemler F1 görünümünde pembe çizgiyle gösterilir.

**Zincir / ip köprü:** **Bileşen ekle > Fizik > Zincir / İp köprü** tek nesneden ip köprü, zincir ya da sarkan ip kurar.
- Nesnenin konumu başlangıç, **Bitiş** bitiş noktasıdır (nesneye göre).
- Oyun başlarken halkalar (dinamik gövdeler) nesnenin çocukları olarak kurulur ve menteşe eklemleriyle birbirine bağlanır.
- **Gevşeklik** sarkmayı verir: 0 gergin, 0,3 belirgin sarkık.
- Uçlar dünyaya sabitlenir ya da adı yazılan bir nesneye bağlanır; hareketli platformdaki ip onunla gider. Bitiş **Serbest** de olabilir (sallanan ip).
- Her halkaya **Halka görseli** (ör. tahta) gerilir ya da **Halka prefab'ı** kurulur. **Çizgi** halkalar boyunca ip çizer.
- Editörde halkalar sahneye yazılmaz; görüntü alanında planlanan halkalar ve uçlar gösterilir.

**Karakter gövdesi:** oyuncu ve düşmanlar gibi kodla yürütülen nesneler için. *Ekle > Karakter* hazır bir karakter (kapsül, kinematik gövde, Karakter Gövdesi) oluşturur. Script hızı ayarlar ve `moveAndSlide(dt)` çağırır; karakter duvarda durur, yokuş çıkar, yokuş inerken zeminden kopmaz, eğimde durunca kaymaz, tavana çarpınca zıplaması kesilir, tek yönlü platformlara alttan zıplayıp üstüne konar, hareketli platformla birlikte gider ve dinamik nesneleri iter. Yerçekimi havadayken kendiliğinden uygulanır (*Yerçekimi çarpanı* 0 ise kuşbakışı oyun).

```cpp
void onUpdate(float dt) override {
    setVelocityX(axis("sol", "sag") * 220.f);
    if (isOnFloor() && action("zipla").pressed()) setVelocityY(520.f);
    moveAndSlide(dt);
    if (isOnWall(+1)) { /* sağdaki duvara değiyor */ }
}
```

**Sorgular:** script'ten `raycast(yön, uzunluk)`, `overlapCircle(yarıçap)`, `isOnFloor()`, `isOnWall(yön)` ve `velocity()` / `setVelocity()` / `applyImpulse()` kullanılır.

## 3D ve 2.5D oyunlar

Aynı sahnede 2D ve 3D birlikte bulunabilir. 3D'de 1 birim = 1 metre, +Y yukarıdır; bir nesnenin önü yerel -Z yönüdür (kamera ve ışık oraya bakar). Açılar derecedir, önce X, sonra Y, sonra Z uygulanır.

**Başlamak için:** *Dosya > Yeni sahne...* penceresinde *3D dünya* (kamera, gölgeli güneş, zemin, düşen bir fizik küpü) ya da *2.5D* (eğik ortografik kamera ve kameraya dönen sprite). Hazır oynanabilir örnekler: Proje Yöneticisi'nde **Kristal Vadisi (3D örnek)** ve **Fener Mahzeni (2.5D örnek)**. Kristal Vadisi'nin içindeki **Vitrin** sahnesi (`Vitrin.json`, Proje panelinden açılır) 3D çizimin bütün özelliklerini bir arada gösterir: akşam güneşi ve sisli havada hacimsel ışık, ıslak zeminde ekran yansımaları, krom küreler, bloom'lu fenerler ve kristaller, 42 ışık (kümelenmiş aydınlatma), TAA ve otomatik pozlama. Ayarları sahnenin *3D ortam* kartından tek tek kapatıp farkı görebilirsin. **Doğa** sahnesi (`Doga.json`) sabah güneşinde göl kıyısı, çiçekli çayır, ormanlı tepeler ve karlı dağlardır; arazi, ağaç, kaya, çalı ve ot modellerini `tools/make_nature_scene.py` prosedürel üretir (`python3 tools/make_nature_scene.py templates/kristal3d`; aynı tohumla aynı dosyalar).

**3D görünüm:** sahne görünümünün araç çubuğundaki *2D / 3D* menüsünden açılır (3D nesnesi olan sahne kendiliğinden 3D açılır).

| İşlem | Nasıl |
|---|---|
| Etrafında dön | Orta tuş ya da Alt + sol tuş sürükle |
| Kaydır | Shift + orta tuş |
| Yaklaş / uzaklaş | Tekerlek |
| Serbest bakış | Sağ tuş basılıyken fareyle bak |
| Seçili nesneye odaklan | F |
| Taşı / döndür / ölçekle | Araç çubuğu ya da W / E / R; tutamaçlar ızgaraya oturur (mıknatıs) |

Model dosyası (`.gltf`, `.glb`, `.obj`) Proje panelinden görünüme sürüklenince farenin altındaki yüzeye konur.

**3D nesneler (Ekle > 3D):**
- **Mesh:** ilkel şekil (küp, küre, düzlem, silindir, kapsül, koni, simit) ya da model dosyası. Malzeme PBR'dir: renk ve doku, metaliklik, pürüzlülük, normal haritası, ışıma, saydamlık (opak, kesik, karışım, toplama).
- **Kamera 3D:** perspektif ya da ortografik. *Takip* alanına bir nesnenin adı yazılırsa kamera onu belirtilen uzaklıktan ve yumuşaklıkla izler, istenirse ona bakar.
- **Işık 3D:** güneş (bütün sahne aynı yönden), nokta ve spot ışık. Güneşlerden en çok 16'sı, nokta ve spot ışıklardan görüş alanındaki en çok 128'i çizilir (kameraya yakın olanlar önce). Her piksel yalnız kendine yetişen ışıkları hesaplar (kümelenmiş aydınlatma): menzili küçük çok sayıda ışık ucuzdur, her yeri kaplayan büyük ışıklar pahalıdır. *Gölge düşürür* her türde çalışır: ilk gölgeli güneşin kendi gölge haritası vardır; nokta ışık altı yüzlü (her yöne), spot ışık tek yüzlü gölge çizer ve hepsi 16 karoluk bir atlası paylaşır (nokta ışık 6, spot 1 karo; kameraya yakın ışıklar önce). *Taşıyanı yok say*: elde taşınan fener (oyuncunun alt nesnesi) taşıyan nesnenin gölgesini düşürmez, çevredekileri düşürür.
- **Sprite 3D:** sprite'ı 3D dünyaya koyar; kameraya tam ya da yalnız dik eksende döner. 2.5D karakter, ağaç, ikon için.
- **Parçacık 3D:** ateş, duman, kıvılcım, toz. Sıklık, ömür, çıkış şekli (nokta, küre, kutu), yön ve saçılma, hız, yerçekimi, sönüm, baş/son boyut ve renk, görsel (boşsa yumuşak nokta). *Karışım: Toplama* üst üste bindikçe parlar (ateş, büyü), *Saydam* arkadan öne sıralanır (duman). *Dünyada kalır* kapalıyken parçacıklar yayıcıyla taşınır (meşale alevi). Hazırları: *Ekle > 3D > Efekt > Ateş 3D / Duman 3D*. Script'ten `setEmitting(false)` yaymayı durdurur, `burstParticles(40)` anında 40 parçacık çıkarır.
- **3D ortam** (Sahne ayarları): gök renkleri, **panorama** resmi (eşdikdörtgen 2:1; dönüş ve parlaklık) ya da **Fiziksel gök** (aşağıda), ortam ışığı, sis, ton eşleme ve pozlama, gölge çözünürlüğü ve uzaklığı, *Gölge kademeleri* (1–4: yakındaki gölgeler kendi harita karosunda keskin), *Gölge kenarı* (Keskin / Yumuşak / Çok yumuşak), *Nokta/spot gölgesi* (Kapalı / 1024 / 2048 / 4096), *Ortam gölgesi* (köşe, kıvrım ve temas noktalarında dolaylı ışık azalır; *Gölge erimi* metre, *Koyuluk* 1 = fiziksel), *Kenar yumuşatma* (Kapalı / FXAA / TAA: FXAA tek karede kenarları yumuşatır, ucuzdur ama ince ayrıntı titrer; TAA kareleri biriktirir, durağan görüntü çok daha pürüzsüz olur, hareket eden nesneler izlenir; 3D'yi HDR çizer, 1080p'de FXAA'dan ~1 ms fazla sürer), **Ekran yansımaları** (parlak ve metalik yüzeylerde ekranda görünen nesneler yansır: cilalı zemin, su birikintisi, metal; ekranda olmayan yansımaz, orada gök/ortam yansıması kalır. *Yansıma uzaklığı* ışının en uzun yolu (metre), *Yüzey kalınlığı* ışının arkasından geçtiği yüzeyin kalınlık payı (büyüdükçe ince nesnelerin yansıması kopmaz, çok büyükse cisimlerin arkası yansıyabilir), *En pürüzlü yüzey* yansımanın söndüğü pürüzlülük. Yansıma önceki kareden gelir; en iyi sonuç TAA ile. 3D'yi HDR ve derinlik ön geçişiyle çizer; maliyet yansıtan piksel sayısıyla artar, bütün ekran cilalıysa 1080p'de ~6 ms), 3D dünyanın 2D katmanlar arasındaki yeri. Sis açıkken **Hacimsel ışık**: sis güneşin ışığını da saçar; cisimlerin gölgesi havada karanlık kalır, aradan sızan ışık huzme olarak görünür (orman, pencere, sütunlar). Huzmeler için güneşin gölgesi açık olmalı; gölgesiz güneşte yalnız parıltı olur. *Huzme gücü* 1 fizikseldir; *Yönlülük* büyüdükçe ışık ileri saçılır ve güneşe doğru bakınca huzmeler parlar (sis ve pus için 0,5–0,8); *Huzme uzaklığı* kameradan bu uzaklığa kadar saçılımı hesaplar (gölge uzaklığının ötesinde huzme yok, yalnız parıltı). 3D'yi HDR çizer; 1080p'de yaklaşık 1–1,3 ms sürer. **Otomatik pozlama** (göz uyumu): görüntünün ortalama parlaklığı orta griye çekilir; karanlıktan aydınlığa geçince göz gibi yavaşça uyum sağlar. *En karanlıkta* / *En aydınlıkta* pozlamanın gidebileceği aralıktır (EV; 1 EV = iki kat parlaklık), *Pozlama telafisi* sonuca eklenir (artı daha aydınlık), *Uyum hızı* büyüdükçe uyum çabuklaşır; *Pozlama* çarpanı ayrıca uygulanır. Editörün sahne görünümü oyun görünümünden ayrı uyum sağlar. **Bloom**: parlak yerlerden çevreye taşan ışık; eşiksizdir (ışık ne kadar parlaksa halesi o kadar güçlü), yayan malzemeler ve güneş diski belirgin parlar. *Bloom gücü* (0,05 hafif; 0,1 üstü belirgin) ve *Yayılım* (büyüdükçe hale geniş ve yumuşak). İkisi de 3D'yi HDR çizer (ton eşleme sona taşınır); editörün ızgarası ve gizmo'ları bundan etkilenmez. **Gökten ışık** açıkken (arka plan Gök olmalı) ortam ışığı görünen gökten gelir: yukarı bakan yüzler gökün, aşağı bakanlar yerin rengini alır; parlak ve metal yüzeyler gökü yansıtır (pürüzsüz yüzey ayna gibi, pürüzlü yüzey bulanık).
- **Fiziksel gök** (3D ortam → arka plan Gökyüzü): gök, ilk güneşin (yönlü ışık) yüksekliğine göre atmosferin saçtığı ışıktan hesaplanır — öğlen derin mavi, ufuk beyazımsı, gün batımında turuncu, gece karanlık. Güneşi döndürmek günün saatini değiştirir: güneş ışığı da atmosferden geçerek renk alır (alçakta turuncu, ufkun altında söner), sis göğün rengini alır. Gökün parlaklığı güneşin şiddetiyle orantılıdır; *Parlaklık* (1 = fiziksel) ve *Pozlama* ile ayarlanır. *Pus*: havadaki toz/nem (1 açık hava; arttıkça gök beyazlaşır, güneşin çevresi parlar). *Yer*: ufkun altındaki zeminin rengi. Işığın rengini beyaza yakın tutun (turuncu ışık + atmosfer iki kez renklendirir). Alacakaranlık ve gece fiziksel olarak çok koyudur: **Otomatik pozlama**yı açın (göz karanlığa uyar; *En karanlıkta* sınırına kadar) ya da *Pozlama*yı artırın, ışık ekleyin.

**3D fizik** Jolt Physics ile çalışır; 2D fizikle aynı sabit adımda (saniyede 60) ilerler ve aynı çarpışma katmanlarını kullanır.

| Bileşen | Ne yapar |
|---|---|
| Fizik Gövdesi 3D | Sabit, dinamik (yerçekimi ve çarpışmayla) ya da kinematik (Transform'unu kod ya da animasyon sürer, üstündekini taşır). Kütle, yerçekimi çarpanı, dirençler, eksen kilidi, hızlı nesne |
| Çarpıştırıcı 3D | Kutu, küre, kapsül, silindir, dışbükey kabuk ya da mesh yüzeyi (yalnız sabit nesnede; hareket edende dışbükey kabuğa döner). *Tetik* işaretlenirse içinden geçilir, yalnız giriş/çıkış algılanır. Gövdesiz çarpıştırıcı sabit engeldir (zemin, duvar) |
| Karakter Gövdesi 3D | Kodla yürütülen oyuncu ve düşman: duvar boyunca kayar, *Basamak yüksekliği*ne kadar basamak çıkar, *En dik zemin* açısına kadar yokuşta durur, asansörde taşınır, dinamik nesneleri iter |
| Eklem 3D | Nesnenin gövdesini başka bir gövdeye (*Bağlı nesne*: adı ya da grubu) ya da boşsa dünyaya bağlar. **Menteşe** (kapı, tekerlek), **Bilye** (sarkaç; *Sınır* açıkken koni), **Ray** (asansör, çekmece), **Kaynak**, **Yay**, **İp**. Menteşe ve rayda açı/konum sınırı ve motor; *Kopma kuvveti* aşılınca eklem kopar |

Eklemin sıfırı kurulduğu andaki duruştur: menteşenin açısı ve rayın konumu oradan ölçülür, sınırlar da ona göredir (kapı için *Alt / üst* = 0° / 100°). Bağlantı noktası ve eksen nesneye göredir; 1 m genişliğinde bir kapının sol kenarı için nokta (-0,5; 0; 0), eksen (0; 1; 0). Yay ve ipin öbür ucu dünyaya bağlıyken bağlantı noktasından *Öbür uç* kadar ötededir: (0; 2; 0) nesneyi 2 m yukarıdan sarkıtır. Bağlı iki gövde varsayılan olarak birbirine çarpmaz (*Birbirine çarpsın*). Script'ten `jointPosition3D()` menteşenin açısını ya da rayın konumunu, `isJointBroken3D()` kopup kopmadığını verir.

Çarpıştırıcı eklenince nesnenin mesh'ine (ya da 3D sprite'ına) uyar; sonradan *Mesh'e uydur* ile yeniden uydurulur. Bir gövdenin alt nesnelerindeki gövdesiz çarpıştırıcılar o gövdenin parçası olur (birleşik şekil). Seçili nesnenin çarpıştırıcıları görünümde çizgi kafesle gösterilir; F1 hepsini gösterir (yeşil hareketli, mavi sabit, sarı tetik). 3D yerçekimi *Sahne ayarları > Fizik*'tedir.

```cpp
// Üçüncü şahıs yürüyüş (nesnede Karakter Gövdesi 3D)
void onUpdate(float dt) override {
    auto& k = get<CharacterBody3DComponent>();
    const glm::vec2 yon = Input::vector();            // WASD / oklar / çubuk
    k.velocity.x = yon.x * 6.f;
    k.velocity.z = -yon.y * 6.f;                      // ileri = -Z
    if (isOnFloor3D() && Input::isActionPressed("jump")) k.velocity.y = 6.5f;
    moveAndSlide3D(dt);
}
```

**3D script yardımcıları:** `position3D` / `setPosition3D`, `rotate3D`, `translate3D`, `moveLocal`, `forward()`, `lookAt`, `distance3D`, `moveToward3D`, `camera3D()`, `shakeCamera3D`, `mouseOnPlane` (farenin zemindeki yeri), `worldToScreen3D` (can çubuğu için), `meshRaycast3D` / `mousePick3D` (görünen mesh'lere), `playSound3D` (uzaklıkla sönen ses). Konumsal **Ses Kaynağı** bileşeni 3D nesnede (ya da 2D kamerası olmayan sahnede) uzaklıkları metreyle ölçer ve 3D kameraya göre kısılır; 3D görünüme sürüklenen ses dosyası böyle bir kaynak kurar. Fizik: `velocity3D` / `setVelocity3D`, `applyForce3D`, `applyImpulse3D`, `applyTorque3D`, `raycast3D` ve `mouseRaycast3D` (çarpıştırıcılara, katman maskesiyle), `overlapSphere3D`, `spawn3D`. Temaslar 2D'deki gibi `onCollision` / `onCollisionEnd` ile gelir. Tam liste: [API.md](API.md).

**2.5D:** 3D dünyada Sprite 3D'ler ve ortografik (ya da perspektif) bir kamera. Karakter sprite'ı dikey eksende kameraya döner, ayakları *Merkez kayması* ile zemine oturur; 3D ışıklardan etkilenir ve gölge düşürebilir. 2D arayüz (HUD) her zaman 3D dünyanın üstündedir.

**İskelet animasyonu:** iskeletli ve animasyonlu bir glTF modeli (`.gltf` / `.glb`; Blender'dan "glTF 2.0" ile dışa aktarılır) Mesh olarak eklenir. Mesh kartı modeldeki animasyon ve kemik sayısını gösterir; *Animasyonlarını oynat* düğmesi **Model Animasyonu** bileşenini ekler (animasyonlu model görünüme sürüklenince kendiliğinden eklenir).

| Model Animasyonu alanı | Ne yapar |
|---|---|
| Klip | Oynatılan animasyon (listede süresiyle) |
| Başlangıçta oynat / Döngü | Oyun başlayınca oynar; döngüsüz klip son karede durur ve `onAnimationFinished3D` çağrılır |
| Hız | 1 normal, 2 iki kat, eksi değer geriye |
| Geçiş süresi | Klip değişince eskisinden yenisine bu sürede yumuşak geçiş (sn) |

Oyun durmuşken kartın *Önizle* düğmesi klibi görünümde oynatır, *Zaman* çubuğuyla kare kare gezilir. **Kemiğe Bağla** bileşeni, modelin bir alt nesnesini seçilen kemiğe bağlar: kılıç ele, şapka başa. Nesne, Model Animasyonu'lu modelin doğrudan alt nesnesi olmalıdır; Transform'u her kare kemiğe eşitlenir, bu yüzden kılıcın eldeki yeri ve açısı onun alt nesnesinde ayarlanır. **Animasyon Ağacı** 3D klipleri de sürer: durumun klibi 3D klip adı olur, geçiş süresi yumuşak geçiş, 1D karışım (ör. yürü ↔ koş hıza göre) iki klibi harmanlar.

```cpp
// Hıza göre klip (oyuncunun altında Model Animasyonu'lu bir robot var)
const float hiz = glm::length(glm::vec2(k.velocity.x, k.velocity.z));
if (!isOnFloor3D())   playAnimation3D("Zıpla", 0.1f);
else if (hiz > 3.5f)  playAnimation3D("Koş");
else if (hiz > 0.3f)  playAnimation3D("Yürü");
else                  playAnimation3D("Bekle", 0.25f);   // 0,25 sn'de geçer
```

Oynayan klip yeniden istenirse baştan başlamaz (`playAnimation3D(ad, geçiş, true)` baştan başlatır). Diğerleri: `stopAnimation3D`, `currentAnimation3D`, `isAnimationFinished3D`, `animationTime3D` / `animationLength3D`, `setAnimationSpeed3D`, `setAnimationLoop3D`, `animations3D` (klip adları), `boneMatrix3D` / `bonePosition3D` (kemiğin dünyadaki yeri). Model ekran kartında giydirilir (karede yalnız kemik matrisleri gönderilir); 128'den çok kemikli modeller işlemcide giydirilir.

**Örnek: Fener Mahzeni (2.5D).** Taş mahzen 1 m'lik küplerden, karakterler kameraya dönen piksel sprite'lardan (Sprite 3D, dikey eksen) yapılmıştır; kamera oyuncuyu sabit açıyla (12, 12, 12) uzaklıktan ortografik izler. Yürüme kameraya göredir: kameranın yatay ileri ve sağ yönü alınır, W hep ekranın yukarısına götürür; sprite, hareketin kameranın sağ yönüyle çarpımına göre yatay çevrilir. Meşaleler nokta ışıktır (yakılınca açılır, titrer ve alevinden korlar yükselir: *Kor* adlı Parçacık 3D), gölgeler yanan meşalenin 3 m'lik çevresine giremez. Oyuncunun feneri gölge düşürür; *Taşıyanı yok say* açık olduğundan oyuncunun kendi sprite'ı gölge yapmaz. Script'ler `Scripts/` altında kısa ve açıklamalıdır; kendi 2.5D oyununa başlamak için iyi bir kalıptır.

## Yol bulma

Düşmanların ve NPC'lerin engellerin etrafından hedefe gitmesi için A* yol bulma:

- **Izgara kendiliğinden kurulur:** statik fizik şekilleri (tetikler ve tek yönlü platformlar hariç) ve dolu tilemap hücreleri (karo ayarında çarpışması olanlar) engeldir. Ayarlar **Sahne → Yol bulma**'dadır: hücre boyu, ajan yarıçapı (yollar engellerden en az bu kadar uzak geçer) ve çapraz yürüyüş (köşe kesmeden). Bulunan yol, görüş hattı açık ara noktalar atlanarak düzleştirilir.
- **Yol Bulma Ajanı** bileşeni nesneyi hedefe kendisi yürütür. *Takip et* alanına bir nesnenin adı yazılırsa (ör. `Oyuncu`) onu kovalar; yol aralıklarla tazelenir. Nesnede Karakter Gövdesi varsa ajan onu `moveAndSlide` ile yürütür (platform karakterinde yalnız yatay; kuşbakışında her yöne).
- **Kaçınma** (ajanda): öteki ajanlara çarpmadan onları dolanarak yürür (örneklemeli RVO; karşılaşmada sağdan geçer). Kalabalık, sürü, kuşbakışı düşmanlar için; yerçekimli platform karakterinde kullanılmaz.
- **Yol Bulma Engeli** bileşeni (fizik gerekmez): nesnenin kapladığı dikdörtgen ya da daire ızgarada kapanır. Engel hareket edince yalnız eski ve yeni hücreleri yenilenir; yolu kesilen ajan kendiliğinden yeniden yol arar, açılan yol da kullanılır (itilen sandık, açılıp kapanan kapı). Seçili engelin alanı sahnede görünür.
- F1 görünümünde ajanların kalan yolları camgöbeği çizgiyle, ızgaranın kapalı hücreleri soluk kırmızıyla gösterilir.

```cpp
navigateTo(find("Sandik"));                      // ajanı bir nesneye ya da noktaya yönlendir
if (navigationFinished()) { /* vardı ya da ulaşılamıyor */ }
std::vector<glm::vec2> yol = findPath(hedef);    // yalnız yolu hesapla
refreshNavigation();                             // kapı açıldı: ızgarayı yeniden kur
```

Elle kurulan nokta ağları (yol ağı, duraklar, kilitli kapılar) için `Navigation::Graph`: `addPoint`, `connect`, `setDisabled`, `findPath`.

## Girdi: tuş atama ve dokunmatik

- **Oyun içi tuş atama**: tuş ayarı ekranında `Input::pressedBinding` oyuncunun bu karede bastığı tuşu, kol düğmesini ya da çubuk yönünü verir; `InputMap::rebind` eyleme atar. Aynı tuş başka eylemdeyse oradan kaldırılır (bir tuş iki işi yapmaz); klavye ve kol bağlamaları ayrı yuvalardır.

```cpp
bool bekliyor = false;   // "Zıpla" düğmesine basınca true (bir sonraki karede dinle)
void onUpdate(float) override {
    InputMap::Binding b;
    if (bekliyor && Input::pressedBinding(b)) {
        InputMap::rebind("jump", b);
        setUIText("Zipla Tusu", InputMap::describeAction("jump"));
        bekliyor = false;
    }
}
// "Varsayılanlar" düğmesi: InputMap::resetToDefaults();
```

- Oyuncunun değiştirdiği tuşlar **kendiliğinden saklanır**: kayıt klasöründeki `player.input.json` yalnız oyunun bağlamalarından farklı eylemleri tutar ve bir sonraki açılışta uygulanır; varsayılanlara dönülünce silinir. Projenin `input.json`'u değişmez.
- **Dokunmatik ekran**: `Input::touchCount()`, `Input::touch(i)` (kimlik, pencere noktası, hareket, değdi/kalktı) ve `Input::getGameTouch(i)` (oyun görünümünde 0..1). İlk parmak fare olarak da gelir, arayüz düğmeleri dokunmayla çalışır. Dizüstü dokunmatik yüzeyi (trackpad) parmak sayılmaz.
- **Ekran düğmeleri**: Düğme'nin *Girdi eylemi* alanı seçilirse fare ya da herhangi bir parmak üstündeyken o eylem basılı sayılır; birden çok parmak birden çok düğmeye aynı anda basar (sol/sağ + zıpla). Script'te `Input::setVirtualAction("jump", 1.f)`.

## Arayüz (UI): menüler, HUD, ayar ekranları

Arayüz nesneleri **Ekle → Arayüz** menüsündedir: hazır **Menü** (başlık ve üç düğme), Panel, Düğme, Etiket, Resim, İlerleme çubuğu, Kaydırıcı, Onay kutusu, Dikey kutu ve Yatay kutu. Bir panel ya da kutu seçiliyken eklenen arayüz nesnesi onun içine konur. **Yeni Sahne → Menü ekranı** da bu menüyle başlar.

- **Yerleşim:** her arayüz nesnesi ebeveyninin (en üstte ekranın) kutusuna **çapa + kayma** ile tutunur. Inspector'daki **Hazır konum** onu bir köşeye, kenara, ortaya ya da tam ekrana yerleştirir; pencere büyüse de orada kalır. Arayüz oyunun çözünürlüğünde (project.json → game.width × height) tasarlanır ve ekrana en-boy oranı korunarak ölçeklenir. Yazılar o ölçekteki piksel boyutunda çizildiği için keskin kalır.
- **Kapsayıcı:** içine konanları kendisi dizer: dikey kutu, yatay kutu, ızgara (sütun sayısı), ortala, kenar boşluğu. Aralık ve iç boşluk ayarlanır. Çocukların boyutu içeriklerinden (yazı, *En küçük boyut*) gelir; **Genişle** işaretli olan artan yeri paylaşır.
- **Görünüm:** panel ve düğme durumları (normal, üzerinde, basılı, devre dışı) için renk, çerçeve, yuvarlak köşe ya da 9 dilimli resim seçilir. Yazılar çeviri anahtarı olabilir.
- **Etkileşim:** fare (editörün Oynat görüntüsünde de), klavye ve gamepad. Ok tuşları ve Enter/A odaktaki kontrolü kullanır; **Açılınca odaklan** işaretli düğme menü açılınca odağı alır. Odak oyun tuşlarına kendiliğinden geçmez: HUD'daki bir düğme zıplama tuşuyla basılmaz. Üstteki panel (Fare: Yakala) altındakilere ve oyuna tıklama geçirmez.
- **Sahnede:** arayüz nesneleri tıklanıp seçilir ve sürüklenerek taşınır. Kapsayıcının içindekileri kapsayıcı yerleştirir.
- **Kaydırma kutusu** (*Ekle → Arayüz → Kaydırma kutusu*): kutudan uzun içerik (liste, ayar sayfası, günlük) kaydırılır; dışı kırpılır ve tıklanmaz. Fare tekerleği (Shift ile yatay), çubuğu sürükleme ve klavye/gamepad odağı kaydırır. Script'te `scrollUI("Liste", {0, 200})`, `uiScroll("Liste")`, `scrollUIToEnd("Günlük")`.
- **Metin kutusu** (*Ekle → Arayüz → Metin kutusu*): oyuncunun yazdığı tek satır (isim, sohbet, parola). Tıklayınca ya da odaktayken Enter ile yazılır; Enter gönderir, Esc bırakır (ikisi de odağı bırakır). Yazarken klavye oyunun eylemlerine gitmez; bittiğinde basılı kalan tuş da (Enter) eyleme sızmaz. Çince/Japonca/Korece giriş pencereleri (IME) çalışır; ⌘/Ctrl+V yapıştırır. *Parola* harfleri • gösterir, *En çok harf* sınır koyar. Seçim (Shift+ok) yoktur.
  ```cpp
  onTextSubmitted("Sohbet", [this](const std::string& yazi) { mesajGonder(yazi); setUIText("Sohbet", ""); });
  if (!isTypingText() && Input::isKeyHeld(SDLK_e)) etkiles();   // ham tuşlar için
  std::string ad = uiText("Ad");
  ```
- **Açılır liste** (*Ekle → Arayüz → Açılır liste*): satır başına bir seçenek; liste kutunun altında (sığmazsa üstünde) açılır, her şeyin üstünde çizilir. Fare ya da ok tuşları + Enter seçer, Esc ya da dışarı tıklamak kapatır. `onItemSelected("Zorluk", [](int sira, const std::string& yazi) { ... })`, `uiSelected("Zorluk")`, `setUISelected("Zorluk", 2)`.
- **Sekmeler** (*Ekle → Arayüz → Sekmeler*): nesnenin arayüz çocuklarının her biri bir sayfadır, sekme başlığı çocuğun adıdır; yalnız seçili sayfa görünür. Sekmeye tıklamak ya da odaktayken sol/sağ değiştirir. `onTabChanged("Ayarlar", [](int sayfa) { ... })`.
- **Tema** (*Bileşen ekle → Arayüz Teması*): bir `.theme.json` dosyası; eklendiği nesneye ve bütün alt arayüz nesnelerine uygulanır (yazı tipi, punto, yazı rengi, vurgu, panel, düğme durumları, kutu renkleri). Kontrolün kendisinde değiştirilmiş alanlar temayı ezer, varsayılanda kalanlar temadan gelir. *Yeni tema dosyası* düğmesi varsayılan görünümle bir dosya oluşturur; temel alanlar Inspector'dan düzenlenir ve dosyaya yazılır (oyun da değişikliği hemen görür). Ayarlar ekranının kök paneline tema vermek bütün menüyü tek yerden boyar.
- **İpucu:** her arayüz nesnesinin *İpucu* alanı; fare yarım saniye bekleyince imlecin yanında çıkar (çeviri anahtarı da olabilir).
- **Yazı:** etiket *Satır kaydır* ile kutu genişliğinde alt satırlara geçer, *Kutuya sığdır* ile sığmayan yazı küçülür (kutu yazıya göre büyümez). Metin bileşeninde *Satır genişliği* (px) aynı kaydırmayı dünya ve HUD yazısına verir.
- **Zengin metin** (etiket ve metin bileşeninde *Zengin metin* açılınca): `[color=#ffcc00]altın[/color]` (ya da `red`, `gold`… adları; `#rgb`, `#rrggbbaa`), `[b]kalın[/b]`, `[img]ui/coin.png[/img]` (satır yüksekliğinde simge; dokunun tamamı çizilir). Etiketler iç içe geçebilir; köşeli parantezin kendisi `[[`.
- **Harfler:** yazı tipinde bulunan her harf çizilir: Kiril, Yunan ve CJK gibi alfabeler (yazı tipi içeriyorsa) ilk göründüklerinde atlasa eklenir. Yazı tipinde olmayan harf `?` görünür; o dil için o harfleri içeren bir yazı tipi seçilir. Sağdan sola yazılan ve harf birleştirme gerektiren yazılar (Arapça, İbranice, Hintçe) desteklenmez.

```cpp
void onCreate() override {
    onClick("Başla",   [this] { loadScene("level1.json"); });
    onClick("Ayarlar", [this] { showUI("Ayar Paneli"); });
}
void onUpdate(float) override {
    setUIValue("Can", oyuncuCani);                  // ilerleme çubuğu
    if (buttonPressed("Duraklat")) pushScene("Pause.json");
    AudioEngine::setMasterVolume(uiValue("Ses") / 100.f);   // kaydırıcı
    if (!pointerOverUI() && Input::isMouseButtonPressed(SDL_BUTTON_LEFT)) atesEt();
}
```

`setUIText`, `hideUI`, `focusUI` de vardır. Olaylar `UIButtonPressed`, `UIValueChanged` ve `UIToggled` olarak da dinlenebilir (`on<UIToggled>(...)`).

## GPU parçacıkları

**Bileşen ekle → GPU Parçacıkları** (ya da **Ekle → GPU ateş / yağmur / patlama**) on binlerce parçacığı tek çizimle gösterir: yağmur, kar, büyü, ateş, patlama. Parçacıklar GPU'da kalıcı bir tampondadır. Her birinin konumu, rengi, boyutu ve açısı köşe shader'ında zamandan hesaplanır, yani kare başına CPU işi yoktur. CPU'daki **Parçacık Yayıcı** ise parçacık parçacık simülasyon yapar; yayıcı hareket ederken arkasında iz bırakan duman için o uygundur.

- **Akış:** adet, ömür, *patlama* (0 sürekli, 1 hepsi aynı anda), *tek tur*, *ön ısıtma* (sahne dolu başlar), hız çarpanı.
- **Çıkış:** nokta, daire ya da kutu; yön ± yayılım, hız aralığı, yerçekimi, sönüm.
- **Görünüm:** boyut (başlangıç → bitiş, çeşitlilik), *en-boy* ve *hıza hizala* (yağmur çizgisi, kıvılcım), dönüş, renk geçişi, doku (boşsa yumuşak daire), karışım.
- **Yerel uzay:** parçacıklar yayıcıyla birlikte hareket eder. *Yay* kapanınca yeni parçacık doğmaz, yaşayanlar ömrünü tamamlar.

```cpp
setEmitting(false);       // akışı kes (CPU ve GPU yayıcısı)
restartParticles();       // tek seferlik patlamayı yeniden oynat
```

## Animasyon: kare klipleri, zaman çizelgesi, durum makinesi

### Sprite kareleri (adlı klipler)

Karakter animasyonu için en kısa yol **Bileşen ekle → Animasyon**'dur. Sprite'ın görseli bir kare sayfasıdır. Inspector'da **Sütun × satır** girildikten sonra **+ Klip** ile adlı kare dizileri oluşturulur: "bekle", "kos", "zipla".

- **Kareler:** kartın altındaki ızgaradan seçilir. Tık kareyi ekler ya da çıkarır; **Shift**+tık son kareden tıklanana kadar aralık ekler. Kareler sol üstten başlayarak soldan sağa, satır satır numaralanır; seçilenlerin üstünde oynatma sırası yazar.
- Her klibin kendi hızı ve döngüsü vardır. **Önizleme** klibi Inspector'da oynatır.
- **Başlangıç klibi** sahne açılınca oynar; editörde sahnede onun ilk karesi görünür.
- Klip yoksa bileşen eskisi gibi 0'dan **Kare sayısı**'na kadar oynar.
- **Dilimleyici** (kartın *Dilimleyici...* düğmesi ya da Proje panelinde görsele sağ tık → *Sprite sayfası olarak dilimle...*): sayfayı büyük bir pencerede ızgaraya böler. Izgara *sütun × satır* ya da *kare boyu* ile girilir; **kenar boşluğu** ve **kareler arası aralık** (hazır sprite paketlerinde çoğu zaman 1-2 piksel) desteklenir. *Otomatik bul* kareler arasındaki saydam şeritlerden ızgarayı tahmin eder. Karelere tıklayıp *Seçili kareleri klip yap*, ya da *Her satırı klip yap* (boş kareler atlanır). *Uygula* seçili nesneye yazar; Proje panelinden açıldıysa görselden yeni bir nesne kurar.

```cpp
playFrames("kos");                       // aynı klip oynuyorsa baştan almaz; playFrames("kos", true) alır
playFrames(gorsel, "zipla");             // başka nesnenin (ör. çocuk) klibi
if (currentFrames() == "vurus" && framesFinished()) playFrames("bekle");   // döngüsüz klip bitti
```

### Zaman çizelgesi

Bir nesneye **Bileşen ekle → Animasyon Oynatıcı** eklenince **Animasyon** paneli (Görünüm menüsünde de) zaman çizelgesini açar. Bir nesnede birden çok animasyon olabilir ("yuru", "zipla", "kapi_acil"); her birinin süresi ve döngüsü (yok, döngü, ileri-geri) vardır.

- **Başlık:** animasyon çipi (**ad ▾**) nesnenin animasyonlarını listeler, yenisini ekler ve seçili animasyonu yeniden adlandırır, açılışta çalınacak animasyonu, bitince davranışını (döngü yok, döngü, ileri-geri) seçer ya da siler. Yanındaki **+** iz ekler. Panelin üst satırında önizleme (başa sar, ▶), zaman, **Süre** ve anahtar **Adım**ı durur.
- **İz:** bir özelliği zamanla değiştirir. Hedef nesnenin kendisi ya da altındaki bir çocuktur (ör. `Kol/El`). Konum, açı, ölçek, sprite rengi/karesi/çevirme, metin, ışık, çokgen/çizgi, arayüz (konum, boyut, görünürlük, renk, değer), shader parametreleri, ses düzeyi ve kamera yakınlığı canlandırılabilir.
- **Anahtar:** çift tık o zamana anahtar ekler (değer, nesnenin o anki değeridir). Anahtar sürüklenerek taşınır; sağ tıkla bir sonrakine geçiş eğrisi seçilir (doğrusal, yavaş başla/bitir, yumuşak, atlama, aşıp dön, sekme). Satırdaki **+** çizginin olduğu yere anahtar koyar.
- **Önizleme:** cetvelde sürükleyerek ya da ▶ ile animasyon sahnede oynatılır. Durgunken Inspector'da yapılan değişiklik korunur; + ile anahtara yazılır. Önizleme bitince değerler eski hallerine döner; kaydetme ve geri alma önizlemeyi görmez.
- **Olay izi:** zamanı gelince script'e haber verir (adım sesi, vuruş anı). `ses:dosya.wav` adlı olay sesi kendiliğinden çalar.
- Animasyon, script'lerden sonra uygulanır: aynı özelliği ikisi de değiştirirse animasyon kazanır.

```cpp
playAnimation("zipla");                                  // isAnimationPlaying(), stopAnimation()
onAnimationEvent("vurus", [this] { hasarVer(); });
onAnimationFinished([this](const std::string& ad) { if (ad == "zipla") playAnimation("yuru"); });
```

### Durum makinesi (Animasyon Ağacı)

Karakterin hangi animasyonu oynatacağına script yerine kurallar karar verir. **Bileşen ekle → Görünüm → Animasyon Ağacı** nesnenin animasyonlarından birer durum kurar; **Durum Makinesi** paneli (Inspector'daki düğme ya da Görünüm menüsü) grafiği açar.

- **Durum:** bir animasyon oynatır. Önce Animasyon Oynatıcı'da o adda animasyon aranır, yoksa Sprite Animasyonu'nda o adda klip; yani sprite sayfalı karakterler de kullanır. *Hız* animasyonun hızıdır. Yeşil şeritli durum başlangıçtır.
- **Geçiş:** kutunun sağındaki noktadan başka kutuya sürüklenir. Koşulların hepsi sağlanınca geçer (`hiz > 10`, `yerde değil`); *Bitince geç* kaynak animasyonun bitmesini bekler; *Geçiş süresi* boyunca Animasyon Oynatıcı animasyonları karışarak geçer (sprite klipleri hemen geçer). **Herhangi durum** kutusundan çıkan geçiş her durumdan geçerlidir (ör. düşünce *Zıpla*). Geçişler listedeki sırayla denenir.
- **Parametreler:** *Sayı*, *Bayrak* ve *Tetik*. Tetik bir geçiş kullanınca (ya da kullanılmazsa o karenin sonunda) kendiliğinden kapanır: saldırı gibi tek seferlik istekler içindir.
- **1D karışım:** durum bir sayı parametresine göre noktalar arasında karışır (hız 0 → *yürü*, 300 → *koş*). Animasyon Oynatıcı animasyonları iki komşu nokta arasında ağırlıkla karışır; sprite kliplerinde en yakın nokta oynar.
- Grafikte çift tık yeni durum ekler, boş alanı sürüklemek görünümü kaydırır, tekerlek yakınlaştırır, Delete seçileni siler. Oynarken çalışan durum vurgulanır ve parametreler panelden değiştirilip denenebilir.

```cpp
void onUpdate(float) override {
    setAnimParam("hiz", std::abs(velocity().x));
    setAnimFlag("yerde", isOnFloor());
    if (Input::isActionPressed("saldir")) fireAnimTrigger("saldir");
}
// animState() → "Kos";  travelAnimState("Olum");  onAnimationState([](auto& onceki, auto& yeni) { ... });
```

## Ses

Desteklenen biçimler: **WAV, MP3, FLAC ve OGG Vorbis**. Ses dosyasını sahneye sürüklemek bir *Ses Kaynağı* nesnesi kurar; Inspector'da dosyanın süresi görünür, ▶ ile oyunu başlatmadan dinlenir (açılamayan dosya kırmızı uyarı verir).

- **Ses Kaynağı** bileşeni: *Başta çal* açıksa sahne başlayınca çalar; *Döngü* ortam sesleri içindir. Ses düzeyi her kare uygulanır (animasyonun *Ses düzeyi* izi de çalışır). Nesne silinince sesi de durur.
- **Müzik** sahne ayarlarındadır (*Sahne ayarları → Müzik*); sahne değişince yenisi başlar.
- **Veri yolları** (*Ayarlar → Ses*): her ses bir yoldan geçer — müzik *Müzik*, `playSound` *Efekt*, düğme tıklamaları *Arayüz*, Ses Kaynağı Inspector'da seçilen yol (ör. *Ortam*). Hepsi *Ana* yola akar. Her yolun ses düzeyi, sessiz (M) ve solo (S) düğmesi ve iki efekti var: **alçak geçiren süzgeç** (tizler kesilir: su altı, duvar arkası) ve **yankı** (gecikme + geri besleme: mağara, koridor). Ayarlar `project.json`'un `"audio"` bölümüne yazılır; dışa aktarılan oyun da kullanır. Gerçek oda yankısı (reverb) yoktur: kullanılan miniaudio sürümünde böyle bir düğüm bulunmuyor.
- **Konumsal ses**: Ses Kaynağı'nda *Konumsal* açılınca ses kameraya uzaklığına göre kısılır (*İç yarıçap* içinde tam, *Duyulma uzaklığı*nda sessiz; arada doğrusal) ve ekrandaki yerine göre sağa/sola kayar. Seçili kaynağın iki çemberi sahnede görünür.

```cpp
playSound("ses/ziplama.wav");            // tek seferlik
playSound("ses/adim.ogg", 0.4f);         // ses düzeyiyle (0..1)
playSoundAt("ses/patlama.wav", globalPosition());   // uzaklığa göre kısılır, sağa/sola kayar
playAudio();  stopAudio();  isAudioPlaying();   // bu nesnenin Ses Kaynağı
AudioEngine::playMusic("muzik/tema.ogg", true, 0.6f);

// Oyuncunun ayar menüsü ve oyun içi efektler
AudioEngine::setBusVolume(AudioBus::Music, Settings::getFloat("muzik", 0.8f));
AudioEngine::setBusMuted(AudioBus::SFX, true);
AudioEngine::setBusLowPass(AudioBus::SFX, 700.f);       // su altına girince; 0 kapatır
AudioEngine::setBusEcho(AudioBus::Ambient, 0.3f, 0.4f); // mağarada: gecikme (sn), geri besleme
AudioEngine::playSound("ses/tik.wav", 1.f, AudioBus::UI);
```

Oyun içinde yapılan yol değişiklikleri editörde Durdur'a basınca projedeki ayarlara döner.

## Çeviri (çok dilli oyun)

**Dosya > Çeviri tablosu** ile başlayın. Mevcut tablo yoksa editör `MENU_START` örneğini hazırlar. İlk kayıtta proje kökünde `translations.csv` oluşur. Tablodaki **Oyun dili** projenin dilini değiştirir. Dişli menüsündeki **Editör dili** arayüzü değiştirir.

Metinler proje kökündeki `translations.csv` dosyasından (ya da `translations/` klasöründeki `.csv` dosyalarından) gelir. İlk satır dil kodlarıdır, ilk sütun anahtar. Excel, Numbers ya da Google E-Tablolar'dan CSV olarak kaydedilebilir:

```csv
anahtar,tr,en,de
MENU_START,Başlamak için ENTER'a bas,Press ENTER to start,Drücke ENTER
GOLD,"{0} altın","{0} gold","{0} Gold"
```

- Metin bileşenine anahtar yazılırsa (`MENU_START`) ekranda seçili dildeki karşılığı görünür. Inspector'da *Çeviri* satırı da bunu gösterir. Anahtar olmayan yazı olduğu gibi kalır.
- Dil **Oynat ▾ → Oyun dili** menüsünden seçilir: *Otomatik* oyuncunun sistem dilini kullanır. Dışa aktarılan oyun bu dille açılır; ayar dışa aktarma penceresinde de değişebilir.
- Boş çeviride önce ana dil (`pt_BR` → `pt`), sonra ilk dolu karşılık kullanılır. `#` ile başlayan anahtarlar yorumdur.
- Kök tablo önce, `translations/` altındaki tablolar dosya adı sırasıyla yüklenir. Aynı tabloda yinelenen anahtarlar kaydedilemez. Bozuk bir tablo algılanırsa son geçerli çeviri kümesi korunur.
- Çeviri dosyalarına çift tıklayın. Diğer CSV dosyaları metin düzenleyicisinde açılır. **Çeviri Tablosu** penceresinde
  - Her dil bir sütundur; boş hücreler kırmızımsı görünür ve altta dil başına eksik sayısı yazar.
  - **+ Anahtar** ve **+ Dil** ile ekleyin, satırı × ile silin.
  - Metin olarak açmak için sağ tık > **Metin olarak aç**.

```cpp
yazi.getComponent<TextComponent>().text = tr("GOLD", { std::to_string(altin) });
setLanguage("en");                        // ayarlar menüsü: metinler hemen değişir
Settings::setString("dil", language());   // seçim kendiliğinden saklanır
setLanguage(Settings::getString("dil", "auto"));   // açılışta
```

## Görüntü: malzeme ve ekran efektleri

### Sprite malzemesi

Inspector'da Sprite kartının altında:

- **Karışım:** *Normal* (saydamlık), *Toplama* (ışık, ateş, parıltı — üst üste bindikçe parlar), *Çıkarma* (karartma), *Çarpma* (gölge, renklendirme). Parçacık yayıcıda da vardır; ateş şablonu toplamalı gelir.
- **Filtre:** *Doku* (dokunun kendi ayarı), *Keskin* (pixel-art), *Yumuşak* (büyütünce de pürüzsüz). Tilemap'te *Keskin*, karo kenarına komşu karonun renginin sızmasını da önler.
- **Dokunun kendi ayarı (içe aktarma):** Proje panelinde resme sağ tık > **İçe aktarma**: *Varsayılan*, *Piksel sanatı (keskin)* ya da *Yumuşak*. Seçim resmin yanındaki `resim.png.meta` dosyasına yazılır ve oyunla gider. Bu dosya kalıcı bir kimlik (UUID) de taşır. Doku hemen yeniden yüklenir; *Doku* filtreli bütün sprite'lar onu kullanır. Resim başka bir programda kaydedilince editör onu bir saniye içinde yeniler.
- **Tekrar ve Döşeme:** *Tekrarla* ya da *Aynala* seçilince doku sprite üzerinde Döşeme kadar tekrarlanır (zemin, duvar, kayan arka plan).

Script'ten: `get<SpriteComponent>().blend = BlendMode::Add;`

### Ekran efektleri (Sahne ayarları → Görüntü)

Hiçbir nesne seçili değilken Inspector sahne ayarlarını gösterir. **Görüntü** bölümü sahnenin genel görüntü ayarlarını toplar:

| Ayar | Etki |
|---|---|
| Arka plan | Oyunun ve Oyun panelinin temizlendiği renk |
| Parlama | Eşiği aşan parlak yerler çevresine taşar (bloom); şiddet, eşik, yayılma |
| Renk ayarı | Parlaklık, kontrast, doygunluk, renk tonu |
| Vinyet | Ekran kenarlarını karartır ya da renklendirir |

Bir efekt açıkken sahne HDR (16 bit kayan nokta) bir ara hedefe çizilir. Bu yüzden üst üste binen toplamalı çizimler 1'in üstüne çıkar ve en çok onlar parlar. Parlama, yarım çözünürlükten başlayan 6 kademeli bir dual-Kawase zinciridir; HUD metinleri efektlerden sonra çizilir. Efektler GL, Metal ve Vulkan'da aynı shader'la çalışır; `tools/rhi_parity.sh` üç backend'in çıktısını karşılaştırır. Ayarlar scriptten de değiştirilebilir: `scene->settings().environment.glowIntensity = 2.f;`

### 2D ışıklar ve gölgeler

- **Işık 2D** bileşeni (Ekle → Işık): renk, enerji, yarıçap, zayıflama, yükseklik (normal map açısı), gölge ve gölge yumuşaklığı. Seçili ışığın erişim çemberi sahnede görünür.
- **Ortam ışığı** (Sahne ayarları → Görüntü): ışıksız yerlerin rengi. Beyaz bırakılırsa ve sahnede ışık yoksa aydınlatma tamamen kapalıdır; ek maliyet yoktur.
- **Işık Engelleyici** bileşeni: yerel uzayda bir çokgen (Inspector'da noktalar, "Görsele sığdır"). *Önü aydınlık* açıkken (varsayılan) ışığa bakan yüz aydınlık kalır, gölge nesnenin arkasından başlar. Tilemap'te **Gölge düşürür** dolu karoların dış kenarlarını engelleyici yapar.
- **Normal map** (Sprite): ışıklar yüzeydeki kabartmaları gösterir; sprite dönse ya da aynalansa da doğru yönde.
- **Işıktan etkilenmez** (Sprite, Parçacık): arayüz, ateş ve parlayan nesneler karanlıkta da kendi rengindedir; ateş şablonu böyle gelir.

Aydınlatma ileri (forward) yöntemle batch shader'ında yapılır: her piksel karedeki görünür ışıkları dolaşır (en çok 32; görüş merkezine en yakın olanlar). Gölgeler her ışık için 1024 açılık kutupsal bir gölge haritasından okunur ve 5 örnekle yumuşatılır. Harita CPU'da, ışık başına paralel kurulur ve üç backend'de aynıdır.

### Çokgen, çizgi, 9 dilim ve parallax

- **Çokgen** (Ekle → Çokgen): noktalarla çizilen dolu şekil; içbükey olabilir. Doku verilirse doku kaydırma, ölçek ve açıyla döşenir (arazi, platform).
- **Çizgi** (Ekle → Çizgi): kalınlık, renk geçişi, birleşim (sivri/kesik/yuvarlak), uçlar (yok/kare/yuvarlak), kapalı çizgi, doku germe/döşeme (yol, ip, lazer, kenarlık).
- **9 dilim** (Sprite → 9 dilim): köşeler boyutunu korur, kenarlar ve orta uzar (panel, çerçeve, buton). Kenar payları doku pikseliyle verilir.
- **Parallax** (Bileşen ekle → Parallax): kaydırma oranı (0 ekranda sabit, 1 dünyayla birlikte), tekrar aralığı (sonsuz döşeme, alt ağaç dahil) ve kendiliğinden kayma.
  - **Kayma kökü:** *Kendi konumu* (editörün eklediği yeni katmanlarda varsayılan) kamera nesnenin üstündeyken nesneyi editörde konduğu yerde gösterir. *Dünya kökeni* (eski sahneler) kamera (0,0)'dayken öyle gösterir.
  - Düzenleme görünümünde kayma uygulanmaz, nesneler yazıldıkları yerde durur. Görünüm ▾ > **Parallax önizlemesi** açılınca oyun kamerası görünümün ortasındaymış gibi kayar. Oyun panelinde ve oynarken her zaman uygulanır.

Çokgen ve çizgiler sprite'larla aynı çizim sırasında, genel üçgen (mesh) yoluyla çizilir. Işıklar, karışım modları ve örnekleme bu şekillerde de çalışır.

### Özel shader'lar (.shader)

`.shader` dosyaları sprite, çokgen, çizgi ve tilemap'lerin piksel rengini değiştirir. Proje panelindeki **+** düğmesi → **Shader dosyası** şablonla yeni bir dosya açar; Shader Materyali kartındaki **Yeni shader** düğmesi de aynısını yapar. Nesneye **Bileşen ekle → Shader Materyali** eklenip dosya seçildiğinde, shader'daki `uniform`'lar Inspector'da düzenlenebilir alanlar olarak görünür: kaydırıcı, renk seçici, onay kutusu ve doku alanı.

**Hazır efektler:** Shader Materyali kartındaki **Hazır efekt...** düğmesi bir galeri açar. Galeride gri ton/sepya, vuruş parlaması, hologram, kontur, dalgalanma, rüzgârda sallanma, çözülme, su, lav, kara su, buzlu cam, ısı titremesi ve şok dalgası var.
- Seçilen efekt projenin `shaders/` klasörüne kopyalanır ve materyale bağlanır; sonra istediğiniz gibi düzenleyebilirsiniz. Aynı adlı dosyayı değiştirmişseniz ona dokunulmaz, yeni bir ad (`dalga_2.shader`) kullanılır.
- Gürültü isteyen efektler için döşenebilir bir `shaders/gurultu.png` da üretilir.
- `uniform` satırının sonuna yazılan `//` açıklaması Inspector'da o alanın ipucu olur. **Tümünü varsayılana döndür** bütün değerleri sıfırlar.

```glsl
shader_type canvas_item;
render_mode unshaded, blend_add;          // isteğe bağlı

uniform float hiz : hint_range(0.0, 10.0) = 2.0;
uniform vec4  renk : source_color = vec4(1.0, 0.5, 0.2, 1.0);
uniform sampler2D gurultu : filter_linear, repeat_enable;

void fragment() {
    vec2 uv = UV + vec2(sin(UV.y * 20.0 + TIME * hiz) * 0.01, 0.0);
    COLOR = texture(TEXTURE, uv) * VERTEX_COLOR * renk;
}
```

| Yerleşik | Anlamı |
|---|---|
| `UV`, `COLOR`, `VERTEX_COLOR` | Doku koordinatı; giriş rengi (doku × sprite rengi) ve çıkış; sprite rengi |
| `TEXTURE`, `TEXTURE_PIXEL_SIZE` | Çizimin dokusu (`texture`, `textureLod`, `textureSize`) ve 1 / doku boyutu |
| `TIME`, `WORLD_POSITION` | Saniye (3600'de başa sarar); pikselin dünya konumu |
| `SCREEN_UV`, `SCREEN_PIXEL_SIZE` | Pikselin ekrandaki yeri ve 1 / hedef boyutu |
| `PI`, `TAU`, `E` | Sabitler |

**Köşe aşaması (`vertex()`, isteğe bağlı):** çizimin köşelerini taşır. Sallanan çimen, dalgalanan bayrak ve esneyen nesneler bununla yazılır. `VERTEX` quad'da sprite'ın merkeze göre yerel konumudur (ölçekli, dönüşsüz, Y yukarı; üst kenar `VERTEX.y > 0`). Çokgen ve çizgide ise dünya konumudur. `UV` ve `COLOR` köşede değiştirilirse fragment'a geçer (`VERTEX_COLOR`). `WORLD_POSITION` köşenin dünya konumunu, `TIME` ve uniform'lar ise fragment'takiyle aynı değerleri verir.

```glsl
void vertex() {
    float ust = step(0.0, VERTEX.y);                 // yalnız üst kenar
    VERTEX.x += sin(TIME * 2.0 + WORLD_POSITION.x * 0.02) * 10.0 * ust;
}
```

- **İpuçları:** `source_color`, `hint_range(min, max[, adım])`, `filter_nearest` / `filter_linear`, `repeat_enable` / `repeat_disable`, `hint_default_white` / `black` / `transparent`, `hint_normal`. Bir nesnede en çok 16 değer ve 4 doku kullanılabilir.
- **Ekran okuma:** `uniform sampler2D ekran : hint_screen_texture;` o ana kadar çizilmiş sahnenin kopyasını verir; `texture(ekran, SCREEN_UV)` ile okunur. Buzlu cam, ısı titremesi ve şok dalgası gibi efektler bununla yazılır. Kopya karede ilk kullanımda bir kez alınır.
- **render_mode:** `unshaded` (2D ışıklar uygulanmaz), `blend_mix` / `blend_add` / `blend_sub` / `blend_mul` / `blend_premul_alpha`.
- **Sıcak yükleme:** dosya kaydedilince shader yeniden derlenir ve sahnede hemen görünür. Hatada eski sürüm çizilmeye devam eder; hata kullanıcının dosyasındaki satır numarasıyla ("satır 12: …") Inspector'da ve durum çubuğunda gösterilir.
- **Script'ten:** `entity.getComponent<ShaderMaterialComponent>().setParam("miktar", t);` (`setTexture`, `resetParam`, `setShader` de vardır).

Son Fener şablonunun `shaders/` klasöründe 13 örnek var: dalga, su, çözülme, kontur, vuruş parlaması, gri ton/sepya, hologram, buzlu cam, ısı titremesi, şok dalgası, köşe aşamasıyla sallanma (`salinim.shader`), köşe aşamasında dalgalanan ışıksız lav (`lav.shader`) ve kara su (`kara_su.shader`). İlk on tanesi `ornekler/shader_vitrini.json` sahnesinde yan yana görülebilir; çözülme, vuruş parlaması, ısı titremesi, lav ve kara su oyunun kendisinde kullanılır.

Shader, motorun batch fragment shader'ına eklenen GLSL 450 koduna çevrilir. glslang onu SPIR-V'ye (Vulkan), SPIRV-Cross da GLSL 330'a (OpenGL) ve MSL'ye (Metal) dönüştürür. Böylece üç backend aynı derlenmiş kodu çalıştırır; `tools/rhi_parity.sh` bunu "shader" sahnesiyle karşılaştırır. Aynı shader'ı ve aynı değerleri kullanan nesneler tek draw call'da birleşir. Komut satırında derlemeyi denemek ve üretilen kodu görmek için: `./build/mac-release/CrowEngineShaderc shaders/su.shader --msl` (`--glsl450`, `--glsl330`; sona `--vertex` eklenirse köşe aşaması).

## Sahneler ve sahne geçişleri

Motor hiçbir oyunu tanımaz: bir oyun **sahne dosyaları** (`.json`) ile bunlardaki **script'lerden** oluşur. Oyun, projenin **başlangıç sahnesiyle** açılır; bu sahne proje kökündeki `project.json` dosyasında durur:

```json
{ "startScene": "Menu.json" }
```

Sahneler arasında geçişi script'ler yapar. Yollar proje köküne göredir ve geçiş kare sonunda uygulanır:

```cpp
loadScene("level2.json");        // her şeyi kapat, bu sahneyi aç
loadScene("GameOver.json", 0.8f); // 0.8 sn içinde kararıp açılarak
pushScene("Pause.json");         // üstüne aç: alttaki sahne donar
popScene();                      // üstteki kapanır, alttaki kaldığı yerden sürer
reloadScene();                   // bölümü baştan başlat
quitGame();                      // oyundan çık (editörde yalnız oynatma durur)
```

Üste açılan sahne normalde alttakini örter. Yarı saydam bir duraklatma menüsü ya da envanter için o sahnenin ayarlarında (**Görüntü > Üst katman**) işaret konur. Böylece alttaki sahne donuk olarak görünmeye devam eder. Üst katman sahnenin arka planı ve ekran efektleri çizilmez, ekranı alttaki sahne temizler. Yarı saydam bir arayüz paneli karartma olarak kullanılır. Son Fener'in duraklatma ekranı (`Pause.json`) böyledir.

**Yükleme ekranı:** `loadSceneAsync("Bolum2.json")` sahnenin ve içindeki prefab'ların görsellerini arka planda yükler. Bu sırada oyun akmaya devam eder; hepsi hazır olunca sahne açılır. `loadingProgress()` 0..1 arası ilerlemeyi verir, yükleme yoksa -1 döner. Bir yükleme sahnesi açıp onun script'inde `loadSceneAsync` çağırmak ve ilerleme çubuğunu güncellemek yeterlidir.

Dışa aktarılan oyunda bütün sahne yığını değişince (loadScene) yeni sahnelerin kullanmadığı dokular bellekten bırakılır; geri dönülünce yeniden yüklenir. Bileşenlerde duran dokular korunur. Bir dokunun tanıtıcısını yalnız script değişkeninde sahneler arası taşımak yerine yolunu saklayıp `AssetManager::loadTexture` ile yeniden alın.

Sahne değişince sahnedeki her şey silinir; skor, can gibi değerler **GameData** ile taşınır:

```cpp
GameData::addInt("coins", 1);              // bölümde
int coins = GameData::getInt("coins");     // sonuç ekranında
GameData::setBool("won", true);
```

**Oyun kaydı:** `GameData` deposu diske yazılıp geri okunabilir. Birden çok kayıt yuvası olabilir; yazma tek adımda yapılır, kapanma yarım kayıt bırakmaz.

```cpp
saveGame();                    // "kayit" yuvasına (GameData::save)
saveGame("yuva2");
if (hasSave()) loadGame();     // "Devam et": depo kayıttakiyle değişir
deleteSave("yuva2");
GameData::saveSlots();         // var olan yuvalar; GameData::saveTime(yuva) kaydın zamanı
```

**Kayıt sürümü:** oyun kayıt düzenini değiştirince `GameData::setVersion(2)` der; sürüm kayda yazılır. Eski kayıt yüklenince `GameData::loadedVersion()` küçüktür (sürümsüz eski kayıt 0) ve oyun değerleri çevirir. `GameData::saveVersion(yuva)` yüklemeden okur ("uyumsuz kayıt" uyarısı için).

```cpp
GameData::setVersion(2);
if (GameData::load() && GameData::loadedVersion() < 2)
    GameData::setInt("can", GameData::getInt("hp") * 10);   // 1. sürümde can "hp" idi
```

**Kalıcı nesneler:** *Bileşen ekle → Davranış → Kalıcı (kayda girer)*. Nesnenin konumu (ve seçilen bileşenleri: sprite, script ayarları...) kayda kendiliğinden girer; oyunda yok edilirse kayıtta da yok kalır (toplanan altın, kırılan kutu, açılan sandık). Sahne kapanırken ve `saveGame()` anında yazılır, sahne yeniden açılınca ilk karede (script'ler başlamadan) geri konur. Kayıt yüklendikten sonra sahne açılır: `if (loadGame()) loadScene(GameData::getString("bolum"));`. Kimlik boşsa sahne ağacındaki yoludur ("Sandiklar/Sandik 2"); değerler GameData'da `persist:` ile başlayan anahtarlardadır. `GameData::clear()` (yeni oyun) hepsini sıfırlar. Oyunda sonradan yaratılan (spawn) nesneler kalıcı olamaz.

**Oyuncu ayarları:** Ses düzeyi, dil, tam ekran gibi tercihler `Settings`'te tutulur. Bu depo kayıttan ayrıdır: kayıt yüklemek ayarlara dokunmaz. Kendiliğinden kalıcıdır: değiştirmek yeter, oyun sonraki açılışta aynı değerlerle başlar. Değişiklikler kare sonunda toplu yazılır, bu yüzden kaydırıcı sürüklenirken her kare diske yazılmaz.

```cpp
Settings::setFloat("muzik", deger);                          // ayar menüsünde
AudioEngine::setMusicVolume(Settings::getFloat("muzik", 0.8f));   // açılışta
```

Dışa aktarılan oyunda kayıtlar ve ayarlar oyuncunun kullanıcı klasöründedir (macOS `~/Library/Application Support/CrowEngine/<Oyun>/saves`, Windows `%APPDATA%\CrowEngine\<Oyun>\saves`). Editörde oynarken projenin `.crowengine/saves` klasörüne yazılır; **Oynat ▾ > Oyun kayıtlarını ve ayarlarını sil** onları temizler.

Her sahnenin **yerçekimi** ve **müziği** sahne dosyasında saklanır. Hiçbir nesne seçili değilken Inspector sahnenin kendisini gösterir ve bu ayarlar orada düzenlenir. Müziği boş bir sahne açılınca çalan müzik susar; üste açılan sahneler (duraklatma menüsü gibi) müziğe dokunmaz. Skor, can ve süre gibi arayüz yazıları için metin bileşeninde **Ekrana sabit (HUD)** seçilir; metin kamerayla kaymaz, seçilen ekran köşesine tutunur.

Editörde başlıktaki **sahne adı ▾** listesi (`Ctrl/⌘+O`) projedeki bütün sahneleri gösterir; buradan sahne değiştirilir, sahne farklı kaydedilir ve **başlangıç sahnesi** seçilir. Kaydedilmemiş değişiklik varken sahne değiştirmek "Kaydet ve geç / Kaydetmeden geç / İptal" diye sorar.

**Yeni sahne** (`Ctrl/⌘+N`) bir ad ve dört şablondan birini ister: Boş sahne, Platform (yerçekimi, zemin, fizik kutusu), Kuşbakışı (yerçekimi yok) ve Menü ekranı (başlık ve bilgi yazısı). Sahne hemen proje köküne kaydedilip açılır; projenin ilk sahnesi başlangıç sahnesi olur.

**Örnek oyun (Son Fener)** tamamen bu yolla yazılmıştır: `Menu.json` → `Level1.json` → `Level2.json` → `Level3.json` → `Ending.json`, üstüne `Pause.json`. Kurallar `Scripts/` klasöründedir:

- `PlayerScript`: koşu, değişken zıplama, coyote süresi, zıplama tamponu, duvar kayması, 8 yönlü atılma; can olarak fener.
- `LevelScript`: arayüz göstergeleri, ölüm ve kontrol noktasından dönüş, bölüm sonucu, duraklatma.
- `EnemyScripts`: yol bularak kovalayan ve ışıktan kaçan Gölge, kenarda dönen ve üstüne zıplanınca ezilen böcek.
- `WorldScripts`: diken, yay, düşen platform, basınç plakası ve kapı, ip köprü, yükselen lav, ipucu, Işık Taşı.
- `TorchScript`, `PickupScripts`, `CameraScript`, `MenuScripts` (menü, ayarlar, duraklatma, son ekranı).

Script'ler birbirine sahne olaylarıyla haber verir (`Common.h`: `HurtPlayer`, `CheckpointLit` …). Başka bir oyun yapmak için bu dosyaları ve sahneleri kendi oyununuzunkilerle değiştirmeniz yeterlidir; motor ya da editör kodu değişmez. Tasarım notları ve oyunu yazarken motorda karşılaşılan engellerin listesi `docs/SON_FENER.md`'dedir.

## FPS ve Profiler

Durum çubuğundaki **FPS** göstergesine tıklamak ya da **Görünüm > Profiler** Profiler panelini açar. Profiler; anlık FPS ve kare süresinin yanında 1% Low, P95, draw call, gönderilen quad ve ayıklanan quad değerlerini gösterir. Grafikler son 240 örneği tutar.

Profiler ayrıca şunları gösterir:
- **GPU süresi:** karenin GPU'da ne kadar sürdüğü, zaman damgalarıyla üç arka uçta da (Metal, OpenGL, Vulkan) ölçülür. Kare süresi yüksek ama GPU süresi düşükse darboğaz CPU'dadır.
- **Bellek:** dokuların ve render hedeflerinin (editör görüntüleri, post-process, SubViewport) sayısı ve tahmini GPU belleği.
- **En büyük dokular:** listede yollarıyla ve boyutlarıyla görünür.

Karşılaştırılabilir bir ölçüm için:

1. Release yapı kullanın.
2. Play modunu durdurun.
3. Profiler başlığındaki **⋯** menüsünden **Test sprite'larını kaldır**'ı seçin.
4. Aynı menüden **2.500 sprite** ya da **10.000 sprite** testini başlatın.
5. VSync kapalıyken birkaç saniye bekleyip FPS, kare süresi, 1% Low ve draw call değerlerini birlikte değerlendirin.

VSync varsayılan olarak açıktır. Ham performans ölçümü için uygulamayı aşağıdaki ortam değişkeniyle başlatabilirsiniz:

```bash
CROWENGINE_VSYNC=0 ./CrowEngine
```

```powershell
$env:CROWENGINE_VSYNC="0"
.\CrowEngine.exe
```

Sonuç; donanım, sürücü, seçilen RHI, pencere boyutu ve yapı türüne bağlıdır. Tek bir FPS sayısı yerine Profiler ölçümlerini aynı koşullarda karşılaştırın.

Profiler ayrıca **sahne CPU süresini** (culling + quad üretimi + GPU'ya gönderim) ve batch'in bu karede neden bölündüğünü (quad kapasitesi mi, 16 doku yuvası mı) gösterir.

**3D sahnelerde** aynı mesh'i kullanan opak nesneler (aynı ilkel şekil ya da model parçası, aynı dokular) kendiliğinden kopyalı çizilir: en çok 64'ü tek draw call'dur, renkleri ve materyal değerleri farklı olabilir. Draw call değeri 3D için gerçek çağrıları (gölge + derinlik + ana geçiş) gösterir. Çok sayıda nesne için az sayıda farklı mesh ve doku kullanmak çağrıyı en çok azaltır; saydam ve iskeletli (animasyonlu) nesneler tek tek çizilir. 3D çizimi ölçmek için Release yapıdaki ölçüm aracı:

```bash
./CrowEngineRender3DBench metal --count 8000            # ızgara sahnesi (8000 nesne)
./CrowEngineRender3DBench vulkan --scene Proje/Sahne.json --compare
```

`--compare` kopyalı ve tekli çizimin görüntüsünü karşılaştırır; `CROWENGINE_INSTANCING=0` kopyalı çizimi kapatır.

## Oyunu dışa aktarma

**Dosya > Oyunu dışa aktar** penceresinde üç seçenek bulunur. Dışa aktarmadan önce proje belgeleri kaydedilir. Kayıt çakışması olursa işlemi sürdürmeden önce ilgili dosyayı kontrol edin.

| Seçenek | Sonuç | Gerekenler |
|---|---|---|
| Standart | Çalıştırılabilir oyun ve isteğe bağlı ZIP | Hedefin şablonu ve varsa hedefe uygun güncel script modülü |
| Mühürlü yayın | Bu platform için oyun kodu statik bağlanır. Açılışta içerik bütünlüğü doğrulanır. | Python 3, CMake, yerel C++ derleyicisi |
| SteamPipe | Oyun, VDF dosyaları ve doğrulama kaydı yerel olarak üretilir. | Mühürlü yayın araçları, AppID ve DepotID |

Önizleme varsayılan olarak açıktır. Editör Steam hesabına bağlanmaz ve yükleme yapmaz. Steamworks SDK yalnızca oyun Steam API'sini kullanıyorsa gerekir. Mühürleme içerik değişikliklerini saptar. Kaynak ve varlık gizliliği için şifreleme sağlamaz.

### Standart paket

**Dosya > Oyunu dışa aktar** oynayan kişinin hiçbir şey kurmadan açacağı bir oyun üretir. Pencerede uygulama adı, pencere başlığı, sürüm, başlangıç sahnesi, pencere boyutu, tam ekran ve ikon (PNG) seçilir. Değerler projenin `project.json` dosyasına yazılır, bir sonraki dışa aktarma aynı ayarlarla başlar. İkon hem uygulamanın (macOS `.icns`, Windows `.exe`) hem de çalışan oyun penceresinin simgesidir; *Ayrı pencerede oyna* da aynı simgeyle açılır. Kare ve en az 256 piksel bir PNG önerilir.

| Platform | Oynanacak | Paylaşılacak |
|---|---|---|
| macOS | `Oyun.app` (tek dosya gibi taşınır; Apple Silicon ve Intel) | `Oyun-macOS.zip` |
| Windows | `Oyun\Oyun.exe` (yanında motorun DLL'leri) | `Oyun-Windows.zip` |

- Oyun, editörü ve arayüz kütüphanesini (Dear ImGui) taşımayan ayrı bir çalıştırıcıyla gelir. Örnek platform oyunu macOS'ta 10 MB (zip 5,4 MB) tutar; bunun 6 MB'ı çalıştırıcı, 3,8 MB'ı oyunun varlıklarıdır.
- Bütün varlıklar (sahneler, görseller, sesler, fontlar, shader'lar) tek bir pakettedir: macOS'ta uygulamanın içinde `game.pak`, Windows'ta `.exe`'nin sonunda. Klasör yapısı paketin içinde korunur. Derleme klasörleri, `.crowengine/` ve kaynak kod pakete girmez.
- Script'ler Release olarak derlenip oyuna eklenir (macOS'ta evrensel: arm64 + x86_64). Derleyici yoksa şablonla gelen hazır modül kullanılır.

### Başka platform için dışa aktarma (şablonlar)

Pencerenin üstündeki **Hedef** kartlarından macOS, Windows ya da ikisi birden seçilir (seçim projede saklanır); **İkisini de aktar** iki oyunu sırayla üretir. Motor yeniden derlenmez: her platformun hazır oyun çalıştırıcısı (dışa aktarma şablonu) kopyalanır, paket, ikon ve sürüm bilgisi eklenir. Mac uygulaması motorun kendi imzalayıcısıyla ad-hoc imzalanır; bu yüzden Windows'tan da Mac oyunu çıkarılabilir.

- Bu bilgisayarın şablonu CrowEngine ile gelir. Öbürü **Şablonlar...** penceresinden kurulur: **İndir** (yayın sayfasındaki `CrowEngine-<sürüm>-templates-<macOS|Windows>.zip`) ya da **Dosyadan kur...**. **Paylaş...** bu bilgisayarın şablonunu zip olarak yazar; başka bilgisayara oradan kurulur. Şablon editörle aynı sürümde olmalıdır.
- Windows'tan çıkarılan Mac oyunu için `.zip` her zaman üretilir: Mac'e zip gönderilir (çalıştırma izni zip'te taşınır).
- **C++ script'ler** başka platform için derlenemez (Mac kodu Apple'ın SDK'sını, Windows kodu MSVC'yi ister). Projeyi bir kez o sistemde açıp derleyin: modül `.crowengine/build/` altına, hangi script'lerden derlendiğini yazan `.inputs` dosyasıyla birlikte yazılır ve projeyle taşınır; script'ler o günden beri değişmediyse (eklenen, silinen ya da içeriği değişen dosya yoksa) dışa aktarma onu kullanır. Uygun modül yoksa pencere bunu kartın altında söyler.
- **Sprite atlası** (pencerede *Küçük görselleri birleştir*, varsayılan açık): yalnız Sprite dokusu olarak kullanılan küçük PNG'ler (en çok 512 px; shader materyali, normal haritası ya da tekrar eden sarma olmadan) 2048 piksellik atlas sayfalarına paketlenir ve orijinalleri pakete ayrıca konmaz. Oyun aynı yolları atlasın bölgesinden çizer; sahne dosyaları ve script'ler değişmez. Aynı katmanda çok farklı küçük görsel olan sahnelerde çizim çağrısı azalır. Başka bir bileşende, ayar dosyasında ya da script kaynağında adı geçen görsel atlasa girmez. Kapatmak için komut satırında `--no-atlas`.
- İş arka planda yapılır ve ilerleme gösterilir; bitince **Klasörde göster** ve **Oyunu aç** düğmeleri çıkar.
- Oyunu indiren kişi de ilk açılışta işletim sisteminin imza uyarısını görür (bkz. [İndir ve kur](../README.md#indir-ve-kur)).
- Oyun bir hata ile açılamazsa nedeni bir pencerede söyler. Günlük: macOS `~/Library/Logs/<Oyun>/game.log`, Windows `%LOCALAPPDATA%\CrowEngine\<Oyun>\Logs\game.log`. Oyun çökerse oyuncuya "beklenmedik şekilde kapandı" penceresi çıkar ve yığın izi aynı klasörde `crash.log`'a yazılır; oyuncu bu dosyayı size gönderebilir.

**Ayrı pencerede oyna** (Oynat ▾ menüsü) oyunu dışa aktarmadan, editörsüz oyun çalıştırıcısıyla açar: dışa aktarılmış halin aynısını denemenin en hızlı yolu.

Bu şekilde açılan oyun editörün **Canlı Oyun** paneline bağlanır (canlı hata ayıklayıcı):
- Panel oyunun sahne ağacını gösterir; seçilen nesnenin bileşenleri canlı görünür ve düzenlenebilir (konum, ad ve yansımayla tanımlı bileşenlerin alanları anında oyuna yazılır).
- FPS, kare süresi, çizim ve nesne sayısı görünür; başlıktaki ⏸ oyunu duraklatır/sürdürür, **⋯ > Sistem sürelerini göster** sistem başına süreleri açar.
- Oyunun günlüğü Konsol'a `[oyun]` önekiyle akar.
- **⋯ > Hata ayıklayıcıyı iliştir**, macOS'ta Terminal'de `lldb -p <pid>` açar (kesme noktası: `b Dosya.cpp:satır`); Windows'ta Visual Studio'nun hata ayıklayıcısını sürece bağlar. Komut panoya da kopyalanır.
- Kanal yalnız bu bilgisayar içindedir (127.0.0.1) ve oyun ancak editör onu `--debug-port` ile başlattığında bağlanır. Dışa aktarılan oyun hiçbir port açmaz.

Komut satırından (derleme sunucusu, toplu dışa aktarma):

```bash
CrowEngine --export "<proje klasörü>" --out "<hedef>" [--name Oyun] [--platform macos|windows|all] [--no-zip] [--no-atlas]
CrowEngine --install-templates <şablon.zip>
CrowEngine --pack-templates <çıktı.zip> [--platform macos|windows]
CrowEngine --build-scripts "<proje klasörü>" [--release]
```

## Güncelleme ve veri güvenliği

- **Yeni sürüm bildirimi:** editör günde en çok bir kez, arka planda yeni sürüm olup olmadığına bakar; varsa Proje Yöneticisi'nde ve durum çubuğunda **GÜNCELLEME** düğmesi çıkar (indirme sayfasını açar). Ağ yoksa hiçbir şey olmaz. ⚙ menüsünden kapatılabilir.
- **Güncellemek:** macOS'ta yeni `.dmg`'deki CrowEngine'i yine **Uygulamalar**'a sürükleyip eskisinin yerine koyun. Windows'ta yeni sürümün Setup.exe'sini çalıştırın: kurulu sürümün üstüne kurar, editör açıksa kapatmayı önerir (zip kullanıyorsanız yeni zip'i eski klasörün yerine ayıklayın). Projeler ve ayarlar uygulamanın dışında durduğu için etkilenmez; kaldırma da onlara dokunmaz.
- **Proje dosyası sürümü:** yeni bir motor sürümü proje biçimini değiştirirse proje açılırken bir kez taşınır; eski `project.json` önce `.crowengine/yedek/` altına kopyalanır. Daha yeni bir motorla kaydedilmiş bir proje eski motorda açılınca uyarı verilir.
- **Otomatik kayıt:** kaydedilmemiş sahne değişiklikleri dakikada bir `.crowengine/autosave/` altına yazılır. Editör beklenmedik şekilde kapanırsa sahne yeniden açılınca **Geri yükle** önerilir.
- **Günlükler:** editör `~/Library/Logs/CrowEngine/editor.log` (macOS), `%LOCALAPPDATA%\CrowEngine\CrowEngine\Logs\editor.log` (Windows). Önceki oturumun günlüğü `.1` uzantısıyla saklanır. Editör çökerse yığın izi aynı klasörde `crash.log`'dadır.
- **Ayarlar:** tema, paneller, son projeler ve güvenilen projeler `~/Library/Application Support/CrowEngine/CrowEngine` (macOS), `%APPDATA%\CrowEngine\CrowEngine` (Windows).

## Başka motorlardan gelenler için

CrowEngine kavramlarını kendi adlarıyla anlatır. Başka bir motordan geliyorsanız
aşağıdaki tablo en yakın karşılıkları gösterir; davranışlar birebir aynı değildir.

| CrowEngine | Godot | Unity |
|---|---|---|
| Nesne + bileşenler | Düğüm (tek tür) | GameObject + Component |
| Sahne ağacı (ebeveyn/çocuk) | Scene tree | Transform hiyerarşisi |
| Prefab (bağlı örnek) | Örneklenmiş sahne | Prefab |
| Script (C++, hot reload) | GDScript / C# | MonoBehaviour (C#) |
| Fizik Gövdesi / Karakter Gövdesi | RigidBody2D / CharacterBody2D | Rigidbody2D / karakter denetleyicisi |
| Işık 2D / Işık Engelleyici / Ortam ışığı | PointLight2D / LightOccluder2D / CanvasModulate | Light2D / ShadowCaster2D / Global Light 2D |
| Tuval Katmanı / Alt Görüntü | CanvasLayer / SubViewport | Screen Space Canvas / RenderTexture |
| Yol / Yol Takipçisi | Path2D / PathFollow2D | Spline + script |
| Yol Bulma Ajanı / Engeli | NavigationAgent2D / AStarGrid2D | NavMeshAgent / NavMeshObstacle |
| Animasyon (kare klipleri) | AnimatedSprite2D | Sprite animasyon klipleri |
| Animasyon Oynatıcı / Animasyon Ağacı | AnimationPlayer / AnimationTree | Animation / Animator Controller |
| Arayüz nesneleri | Control düğümleri | UGUI |
| Otomatik karo (terrain) | Terrain set | Rule Tile |
| `.shader` dosyası | canvas_item shader | Shader Graph / HLSL |
| İşleme modu (duraklatma) | process_mode | Time.timeScale + script |
| Sahne ayarları > Görüntü | WorldEnvironment | Post-processing Volume |

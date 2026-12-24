# DEĞİŞİKLİK GÜNLÜĞÜ — CrowEngine (Bitirme II — Final)

Motor v5.2'ye kadar **MyEngine 2D** adını taşıdı (ilk sürümlerde "2D Game Engine"); aşağıdaki
geçmiş kayıtlar o dönemin adlarıyla bırakıldı.

---

# CrowEngine — ÜÇÜNCÜ İNCELEME: ORTAK FİZİK ADIMI, KAYIT TAŞIMA, MODEL BAŞVURULARI

Kod incelemesi 22 sorun buldu. Hepsi kodda doğrulandı ve düzeltildi.

- **3D fizik:**
  - 2D dünyası da olan sahnede 3D adımlar artık `onFixedUpdate` ile birlikte, adım adım ilerliyor.
    Önceden bir karenin bütün script adımları bitince topluca çalışıyordu; kuvvet ve itme yanlış
    adıma yazılıyordu.
  - Fizik pozları ebeveynden çocuğa doğru yazılıyor: iç içe iki dinamik gövdede ebeveynin hareketi
    çocuğa ikinci kez eklenmiyor.
  - Taşınan ya da küçülen sabit çarpıştırıcının üstünde uyuyan gövdeler uyanıyor.
  - Eklemin hedefi, gövdesini yeniden kuran bir ayarla aynı anda değişince yeni hedef kayboluyordu.
- **3D dönüşüm ve hiyerarşi:**
  - Y ya da Z'de aynalanmış nesne, dünya pozu yazılınca ters dönmüyor.
  - İçinde 3D nesne olan boş grup taşınınca Z konumu ve ölçeği korunuyor.
  - Kopyala/yapıştır 3D nesnenin dünya dönüşümünü koruyor, kopyalanan alt ağaçtan ikinci bir
    birincil 3D kamera çıkmıyor.
- **3D animasyon:** `stopAnimation3D` klip geçişini de donduruyor.
- **Modeller:**
  - Eksik `.bin` ya da `.mtl` sonradan eklenince model kendiliğinden yeniden deneniyor.
  - Proje değişince model önbelleği boşalıyor; aynı adlı model eski projeden gelmiyor.
  - Değişiklik damgasındaki işaretli tam sayı taşması giderildi.
- **Yeniden adlandırma ve taşıma modelleri de izliyor:** `.gltf`, `.glb`, `.obj` ve `.mtl`
  dosyalarının kendi klasörlerine göre yazdığı `.bin`, `.mtl` ve doku yolları artık sayılıyor
  (silme uyarısında da) ve güncelleniyor. Modelin kendisi başka klasöre gidince de dosyalarını
  buluyor. Dosyanın gerisi bayt bayt aynı kalıyor.
- **Dışa aktarma:**
  - Derlenmiş script modülünün yanına hangi script'lerden derlendiği yazılıyor
    (`GameScripts.dylib.inputs`: yol ve içerik özeti). Silinen, adı ya da içeriği değişen script
    modülü eskitiyor; dosya zamanları ve satır sonları (CRLF/LF) karıştırmıyor.
  - **Bu listesi olmayan eski modüller güncel sayılmaz:** öbür platform için bir kez, o platformda
    yeniden derlenmeleri gerekir.
  - Gizli bir üst klasörün (`.worktrees` gibi) altındaki projenin script'leri mühürlü derlemeye giriyor.
- **Editör:**
  - Sahnesi olmayan projede de kurtarma kopyası öneriliyor; kopya okunamazsa Yeni Sahne penceresi
    açılıyor.
  - İlk sahne, boş belgenin adını alınca da seçilen şablonla doluyor.
  - Topluca bırakılan dosyalarda "üzerine yaz" sorusu kalan dosyaları düşürmüyor.
  - Ekran kartı hatasında çeviri tablosunun kaydedilmemiş hali de kurtarma kopyasına yazılıyor.
- **Kayıt klasörü taşıma:** MyEngine kayıtları taşınırken kullanılan geçici klasör, adı
  `<oyun>.incoming` olan başka bir oyunun kayıtlarını silebiliyordu. Artık her taşımada benzersiz.
- **Arka plan işleri:**
  - Kapanışta kalan işler kilit bırakıldıktan sonra yok ediliyor.
  - `GameData` değerleri `runInBackground` işinden de güvenle okunup yazılıyor. Önceden işle ana
    döngü aynı anda kullanınca oyun çökebiliyor ya da donabiliyordu. Bunu iş parçacığı yarışı
    denetimi (ThreadSanitizer) buldu. `save` ve `load` ana iş parçacığında çağrılır.
- **macOS'ta bellek sızıntısı:** Metal'de her karede bir komut tamponu geri verilmiyordu; editör ve
  oyun açık kaldıkça bellek dakikada yaklaşık 7 MB büyüyordu. Ana döngü artık her karenin geçici
  nesnelerini o karenin sonunda bırakıyor (4 dakikalık ölçümde dakikada 0,1 MB).
- **2D çizim:** `Sprite3DComponent` sprite'ları 2D paketlerine ikinci kez girmiyor.
- **Testler:**
  - Yeni kontroller: fizik (150/150), iskelet ve modeller (63/63), 3D dünya (134/134), çapraz dışa
    aktarma (77/77), script derleme (45/45), 2D çizim listesi (28/28), editör araçları ve belgeleri.
  - Fizik, iskelet, çizim listesi, oynanış ve editör araçları testleri `b488601` kaynağıyla da
    çalıştırıldı ve beklendiği gibi başarısız oldu; arka plan işleri testi eski kodda kilitlendi.
    Öteki yeni testler yeni işlevler kullandığı için yalnız yeni kodda çalıştı.
  - Sonuçlar: CTest 48/48. 2D render Metal, OpenGL ve Vulkan'da geçti. 3D render Metal ve Metal 4
    619/619, OpenGL ve Vulkan 609/609; Metal ve Vulkan doğrulama katmanlarında hata yok.
  - Bellek ve tanımsız davranış denetimiyle (ASan/UBSan) 48/48 CTest, üç bozuk dosya sınaması ve
    Metal ile Vulkan'da dört şablonun tam editör taraması temiz.
  - ThreadSanitizer ile bütün CTest ve Metal'de tam editör taraması çalıştırıldı. `GameData`
    dışında motor hatası çıkmadı. Kalan iki uyarı türü zararsız: Box2D'nin yalnız istatistik için
    tuttuğu sayaçlar ve denetimin göremediği Metal iç eşzamanlaması.
  - Örnek oyun Metal ve Vulkan'da onar dakika kesintisiz çalıştı; bellek sızıntısı bu çalışmada
    görüldü. `tools/qa.py` uzun çalışmada dakikada 2 MB'tan fazla büyüyen belleği artık hata sayıyor.
  - Windows'ta derlenmedi ve denenmedi.

---

# CrowEngine — İKİNCİ YEREL İNCELEME: 3D FİZİK, KAYBOLAN SPRITE KATMANI, KAPANIŞTA KURTARMA

Yerel kod incelemesi (`/code-review`, xhigh) 16 sorun buldu. Hepsi kodda doğrulandı. İkisi
(3D görünüme dosya bırakma, sekmelerin 2D/3D kipi ve kamerası) önceki commit'te zaten
düzeltilmişti; kalan 14'ü burada düzeltildi.

- **3D fizik:**
  - Hareket eden bir gövdenin alt çarpıştırıcıları, ölçekteki yuvarlama farkları yüzünden her
    karede yeniden kurulabiliyordu. Şekil artık yalnız ölçek gerçekten değişince kuruluyor ve
    kullanılmayan şekiller önbellekten atılıyor.
  - Aynalanmış (eksi ölçekli) mesh çarpıştırıcılarının yüzleri içe bakıyordu; artık düzeltiliyor.
  - Gövde yeniden kurulunca (kütle, ölçek, şekil değişimi) süren temaslar "bitti" ve "başladı"
    diye yeniden bildirilmiyor. Gövde gerçekten kalkınca temas bitişi bildiriliyor ve üstünde
    duran uyuyan gövdeler uyanıyor.
  - Eklemin sıfır açısı, sınırlar ya da gövde ayarları değişince o anki duruşa kaymıyor: yarı
    açık bir kapı, sınırı değişince yarı açık halini sıfır saymıyor.
- **3D animasyon:** Bitmiş döngüsüz klip `playAnimation3D` ile yeniden istenince baştan oynuyor
  (2D'deki gibi). Önceden `restart` verilmezse son karede kalıyordu. Klibi **her karede** isteyen
  bir script'te bu klip artık bitince yeniden başlar.
- **Model dokuları:** Sahne değişince önbellekteki modellerin dokuları bırakılıyordu; model bir
  sonraki sahnede dokusuz kalıyordu.
- **Kaybolan sprite katmanı:** Çok sprite'lı sahnede bir katman çok dokulu pakete geçince, o
  karede değişmeyen öteki katmanlar çizilmiyordu.
- **3D görünümde taşıma:** Nesne gövdesinden sürüklenip bir tutamacın üstünde ya da Alt basılıyken
  bırakılınca taşıma bitmiyor ve geri alma adımı oluşmuyordu.
- **Ekran kartı hatasında kayıp:** Editör kaydetmeden kapanıyordu. Artık kaydedilmemiş bütün
  sahnelerin (arka plandaki sekmeler dahil) ve kod dosyalarının kurtarma kopyası yazılıyor,
  ardından neyin nereye yazıldığını söyleyen bir pencere çıkıyor.
- **Dışa aktarma:**
  - Yalnız bir başlık dosyası (`.h`, `.hpp` …) değişmişse eski script modülü güncel sayılıyordu.
  - glTF/GLB'de yüzdeyle kaçırılmış adla geçen doku (`ta%C5%9F%20duvar.png`) atlasa giriyor ve
    model dokusuz kalıyordu.
  - Şablon güncellenirken eskisi önce siliniyordu; bir dosya silinemezse şablon yarım kalıyordu.
    Eskisi artık yenisi yerine oturunca siliniyor, olmazsa geri konuyor.
- **Eski kullanıcı verisi:** MyEngine klasörü taşınamaz ve kopyası yarıda kalırsa, yarım kopya
  kalıcı oluyordu. Artık o oturumda eski klasör kullanılıyor ve sonraki açılışta yeniden deneniyor.
- **`tools/release.sh`:** macOS ve Windows şablonlarını da yayına ekliyor, eksik dosya varsa
  duruyor. Notları silinmiş `CHANGELOG_v3.md` yerine bu dosyadan alıyor. Windows dosyaları hâlâ
  başarılı bir GitHub Actions çalışmasından geliyor.
- **Bilinen sınır:** Yok edilen bir nesneye değen öteki nesne temas bitişi bildirimi almıyor (2D'de de
  böyle).
- **Testler:**
  - Yeni kontroller: fizik 21 (115/115), iskelet 4 (58/58), editör belgeleri, çapraz dışa aktarma
    (68/68), atlas ve 2D/3D render. Davranış düzeltmelerinin testleri eski kodla da çalıştırıldı ve
    beklendiği gibi başarısız oldu. Kurtarma kopyaları yeni bir işlev olduğu için yalnız yeni kodda
    sınandı; gerçek bir ekran kartı hatası denenmedi.
  - Sonuçlar: CTest 48/48. 2D render Metal, OpenGL ve Vulkan'da geçti. 3D render Metal ve Metal 4
    619/619, OpenGL ve Vulkan 609/609; Metal ve Vulkan doğrulama katmanlarında hata yok.
  - Windows'ta derlenmedi ve denenmedi.

---

# CrowEngine — YEREL İNCELEME DÜZELTMELERİ: ŞABLON KURULUMU, MACH-O İMZASI, IŞIN SAHNESİ

Yerel kod incelemesi (`/code-review`, xhigh) 3 önemli sorun buldu. Üçü de kodda doğrulandı ve
düzeltildi.

- **Dışa aktarma şablonu kurulumu artık klasörünün dışına yazamaz:**
  - Önceden zip'teki bir sembolik bağlantı serbest bir hedefle kuruluyordu. Sonraki bir girdi
    bu bağlantının içinden, örneğin `~/Library/LaunchAgents` klasörüne yazabiliyordu.
  - Windows şablonundaki bir bağlantılı DLL de kullanıcının herhangi bir dosyasını
    gösterebiliyordu.
  - Artık bağlantı içeren şablon her platformda reddediliyor ve kurulu şablon değişmiyor.
  - Resmî şablonlarda bağlantı olmadığı için (paketleyici yalnız düz dosya yazar) hiçbir şey
    bozulmuyor.
- **Bozuk bir Mach-O şablonu imzalanırken bellek taşması:**
  - `__LINKEDIT` başlığın içini gösterince imza başlığı kesiyordu. Sonraki yazmalar dizginin
    dışına taşıyor ve dışa aktarma başarılı görünüyordu.
  - İmzasız dilimde de `__LINKEDIT` sonunun taşmasıyla aynı durum oluşabiliyordu.
  - İkisi de artık açık hatayla duruyor.
  - Yalnız testlerin kullandığı imza doğrulamasındaki iki benzer okuma taşması da kapatıldı.
- **Metal ışın sahnesi geçici hatayı kalıcı sanıyordu:**
  - Bir kare GPU belleği ayrılamayınca, değişmeyen bir bölümde ışın izleme oturum boyunca
    kapalı kalıyordu.
  - Artık bellek ve kodlayıcı hataları geçici sayılıyor: 30 kare beklenip yeniden deneniyor,
    her yeni hatada bekleme ikiye katlanıyor (en çok 480 kare).
  - Geçersiz mesh, üçgen bütçesi ve boyut sınırı eskisi gibi sahne değişene kadar
    hatırlanıyor.
- **Testler:**
  - Dışa aktarma testine 3 kontrol eklendi (64/64): bağlantılı Mac ve Windows şablonu, başlığı
    kesecek imza konumu. Eski kodla üçü de başarısız oluyor.
  - Işın sahnesi geçici olarak hata eklenerek doğrulandı. Üç geçici hatadan sonra ışın
    izleme kendiliğinden açıldı; doğrulama katmanında uyarı çıkmadı. Tek kalıcı hata ise
    ışın izlemeyi beklendiği gibi kapalı tuttu.
  - Sonuçlar: Metal ve Metal 4 613/613, doğrulama katmanlarında hata yok. CTest 48/48. Bench'te
    Vitrin ve Doğa'da ışınlı yansıma ve güneş gölgesi açık.

---

# CrowEngine — İNCELEME DÜZELTMELERİ: DIŞA AKTARMA, PAKET, IŞIN İZLEME

Bulut kod incelemesi (ultrareview), TAA'dan Metal ışın izlemeye ve dağıtım hattına kadar olan
kodda 8 sorun buldu. Sekizi de kodda doğrulandı ve düzeltildi.

- **Normal dışa aktarma eski hoşgörüsüne döndü:**
  - Sembolik bağlantılı varlık dosyaları yine pakete girer.
  - Okunamayan klasör atlanır, tarama sürer.
  - Taramayı yarıda kesen başka bir hata artık bildirilir; eksik varlık listesiyle paket üretilmez.
  - Mühürlü pakette sembolik bağlantı ve okunamayan klasör hata olmaya devam eder.
- **Normal paket (MEPAK001) eski kurallarına döndü:**
  - `:` içeren adlar ve 1 GiB'tan büyük varlıklar yine yazılır ve okunur.
  - Katı ad, boyut ve bitişiklik kuralları yalnız mühürlü pakette (MEPAK002) geçerli.
- **Gizli bilgi taşıyabilecek dosyalar hiçbir pakete girmez:** `steam_appid.txt`,
  `steam_api_key.txt`, `credentials.json`, `secrets.json`, `service-account.json`. Atlanan her
  dosya dışa aktarma günlüğüne yazılır.
- **Mühürlü paket shader derleyicisi ister:** Derleyicisiz bir editör artık açık bir hatayla durur.
  Önceden GPU parçacık programı paketten sessizce eksik kalıyor, yayın sürümünde parçacıklar
  çizilmiyordu.
- **Ham shader dosyaları mühürlü pakette de kalır:** `.glsl`, `.vert`, `.frag` ve `.metal`
  dosyaları diğer varlıklar gibi pakete girer; önceden sessizce düşüyordu. `.shader` dosyaları
  eskisi gibi derlenmiş olarak girer.
- **Metal ışın sahnesi:**
  - Üçgen sınırı ve mesh denetimi, GPU'ya iş verilmeden yapılır.
  - Kurulamayan sahne hatırlanır; parçalar değişene kadar yeniden denenmez. Önceden her karede
    BLAS kurup atıyor, kare hızı çöküyordu.
  - Aynı mesh'ten nesne eklenip çıkınca üçgen verisi yeniden hesaplanmaz; yalnız üst yapı yeniden
    kurulur.
  - Yeni bir mesh gelince yalnız onun üçgenleri hesaplanır, var olanlarınki kopyalanır.
- **3D görüş önbelleği:** Uzun süredir çizilmeyen görüşlerin TAA geçmişi ve yansıma hedefleri
  her çizimde bırakılır. Önceden geri alma ve sahne değişiminden sonra yüzlerce MB VRAM
  kalabiliyordu.
- **Testler:**
  - Dışa aktarma testine 9 kontrol eklendi (85/85): bağlantılı dosya, okunamayan klasör,
    MEPAK001 adı, gizli dosya bildirimi, ham shader. Derleyicisiz editör için ayrı bir kontrol de
    var; derleyicili bu makinede o dal çalışmadı.
  - 3D render testine 3 kontrol eklendi: ışın sahnesine yeni nesne ve yeni mesh eklenip
    çıkarılırken yansıma piksel piksel aynı kalıyor. Üçgen kopyası kasıtlı bozulunca test
    başarısız oluyor.
  - Sonuçlar: Metal ve Metal 4 613/613, OpenGL ve Vulkan 603/603. Doğrulama katmanlarında hata
    yok. CTest 48/48.

---

# CrowEngine — STEAM'E HAZIR DAĞITIM: MÜHÜRLÜ PAKET VE STATİK OYUNCU

Oyunlar artık editörsüz, statik ve içeriği doğrulanan bir oyuncuyla dağıtılabilir.

- **Mühürlü paket (MEPAK002):** Her dizin kaydı içeriğin SHA-256 özetini taşır. Dizinin özeti
  oyunun çalıştırılabilir dosyasına gömülür.
  - Varlıklar okundukları anda yeniden özetlenir.
  - Değişmiş dosya, eksik kayıt ve paket dışından diske okuma reddedilir.
  - Okuyucu dizin boyutunu, dosya sınırlarını, çakışan ve geçersiz yolları denetler.
  - Ses, Tiled haritaları ve özel shader'lar da paketten okunur.
  - Bu, paketin değiştirilmesini yakalar. Oyuncunun makinesinde çalışan kodun incelenmesini
    tamamen engellemez.
- **Statik oyuncu (`CrowEngineShipping`):** `CROWENGINE_SHIPPING` derlemesi proje script'lerini
  oyuna doğrudan bağlar.
  - Canlı hata ayıklayıcı, harici script yükleyicisi ve ağ soketi derlemeye girmez.
  - Komut satırından başka proje ya da paket açılamaz.
  - `--verify-content` pencere açmadan paketi doğrular.
  - Derleme makinesinin yolları ikili dosyaya girmez (`-ffile-prefix-map`).
  - Yığın koruması açıktır: macOS'ta `-fstack-protector-strong`, Windows'ta `/GS` ve
    `/guard:cf`.
- **Paketleme:** Editöre `--cook <proje> <klasör> [--scene <sahne>]` komutu eklendi. Özel
  `.shader` kaynakları pakete kaynak olarak girmez: Vulkan için SPIR-V, Metal ve OpenGL için
  sürücü metni olarak girer. Sürücüye giden metin yine de okunabilir.
- **`tools/ship_game.py`:**
  - `build`: Projeyi paketler, statik oyuncuyu derler (macOS'ta evrensel ya da tek mimari),
    mimariyi ve paketi doğrular.
  - `steam`: Yerel SteamPipe klasörü ve VDF dosyaları üretir. Varsayılanı önizlemedir; Steam'e
    giriş ya da yükleme yapmaz.
  - `verify`: İçeriği, özetleri ve VDF'leri denetler. Değiştirilmiş içerik, sonradan eklenen
    dosya, sembolik bağlantı ve hatalı depo kimliği reddedilir.
- **Steamworks (isteğe bağlı):** SDK ve AppID verilirse oyuncu Steam istemcisini başlatır,
  AppID'yi denetler, her karede geri çağrıları işler ve kapanışta istemciyi bırakır. Yayıncı
  anahtarı istemciye girmez.
- **macOS bağımlılıkları:** `tools/build_deps_mac.sh` kaynak arşivlerini SHA-256 ile denetler.
  SDL dahil statik kütüphaneler iki mimari için, kullanıcı yolu içermeden derlenir.
- **Testler:**
  - `shipping`: 8 paket ve SteamPipe sınaması, CTest'e eklendi.
  - Dışa aktarma ve platformlar arası paketleme testleri genişledi.
  - `test_v3`: özel shader paketi.
- **Doğrulama:** Kristal Vadisi'nin arm64 yayın sürümü derlendi (11 MB). Paketin 21 girdisi
  doğrulandı. Oyun Metal'de açıldı ve Vadi sahnesini yükledi; günlükte hata yok.
- **Sınırlar:**
  - Windows yayın sürümü bu Mac'te derlenmedi.
  - Gerçek Steamworks SDK'sı ve yayıncı hesabıyla canlı deneme yapılmadı.
  - Mağaza için Apple noter onayı ayrıca gerekir.

---

# CrowEngine — 3D RENDER: GÖLGE ÖNBELLEĞİ, ZAMANSAL BÜYÜTME, DOLAYLI IŞIK, IŞIN İZLEME

3D çizim yolu hızlandı ve yeni kalite seçenekleri kazandı. Yeni seçeneklerin hepsi varsayılan
olarak kapalı; eski sahneler aynı görünür. Ölçümler Release derlemesinde, Apple M4'te, 1920 × 1080
çözünürlükte, Metal ile alındı.

- **Gölge önbelleği:** Güneşin kademeli gölge atlası ve yerel ışıkların atlası, değişmeyen karede
  yeniden çizilmez. Gölge düşüren nesne, mesh, dönüşüm, ışık yönü, harita boyu ya da kademe sayısı
  değişince yalnız ilgili atlas yenilenir. Kamera kademelerin kapsadığı alanda kaldıkça harita
  korunur. Görüntü, önbelleksiz çizimle piksel piksel aynı.
  - Sabit kamerada Doğa 10,40 → 8,58 ms (gölge çizimi 1036 → 0).
  - Sabit kamerada Vitrin 8,02 → 6,75 ms.
- **Ekran yansımaları (SSR):** Işın yürüyüşü derinliği dörderli gruplar hâlinde okur. Ölçüm
  aracının `ssr` senaryosunda süre 9,69 → 6,99 ms'ye indi; çıktı piksel piksel aynı.
- **Zamansal büyütme (TAAU) ve dinamik çözünürlük:** TAA açıkken 3D dünya %50–100 iç
  çözünürlükte çizilir, hareket verisiyle tam boya taşınır. Arayüz tam çözünürlükte kalır.
  - İsteğe bağlı keskinlik ayarı geçmişe geri beslenmez.
  - Dinamik modda GPU kare süresi hedefi aşınca iç çözünürlük en düşük ölçeğe kadar iner.
  - Hareketli kamerada %75 ölçek: Doğa 117 → 158 FPS, Vitrin 149 → 216 FPS. İnce otlarda
    ayrıntı biraz azalır.
- **Su dalgaları:** Malzemeye dalga eğimi, boyu, yönü ve hızı eklendi. Dalgalar ışığı ve
  yansımayı yüzeyde kırar; geometri ve çarpışma sabit kalır.
- **Dolaylı ışık (ışık probları):** Sahnenin opak üçgenlerine işlemcide ışın gönderilir.
  - Her prob 216 yön tarar. Renkle birlikte ilk çarpma uzaklığını da saklar; böylece ışığın
    duvarın arkasına sızması azalır.
  - Prob ızgarası dünyada sabittir; kamera hareketi yeniden hesap gerektirmez.
  - Sahne değişince hesap arka planda yeniden yapılır; oyun ilk hesabı beklemez.
  - 8 × 4 × 8 = 256 prob yaklaşık 130 ms sürer.
  - Metal, Vulkan ve OpenGL aynı veriyi kullanır.
- **Donanım ışın izleme (Metal):** Aygıt hem hesaplama hem çizim aşamasında ışın kesişimini
  destekliyorsa iki katmanlı üçgen yapısı kurulur.
  - Aynı mesh aralığını kullanan nesneler alt yapıyı paylaşır (Doğa'da 1831 nesne için 16
    geometri).
  - Üst yapı yalnız dönüşümler değişince yeniden kurulur; renk değişimi yalnız nesne tamponunu
    yeniler.
  - Işın izli yansımalar: ekran dışındaki opak nesneler de yansır (ör. kameranın arkasındaki
    küp).
  - Işın izli güneş gölgesi: ilk gölgeli yönlü ışık, görünürlüğü üçgenlere ışın göndererek bulur.
    TAA açıkken güneş diskinden örneklenen ışınlar kenarı yumuşatır. İskeletle bükülen, alfa
    kesmeli ve sprite gölge vericiler gölge haritasında kalır.
  - Destek yoksa (OpenGL, Vulkan, ışın izlemesiz Mac) ekran yansımaları ve kademeli gölge
    haritası kullanılır.
- **Editör:** 3D ortam kartına şu ayarlar eklendi: ışın izli gölge, dolaylı ışık (prob merkezi,
  aralığı, sayısı ve gücü), ışın izli yansıma, 3D çözünürlük, TAA keskinliği ve dinamik
  çözünürlük. Malzemeye su dalgaları eklendi. Ayarlar sahneyle kaydedilir; varsayılan değerler
  dosyaya yazılmaz.
- **Ölçüm aracı:** `--motion` (tekrarlanabilir kamera hareketi), `--gpu`, p95/p99 kare süreleri,
  `--scale`, `--sharpness`, `--target-fps`, `--rt`, `--rt-sun`, `--gi`, `--no-shadow-cache`.
- **Testler:** 3D render kontrolleri Metal'de 610, OpenGL ve Vulkan'da 603. Işın izleme
  kontrolleri desteklenmeyen arka uçta atlanır.
  - Metal API ve GPU doğrulamasında, Vulkan doğrulama ve senkronizasyon katmanında hata yok.
  - Metal 4 yolu da 610/610 geçti.
- **Hareketli kamerada GPU süresi** (ortanca):

  | Sahne | Varsayılan | Işın izli yansıma | Dolaylı ışık |
  |---|---|---|---|
  | Doğa | 8,6 ms | 12,2 ms | 9,8 ms |
  | Vitrin | 6,8 ms | 10,6 ms | 7,7 ms |

- **Bilinen sınırlar:**
  - Işın izli güneş gölgesi yoğun sahnede pahalı: Doğa 8,6 → 37,7 ms, Vitrin 6,8 → 9,4 ms. Ana
    geçiş, üstü sonradan örtülecek parçaları da gölgeliyor (otlar).
  - Düşük poligonlu ve yumuşatılmış normalli modellerde ışın gölgesi, gölge sınırında köşeli
    lekeler bırakır. Gölge haritası bunu normal kaydırmasıyla gizliyordu.
  - Hacimsel sis açıkken ve harita gölgesi veren (iskeletli ya da alfa kesmeli) bir nesne
    varken yüzeyler harita gölgesini de alır.
  - Işın izleme yalnız Metal'de var.
  - Problar tek sekmelidir ve işlemcide hesaplanır. Sürekli hareket eden opak nesne varsa
    hesap arka planda art arda yinelenir: bir çekirdek meşgul kalır, ışık bir hesap geriden
    gelir.

---

# CrowEngine — 3D DOĞA SAHNESİ (PROSEDÜREL MODELLER)

Kristal Vadisi örneğine gerçekçi bir doğa sahnesi: `templates/kristal3d/Doga.json`. Sabah
güneşinde göl kıyısı, çiçekli çayır, ormanlı tepeler ve karlı dağlar. Modellerin hepsi
`tools/make_nature_scene.py` ile prosedürel üretildi. Araç bağımlılıksız Python'dur ve aynı tohumla
aynı dosyaları üretir.

- **Arazi** (`Models/Doga/Arazi.glb`): 1,8 × 1,8 km, 256 × 256 köşe. Izgara merkezde sık
  (~0,9 m), kenarda seyrektir (~20 m). İçinde göl çanağı, gürültüyle girintili kıyı, fBm tepeler
  ve sırtlı (ridged) gürültüyle dağlar var. Köşe rengi yükseklik, eğim ve gürültüden gelir:
  - çimen (yeşil ↔ kuru)
  - ormanın altı koyu yeşil (uzaktan sık orman görünür)
  - kıyıda kum ve çamur
  - dik yamaçta kaya, yüksekte kar
- **Bitkiler ve kayalar:**
  - 3 çam: dallanan, uçları sarkan kat kat koniler.
  - 2 yapraklı ağaç: dallar ve gürültüyle şişirilmiş yaprak kümeleri; tacın içine bakan
    yapraklar koyu.
  - 2 çalı.
  - 3 kaya: gürültüyle oyulmuş, dibi gömülü, üstü yosunlu.
  - Ot ve çiçek kümeleri: yapraklar iki yönlü üçgenler, iki yanı aynı ışığı alır.
  - Yaprak kümelerinin normalleri dışa bükülür; ışık yumuşak ve hacimli düşer.
- **Köşe renkleri:** motor bunları doğrusal 8 bit saklar. Her modelin renkleri en parlak kanal
  1'e yaklaşana kadar büyütülür, malzemenin `baseColorFactor`'ı aynı oranda küçültür. Böylece koyu
  yapraklarda kademelenme olmaz.
- **Yerleşim araziye göre:** ağaçlar orman lekelerine konur (dik yamaç, göl ve kar dışında).
  Kıyıya kayalar gelir, bir kısmı suda. Kameranın önündeki çayırda 950 ot ve çiçek kümesi var.
  Sahnede toplam 1731 nesne (616 ağaç, 110 çalı, 48 kaya).
- **Ortam:** fiziksel gök, üstel sis + hacimsel ışık, otomatik pozlama, bloom, TAA, gölde ekran
  yansımaları (göl pürüzsüz koyu bir düzlem), 4 kademeli gölge (180 m), ortam gölgesi.
- **Ölçümler** (Release, Apple M4, 1920 × 1080, 200 kare): Metal 10,4 ms, Vulkan 11,4 ms,
  OpenGL 12,7 ms. Metal ↔ Vulkan ortalama fark 0,12/255, Metal ↔ OpenGL 0,26/255.
- **Sınırlar:**
  - Uzak dağların üçgenleri (~10–20 m) siluette seçilebilir.
  - Su düz bir ayna; dalga ve normal haritası yok.
  - Yapraklar opak geometri; alfa testli yaprak kartı yok.
  - Doku yok, renk köşelerde.
- **Boyut:** modeller 3,0 MB, sahne 748 KB. Baseline testine sahnenin altın dosyası eklendi.

---

# CrowEngine — 3D VİTRİN SAHNESİ

Kristal Vadisi örneğine yeni bir sahne: `templates/kristal3d/Vitrin.json`. Yeni 3D özelliklerinin
hepsi gerçekçi bir sahnede bir arada. Sahnede akşam güneşi, sisli sütunlu galeri, ıslak taş zemin,
42 ışık (güneş, 20 fener, 5 kristal, 16 mum), parlayan kristaller, iki krom küre ve Robot modeli
var. Ayarlar: fiziksel gök, üstel sis + hacimsel ışık, otomatik pozlama, bloom, TAA, ekran
yansımaları, 4 kademeli gölge ve ortam gölgesi.

- **Ölçümler** (Release, Apple M4, 1920 × 1080, `CrowEngineRender3DBench --scene
  templates/kristal3d/Vitrin.json`, 200 kare, GPU dahil):

  | Arka uç | Hepsi açık | Yeni özellikler kapalı |
  |---|---|---|
  | Metal | 7,9 ms | 3,2 ms |
  | Vulkan | 8,3 ms | 3,5 ms |
  | OpenGL | 10,1 ms | 3,9 ms |

  "Kapalı": FXAA; bloom, otomatik pozlama, hacimsel ışık ve yansıma yok (ışıklar, gölgeler,
  sis ve ortam gölgesi aynı). Kümelenmiş aydınlatma kapatılınca Metal'de 10,2 ms: 42 ışıkta
  kümeleme 2,3 ms kazandırır.
- **Arka uçlar aynı görüntüyü verir:** Metal ↔ Vulkan ortalama fark 0,03/255 (en büyük 7),
  Metal ↔ OpenGL 0,06/255 (en büyük 16); 8 birimi aşan piksel yok.
- **Görülen kusur:** krom kürenin alt yarısında (eğri, ayna gibi yüzey) yansıma adımlarının
  titremesi TAA'dan sonra da hafif gürültü olarak kalıyor.
- Baseline testine sahnenin altın dosyası eklendi (`tests/golden/templates/kristal3d/Vitrin.json`).

---

# CrowEngine — 3D EKRAN UZAYI YANSIMALARI (SSR)

3D'de yeni **ekran yansımaları**: parlak ve metalik yüzeylerde ekranda görünen nesneler
yansır (cilalı zemin, su birikintisi, metal). Yansıma, gök/ortam yansımasının yerine yalnız
ışının çarptığı yerde geçer; pürüzlü yüzeyde bulanıklaşır, belirlenen pürüzlülüğe doğru söner.
Sahne ayarı "3D ortam" → *Ekran yansımaları* (*Yansıma uzaklığı*, *Yüzey kalınlığı*, *En
pürüzlü yüzey*); açılınca 3D HDR ve derinlik ön geçişiyle çizilir. Üç arka uçta (Metal /
OpenGL / Vulkan) testlerin bütün sonuçları aynıdır.

- **İzleme ana geçişte:** ışın, normal haritalı gerçek normal ve pürüzlülükle mesh
  shader'ında yürütülür; saydam yüzeyler de yansıtır. Ön geçişin derinliğinde ekran uzayında
  yürür (titremeli izdüşümle, ön geçişle aynı ızgara). Derinlik izdüşümün z satırıyla görüş
  uzaklığına çevrilir (perspektif ve ortografik); gök sonsuz uzakta sayılır.
- **Adımlar:** ışın yakın düzlemde ve ekran kenarında kırpılır. En çok 48 adım; adımlar başta
  birer piksel, sonra karesel büyür (k. adım ışının (k / (n + 1))² kadarı). İlk deneme sabit
  adımlıydı: ekranı boydan boya geçen ışında adım ~17 piksele çıkıyor, küplerin üst
  yarısına giden ışınlar küpün üstünden atlıyordu (zeminde benekli yansıma). Adımların başı
  piksel başına titrer (TAA'da kareyle değişir).
- **Çarpma:** ışın önceki adımda yüzeyin önündeyken bu adımda ardına geçer ve önceki konumu
  yüzeyin kalınlık payı içindedir. İnce cismin arkasından geçen ve cismin içine arkadan giren
  ışın sayılmaz. Çarpma 5 kez ikiye bölünerek inceltilir.
  - Başlangıç pikselinin derinliği yüzeyin kendisidir, ikiye bölmede orası önünde sayılır.
    Önceki hâlde temas çizgisinde (küpün zemine oturduğu yer) çarpma zemine kayıyordu ve
    yansıma her iki pikselden birinde yoktu.
  - Renk, derinliği çarpılan pikselin merkezinden okunur. Çarpma iki pikselin sınırındayken
    komşunun rengi karışıyordu: aynanın kırmızısı 255 yerine 190.
- **Kaynak:** görüşün önceki karesinin HDR rengi (TAA'dan, yoksa ana geçiş ve hacimsel
  ışıktan sonra; ton eşleme ve çizgilerden önce). Görüş başına mip zincirli bir hedefe
  kopyalanır. Çarpma noktası o karenin titremesiz VP'siyle kaynağa taşınır (kamera hareketi),
  renk ön-çarpılmışlıktan ve kaynağın pozlamasından çıkarılır (sahne birimi).
  - Pürüzlülük, koninin ekrandaki izi kadar mip düzeyi seçer: log2(2α · çarpmaya uzaklık).
  - Güven pürüzlülükle, ekran kenarında (çarpma ve önceki konum), ışın boyunun son
    çeyreğinde ve yüzeye dönen ışında söner.
  - Kaynak yalnız görüşün bir önceki çiziminde aynı boyda yazıldıysa kullanılır. Yeni görüş,
    boy değişimi ve `Renderer3D::resetTemporal()` sonrası ilk kare yansımasız çizilir.
- **Ortografik kamera düzeltmesi:** ana geçişte bakış yönü artık her pikselde kameranın bakış
  ekseni. Önceden kameranın konumundan hesaplanıyordu; specular ve Fresnel yanlıştı.
  Yansıma da perspektifteki gibi daralıyordu: ortografik testte 258 piksel eksikti, şimdi 17.
- **RHI:** `GraphicsDevice::createMipRenderTarget` ve `generateTargetMips` üç arka uçta.
  Metal'de blit mipmap; OpenGL'de `glGenerateMipmap`; Vulkan'da düzey düzey blit, ilk düzeyin
  ayrı ek görünümü. Vulkan, BLIT ve doğrusal süzme desteği yoksa hedefi kurmaz (uyarı).
  `Pass3DDesc::reflection` / `reflectionDepth`; ana geçişe 8 (derinlik) ve 9 (yansıma) doku
  bağları. `Frame3DUniforms` 3296 → 3360 bayt. `Renderer3D::Stats::reflections` eklendi.
- **Sahne dosyası ve editör:** `environment3D.reflections: {enabled, distance, thickness,
  roughness}`. Varsayılansa yazılmaz; okunurken aralığa kıstırılır. Editörde *Ortam gölgesi*
  ile *Kenar yumuşatma* arasında. İngilizce katalog güncel.
- **Ölçümler** (Release, Apple M4, 1920 × 1080, `CrowEngineRender3DBench`: 2000 nesne, kare
  ortalaması GPU dahil):

  | Arka uç | SSR kapalı (`full`), önceki commit → bu | `hdr` | `ssr` (en kötü durum) |
  |---|---|---|---|
  | Metal | 2,75–2,79 → 2,80–2,81 ms | 3,79–3,80 ms | 9,67–9,68 ms |
  | Vulkan | 2,82–2,87 → 2,83–2,88 ms | 4,13 ms | 10,38 ms |
  | OpenGL | 2,65–2,66 → 2,69 ms | 3,91 ms | 9,92 ms |

  `ssr` senaryosu `hdr` + yansıma + cilalı zemindir: neredeyse her piksel ışın yürütür,
  çoğu ekranın sonuna kadar. Bu en kötü durumda yansıma ~6 ms sürer. Kapalıyken
  uber-shader'ın payı %0,3–2'dir. Karşılaştırma çekimleri yansımada da iki kare çizer;
  kopyalı ↔ tekli ve kümelemeli ↔ kümelemesiz farkı üç arka uçta 0.
- **Bilinen sınırlar:**
  - Ekranda olmayan yansımaz (ekran uzayı yönteminin doğası); orada gök/ortam yansıması
    kalır.
  - Yansıma önceki kareden gelir ve yalnız kameranın hareketiyle taşınır. Hareket eden
    nesnenin yansıması bir kare geride kalır.
  - Derinlik piksel başına tek örnek: yansımanın uzak ucunda en çok bir piksel satırı
    eksik kalabilir (çarpma, derinliği başka yüzeye ait pikselin içinde).
  - İzleme tam çözünürlükte, Hi-Z yok; en kötü durumda maliyet yüksek (yukarıda). TAA'sız
    görüntüde adım titremesi uzak yansımalarda gürültü olarak görünür; en iyi sonuç TAA ile.
  - Windows CI'da (llvmpipe / lavapipe) henüz çalıştırılmadı.
- **Testler:** `CrowEngineRender3DTests` 482 → 509 kontrol (Metal / OpenGL / Vulkan,
  doğrulama katmanları açık, 0 doğrulama hatası/uyarısı). Doğru görüntü, küpün zemine göre
  aynalanmış kopyasıyla çizilen sahnedir; kırmızı bölgeler piksel piksel karşılaştırılır.
  - Ayna: 614 doğru pikselin 14'ü eksik (yalnız uzak kenar satırı). Temas çizgisi
    kesintisiz, yansıyan renk 252/255.
  - Ortografik (17 eksik), kamera hareketi (13), TAA ile yakınsamış (13). Çarpmayan ışında
    ortam yansıması birebir.
  - Pürüzlülük: 0,3'te kenar bulanık; sınırın ötesinde yansımasızla birebir. Pozlama 2:
    yansıma küple aynı (86 / 87).
  - Durum: sırayla çizilen iki görüş tek başına çizimle bit düzeyinde aynı; boy değişimi ve
    kamera kesmesinde bir kare yansımasız; saydam arka planda örtü tam.
  - Elle eklenen hatalar yakalanır: ikiye bölmede başlangıç pikseli, 1/pozlama ve önceki
    kareye taşıma. Hareket testi önce kamerayı hem kaydırıp hem döndürdüğü için taşımasız
    hâli yakalamıyordu (küp ekranda kıpırdamıyordu); şimdi küp karede ~5 piksel kayar ve
    taşımasız hâlde 101 piksel eksik çıkar.
  - world3d: gidiş-dönüş, varsayılanın yazılmaması, eski dosya ve aralık dışı değerler.

---

# CrowEngine — 3D ZAMANSAL KENAR YUMUŞATMA (TAA)

3D'de yeni kenar yumuşatma: her karede görüntü piksel altında biraz kaydırılır, kareler
birikir. Durağan görüntüde kenarlar çok örnekli çizim kadar pürüzsüzleşir, hareket eden
nesneler hızlarıyla izlenir ve iz bırakmaz. Sahne ayarı "3D ortam" → *Kenar yumuşatma* →
*TAA* (Kapalı / FXAA / TAA); seçilince 3D HDR çizilir. Üç arka uçta (Metal / OpenGL /
Vulkan) testlerin bütün sonuçları aynıdır.

- **Titreme:** Halton (2, 3) dizisinin 8 konumu, kırpma uzayında piksel altı kayma. Ön geçiş,
  ana geçiş, gök, ışık kümeleri, ortam gölgesi ve hacimsel ışık titremeli izdüşümle çizilir.
  Görüş piramidi elemesi, gölgeler ve editör çizgileri titremesizdir.
- **Hız:** derinlik ön geçişi aynı çizimde RG16F hız hedefine ekran uzayı hareketini yazar.
  Hareket, bu karenin titremesiz konumu ile önceki karenin konumu (önceki titremesiz VP ×
  önceki model matrisi) arasındaki UV farkıdır. Önceki model matrisleri görüş başına tutulur.
  Anahtar nesne + nesnedeki çizim sırasıdır: çizimler her karede aynı sırada toplanırsa
  doğrudan, sıra kayarsa bir kerelik anahtar dizini üzerinden bulunur. Yeni nesne ve geçmişsiz
  kare hareketsiz sayılır. Kopyalı ve GPU'da giydirilen çizimlerin hız boru hatları
  ayrıdır. Gökte hareket yalnız kameranın dönüşüdür. Kenarda hız 3 × 3'ün kameraya en yakın
  pikselinden alınır: öndeki yüzey taşınır.
- **Çözme (HDR'de, bloom / göz uyumu / ton eşlemeden önce):**
  - Bu karenin örneği 3 × 3 komşulukta titremeye göre Gauss ile süzülür (Blackman-Harris
    yaklaşımı). Geçmiş 5 dokunuşlu Catmull-Rom ile taşınır.
  - Geçmiş, komşuluğun YCoCg + örtü (4 boyutlu) ortalama ± γσ kutusuna kırpılır (γ = 1).
  - Karışım parlaklıkla ağırlıklıdır (Karis 2014). Ağırlık ön-çarpılmış renge ve örtüye
    birlikte uygulanır, bu yüzden saydam arka planda boş örnek kenarı karartmaz.
    Önceki deneme rengi sıkıştırıp örtüyü ayrı tutuyordu: 2D'nin üstündeki kenarda kırmızı
    255 → 233 koyu saçak verdi. Opak pikselde örtü tam 1 kalır.
  - Yeni örneğin payı durağanda 0,04 (Unreal'ın varsayılanı). Geçmiş sıfırdan başlayınca pay
    1 / (n + 1): ilk 8 karede eşit ağırlıklı ortalama. Kare başına 32 piksel ve üstü
    harekette pay 0,2'ye çıkar, yeniden örneklenen geçmiş bulanıklaşmaz.
  - Kutunun σ tabanı 1e-7. 1e-5 iken tümüyle siyah komşulukta geçmiş sıfıra değil 1e-5'e
    kırpılıyordu; ekranın 2.2 üssünde bu, hareketin ardında 1–2 birimlik soluk iz
    bırakıyordu.
- **Görüş başına geçmiş:** editörün sahne ve oyun görünümü, bölünmüş ekran ayrı geçmiş taşır.
  Görüş durumu (göz uyumu da) artık sahnenin adresine değil yeni `Scene::serial()` kimliğine
  bağlı: silinen sahnenin yerine aynı adreste kurulan sahne onun pozlamasını ve geçmişini
  devralıyordu. Boy değişince geçmiş yeni boyda sıfırdan başlar.
  `Renderer3D::resetTemporal()` kamera kesmesinde geçmişi sıfırlar. Hız hedefi ya da geçmiş
  kurulamazsa FXAA'ya düşülür. Hız eklenmiş derinlik hedefi düz derinlik için de kullanılır:
  aynı boyda TAA'lı ve TAA'sız görüşler hedefi her karede yeniden kurdurmaz.
- **RHI:** `GraphicsDevice::createVelocityTarget` (RG16F renk + örneklenebilir D32) ve
  `ScreenPass3D::Temporal`. `Frame3DUniforms` 3216 → 3296 bayt (önceki titremesiz VP,
  titreme). Hız shader'ları GLSL/SPIR-V'de üç köşe (düz / giydirilmiş / kopyalı) ve bir parça
  aşaması, MSL'de karşılıkları. Vulkan'da hız boru hatları yalnız okudukları köşe
  özniteliklerini bildirir (doğrulama katmanı uyarısız). `tools/compile_shaders.sh` girdileri
  birden çok tanım alır (`kaynak:Sembol:TANIM,TANIM`). `Renderer3D::Stats::temporal` ve
  `moving` eklendi.
- **Sahne dosyası ve editör:** `environment3D.antialias: "taa"`. Bilinmeyen ad şema hatası
  verir. Editörde *Kenar yumuşatma* üç seçenekli, araç ipucu FXAA ile TAA'yı karşılaştırır.
  İngilizce katalog güncel.
- **Ölçümler** (Release, Apple M4, 1920 × 1080, `CrowEngineRender3DBench --only full|taa`:
  2000 nesne, gölge 4 kademe, ortam gölgesi; dönüşümlü 2 × 300 kare, kare ortalaması GPU
  dahil):

  | Arka uç | FXAA (LDR) | TAA (HDR) | Fark |
  |---|---|---|---|
  | Metal | 2,78–2,81 ms | 3,65–3,66 ms | ~0,85 ms |
  | Vulkan | 2,88–2,91 ms | 3,70–3,93 ms | ~0,9 ms |
  | OpenGL | 2,88–3,05 ms | 4,08–4,20 ms | ~1,2 ms |

  Fark HDR hattına geçişi de içerir (RGBA16F sahne, çözme geçişi). İşlemcide en iyi kare
  0,04–0,06 ms uzar. Ölçüm aracına `taa` senaryosu eklendi; karşılaştırma çekimleri geçmişi
  sıfırlayıp iki kare çizer: iki yol aynı girdiyi görür. Sekiz senaryonun hepsinde iki
  karşılaştırma da üç arka uçta 0 fark.
- **Bilinen sınırlar:**
  - Kesik (alfa testli) ve saydam yüzeyler ile 3D parçacıklar hız geçişinde yok. Ardlarındaki
    opak yüzeyin ya da göğün hareketiyle taşınırlar; kırpma izi sınırlar, ama hızlı
    hareket eden saydam nesne hafif bulanabilir.
  - Giydirilmiş modelde pozun (animasyonun) hareketi hızda yok, yalnız nesnenin hareketi var.
  - Piksel altı ayrıntı (ince çizgi, dönük karenin köşe ucu) bazı titreme konumlarında hiç
    örneklenmez: kutu çöker, geçmiş kırpılır, böyle pikseller titreyebilir. Ölçülen: 16
    karede piksellerin %98,2'si 4 birimden az oynar, en geniş aralık bir köşe pikselinde
    36/255. Komşuluk kırpmalı TAA'nın bilinen sınırıdır.
  - Parlaklık ağırlığı, parlak-karanlık kenarı doğrusal ortalamadan koyu verir (beyazın
    siyah üstünde %50 örtüsü doğrusal 0,333, doğrusu 0,5). Bu, Unreal'daki gibidir; doğrusal
    ve ekran uzayı ortalaması arasında kalır.
  - Ortam gölgesi ve hacimsel ışığın titreme deseni karelerde dönmez: TAA onlara henüz ek
    örnek kazandırmaz. Keskinleştirme geçişi yok.
  - Windows CI'da (llvmpipe / lavapipe) henüz çalıştırılmadı.
- **Testler:** `CrowEngineRender3DTests` 452 → 482 kontrol (Metal / OpenGL / Vulkan, doğrulama
  katmanları açık, 0 doğrulama hatası/uyarısı).
  - Durağan: 4 × 4 süper örneklemeye göre kenar sapması TAA'sız 84,6, ilk kare 30,8,
    yakınsamış 24,7; düz bölgeler birebir.
  - Hareket: tam sayı ve kesirli hızla taşınan kare, kamera hareketi ve kameraya bağlı nesne,
    GPU'da giydirilen model. Hareketli kenar durağan kadar doğru, siyah zeminde iz tam 0.
  - Diğerleri: sırayla çizilen iki görüş (tek başına çizimle bit düzeyinde aynı); çizgiler
    (TAA'sız çizimle birebir); boy değişimi; saydam arka plan (koyu saçak yok); bloom ve göz
    uyumuyla birlikte.
  - Elle bozma denemelerinin hepsini yakalar: titreme işareti ters (ilk kare 41,2, titreme 3
    kat), hız sıfır ya da ters (hareketli kenar 97–99), σ tabanı 1e-5 (iz), örtüsüz
    sıkıştırma (koyu saçak).
  - `world3d`: "taa" gidiş-dönüş, bilinmeyen ad reddi. macOS'ta Debug CTest 47/47.

---

# CrowEngine — 3D HACİMSEL GÜNEŞ IŞIĞI (HUZMELER)

Sis artık güneşin ışığını da saçar: cisimlerin gölgesi havada karanlık kalır, aradan sızan
ışık huzme olarak görünür; güneşe doğru bakınca pus parlar. Sahne ayarı "3D ortam" → *Sis* →
*Hacimsel ışık* (*Huzme gücü*, *Yönlülük*, *Huzme uzaklığı*); açıkken 3D HDR çizilir. Üç arka
uçta (Metal / OpenGL / Vulkan) testlerin bütün sonuçları bit düzeyinde aynıdır.

- **Yöntem (tek saçılım):** L = güneş · HG(cos θ, g) · ∫ görünürlük dF; F, yüzeylerin
  sisiyle aynı sis çarpanıdır (üstel ya da doğrusal), HG Henyey–Greenstein fazı. Ön geçişin
  derinliğinden yarım çözünürlükte her piksel için ışın kurulur (kameradan, ortografikte
  yakın düzlemden yüzeye; gökte huzme uzaklığına). Işın güneşin son gölge kademesinin sonuna
  kadar 16 adımla, 4 × 4 titremeyle yürünür; görünürlük kademe atlasından tek
  karşılaştırmalı örnek (kademe görüş derinliğine göre). Gölge uzaklığının ötesi ve gölgesiz
  güneş için integral analitiktir (yürüyüş yok). Üstel siste adım ağırlığı geçirgenliğin
  yinelemesiyle bulunur (adım başına `exp` yok).
- **Bulanıklık ve büyütme, ışın uzunluğuna taşıyarak:** yürüyüş (∫ görünürlük dF, ışının
  sonundaki görünürlük, ışın uzunluğu) yazar. 5 × 5 bulanıklık ve tam boya büyütme, uzunluğu
  yakın komşuların sonucunu pikselin kendi ışınına birinci dereceden taşıyarak ortalar:
  I + v_son · (F(L) − F(L_komşu)). Işının sonu tam aydınlık ya da tam gölgedeyse kesindir;
  sıyırarak bakılan zeminde uzaklık farkı sapma yaratmaz (düzlem tahminli derinlik
  bulanıklığı testte 12 birim sapma veriyordu, şimdi ≤ 3). Faz ve renk tam çözünürlükte,
  pikselin kendi yönüyle uygulanır. Titreme deseni 4 × 4 sihirli kare: her satır ve sütun
  dört çeyreği birer kez içerir, ortalaması tam yarım adımdır; bulanıklık yalnız bir yönde
  yapılabildiğinde de sapmasızdır (Bayer deseninde satır ortalaması 0,95, bunda 0,48 birim).
- **Saydam arka plan:** saçılan ışık örtüyle çarpılarak eklenir (yeni karışım
  `addByCoverage`: rgb · hedefin alfası, alfa değişmez). Örtülmeyen yere ışık eklenmez (2D
  görünür), çözme geçişinin örtüye bölmesi ışığı büyütmez; yarı saydam cam örtüsü kadar
  ışık alır.
- **RHI:** `ScreenPass3D::Volumetric / VolumetricBlur / VolumetricApply`,
  `ScreenPass3DDesc::shadowMap` (karşılaştırmalı örnekleyici: OpenGL birim 4, Metal
  `texture(4)`, Vulkan bağ 5; MoltenVK `mutableComparisonSamplers` desteklemediği için
  Vulkan'da örnekleyici küme düzenine sabit) ve `addByCoverage`. `Screen3DUniforms` 176 →
  496 bayt (kademe matrisleri ve karoları). `Renderer3D::Stats::volumetric`.
- **Sahne dosyası:** `environment3D.volumetric {enabled, intensity, anisotropy, distance}`,
  yalnız varsayılandan farklıysa yazılır. Okurken kıstırılır (güç 0–16, yönlülük −0,9–0,9,
  uzaklık 1–10000 m; sayı olmayan değer varsayılana döner). Eski dosyalarda kapalıdır.
- **Ölçümler** (Release, Apple M4, 1920 × 1080, `CrowEngineRender3DBench --only
  fog|volumetric`: aynı sahne, 2000 nesne + 9 yüksek sütun, alçak ve karşıdan güneş, gölge 4
  kademe, üstel sis 0,02, HDR + bloom + otomatik pozlama; dönüşümlü 2 × 300 kare; kare
  ortalaması GPU dahil):

  | Arka uç | Sis | Sis + hacimsel ışık | Hacimsel ışığın payı |
  |---|---|---|---|
  | Metal | 3,68–3,69 ms | 4,70–4,72 ms | ~1,0 ms |
  | Vulkan | 4,00–4,02 ms | 5,27–5,28 ms | ~1,27 ms |
  | OpenGL | 3,73 ms | 5,01–5,05 ms | ~1,3 ms |

  İşlemcide en iyi kare 0,0–0,1 ms uzar. 32 adımdan 16'ya inmek ve üstel siste yineleme,
  Metal'de payı ~1,45 ms'den ~1,0 ms'ye indirdi; titreme ve bulanıklıkla düz bölgede ışın
  başına 256 alt örneğe denk düşer.
- **3D ölçüm aracı:** yeni `fog` ve `volumetric` senaryoları (aynı sahne). Senaryoların
  sahneleri koşu boyunca yaşar: göz uyumunun durumu sahnenin adresine bağlı olduğundan aynı
  adreste kurulan yeni sahne öncekinin pozlamasını devralıyordu; `--compare` hacimsel
  senaryoda uyum sürerken 17–26 fark gösteriyordu (tek başına 0). Şimdi yedi senaryonun
  hepsinde iki karşılaştırma da üç arka uçta 0 fark.
- **Bilinen sınırlar:** yalnız güneş (ilk gölgeli yönlü ışık; yoksa ilk yönlü ışık); nokta ve
  spot ışıkların hacimsel ışığı yok. Sis her yükseklikte aynı yoğunlukta. Yarı saydam yüzeyler
  derinlik yazmadığından ışın onların ardına kadar yürür. Zamansal birikim yok: titreme deseni
  sabittir, bulanıklık çekirdeğinin yarım kaldığı derinlik kenarlarında birkaç birimlik desen
  kalabilir (TAA ile ele alınacak). Gök, sisin ortam rengini almadığı için huzme uzaklığına
  kadar yalnız güneşin saçılımını alır. Hacimsel ışık kapalı varsayılan sahneler 5b8a90d'ye
  göre %0,3–1,1 (0,01–0,04 ms) yavaş (iki sırayla dönüşümlü ölçüldü); büyük olasılıkla ekran
  geçişlerini taşıyan tek shader'ın yazmaç baskısından. Geçiş başına özelleştirme sonraki
  performans turunda. Windows CI'da (llvmpipe / lavapipe) henüz çalıştırılmadı.
- **Testler:** `CrowEngineRender3DTests` 402 → 452 kontrol (Metal / OpenGL / Vulkan,
  doğrulama katmanları açık, 0 doğrulama hatası). Sonuçlar on iki sahnede analitik integralle
  karşılaştırılır: izotropik (beklenen 148,1, ölçülen 148), g = 0,5 ileri ve geri saçılım
  (178,0 / 125,0 / 39,8 → 178 / 125 / 40), doğrusal sis, duvara çarpan ışınlar, gölge, yarık
  (6840 piksel), sıyırarak bakılan zemin (3333 piksel), ince direk (gök sızmaz), saydam arka
  plan ve yarı saydam cam, ortografik kamera, yandan güneş (uzak kademeler), gölgeli havanın
  önünde direk, güneşsiz sahne. Elle yapılan 14 bozma denemesinin hepsini yakalar: faz, gölge,
  büyütme ağırlığı, bulanıklık ağırlığı, doğrusal sis, ortografik başlangıç, üstel yineleme,
  kuyruk integrali, kademe seçimi, titreşimsiz yürüyüş, Bayer deseni, taşıma, ışın sonu
  görünürlüğü, karışım kipi. `test_world3d`: sahne dosyası gidiş-dönüşü, varsayılanın
  yazılmaması, eski dosyada kapalı oluşu, aralık dışı değerlerin kıstırılması.

---

# CrowEngine — 3D KÜMELENMİŞ AYDINLATMA (128 YEREL IŞIK)

Nokta ve spot ışık sınırı 16'dan 128'e çıktı; her piksel yalnız kendine yetişen ışıkları
hesaplar. Ayar yok, kendiliğinden çalışır. Üç arka uçta (Metal / OpenGL / Vulkan) görüntü,
bütün ışıkları her pikselde dolaşmakla birebir aynıdır (testte ve 1080p ölçümde fark 0).

- **Yöntem (Drobot 2017, Call of Duty: Infinite Warfare'ın z-kovası + karo maskesi):**
  görüş alanındaki nokta/spot ışıklar (kameraya yakın olan önce, en çok 128) işlemcide görüş
  derinliğine göre sıralanır. Ekran 24 × 16 karoya bölünür, her karo 128 bitlik bir ışık
  maskesi tutar. Görüş derinliği 64 logaritmik kovaya bölünür (kovalar ışıkların derinlik
  aralığına oturtulur), her kova örttüğü ışıkların [ilk, son] aralığını tutar. Parça
  aşaması karosunun maskesini kovasının aralığıyla keser ve kalan bitleri artan sırayla
  dolaşır; ışıklar aynı sırayla toplandığı için sonuç kaba kuvvetle birebir aynıdır. Blok
  14,6 KB'tır (GL 3.3'ün garanti ettiği 16 KB UBO sınırının altında); ışık sayısına göre
  yalnız kullanılan kısmı yüklenir.
- **Sınırlar tutucudur:** ışığın etki bölgesini saran küre (spot: koni + küresel kapak;
  45°'ye kadar tepeden ve taban çemberinden geçen küre, daha genişte taban çemberinin
  küresi) ekrana kesin dikdörtgenle yansıtılır (perspektifte teğet doğruları, Mara ve
  McGuire 2013; titreşimli ya da kaydırılmış izdüşüm ve ortografik kamera dahil). Kayan nokta
  farklarına karşı küre ve dikdörtgen biraz genişletilir, kovalara iki yanda bir kova pay
  eklenir. Kamerayı içeren ve kameranın düzlemini kesen ışıklar da doğru sınırlanır.
- **Yönlü ışıklar** eskisi gibi her pikselde (en çok 16). Gölgeli nokta/spot ışıklar
  kümelenmiş blokta da gölge atlasını kullanır (atlas yine 16 karo).
- **RHI:** `Pass3DDesc::lights` (`Lights3DUniforms`): OpenGL'de bağ 4, Metal'de parça
  aşamasında `buffer(2)`, Vulkan'da set 3 (dinamik ofset). `Renderer3D::setClusteredLights(false)`
  her ışığı her karoya ve kovaya koyar (karşılaştırma için); `Stats::clusteredLights`.
- **Ölçümler** (Release, Apple M4, 1920 × 1080, 2000 nesne, gölge 4 kademe + ortam gölgesi +
  FXAA; `CrowEngineRender3DBench --only full|lights --lights N [--unclustered]`, önceki sürüm
  aynı araçla, dönüşümlü; kare ortalaması GPU dahil):

  | Arka uç | Yerel ışıksız sahne: önce → sonra | 16 ışık: önce → sonra | 128 ışık: kümelenmiş / her pikselde |
  |---|---|---|---|
  | Metal | 2,75–3,10 → 2,75–2,91 ms (fark ölçülemez) | 4,17–4,18 → 3,55–3,56 ms | 3,89–3,90 / 14,5 ms |
  | Vulkan | 2,81–2,82 → 2,84 ms (+%1)¹ | 4,24–4,37 → 3,76–3,78 ms | 4,11–4,14 / 14,7 ms |
  | OpenGL | 2,57–2,74 → 2,60–2,80 ms (±0,05 ms) | 3,99 → 3,35–3,36 ms | 3,70 / 14,8–15,2 ms |

  ¹ 300 karelik dört dönüşümlü ölçüm; 200 karelik ilk iki ölçümde +0,10 ve +0,14 ms.

  128 kümelenmiş ışık, eski yolun 16 ışığından ucuzdur. İşlemcide 128 ışığın kümelenmesi en
  iyi karede 0,05 ms'nin altında. Dağınık küçük ışıklarda piksel başına ortalama ~3 aday ışık
  değerlendirilir (birim test, 128 ışık).
- **Düzeltme (OpenGL, eskiden beri vardı):** 3D blok halkası (4 MB) bir geçişin ortasında
  başa sarınca (`glBufferData` yeni depolama verir) geçiş boyunca bağlı kare bloğu yeni
  depolamada yoktu; bağlı aralık arabellek nesnesini gösterdiği için geçişin kalanı
  yazılmamış ya da bayat bellek okuyordu. Sabit sahnede bayat veri çoğu zaman tesadüfen doğru
  çıktığından görünmüyordu; çizim düzeni değişince (ör. kopyalı ↔ tekli) o karede gölge ve
  ortam gölgesi yanlış çıkıyordu (1080p'de piksellerin %16'sı, en büyük fark 126). Artık halka
  sarınca kare ve ışık blokları yeni depolamaya yeniden yazılıp bağlanır; bir çizimin
  blokları (nesne + giydirme) için yer birlikte ayrılır. `--compare` OpenGL'de bütün
  senaryolarda 0 fark verir.
- **3D ölçüm aracı:** yeni `lights` senaryosu (full + loş güneş + ızgaranın üstünde `--lights`
  tane nokta/spot ışık, varsayılan 128) ve `--unclustered`; `--compare` kümelemeli ↔
  kümelemesiz farkını da ölçer.
- **Bilinen sınır:** görüş alanında 128'den çok nokta/spot ışık varsa kameraya en uzak
  olanlar çizilmez (eskiden 16'dan sonrası çizilmiyordu).
- **Testler:** yeni `render_light_clusters` (CTest, başsız): sınırlayıcı küreler (1°–89°
  spot), NDC dikdörtgenleri (3000 küre; kenarlar kürenin gerçek uç değerlerinde), 250 rastgele
  sahnede ~364.000 katkı örneğinin hepsi karosunda ve kovasında (perspektif, titreşimli,
  ortografik; kamerayı içeren ve düzlemini kesen ışıklar), sıralama, 128 sınırı, yüklenen bayt,
  geçersiz girdiler; elle yapılan beş bozma denemesinin beşini de yakaladı.
  `CrowEngineRender3DTests` 372 → 402 kontrol (Metal / OpenGL / Vulkan, doğrulama katmanları
  açık, sonuçlar üç arka uçta aynı): bloğun düzeni (2. ve 4. sözcükteki ışıklar, kova
  aralığının iki ucu, karo satırının yönü, boş kova, sayı 0), 44 yerel ışıklı sahnede
  görüntüdeki 34 ışık havuzunun hepsi aydınlık, kümelemeli ↔ kümelemesiz fark 0 (perspektif,
  yakın düzlem, ortografik), geçişin ortasında halka sarması (düzeltme kaldırılınca bu
  kontrol kalır).

---

# CrowEngine — 3D HDR HATTI: BLOOM VE OTOMATİK POZLAMA

3D sahne, bloom ya da otomatik pozlama açıkken doğrusal HDR renkte çizilir; ton eşleme ve
gama ayrı bir çözme geçişinde uygulanır. Sahne ayarı "3D ortam" → *Otomatik pozlama*,
*Bloom*. Üç arka uçta (Metal / OpenGL / Vulkan) pikseller aynı; eski sahneler ikisi kapalı
(eskisi gibi LDR) açılır.

- **HDR sahne:** ana geçiş pozlanmış doğrusal sahne rengini RGBA16F hedefe yazar
  (`Frame3D::ambientGround.w` + 2). Işıksız (unlit) nesneler ve gök ekrandaki renklerinden
  ton eşlemenin tersiyle sahne birimine çevrilir; bu sayede nötr ayarda (pozlama aralığı
  0–0, bloom kapalı) görüntü LDR çizimle aynıdır (testte en büyük fark 1/255). Fiziksel gökte
  güneş diski gerçek ışınımıyla (π · renk / Ω, Ω diskin katı açısı; RGBA16F için en çok
  30.000) yazılır: bloom'un en güçlü kaynağıdır. Kayan noktalı hedef kurulamazsa (RGBA8'e
  düşülürse) bir kez uyarılır ve sahne LDR çizilir.
- **Bloom (Jimenez 2014, Call of Duty: Advanced Warfare):** sahne yarım boydan 1/64'e kadar
  en çok 6 düzeye 13 dokunuşlu süzgeçle küçültülür; ilk düzeyde Karis ortalaması tek parlak
  piksellerin (firefly) titremesini bastırır. Düzeyler 3 × 3 çadır süzgeciyle büyütülerek
  toplanır (`up = mix(down, tent(up₊₁), yayılım)`). Eşik yoktur, enerji korunur: sonuç
  `mix(sahne, bloom, güç)`; ışık ne kadar parlaksa halesi o kadar güçlüdür. Ayarlar: *Bloom
  gücü* (varsayılan 0,05), *Yayılım* (0,7).
- **Otomatik pozlama (göz uyumu):** sahnenin log-ortalama parlaklığı GPU'da her adımda 1/4'e
  küçülen zincirle 1 × 1'e indirilir (işlemciye okuma yok). Hedef EV = log2(0,18) −
  ortalama log2 L (orta gri), *En karanlıkta* / *En aydınlıkta* aralığına kırpılır. Ortalamaya
  giren log2 L aralığın 1 EV dışında kırpılır: siyah arka plan ya da güneş diski ortalamayı
  sınırsız çekmez. Saydam arka planda yalnız örtülen pikseller sayılır. Uyum EV uzayında
  üsteldir (oran 1 − e^(−dt · hız)); ilk çizimde ya da otomatik pozlama yeniden açılınca
  doğrudan hedefe geçilir, uzun bir aradan sonraki adım en çok 0,5 s sayılır. *Pozlama
  telafisi* EV olarak eklenir. Elle *Pozlama* çarpanı ayrıca uygulanır.
- **Uyum görüş başınadır** (sahne + `Renderer3D::Options::exposureView`), hedefin boyuna
  bağlı değildir: editörün sahne ve oyun görünümü aynı boyda olsa da birbirinin pozlamasını
  çekmez; panel yeniden boyutlanınca uyum sürer. Oyunun görüşü (0) kamera değişince de
  sürer; aynı sahneyi başka gözle çizen (ikinci oyuncu) kendi anahtarını verir.
- **Çözme geçişi:** bloom karışımı, pozlama, ACES ya da doğrusal ton eşleme ve gama tek
  tam ekran geçiştedir. Saydam arka planda yüzey önceden çarpılmış (premultiplied) yazılır,
  örtülmeyen kısma taşan hale alfa 0 ile eklenir (2D katmanların üstünde de parlar).
  Çözülmüş görüntü ton eşlenmiş olduğu için RGBA8 hedefte tutulur.
- **Editör çizgileri** (ızgara, gizmo, seçim) çözmeden sonra, sahnenin derinliğiyle ekran
  renginde çizilir: renkleri pozlamayla değişmez, bloom almaz.
- **RHI:** ekran geçişleri iki ek doku girişi (`aux`) ve renk + derinlik hedefi (derinlik
  okunmaz, yazılmaz) alır; yeni geçişler `BloomDown`, `BloomUp`, `Luminance`, `Adapt`,
  `Resolve`, `Copy`. Bağlı hedefin kendi dokusu girişte beyaz okunur (geri besleme yok).
- **Ölçümler** (Release, Apple M4, 1920 × 1080, 2000 nesne, 4 kademe gölge + ortam gölgesi +
  FXAA + fiziksel gök; `CrowEngineRender3DBench --only physical|hdr`, kare ortalaması GPU
  dahil):

  | Arka uç | Kare: HDR kapalı → bloom + otomatik pozlama | Yalnız bloom | Yalnız otomatik pozlama |
  |---|---|---|---|
  | Metal | 3,0 → 3,8 ms | +0,57 ms | +0,25 ms |
  | Vulkan | 3,2 → 3,9 ms | +0,56 ms | +0,22 ms |
  | OpenGL | 2,8 → 3,7–4,1 ms | +0,75 ms | +0,50 ms |

  En iyi karede CPU maliyeti Metal'de ~0,15 ms, Vulkan'da ~0,05 ms; OpenGL'de ~0,3 ms (macOS GL
  sürücüsünün hedef değişimi başına yükü, p50'de GPU beklemesiyle ~1,5 ms).
- **3D ölçüm aracı:** yeni `hdr` senaryosu (physical + bloom + otomatik pozlama) ve `--shot
  dosya.png` (ölçümden sonraki kareyi yazar).
- **Bilinen sınır:** HDR'de derinlik testli editör çizgileri saydam nesnelerden sonra
  çizilir (LDR'de önce): camın ardındaki ızgara kısılmaz.
- **Testler:** `CrowEngineRender3DTests` 305 → 372 kontrol (Metal / OpenGL / Vulkan, Metal ve
  Vulkan doğrulama katmanları açık; üç arka uçta sonuçlar aynı): renk geçişli gök (ACES ve
  doğrusal) ile fiziksel gök + siste nötr HDR = LDR ve çizgiler aynı renkte; bloom halesi dört
  yöne simetrik, uzaklıkla söner, yayılımla daralır, FXAA ile ve saydam arka planda aynı;
  otomatik pozlama karanlık sahneyi aydınlatır, aydınlığı karartır ve ikisi aynı parlaklığa
  uyar; aralık sınırı ve telafi elle pozlamayla birebir; uyum zamanla tek yönlü ilerler,
  sonu doğrudan hedefle aynı, süre 0'da değişmez; aynı boydaki iki görüş birbirinin
  pozlamasını çekmez (ortak durumla bu kontrol kalır). `CrowEngineWorld3DTests` 96 → 98 (sahne
  dosyası: yeni alanlar gidip gelir, varsayılanlar yazılmaz, eski dosyada ikisi kapalı).

---

# CrowEngine — 3D KOPYALI ÇİZİM (INSTANCING) VE 3D ÖLÇÜM ARACI

Aynı mesh'in birçok nesnesi tek çizim çağrısıyla çizilir; 8000 nesnelik gölgeli sahnede
çağrılar 19.247'den 309'a iner. Kendiliğinden çalışır (ayar yok), üç arka uçta görüntü tek
tek çizimle birebir aynıdır.

- **Kopyalı çizim** (`GraphicsDevice::drawMesh3DInstanced`, Metal / OpenGL / Vulkan): bir
  çağrıda en çok 64 kopya; her kopyanın nesne bloğu (dönüşüm, normal matrisi, renk, materyal,
  ışıma, UV) kendinedir, yani renkleri ve materyal değerleri farklı nesneler de birleşir.
  Shader'larda yeni `INSTANCED` varyantı: blok dizisi (64 × 192 bayt = 12 KB, UBO'nun garanti
  edilen 16 KB'ına sığar), köşe aşamasında kopya numarası, parça aşamasına düz aktarılır.
  Metal'de bloklar karenin arenasına, Vulkan'da uniform halkasına (dizi boyunda ayrı bağ),
  OpenGL'de uniform halkasına (`glDrawElementsInstanced`) yazılır.
- **Renderer3D gruplaması:** gölge kademeleri, nokta/spot gölge atlası ve derinlik ön geçişi
  nesneleri yalnız mesh aralığı ve ayıklamaya göre; ana geçiş ayrıca dokulara, örnekleyiciye
  ve karışım/derinlik durumuna göre gruplar. Sıralama sıkışık (anahtar, uzaklık, sıra)
  üçlüleriyle yapılır. Ana geçişte önden arkaya sıra korunur: uzaklığın log2 kovası önce,
  grup kovanın içinde (erken derinlik testi bozulmaz). Giydirmeli (GPU skin) ve işlemcide
  bükülmüş mesh'ler, saydam nesneler tek tek çizilir. `CROWENGINE_INSTANCING=0` aynı sırayla
  tek tek çizer (karşılaştırma için).
- **OpenGL hızlandı:** 3D nesne blokları `glBufferSubData` yerine eşitlemesiz map ile yazılıyor
  (2D halkası gibi). macOS sürücüsü `glBufferSubData`'da her çizimde GPU'yu bekliyordu:
  8000 nesnede kare 1553 ms'den 17,8 ms'ye (kopyalı çizimle 4,2 ms) iner.
- **Çizim sayacı gerçek çağrıları sayar:** `Renderer3D::Stats::drawCalls` (gölge + ön geçiş +
  ana); Profiler'ın draw call değeri 3D için bunu gösterir. Nesne sayıları (`draws`,
  `shadowDraws`, `depthDraws`) değişmedi.
- **3D ölçüm aracı** `CrowEngineRender3DBench`: 1920 × 1080 ekran dışı hedefte ızgara
  sahnesi (`--count`; senaryolar full, noshadow, physical) ya da bir sahne dosyası
  (`--scene`), CPU p50 / en iyi, kare ortalaması (GPU dahil), nesne ve çağrı sayıları.
  `--compare` kopyalı ve tekli çizimin görüntüsünü piksel piksel karşılaştırır.
- **Ölçümler** (Release, Apple M4, 8000 nesne, 4 kademe gölge + ortam gölgesi + FXAA;
  kare ortalaması GPU dahil, CPU = SceneRenderer içinde en iyi kare):

  | Arka uç | Kare: önce → kopyalı | CPU: önce → kopyalı | Çağrı |
  |---|---|---|---|
  | Metal | 6,7 → 4,9 ms | 5,0 → 2,3 ms | 19.247 → 309 |
  | Vulkan | 6,8 → 5,0 ms | 2,8 → 1,9 ms | 19.247 → 309 |
  | OpenGL | 17,8 → 4,2 ms | 17,2 → 1,8 ms | 19.247 → 309 |

  Kopyalı çizimle kare GPU'ya bağlı kalır: ana iş parçacığı GPU'yu bekler, bu yüzden CPU p50
  değeri en iyi değerden belirgin oynaktır. Kalan CPU işinin çoğu nesne toplama (Euler →
  matris, materyal) ve sıralamadır.
- **Testler:** `CrowEngineRender3DTests` 288 → 305 kontrol (Metal / OpenGL / Vulkan, Metal ve
  Vulkan doğrulama katmanları açık). Cihaz düzeyinde 100 kopya (iki parçaya bölünür) tek
  tek çizimle birebir aynı; giydirmeli, bloksuz ya da sıfır kopyalı çağrı çizmez. Sahne
  düzeyinde gölgeli güneş, gölgeli nokta ışık, ortam gölgesi, iki doku grubu, kesikli,
  saydam, çift yüzlü ve GPU'da giydirilen nesnelerden oluşan sahnede görüntü birebir aynı,
  çağrılar 710 → 78. Kristal Vadisi sahnesi (`--scene … --compare`) üç arka uçta birebir
  aynı, çağrılar 186 → 58.

---

# CrowEngine — FİZİKSEL GÖKYÜZÜ

Gök, ilk güneşin (yönlü ışık) yüksekliğine göre atmosferin saçtığı ışıktan hesaplanır:
öğlen derin mavi tepe ve beyazımsı ufuk, gün batımında turuncu ufuk ve kızıl güneş,
alacakaranlık, gece. Sahne ayarı "3D ortam" → *Fiziksel gök* (arka plan Gökyüzü); üç arka
uçta aynı sonuç, eski sahneler kapalı açılır.

- **Atmosfer modeli** (`Engine/Renderer3D/PhysicalSky`; Bruneton 2017 ve Hillaire 2020 —
  Unreal Engine'in "Sky Atmosphere"ının modeli, katsayılar ikisinin varsayılanı): Rayleigh
  saçılması, Mie saçılması (Cornette-Shanks evresi, güneşin çevresindeki parlama), ozon
  soğurması (alacakaranlıkta tepenin mavisi); 6360 km'lik gezegen, 60 km atmosfer. Güneş
  ışığının bir noktaya ulaşan oranı Bruneton'un parametrelemesiyle ön hesaplanmış 64 × 256
  tablodan okunur (gezegenin gölgesi dahil). **Çoklu saçılma** Hillaire'in yöntemiyle: ikinci
  saçılma küre üzerinde 64 yönle integrallenir, sonrakiler geometrik seriyle (1/(1−f))
  toplanır, sonuç 32 × 32 tablodur; zeminden yansıyan ışık dahildir. Görüş ışınları enerjiyi
  koruyan segment integraliyle yürür (göğe 24, yere 8 adım). Ufkun altında zemin, yerin
  rengiyle güneş ve gökten aydınlanır, aradaki hava onu sisler.
- **Birimler fiziksel:** gök, güneş ışığının şiddetiyle orantılı parlar (atmosferin üstündeki
  ışınım = π · şiddet / tepedeki geçirgenlik; motorun ışık birimi ışınım/π). Gök sahnenin
  pozlaması ve ton eşlemesiyle ekrana çevrilir; *Parlaklık* çarpanı (1 = fiziksel) sanatsal
  ayar içindir.
- **Güneş ışığı atmosferden geçer:** yönlü ışığın rengi geçirgenliğin tepedekine oranıyla
  çarpılır — öğlen değişmez, 5°'de turuncu ve zayıf, ufkun altında söner (gölge geçişi de
  atlanır). Güneş diski bu renkte, ufkun altında çizilmez.
- **Gökten ışık ve yansıma tutarlı:** dağınık ortam ışığı (SH9) ekrandaki ton eşlenmiş
  renklerden değil sahne parlaklığından hesaplanır; yansımada doku rengi shader'da sahne
  birimine geri çevrilir (2.2 üssü, ACES'in tersi, pozlamaya bölme): ayna zemin göğü göğün
  kendisiyle aynı renkte gösterir, ton eşleme iki kez uygulanmaz.
- **Sis göğün rengini alır (hava perspektifi):** fiziksel gökte sisin rengi göğün o yöndeki
  rengidir; uzaktaki nesneler her saatte göğe karışır (gün batımında turuncu, gece karanlık).
- **Performans:** gök 256 × 128 panoramaya motorun iş parçacığı havuzunda üretilir (Apple
  Silicon'da 4 işçiyle ~4.4 ms) ve yalnız güneşin yüksekliği değişince yenilenir — ufka 10°'den
  yakınken 0.25°, yukarıda 1° adımla; güneş yatayda dönünce yalnız doku döner. Pus ya da yer
  rengi değişince çoklu saçılma tablosu yeniden kurulur (~10 ms); ilk kullanım ~25 ms.
- **Ayarlar:** *Fiziksel gök*, *Pus* (havadaki toz/nem; 1 = açık hava), *Parlaklık*, *Yer*
  (zeminin rengi), *Güneş diski* ve *Disk boyu*. Sahne dosyasında `sky.physical`, `sky.haze`
  (yalnız varsayılandan farklıysa).
- **Testler:** `CrowEngineRender3DTests` 258 → 288 kontrol (Metal / OpenGL / Vulkan, Metal ve
  Vulkan doğrulama katmanları açık; üç arka uçta pikseller aynı): öğlen gökü tepede mavi,
  ufukta açık; gün batımında disk ve çevresi turuncu, gök güneşin yönüne göre simetrik;
  güneş yalnız yatayda dönünce gök yeniden üretilmez; alçak güneşin ışığı turuncu, ufkun
  altındaki güneş ışık ve gölge geçişi vermez; gökten ışık zemini mavimsi yapar; ayna zemin
  göğü göğün rengiyle yansıtır (2/255); sisli uzak zemin göğe karışır. `CrowEngineWorld3DTests`
  +18 kontrol (atmosfer modeli: Rayleigh mavisi, ufkun beyazlığı, gün batımı, pus, güneşin
  rengi, gece/alacakaranlık, panoramanın yönü ve simetrisi, ışınım; sahne dosyası).

---

# CrowEngine — 3D GÖRÜNTÜ KALİTESİ: ORTAM GÖLGESİ, KENAR YUMUŞATMA, KADEMELİ GÖLGE

Üç arka uçta (Metal / OpenGL / Vulkan) aynı sonuç; hepsi sahne ayarı "3D ortam"dan açılıp
kapanır, sahne dosyasına yalnız varsayılandan farklıysa yazılır (eski sahneler yeni
varsayılanlarla açılır).

- **Ortam gölgesi (GTAO, Jimenez 2016 / XeGTAO dilim–ufuk integrali):** görünen opak
  nesnelerin derinliği ayrı bir ön geçişte çizilir; derinlikten görüş uzayı konumu ve
  normali kurulur, her pikselde 3 dilim × 4 adımla iki yöndeki ufuk açısı bulunur ve kosinüs
  ağırlıklı görünürlük analitik olarak integrallenir. Yarım çözünürlükte hesaplanır, 4 × 4
  titreme deseni derinliğe/yüzey düzlemine duyarlı 5 × 5 bulanıklıkla söner, ana geçiş onu
  çift doğrusal büyütür. Yalnız dolaylı (ortam) ışığa uygulanır: dağınık ışığa çoklu sekme
  düzeltmesiyle, yansımaya Lagarde'ın yansıma gölgesiyle; doğrudan ışık, gölgeler, saydam ve
  kesik malzemeler etkilenmez. Ayarlar: *Ortam gölgesi* (açık), *Gölge erimi* (0.6 m),
  *Koyuluk* (1.5). 1920 × 1080'de ön geçiş dahil ~0.8 ms (Apple Silicon, Metal, 500 nesne).
- **Kenar yumuşatma (FXAA 3.11, kalite yolu):** 3D dünya bağlı hedefe aktarılırken kenar
  yönü ve ucu aranarak yumuşatılır; saydam arka planda ön-çarpılmış bindirilir (2D katmanlar
  örtülmez). Ayar: *Kenar yumuşatma* (Kapalı / FXAA, varsayılan FXAA). ~0.1 ms (1080p).
- **Kademeli güneş gölgesi (CSM):** gölge uzaklığı 1–4 dilime bölünür (logaritmik/eşit
  karışımı λ = 0.75); her dilim gölge atlasının kendi karosunda (2 × 2, karo *Gölge
  kalitesi* boyunda), dönüşte değişmeyen sınır küresiyle ve doku pikseline oturtularak
  çizilir: kamera dönerken kenar titremez, en uzak kademe bile eski tek haritadan kaba
  değildir; Kristal Vadisi kamerasında ilk üç kademenin texel'i 3–13 kat küçüktür (yakın
  gölgeler o kadar keskin). Kademe sonunda %10'luk bantta sonrakine
  karışılır. Atlas kurulamazsa karo küçültülerek denenir. Ayar: *Gölge kademeleri* (1–4,
  varsayılan 4).
- **Yumuşak gölge kenarı (Castaño'nun en iyilenmiş PCF'si):** çift doğrusal karşılaştırmalı
  örneklerin ağırlıklı toplamı 3 × 3 / 5 × 5 / 7 × 7 texel'lik gürültüsüz çekirdek verir;
  normal yönünde kaydırma texel'e göre ölçeklenir (yatık güneşte leke yok, küçük çıkıntıların
  gölgesi korunur). Ayar: *Gölge kenarı* (Keskin / Yumuşak / Çok yumuşak).
- **RHI:** `createDepthTarget` (örneklenebilir derinlik hedefi), `drawScreenPass3D`
  (Occlusion, OcclusionBlur, Antialias) ve `Pass3DDesc::occlusion` üç arka uçta; Metal'de
  çalışma anında derlenen MSL, OpenGL/Vulkan'da GLSL 450 → SPIR-V / GLSL 330.
- **Testler:** `CrowEngineRender3DTests` 210 → 258 kontrol (Metal / OpenGL / Vulkan, Metal
  ve Vulkan doğrulama katmanları açık): ortam gölgesi köşede karartır ama açık zemini,
  doğrudan ışığı ve arka planı değiştirmez; FXAA eğik kenarda ara ton üretir, düz alanı ve
  saydam arka planı bozmaz; yakın ve uzak kulelerin gölgesi 1 ve 4 kademede düşer; uzak
  kademenin yarı gölgesi tek haritadakinden geniş değildir; 12°'lik güneşte 3/5/7 texel
  çekirdekte leke yoktur (sapma sıfırken test leke yakalar). Sahne dosyası gidiş-dönüş
  testi yeni alanları kapsar.

---

# CrowEngine — 3D DÜNYA, 3D FİZİK VE 2.5D

Motor artık 2D, 3D ve 2.5D (3D dünyada sprite'lar) oyunları aynı sahnede, aynı editörle yapar.
1 birim = 1 metre, +Y yukarı, nesnenin önü yerel -Z. 2D sahneler değişmeden açılır; 3D yalnız
3D bileşeni olan sahnede çalışır.

- **3D çizim** (`Engine/Renderer3D/`, Metal / OpenGL / Vulkan): PBR metalik-pürüzlülük
  malzemesi (renk ve doku, normal haritası, metal/pürüzlülük haritası, ışıma, saydamlık:
  opak / kesik / karışım / toplama, iki yüzlü, ışıksız, doku tekrarı); güneş, nokta ve spot
  ışık (en çok 16); güneşin, nokta ve spot ışıkların gölgeleri; gök (renk geçişi ya da
  panorama resmi), gökten ortam ışığı ve yansıma, sis, ACES ton eşleme ve pozlama (sahne
  ayarı "3D ortam"); 3D dünyanın 2D katmanlar arasındaki yeri.
- **Mesh'ler:** küp, küre, düzlem, silindir, kapsül, koni, simit ve model dosyaları
  (`.gltf`, `.glb`, `.obj` + `.mtl`); modeller bir kez yüklenip paylaşılır. Dışa aktarılan
  oyun modelleri ve parçalarını (`.bin`, `.mtl`) taşır; modelin dokuları sprite atlasına
  girmez.
- **Bileşenler:** Mesh, Kamera 3D (perspektif / ortografik; adla takip, takip uzaklığı,
  yumuşaklık, hedefe bakma), Işık 3D, Sprite 3D (kameraya tam ya da dikey dönen resim:
  2.5D karakter, ağaç, ikon). `Transform3D`: dünya matrisi, ebeveyn zinciri, lookAt,
  ileri/sağ/yukarı yönler, dünyada konum/açı yazma.
- **3D fizik (Jolt Physics 5.7, MIT; `ThirdParty/JoltPhysics`):** Fizik Gövdesi 3D (sabit,
  dinamik, kinematik; kütle, yerçekimi çarpanı, dirençler, eksen kilidi, hızlı nesne, uyku),
  Çarpıştırıcı 3D (kutu, küre, kapsül, silindir, dışbükey kabuk, mesh yüzeyi; tetik;
  sürtünme, esneklik; 2D ile aynı 16 çarpışma katmanı; gövdesiz alt nesnelerin
  çarpıştırıcıları gövdeye bileşik şekil olarak eklenir) ve Karakter Gövdesi 3D (duvar
  boyunca kayar, basamak çıkar, yokuşta ve asansörde zeminde kalır, dinamik nesneleri iter).
  2D fizikle aynı sabit adımda (1/60 sn) ilerler, `onFixedUpdate` iki dünya için bir kez
  çalışır; çizim iki fizik pozu arasında aradeğerlenir. Kinematik gövde ve tetik alanı
  Transform'dan sürülür. Temaslar 2D ile aynı `onCollision` / `onCollisionEnd` ve
  `CollisionStarted` / `CollisionEnded` olaylarıyla gelir; gövde uyurken temas bitmiş
  sayılmaz. Sahne ayarında 3D yerçekimi (Dünya / Ay / Yok); oyunda değiştirilebilir.
- **Script API'si** (`Script.h`): `position3D`, `rotate3D`, `translate3D`, `moveLocal`,
  `forward`, `lookAt`, `moveToward3D`, `camera3D`, `shakeCamera3D`, `mouseRay`,
  `mouseOnPlane`, `worldToScreen3D`, `meshRaycast3D`, `mousePick3D`, `playSound3D` (uzaklıkla
  sönen konumsal ses); fizik: `moveAndSlide3D`, `isOnFloor3D`, `velocity3D`,
  `applyForce3D`, `applyImpulse3D`, `applyImpulse3DAt`, `applyTorque3D`,
  `angularVelocity3D`, `raycast3D` (çarpıştırıcılara, katman maskeli), `mouseRaycast3D`,
  `overlapSphere3D`, `spawn3D`. Ayrıntılar `docs/API.md`'de.
- **Editör:** 3D sahne görünümü (araç çubuğunda 2D / 3D): yörünge, kaydırma, yaklaşma ve
  sağ tuşla serbest bakış; taşıma, döndürme, ölçekleme tutamaçları ve ızgaraya oturtma;
  tıklayarak seçme (mesh ve 3D sprite), odaklanma, ızgara, eksen göstergesi; kamera
  piramidi, ışık yönü/menzili/konisi, ses menzili; model dosyasını görünüme sürükleyip
  bırakma. Seçili nesnenin 3D çarpıştırıcıları çizgi kafesle görünür (F1 hepsini gösterir).
  Bileşen kartları; çarpıştırıcı eklenince nesnenin mesh'ine ya da 3D sprite'ına uyar
  ("Mesh'e uydur"); fizik gövdesi eklenince çarpıştırıcısı yoksa eklenir.
- **Şablonlar:** Ekle > 3D: şekiller (zemin artık çarpıştırıcılı), Fizik küpü, Fizik topu,
  Karakter 3D, Tetik alanı 3D, Kamera 3D, güneş, nokta ve spot ışık, Sprite 3D. Yeni sahne:
  "3D dünya" (düşen bir fizik küpüyle) ve "2.5D" (eğik ortografik kamera, kameraya dönen
  sprite). Yeni örnek proje **Kristal Vadisi (3D örnek)**: üçüncü şahıs karakter (iskelet
  animasyonlu robot; elindeki kristal parçası kemiğe bağlı), merdiven, rampa, asansör,
  itilen sandıklar ve toplar, toplanan kristaller, skor göstergesi.
- **İskelet animasyonu:** glTF deri (skin), kemik ve animasyon kanalları (konum, açı, ölçek;
  doğrusal, basamaklı, kübik spline) okunur. "Model Animasyonu" bileşeni (Animator 3D):
  klip, başlangıçta oynatma, döngü, hız (ters dahil), klipler arası yumuşak geçiş; döngüsüz
  klip bitince `onAnimationFinished3D`. Deri ekran kartında (GPU) giydirilir: karede yalnız
  kemik matrisleri (en çok 128) gönderilir, gölge ve ana çizim aynı veriyi kullanır (Metal /
  OpenGL / Vulkan); daha çok kemikli deri işlemcide giydirilip akıtılır. Sınır kutusu
  kemiklerden hesaplanır. "Kemiğe Bağla" bileşeni nesneyi bir
  kemiği izletir (eldeki kılıç, kafadaki şapka). Animasyon Ağacı 3D klipleri de sürer:
  geçiş süresi yumuşak geçiş olur, durum hızı uygulanır, 1D karışım iki klibi harmanlar,
  aynı uzunluktaki klipler arasında adım fazı korunur. Editörde Mesh kartı modelin
  animasyon ve kemik sayısını gösterir ("Animasyonlarını oynat"), animasyonlu model
  sürüklenince bileşen kendiliğinden eklenir; oyun durmuşken klip önizlenir ve zaman
  çubuğuyla gezilir. Script API'si: `playAnimation3D`, `stopAnimation3D`,
  `currentAnimation3D`, `isAnimationFinished3D`, `animationTime3D`, `animationLength3D`,
  `setAnimationSpeed3D`, `setAnimationLoop3D`, `animations3D`, `boneMatrix3D`,
  `bonePosition3D`. Sistem sırasında yeni aşama `animation3d` (`animation_tree.blend`'den
  sonra). Örnek robot modeli kodla üretilir (`tools/models/make_robot.py`: 14 kemik, 6 klip).
- **Nokta ve spot ışık gölgeleri:** "Gölge düşürür" artık her ışık türünde çalışır. Nokta
  ışık altı yüzlü (küp), spot ışık tek yüzlü gölge çizer; hepsi 4 × 4 karoluk bir gölge
  atlasını paylaşır (en çok 16 karo: iki nokta + dört spot ya da on altı spot gibi). Kameraya
  yakın ışıklar önce yer alır; gölge uzaklığının dışındakiler gölgesiz aydınlatır. Sahne
  ayarı "Nokta/spot gölgesi": Kapalı / 1024 / 2048 / 4096 (atlas boyu). Işık kartında
  "Taşıyanı yok say": elde taşınan fener, taşıyan nesnenin (oyuncu sprite'ı) gölgesini
  düşürmez, çevredekileri düşürür.
- **Gök panoraması, gökten ışık ve yansıma:** gök arka planına eşdikdörtgen (2:1) panorama
  resmi verilir; dönüş ve parlaklık ayarlı. "Gökten ışık" açıkken görünen gök (panorama ya da
  renk geçişi) sahnenin ortam ışığı olur (küresel harmoniklerle ışınım: yukarı bakan yüz
  gökten, aşağı bakan yerden ışık alır) ve parlak/metal yüzeyler gökü yansıtır (pürüzlülükle
  bulanıklaşan mip'ler). Kapalıyken eski ortam renkleri kullanılır.
- **3D parçacıklar:** "Parçacık 3D" bileşeni (Godot CPUParticles3D gibi): sıklık, en çok
  sayı, ömür aralığı, çıkış şekli (nokta, küre, kutu; nesneyle döner ve ölçeklenir), yön ve
  saçılma konisi, hız aralığı, yerçekimi (vektör), sönüm, baş/son boyut ve renk, görsel
  (boşsa yumuşak nokta), toplama ya da saydam karışım (saydam olanlar arkadan öne sıralanır),
  ışıktan etkilenme, dünyada kalma (iz) ya da yayıcıyla taşınma, bitince silme, düzenlerken
  önizleme. Kameraya dönük dörtgenler olarak yayıcı başına bir çizimle akıtılır; görüş dışı
  yayıcı elenir. Ekle > 3D > Efekt: "Ateş 3D", "Duman 3D". Görünümde çıkış şekli ve yön
  konisi çizilir. Script: `setEmitting` 3D yayıcıyı da açar/kapatır, `burstParticles(n)`
  anlık patlama. Yeni sistem aşaması `particles3d` (`animation3d`'den sonra).
- **3D eklemler (Jolt kısıtları):** "Eklem 3D" bileşeni nesnenin Fizik Gövdesi 3D'sini başka
  bir gövdeye (adı ya da grubu) ya da dünyaya bağlar: Menteşe (kapı, tekerlek; açı sınırı ve
  motor), Bilye (sarkaç; isteğe bağlı koni sınırı), Ray (asansör, piston; konum sınırı ve
  motor), Kaynak, Yay (sertlik ve sönüm), İp (en çok boy). Kopma kuvveti (aşılınca eklem
  kalkar), bağlı gövdelerin birbirine çarpıp çarpmayacağı; gövde yeniden kurulunca eklem de
  kurulur, bağlı nesne silinince kopuk kalır. Görünümde bağlantı noktası, eksen, sınırlar ve
  bağlı yere çizgi. Script: `jointPosition3D` (menteşe açısı / ray konumu),
  `isJointBroken3D`. Bilyenin koni sınırı Jolt'un ConeConstraint'i yerine motorun kendi
  kısıtıyla çözülür: Jolt'unki sınırı ancak aşıldıktan sonra itiyor ve nokta bağıyla sırayla
  çözüldüğünden uzun kollu küçük gövdede 30°'lik koniyi 40-60°'ye taşırıyordu. Yenisi
  sınırı öngörerek tutar ve bağı ile sınırı tek blokta birlikte çözer: 20 m/sn'de de 30,0°,
  iki dinamik gövdede momentum korunur, sınıra yaslanan gövde titremeden uyur.
- **Örnekler:** Fener Mahzeni'nde oyuncunun feneri gölge düşürür ve yanan meşalelerden kor
  yükselir; Kristal Vadisi'nin vadisi gökten ışık alır. Proje Yöneticisi'nde "Örnek oyunu
  dene" birden çok örnek varsa altında açılan bir liste gösterir (Son Fener 2D, Kristal
  Vadisi 3D, Fener Mahzeni 2.5D).
- **Kod incelemesi düzeltmeleri:**
  - glTF okuyucu NORMAL, TEXCOORD_0, TANGENT, COLOR_0, JOINTS_0 ve WEIGHTS_0'ın türünü
    denetler; yanlış türdeki (ör. VEC3 TANGENT) öznitelik, öğenin dışından okumak yerine
    açık bir hatayla reddedilir.
  - 3D görünüme bırakılan ses (yalnız Transform'lu nesne) 2D yoldan çalıyordu: 3D kameralı
    sahnede her yerden tam sesle duyuluyordu. Konumsal ses artık nesne 3D'yse ya da
    sahnede 2D kamera yoksa metreyle ve 3D dinleyiciye göre çalar; yalnız 3D fiziği,
    eklemi, parçacığı ya da animasyonu olan nesne de 3D sayılır. Inspector uzaklıkları
    3D'de metre gösterir, duyulma çemberleri doğru görünümde çizilir.
  - Klip alanı boşken (modelin ilk animasyonu) `isAnimationFinished3D` hiç true dönmüyordu
    ve `playAnimation3D(ad, geçiş, true)` aynı klibi ilk çağrıda baştan başlatmıyordu.
- **Düzeltmeler:** parçacık kartlarındaki "Yay" (yayma) İngilizcede "Spring" görünüyordu;
  artık "Yayıyor" / "Emitting". `docs/API.md` üreticisi ayraçlı varsayılan değerleri
  (`upHint = { 0.f, 1.f, 0.f }`) kesiyordu.
- **Yeni örnek proje Fener Mahzeni (2.5D örnek):** 3D taş bloklardan bir mahzende kameraya
  dönen piksel sprite'lar ve oyuncuyu izleyen eğik ortografik (izometrik) kamera. Kameraya
  göre yürüme, sprite klipleri ve yönü; yaklaşınca yanan, kayıt noktası olan meşaleler
  (titreyen nokta ışıklar); oyuncuyla gezen fener ışığı; toplanan kıvılcımlar, devriye gezen
  böcekler, yanan meşalenin çevresine giremeyen gölgeler; kıvılcımlar bitince açılan kapı,
  çıkış, can göstergesi ve canlar bitince baştan başlama. Taş dokuları kodla üretilir
  (`tools/mahzen/gen_textures.py`).
- **Test:** yeni `world3d` (dönüşümler, mesh ışını, glTF/OBJ, kayıt, kamera takibi, gök
  ışınımı, 3D parçacık benzetimi) ve
  `physics3d` (94 kontrol: düşme ve oturma, temas ve tetik olayları, ışın ve küre sorguları,
  kinematik sürme, karakter: zemin, duvar, basamak, zıplama, tetik, itme, asansör; oyunda
  bileşen ekleme/silme, bileşik ve mesh şekilleri, kuvvetler, 2D ile ortak adım, kayıt;
  eklemler: menteşe, sınır ve motor, bilye ve koni (20 m/sn'lik gövde, iki dinamik gövde,
  sınıra yaslanma, zincir), ray, ip, yay, kaynak ve kopma, bağlı gövdelerin çarpışmaması,
  kayıt) ve
  `kristal3d` (örnek oyun klavyeyle uçtan uca oynanır: yürüme ve dönme, zıplama, merdiven,
  rampa, asansörle kule, sandık itme, beş kristal ve skor, düşünce başa dönme, robotun
  klipleri ve elindeki parça); `skeletal3d` (50 kontrol: glTF deri ve kanal okuma, üç
  aradeğerleme, karışım, CPU giydirme, Animator 3D, kemiğe bağlama, Animasyon Ağacı'nın
  3D klipleri sürmesi, kayıt) ve `mahzen25d` (2.5D örnek uçtan uca: kameraya göre yürüme,
  sprite yönü ve klipleri, duvar, zıplama, basamaktan kürsüye çıkma, meşale ve kayıt
  noktası, kıvılcımlar, böcek, ışık dairesinin kenarından dolaşan gölge, kapı, çıkış,
  baştan başlama); `CrowEngineRender3DTests` üç çizim arka ucunda (210 kontrol: köşe
  akışları, GPU ile CPU giydirmenin aynılığı, nokta ve spot gölgeleri ve atlas sığası,
  panorama, gök ışığı ve yansıma, 3D parçacıkların karışımı, sırası, derinliği ve elenmesi
  dahil) ve `tools/qa.py` GPU
  aşamasında doğrulama katmanlarıyla; altın dosyalara 3D bileşenler, şablonlar ve örnek
  proje eklendi; editör taraması (`CROWENGINE_EDITOR_SWEEP`) 3D görünümü ve her 3D şablonu
  dolaşır.
- **Lisans:** Jolt Physics üçüncü taraf listesine ve `cmake/licenses/`'a eklendi.
- **Düzeltme:** sprite atlası bir görselin adını başka bir dosya adının içinde de buluyordu
  (`a.png` ↔ `tahta.png`); artık sözcük sınırıyla arar.

---

# CrowEngine — ÇAPRAZ PLATFORM DIŞA AKTARMA; YALNIZ macOS VE WINDOWS

- **Tek bilgisayardan iki platform:** Mac'te Windows oyunu, Windows'ta Mac oyunu çıkarılır.
  Godot'nun dışa aktarma şablonları gibi: her platformun hazır oyun çalıştırıcısı (şablon)
  kopyalanır, oyunun paketi, simgesi ve sürüm bilgisi eklenir; motor derlenmez. Şablon editörle
  aynı sürümde olmalıdır.
- **İşletim sistemi araçları yerine motorun kendi kodu** (`Editor/Tools/Export/`): Mac
  uygulamasının ad-hoc imzası (`MachOSigner`; evrensel ikili, iç içe script modülü,
  `CodeResources`; `codesign --verify --deep --strict` geçer), `.icns` üretimi (`AppIcons`),
  Windows `.exe`'sine simge ve sürüm kaynakları (`PeResources`), Unix izinli zip yazıcısı ve
  okuyucusu (`ZipArchive`), SHA-1/SHA-256 (`Digest`). `sips`, `iconutil`, `PlistBuddy`,
  `codesign`, `ditto` ve Windows'un `UpdateResource`'u artık kullanılmaz.
- **Arayüz:** dışa aktarma penceresinde iki hedef kartı (macOS / Windows; seçim projede
  `game.exportTargets`), kart başına şablon durumu ve uyarılar, "İkisini de aktar", platform
  başına sonuç görünümü. Yeni **Dışa Aktarma Şablonları** penceresi: durum ve yer, İndir,
  Dosyadan kur, Kaldır, Paylaş (şablonu zip olarak başka bilgisayara götürmek için).
  ".zip oluştur" seçeneği her sistemde var ve ne işe yaradığını söyler; Windows'tan çıkan Mac
  oyunu çalıştırma izni zip'te taşındığı için her zaman zip olarak da üretilir.
- **Script'ler:** C++ script'ler başka platform için derlenemez; proje o sistemde bir kez
  derlendiyse modül `.crowengine/build/` altında projeyle taşınır ve kullanılır. Yoksa pencere
  bunu kartın altında söyler.
- **Komut satırı:** `--export ... --platform macos|windows|all`, `--install-templates <zip>`,
  `--pack-templates <zip> [--platform]`.
- **Paketleme:** `tools/package_mac.sh` ve `tools/windows/CrowEngine.ps1` kendi platformlarının
  şablon zip'ini üretir (`CrowEngine-<sürüm>-templates-<macOS|Windows>.zip`); öbür platformun
  zip'i verilirse kurulumun içine koyar, çapraz dışa aktarma indirmesiz çalışır. Windows CI şablon
  zip'ini doğrulayıp yükler.
- **Linux kaldırıldı:** CMake macOS ve Windows dışında durur; Linux'a özgü kod dalları (yollar,
  fontlar, `.so`, gdb, xdg-open) ve `project.json`'daki `"linux"` çizim seçimi kaldırıldı (eski
  projelerdeki anahtar yok sayılır).
- **Düzeltme:** Windows çalıştırıcılarının sürüm bilgisi hiç yazılmıyordu (`app.rc.in`'deki
  `EDITOR_BUILD` hiç tanımlanmamıştı); artık editör ve oyun çalıştırıcısı sürüm bilgisi taşır.
- **Test:** yeni `cross_export` (61 kontrol): yapay şablonlarla iki platforma dışa aktarma,
  şablon kurulumu ve sürüm reddi, script modülü planı, imza, PE kaynakları, zip. `game_exporter`
  yerleşik imzayı `codesign` ile de doğrular.
- **Windows CI hızlandı:** derleme önbelleği (sccache) iş başına tek parça kaydedilir (nesne
  başına yazmak istek sınırına takılıyor, paket işinde nesnelerin çoğu kaydedilmiyordu); vcpkg
  önbelleğinin anahtarı yalnız vcpkg sürümü ve `vcpkg.json` (betik değişince bağımlılıklar
  yeniden derlenmez); test işi Release'te LTCG'siz derler (`CROWENGINE_IPO`), paket işi LTCG'li
  kalır.

---

# CrowEngine — AÇILIŞ HER ZAMAN PROJE YÖNETİCİSİYLE

- Editör artık son projeyi kendiliğinden açmaz: her açılışta önce Proje Yöneticisi gelir, proje
  oradan seçilir (son proje listenin başında). Ayarlar'daki "Şimdi yeniden başlat" editörü
  `--reopen-project` ile açar; çizim arka ucunu değiştiren kullanıcı aynı proje ve sahneye döner.
  Otomasyonun `CROWENGINE_PROJECT` değişkeni değişmedi.

---

# CrowEngine — İŞARET HER YERDE AYNI; İNCELEME DÜZELTMELERİ

- **İşaret:** editördeki karga artık her yerde aynı şekil. Önceden ImGui çokgeniyle her karede
  çiziliyordu: eğriler boyuta göre 4–10 parçaya bölünüyor, ince oyuklar küçük boyutta atlanıyordu
  (başlık çubuğunda kanat boşluğu, ağız çizgisi ve dal kenarları; Hakkında ve Proje Yöneticisi'nde
  ağız çizgisi yoktu). Şimdi işaret fiziksel piksel boyunda, uygulama simgesini üreten kodla bir
  kez dökülür (`CrowMark::rasterize`) ve piksel ızgarasına oturtulmuş doku olarak çizilir. Aynı
  boydaki her işaret piksel piksel aynıdır ve `make_icon --mark` çıktısıyla örtüşür; yalnız renkler
  çizene göre değişir. Hakkında ve boş proje listesi de Proje Yöneticisi'nin boyunu (48) kullanır;
  boş listedeki işaret de zeminlidir (tema renkleriyle). Uygulama simgesi bayt bayt aynı kaldı.
- **İnceleme düzeltmeleri:** Windows'ta Türkçe karakterli proje yolunda eski `.myengine`
  klasörü taşınmıyordu; açılamayan doku (paketli oyunda ya da GPU hatasında) oturum boyunca bir
  daha denenmiyordu (artık 1 sn'den 60 sn'ye artan aralıklarla ve sahne değişince); oyuncu ayarları
  her karede diske senkron yazılıyordu (artık en fazla yarım saniyede bir). `SceneManager::replace`
  yeni sahneyi eskisi kapanmadan kurar; kurucunun genel durumu değiştirmemesi gerektiği belgelendi.

---

# CrowEngine — PLATFORM BAŞINA GRAFİK API'Sİ VE ÖLÇÜLMÜŞ RENDER VARSAYILANLARI

- **Ayarlar › Proje › Grafik** (yeni sayfa): oyunun grafik API'si platform başına seçilir. macOS ve
  Windows sekmeleri; her sekmede Otomatik ve o platformun API'leri (sürüm, önerilen API, Otomatik'in
  açacağı API); seçili satır açıklamasını açar. Altındaki **Özellikler** tablosu API'lerin farklı
  olduğu çizim yollarını karşılaştırır: çizim başına doku (OpenGL 16, Metal/Vulkan 256), doğrudan
  sprite akışı, bölgesel ışık listesi, GPU'da ayıklama (isteğe bağlı), kare kuyruğu (Metal/Vulkan 3,
  OpenGL'de sürücü), shader önbelleği; oyunun kullanacağı API'nin sütunu vurgulanır. Görüntü
  sayfasındaki eski "çizim arka ucu" kartı kaldırıldı.
- **Ayarlar › Editör › Çizim** yeniden düzenlendi: **Bu bilgisayar** kartı (API ve sürümü, ekran
  kartı, sunum, kare kuyruğu, çizim başına doku, doğrudan sprite akışı, bölgesel ışık listesi, en
  büyük doku; seçimin kaynağı ve geri dönüş nedeni) ve editörün API'si aynı satır düzeniyle; yeniden
  başlatma gerekiyorsa tek satır ve **Şimdi yeniden başlat**. Proje açıksa Proje › Grafik'e bağlantı.
- **Durum çubuğu** çalışan API'yi gösterir (ör. Metal); tıklamak Editör › Çizim'i açar. Komut
  paletine **Grafik API'si...** eklendi.
- **project.json:** `game.renderer` tek değer ya da `{"macos": "…", "windows": "…", "linux": "…"}`
  olabilir; hepsi aynıysa tek değer yazılır, eski dosyalar olduğu gibi okunur. Bir platformda geçersiz
  değer orada `auto` sayılır. `game_boot.json` dışa aktarılan platformun seçimini taşır.
- **Otomatik sıra platforma göre:** macOS Metal → OpenGL → Vulkan; Windows ve Linux Vulkan → OpenGL
  (Windows'ta önceden OpenGL önceydi). Otomatik'te açılamayan API'nin yerine sıradaki sessizce
  denenir; elle seçilen API açılamazsa neden gösterilir.
- **Ölçülmüş varsayılanlar** (Apple M4, aynı binary, eşli turlar):
  - GPU sırası Metal ve Vulkan'da varsayılan: hareketli 100k sprite +%21–22, Y-sort +%0,4–1,7,
    statik −%0,2–1,3. `CROWENGINE_GPU_ORDER=0` kapatır.
  - Gölge açısı üç API'de ve özel shader'larda aynı polinomla: ışıklı sahne Metal +%22–24, Vulkan
    +%18–21 (1080p/4K), OpenGL +%1. 4K'da OpenGL'in Metal'den en büyük farkı 18'den 1'e indi.
  - Metal hızlı sprite yolu varsayılan (statik +%2–4); bloom 2560×1440 ve üstünde raster, altında
    compute. Doğrusal sprite okuma ve Metal 4 API isteğe bağlı kaldı.
- **Eski ölçümlerin denetimi:** 26 Ekim 720p tablosunun 18 hücresinin 16'sı bugün ±%5 içinde; OpenGL
  ve Vulkan ışık sayıları eskidi. 29 Ekim'deki "moving +%18,7" GPU sırasından geliyordu. 26 Ekim'de
  açık kalan Y-sort gerilemesi bugün yok.
  [Kanıt](docs/kanit/2026-12-10-render-graphics/RESULTS.md).
- **Düzeltme:** GPU'da ayıklama açıklaması "kazancı ölçülmedi" yerine ölçülen sonucu söylüyor (ek
  maliyeti kazancından fazla).
- **Yeni araç:** `tools/render_ab.py`: seçenekleri ya da binary'leri eşli turlarla, ısı ve güç
  kapısıyla karşılaştırır.

---

# CrowEngine — YENİ AD VE KARGA İŞARETİ

- **Ad:** motor, editör, oyun çalıştırıcısı, paketler ve depo artık **CrowEngine**. Uygulama
  `CrowEngine.app` / `CrowEngine.exe`, paketler `CrowEngine-<sürüm>-macOS.dmg`,
  `-Windows-x64-Setup.exe`, `-Windows-x64.zip`; başlatıcılar `CrowEngine.command` ve
  `CrowEngine.bat`; CMake hedefleri `CrowEngine*`, seçenekler ve ortam değişkenleri `CROWENGINE_*`,
  script makroları `CROWENGINE_FIELD` / `CROWENGINE_REGISTER_SCRIPT`, projedeki motor klasörü
  `.crowengine/`, varsayılan proje klasörü **Belgeler/CrowEngine Projeleri**, paket kimliği
  `com.crowengine.<ad>`.
- **İşaret:** fener yerine dalda tünemiş siyah bir karga silüeti: kare piksel göz, kanadı
  gövdeden ayıran tek ince boşluk, gagada ağız çizgisi, kuyruğun önünden geçen dal. Çizim tek
  yerde (`Editor/UI/CrowMark.h`, kübik Bezier yolları); başlık çubuğu, Proje Yöneticisi, uygulama
  simgesi (icns/ico) ve belge görselleri (`docs/img/crowengine_*`) aynı veriden üretilir
  (`tools/make_icons.sh`).
- **Kemik tema ailesi:** temalar işaretin iki renginden türeyen üç temaya indi. **Kemik**
  (varsayılan; eski Fener): mürekkep zemin, işaretin kemik rengi (#ece8de) vurgu — huzme, seçim
  yazısı, birincil düğmeler (Oynat, Yeni proje) ve açık anahtarlar kemik, üstlerindeki yazı
  mürekkep. **Kül**: aynı vurgu, bir kat açık kül zemin (uzun oturumlar için daha yumuşak).
  **Fildişi**: işaretin karosu gibi kemik zemin, mürekkep vurgu (açık tema). Gündüz, Grafit,
  Çivit, Deniz Camı, Yosun, Mürdüm, Kireç ve Kiremit kaldırıldı; Özel tema duruyor. Renk mantığı
  aynı: katman sırası, türetme kuralları (`EditorTheme::derive`), tek vurgu + bakır pası ikinci
  renk, nötr seçim yıkaması. Fener kod şeması **Kemik** adını aldı; zemini, seçimi ve yorumları
  aynı mürekkebe uyduruldu (sözdizimi renkleri aynı).
- **Tema tercihi adla saklanır** (`editor_state.json` → `themeKey`); eski dosyalardaki sıra
  numarası ilk açılışta ailenin en yakın üyesine çevrilir: açık temalar (Gündüz, Kireç) Fildişi'ne,
  koyular Kemik'e, Özel olduğu gibi kalır. Özel temayı düzenleyicideki hazır tema listesinde artık
  bütün hazır temalar görünür (Fener ve Gündüz listede yoktu).
- **Editörün dili: Türkçe ve İngilizce.** ⚙ menüsündeki **Editör dili** seçimi (Sistem ·
  Türkçe · English) anında uygulanır ve `editor_state.json` → `language` olarak saklanır; Sistem,
  işletim sisteminin dili Türkçeyse Türkçe, değilse İngilizce açar. Kaynak dil Türkçedir:
  arayüz metni `tr("…")` ile yazılır, İngilizcesi `Editor/Lang/English.inc` kataloğundan gelir
  (~2200 metin; menüler, paneller, Inspector, ayarlar, uyarılar, durum çubuğu, bileşen ve şablon
  adları, girdi bağlantılarının adları). `Etiket##kimlik` biçiminde yalnız etiket çevrilir, ImGui
  kimlikleri ve panel yerleşimi dilden bağımsızdır. **Kullanıcının verdiği hiçbir şey çevrilmez:**
  hiyerarşideki nesne adları, gruplar, sahne/dosya adları, script'ler ve oyunun kendi metinleri
  (translations.csv) verildiği gibi kalır; yeni eklenen nesne o anki dilde varsayılan bir ad alır
  ve sonra o adı korur. `tools/lang/catalog.py` eksik çevirileri bulur ve ekler; CTest'teki
  `editor_language_catalog` her arayüz metninin İngilizcesi olduğunu ve printf biçimlerinin iki
  dilde aynı olduğunu denetler. Otomasyon için `CROWENGINE_EDITOR_LANG=tr|en`.
- **Inspector başlıklarında eşit harf aralığı:** büyük harfli bileşen başlıkları harf harf
  çizilirken her harfin yeri mantıksal piksele yuvarlanıyordu; Retina'da bazı harfler birbirine
  yaklaşıp bazıları uzaklaşıyordu. Harfler artık ekran pikseline oturtulur (eşit aralık).
- **Geçiş:** eski ayar klasörü (son projeler, güvenilen projeler, tema, yerleşim; dışa aktarılmış
  oyunların kayıtları dahil) ilk açılışta yeni klasöre taşınır; projelerdeki `.myengine/` klasörü
  proje açılırken `.crowengine/` olur. Eski adla yazılmış script'ler (`MYENGINE_FIELD`,
  `MYENGINE_REGISTER_SCRIPT`) değiştirmeden derlenir; eski adlı hazır derlenmiş script modülleri
  reddedilip yeniden derlenir. Windows kurulumu aynı kimlikle eskisinin üstüne kurar ve eski adlı
  program dosyalarını ve kısayolları kaldırır. Editör ayarları artık `CROWENGINE_USER_ROOT`'a da
  uyar (test ve QA çalıştırmaları kişisel ayarlara dokunmaz).

---

# v5.2 — FENER ARAYÜZÜ, PANEL DİLİ VE DERLEME DÜZELTMESİ

## Editör arayüzü
- **Fener görsel dili:** arayüz fontu IBM Plex Sans (vurgu için Medium; kod ve konsol aynı
  ailenin Mono üyesiyle). Bütün degradeler, gölgeler, parıltılar ve hap biçimleri kaldırıldı:
  yüzeyler düz, renkler doğal pigment tonları (kurum, kireç, aşı boyası, bakır pası), köşeler
  3–4 px. Etkinlik her yerde tek işaretle gösterilir: 2 px'lik **huzme** (sekme, araç, satır,
  odaktaki alan, açık anahtar). Seçim nötr bir yıkama + huzmedir. Inspector'da bileşen kutuları
  yerine büyük harfli, harf aralıklı bölüm başlıkları ve ince çizgi; köşeli kaydırma anahtarı;
  renk alanı örnek kare + onaltılık değer. Temalar yeniden adlandırıldı: Çivit, Deniz Camı,
  Yosun, Mürdüm, Kireç, Kiremit. Sahne zemini düz renk ("Degrade arka plan" seçeneği kalktı).
- **UTF-8 nesne adları:** Son Fener'in bütün nesneleri Türkçe harfli, okunur adlarla gelir
  ("Gozler1" → "Gözler 1", "Kopru1_Tahta3" → "Tahta 3"); üretici `tools/sonfener/names.py`
  tablosuyla adları ve adla yapılan başvuruları (eklem, animasyon izi, script özelliği) birlikte
  çevirir. Hiyerarşi, Proje, Konsol, komut paleti ve diğer aramalar Türkçe büyük/küçük harf
  kurallarıyla ve aksansız eşleşir (`Utf8::searchKey`). Windows'ta UTF-8 adlı dosyadan nesne
  ya da prefab oluştururken adın bozulması (`path::string()` yerel kod sayfası) düzeltildi.
- Inspector'da X/Y alanlarının renkli eksen şeritleri kalktı; eksen harfi alanın içinde soluk etiket.
- **Fener** teması (varsayılan) ve açık eşi **Gündüz**, Fener kod şeması, yeni uygulama simgesi.
- Çalışma alanları: **Sahne · Animasyon · Kod** (`Ctrl/⌘+1/2/3`); kilitli yerleşim, gizlenebilen
  bölgeler (`Ctrl/⌘+B/J/I`), odak kipi (`Ctrl/⌘+.`), hatırlanan pencere, iki adımlı açılış ekranı.
- **Tek panel dili:** her panelin başlığında solda sekmeler (kayan vurgu çizgisi), sağda yalnız
  o panelin eylemleri: arama, **+**, **⋯**. Panel içlerindeki ayrı araç çubukları kaldırıldı;
  her özelliğe tek yoldan ulaşılır.
- **Hiyerarşi:** girinti çizgileri, dönen açma okları, satırdan satıra kayan seçim vurgusu.
- **Inspector:** kimlik kartı (ad, tür, bileşen sayısı, etkin anahtarı, görünürlük, gruplar),
  belirerek açılan bileşen kartları; bileşen ekleme başlıktaki **+**'da.
- **Proje:** konum çubuğu, küçük resimli ızgara görünümü, diskteki değişikliği kendiliğinden yenileme.
- **Konsol:** düzey sayaçları (tıklayınca gizle/göster), düzey şeridi, tekrarları ×N toplama,
  yeni satır parıltısı ve "yeni satır" etiketi.
- **Sahne:** dikey araç rayı (kayan seçim), başlıkta yakınlaştırma çipi ve ⋯ görünüm menüsü;
  ince, imleç rozetli, odak dışında soluklaşan cetveller.
- **Tile Paleti:** araçlar tek simge şeridinde, ayrı silgi; harita boyutu ve temizleme ⋯ menüsünde.
- **Animasyon:** animasyon çipi (seç, ekle, yeniden adlandır, açılışta çal, bitince, sil) ve
  iz ekleme başlıkta. **Kod editörü:** kaydet, bul ve görünüm başlıkta. **Profiler:** yük
  testleri ⋯ menüsünde. **Canlı Oyun:** duraklat ve hata ayıklayıcı başlıkta.
- Boş paneller ortada ne yapılacağını söyler; öne gelen panelin içeriği belirerek gelir.
- Menüler: Düzen'e **Hızlı Aç**, **Dosyalarda ara** ve **Çarpıştırıcılar**; Yardım'a
  **Kısayolları düzenle**.

## Düzeltmeler
- Temiz checkout derlenmiyordu (Homebrew Box2D 3.2 API değişikliği): Box2D 3.1.1
  `ThirdParty/box2d` altına alındı, başlık koruması yanlış sürümü derlemede yakalar.
- Tile Paleti kapalıyken sahnede gizli karo boyama; çoklu seçimde vektör dışı okuma.
- Konsolda satır sonu imleç konumu ImGui doğrulamasını tetikliyordu.
- Sekme vurgu çizgisi bazı bölgelerde iki sekme arasında takılı kalıyordu (animasyon anahtarı çakışması).

---

# v5.1 — YENİ ÖZELLİKLER (Faz C: Son Fener gereklilikleri, oyun çalışma zamanı, editör, içerik araçları, kalite)

## Karo haritaları
- Otomatik karo (terrain): boyanan zeminin kenar, köşe ve iç karoları kendiliğinden
  seçilir (Kenar 16 / Blob 47, çeşitler). Terrain'ler karo görselinin yanındaki
  `.tileset.json` dosyasında; Tile Paleti'nden oluşturulur ve düzenlenir.
- Tile Paleti araçları: Fırça, Çizgi, Dikdörtgen, Dolgu (terrain ile de). Sahnede
  etkilenecek hücreler önizlenir; bir sürükleme tek geri alma adımıdır.
- Script'ten: `Autotile::paint/erase/paintRect/paintCells/floodRegion...`,
  `TilemapComponent::cellAt` (dünya → hücre) ve `TilemapRenderer::rebuildColliders`
  (oyun sırasında değişen haritanın çarpışması).

## Sprite kareleri
- Animasyon bileşenine adlı klipler (Godot SpriteFrames gibi): "bekle", "kos", "zipla";
  her klibin kendi kareleri, hızı ve döngüsü. Kareler Inspector'da sayfanın ızgarasından
  seçilir, klip Inspector'da önizlenir. Script'ten `playFrames("kos")`, `framesFinished()`.

## Prefab'lar
- Örnek kökünün bileşenleri yalnız o örnek için değiştirilebilir, eklenip kaldırılabilir
  (ör. her plakanın açtığı kapı). Sahneye yalnız fark yazılır; prefab düzenlenince
  değiştirilmemiş alanlar örneklere yine gelir. Inspector'da değişen bileşenler ve
  "Prefab'a döndür".

## Script'ler
- `scriptOf<T>(nesne)` / `scriptOf<T>("ad")`: başka nesnenin script'ine doğrudan erişim
  (henüz başlamadıysa o anda başlatılır; tür uymazsa nullptr).

- Tween her canlandırılabilir özelliğe uygulanır: `tween(fener).propertyTo("light.energy", 0.f, 1.f)`
  (arayüz rengi/konumu/boyutu, ışık, kamera yakınlığı ve kayması, ses düzeyi, shader parametreleri).

## Varlıklar
- Doku içe aktarma ayarı (Proje paneli > sağ tık > İçe aktarma: Varsayılan, Piksel sanatı,
  Yumuşak) `resim.png.meta` yan dosyasında; dosya kalıcı bir UUID taşır.
- Editör, başka programda kaydedilen resimleri bir saniye içinde yeniler.
- `loadSceneAsync` + `loadingProgress`: görseller arka planda yüklenir (yükleme ekranı).
- Oyunda sahne yığını değişince kullanılmayan dokular bırakılır.

## Script yaşam döngüsü ve fizik
- `onFixedUpdate` (sabit fizik adımında; kuvvetler o adıma), `onReady`, `onLateUpdate`.
- Fizik interpolasyonu: yüksek tazelemeli ekranda dinamik gövdeler akıcı (Ayarlar > Fizik);
  kamera takibi çizilen konumu izler.

## Nesne durumu
- Etkin / görünür bayrakları (alt ağaca miras), oyun duraklatması (`pauseGame`) ve işleme modu
  (Duraklatılabilir, Her zaman, Yalnız duraklatılınca, Kapalı). Inspector'da etkin kutusu ve
  göz, hiyerarşide göz düğmesi; script'te `setEnabled`, `setVisible`, `onEnable/onDisable`.

## Sahneler
- Üst katman sahne (Görüntü > Üst katman): üstüne açıldığı sahne donuk olarak görünmeye
  devam eder; yarı saydam duraklatma menüsü, envanter. Son Fener'in duraklatması böyle.

## Çizim
- Y sıralı katmanlar (sahne ayarı) ve sprite sıralama noktası; ışığın aydınlattığı katmanlar
  (katman maskesi); aynı anda etkili ışık sınırı 16'dan 32'ye.
- Tuval katmanı (Godot CanvasLayer): ekrana sabit sprite, çokgen, çizgi ve metinler.
- Yol ve Yol Takipçisi (Godot Path2D/PathFollow2D): düz ya da yumuşak, açık ya da kapalı
  rotalar; hız, başa dön / gidip gel / dur, yöne dönme, kayma; editörde sahnede çizilir.
  "Hareketli platform" şablonu üstündekini taşır.
- Alt görüntü (Godot SubViewport): sahneyi bir dokuya çizer; sprite, çokgen, arayüz resmi ve
  materyaller `viewport:<ad>` ile gösterir (mini harita, ayna, güvenlik kamerası ekranı).
  Kendini örnekleme koruması; "Mini harita" şablonu.
- Düzeltme: sahnedeki "Ekle" listesi bazı şablonları göstermiyordu (Kaydırma kutusu, Metin
  kutusu, Açılır liste, Sekmeler).

## Girdi
- Oyun içi tuş atama: `Input::pressedBinding` + `InputMap::rebind` (çakışan tuş diğer
  eylemden kalkar), `resetToDefaults` / `resetAction`; oyuncunun tuşları kayıt klasöründe
  `player.input.json` olarak kendiliğinden saklanır.
- Dokunmatik ekran: parmak listesi, oyun görünümü koordinatı.
- Ekran düğmeleri: Düğme'nin "Girdi eylemi" alanı (çoklu dokunma), `Input::setVirtualAction`.

## Editör
- Çoklu seçim: hiyerarşide Ctrl/⌘ ve Shift, sahnede Shift/⌘ ve kutu seçimi; toplu taşıma,
  döndürme, ölçekleme; Inspector'da ortak alanların birlikte düzenlenmesi (yansımadan);
  çoğalt/sil bütün seçime.
- Sahne sekmeleri: birden çok sahne/prefab açık, her birinin kendi geçmişi, seçimi ve
  görünümü; kaydedilmemiş sekmede kapatırken soru, çıkışta bütün sekmeler.
- Hızlı Aç (Ctrl/⌘+P; bulanık dosya adı, @ ile nesne), Dosyalarda ara (Ctrl/⌘+Shift+F),
  kod editöründe bul/değiştir (eşleşmeler vurgulu) ve satıra git (Ctrl/⌘+G).
- Pano: kes/kopyala/yapıştır (sistem panosunda JSON; sahneler ve editör pencereleri
  arasında, dünya konumu ve alt ağaçla); sağ tıkta "Buraya yapıştır".
- Varlık işlemleri (Proje paneli): yeniden adlandır (F2), klasöre sürükleyerek taşı, Çöp
  Sepeti'ne taşı (Delete). Taşımada sahne, prefab, script ve project.json'daki başvurular
  güncellenir (önce kaç dosyada kaç yer olduğu gösterilir); .meta ve .tileset.json yan
  dosyaları birlikte gider; açık sahneler, geri alma geçmişi ve kod editörü yeni yolları alır.
  Silmeden önce kullanım uyarısı. Seçili dosyanın bilgi şeridi: küçük resim, boyut, içe
  aktarma ayarı.
- Geçmiş paneli (Görünüm > Geçmiş, Inspector'ın yanında): sahnenin geri alma adımları
  etiket ve saatiyle ("Eklendi: Coin 2", "Kutu · Sprite", "Yeniden adlandırıldı: A → B",
  "3 nesne · Dönüşüm"); tıklanan adıma tek seferde dönülür, geri alınanlar soluk,
  kaydedilmiş adımda "kayıtlı". Etiketler anlık görüntülerin farkından kendiliğinden çıkar.
- Cetvel ve kılavuz çizgileri: sahnenin kenarında dünya koordinatlı cetvel; cetvelden
  sürükleyerek kılavuz, cetvele bırakınca silinir (sahne başına saklanır). Sürüklenen nesne
  diğer nesnelerin kenar ve merkezlerine ve kılavuzlara oturur (pembe hiza çizgisi). Izgara
  ve kenetleme ayarları artık kalıcı.
- Canlı hata ayıklayıcı: "Ayrı pencerede oyna" ile açılan oyun editörün Canlı Oyun paneline
  bağlanır (yalnız 127.0.0.1): sahne ağacı, seçilen nesnenin bileşenleri (canlı düzenlenir),
  FPS/çizim/sistem süreleri, duraklat, oyunun günlüğü Konsol'da "[oyun]" önekiyle ve
  "Hata ayıklayıcıyı iliştir" (macOS'ta lldb, Windows'ta Visual Studio). Dışa aktarılan oyun
  bayrak verilmedikçe hiçbir port açmaz.
- Profiler: GPU kare süresi artık OpenGL (zaman sorgusu) ve Vulkan'da (zaman damgası) da
  ölçülür; tahmini GPU belleği (doku ve render hedefi sayısı/MB) ve en büyük dokular.
- Kısayol düzenleyici (Ayarlar > Kısayollar): her eylemin tuşu değiştirilir, kaldırılır ya da
  varsayılana döner; çakışan kısayol öbür eylemden alınır. Menüler, palet ve Hakkında
  tablosu yeni tuşları gösterir; seçimler shortcuts.json'da kalıcı.
- Çeviri tablosu düzenleyicisi: Proje panelinde bir CSV'ye çift tıklayınca ızgara olarak açılır
  (anahtar + dil sütunları); eksik çeviriler vurgulanır ve dil başına sayılır, anahtar ve dil
  eklenir, satır silinir. Kaydedince sahnedeki yazılar hemen yenilenir.
- Özel tema: Görünüm > Tema > Özel temayı düzenle; bir hazır temadan başlayıp zemin, yazı,
  vurgu ve degrade renkleri canlı seçilir, custom_theme.json'da kalıcı.
- Hazır shader efektleri: Shader Materyali kartında "Hazır efekt..." galerisi (13 efekt: renk,
  hareket, geçiş, yüzey, ekran); seçilen efekt projeye kopyalanır, gürültü isteyenler için
  döşenebilir doku üretilir. Uniform yorumları alanın ipucu olur; "Tümünü varsayılana döndür".
- Proje güven sorusu: bu bilgisayarda ilk kez açılan, script'i olan proje açılmadan önce
  sorulur (Güven ve aç / Kısıtlı modda aç / Vazgeç). Kısıtlı modda hiçbir proje kodu
  derlenmez ya da yüklenmez; Oynat, ayrı pencerede oynatma ve dışa aktarma kapalıdır, üstteki
  şeritten güvenilir. Oluşturulan, script'siz ve daha önce açılmış projeler sorulmaz; liste
  ayar klasöründe (trusted_projects.json).
- Düzeltme: proje değişirken eski projenin derlemesi sürüyorsa onun modülü yeni projede
  yüklü kalabiliyordu; derleme artık modül bırakılmadan önce bekleniyor.
- Windows: büyük test dosyası MSVC'nin bölüm sınırını aşıyordu (C1128); `/bigobj` eklendi.
- Karo ayarları (Tile Paleti > Karo ayarları): karo başına çarpışma şekli (dolu, yok, tek
  yönlü platform, üst/alt yarı, rampa), gölge, animasyon (karo ve sağındakiler, hız) ve
  script'lerin okuduğu özellikler (`Autotile::tileProperty` / `tileNumber`). Karo setinin
  .tileset.json dosyasında; palette küçük işaretlerle görünür. Çarpıştırıcı üretimi, gölge ve
  yol bulma bunlara uyar; animasyonlu karolar yalnız kare değişince parçayı yeniden kurar.
  Tiled karo setlerindeki animasyon ve özellikler de aktarılır.
- Animasyon durum makinesi (Animasyon Ağacı bileşeni + Durum Makinesi paneli): durumlar
  Animasyon Oynatıcı animasyonlarını ya da sprite kliplerini oynatır; geçişlerde koşullar
  (sayı karşılaştırma, bayrak, tetik), "bitince geç", çapraz geçiş süresi ve "herhangi
  durum"dan geçişler; 1D karışım (hıza göre yürü/koş). Script yalnız parametre yazar
  (`setAnimParam`, `setAnimFlag`, `fireAnimTrigger`, `animState`, `onAnimationState`).
  Grafik editörü: sürükle-bırak durumlar ve geçişler, yakınlaştırma, oynarken canlı durum.
- Windows: arama sonuçlarında CRLF dosyaların satır sonundaki `\r` kırpılır.
- Yol eğri editörü: Path2D'ye Bezier tutamaçları (nokta başına giriş/çıkış; yumuşak yola
  eklenince şekil korunur; eklenen nokta eğriyi bozmaz). Sahnede nokta düzenleme: yol, çokgen,
  çarpıştırıcı, çizgi ve ışık engelleyici noktaları sürüklenir, çift tık ekler, sağ tık/Delete
  siler; yolda Alt+sürükle tutamaç çeker, sağ tık Yumuşat/Köşe yap.
- Sprite sayfası dilimleyici: ızgara (sütun × satır ya da kare boyu), kenar boşluğu ve kareler
  arası aralık (Sprite Animasyonu'nda yeni `margin`/`spacing`), saydam şeritlerden otomatik
  ızgara, karelere tıklayarak klip, her satırı klip yapma (boş kareler atlanır), önizleme.
  Inspector'daki Sprite Animasyonu kartından ya da Proje panelinde görsele sağ tıkla açılır.
- Dışa aktarmada sprite atlası: yalnız Sprite dokusu olarak kullanılan küçük PNG'ler atlas
  sayfalarına paketlenir (kenar pikselleri paya uzatılır, içe aktarma ayarı aynı olanlar aynı
  sayfada), orijinaller pakete konmaz. Oyun `atlas/atlas.json`'u okur ve o yollara atlasın
  bölgesini gösteren bir doku görünümü verir (`Renderer2D::createTextureView`; sprite karesi,
  9 dilim ve script UV'si bölgeye çevrilir). Dışa aktarma penceresinde kutucuk, komut satırında
  `--no-atlas`.
- Oyun penceresinin simgesi: projenin ikonu (`game.icon`) çalışan pencereye de verilir
  (`AppConfig::icon`, `Window::setIcon`); dışa aktarma simgeyi pakete `game_icon.png` olarak
  koyar. Son Fener'e piksel sanatı bir simge eklendi.
- Kalite (C5): çökme işleyicisi (`Platform/CrashHandler`: macOS'ta sinyaller + ayrı sinyal
  yığını, Windows'ta yakalanmamış istisna süzgeci + StackWalk64; editör, oyun ve testler çökünce
  yığın izini `crash.log`'a ve stderr'e yazar, editör ve oyun pencereyle haber verir).
  `tools/sanitize.sh` + `mac-asan` ön ayarı (ASan + UBSan ile bütün testler ve fuzz). Fuzz
  hedefleri (sahne JSON'u, game.pak, project.json; libFuzzer biçimi + her derleyicide çalışan
  mutasyon sürücüsü, JSON ağacında bozma; ctest'te 3000'er girdilik duman koşusu). İlk koşular
  dört tanımsız davranış buldu (düzeltildi): `Navigation`'da sınır dışı float→int çevirisi,
  `AssetManager::loadFont`'ta dev font boyu (font boyu artık en çok 512 px'te hazırlanır),
  `ParticleSystem`'de dev yayma hızı, `SpriteAnimationSystem`'de sütun × satır taşması;
  çöken girdiler `tests/fuzz/corpus/` altında gerileme çekirdeğidir. Ortak `tests/TestHarness.h`;
  editör testleri ayrı `editor_tools` programında. Script API başvurusu `docs/API.md`
  (`tools/make_api_doc.py`, ctest `api_doc`) ve SDK sürüm/kararlılık politikası.
- Bitirme belgesi: `docs/BITIRME.md` (19 bölüm: mimari, kare döngüsü, sahne modeli, script'ler,
  fizik, çizim, yol bulma, ses, arayüz, animasyon, editör, dışa aktarma, kalite güvencesi, örnek
  oyun, ölçümler) ve Word sürümü `docs/BITIRME.docx` (`tools/md_to_docx.py`: kapak, içindekiler,
  sayfa numarası; yalnız standart Python). Sunum ve demo videosu planı `docs/SUNUM_VE_DEMO.md`.
- `tools/install_mac.sh`: kaynağın son halini Release derleyip /Applications/MyEngine.app
  olarak kurar (Launchpad/Spotlight hep güncel motoru açar; önceki yabancı kurulum Çöp
  Sepeti'ne taşınır).

## Kayıt
- Kayıt sürümü: `GameData::setVersion`, `loadedVersion`, `saveVersion(yuva)`.
- Kalıcı nesneler (Persist bileşeni): konum, seçilen bileşenler ve script ayarları kayda
  kendiliğinden girer; oyunda yok edilen nesne kayıtta da yok kalır. Yükledikten sonra
  kapanan sahne yüklenen kaydın üstüne yazmaz.

## Yol bulma
- Taşınabilir yol bulma engeli (yalnız değişen hücreler yenilenir; yolu kesilen ajan
  yeniden yol arar) ve ajanlar arası yerel kaçınma (RVO).

## Arayüz
- Kaydırma kutusu (tekerlek, çubuk, odak takibi; içi kırpılır) ve ipucu. Script'te
  `scrollUI`, `uiScroll`, `scrollUIToEnd`.
- Metin kutusu: yazma, silme, ok tuşları, yapıştırma, parola, harf sınırı, IME. Yazarken
  klavye eylemleri susar. Script'te `onTextSubmitted`, `onTextChanged`, `uiText`,
  `isTypingText`.
- Açılır liste ve sekmeler (fare ve klavye). Script'te `onItemSelected`, `onTabChanged`,
  `uiSelected`, `setUISelected`.
- Arayüz teması (`.theme.json`): alt nesnelere geçer; kontrolde değiştirilmemiş alanlar
  temadan gelir. Inspector'da oluşturma ve düzenleme.

## Yazı
- Yazı tipindeki her harf çizilir: atlasta olmayan harfler (Kiril, Yunan, CJK…) ilk
  kullanıldıklarında eklenir, atlas gerekirse büyür. Eskiden sabit kümenin dışı "?" idi.
- Zengin metin: `[color=…]`, `[b]`, `[img]` (etikette ve metin bileşeninde *Zengin metin*).
- Metin bileşenine satır genişliği (kaydırma), etikete *Kutuya sığdır*.

## Ekran ölçekleme
- Ayarlar > Görüntü > Ekran ölçekleme: Kapalı / Tuval / Görüntü alanı; en-boy oranı Koru /
  Genişlet / Ger; tam sayı ölçek, piksele oturtma, açılış penceresi. Pixel-art tabanı
  (320×180 gibi) artık seçilebilir. Oyun, editörün Oynat görüntüsü ve Oyun önizlemesi aynı
  kuralla çizilir; fare ve `mouseWorldPosition()` bantları hesaba katar.

## Ses
- Veri yolları (Ayarlar > Ses): Ana, Müzik, Efekt, Arayüz, Ortam; ses düzeyi, sessiz, solo.
  Yol başına alçak geçiren süzgeç ve yankı. Ses Kaynağı yolunu seçer; müzik, `playSound` ve
  düğme tıklamaları kendi yollarından geçer. Script'ten `AudioEngine::setBusVolume`,
  `setBusMuted`, `setBusSolo`, `setBusLowPass`, `setBusEcho`.
- 2D konumsal ses: Ses Kaynağı'nda *Konumsal* (iç yarıçap, duyulma uzaklığı; sahnede
  çemberleri), script'te `playSoundAt(dosya, konum)`. Dinleyici sahnenin kamerasıdır.

## Kayıt ve ayarlar
- `Settings::set/get`: oyuncu ayarları kayıttan ayrı ve kendiliğinden kalıcı (kayıt yüklemek
  ses düzeyini sıfırlamaz). Son Fener'in ayarları buraya taşındı.

## Parçacıklar
- `spawnBurst` görünüm alır (`BurstStyle`: karışım, ışıksız, yerçekimi, katman, her yöne,
  görsel) ve editörde tasarlanmış yayıcı prefab'ından patlama kurulabilir.

## Script'ler (IDE)
- Editör derlerken `.myengine/compile_commands.json` yazar ve kökte `.clangd` önerir:
  VS Code (clangd) ve CLion'da tamamlama ve hata işaretleri gerçek derlemeyle aynı.

## Girdi
- Varsayılan girdi haritasında W artık yalnız `move_up`: zıplama Boşluk ve kol A
  (yukarı nişan alan oyunlarda W zıplatmaz; istenirse Ayarlar > Girdi'den eklenir).

## Yazı tipleri
- Boş proje şablonu dört OFL yazı tipiyle gelir (Inter, Pixelify Sans, PT Serif, Patrick Hand);
  editörde yazı tipi seçici her dosyayı kendi biçimiyle gösterir.

## Parallax
- Kayma kökü seçeneği: *Kendi konumu* katmanı editörde konduğu yerde gösterir (yeni
  katmanlarda varsayılan); düzenleme görünümünde isteğe bağlı parallax önizlemesi.

## Editör
- Script'i olan nesneye ikinci script eklenmek istenince "Bileşen ekle" onu bir çocuk nesneye kurar.

## Kamera
- Takipte öne bakma (hedefin hızına göre) ve ölü bölge (küçük hareketlerde kamera durur);
  editörde ölü bölge kamera çerçevesinin içinde görünür.

## Fizik
- Zincir / ip köprü bileşeni: tek nesneden halkalar ve eklemler oyun başlarken kurulur;
  gevşeklik, uçların bir nesneye bağlanması, serbest uç, halka görseli ya da prefab'ı, ip çizgisi.

## Düzeltmeler
- Windows: derleme (`std::max` ile `windows.h` makrosu) ve 400 seviye iç içe bozuk
  sahne dosyasında yığın taşması (derinlik artık inmeden ölçülür; sınır 128).

---

# v5.0 — KATMANLI MİMARİ (Faz B)

Motorun iç yapısı katmanlara ayrıldı; script API'si (`<Engine.h>`) aynı kalır.
Mimari: `docs/MIMARI.md`; plan ve ilerleme: `docs/BUYUK_PLAN.md`.

## Katmanlar ve sahne sistemleri
- Motor kaynakları `Engine/<Katman>/` altında (klasör = katman; `tools/check_layers.py`).
  Script'ler yine yalnız `<Engine.h>` include eder; eski `ECS/Script.h`, `ECS/Components.h`,
  `Core/Input.h`, `Scene/SceneManager.h` yolları 5.x boyunca yönlendirici olarak çalışır.
- Sahnenin kare sırası bir sistem boru hattıdır (`scene.systems()`): oyun kendi sistemini
  bir sistemin önüne/arkasına ekleyebilir, her sistemin süresi Profiler'da görünür.
- Projelerin script modülleri yeni sürümle yeniden derlenir (editör bunu kendiliğinden yapar).
- Motor durumu ikiye ayrıldı: süreç düzeyi (`EngineContext`: pencere, cihaz, doku
  önbelleği, ses aygıtı) ve oyun oturumu (`GameSession`: sahne yığını, GameData,
  rastgele tohum, girdi bağlamaları, dil, çalan sesler). Editör her Oynat'ta taze
  bir oturum kurar; Durdur'da oyunun değiştirdiği hiçbir şey editöre ya da sonraki
  Oynat'a taşınmaz (önceden GameData değerleri ve oyunun seçtiği dil kalıyordu).
- Motorun statik verisi başlıklardan çıktı: script modülleri ve DLL motor durumunun
  ikinci bir kopyasını göremez. Başlıklarda değiştirilebilir statik ctest'te yasak.

## Bileşen kaydı
- Her yerleşik bileşen tek yerde tanımlı (`Scene/Reflection/BuiltinComponents.cpp`):
  alanlar, sahne dosyasındaki anahtarlar, yükleme sınırları, editör menü adı ve
  simgesi, canlandırılabilir alanlar. Sahne dosyası kaydı/yüklemesi, "Bileşen ekle"
  menüsü, Inspector kart başlıkları, hiyerarşi simgeleri ve animasyon izleri bu
  kayıttan üretilir. Sahne dosyası biçimi bayt bayt aynı kaldı (altın dosyalar).
- "Bileşen ekle" menüsü kategorilere göre gruplu (önceden kategoriler karışıktı).

## Script modülü güvenliği
- Modül yüklenirken ABI kimliği denetlenir: eski başlıklarla derlenmiş modül
  (motor güncellendi, script'ler derlenmedi) ya da motor kodunun kopyasını
  içeren modül "script'leri yeniden derleyin" iletisiyle reddedilir
  (önceden çökebilir ya da sessizce yanlış çalışabilirdi).

## Editör
- Bütün eylemler tek kayıtta (`EditorActions`): menüler, Hızlı Komut, kısayollar,
  sağ tık menüsü ve Hakkında'daki kısayol tablosu aynı listeden. Hakkında artık
  bütün kısayolları gösterir; Hızlı Komut'a sahne açma, araçlar, Tiled içe aktarma,
  ayrı pencerede oynatma ve Proje Yöneticisi eklendi.
- Editör kodu alan klasörlerinde (`Editor/App, Viewport, Shell, Document, Play,
  Project, Dialogs, Panels, Tools, UI, Content`); 5300 satırlık EditorApp.cpp bölündü.
- Giriş noktaları ikiye ayrıldı: `Apps/Editor/main.cpp` ve `Apps/Player/main.cpp`
  (ortak oyun başlatıcısı `Runtime/GameLauncher`).

## Oyun ve editör ayrıldı
- Dışa aktarılan oyun artık editörü ve Dear ImGui'yi taşımıyor: çalıştırıcı
  8,6 MB'tan 6,3 MB'a indi, örnek oyunun zip'i 6,1 MB'tan 5,4 MB'a.
- ImGui çizim arka uçları (OpenGL, Metal, Vulkan) RHI'den editöre taşındı.
- **Uyumluluk notu:** `<imgui.h>` include eden bir script artık derlenmez.
  Bu tür script'ler önceden editörde çalışıyordu ama arayüzü oyunda
  bulunmayan bir kütüphaneye dayanıyordu; oyun içi arayüz için UI
  bileşenleri (`UIButtonComponent`, `UILabelComponent`…) kullanılır.

## Örnek oyun: Son Fener
- Eski platform örneğinin yerine üç bölümlük aksiyon-platform oyunu
  (`templates/sonfener`): fener hem ışık hem can, ışıktan kaçan Gölgeler,
  sandık-plaka-kapı bulmacası, hareketli platformlar, ip köprü, yükselen lav,
  menü, ayarlar (ses, sarsıntı, dil), duraklatma ve son ekranı. Örnek
  shader'lar, shader vitrini ve Tiled örneği bu şablondadır.
- Proje yöneticisi şablonları `template.json` sırasıyla listeler; motor kodu
  hiçbir örnek oyunun adını bilmez.

## Yeni
- `quitGame()`: dışa aktarılan oyunda uygulamayı kapatır, editörde yalnız
  oynatmayı durdurur (`Application::get()->quit()` editörü de kapatıyordu).
- Dünya yazısına "Işıktan etkilenmez" seçeneği (`TextComponent::unshaded`).
- Sahne açılamazsa nedeni editörün durum çubuğunda görünür.

## Düzeltmeler
- macOS: uygulama her açılışta "pencereleri yeniden aç" diye sormaz.
- Tilemap 2D ışıktan etkilenir (harita (0,0) dışındayken ışık kaymış yere düşüyordu).
- Kinematik gövde script'ten ışınlanabilir (büyük konum değişikliği sessizce kesiliyordu).
- Çok satırlı sprite sayfası doğru sırayla oynar: kare 0 görselin sol üstü
  (satırlar alttan sayılıyordu). **Uyumluluk notu:** çok satırlı sayfayı bu
  hataya göre ters dizmiş bir proje satır sırasını düzeltmelidir.
- Sahne dosyasındaki adlar (geçiş eğrisi, karışım, gövde türü…) büyük/küçük
  harfe duyarsız okunur; `"In"` bütün sahneyi açılmaz yapmaz.
- `overlaps()` daire, kapsül ve çokgen çarpıştırıcının sınır kutusunu kullanır
  (kutu çarpıştırıcı yoksa sprite boyutuna düşüyordu).
- 0–15 dışındaki çizim katmanı için uyarı (sessizce sıkıştırılıyordu).
- Belge: iki kinematik gövde temas üretmez; tetik çarpıştırıcı ya da `overlaps()`.

---

# v4.1 — HATA DÜZELTMELERİ (Faz A), KOD TAMAMLAMA

Bu sürüm yeni mimariye (v5.0) geçmeden önce motorun mevcut yapısındaki
hataları kapatır. Plan ve ayrıntılar: `docs/BUYUK_PLAN.md`.

## Fizik
- Script, tween ya da Inspector'ın taşıdığı nesnenin çarpıştırıcısı da taşınır
  (Transform ile gövde iki yönlü eşitlenir). Kinematik platform taşınınca hız
  kazanır, üstündeki karakteri götürür.
- Kuvvet (`applyForce`) 30, 60 ve 144 FPS'te aynı etkiyi verir.
- Oyun sırasında değiştirilen gövde/çarpıştırıcı/eklem ayarları uygulanır;
  canlı gövdeye eklenen çarpıştırıcı gövdeyi baştan kurmaz.
- Aynalı ölçekte ofsetler, NaN koruması, eklemin silinen hedefin adaşına
  bağlanmaması, kesin örtüşme sorguları (`overlapCircle/Box`).

## Script yaşam döngüsü ve sahneler
- İlk karedeki ve spawn anındaki çarpışmalar kaybolmaz (`onCreate` fizikten
  önce çalışır; `spawn` script'i hemen başlatır).
- `onCreate`'i hata veren script her kare yeniden kurulmaz; script `onDestroy`
  çalışırken nesnenin bileşenleri yerindedir.
- `every()` doğru sıklıkta çalışır; Durdur'dan sonra oyun sahnesi kendiliğinden
  açılmaz; sahne geçişinde önce eski sahne kapanır.

## Oynat oturumu
- Durdur'da oyunun başlattığı bütün sesler susar; ana ses düzeyi, girdi
  eylemleri, fare yakalama ve rastgele tohum Oynat'tan önceki haline döner.
- Editörün Duraklat düğmesi müziği ve sesleri de dondurur; üstüne sahne
  itilince alttaki sahnenin sesleri bekler.
- Değişen PNG dosyaları Oynat'ta ve editöre dönünce yeniden yüklenir.

## Yol bulma
- Izgara statik engeller değişince kendiliğinden yenilenir, ilk karede de
  engelleri görür; kamera sınırlarını ve ajan hedeflerini kapsar.
- Dinamik gövdeli ajan varınca durur; yerçekimi altında yalnız yatay hız yazar.

## Prefab ve hiyerarşi
- `spawn` prefab'ı bir kez kurar; 10 bin nesneli sahnede bile hızlıdır.
- Prefab örneğinin bütün grupları silinince bu kayda geçer.
- Sıfır ölçekli ebeveyn çocuğu bozmaz.

## Çizim
- Vulkan, o an çizilen karenin kullandığı dokuyu silmez; ekran görüntüsü
  sunumdan önce alınır; editör küçük resimleri 128'den sonra boş kalmaz.
- Silinen dokunun tanıtıcısı başka bir resmi çizmez (Metal/Vulkan).
- Pencere boyutlandırılırken HDR hedefleri birikmez.
- Editör görüntü alanları Retina'da tam çözünürlükte çizilir.

## Editör
- Kod tamamlama (README > Kod tamamlama).
- ⌘/Ctrl+R gizmo'yu Ölçek'e almaz; macOS'ta Backspace nesneyi siler; komut
  paleti Esc ile kapanır.
- Geri al kaydedilmiş hale dönünce sahne temiz sayılır; proje değişiminde
  kaydedilmemiş sahne sorulur; açık sahnenin JSON'u kod editöründe
  kaydedilince düzenlemeler sessizce atılmaz.
- Serbest taşıma kenetlemeye uyar, ızgara kenetleme adımını gösterir;
  sürükleme imleç görüntüden çıkınca kopmaz.
- Hiç kaydedilmemiş sahnenin kurtarma kopyası silinmez.

---

# v4.1 öncesi tarama — MANTIK HATALARI, KULLANILABİLİRLİK, ARAYÜZ

## Mantık hataları
- Kamera sarsıntısı konuma kalıcı yazılıyordu (takipsiz kamera kayardı).
- Script güncellemesi EnTT görünümünde dönüyordu; bir script başka script'li
  nesneyi silince tanımsız davranış. destroy() çalışan script'i siliyordu.
- Script dinleyicileri ve zamanlayıcıları script silinince kalıyordu (çökme).
- Signal: yayın sırasında sökülen dinleyici yine çağrılıyordu.
- Tween: gecikmesi biten tween karenin dt'sini bozuyordu.
- Oyun sırasında eklenen fizik gövdeleri hiç kurulmuyordu.
- Yol bulma ajanı fizik gövdesini 32 kat hızlı sürüyordu.
- Script hızı fizik gövdesinde m/sn, belgede ve karakterde px/sn idi.
- Kare sayısı küçülünce sprite animasyonu taşıyordu; adsız Script bileşeni
  kaydedilmiyordu.

## Yeni
- Ayarlar penceresi (Genel, Görüntü, Girdi, Fizik katmanları, Editör > Çizim).
- Çizim arka ucu seçimi (editör ve oyun); Windows paketi Vulkan, macOS paketi
  OpenGL de içerir; açılamayan arka uçta diğerine geçilir.
- Script ayarları (properties), onCollision, spawn, mouseWorldPosition.
- Inspector Script kartı: Yeni script, Kodu aç, canlı ayarlar.
- Kardeş nesnelerde benzersiz ad; hiyerarşide aynı ad uyarısı.

## Arayüz
- Derinlik katmanlı tema: gömük alanlar, kabarık düğmeler, kenarlı paneller.
- Lucide simgeleri (ISC).
- Kenetleme aracı durumunu yazar; menüler gruplu, yerinde olmayan öğeler taşındı.

---

# v4.0.1 — GÜVENLİK SIKILAŞTIRMASI (Windows)

- Editörün çalışma klasörü açık projedir. Windows'ta yalın adla çağrılan
  sistem araçları (`curl.exe`, `cmd.exe`, `explorer.exe`, `winget`) artık
  yalnız sistem klasörlerinde ve PATH'in mutlak klasörlerinde aranır; projeye
  konmuş sahte bir program çalışmaz. DLL'ler çalışma klasöründe aranmaz
  (`SetDllDirectoryW("")`), cmd'nin başlattığı komutlar da
  (`NoDefaultCurrentDirectoryInExePath`). Derleyici aranırken PATH'teki göreli
  girdiler atlanır. Windows testi sahte programları gerçekten projeye koyup
  çalışmadıklarını doğrular.
- Kurulumsuz zip'in girdileri `/` ayırıcıyla yazılır (Windows PowerShell 5.1
  `\` yazıyordu; zip başka sistemlerde bozuk açılırdı). CI bunu ve zip'in
  bütün dosyalarla açıldığını denetler.
- README: indirilen dosyanın SHA-256 ile doğrulanması, editörün ağ kullanımı,
  başkasından gelen projeler.
- Windows CI hızlandı: testler (Debug) ve paket (Release) iki ayrı makinede
  aynı anda; derleme Ninja ve sccache ile (GitHub Actions önbelleği), değişmeyen
  dosyalar yeniden derlenmez. `MyEngine.ps1` bunu `MYENGINE_SCCACHE` verilince
  yapar (Visual Studio ortamını alır, `build\windows-ninja`, hata ayıklama
  bilgisi `/Z7`); `/MP` yalnız Visual Studio üretecinde. Paket denetimi Visual
  C++ çalışma zamanı DLL'lerini de arar.

---

# v4.0 — SON KULLANICI SÜRÜMÜ: KURULUM, PROJELER, SCRIPT'LER, TEK DOSYA OYUN

MyEngine artık kaynak kodu olmadan indirilip kullanılabilir: proje oluşturma,
C++ script yazma, oyunu tek dosya olarak dışa aktarma ve güncelleme son
kullanıcı için hazır.

## 📦 Dağıtım

- **macOS:** `tools/package_mac.sh` → `MyEngine2D-<sürüm>-macOS.dmg`: açılan
  pencerede uygulama, Uygulamalar kısayolu, ok ve yönerge (arka plan
  `tools/make_dmg_background.cpp`, düzen `tools/dmg_settings.py`, dmgbuild).
  Evrensel (Apple Silicon + Intel), macOS 12+, yalnız sistem framework'leri:
  SDL2, Box2D, GLM, glslang, SPIRV-Cross statik ve kaynaktan
  (`tools/build_deps_mac.sh`). Uygulama ikonu. Ad-hoc imza; Developer ID ve
  notarizasyon isteğe bağlı (`MYENGINE_SIGN_ID`, `MYENGINE_NOTARY_PROFILE`).
  Paketleme kendini dener: editör açılır, şablondan proje (derleyiciyle ve
  derleyicisiz) dışa aktarılır, oyun çalışır, script modülünün beklediği her
  sembolün çalıştırıcıda olduğu doğrulanır.
- **Windows:** kurulum programı `MyEngine2D-<sürüm>-Windows-x64-Setup.exe`
  (Inno Setup, `tools/windows/MyEngine2D.iss`): yönetici izni istemez, Başlat
  menüsü ve isteğe bağlı masaüstü kısayolu, Ayarlar > Uygulamalar'dan kaldırma,
  aynı kimlikle yerinde güncelleme (açık editörü kapatmayı önerir, eski motor
  verilerini temizler). Kurulumsuz kullanım için aynı içerikte zip. Motor
  `MyEngineCore.dll`; paket `MyEngine.exe` + DLL'ler (Visual C++ çalışma zamanı
  dahil) + `engine\` (şablonlar, fontlar, oyun çalıştırıcısı, script SDK'sı,
  lisanslar). UTF-8 kod sayfası manifesti (Türkçe karakterli yollar), uygulama
  ikonu, editörde sürüm bilgisi; dışa aktarılan oyunun .exe'sine oyunun adı ve
  sürümü yazılır. İsteğe bağlı Authenticode imzası (`MYENGINE_SIGN_PFX`).
  GitHub Actions Setup.exe'yi sessizce kurar, kurulan editörle örnek projeyi
  dışa aktarır ve kaldırır.
- **Sürüm yayınlama:** `tools/release.sh` macOS ve Windows dosyalarını bir
  GitHub sürümüne (önce taslak) yükler; editörlerin güncelleme denetimi bu
  sürümü bulur.
- Motor verileri uygulamanın içinde (`Resources/engine`, `engine\`); kullanıcı
  verisi dışarıda: ayarlar, önbellek, günlükler kendi klasörlerinde.

## 🗂️ Projeler

- **Proje Yöneticisi** (açılış ekranı): şablondan yeni proje (Platform oyunu
  örneği, Boş proje), son projeler, klasörden aç. Projeler varsayılan olarak
  Belgeler/MyEngine Projeleri altında; şablonlar salt okunur.
- Örnek oyun motordan ayrıldı: `templates/platformer` (sahneler, varlıklar,
  script'ler, shader örnekleri).
- `project.json`: ad, `formatVersion`, `engineVersion`, başlangıç sahnesi,
  oyun ayarları (başlık, çözünürlük, sürüm, kimlik, ikon). Bilinmeyen alanlar
  korunur; eski biçim yedeklenip taşınır; daha yeni motorun projesi uyarılır.

## 🧩 C++ script'leri

- **Kod editöründe hata işaretleri:** C++ dosyası yazılırken (kaydetmeden)
  arka planda derleyiciyle denetlenir (`ScriptBuilder::checkSyntax`: kaydedilmemiş
  metin `#line` ile asıl dosyanın adı ve satırlarıyla raporlanır, yalnız
  sözdizimi/anlam denetimi). Hatalı satır boyanır, hatalı yer dalgalı çizgiyle
  işaretlenir, ileti satır sonunda ve ipucunda; olukta işaret, alt şeritte
  sayaç (tıkla / F8: sonraki hata) ve imleç konumu. Başlıktaki hata `#include`
  satırına, şablon hatası "requested here" satırına bağlanır. Kaydetme
  derlemesinin sonuçları da işaretlere yansır; Konsol'daki hata satırına
  tıklamak dosyayı o satırda açar.
- Derleyici yokken editör onu arka planda arar; kurulum bitince script'ler
  kendiliğinden derlenir. Windows'ta "Script derleyicisini kur" Build Tools'u
  winget ile kurar.

- **ScriptBuilder:** projenin `Scripts/**/*.cpp` dosyaları derleyiciyle
  doğrudan derlenir (macOS clang++, Windows MSVC cl/link — Build Tools vswhere
  ile bulunur); CMake ve motorun kaynak kodu gerekmez. Artımlı, paralel; hata
  satırları proje köküne göre. Başlıklar ve bayraklar uygulamayla gelen script
  SDK'sından (`tools/make_script_sdk.py`).
- Anında yeniden yükleme her projede; derleyici yoksa DERLEYİCİ YOK rozeti ve
  kurulum yönlendirmesi. Örnek proje hazır derlenmiş script'lerle gelir:
  derleyicisiz de açılır, oynanır, dışa aktarılır.

## 🎮 Dışa aktarma

- Editörsüz **oyun çalıştırıcısı** (MyEnginePlayer). macOS: tek `Oyun.app`
  (`game.pak`, Release script modülü, Info.plist, PNG'den ikon, imza) +
  `Oyun-macOS.zip`. Windows: `Oyun\Oyun.exe` (paket .exe'nin sonunda) +
  DLL'ler + `Oyun-Windows.zip`.
- **game.pak / VirtualFS:** sahne, prefab, doku, font, shader, girdi haritası
  ve ses (akan müzik dahil) paketten okunur.
- Dışa aktarma penceresi ayarları projeye kaydeder, arka planda ilerleme
  gösterir; sonunda Klasörde göster / Oyunu aç. Oynat ▾ > Ayrı pencerede oyna.
- Komut satırı: `--export`, `--build-scripts`.
- Oyun açılamazsa oynayana pencereyle söyler; günlük dosyası.

## 🌐 Çeviri

- `Core/Localization`: `translations.csv` ve `translations/*.csv` tabloları
  (RFC 4180: tırnak, hücre içi satır sonu, BOM). Metin bileşenindeki anahtar
  seçili dilde çizilir; yedek sırası bölgesel kod → ana dil → ilk dil.
- Dil `project.json` → `game.language` ("auto" = oyuncunun sistem dili);
  Oynat ▾ > Oyun dili ve dışa aktarma penceresinde seçilir, `game_boot.json`'a
  yazılır. Editör tabloları değişince yeniden yükler; Inspector çeviriyi gösterir.
- Script: `tr(anahtar)`, `tr(anahtar, {değerler})`, `setLanguage`, `language`.

## ✨ GPU parçacıkları

- `GPUParticlesComponent`: adet (≤200 000), ömür, patlama, tek tur, ön ısıtma,
  çıkış şekli (nokta/daire/kutu), yön ± yayılım, hız, yerçekimi, sönüm
  (analitik), dönüş, hıza hizalama, en-boy, boyut/renk geçişi, doku, karışım.
- `Systems/GPUParticles`: kalıcı instance tamponu (parçacık sırası köşe
  renklerinde), yerleşik `builtin:gpu_particles.shader` (vertex() ile zamandan
  konum/renk/boyut/açı; tur başına karışım fonksiyonuyla rastgele), görünürlük
  sınırı, varsayılan yumuşak daire. `ShaderLibrary::registerSource` (dosyasız shader).
- Editör: Inspector kartı (Baştan düğmesi), Ekle → GPU ateş / yağmur / patlama,
  düzenlerken canlı önizleme. Script: `setEmitting`, `restartParticles`.
- Testler: shader üç backend'de derlenir, saat (ön ısıtma, durdurma, yeniden
  başlatma, hız çarpanı), menzil, kayıt; `rhi_parity` "shader" sahnesinde GPU yayıcısı.

## 🔤 Keskin yazı (mesafe alanı / SDF)

- Font atlası her dosya için bir kez, 40 piksellik taban boyutta mesafe alanı
  olarak kurulur (stb_truetype SDF, raf paketleme) ve bütün puntolar paylaşır.
  Yazı büyütülse, kamera yaklaşsa ya da arayüz ölçeklense de keskin kalır.
- Doku kodunda yeni bit (1024): GL, Metal, Vulkan ve kullanıcı shader'larında
  kenar, UV türevinden hesaplanan bir piksel genişliğinde yumuşatılır (Metal'in
  yarım hassasiyetli örneklemesi pariteyi bozmasın diye). `rhi_parity` "batch"
  sahnesinde küçük ve büyütülmüş yazı.

## 🎞️ Animasyon (AnimationPlayer)

- `ECS/AnimationComponents.h`: animasyonlar (süre, döngü/ileri-geri), iz'ler
  (hedef yolu + özellik ya da olay), anahtarlar (değer, geçiş eğrisi).
- `Systems/AnimationSystem`: 23 özellik + `shader:<uniform>`, ikili aramayla
  örnekleme, eğriler (Core/Tween), olay iz'i (AnimationEvent, `ses:` önekli
  olay sesi çalar), AnimationFinished, açılışta çal, hız (eksi = geri).
- Editör: Animasyon paneli (zaman çizelgesi): animasyon ekle/adlandır/sil, iz
  ekleme (hedef ağacı + nesnedeki özellikler + shader parametreleri), anahtar
  ekle/sürükle/sil, sağ tık eğri, cetvel ve önizleme. Önizleme değerleri geçmişe
  ve kayda girmez (Suspend), bitince geri döner. Inspector kartı.
- Script: `playAnimation`, `stopAnimation`, `isAnimationPlaying`,
  `currentAnimation`, `onAnimationEvent`, `onAnimationFinished`.
- Testler: `gameplay_layer` +20.

## 🖱️ Arayüz (UI)

- `ECS/UIComponents.h`: UIRect (çapa + kayma, en küçük boyut, genişle,
  görünür, fare filtresi, açılınca odaklan), Panel, Etiket (hizalama, satır
  kaydırma), Resim, Düğme (dört durum stili, aç/kapa, tıklama sesi), İlerleme
  çubuğu, Kaydırıcı, Onay kutusu, Kapsayıcı (dikey/yatay kutu, ızgara, ortala,
  kenar boşluğu).
- `Systems/UISystem`: referans çözünürlüğe göre ölçek, ağaç sırasıyla yerleşim,
  en küçük boyut hesabı; fare (Input::getGameMouse, editörün Oynat görüntüsü
  dahil), klavye/gamepad odağı (ui_* eylemleri), olaylar (UIButtonPressed,
  UIValueChanged, UIToggled) tarama sonunda yayılır.
- `Renderer/UIRenderer`: yuvarlak köşeli, kenarı yumuşatılmış kutular, 9 dilimli
  resim, odak çerçevesi; yazı ölçeğe uygun piksel boyutunda keskin.
- Editör: Ekle → Arayüz (hazır Menü dahil), Inspector kartları ve hazır konumlar,
  sahnede seçme/taşıma, Yeni Sahne → Menü ekranı arayüzle.
- Script: `buttonPressed`, `onClick`, `uiValue`/`setUIValue`, `setUIText`,
  `showUI`/`hideUI`, `focusUI`, `pointerOverUI`.
- Testler: `gameplay_layer` +29 (yerleşim, kapsayıcılar, tıklama, panel engeli,
  kaydırıcı, onay kutusu, odak gezinmesi, kayıt gidiş-dönüşü).

## 🎨 Shader köşe aşaması

- `.shader` dosyalarında `vertex()`: `VERTEX` (quad'da yerel, çokgende dünya
  konumu), `UV`, `COLOR`, `WORLD_POSITION`, `TIME`, uniform'lar. GLSL 450 →
  SPIR-V → GLSL 330 / MSL; quad ve mesh için ayrı köşe aşaması. GL, Metal ve
  Vulkan'da kullanıcı köşe aşaması; ışık bloğu ve dokular köşe aşamasına da
  bağlanır. `tools/rhi_parity.sh` "shader" sahnesi üç backend'i karşılaştırır.
- Örnek: `shaders/salinim.shader` (çimen/bayrak sallanması).
- `MyEngineShaderc ... --vertex` / `--vertex-mesh`.

## 🛟 Dayanıklılık ve güncelleme

- Otomatik kayıt (dakikada bir) ve çökme sonrası Geri yükle önerisi; oturum
  kilidiyle çökme tespiti.
- Günlük dosyaları (editör, oyun; önceki oturum `.1`).
- Yeni sürüm bildirimi (GitHub releases/latest, günde en çok bir kez, sessiz).
- Konsol paneli diğer iş parçacıklarından gelen satırları güvenle alır.

## 🧪 Testler

Yeni `script_builder` hedefi (17): SDK okuma, kaynaklar, gerçek derleme,
artımlılık, başlık bağımlılığı, hata satırları, Release yapısı.
`scene_correctness` 100 → 114 (şablonlar, sürüm/göç, son projeler, güncelleme
yanıtı), `game_exporter` 21 → 26 (paket içeriği, Info.plist, zip). Toplam 425.

---

# v3.13 — ÖZEL SHADER'LAR (Godot canvas_item)

## 🎨 .shader dosyaları

- **Dil:** Godot `canvas_item` söz dizimi: `shader_type`, `render_mode`,
  `uniform ... : ipucu = varsayılan`, `void fragment()`. Yerleşikler: `UV`,
  `COLOR`, `VERTEX_COLOR`, `TEXTURE`, `TEXTURE_PIXEL_SIZE`, `TIME`,
  `WORLD_POSITION`, `SCREEN_UV`, `SCREEN_PIXEL_SIZE`, `PI`/`TAU`/`E`.
- **İpuçları:** `source_color`, `hint_range`, `filter_*`, `repeat_*`,
  `hint_default_white/black/transparent`, `hint_normal`, `hint_screen_texture`.
  **render_mode:** `unshaded`, `blend_mix/add/sub/mul/premul_alpha`.
- **Derleme hattı (`Renderer/ShaderCompiler`, `ShaderSpirv`):** .shader → GLSL 450
  (batch fragment shader'ı + kullanıcı kodu) → glslang → SPIR-V (Vulkan) →
  SPIRV-Cross → GLSL 330 (OpenGL) / MSL 2.1 (Metal). Üç backend aynı derlenmiş
  kodu çalıştırır. Hatalar kullanıcının dosyasındaki satırla verilir.
- **RHI:** `createShader`/`destroyShader`, draw tanımlarında `shader` alanı; GL
  program önbelleği, Metal'de karışım modu × hedef biçimi başına pipeline,
  Vulkan'da shader modülü + ertelenmiş pipeline'lar. Aydınlatma bloğunda 16 kullanıcı
  değeri ve ekran boyutu.
- **Materyal (`ShaderMaterialComponent`):** sprite, çokgen, çizgi ve tilemap'te.
  Değerler ve dokular sahne dosyasına yazılır. Aynı shader'ı ve aynı değerleri
  kullanan çizimler tek batch'te birleşir. Doku parametreleri en çok 4.
- **Ekran okuma:** `hint_screen_texture` kullanan bir shader varsa sahne RGBA16F
  ara hedefe çizilir; ekran kopyası karede ilk kullanımda bir kez alınır.
- **Sıcak yükleme (`ShaderLibrary`):** dosya değişince yeniden derlenir; hatada
  eski sürüm çizilmeye devam eder.

## 🛠️ Editör

- Inspector'da **Shader Materyali** kartı: uniform'lar kaydırıcı, renk seçici,
  onay kutusu ve doku alanı olarak görünür; her değerin sıfırlama düğmesi var.
  **Yeni shader** ve **Düzenle** düğmeleri.
- Kod editörü `.shader` dosyalarını GLSL olarak renklendirir (anahtar sözcükler,
  yerleşikler). Kaydedince derleme sonucu durum çubuğunda görünür.
- Proje panelinde shader ikonu ve **+ → Shader dosyası** şablonu; dışa
  aktarma `.shader` dosyalarını pakete katar.
- `shaders/`: 10 örnek (dalga, su, çözülme, kontur, vuruş parlaması, gri ton,
  hologram, buzlu cam, ısı titremesi, şok dalgası) ve `ornekler/shader_vitrini.json`.
- `MyEngineShaderc`: komut satırı derleyicisi (`--glsl450`, `--glsl330`, `--msl`).

## 📊 Ölçüm düzeltmeleri

- Editörün 900×600 en küçük pencere sınırı artık yalnız editörde geçerli. Oyun ve
  ölçüm pencereleri istenen boyutta açılır; Godot kıyasında önceden 2,3 kat fazla
  piksel çiziliyordu.
- Ölçüm penceresi öne alınır. macOS arkadaki pencereyi 60 Hz'e kısıyordu;
  overdraw senaryosu 84 FPS'ten 306 FPS'e çıktı.

## 🧪 Testler

`engine_core` 144 → 173 kontrol: çözümleme, ipuçları ve varsayılanlar, satır
numaralı hatalar, üç backend'e derleme, ekran dokusu, materyal serileştirmesi,
değer sıfırlama, materyal kopyalama. `rhi_parity` "shader" sahnesi: quad, mesh,
kalıcı tampon, ışıklı, dokulu ve ekran okuyan shader'lar GL ve Vulkan'da birebir,
Metal'de ±1. Toplam 389.

---

# v3.12 — RENDER GÜCÜ, ÇOK ÇEKİRDEKLİ FİZİK VE GODOT KIYASI

## 📊 Godot 4 ile kıyas paketi

- `bench/godot`: ölçüm senaryolarının Godot 4 karşılığı. Aynı sayılar, dokular
  (aynı formülle üretilir), konumlar, kamera ve çizim sırası; `--shot` ile son kare.
- `tools/compare_godot.sh`: iki motoru dönüşümlü çalıştırır, en iyi koşuları
  yan yana basar (FPS, medyan kare, CPU, fizik adımı).
- `MyEngineRenderBench --window --count N`: doğrudan 1280×720 pencereye;
  yeni senaryolar `empty`, `glow`, `hierarchy`, `overdraw`, `physics_*`.
- Görüntü eşitliği: sprite, tilemap ve overdraw sahnelerinde iki motorun son
  kareleri aynı ya da kanal başına en fazla 1 farklı. Tilemap birebir aynı.
- Apple M4, pilde ölçüm: render senaryolarında başa baş ya da önde
  (hiyerarşi 1,5×, çok dokulu 1,4×, ekran efektli 1,1×); fizikte 3000 gövdede
  kare hızı ~5×, fizik adımı ~19× hızlı (0,8 ms'ye karşı 16 ms). Overdraw'da
  GPU fragment süresi Metal izinde Godot'tan %7 uzun.

## 🎨 Render

- **Godot ile aynı çizim sırası:** aynı katmanda hiyerarşi sırası (sonra gelen
  üstte), her kök kendi alt ağacıyla. Eskiden ters oluşturma sırasıydı.
  Ağaç tek geçişte çizilir; dünya dönüşümü ebeveynden bir kez türetilir.
- **Karışım modları:** Normal, Toplama, Çıkarma, Çarpma (Sprite ve Parçacık).
  Batch shader'ları ön-çarpılmış renk üretir; mod değişince batch bölünür.
- **Çizim başına örnekleme:** filtre (Doku/Keskin/Yumuşak) ve kenar
  (Kapalı/Tekrarla/Aynala); Sprite'ta Döşeme, Tilemap'te filtre.
- **Ekran efektleri** (Sahne ayarları → Görüntü): arka plan rengi; HDR ara
  hedef; parlama (eşik + 6 kademe dual-Kawase); parlaklık, kontrast, doygunluk
  ve renk tonu; vinyet. HUD efektlerden sonra çizilir.
- **Tilemap parçaları GPU'da kalıcı:** 32×32 hücrelik parçalar bir kez yüklenir,
  yalnız değişen parça yeniden yüklenir. 200×200 haritada sahne CPU süresi
  ~0,5 ms'den ~0,1 ms'ye indi.
- **Metal:** yalnız-çizim yüzeyi (framebufferOnly), yarım hassasiyetli fragment
  shader (dolgu ağırlıklı sahnede ~%10), GPU kare süresi ölçümü.
- **Metal ve Vulkan:** pencere yüzeyi ilk ekran çiziminde alınır (geç alma).
  Efektler açıkken gereksiz ekran temizliği iptal edilir.
- **RHI:** RGBA16F hedefler, tam ekran geçişler (GLSL 330 / MSL / SPIR-V),
  kalıcı instance tamponları, karışım modlu pipeline'lar, sampler önbellekleri.
- `rhi_parity`: karışım, örnekleme, kalıcı tampon ve ekran efektleri üç
  backend'de karşılaştırılır (Metal'in yarım hassasiyeti nedeniyle ±1 tolerans).

## 💡 2D ışıklar ve gölgeler (Godot PointLight2D / LightOccluder2D / CanvasModulate)

- **Işık 2D**: renk, enerji, yarıçap, zayıflama, yükseklik, gölge ve gölge yumuşaklığı.
  **Ortam ışığı** (Sahne ayarları → Görüntü). Işık yoksa ve ortam beyazsa aydınlatma
  tamamen kapalı (ek maliyet yok).
- **Işık Engelleyici**: çokgen; *Önü aydınlık* (Godot cull_mode) ile nesnenin ışığa
  bakan yüzü aydınlık, gölge arkasından. Tilemap'te *Gölge düşürür* (dış hat, birleşik
  kenarlar, karo dizisi değişmedikçe önbellekte).
- **Normal map** ve **Işıktan etkilenmez** (Sprite, Parçacık); ateş şablonu ışıksız.
- İleri (forward) aydınlatma: batch shader'ı görünür ışıkları (en çok 16) dolaşır;
  kutupsal gölge haritası (1024 açı, 16 bit uzaklık) CPU'da ışık başına paralel kurulur,
  shader 5 örnekle yumuşatır. Doku yuvası 15 gölge haritasına ayrıldı (kullanıcı
  dokuları 15 yuva).
- RHI: aydınlatma bloğu (GL uniform dizisi, Metal fragment bytes, Vulkan dinamik
  uniform tamponu + 2. descriptor set), kare içi `updateTexture`.
- Editör: Işık/Işık engelleyici şablonları ve bileşenleri, güneş ikonu, sahnede
  engelleyici çokgenleri ve seçili ışığın çemberi.
- `rhi_parity` "light" sahnesi (Metal'in yarım hassasiyeti nedeniyle ±2 tolerans);
  bench `lights` senaryosu (Godot: PointLight2D + LightOccluder2D + CanvasModulate):
  başa baş, CPU süresi daha düşük.

## 📐 Çokgen, çizgi, 9 dilim, parallax

- **Genel üçgen (mesh) yolu:** `MeshVertex` + `submitMesh` (GL, Metal, Vulkan);
  fragment aşaması batch ile ortak (ışık, karışım, örnekleme). Renderer2D'de
  mesh batch'i quad'larla aynı doku yuvalarını paylaşır, çizim sırası korunur.
- **Çokgen** (Polygon2D): kulak kırpma üçgenleme (içbükey, saat yönü fark etmez),
  dokulu döşeme. **Çizgi** (Line2D): sivri/kesik/yuvarlak birleşim, kare/yuvarlak
  uç, renk geçişi, kapalı çizgi, germe/döşeme. Yerel üçgenler içerik değişmedikçe
  önbellekte.
- **9 dilim** (Sprite) ve **Parallax** (kaydırma oranı, tekrar, kendiliğinden kayma;
  alt ağaç ve tilemap dahil).
- Editör: kartlar, şablonlar, ikonlar, sahnede seçim; rhi_parity "shapes" sahnesi.

## ⚙️ Fizik

- **Core/JobSystem:** motorun ortak iş parçacığı havuzu (paralel-for). Apple
  Silicon'da performans çekirdeği sayısı kadar işçi; `MYENGINE_WORKERS=1`
  çok iş parçacığını kapatır.
- **Box2D v3 çok çekirdekte:** uyanık gövde sayısı 128'in altındayken adım
  seri kalır (küçük oyunlarda ek yük yok). Seri ve paralel sonuç bit bit aynı
  (test edildi). 10.000 gövdede adım süresi 5,7 ms'den 2,5 ms'ye indi.
- **Hareket olaylarıyla eşitleme:** yalnız bu adımda hareket eden gövdelerin
  dönüşümü ECS'e yazılır (eskiden her kare bütün gövdeler sorgulanıyordu).
- **Uyuyabilir** (`canSleep`, Godot `can_sleep`): Inspector'da ve sahne dosyasında.

## 🧪 Testler

`engine_core` 71 → 120 kontrol: malzeme ve ortam serileştirme, örnekleme
kodları, JobSystem (tam bir kez işleme, işçi numaraları, eşzamanlı görevler),
seri/paralel fizik determinizmi, hareket olaylarıyla eşitleme, kutupsal gölge
haritası (uzaklık, açı aralığı, dikiş, önü aydınlık), tilemap dış hattı, ışık
seçimi ve serileştirme, çokgen üçgenleme ve çizgi geometrisi (alan, uçlar,
birleşimler), parallax kopyaları ve 9 dilim kaydı. Toplam 360.

---

# v3.11 — SAHNE AĞACI, PREFAB'LAR, C++ HOT RELOAD VE UNICODE METİN (Faz 1)

## 🌳 Sahne ağacı

Godot'un düğüm ağacının karşılığı: bir nesne başka bir nesnenin çocuğu olabilir;
çocuğun dönüşümü ebeveynine görelidir.

- **Çekirdek (`Scene/Hierarchy.h`):** `RelationshipComponent` (ebeveyn + sıralı
  çocuklar), 2D afin dünya dönüşümü (dönüş, ölçek, eğilme dahil), ebeveyn
  değiştirirken dünyada yerinde kalma, döngü engeli (kendi torununa bağlanamaz).
- **Silme alt ağaçla birlikte.** `registry.destroy` ile doğrudan silinse bile
  ağaçta sarkık bağ kalmaz (çocuklar köke geçer).
- **Kaydet/yükle:** Çocuklar ebeveynin içinde `"Children"` olarak, sıralarıyla;
  bayt-kararlı. Eski sahneler değişmeden açılır. Çoğaltma ve prefab alt ağacı
  kapsar; kopya kaynağın hemen arkasına kardeş olarak yerleşir.
- **Çizim:** Çocuk sprite'lar dünya eksenleriyle çizilir; kök nesnelerin yolu
  değişmedi (10.000 sprite'ta ek maliyet ölçülemeyecek kadar küçük, üç
  backend'de görüntü eşitliği korunuyor). Metin, tilemap ve kamera da ağaçta
  doğru yerde (kamera ebeveynin konumunu alır, açısını almaz — Godot Camera2D).
- **Fizik:** Gövdeler dünya dönüşümüyle kurulur. Dinamik gövdeler ebeveyni
  izlemez; sabit/kinematik çocuk gövdeler her adımda ebeveynle taşınır.
  Tilemap çarpıştırıcıları haritanın çocuğu. Kamera takibi, parçacık yayıcılar,
  collider çizimi ve `isOnFloor/isOnWall` dünya konumuyla çalışır.
- **Script API:** `parent()`, `children()`, `findChild("Ad")`,
  `createChild("Ad")`, `setParent(...)`, `globalPosition()`,
  `setGlobalPosition()`, `globalRotation()`. `distanceTo`, `moveToward`,
  `raycast`, `overlapCircle`, `overlaps` dünya konumu kullanır.
- **Editör:** Hiyerarşi bir ağaç: girinti, aç/kapa okları, sürükle-bırakla
  bağlama/sıralama/köke taşıma, "Alt nesne ekle", "Ebeveynden ayır". Seçilen
  çocuğun ataları kendiliğinden açılır. Sahnede seçim, çerçeve, gizmo ve
  sürükleme dünya uzayında; Inspector'da değerlerin hangi ebeveyne göre olduğu
  yazar.

## 🧩 Prefab'lar: iç içe sahneler

- Prefab örnekleri kaynağa **bağlıdır**: sahneye yalnız kaynak yolu, ad,
  dönüşüm, gruplar ve örneğe sonradan eklenen çocuklar yazılır. Prefab
  düzenlenince bütün örnekler bir sonraki yüklemede güncellenir.
- Prefab dosyası tek köklü bir sahnedir; editörde çift tıklayıp sahne gibi
  düzenlenir. Eski `{"entity": ...}` biçimi de okunur.
- "Prefab olarak kaydet" nesneyi alt ağacıyla kaydeder ve nesneyi o prefab'ın
  örneğine çevirir; ad çakışırsa başka prefab'ın üstüne yazılmaz, dosya adında
  Türkçe harfler korunur.
- Hiyerarşide örnek tek düğüm (iç nesneler gizli); sahnede parçaya tıklamak
  kökü seçer. Inspector'da kaynak kartı, **Prefab'ı aç**, **Bağlantıyı kopar**;
  prefab'dan gelen bileşenler salt okunur.
- İç içe prefab'lar, kendini içeren prefab'a karşı döngü koruması, kaynağı
  silinmiş örnek için referansı koruyan yer tutucu.
- Devre dışı alanlarda editörün kendi çizdiği bileşenler de soluklaşır.
- `scene_correctness` 77 → 95 kontrol; toplam 282.

## 🔥 C++ script'lerde anında yeniden yükleme (Live Coding)

Script'ler C++ olarak kalır (Lua gibi ikinci bir dil yok); editör kapanmadan
yeni kod yüklenir.

- Debug editör derlemesinde (macOS/Linux) `Scripts/` ayrı bir modüle derlenir
  (`GameScripts`); motor çalıştırılabilir dosyada kalır ve sembollerini modüle
  açar, motor durumunun tek kopyası olur.
- Editör `Scripts/` klasörünü izler: dosya kaydedilince (içeride ya da harici
  editörde) yalnız modül arka planda derlenir (~1 sn), bütün sahnelerdeki script
  örnekleri ve fabrika kopyaları bırakılır, eski modül kapanır, yenisi açılır;
  script'ler adlarıyla yeniden bağlanır. Oynanıyorsa oyun yeni kodla baştan
  başlar. Eklenen/silinen script'ler Inspector listesine anında yansır.
- Derleme hatasında eski kod çalışır; hatalar Konsol'da, durum çubuğunda
  **SCRIPT HATASI** rozeti. Elle derleme: Dosya menüsü, komut paleti, `Ctrl/⌘+R`.
- Modül her yüklemede benzersiz bir geçici kopyadan açılır (derleme asıl
  dosyanın üstüne yazabilir, işletim sistemi eski kodu önbellekten vermez).
- Düzeltme: Durdur sahneleri bir sonraki karede sildiği için eski oyun sahnesi
  kapatılmış modülün koduna dokunup çöküyordu; yeniden yüklemeden önce bekleyen
  sahne işlemleri uygulanır.
- Release, dışa aktarılan oyunlar ve Windows: script'ler motora gömülü (değişmedi).
- Durum çubuğu: rozet, mesaj ve metrikler aynı orta çizgide, alt kenara yapışmıyor.
- `scene_correctness` 95 → 100 kontrol (modül kayıtları). Toplam 287.

## 🔤 Unicode metin

- Oyun içi yazılarda Türkçe (ş, ğ, ı, İ ...) ve Latin harfleri, yaygın
  noktalama (– — “ ” … € ₺) görünür. Metin UTF-8 çözülür, fontta olmayan harf
  "?" ile çizilir, harf aralıkları kerning tablosundan gelir (GPOS okunamazsa
  eski `kern` tablosuna düşülür). Atlas fonta göre büyür.

## 🎛 Arayüz düzeltmeleri

- Sahne ayarlarındaki "Platform · Ay · Yok" yazıları kırpılıp sola kayıyordu;
  parçalı düğme alanı yazı uzunluğuna göre paylaştırır.
- Açılır listelerde editörün ince oku, kaydırıcılarda dolan çubuk, sekmelerde
  düzgün aralık (görünmez çarpı boşluğu kalktı; sağ tık "Paneli kapat").
- Konsol araç çubuğu tek hizada, Tile Paleti ve Dışa Aktar penceresi yeni
  düzende, Hakkında'da tutarlı kısayol yazımı.

## ✅ Testler

- `engine_core` 61 → 71 (UTF-8, Türkçe glyph'ler, kerning, tilemap
  çarpıştırıcılarının haritayla taşınması), `scene_correctness` 58 → 77 (sahne
  ağacı). Toplam 264 kontrol.

---

# v3.10 — YENİ EDİTÖR GÖRÜNÜMÜ, CANLI TEMALAR, SEZGİSEL SAHNE DÜZENLEME

## 🎨 Görünüm

- **Tek satırlık başlık:** Logo · Dosya Düzen Görünüm Yardım · sahne çipi (▾
  projedeki sahneler) | ortada Oynat ▾ · Duraklat · Tek kare | sağda Geri al ·
  Yinele · Kaydet ▾. Ayrı menü çubuğu ve araç çubuğu tek satırda birleşti.
  Menüler tıklayınca açılır, biri açıkken diğerinin üstüne gelmek geçiş yapar.
- **Kart düzeni:** Başlık, sol etkinlik çubuğu ve durum çubuğu uygulamanın
  zemin rengindedir; paneller bunun içinde yuvarlak köşeli kartlar olarak durur.
- **Dolgulu eylem düğmeleri:** Oynat yeşil, Durdur kırmızı. Kaydet,
  kaydedilmemiş değişiklik varken temanın aksan rengiyle dolar.
- **Canlı ve ayırt edilebilir temalar:** Her temanın zemin tonları da kendi
  renginde (Grafit, Gece Yarısı, Okyanus, Orman, Neon, Aydınlık, Gün Batımı).
  Her temanın ikinci bir canlı rengi var (logo, kaydedilmemiş işareti, galeri).
- **Tema galerisi:** ⚙ ve Görünüm ▸ Tema, her temayı kendi renkleriyle çizilmiş
  küçük bir editör önizlemesi olarak gösterir. Tıklamak listeyi kapatmaz,
  temalar yan yana denenebilir.
- **Açık tema düzeltmesi:** Açık temada giriş alanları ve düğmeler zeminle aynı
  renkteydi, özellikle pencerelerde görünmüyordu. Artık bir ton koyu çiziliyor.
- **Sahne ızgarası ve kamera çerçevesi** temaya uyuyor (açık temada koyu
  ızgara, kamera çerçevesi aksan renginde).

## 🧩 Sahne düzenleme

- **Sahnede araç kutusu (sol üst):** Seç, Taşı, Döndür, Ölçekle, Mıknatıs ▾ ve
  **+ Ekle**. Araçlar başlıktan sahnenin üstüne taşındı; oynarken gizlenir.
- **Sağ tık menüsü:** Sahnede sağ tıklamak (sürüklemeden) o noktaya hazır nesne
  ekler: sprite, metin, ekran metni, kamera, fizik kutusu, zemin, tetik alanı,
  parçacık, tilemap. Bir nesnenin üstünde sağ tıklayınca Çoğalt, Odaklan,
  Prefab olarak kaydet ve Sil çıkar. Sağ ya da orta tuşla sürüklemek kaydırır.
- **Üzerine gelince çerçeve:** İmlecin altındaki nesnenin çerçevesi belirir.
  Seçili nesnenin çerçevesi temanın aksan renginde çizilir.
- **Daha doğru seçim:** Döndürülmüş sprite'lar, metinler, ekran metinleri (HUD),
  çarpıştırıcılar ve tilemap'ler kapladıkları alandan seçilir. Eşit katmanda
  küçük nesne öne geçer (büyük zeminin üstündeki para seçilebilir).
- **Görünmeyen nesnelere ikon:** Kamera, boş nesne, ses, parçacık yayıcı
  sahnede küçük bir ikonla görünür ve ikonundan seçilir.
- **Boş sahne kartı:** Kamera dışında nesne yoksa sahnenin ortasında ne
  yapılacağını söyleyen bir kart ve **Nesne ekle** düğmesi çıkar.
- **Görünüm ▾ sağ altta:** Yakınlaştırma ve görünüm seçenekleri üst köşelerdeki
  oyun yazılarını (skor, can) örtmesin diye sağ alt köşeye taşındı.
- **Oynarken çerçeve:** Oynat modunda sahnenin çevresinde kırmızı (duraklatınca
  kehribar) ince bir çerçeve, değişikliklerin kalıcı olmadığını hatırlatır.

## 🎬 Sahne oluşturma

- **Yeni Sahne penceresi (`Ctrl/⌘+N`):** Ad ve dört şablon: Boş sahne,
  Platform (yerçekimi, zemin, fizik kutusu), Kuşbakışı (yerçekimi yok, oyuncu),
  Menü ekranı (başlık ve bilgi yazısı). Sahne hemen projeye kaydedilir ve açılır.
  Projenin ilk sahnesi otomatik olarak başlangıç sahnesi olur.
- **Sahnesiz proje:** Sahne dosyası olmayan bir proje açılınca Yeni Sahne
  penceresi kendiliğinden gelir.
- **Sahne ayarları Inspector'da:** Hiçbir nesne seçili değilken Inspector
  sahnenin kendisini gösterir: ad, başlangıç sahnesi, yerçekimi (Platform · Ay ·
  Yok hazır değerleri), müzik ve kamera uyarısı. Ayrı "Sahne Ayarları" penceresi
  kalktı.
- `Ctrl/⌘+O` başlıktaki sahne listesini açar (README'de vardı, kodda yoktu).

## 🧾 Inspector

- **Renk alanı:** Dört sayı kutusu yerine alanı kaplayan bir renk çubuğu ve
  onaltılık değer. Tıklayınca renk seçici açılır, saydamlık damalı zeminde görünür.
- **Aynala:** Onay kutuları yerine iki aç/kapa düğmesi (Yatay · Dikey).
- Inspector sütunu daha geniş (yerleşim sürümü 3: eski kayıtlı düzen bir kez
  yenisiyle değişir).

## 🧹 Kaldırılanlar / sadeleşenler

- Ayrı menü çubuğu, "Araçlar" menüsü, "Yol ile aç" ve Sahne Ayarları penceresi
  kalktı. Tiled içe aktarma **Dosya** menüsüne taşındı; **Çık** eklendi.
- Komut paletindeki stres testi komutları kalktı. Stres testi Profiler panelinde.
- Durum çubuğu rozeti "EDIT" yerine "DÜZENLEME".

## 🛠️ Düzeltmeler

- Oynarken editör kapanırsa (ya da otomasyon çıkışında) gizli `.editor_play/`
  klasörü proje kökünde kalıyordu. Artık kapanışta da siliniyor.
- Proje dosyası listesinin önbelleği ImGui saatine bağlıydı. Arayüzsüz
  kullanımda çöküyordu, proje değişince de birkaç saniye eski listeyi
  gösteriyordu.

## 🪟 Windows: çift tıklamayla aç, tek zip ile paylaş

- **`MyEngine.bat`:** macOS'taki `MyEngine.command`'ın karşılığı. Visual Studio
  C++ araçlarını bulur (yoksa `winget` ile Build Tools kurmayı önerir),
  bağımlılıkları sürümü sabit vcpkg ile kurar, editörü derleyip bağımsız başlatır
  ve günlüğü `build\windows\MyEngine.log`'a yazar.
- **`Paketle-Windows.bat`:** Release derler ve `dist\MyEngine2D-Windows-x64.zip`
  üretir: exe, bütün DLL'ler, Visual C++ çalışma zamanı, proje içeriği ve
  `BENIOKU.txt`. Açan kişinin hiçbir şey kurması gerekmez.
- **`vcpkg.json`:** SDL2, GLEW, GLM, Box2D. vcpkg `2026.07.29` etiketine
  sabitlendi; sürümler macOS'takilerle aynı (Box2D 3.1.1, GLEW 2.3.1, GLM 1.0.3).
- **CMake:** Araç zinciri verilmezse vcpkg'yi kendisi bulur. Windows için
  kurulum kuralları (`cmake --install` taşınabilir klasör üretir) eklendi.
  Visual Studio'da F5 editörü proje kökünde açar. Release'te konsol penceresi
  açılmaz.
- **Düzeltme (MSVC):** Kaynaklar `/utf-8` olmadan sistem kod sayfasıyla
  okunuyordu; Türkçe arayüz metinleri (Ş, Ğ, İ...) Windows derlemesinde
  bozuluyordu.
- **GitHub Actions (`.github/workflows/windows.yml`):** Her gönderimde Windows'ta
  derler, testleri çalıştırır ve paketi indirilebilir yapar. Mac'ten Windows
  paketi almanın yolu budur.
- Proje paneli ve dışa aktarma, geliştirme dosyalarını (`vcpkg.json`,
  `CMakePresets.json`, `dist\`, `.exe`) göstermez ve oyuna kopyalamaz.

## 🔬 Görsel doğrulama kancaları

Ekran görüntüsü otomasyonu için (`MYENGINE_EDITOR_NO_PERSIST=1` ile):
`MYENGINE_EDITOR_THEME` (grafit, midnight, ocean, forest, neon, light, sunset),
`MYENGINE_EDITOR_SELECT` (nesne adı), `MYENGINE_EDITOR_SCENE` (sahne dosyası) ve
`MYENGINE_EDITOR_FOCUS` için yeni değerler: newscene, play, settings,
menu-file, menu-edit, menu-view, menu-help.

## ✅ Testler

- `scene_correctness` 50 → 58 kontrol. Her sahne şablonu kaydedilip aynı
  nesnelerle geri yükleniyor ve birincil kamerası var. Nesne şablonları
  istenen noktada ve doğru bileşenlerle oluşuyor. Toplam 235 kontrol.

---

# v3.9 — RENDER PERFORMANSI VE SADE EDİTÖR

## ⚡ Render performansı

Batch'leme ve culling zaten vardı; kalan maliyet sprite başına CPU işinde,
batch başına sürücü çağrılarında ve vertex bant genişliğindeydi. Üçü de
ölçülerek azaltıldı. Görsel sonuç ve üç backend arasındaki bayt eşitliği korundu.

- **Quad başına tek instance:** 4 × 40 B vertex yerine 64 B'lık `QuadInstance`
  (merkez, 2×2 eksen matrisi, UV dikdörtgeni, dört RGBA8 köşe rengi). Köşeleri
  vertex shader üretir. Yazılan veri %60 azaldı; tek yol ve tek pipeline
  gradient, çizgi, aynalama ve X/Y eğimini de kapsıyor.
- **Matrissiz 2D yol:** Dönüşsüz sprite matris kurmaz, dönüşlü sprite tek
  sin/cos ile çizilir (`Renderer/QuadMath.h`). Eskiden yalnız ölçekli bir
  sprite bile tam mat4 zincirinden geçiyordu. Debug çizgileri de bu yolu kullanır.
- **Çizim döngüsü:** Katman kovaları bileşen işaretçisi tutar (sprite başına
  iki sparse-set araması kalktı). Tilemap'ler karede bir kez kovalanır, görüş
  kutusu bir kez hesaplanır, doku yuvası önbelleklenir.
- **OpenGL:** Halka vertex buffer'ı (400 KB'lık tamponu her batch'te yeniden
  ayırmak yerine), doku/program/VAO/uniform durum önbelleği.
- **Metal:** Kare başına büyüyebilen instance arenası (batch başına ayrı buffer
  yerine), toplu doku bağlama, PSO takibi.
- **Vulkan:** Aynı doku kümesi için ortak descriptor set, instance arenası,
  yalnız değişen durumun bağlanması.
- **Düzeltme (Vulkan):** Karede 512'den fazla batch olunca fazlası sessizce
  çizilmiyordu (24 dokulu 10.000 sprite'lık sahnenin ~%11'i eksikti). Descriptor
  havuzları artık gerektikçe büyüyor.
- **Ölçüm (Apple M4, Release, orijinal renderer'a karşı, 3 tur medyanı):**

  | Senaryo | OpenGL kare süresi | Sahne CPU (GL / Metal / Vulkan) |
  |---|---|---|
  | 10.000 sprite | 0,42 → 0,32 ms | −44% / −21% / −32% |
  | 10.000 ölçekli | 0,50 → 0,28 ms | −70% / −54% / −55% |
  | 10.000 dönen | 0,55 → 0,27 ms | −70% / −57% / −43% |
  | 24 dokulu 10.000 | 8,47 → 2,85 ms | −72% / −33% / −49% |
  | 200×200 tilemap | 0,71 → 0,41 ms | −49% / −28% / −19% |
  | 10.000 parçacık | 0,34 → 0,26 ms | −58% / −43% / −42% |
  | collider çizgileri | 0,71 → 0,37 ms | −57% / −40% / −37% |

  Metal ve Vulkan'da (VSync kapalı, pencereli) kare süresi büyük ölçüde
  drawable/present beklemesiyle sınırlıdır; kazanç CPU sütunundadır.
- **Görsel eşdeğerlik:** Renkler RGBA8'e paketlendiği için pikseller en fazla
  1/255 değişebilir; `rhi_parity` üç backend'de bayt bayt aynı kalır.
- **`SceneRenderer`:** Sahne çizimi `Application`'dan ayrı bir birime taşındı;
  `Application::renderSceneTo` ince bir sarmalayıcıdır.
- **`MyEngineRenderBench`:** Aynı yolu 8 deterministik senaryoyla üç backend'de
  ölçer, son kareleri PNG yazar ve `compare` ile piksel farkını raporlar.
- **Profiler:** Sahne CPU süresi grafiği ve batch'in neden bölündüğü
  (quad kapasitesi / 16 doku yuvası).

## 🧭 Sade editör

- **Yeni yerleşim:** Solda Hiyerarşi, ortada Sahne · Oyun · Kod, altta
  Proje · Konsol, sağda Inspector. Eski kayıtlı düzen bir kez yenisiyle
  değiştirilir (`layoutVersion`).
- **Sol etkinlik çubuğu:** Sahne, Oyun, Kod, Dosyalar, Konsol, Performans ve
  Tile Paleti tek tıkla öne gelir; görünür olan panel aksan şeridiyle
  işaretlenir. En altta Ayarlar (tema, yerleşim, kısayollar).
- **Açılır listeli düğmeler:** Oynat ▾ (oyun kuralları, müzik, yerçekimi),
  Kaydet ▾ (prefab, dışa aktarma), Mıknatıs ▾ (kenetleme adımları). Sahne
  görünümünün sağ üstünde yakınlaştırma ve **Görünüm ▾** (ızgara, collider,
  kamera çerçevesi, yakınlaştırma ön ayarları).
- **Daha az kalabalık:** Ana paneller kapatılamaz (kaybolan Hiyerarşi derdi
  bitti). Sekme çubuklarında menü üçgeni ve fazladan çarpı yok, çarpı yalnız
  aktif ya da üzerine gelinen sekmede. Araç çubuğundaki Proje, ayrı Durdur ve
  FPS düğmeleri kalktı; menüler 7'den 5'e indi ("Pencere" ve "Oyun" dağıtıldı).
  Durum çubuğunda FPS'e tıklamak Profiler'ı açar.
- **Proje paneli:** Gezinme, konum, arama ve eylemler tek satırda.
- **Düzeltme:** Retro kod fontlarında (ör. PxPlus IBM VGA) olmayan ş, ı, ğ, İ,
  "—" glifleri konsolda "?" görünüyordu. Arayüz fontu artık yedek olarak
  birleştiriliyor.
- **Düzeltme:** `MYENGINE_EDITOR_NO_PERSIST` açıkken ImGui çalışma dizinindeki
  `imgui.ini`'yi okuyup yazıyordu; artık hiçbir yerleşim dosyasına dokunulmuyor.

## 🎮 Motor oyundan bağımsız: her oyunu taşıyabilir

Coin/platform demosunun kuralları, HUD'u, sahneleri ve müziği motora, editöre ve
oyun çalıştırıcısına gömülüydü; dışa aktarılan her oyun aslında o demoydu. Artık
motor hiçbir oyunu tanımıyor: bir oyun = sahne dosyaları + `Scripts/` + `project.json`.

- **Genel oyun çalıştırıcısı (`GameRuntime`):** Projenin başlangıç sahnesini
  (`project.json` → `"startScene"`, yoksa projedeki ilk sahne) ya da dışa
  aktarılan paketin `game_boot.json` sahnesini açar. Menü atlama gibi oyuna özgü
  seçenekler kalktı.
- **Sahne geçişleri (oyunda ve editörün Oynat modunda aynı):** `loadScene`,
  `pushScene` / `popScene` (üst üste sahneler: duraklatma, envanter),
  `reloadScene`; isteğe bağlı kararma efekti. Açılamayan bir sahne dosyası
  mevcut sahneyi bozmaz; Durdur süren geçişleri iptal eder.
- **`GameData`:** Sahneler arası anahtar-değer deposu (skor, can, bölüm).
  Editörde her Oynat'ta sıfırlanır.
- **Sahne ayarları:** Yerçekimi ve müzik editörün değil sahnenin ayarıdır ve
  sahne dosyasına yazılır (`"settings"`); eski sahneler varsayılanlarla açılır.
- **Ekrana sabit metin (HUD):** Metin bileşeninde "Ekrana sabit" + ekran köşesi.
- **Script yardımcıları:** `overlaps(...)` ile basit tetik alanları ve sahne
  geçişi kısayolları.
- **Örnek oyun script'lere taşındı:** `Menu.json` → `level1.json` →
  `GameOver.json`, üstüne `Pause.json`; kurallar `CoinScript`, `DeathZoneScript`,
  `LevelScript`, `HudScript`, `MenuScript`, `GameOverScript`, `PauseScript`,
  `BoxScript`'te. Eski `Game/`, `Scenes/`, `JsonLevelScene` ve `EditorPlayScene`
  kaldırıldı.
- **Editörde ESC oyuna ait:** Oynat modundan ESC ile çıkılmıyordu; artık oyunun
  duraklatma menüsü çalışır, çıkış `F5` / Durdur ile.

## 🗂️ Editörde sahne yönetimi

- Araç çubuğunda **sahne adı ▾**: projedeki tüm sahneler, yeni sahne (kamerasıyla
  birlikte), farklı kaydet, başlangıç sahnesi yap, sahne ayarları.
- Kaydedilmemiş değişiklik varken sahne değiştirmek "Kaydet ve geç / Kaydetmeden
  geç / İptal" diye sorar (eskiden yalnız durum çubuğunda uyarı çıkıyordu).
- Dosya menüsündeki "yol ile aç" artık açık sahnenin kayıt yolunu değiştirmiyor.

## 🖥️ Konsol

- Konsol, kod editöründe seçilen fonttan bağımsız, okunaklı bir eşit genişlikli
  fontla (JetBrains Mono, 14 pt) çizilir; zaman damgası soluk, mesaj öne çıkar.

## ✅ Testler

- `scene_correctness` 22 → 50 kontrol (sahne ayarları, HUD metni, GameData,
  sahne geçişleri, proje ayarları).
- Yeni `demo_game` hedefi: örnek oyun gerçek script'leriyle pencere açmadan
  baştan sona oynanır (20 kontrol). Toplam 227 kontrol.

---

# v3.8 — SCRIPT AKIŞI, macOS BAŞLATICI VE KOD FONTU

Bu sürümün tek amacı motoru kullanan kişinin arka planla uğraşmasını
bitirmekti: script eklemek için kayıt listesine dokunmak, motoru açmak için
terminal komutu ezberlemek ve kodu oransal bir arayüz fontuyla okumak
gerekmiyor.

## Script yazma — kayıt işi kalktı

- **Otomatik kayıt:** `Scripts/` klasöründeki her `.cpp` derlemeye kendiliğinden
  girer ve dosyanın sonundaki `MYENGINE_REGISTER_SCRIPT(Sinif, "Ad")` satırı
  scripti motora tanıtır. `main.cpp`'deki elle `registerScript` çağrıları
  kaldırıldı; yeni script eklemek için motor kaynağına dokunmak gerekmiyor.
- Örnek scriptler (`Player`, `Coin`, `FollowCamera`, `MenuLogo`) `.h`'ten
  `.cpp`'ye taşındı ve kendi kayıtlarını yapıyor.
- **Şablon:** proje panelinde **Yeni ▸ Oyun scripti...** dosyayı `Scripts/`
  altında `onCreate`/`onUpdate`/`onDestroy` iskeleti ve hazır kayıt satırıyla
  oluşturur. Ad Türkçe harf içerse bile geçerli bir sınıf adı üretilir; iletişim
  kutusu dosyanın nereye gideceğini ve listede hangi adla görüneceğini önceden
  gösterir.
- `ScriptRegistry` fabrika haritası fonksiyon içi static'e alındı (statik
  başlatma sırası güvenliği) ve `getNames()` artık alfabetik sıralı döner.
- **Düzeltme:** `bindTo`, fabrika iterator'ünü `destroyInstance`'tan önce
  alıyordu; `onDestroy` içinden yeni bir script kaydedilirse harita rehash olup
  iterator geçersizleşebiliyordu. Arama artık sonlandırmadan sonra yapılır.

## macOS başlatıcı

- `MyEngine.command` Finder'dan çift tıklanır: projeyi yapılandırır, derler ve
  editörü açar.
- Motor artık Terminal'den **bağımsız** başlar (`nohup` + `disown`); açılış
  penceresini kapatmak editörü kapatmaz. Günlükler
  `build/<ön ayar>/MyEngine.log` dosyasına yazılır.
- Motor açılır açılmaz kapanırsa betik günlüğün son satırlarını gösterip bekler.
- Günlük çıktısı satır tamponlu hale getirildi; dosyaya yazarken de
  `tail -f` ile canlı izlenebilir.

## Kod editörü ve proje paneli

- Kod artık **eşit genişlikli** bir yüzle çizilir (`Assets/fonts/Mono.ttf`,
  yoksa macOS'ta Menlo / Windows'ta Consolas / Linux'ta DejaVu Sans Mono).
  Anahtar sözcükler ve önişlemci satırları **kalın** gösterilir. Renkli katman
  ilerlemeyi her zaman normal yüzden ölçer; imleç ve seçim metinden kaymaz.
- **Düzeltme:** eksik bir font dosyasında ImGui `nullptr` döndürmeyip assert
  attığı için yedek font listesi çalışmıyordu; adaylar artık önce diskte
  aranıyor.
- Proje panelinde C++ dosyaları `script` / `başlık` etiketi ve kendi `< >`
  ikonuyla görünür; shader dosyaları `shader` etiketi alır. Bu motorda
  karşılığı olmayan `.lua` etiketi kaldırıldı.
- Derleme araçları (`compile_shaders.sh`, `rhi_parity.sh`) `Scripts/`
  klasöründen `tools/` klasörüne alındı — `Scripts/` yalnız oyun kodu içerir.
  `tools/` ve `MyEngine.command` içerik panelinde gizlenir.

## Arayüz metinleri ve okunabilirlik

- **Kalın harfler artık bulanık değil:** kod fontu `PixelSnapH` ile yüklenir,
  her glifin ilerlemesi tam piksele oturur ve metnin başlangıcı tam piksele
  yuvarlanır. Alt-piksel konumlandırma kapandığı için oversampling de 1'e
  çekildi. Kalın gövdeler bu kaymayı en çok belli eden yerdi.
- **Konsol zaman damgası** `[%7.2f]` biçimindeydi; ilk saniyelerde parantezin
  içi boşlukla doluyordu. Yerine sabit genişlikli `[dk:sn.salise]` geldi ve
  günlük listesi eşit genişlikli yüzle çizilerek sütunlar hizalandı.
- **"Yapıştır / Snap"** düğmesi yeniden adlandırıldı: *yapıştırmak* panoyla
  ilgili bir eylemdir, buradaki iş ızgaraya kenetlemedir. Düğme, menü öğesi,
  ayar alanları ve kısayol listesi **"Izgaraya kenetle"** terimiyle birleştirildi.
## Kod editörü görünümü

- **Renk şemaları:** One Dark, Dracula, Monokai, Solarized Dark, Nord, Gruvbox
  Dark, GitHub Light ve Solarized Light. Sözdizimi renkleri artık kaynakta
  sabit değil, `Editor/CodeTheme.h` içinde veri; metin alanının zemini, seçim
  rengi, imleç ve satır numarası oluğu da şemadan gelir. Seçim listesinde her
  adın yanında o şemanın kendi renklerinden bir örnek görünür.
- **Font seçimi:** Kod Editörü ▸ **Görünüm** menüsünden font ve punto seçilir.
  Katalog diskten taranır; yalnız gerçekten VAR olan fontlar listelenir.
  `Assets/fonts/` klasörüne atılan her `.ttf`/`.otf` listeye kendiliğinden
  girer (`X-Regular` / `X-Bold` çifti eşlenir).
- **Gömülü fontlar:** JetBrains Mono, Fira Code, Source Code Pro ve Cascadia
  Code normal + kalın yüzleriyle `Assets/fonts/` altına eklendi (SIL OFL 1.1
  lisans dosyalarıyla, Inter'de olduğu gibi).
- Şema, font ve punto kullanıcı ayarlarında saklanır. Punto kaydırıcısı
  sürüklenirken her karede dosya yazılmaz; kayıt etkileşim bitince yapılır.
  Font değişimi atlasa yeni bir yüz eklediği için kare ortasında değil, bir
  sonraki karenin başında uygulanır.

## Retro görünüm

- **Üç monokrom şema:** CRT Yeşil Fosfor (#33FF33), CRT Kehribar (#FFB000) ve
  Monokrom. Tek hüzme rengi, üç parlaklık kademesi — dönemin monitörlerinin
  yapabildiği tek ayrım buydu; kalın yüz desteği bunu okunur kılıyor. İmleç de
  şemanın hüzme rengini alır, beyaz imleç tek renkli görüntüyü bozmaz.
- **Üç retro font:** VT323 (DEC terminal), PxPlus IBM VGA 8×16 (MS-DOS metin
  modu) ve Fixedsys Excelsior. Ayrıca IBM Plex Mono eklendi. Retro fontların
  kalın yüzü yoktur; katalog bunu listede belirtir.

## İkonlar

Araç çubuğu ikonları ortak bir çizim sistemine taşındı. Eskiden her ikon kendi
ölçü ve kalınlığıyla çiziliyordu, yan yana dizilince eğri büğrü duruyorlardı:

- **Ortak ızgara:** koordinatlar ±10 birimlik kutuda (24×24 tasarım ızgarası).
  Önceden biri `s*0.62`, öbürü `s*1.05` ile çiziliyor, optik boyutlar tutmuyordu.
- **Tek kalınlık:** hepsi `th`. Önceden `th*0.8` ile `th*2.6` arası değişiyordu.
- **Yuvarlak uç ve köşe:** her düğüme `th/2` yarıçaplı dolu daire konur.
  ImDrawList'in gönye birleşimi keskin açılarda sivri çıkıntı yapıyor, düz
  uçlar köşelerde boşluk bırakıyordu.
- **Daireler otomatik segment sayısıyla** çizilir; elle verilen 14/16/20 köşeli
  daireler yakından çokgen gibi görünüyordu.
- **Düzeltme:** imleç (Cursor) ikonu içbükey bir çokgeni `AddConvexPolyFilled`
  ile dolduruyordu — bu fonksiyon içbükey girdide bozuk üçgenler üretir.
  `AddConcavePolyFilled`'e geçildi.
- **Ok uçları dolu üçgen yerine gövdeyle aynı kalınlıkta çizgi** oldu. Dolu
  üçgen, çizgi kalınlığının yanında cılız kalıyor ve Move/Rotate/Refresh/
  Undo/Redo ikonlarında ok yönü hiç okunmuyordu. Kol uzunluğu da kritik çıktı:
  çizgi kalınlığı bu ızgarada ~2.2 birime denk geliyor, kollar 4-5 birimken ok
  ucu tıknaz bir kütleye dönüşüyordu. 6.5-8 birim (çizgiyle ~3:1) oranı ok
  ucunu gerçekten ok gibi gösteriyor.
- **Yay ucundaki oklar** (Rotate, Refresh) yayın tam bittiği noktaya
  konuyordu; kolların yarısı yayın altında kalıp tanınmaz bir çıkıntı
  oluşturuyordu. Uç artık teğet yönünde biraz ileri taşınıyor ve yayın o
  ucuna yuvarlak kapak konmuyor.
- **İçe/dışa aktarma ikonları** birbirinin aynası değildi: dışa aktarmada ok
  gövdesi tepsinin İÇİNE sarkıyor, tepsiler farklı yükseklikteydi. İkisi de
  Lucide oranlarına göre yeniden çizildi.
- **Taşı** ikonunda gövdeler kısa, ok uçları büyüktü; dört ok birbirine değip
  kapalı bir baklava şekli oluşturuyordu. Gövdeler artık uçlara kadar gider.
- **Geri Al ve Yinele birbirinden ayırt edilemiyordu** — ikisi de yalnız bir
  yaydı. Artık düz gövde + yarım tur dönüş + ok ucu ile çizilir ve birbirinin
  aynası olur.
- **Ölçek** ikonu çift yönlü köşegen ok oldu (evrensel "yeniden boyutlandır").
- Grid, Folder, File, Home, Trash, Save, Camera gibi ikonlar Lucide/Feather
  çizgisine yakın, daha okunur geometrilerle yeniden çizildi.
- **Devre dışı düğmelerin ikonları lekeli görünüyordu.** Yeni ikonlar yuvarlak
  uç ve köşe için çizgi + düğüm dairelerinin üst üste binmesiyle oluşuyor;
  devre dışı durumda renk alfa 0.45 ile veriliyordu ve her örtüşme iki kez
  harmanlanıp koyu topaklar bırakıyordu (en çok Geri düğmesinde, proje
  kökündeyken). Soluk görünüm artık alfayla değil, rengi panel zeminine
  harmanlayarak elde ediliyor; ikon tam opak ve tekdüze çiziliyor.
  `DrawIcon` başlığına da bu koşul yazıldı.
- Doğrulama için `tools/icons_preview.cpp` eklendi: ikonları pencere açmadan
  PNG'ye basar, böylece geometri gözle denetlenebilir.

## Düzeltmeler

- **Kalın harfler Retina'da bulanıktı.** Asıl neden PixelSnapH değil, ImGui'nin
  rasterizasyon yoğunluğunu YALNIZ push edilmiş font için güncellemesiydi
  (`imgui.cpp`: `g.Font->CurrentRasterizerDensity = g.FontRasterizerDensity`).
  Kalın yüz hiç push edilmiyor, doğrudan `AddText`'e veriliyordu; bu yüzden
  1.0 yoğunlukta pişip 2× büyütülüyordu. Yoğunluk artık her karede geçerli
  değere eşitleniyor — pencere farklı ölçekli bir ekrana taşınsa bile doğru.
- **Panel sekmelerinde kapatma çarpısı yoktu.** Proje, Hiyerarşi, Inspector,
  Viewport ve Kod Editörü pencereleri `ImGui::Begin` çağrısına bir `p_open`
  işaretçisi vermiyordu; Konsol/Profiler/Tile Paleti veriyordu. Artık **her**
  panelin sekmesinde çarpı var. Kapatılan panel **Pencere** menüsünden geri
  getirilir; görünürlükler kullanıcı ayarlarında saklanır.
- **Paneller gerektiğinde kendiliğinden geri gelir.** Bir nesne seçmek
  Inspector'ı, bir dosya açmak Kod Editörü'nü, Ctrl+P Proje panelini, Play
  Viewport'u açar. Odaklanma istekleri panelin görünürlük bayrağını çizimden
  ÖNCE açar — aksi halde `SetWindowFocus` o kare hiç çizilmemiş bir pencereye
  gider ve sessizce hiçbir şey yapmazdı.
- **Kod Editörü panelinin sekmesinde kapatma çarpısı yoktu.** Pencere
  `ImGui::Begin("Kod Editörü")` ile açılıyordu; Konsol, Profiler ve Tile
  Paleti'nin aksine bir `p_open` işaretçisi verilmiyordu, bu yüzden dock
  sekmesinde çarpı hiç çizilmiyordu. Panel artık diğerleriyle aynı davranır:
  çarpıyla kapanır, **Görünüm ▸ Ana paneller ▸ Kod Editörü** ile geri gelir.
- **Belge sekmelerinde kapatma çarpısı gizleniyordu.** ImGui'de
  "kaydedilmemiş belge" noktası çarpıyla aynı yeri kullanır ve ona önceliklidir;
  kirli sekmelerde çarpı ancak hover'da beliriyordu. İşaret başlığın içine
  (`dosya.cpp •`) alındı, çarpı her sekmede kalıcı görünür yapıldı
  (`TabCloseButtonMinWidthSelected/Unselected = -1`).
- Konsol günlüğü kod fontunu hizalama için kullanır ama puntosunu miras almaz;
  kod editörü 26 puntoya çıkarıldığında günlük okunaklı boyutta kalır.

- **Türkçe karakterler:** motorda ve editörde kullanıcıya görünen 114 metin
  ASCII'ye düşürülmüş halde yazılmıştı (`Oto-kaydir`, `Pencere acildi`,
  `Uyari`, `Baslangic sahnesi bos`, dışa aktarılan oyunun `BENIOKU.txt`
  dosyası dahil). Tümü düzeltildi. Komut paletinin arama anahtarları, kasıtlı
  olarak ASCII bırakıldı: kullanıcı Türkçe karakter yazmadan da arayabilsin.

---

# v3.5 — EDİTÖR ARAYÜZ YENİLEMESİ + OYUN DIŞA AKTARMA

Kullanıcı geri bildirimiyle editör baştan ele alındı: metin butonların yerini
**vektör-ikonlu profesyonel araç çubuğu** aldı, temalar gerçekten hissedilir
hale getirildi ve motora endüstri standardı iki yetenek eklendi: **tek tıkla
.exe dışa aktarma** ve **Oyun Önizleme** paneli.

## 🎨 Editör Arayüzü — baştan

- **Araç çubuğu (vektör ikonlu):** Play/Pause/Step/Stop, gizmo modları
  (imleç/taşı/döndür/ölçek), snap mıknatısı, ızgara/collider/kamera-çerçevesi
  toggle'ları, geri al/yinele, kaydet (kirli-nokta göstergeli), dışa aktar.
  20 ikonun TAMAMI `ImDrawList` primitifleriyle anlık çizilir
  (`Editor/EditorWidgets`): ikon fontu/atlası yok, her DPI'da keskin, tema
  aksan rengini otomatik alır. Oynatma grubu gerçekten ortalanır; aktif
  durumlar renk kodludur (Play=yeşil, Pause=amber, Stop=kırmızı).
- **Durum çubuğu (alt şerit):** solda mod rozeti (EDIT / OYNANIYOR /
  DURAKLATILDI) + durum mesajı; sağda canlı metrikler: FPS, çizim/quad,
  culled, entity, zoom. Editörün "nabzı" artık hep görünür.
- **Tema sistemi güçlendirildi:** yeni nötr **Grafit (turkuaz)** teması
  eklendi (6 tema). Tema değişimi artık ANINDA hissedilir: odaklı panel
  başlığı, hiyerarşi/menü seçimi, aktif sekmenin üst çizgisi ve tüm araç
  çubuğu ikon vurguları AKSAN rengine bağlandı — sadece arka plan tonu değil.
- **Viewport rozeti:** oynatma sırasında sol-üstte OYNANIYOR/DURAKLATILDI
  kapsülü — hangi modda olduğun asla belirsiz değil.
- Play/Stop **menü çubuğundan kaldırıldı** ("`> Play`" metin butonları tarih
  oldu); menüde artık yalnız menü var. Yardım > **Hakkında/Kısayollar**
  penceresi eklendi.

## ⏸️ Duraklat + Kare-Kare Çalıştırma (F6 / F7)

- **Pause (F6):** simülasyon donar, çizim sürer — Box2D dünyasını "dondurup"
  inceleyebilirsin. Motor tarafında tek bayrak: `Application::m_scenePaused`
  aktif sahnenin `onUpdate`'ini keser.
- **Step (F7):** duraklatılmışken sahneyi SABİT 1/60 sn ilerletir —
  "şu çarpışma tam hangi karede oluyor?" sorusunun deterministik cevabı.

## 📦 OYUN DIŞA AKTARMA (.exe) — `Dosya > Oyunu Dışa Aktar`

Godot/GameMaker'ın kullandığı **runtime-kopyalama** yaklaşımı: yeni exe
derlenmez, çünkü çalışan motor exe'sinin kendisi zaten oyunun runtime'ıdır.

- Diyalog: hedef klasör, exe adı, pencere başlığı, başlangıç sahnesi,
  çözünürlük, **tam ekran**, **menüyü atla (direkt oyna)**.
- `GameExporter` şunları üretir: `<Oyun>.exe` (çalışan exe'nin kopyası,
  Linux'ta +x izni) · yanındaki `.dll`'ler (SDL2, glew) · TÜM oyun varlıkları
  klasör yapısı korunarak (json/tmj/png/wav/ttf... — build/, vendor/, docs/
  gibi geliştirme klasörleri atlanır, kendi çıktısına özyinelemez) ·
  `game_boot.json` · oynayana `BENIOKU.txt`.
- **`game_boot.json` = kimlik dosyası:** exe açılışta yanında bu dosyayı
  görürse EDİTÖRÜ DEĞİL OYUNU başlatır (başlık/çözünürlük/tam ekran/sahne
  oradan gelir). Klasörü zip'le, paylaş; oynayan çift tıklar — editör asla
  açılmaz.
- Motor desteği: `AppConfig.fullscreen` + `SDL_WINDOW_FULLSCREEN_DESKTOP`,
  `registerContent(levelPath)` parametreli sahne kaydı, `GameApp` boot ayarlı
  başlatma (menülü/menüsüz).
- **15 dosya-sistemi testi** (`tests/test_exporter.cpp`): yapı, izinler,
  atlama kuralları, boot içeriği, üzerine-yazma — tamamı geçiyor.

## 🎮 Oyun Önizleme Paneli (Unity 'Game view')

- Düzenlerken **primary kameranın canlı görüntüsü** ayrı panelde: editör
  kamerası nerede olursa olsun, oyuncunun TAM OLARAK ne göreceğini yan
  sekmede izlersin. Panel boyutu = oyuncunun çözünürlüğü (köşede etiketli).
- İkinci framebuffer'a `renderSceneTo(..., nullptr)` ile çizilir — mevcut
  render yoluna sıfır özel durum eklendi.

## 📁 v3.5 yeni dosyaları
- `Editor/EditorWidgets.h / .cpp` — vektör ikon kütüphanesi + ToolButton/Badge
- `Editor/GameExporter.h / .cpp` — dışa aktarma motoru
- `tests/test_exporter.cpp` — 15 exporter testi

---


Bu sürüm, v2'deki editör iskeletini **tam teşekküllü bir oyun editörüne** dönüştürür:
tilemap sistemi + Tiled içe aktarma, parçacık sistemi, sınırsıza yakın undo/redo,
transform gizmo'su, sürükle-bırak iş akışı, prefab desteği, konsol ve profiler
panelleri, frustum culling. Panel sayısı 4 → **7**, headless test sayısı 0 → **45**.

---

## 🆕 YENİ: Tilemap Sistemi + Tiled İçe Aktarma

Plandaki "Tiled ile harita düzenleme, motorun bu haritaları import etmesi" maddesinin
tam karşılığı — üstüne motor İÇİNDE boyama da eklendi:

- **`TilemapComponent`** — ızgara tabanlı harita: tileset dokusu, sütun/satır sayısı,
  hücre boyutu, `width×height` gid dizisi (satır 0 = üst), katman, tint, collider bayrağı.
  `transform.position` haritanın SOL-ÜST köşesidir (Tiled ile aynı köken).
- **`TilemapRenderer`** — kameranın gördüğü hücre aralığını hesaplar ve **yalnız
  görünür hücreleri** batch'e yazar. 200×200'lük haritada (40.000 hücre) ekranda
  ~600 hücre varsa 600 quad çizilir; kalan 39.400 hücre CPU/GPU'ya hiç dokunmaz.
- **Greedy collider üretimi** — Play başlarken dolu hücreler önce satırda, sonra
  dikeyde birleştirilerek EN AZ SAYIDA dikdörtgene indirgenir; her dikdörtgen tek
  statik Box2D gövdesi olur. Örnek haritada 68 dolu hücre → **14 collider** (~5×
  azalma). Hem fizik hızlanır hem hücre dikişlerine takılma (ghost collision) biter.
- **`TiledImporter`** — Tiled Map Editor'ün `.tmj` (JSON) dosyalarını okur:
  - CSV kodlu tile katmanları; gömülü tileset **veya** harici `.tsj`.
  - Her görünür katman ayrı Tilemap entity'si olur (sıra korunur, opaklık → tint.a).
  - Tiled flip bayrakları (üst 3 bit) temizlenir; `firstgid` → yerel gid çevrimi.
  - Katman özel özelliği **`colliders` (bool)**: `false` ise o katman için collider
    üretilmez → çalı/bayrak gibi dekor katmanları oyuncuyu engellemez.
  - base64 veri ve `.tsx` (XML) tileset **anlaşılır Türkçe hata mesajıyla** reddedilir
    ("Tiled'da Tile Layer Format: CSV seçin" gibi).
- **Tile Paleti paneli** — tileset'i kare kare gösterir; kareye tıkla → viewport'ta
  **sol tıkla boya**, Shift/silgi ile sil, fırça 1-4 hücre. Harita boyutu içerik
  korunarak yeniden boyutlandırılır. Her fırça darbesi TEK undo adımıdır.
- **Örnekler:** `ornekler/tileset_ornek.png` (8 kare: çim, toprak, taş, tuğla, altın,
  çalı, diken, bayrak) + `ornekler/ornek_harita.tmj` (26×12, 2 katmanlı mini
  platformer — Araçlar menüsünden tek tıkla içe aktarılır).

## 🆕 YENİ: Parçacık Sistemi

- **`ParticleEmitterComponent`** — havuzlanmış CPU parçacıkları: yayma hızı, ömür
  aralığı, hız aralığı, yerçekimi, boyut/renk geçişi (doğum → ölüm lineer), doku,
  katman, EDIT önizleme bayrağı, `autoDestroy` (tek seferlik FX'ler kendini siler).
- **`ParticleSystem`** — parçacık başına heap/sanal çağrı yok; ölüm swap-pop O(1);
  parçacıklar Renderer2D batch'ine yazılır → **10.000 parçacık 1-2 draw call**.
- **`spawnBurst()`** — tek satırlık patlama FX'i. Demo oyunda **coin toplanınca
  altın parçacık patlaması** artık bununla yapılıyor.
- Inspector'da tüm alanlar + **"Patlat (40 parçacık)"** test düğmesi + canlı sayaç.
- EDIT modunda sahnenin geri kalanı donuk kalırken parçacıklar **önizlenir**
  (Görünüm menüsünden kapatılabilir). Hiyerarşi > sağ tık > "Parçacık Yayıcı"
  hazır alev preset'iyle gelir.

## 🆕 YENİ: Undo / Redo (Ctrl+Z / Ctrl+Y)

- **`EditorHistory`** — her düzenlemeden sonra sahnenin JSON anlık görüntüsü alınır;
  64 adım, içerik karşılaştırmalı (aynı içerik ikinci kez kaydedilmez).
- Otomatik yakalama noktaları: Inspector alan düzenlemesi bittiğinde, gizmo
  sürüklemesi bırakıldığında, serbest taşıma bırakıldığında, tile fırça darbesi
  bittiğinde, hiyerarşide oluştur/sil/çoğalt, sürükle-bırak işlemleri, Tiled içe
  aktarma. **Kullanıcının tek bir "işlem" olarak algıladığı şey tek undo adımıdır.**
- Snapshot yaklaşımı bilinçli tercih: serializer zaten var → geri alma ~80 satır ve
  HER editör özelliğini otomatik kapsıyor (komut deseninin "her işleme ayrı undo
  kodu yaz" maliyeti yok). Sahneler küçük (10-100 KB) → 64 adım birkaç MB.
- Stres modunda (>5000 entity) otomatik kayıt askıya alınır — MB'larca JSON
  dump'ının takılma yaratması engellenir (durum çubuğunda bildirilir).

## 🆕 YENİI: Transform Gizmo'su (Q/W/E/R)

- **Taşı (W)** — kırmızı X oku, yeşil Y oku, turuncu merkez (serbest);
  **Döndür (E)** — halka + açı ibresi; **Ölçek (R)** — eksen uçlarında kareler
  (tek eksen) + merkez (uniform); **Q** — gizmo kapalı.
- Tutamaçlar `1/zoom` ile ölçeklenir → **ekranda hep aynı boyutta** görünürler.
- **Snap:** Düzen menüsünden aç/kapa + adım (px) ve açı (°) ayarı; **Ctrl basılı
  tutmak snap'i geçici tersine çevirir** (Unity/Blender alışkanlığı).
- Gizmo'ya tıklamak asla altındaki nesneyi seçmez (öncelik sıralı girdi yönetimi).

## 🆕 YENİ: Konsol + Profiler Panelleri

- **Konsol** — `Log` sistemine sink kancası eklendi; TÜM `LOG_INFO/WARN/ERROR`
  çağrıları (doku yükleme, sahne kaydetme, importer uyarıları...) editör içinde
  canlı görünür. Seviye filtreleri (sayaçlı), metin arama, otomatik kaydırma,
  2000 satır halka tamponu.
- **Profiler** — son 240 frame'in **frame süresi** ve **draw call** grafikleri
  (min/ort/maks). Anlık FPS yanıltır; takılmalar ancak grafikte görünür — "10.000
  sprite'ta çizgi düz" iddiasının kanıtı bu paneldir. Culled sayacı da burada.

## 🆕 YENİ: Sürükle-Bırak İş Akışı

Proje panelindeki **her dosya sürükle-bırak kaynağıdır**:

| Sürüklenen | Viewport'a bırakınca |
|---|---|
| `.png / .jpg` | **Gerçek boyutunda** sprite entity (yeni `AssetManager::getTextureSize`) |
| `.prefab.json` | Prefab örneği, bırakılan noktada |
| `.tmj` | Tiled haritası içe aktarılır |
| `.json` | Sahne açılır |
| `.wav / .mp3 / .ogg` | `playOnStart` açık AudioSource entity'si |

Ayrıca görseller Inspector'daki **doku yolu alanlarına** da bırakılabilir
(Sprite, Tilemap tileset'i, ParticleEmitter dokusu).

## 🆕 YENİ: Prefab Sistemi

- **Dosya > Seçiliyi Prefab Olarak Kaydet** → `<isim>.prefab.json` (tek entity,
  tüm bileşenleriyle).
- Proje panelinde `[prefab]` etiketi; **çift tık** veya **viewport'a sürükle** →
  sahneye yeni örnek. Bir kez kur, her sahnede yeniden kullan.

## 🆕 YENİ: Editör Yaşam Kalitesi

- **Ctrl+D** çoğalt (tüm bileşenler kopyalanır, isim "(kopya)", konum kaydırılır,
  kopyanın kamerası primary yapılmaz) · **Del** sil · **F** seçiliye odaklan.
- Hiyerarşide **arama kutusu** + sağ tık **Çoğalt** + yeni preset'ler
  (Parçacık Yayıcı, Tilemap 16×8).
- **Kirli sahne takibi:** kaydedilmemiş değişiklik varken pencere başlığında **●**;
  çıkışta sahne de "Kaydet ve Çık" listesine girer (v2'de yalnız kod dosyalarıydı).
- **Kamera çerçevesi** — primary oyun kamerasının Play'de göreceği alan viewport'ta
  ince beyaz çerçeveyle gösterilir (Görünüm menüsünden kapatılabilir).
- **Araçlar > Stres Testi** — tek tıkla 2.500 / 10.000 renkli sprite üretir;
  Profiler + Culled sayacıyla performans CANLI gösterilir; tek tıkla temizlenir.
- Tilemap seçiliyken turuncu çerçeve TÜM haritayı sarar; tilemap gövdesine
  tıklamak haritayı seçer (boyamaya hızlı geçiş).
- İstatistik paneline **Culled / Parçacık / Geçmiş derinliği** satırları eklendi.
- Yeni paneller dock yerleşimine sekmeli eklenir: Tile Paleti ↔ Inspector,
  Profiler ↔ İstatistik, Konsol ↔ Kod Editörü.

## ⚡ PERFORMANS: Frustum Culling

- `Application::renderSceneTo` artık kameranın dünya-AABB'sini hesaplar (ters VP
  ile NDC köşeleri) ve **görüş dışındaki sprite'lar batch'e hiç girmez**
  (konservatif yarıçap: en büyük yarı-kenar × √2, her rotasyonu kapsar).
- Tilemap zaten hücre aralığı bazlı cull ediyor; ikisinin toplamı
  `Application::s_lastCulled` sayacında (İstatistik + Profiler panelleri okur).
- Katman içi çizim sırası netleşti: **tilemap (zemin) → sprite'lar → parçacıklar**.

## 🔧 DÜZELTMELER ve İYİLEŞTİRMELER

- **Serializer artık BAYT-KARARLI:** `serialize(deserialize(s)) == s` garanti.
  Üç kök neden giderildi: (1) entt view'ları ters oluşturma sırasında dolaştığı
  için her kaydet→yükle→kaydet döngüsü entity dizisini TERS ÇEVİRİYORDU — artık
  handle'a göre deterministik sıralanıyor; (2) geçici entt handle'ı olan `id`
  alanı dosyadan kaldırıldı (geri okunmuyordu, diff gürültüsüydü); (3) sahne adı
  yüklemede geri yükleniyor (`Scene::setName` eklendi). Somut faydası: Ctrl+Z
  sonrası "hayalet değişiklik" kaydı kalmadı, kayıt dosyalarında diff gürültüsü yok.
- **Serializer yeniden yapılandırıldı:** `entityToJson`/`entityFromJson` tek çift
  fonksiyonda toplandı — kaydet/yükle/çoğalt/prefab/undo BEŞİ de aynı kodu
  paylaşır; yeni bileşen desteği tek yere eklenir. Yeni API:
  `serializeToString / deserializeFromString / duplicateEntity /
  saveEntityAsPrefab / instantiatePrefab`.
- **UV dikey ekseni (stbi flip) düzeltmesi:** motor dokuları
  `stbi_set_flip_vertically_on_load(true)` ile yükler → GL'de v=0 görselin
  ALTIDIR. Tilemap çizimi ve Tile Paleti bu konvansiyona göre yazıldı (tileset'in
  görsel üst satırı hem haritada hem palette doğru görünür). Not: çok satırlı
  `SpriteAnimation` sheet'lerinde satırlar aynı nedenle ALTTAN sayılır; mevcut
  demo tek satırlı sheet'ler kullandığından davranış değişmedi, konvansiyon
  README'de belgelendi.
- **`Log` sistemine sink kancası** — davranış birebir eski (stdout/stderr), artı
  editör konsolu dinleyebiliyor (`Log::setSink`).
- **`AssetManager::getTextureSize`** — GL'den doku boyutu sorgusu (sürükle-bırak
  sprite'ları gerçek boyutunda açılsın diye).
- Sahne dosyaları girintili (`dump(2)`), undo anlık görüntüleri kompakt (`dump()`).

## 📁 Yeni dosyalar

- `Systems/ParticleSystem.h / .cpp` — parçacık simülasyonu + burst FX
- `Renderer/TilemapRenderer.h / .cpp` — tilemap çizimi + greedy collider üretimi
- `Assets/TiledImporter.h / .cpp` — Tiled `.tmj` içe aktarıcı
- `Core/Log.cpp` — sink'li log deposu (Log.h yeniden yazıldı)
- `Editor/EditorHistory.h` — snapshot tabanlı undo/redo
- `Editor/Gizmo.h / .cpp` — taşı/döndür/ölçek tutamaçları
- `Editor/ConsolePanel.h / .cpp` — log konsolu
- `Editor/ProfilerPanel.h` — frame/draw-call grafikleri (header-only)
- `Editor/TilePalettePanel.h / .cpp` — tileset paleti + harita araçları
- `ornekler/tileset_ornek.png`, `ornekler/ornek_harita.tmj` — hazır örnekler
- `docs/MIMARI.md` — katman diyagramı + tasarım kararları
- Visual Studio proje dosyaları güncellendi (yeni "Systems" filtresiyle).

## ✅ Testler

`tests/test_v3.cpp` — GL bağlamı gerektirmeyen **45 mantık testi**, tamamı geçiyor:
serializer round-trip (bayt-eşitlik dahil), duplicate, EditorHistory
(undo/redo/dedupe/redo-temizleme), Tilemap resize, greedy meshing (12 hücre → 3
collider, 64×96 birleşik kutu doğrulaması), TiledImporter (flip bayrağı, opaklık,
gizli katman, `colliders` özelliği), ParticleSystem yaşam döngüsü
(yayma hızı, havuz sınırı, autoDestroy).

---

# v3.7 — Çok Backend'li Render (OpenGL · Metal · Vulkan)

Motor artık tek bir grafik API'sine bağlı değil. Çizim işi **RHI** (Render
Hardware Interface) adı verilen ince bir soyutlamanın arkasına alındı; oyun,
sahne, editör ve script kodunun tek satırı bile hangi API'nin çalıştığını
bilmiyor.

## Yeni

- **`Renderer/RHI/` — GraphicsDevice arayüzü ve üç somut backend**
  - `GLDevice` — OpenGL 3.3 Core (macOS'ta 4.1 Core)
  - `MetalDevice` — Apple Metal (Objective-C++; MSL shader'ları çalışma anında
    derlenir, çevrimdışı `metal` araç zinciri gerekmez)
  - `VulkanDevice` — Vulkan 1.3 (`VK_KHR_dynamic_rendering`; macOS'ta MoltenVK).
    SPIR-V shader'ları kaynak ağacında gömülü tutulur, derleme için `glslc`
    gerekmez.
- **Çalışma anında backend seçimi** — `MYENGINE_RHI=opengl|metal|vulkan`
  ortam değişkeni, `AppConfig::backend` ya da platform varsayılanı
  (macOS: Metal). Seçilen backend kurulamazsa otomatik olarak OpenGL'e düşer
  (`AppConfig::allowBackendFallback` ile kapatılabilir).
- **Görsel eşitlik güvencesi** — `MyEngineRhiParity` aracı aynı deterministik
  sahneyi her backend'de offscreen bir hedefe çizer; `scripts/rhi_parity.sh`
  çıktıları karşılaştırır. Üç backend **byte-byte aynı** PNG üretir.
- **Ekran görüntüsü (F12)** — pencere içeriği RHI üzerinden doğrudan GPU'dan
  okunup PNG'ye yazılır; işletim sistemi ekran kaydı izni gerekmez.
  `ScreenCapture::saveRenderTarget()` ile offscreen hedefler de yazılabilir.
- Editör **İstatistik** panelinde aktif backend ve GPU adı gösteriliyor.

## Düzeltmeler

- **Proje paneli motorun kaynak ağacını listeliyordu.** Panel bir oyun
  penceresi olduğu halde `Core/`, `Renderer/`, `main.cpp`, `CMakeLists.txt`
  gibi motor dosyalarını gösteriyordu. Artık kök seviyede yalnızca projenin
  kendi klasör, sahne, varlık ve scriptleri listeleniyor; motor dosyaları
  "Motor dosyaları" anahtarıyla istendiğinde açılabiliyor.
- **Undo/redo bozuk bir snapshot'ta geçmişi kaybediyordu.** `apply()`
  başarısız olduğunda adım zaten yığından çıkarılmış oluyor ve redo yığınında
  mevcut durumun kopyası kalıyordu. Yığınlar artık ancak uygulama başarılı
  olduktan sonra güncelleniyor.
- **Editör ImGui geçişinde mantıksal pencere boyutunu kullanıyordu**;
  Retina/HiDPI ekranlarda viewport gerçek drawable boyutuna göre ayarlanıyor.
- Hedef hazır değilken (swapchain yeniden kuruluyor, sıfır boyutlu pencere)
  ana döngü CPU'yu boşa tüketiyordu; kare atlandığında kısa bekleme eklendi.
- Windows proje dosyası (`.vcxproj` / `.filters`) yeni kaynakları içermiyordu.
- Motor kaynaklarındaki derleyici uyarıları sıfırlandı (30 → 0).

## Notlar

- Vertex düzeni üç backend'in shader'ında elle tekrarlandığı için
  `RHITypes.h` içindeki `static_assert`'ler düzeni derleme zamanında kilitler.
- Metal ve Vulkan'da derinlik aralığı ve Y ekseni yönü OpenGL'den farklıdır;
  dönüşüm shader'da (`flipY` + z yeniden eşleme) yapılır, böylece motor
  matematiği ve editör viewport'unun UV'leri her backend'de aynı kalır.

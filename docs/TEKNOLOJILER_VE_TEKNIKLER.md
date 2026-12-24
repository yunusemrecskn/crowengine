# CrowEngine — Kullanılan Teknolojiler ve Teknikler

**Tarih:** 5 Kasım 2026  
## 1. Genel yapı

CrowEngine, C++17 ile geliştirilen masaüstü odaklı bir 2D oyun motorudur. Görsel editör, oyun çalışma zamanı ve bağımsız oyun çalıştırıcısı ayrı katmanlarda tutulur. Sahne verileri Entity Component System (ECS) yaklaşımıyla yönetilir. Sistemlerin güncellenme sırası merkezi bir işlem hattında tanımlanır; erişim çakışması olmayan hazırlanmış sistem hesapları ortak iş parçacığı havuzunda paralel yürütülür. Oyun oturumu ile uygulamanın ortak kaynakları ayrılarak editörde Oynat/Durdur işlemleri yönetilir.

## 2. Kullanılan teknolojiler

| Teknoloji | Motordaki görevi |
|---|---|
| C++17 | Motorun, editörün ve oyun script'lerinin geliştirme dili. |
| Objective-C++ | macOS üzerinde Metal ve yerel işletim sistemi özellikleriyle bütünleşme. |
| CMake ve CTest | Derleme hedefleri, isteğe bağlı özellikler ve otomatik testlerin yönetimi. |
| SDL2 | Pencere, işletim sistemi olayları, klavye, fare ve oyun kolu girdileri. |
| OpenGL ve GLEW | OpenGL grafik arka ucu ve OpenGL işlevlerinin yüklenmesi. |
| Apple Metal | macOS için yerel grafik arka ucu. |
| Vulkan | Alternatif grafik arka ucu; macOS üzerinde MoltenVK üzerinden kullanılabilir. |
| GLM | Vektör, matris ve dönüşüm hesaplamaları. |
| EnTT | ECS kayıt sistemi, nesneler ve bileşenler üzerinde sorgulama. |
| Box2D v3 | 2D fizik simülasyonu, rijit cisimler, çarpışmalar ve sensörler. |
| nlohmann/json | Sahne, proje, prefab ve ayar verilerinin JSON olarak okunması ve yazılması. |
| Dear ImGui | Görsel editörün panelleri ve düzenleme arayüzü. Bağımsız oyunun arayüzü motorun kendi UI sistemiyle çizilir. |
| stb_image / stb_image_write | Görsel dosyalarını okuma ve görüntü çıktısı alma. |
| stb_truetype | Yazı tipi verilerini işleme ve yazı atlası oluşturma. |
| miniaudio ve stb_vorbis | Ses oynatma, karıştırma ve OGG Vorbis çözme. |
| glslang ve SPIRV-Cross | Özel shader kodunu SPIR-V'ye derleme, OpenGL için GLSL ve Metal için MSL üretme. |
| Python ve kabuk betikleri | Kalite kontrolleri, ölçüm raporları, paketleme ve örnek oyun içeriği üretimi. |
| vcpkg / sistem paketleri | Harici bağımlılıkların kurulması. Windows akışı vcpkg kullanır; macOS'ta Homebrew veya özel kurulum kökleri kullanılabilir. |

Grafik arka uçları derleme seçeneklerine ve platforma bağlıdır. Vulkan SDK'sı bulunmazsa Vulkan kapatılabilir. Shader derleyici bağımlılıkları yoksa özel shader özelliği kapanır; motor varsayılan shader'larla çalışabilir.

## 3. Kullanılan teknikler

### Sahne ve veri yönetimi

- **ECS ve veri odaklı sistemler:** Dönüşüm, görsel, fizik, ses ve oyun davranışları bileşenlerde tutulur; ilgili sistemler bu verileri işler.
- **Sahne ağacı:** Ebeveyn–çocuk ilişkileri, yerel/dünya dönüşümleri, sahne geçişleri ve kamera yönetimi bulunur.
- **Bileşen yansıması:** Alan tanımları; serileştirme, Inspector ve animasyon alanlarında ortak kullanılır.
- **JSON serileştirme ve prefab:** Sahneler kaydedilip yeniden kurulabilir. Yeniden kullanılabilir nesne grupları, iç içe prefab'lar ve örneğe özel değişiklikler desteklenir.
- **Varlık yönetimi:** Doku ve font önbellekleri, varlık kimlikleri, içe aktarma ayarları ve sıcak yeniden yükleme kullanılır. Tiled haritaları içe aktarılabilir.
- **Sanal dosya sistemi:** Oyun varlıkları dışa aktarımda `game.pak` paketinden okunabilir.

### Grafik ve performans

- **RHI (grafik donanımı soyutlama katmanı):** Ortak grafik arayüzü üzerinden OpenGL, Metal ve Vulkan kullanılır.
- **Batch rendering ve instancing:** Uyumlu sprite'lar toplu çizilir; nesne başına ayrı çizim çağrısı maliyeti azaltılır.
- **Çoklu doku slotları:** Aynı batch içinde birden fazla doku kullanılır. Slot sınırında batch gönderilir; OpenGL açılışında donanım sampler sınırı doğrulanır; uygun Metal/Vulkan cihazlarında 256 girişli indeksli doku yolu da bulunur.
- **Görünürlük ayıklama ve sıralama:** Kamera sınırları dışındaki nesneler elenir; katman, çizim sırası ve Y konumuna göre sıralama uygulanır. Y-sort CPU'da yapılır.
- **Kalıcı GPU verileri ve kirli aralıklar:** Değişmeyen sprite/tilemap verileri korunur; uygun yollarda yalnız değişen aralıklar yüklenir. Tilemap'ler parçalar halinde çizilir.
- **2D çizim araçları:** Sprite, çokgen, kalın çizgi, dokuz dilimli görsel, parallax, filtreleme ve farklı karışım modları desteklenir.
- **2D aydınlatma:** Ortam ışığı, noktasal ışıklar, normal map ve yumuşak gölgeler kullanılır. Metal/Vulkan'da uygun yüklerde hücre tabanlı ışık eleme uygulanır.
- **Ekran efektleri:** Ekran dışı render hedefleri üzerinden HDR, bloom, renk ayarı ve vinyet uygulanır.
- **3D gölge ve ortam gölgesi:** Güneş gölgesi kademeli gölge haritasıyla (CSM, 2 × 2 atlas, sınır küresi + texel'e oturtma) ve Castaño'nun en iyilenmiş PCF'siyle; ortam gölgesi derinlik ön geçişinden GTAO (dilim/ufuk integrali, yarım çözünürlük, derinliğe duyarlı bulanıklık) ile hesaplanır, yalnız dolaylı ışığa uygulanır. 3D kenar yumuşatma FXAA 3.11 ile yapılır.
- **Fiziksel gökyüzü:** Bruneton (2017) / Hillaire (2020) atmosfer modeli: Rayleigh ve Mie saçılması (Cornette-Shanks evresi), ozon soğurması, ön hesaplanmış geçirgenlik tablosu (gezegenin gölgesiyle) ve Hillaire'in çoklu saçılma tablosu (64 yönlü küre integrali + geometrik seri). Gök, iş parçacığı havuzunda eşdikdörtgen panoramaya üretilir, güneşin yönüne döndürülür; yalnız güneşin yüksekliği değişince yenilenir. Ortam ışığı sahne parlaklığından SH9 ile, yansıma ekran renginden ACES'in tersiyle sahne birimine çevrilerek hesaplanır; sis göğün o yöndeki rengini alır.
- **3D kopyalı çizim (instancing):** Opak nesneler mesh aralığı, doku ve duruma göre gruplanır; her grup en çok 64 kopyalık tek çağrıyla çizilir, kopyaların nesne blokları (dönüşüm, renk, materyal) bir UBO dizisinden kopya numarasıyla okunur (`gl_InstanceIndex` / `[[instance_id]]`, parça aşamasına düz aktarılır). Ana geçişte uzaklığın log2 kovası önden arkaya sırayı korur. OpenGL'de çizim başına bloklar halka tampona eşitlemesiz map ile yazılır.
- **3D HDR hattı (bloom, otomatik pozlama):** Sahne pozlanmış doğrusal renkle RGBA16F hedefe çizilir; ışıksız yüzeyler ve gök ton eşlemenin (ACES) tersiyle sahne birimine çevrilir, fiziksel gökte güneş diski gerçek ışınımıyla (π · renk / katı açı) yazılır. Bloom Jimenez'in (2014) yöntemiyle: 13 dokunuşlu küçültme (ilk düzeyde Karis ortalaması), 3 × 3 çadır süzgeciyle büyütme, eşiksiz ve enerjiyi koruyan karışım. Otomatik pozlama log-ortalama parlaklığı (Reinhard'ın 0,18 anahtarı) GPU'da 1/4'lük küçültme zinciriyle 1 × 1'e indirir; göz uyumu EV uzayında üsteldir (1 − e^(−dt·hız)), durumu görüş başına tutulur ve işlemciye okuma yapılmaz. Ton eşleme, bloom karışımı ve pozlama tek çözme geçişindedir; editör çizgileri ondan sonra ekran renginde çizilir.
- **3D hacimsel güneş ışığı:** Sisin güneşi tek saçılımla saçması: L = güneş · HG(cos θ, g) · ∫ görünürlük dF (Henyey–Greenstein fazı; F yüzeylerin sis çarpanı). Yarım çözünürlükte, derinlikten kurulan ışın güneşin gölge kademeleri içinden 16 adımla, 4 × 4 sihirli kare titremesiyle yürünür (her satır ve sütun dört çeyreği içerir: tek yönlü bulanıklıkta da sapmasız); gölge uzaklığının ötesi analitiktir, üstel siste adım ağırlığı geçirgenliğin yinelemesidir. Bulanıklık ve tam boya büyütme komşunun sonucunu pikselin ışın uzunluğuna birinci dereceden taşır (I + v_son · ΔF): sıyırarak bakılan yüzeylerde uzaklık farkı sapma yaratmaz. Sonuç hedefin örtüsüyle çarpılarak eklenir (saydam arka plan).
- **3D ekran uzayı yansımaları (SSR):** McGuire ve Mara (2014) çizgisinde, ekran uzayında doğrusal yürüyüş. Işın, mesh shader'ında (normal haritalı normal ve pürüzlülükle) derinlik ön geçişinin derinliğinde yürür; derinlik izdüşümün z satırıyla görüş uzaklığına çevrilir. Adımlar başta birer piksel, sonra karesel büyür (en çok 48); çarpma, önceki adımda önde olan ışının bu adımda kalınlık payı içinde ardına geçmesidir; 5 kez ikiye bölünerek inceltilir (başlangıç pikseli hariç). Renk, görüşün önceki karesinin HDR görüntüsünden (mip zinciri), çarpma noktası önceki karenin VP'siyle taşınarak, çarpılan pikselin merkezinden okunur; pürüzlülük koninin ekrandaki izi kadar mip seçer. Güven pürüzlülük, ekran kenarı ve ışın boyuyla söner; çarpmayan yerde gök/ortam yansıması kalır.
- **3D zamansal kenar yumuşatma (TAA):** Karis (2014) ve Salvi (2016) çizgisinde. Görüntü her karede Halton (2, 3) dizisinin 8 konumuyla piksel altında kaydırılır (kırpma uzayında; eleme, gölge ve çizgiler kaydırılmaz). Derinlik ön geçişi ekran uzayı hızını RG16F hedefe yazar: önceki karenin titremesiz VP'si × nesnenin önceki model matrisi (görüş başına, nesne + çizim sırasıyla eşlenir). Çözme HDR'de, ton eşlemeden önce: 3 × 3 komşuluğun kameraya en yakın pikselinin hızıyla geçmiş 5 dokunuşlu Catmull-Rom ile taşınır, YCoCg + örtü ortalama ± σ kutusuna kırpılır; bu karenin örneği titremeye göre Gauss (Blackman-Harris yaklaşımı) ile süzülür. Karışım parlaklıkla ağırlıklıdır (1 / (1 + L); ön-çarpılmış renk ve örtüye birlikte). Yeni örneğin payı 0,04, sıfırlamadan sonra 1 / (n + 1), hızlı harekette 0,2.
- **3D kümelenmiş aydınlatma:** Drobot'un (2017) z-kovası + karo maskesi yöntemi. Görüş alanındaki en çok 128 nokta/spot ışık işlemcide görüş derinliğine göre sıralanır; 24 × 16 ekran karosunun her biri 128 bitlik ışık maskesi, 64 logaritmik derinlik kovasının her biri ışık aralığı tutar. Işığın sınırlayıcı küresi (spot: koni + küresel kapak) ekrana teğet doğrularıyla kesin yansıtılır (Mara ve McGuire 2013). Parça aşaması karosunun maskesini kovasının aralığıyla keser ve bitleri artan sırayla dolaşır (findLSB olmadan, GLSL 330 için); sonuç bütün ışıkları dolaşmakla birebir aynıdır.
- **Özel shader'lar:** `.shader` dosyaları, düzenlenebilir uniform'lar, ekran dokusunu okuma ve sıcak yeniden yükleme desteklenir.
- **SDF yazı:** Mesafe alanlı font atlasıyla farklı boyut ve dönüşümlerde yazı çizilir.
- **GPU parçacıkları:** Uygun parçacık efektlerinin hareketi shader üzerinden hesaplanır ve toplu çizilir. CPU parçacık sistemi de vardır.
- **GPU kaynak ve kare yönetimi:** Metal/Vulkan'da birden fazla kare için kaynak yuvaları; kaynakları GPU işi tamamlandıktan sonra bırakma, Vulkan buffer alt tahsisi ve uygun cihazlarda staging aktarımı kullanılır.
- **Görüntü okuma:** Senkron yakalamaya ek olarak RGBA8 ekran dışı hedefler için asenkron readback altyapısı bulunur.

### Fizik ve paralel çalışma

- **Sabit zaman adımı:** Fizik 1/60 saniyelik adımla ve dört alt adımla ilerler; değişken görüntü hızından ayrılır.
- **Çift yönlü ECS–fizik eşitlemesi:** Adım öncesinde Transform değişiklikleri Box2D'ye aktarılır; adım sonrasında hareket eden gövdelerden Transform verileri güncellenir. Ebeveyn dönüşümleri de dikkate alınır.
- **Çarpışma araçları:** Farklı çarpıştırıcı türleri, sensörler, katman/maskeler, fizik sorguları, karakter hareketi ve tilemap çarpıştırıcıları bulunur.
- **İş parçacığı havuzu:** JobSystem, Box2D görevlerini ve bağımsız bazı hesaplamaları paralel çalıştırır. Küçük fizik dünyalarında görev maliyetini azaltmak için seri çalışma yolu seçilebilir.

### Oyun sistemleri

- **C++ script ve hot reload:** Projeye ait script'ler dinamik modüle derlenir. ABI uyumu denetlenir; yeniden derleme sonrasında modül değiştirilir ve oyun gerekirse yeniden başlatılır.
- **Animasyon:** Sprite animasyonu, anahtar kareli AnimationPlayer, animasyon ağacı, geçiş eğrileri, olay izleri ve tween sistemi bulunur.
- **Gezinme:** Izgara üzerinde A* yol bulma, yol izleme ve bağımsız aramaların paralel yürütülmesi kullanılır.
- **Girdi:** Eylem tabanlı tuş eşleme, fare ve oyun kolu desteği vardır.
- **Oyun arayüzü:** Çapalar, kapsayıcılar, düğmeler, kaydırıcılar, onay kutuları ve klavye/oyun kolu odağı kullanılır.
- **Ses, dil ve kayıt:** Konumsal 2D ses, ses veri yolları, CSV çeviri tabloları, oyun verisi kaydı, zamanlayıcılar ve olay sistemi bulunur.

### Editör, dağıtım ve doğrulama

- **Görsel düzenleme:** Hiyerarşi, Inspector, proje/varlık paneli, sahne görünümü, dönüşüm araçları, tilemap düzenleme, kod editörü, animasyon zaman çizelgesi, konsol ve profiler bulunur.
- **Belge işlemleri:** Geri alma/ileri alma, otomatik kayıt ve çökme sonrası kurtarma desteklenir.
- **Bağımsız oyun çıktısı:** Editör kodundan ayrılmış Player uygulaması, script modülü ve varlık paketiyle oyun dışa aktarılır. macOS ve Windows için dağıtım akışları vardır.
- **Kalite araçları:** CTest testleri, serileştirme altın dosyaları, bozuk girdi/fuzz testleri, mimari katman denetimi, isteğe bağlı sanitizers ve arka uçlar arası görsel karşılaştırmalar bulunur.
- **Ölçüm:** Render benchmark'ları, CPU/GPU süreleri ve önce/sonra karşılaştırma araçları vardır. Bu araçların bulunması tek başına belirli bir performans üstünlüğü kanıtı değildir.

## 4. Bitirme Projesi I ile karşılaştırma

### Risk yönetimi tablosu

| Ekran görüntüsündeki risk / plan | Mevcut uygulama |
|---|---|
| ECS ile fizik koordinatlarının uyuşmaması; Box2D adımından sonra Transform eşitleme sistemi yazılması. | `PhysicsWorld` içinde adım öncesi ve sonrası eşitleme vardır. Gövde hareketleri, script/Inspector dönüşüm değişiklikleri ve sahne ağacı birlikte ele alınır. Fizik dünyası Transform içine gömülmemiş, ayrı modül olarak tutulmuştur. |
| Batch çizimde doku limiti; GPU sınırını sorgulayarak dinamik Texture Array kurma, alternatif olarak atlas kullanma. | Güncel çözüm çoklu doku slotları, sınırda batch gönderimi ve desteklenen cihazlarda indeksli doku tablosudur. Bu yapı, tabloda önerilen dinamik Texture Array ile aynı teknik değildir. Font ve tilemap gibi alanlarda atlas kullanımı da bulunur. |
| Kütüphane sürümü uyumsuzluğu; MSYS2 MINGW64 ile sabit sürümler, alternatif olarak CMake FetchContent. | Windows derleme akışı artık vcpkg üzerindedir. EnTT, ImGui, JSON, stb ve miniaudio proje içinde taşınır. SPIRV-Cross sistemde bulunmazsa belirli bir etiketle FetchContent üzerinden alınabilir. Windows vcpkg etiketi ve macOS dağıtım bağımlılık sürümleri sabitlenmiştir; harici geliştirme paketleri kullanıcı ortamına bağlıdır. |

### Sonuçlar ve önerilerdeki hedefler

| Bitirme I sonunda belirtilen durum / hedef | Güncel durum |
|---|---|
| Batch rendering, EnTT, Box2D ve JSON serileştirme tamamlandı. | Bu çekirdek korunmuş; çoklu grafik arka ucu, sahne ağacı, gelişmiş çizim ve oyun sistemleriyle genişletilmiştir. |
| Dear ImGui tabanlı görsel editör geliştirilecek. | Editör ve düzenleme panelleri mevcut. |
| Sahne hiyerarşisi ve bileşen düzenleme araçları eklenecek. | Sahne ağacı, Hiyerarşi ve Inspector mevcut. |
| Motor yeteneklerini gösteren demo platform oyunu hazırlanacak. | `templates/sonfener` altında üç bölümlük “Son Fener” örnek platform oyunu ve oyun testleri mevcut. |
| Gelecekte çoklu iş parçacığı destekli sistem zamanlaması öneriliyor. | Erişim bildirimleriyle bağımsız sistem hesaplarını paralel çalıştıran zamanlayıcı eklendi. Sprite animasyonu ve CPU parçacıkları bu yolu kullanır; fizik ve yol aramanın kendi paralel işleri de korunur. Her yeni sistemin erişim ve worker güvenliği açıkça tanımlanır. |
| Gelecekte 3D koordinat uzayına genişletme öneriliyor. | Motorun kullanım kapsamı halen 2D'dir. Dönüşümlerde üç bileşenli vektör kullanımı, tamamlanmış bir 3D motor desteği anlamına gelmez. |

## 5. Geliştirilmekte olan altyapı

`Engine/Renderer/V2` altında RenderWorld, snapshot çizimi, RenderGraph ve sürümlü kaynak sahipliği altyapıları vardır. Bunlar mevcut varsayılan renderer'ın bütünüyle değiştirildiği anlamına gelmez. Kaynakların tamamının yeni modele geçirilmesi, bazı özel materyal yolları ve asenkron yükleme gibi işler mevcut render belgelerinde devam eden kapsam olarak yer alır.

Çok iş parçacıklı sistemlerin sözleşmesi, testleri ve risk tablosunun güncel karşılığı: [Sistem zamanlayıcısı](SISTEM_ZAMANLAYICI.md).

Teslim durumu ve kalan işler: [DURUM.md](DURUM.md). Açık kaynak yayın kararı
kesinleşmemiştir; yayın veya yeni lisans bu teslimin zorunlu koşulu değildir.

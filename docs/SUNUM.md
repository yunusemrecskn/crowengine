# CrowEngine 5.2.0 ile altı dakikalık canlı gösterim

## Gösterimden önce

- Windows `da39839` ve Mac `7426bdb` paketlerinde ortak gösterim için dosyaları **Proje** panelinden sürükleyin. Son Mac paketinde ayrıca Finder'dan 3D sahneye bırakma, sekme başına kamera, sahne kayıt çakışması uyarısı ve Profiler'da etkin ışın izleme bilgisi bulunur.
- Sunum bilgisayarına kurulu uygulamayı açın. Windows'ta taşınabilir paketin tamamını bir klasöre çıkarın. Mac'te uygulamayı disk görüntüsünden Uygulamalar klasörüne kopyalayın.
- **Örnek oyunu dene** ile **Son Fener**, **Fener Mahzeni** ve **Kristal Vadisi** projelerini bir kez açın. Kopyalar son projeler listesinde yer alır. Değişiklikleri gösterim kopyasında yapın.
- Kendi C++ kodunuzu derleyecekseniz Mac'te Clang ve Xcode Komut Satırı Araçlarını, Windows'ta MSVC ve C++ ile masaüstü geliştirme bileşenlerini önceden kontrol edin. Yalnızca kaynağına güvendiğiniz projelerin kodunu çalıştırın.
- Gösterim için Son Fener'i **Standart** kipte dışa aktarın ve çıkan oyunu açın. İnternet veya Steam hesabı gerekmez. Derleme uzun sürerse bu çıktıyı kullanabilirsiniz.

## 1 · Sahne ve çalışma düzeni — 45 saniye

**Son Fener** projesinde `Menu.json` dosyasına çift tıklayın. Soldaki Hiyerarşi'den **Yeni Oyun Düğmesi**'ni seçin. Sağdaki Inspector'da Yazı alanı `MENU_YENI` değerini taşır. Alttaki Proje paneli dosyaları, Konsol derleme ve çalışma iletilerini gösterir.

**F5** ile oyunu başlatın. **F6** ile duraklatın, **F7** ile bir kare ilerletin ve **F5** ile düzenlemeye dönün. İşlev tuşları medya denetimlerine bağlıysa üst çubuktaki düğmeleri kullanın.

## 2 · Aynı sahnede iki oyun dili — 75 saniye

1. **Dosya > Çeviri tablosu** komutunu açın. `MENU_YENI` anahtarını arayın. Türkçesi **Yeni oyun**, İngilizcesi **New game**.
2. Türkçe hücreye **Maceraya başla** yazın ve tablodaki **Kaydet** düğmesine basın. Oyun dili listesinden önce `tr`, sonra `en` seçin. Pencereyi kapatıp sahnedeki aynı düğmeye bakın. **Oynat ▾ > Oyun dili** ile tekrar geçiş yapabilirsiniz.
3. İlk metni geri yazın, kaydedin ve oyun dilini başlangıçtaki ayarına döndürün. Dil seçimi projede saklanır. Editörün kendi dili dişli menüsündeki **Editör dili** ile değişir.

Yeni bir projede ilk kayıtta `translations.csv` oluşur. Örnek `MENU_START` anahtarını **Metin > Yazı** alanında veya C++ script'inde `tr("MENU_START")` ile kullanın. **+ Dil** bir sütun, **+ Anahtar** bir satır ekler. Boş çeviriler renkli görünür.

## 3 · Dosya türleri ve kod — 75 saniye

**Yardım > Kullanım rehberi > Dosya türleri** bölümünde sırayla `.cpp`, `.csv`, `.shader` ve `.glb` arayın. Tablonun son sütunu oyuna neyin girdiğini gösterir. `.glb` bir modeldir. `.shader` materyal derleyicisinden geçer. `Scripts/` altındaki C++ kaynakları oyun modülüne derlenir.

**Proje > Scripts > CameraScript.cpp** dosyasını açın. **Ctrl/⌘+F** ile `lookAhead` arayın. **Ctrl+Boşluk** önerileri, **F8** sonraki hatayı açar. Sağ üstteki derleyici adını ve Konsol'u gösterin. Derleyici kuruluysa bir yorum satırı ekleyin, kaydedin ve derleme sonucunu bekleyin. Sonra yorumu geri alın ve tekrar kaydedin.

## 4 · 2.5D, 3D ve ölçüm — 90 saniye

**Fener Mahzeni** projesinde `Mahzen.json` sahnesini çalıştırın. Durdurup **Kristal Vadisi** projesine geçin ve `Doga.json` sahnesini açın. **Dosya > Sahne ayarları > 3D ortam** altında gölge kademelerini, yansımaları ve kenar yumuşatmayı gösterin. Sahneyi değiştirmeden inceleyebilirsiniz.

Alt çubukta **FPS** değerine tıklayın. Kare süresini, P95'i ve çizim çağrılarını gösterin. P95, ölçülen karelerin yüzde 95'inin altında kaldığı süredir. VSync, pencere boyutu ve etkin grafik arka ucunu belirtin. Farklı motorların performansını kıyaslamak için aynı sahne ve aynı donanımla ayrı ölçüm gerekir.

Işın izli yansımalar ve güneş gölgeleri uyumlu Metal aygıtlarında çalışır. Windows sürümünde OpenGL ve Vulkan kullanılır. Destek bulunmadığında ekran uzayı yansımaları ve gölge haritaları devreye girer. Dolaylı ışık için kullanılan ışık probları ayrı bir ayardır.

## 5 · Oyunu editör dışında çalıştırma — 75 saniye

**Dosya > Tüm değişiklikleri kaydet** ile belgeleri kaydedin. **Dosya > Oyunu dışa aktar > Standart** yolunu açın. Mevcut platformu, başlangıç sahnesini ve çıktı konumunu seçin. **Dışa aktar** ile işlemi başlatın. **Oyun hazır** ekranındaki dosyayı açın.

**Mühürlü yayın** statik oyun kodu ve içerik bütünlüğü denetimi sağlar. **SteamPipe** sekmesinde **Önizleme** açık kalır. Dosyalar yerel olarak üretilir. Editör Steam'e yükleme yapmaz. Bu iki kip için yerel Python 3, CMake ve C++ araçları gerekir.

## Hazır animasyon sorulursa

- **3D** örneği için Kristal Vadisi'nde `Vadi.json` açın. Hiyerarşi'de **Oyuncu > Robot** seçin. Inspector'da **Mesh** altında 14 kemik ve 6 animasyon görünür. **Model Animasyonu** kartına kaydırın. **Koş** klibini seçip **Önizle** ile gösterin. Değişiklikleri kaydetmeden ilk hâline döndürün.
- **2D** örneği için Son Fener'de `art/player.png` üzerine sağ tıklayıp **Sprite sayfası olarak dilimle...** komutunu açın. 15 sütun ve 1 satır seçin. **Her satırı klip yap** ile 15 karenin önizlemesini gösterin. Yalnız önizleme için **Kapat** yeterlidir.
- **FBX veya ayrı bir hareket dosyası** gelirse önce karakter ve klipleri aynı GLB dosyasında birleştirmek gerekir. [Biçim tablosu](KULLANIM.md#hazır-model-ve-animasyon-kullanma) desteklenen dosyaları ve sınırları açıklar.

## Beklenmeyen bir durumda

- Derleme başarısızsa Konsol'da ilk hatayı açın. Gerekirse örneğin temiz bir kopyasına geçin.
- Kaydetme sırasında dış değişiklik uyarısı çıkarsa önce düzenlediğiniz metni kopyalayın. Diskteki dosyayı tekrar açıp iki sürümü karşılaştırın.
- Kurtarma penceresinde **Geri yükle** seçilirse kopya düzenleme için açılır. İçeriği kontrol edip **Dosya > Farklı kaydet** ile ayrı bir dosya oluşturun.
- Başka platformun şablonu eksikse **Oyunu dışa aktar > Şablonlar > Dosyadan kur** ile aynı sürümün şablon ZIP'ini seçin. C++ modülleri hedef platformda derlenir.

Ayrıntılar için [kullanım kılavuzuna](KULLANIM.md) ve [script API'sine](API.md) bakın.

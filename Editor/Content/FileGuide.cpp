#include "Editor/Content/FileGuide.h"
#include "Editor/UI/EditorLang.h"

namespace FileGuide {
using AssetTypes::Kind;

const char* title(Kind kind) {
    switch (kind) {
        case Kind::Source: return tr("C++ kaynağı");
        case Kind::Header: return tr("C++ başlığı");
        case Kind::CText: return tr("C metni");
        case Kind::Shader: return "Shader";
        case Kind::Glsl: return "GLSL";
        case Kind::Metal: return "Metal";
        case Kind::Json: return tr("Veri (JSON)");
        case Kind::TiledMap: return tr("Tiled haritası");
        case Kind::TiledSet: return tr("Tiled karo seti");
        case Kind::Csv: return tr("CSV verisi");
        case Kind::Text:
        case Kind::Note: return tr("Metin");
        case Kind::Image: return tr("Görsel");
        case Kind::Audio: return tr("Ses");
        case Kind::Font: return tr("Yazı tipi");
        case Kind::Model: return tr("3D model");
        case Kind::ModelPart: return tr("Model verisi");
        case Kind::Meta: return tr("İçe aktarma ayarı");
        case Kind::Binary: return tr("Derlenmiş shader");
        case Kind::Unknown: return tr("Desteklenmiyor");
    }
    return "";
}

const char* usage(Kind kind) {
    switch (kind) {
        case Kind::Source: return tr("Scripts/ altındaki C++ kaynakları güvenilir projelerde kaydedilince derlenir. Oyunla birlikte derlenmiş kod dağıtılır.");
        case Kind::Header: return tr("C++ kaynağından #include ile kullanılır. Scripts/ altındaki değişiklikler yeniden derlemeyi tetikler.");
        case Kind::CText: return tr("Kod editöründe metin olarak düzenlenir. Oyun script'i için Scripts/ altında C++ kaynağı oluşturun.");
        case Kind::Shader: return tr("Materyal seçicisinde görünür. Kaydedince shader derleyicisi çalışır. Mühürlü yayında derlenmiş hâli kullanılır.");
        case Kind::Glsl:
        case Kind::Metal: return tr("Kaynak metni düzenlenir. Materyal seçicisi ve otomatik derleme için .shader kullanın.");
        case Kind::Json: return tr("Sahne ve prefab sahne sekmesinde açılır. Veri dosyaları kod editöründe açılır. Proje ayarlarını Dosya menüsünden değiştirin.");
        case Kind::TiledMap: return tr("Çift tıklayınca harita açık sahneye aktarılır. Ham JSON için sağ tıklayıp metin olarak açın.");
        case Kind::TiledSet: return tr("Tiled haritasının başvurduğu karo setidir. Bağıl dosya yollarını koruyun.");
        case Kind::Csv: return tr("translations.csv ve translations/ altındaki CSV dosyaları çeviri tablosunda açılır. Diğer CSV dosyaları metin olarak açılır.");
        case Kind::Text: return tr("UTF-8 metin olarak düzenlenir ve oyun verisi olarak paketlenir.");
        case Kind::Note: return tr("Yalnızca metin düzenleme. Tiled haritası aktarmak için JSON biçimindeki .tmj dosyasını kullanın.");
        case Kind::Image: return tr("2D sahneye sürükleyince sprite, 3D görünümde Sprite 3D oluşur. Kare animasyonu için sağ tıklayıp Sprite sayfası olarak dilimle komutunu seçin. GIF'in yalnızca ilk karesi açılır.");
        case Kind::Audio: return tr("Çift tıklayarak dinleyin veya durdurun. Ses bileşeninden dosyayı seçin.");
        case Kind::Font: return tr("Metin bileşeninde yazı tipi olarak seçin. Dilinizdeki karakterleri içeren bir font kullanın.");
        case Kind::Model: return tr("GLB veya glTF modelini 3D görünüme sürükleyin. Gömülü klipler Model Animasyonu kartında açılır. Klip, döngü ve hızı buradan seçin. OBJ yalnız sabit geometri taşır.");
        case Kind::ModelPart: return tr("glTF için .bin, OBJ için .mtl dosyasını ve bağlı dokuları modelle birlikte kopyalayın. Dosya adlarını ve alt klasörleri koruyun.");
        case Kind::Meta: return tr("Görselin sağ tık menüsündeki içe aktarma ayarıdır. Motor dosyayı kendisi yönetir.");
        case Kind::Binary: return tr("Önceden derlenmiş ikili shader verisidir. Kaynak kod düzenleyicisinde açılmaz.");
        case Kind::Unknown: return tr("Bu uzantı düzenlenemez ve oyun paketine alınmaz. Desteklenen biçimler için Yardım > Dosya türleri bölümüne bakın.");
    }
    return "";
}

const char* unsupportedFormat(std::string_view extension) {
    if (!extension.empty() && extension.front() == '.') extension.remove_prefix(1);
    if (extension == "fbx" || extension == "bvh" || extension == "dae" || extension == "blend" || extension == "anim")
        return tr("Bu biçim doğrudan açılmaz. Modeli ve hareketi aynı iskelete bağlayıp animasyonlarla birlikte GLB (glTF 2.0) olarak dışa aktarın.");
    if (extension == "webp" || extension == "ase" || extension == "aseprite" || extension == "psd" || extension == "apng")
        return tr("Bu biçim doğrudan açılmaz. Tek görseli PNG, hareketli kareleri PNG sprite sayfası olarak dışa aktarın.");
    return usage(Kind::Unknown);
}

const char* context(const std::filesystem::path& relative, bool sceneOrPrefab) {
    if (sceneOrPrefab) return tr("Sahne sekmesinde düzenlemek için çift tıklayın. JSON için sağ tıklayıp metin olarak açın.");
    if (AssetTypes::isTranslationTable(relative))
        return tr("Çift tıklayarak çeviri tablosunu açın. Oynat menüsündeki Oyun dili ile sonucu önizleyin.");
    const auto kind = AssetTypes::format(AssetTypes::lowerExtension(relative)).kind;
    if (kind == Kind::Source && !AssetTypes::inScripts(relative))
        return tr("Bu kaynak Scripts/ dışında. Düzenlenebilir ancak oyuna derlenmez.");
    return usage(kind);
}
} // namespace FileGuide

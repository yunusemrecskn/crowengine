#pragma once
#include <array>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  Çalışma alanları — editörün sabit, kilitli yerleşimleri
//
//  Paneller sürüklenip yüzen pencerelere dönüşmez, bölünüp kaybolmaz. Her
//  çalışma alanı panelleri dört bölgeye yerleştirir:
//
//      ┌────────┬───────────────────────┬──────────┐
//      │  Sol   │        Orta           │   Sağ    │
//      │        ├───────────────────────┤          │
//      │        │        Alt            │          │
//      └────────┴───────────────────────┴──────────┘
//
//  Kullanıcı bölgeleri yeniden boyutlandırır, yan bölgeleri gizler ve bir
//  bölgedeki sekmeleri sıralar. Oranlar çalışma alanı başına hatırlanır; düzen
//  hiçbir zaman bozulamaz ("Düzeni sıfırla" yalnız oranları geri alır).
//
//  Sahne     — nesneleri yerleştirme ve düzenleme (varsayılan)
//  Animasyon — zaman çizelgesi ve durum makinesi geniş alt bölgede
//  Kod       — kod editörü ortada, proje dosyaları solda, konsol altta
// ══════════════════════════════════════════════════════════════════════════════
namespace Workspace {

enum class Id { Scene, Animation, Code, COUNT };
enum class Region { Left, Center, Right, Bottom };

inline constexpr int kCount = static_cast<int>(Id::COUNT);

// Bölge oranları ve görünürlüğü. Oranlar DockBuilderSplitNode'un kuralıyla
// tutulur: sol tüm genişliğe, sağ soldan kalan genişliğe, alt orta sütunun
// yüksekliğine göredir.
struct Layout {
    float left = 0.17f;
    float right = 0.30f;
    float bottom = 0.30f;
    bool  showLeft = true;
    bool  showRight = true;
    bool  showBottom = true;
};

const char* name(Id id);      // "Sahne"
const char* tooltip(Id id);   // düğmenin ipucu
Layout defaults(Id id);

// Panelin (ImGui pencere adı) bu çalışma alanındaki bölgesi. Bilinmeyen
// pencereler ortaya düşer.
Region regionOf(Id id, const char* window);

// Bölgenin panelleri, sekme sırasıyla. İlk panel bölgenin varsayılan sekmesidir.
struct RegionPanels {
    const char* const* windows;
    int count;
};
RegionPanels panels(Id id, Region region);

// Oranları güvenli aralığa çeker (bozuk tercih dosyası düzeni ezmesin).
Layout sanitize(Layout layout);

} // namespace Workspace

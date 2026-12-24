#pragma once
// 3D model animasyonu: iskelet ve düğüm animasyonlarını oynatan bileşen ve
// bir nesneyi modelin kemiğine bağlayan bileşen.
// Toplayıcı: Scene/Components/Components.h · Oynatma: Systems/Animation3D.h
#include <memory>
#include <string>

struct Animator3DRuntime;   // Systems/Animation3D.h (poz, düğüm matrisleri, bükülmüş köşeler)

// Çalışma anı verisinin tutucusu: bileşen kopyalanınca (prefab, kopyala,
// geri al) kopya kendi pozunu kurar; iki nesne aynı pozu paylaşmaz.
struct Animator3DRuntimeRef {
    std::shared_ptr<Animator3DRuntime> ptr;
    Animator3DRuntimeRef() = default;
    Animator3DRuntimeRef(const Animator3DRuntimeRef&) {}
    Animator3DRuntimeRef& operator=(const Animator3DRuntimeRef&) { ptr.reset(); return *this; }
    Animator3DRuntimeRef(Animator3DRuntimeRef&&) noexcept = default;
    Animator3DRuntimeRef& operator=(Animator3DRuntimeRef&&) noexcept = default;
};

// ─── Model animasyonu (Godot AnimationPlayer + Skeleton3D, Unity Animator) ───
//  Aynı nesnedeki Mesh bileşeninin modelindeki (.gltf / .glb) animasyonları
//  oynatır: iskeletli karakterler (köşeler kemiklerle bükülür) ve iskeletsiz
//  düğüm animasyonları (dönen pervane, açılan kapı). Klip değişince önceki
//  klipten blendTime saniyede yumuşakça geçilir. Animasyon Ağacı bu nesnede
//  varsa durumların animasyon adları bu kliplerdir (1D karışım dahil).
struct Animator3DComponent {
    std::string clip;            // oynatılan animasyon (boş: modelin ilk animasyonu)
    bool  playing = true;        // sahne açılınca oynar; kapalıysa time anında durur
    bool  loop = true;           // sona gelince başa döner (kapalıysa son karede kalır)
    float speed = 1.f;           // oynatma hızı (negatif: geriye)
    float blendTime = 0.2f;      // klip değişiminde varsayılan geçiş süresi (sn)

    // ── Çalışma anı (kaydedilmez) ─────────────────────────────────────
    float       time = 0.f;      // klibin içindeki an (sn)
    bool        finished = false;   // döngüsüz klip sona geldi
    std::string current;         // pozu kurulan klip (clip değişince geçiş başlar)
    std::string fadingFrom;      // geçişte çıkılan klip
    float       fadingFromTime = 0.f, fadeTime = 0.f, fadeLength = 0.f;
    float       nextFade = -1.f; // bir sonraki klip değişiminin geçişi (-1: blendTime)
    float       nextPhase = -1.f;   // bir sonraki klip bu orandan başlar (0..1; -1: baştan)
    std::string mixClip;         // 1D karışım: üstteki klip (aynı oranda oynar)
    float       mixWeight = 0.f;
    Animator3DRuntimeRef runtime;
};

// ─── Kemiğe bağla (Godot BoneAttachment3D) ──────────────────────────────────
//  Nesne, ebeveynindeki animasyonlu modelin bir kemiğini (düğümünü) izler:
//  her kare yerel dönüşümü o kemiğinkine eşitlenir. Elde kılıç, sırtta
//  çanta, kafada şapka: görünen nesne bunun çocuğu olur, kaydırma onda verilir.
struct BoneAttachment3DComponent {
    std::string bone;            // kemiğin (düğümün) modeldeki adı
};

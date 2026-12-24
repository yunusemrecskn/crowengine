#pragma once
#include <entt/entt.hpp>
#include <imgui.h>
#include <functional>
#include <string>
#include <vector>
#include "Scene/ProjectSettings.h"
class Scene;
class Selection;
struct NativeScriptComponent;

// Hiçbir nesne seçili değilken Inspector sahnenin KENDİSİNİ gösterir: adı,
// başlangıç sahnesi olup olmadığı, yerçekimi ve müziği. Bu bilgileri editör
// verir (sahne dosyası ve proje ayarları editörde yaşar).
struct SceneInspectorInfo {
    std::string file;                    // proje köküne göreli sahne dosyası
    bool        isStartScene = false;
    bool        dirty = false;
    bool        editable = true;         // oynarken ayarlar salt okunur
    std::function<void()> makeStartScene;
    std::function<void()> addCamera;     // sahnede kamera yoksa önerilir
};

// ══════════════════════════════════════════════════════════════════════════════
//  InspectorPanel — Seçili nesnenin (ya da sahnenin) özellikleri
//
//  • Özellik ızgarası: etiket solda, alan sağda; her şey Türkçe
//  • Her bileşen ikonlu bir kart; sağdaki çöp kutusu kaldırır
//  • Görsel, ses ve font yol yazmadan seçilir (önizlemeli seçici,
//    Proje panelinden sürükle-bırak)
//  • "Bileşen ekle" aranabilir, kategorili bir liste açar
//  • Seçim yokken sahne ayarları (yerçekimi, müzik, başlangıç sahnesi)
//  • Prefab örneğinde kaynak bilgisi; içerik salt okunur (prefab açılarak düzenlenir)
//  • Birden çok nesne seçiliyken ortak alanlar (C2.1): dönüşüm ve hepsinde olan
//    bileşenlerin yansıma alanları; farklı değerler "—", değişiklik hepsine yazılır
// ══════════════════════════════════════════════════════════════════════════════
class InspectorPanel {
public:
    void draw(Scene* scene, entt::entity& selected,
              const SceneInspectorInfo* sceneInfo = nullptr, const Selection* selection = nullptr);

    // Prefab örneği kartının eylemleri (editör bağlar).
    std::function<void(const std::string&)> onOpenPrefab;   // kaynak (projeye göreli)
    std::function<void(entt::entity)>       onUnpackPrefab;
    // Metin dosyasını (ör. .shader) editörün kod panelinde aç.
    std::function<void(const std::string&)> onOpenText;
    std::function<void()> onOpenAnimation;   // Animasyon panelini aç
    bool view3D = false;                     // Sahne 3D görünümde: dönüşüm 3 eksenli
    bool playing = false;                    // oyun oynuyor (önizleme denetimleri gizlenir)
    // Oyun dışında klibi ilerletilen (önizlenen) model animasyonu; editör her
    // kare Animation3D::refresh'e verir. Yoksa entt::null.
    entt::entity animation3DPreview = entt::null;
    std::function<void()> onOpenAnimationTree;   // Durum Makinesi panelini aç
    std::function<void(entt::entity)> onOpenSlicer;   // sprite sayfası dilimleyici
    std::function<void()> onEditLayers;      // Ayarlar > Fizik katmanları
    std::function<void()> onNewScript;       // seçili nesneye yeni script yaz
    std::function<void(const std::string&)> onOpenScript;   // kayıtlı adın kaynak dosyası
    // Başlıktaki ⋯ menüsünün nesne eylemleri (çoğalt, prefab, sil; editör bağlar).
    std::function<void()> onEntityMenu;

    // Projenin çarpışma katmanı adları (Ayarlar > Fizik katmanları).
    void setLayerNames(const PhysicsLayerSettings& layers) { m_layers = layers; }
    // "Bileşen ekle" menüsünü bir sonraki çizimde açar (görsel doğrulama kancası).
    // filter: menü bu arama metniyle açılır (görsel doğrulama kancası).
    // Seçili nesnenin Shader Materyali kartında hazır efekt galerisini açar (görsel doğrulama).
    void openShaderGallery() { m_requestShaderGallery = true; }
    void openAddComponentMenu(const char* filter = nullptr) {
        m_openAddMenu = true;
        m_openAddFilter = filter ? filter : "";
    }

private:
    bool m_requestShaderGallery = false;
    void drawScriptProperties(NativeScriptComponent& ns);
    void drawMulti(Scene& scene, entt::entity primary, const std::vector<entt::entity>& items);
    void drawScene(Scene& scene, const SceneInspectorInfo* info);
    // Seçilecek nesneyi döndürür (ikinci script için kurulan çocuk) ya da null.
    entt::entity drawAddComponent(Scene& scene, entt::entity e);

    char m_addFilter[64] = "";
    bool m_openAddMenu = false;
    bool m_addFromHeader = false;      // liste başlıktaki + düğmesinin altında açılır
    ImVec2 m_addAnchor{};
    std::string m_openAddFilter;
    char m_newGroup[64] = "";
    PhysicsLayerSettings m_layers;
};

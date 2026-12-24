#pragma once
#include <entt/entt.hpp>
#include <cstdint>
#include <string>
#include <type_traits>
#include <memory>
#include <functional>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "Scene/Components/Components.h"
#include "Renderer/RenderSettings.h"   // EnvironmentSettings (görüntü ortamı)
#include "Scene/EventBus.h"
#include "Scene/SystemPipeline.h"
#include "Scene/SceneService.h"
#include "Scene/RenderChanges.h"
#include "Scene/Timers.h"
#include "Scene/TweenManager.h"

class Entity;
class PhysicsWorld;
class PhysicsWorld3D;
namespace Navigation { class Grid; }
struct CollisionInfo;

// ══════════════════════════════════════════════════════════════════════════════
//  SceneSettings — Sahneye ait çalışma zamanı ayarları
//
//  Sahne dosyasına ("settings") yazılır. Editörün Oynat modu ve dışa aktarılan
//  oyun sahneyi AYNI değerlerle çalıştırır; ayar editörde değil sahnededir.
// ══════════════════════════════════════════════════════════════════════════════
// ── Yol bulma ızgarası (Systems/Navigation) ──────────────────────────────
struct NavigationSettings {
    float cellSize = 16.f;      // px; küçük hücre daha hassas ama daha yavaş
    float agentRadius = 12.f;   // px; engellerden bu kadar uzak durulur
    bool  diagonal = true;      // çapraz yürüyüş (köşe kesmeden)
    bool operator==(const NavigationSettings& o) const {
        return cellSize == o.cellSize && agentRadius == o.agentRadius && diagonal == o.diagonal;
    }
    bool operator!=(const NavigationSettings& o) const { return !(*this == o); }
};

// ── Fizik temas olayları (scene.events()) ────────────────────────────────
// Katı temas başladı/bitti ya da bir Tetik alanına girildi/çıkıldı. Script'te
// onCollision / onCollisionEnd bunları bu nesneye süzer.
struct CollisionStarted { entt::entity a; entt::entity b; };
struct CollisionEnded   { entt::entity a; entt::entity b; };

struct SceneSettings {
    glm::vec2   gravity = { 0.f, -800.f };  // px/s² (25 m/s² × 32 px/m)
    glm::vec3   gravity3D = { 0.f, -9.81f, 0.f };   // m/s² (3D fizik)
    std::string music;                     // boş → sahne açılınca müzik susar
    float       musicVolume = 0.5f;        // 0..1
    EnvironmentSettings environment;
    Environment3DSettings environment3D;   // gökyüzü, ortam ışığı, sis, gölge (3D içerik varsa)
    NavigationSettings  navigation;
    // Üst katman: yığına üstüne açılınca altındaki sahne de (donuk) görünür;
    // duraklatma menüsü, envanter. Arka planı ve ekran efektleri çizilmez,
    // ekranı alttaki sahne temizler.
    bool overlay = false;
    // Y sıralı çizim katmanları (bit = katman 0..15): bu katmanlarda alttaki
    // (y'si küçük) nesne öndedir — kuşbakışı oyunlarda karakter ağacın önünden
    // ve arkasından geçer. Sprite'ın sortOffset'i sıralama noktasını kaydırır.
    std::uint16_t ySortLayers = 0;

    bool operator==(const SceneSettings& o) const {
        return gravity == o.gravity && gravity3D == o.gravity3D && music == o.music && musicVolume == o.musicVolume &&
               environment == o.environment && environment3D == o.environment3D &&
               navigation == o.navigation && overlay == o.overlay &&
               ySortLayers == o.ySortLayers;
    }
};

// ══════════════════════════════════════════════════════════════════════════════
//  Scene
//  Entity'lerin + opsiyonel bir PhysicsWorld'ün yaşadığı ortam.
//
//  Sahne yaşam döngüsü:
//    1) Entity'leri oluştur (createEntity, component ekle)
//    2) enablePhysics() çağır — RigidBody'leri Box2D'ye aktarır
//    3) setCollisionHandler() ile çarpışma callback'lerini kaydet
//    4) onUpdate() her frame çağrılır
//
//  JSON yüklerken:
//    1) SceneSerializer::deserialize entity'leri yükler
//       (RigidBody, Collider, Script ismi dahil — her şey JSON'dan gelir)
//    2) Scene::enablePhysics() ile fizik aktif edilir
//    3) Scene::setCollisionHandler() ile callback'ler bağlanır (önceden kaydedilmişse
//       aynı handler LoadedScene'de de kullanılır)
// ══════════════════════════════════════════════════════════════════════════════

class Scene {
public:
    explicit Scene(std::string name = "New Scene");
    virtual ~Scene();

    // Entity
    Entity createEntity(const std::string& name = "Entity");
    // parent'ın çocuğu olarak oluşturur; yerel (0,0) ebeveynin konumudur.
    // Ağaç işlemleri (ebeveyn değiştirme, dünya konumu): Scene/Hierarchy.h
    Entity createChild(entt::entity parent, const std::string& name = "Entity");
    // Nesneyi bütün çocuklarıyla birlikte HEMEN yok eder.
    void   destroyEntity(Entity entity);
    // Kare sonunda yok eder (Godot queue_free): bu karenin geri kalanında
    // nesne hâlâ geçerlidir. Script'ler kendini ya da başkasını silerken bunu
    // kullanır; döngünün ortasında silmenin bütün tehlikelerini önler.
    void   queueDestroy(entt::entity e);
    bool   isQueuedForDestroy(entt::entity e) const;

    // Güncelleme: boru hattındaki sistemleri sırayla çalıştırır.
    virtual void onUpdate(float dt);

    // ── Sistemler (Faz B6) ─────────────────────────────────────────────
    // Sahnenin kare başına çalıştırdığı sistemler. Sahne onları tanımaz;
    // varsayılan sırayı üst katman kurar (Runtime/DefaultSystems). Kurucu,
    // setDefaultSystems ile verilmiş kurulumu uygular.
    SystemPipeline&       systems()       { return m_systems; }
    const SystemPipeline& systems() const { return m_systems; }
    using SystemInstaller = void (*)(Scene&);
    static void setDefaultSystems(SystemInstaller installer);
    // Script örneğini yıkan işlev (Gameplay kurar: onDestroy, hot reload
    // modülü). Sahne bileşen silinirken ve nesne yok edilirken bunu çağırır.
    using ScriptInstanceDestroyer = void (*)(NativeScriptComponent&);
    static void setScriptInstanceDestroyer(ScriptInstanceDestroyer destroyer);

    // Sistem adımları (boru hattındaki sistemler çağırır).
    // Kamera takibi/sınırları/sarsıntısı — CameraComponent ve Camera3DComponent
    // alanlarına göre.
    void updateCameras(float dt);
    void updateCameras3D(float dt);
    // queueDestroy ile istenenleri yok eder (kare sonu).
    void flushDestroyQueue();

    // ── Yığında örtülme ────────────────────────────────────────────────
    // SceneManager üstüne sahne itilince true, üstteki kalkınca false verir.
    // Örtülen sahne güncellenmez; o an çalan AudioSource'ları da bekler ve
    // sahne yeniden açılınca kaldıkları yerden sürer (kanca: setCoverHandler,
    // Runtime kurar). Müzik globaldir, değişmez.
    void setCovered(bool covered);
    using CoverHandler = void (*)(Scene&, bool covered);
    static void setCoverHandler(CoverHandler handler);
    // Kök nesnenin çizimdeki konumu (fizik interpolasyonu, C1.2). Kamera takibi
    // bunu izler; yoksa ya da false dönerse dönüşümdeki konum kullanılır.
    using RenderPoseProvider = bool (*)(Scene&, entt::entity, glm::vec2& out);
    static void setRenderPoseProvider(RenderPoseProvider provider);
    // 3D fizik gövdesinin çizimdeki (interpolasyonlu) konumu; 3D kamera takibi.
    using RenderPoseProvider3D = bool (*)(Scene&, entt::entity, glm::vec3& out);
    static void setRenderPoseProvider3D(RenderPoseProvider3D provider);
    bool isCovered() const { return m_covered; }

    // ── Etkinlik, görünürlük, duraklatma (C1.1) ────────────────────────
    // Oyunun kendi duraklatması (Godot SceneTree.paused): fizik adımı durur,
    // "Duraklatılabilir" nesneler donar; "Her zaman" ve "Yalnız duraklatılınca"
    // işleme modundakiler (duraklatma menüsü) çalışır. Arayüz girdisi sürer.
    void setPaused(bool paused) { m_paused = paused; }
    bool isPaused() const { return m_paused; }
    // EntityStateComponent'lerden ve duraklatmadan DisabledTag / HiddenTag /
    // FrozenTag'i yeniden kurar. Sahne kare başında ve çizim öncesi çağırır;
    // durumu olan nesne yoksa hemen döner.
    void refreshEntityStates();
    // Nesnenin kendi bayrakları (bileşen yoksa varsayılanlar). Ayarlayıcılar
    // bileşeni gerekince ekler, varsayılana dönünce kaldırır ve etiketleri
    // hemen tazeler (aynı karedeki sonraki sistemler görür).
    void setEnabled(entt::entity e, bool enabled);
    void setVisible(entt::entity e, bool visible);
    void setProcessMode(entt::entity e, ProcessMode mode);
    // Ağaçta etkin / görünür mü (kendisi ve bütün ataları).
    bool isEnabledInTree(entt::entity e) const;
    bool isVisibleInTree(entt::entity e) const;
    // Nesne bu karede işler mi (kapalı ya da donuk değil).
    bool isProcessing(entt::entity e) const {
        return m_registry.valid(e) && !m_registry.any_of<DisabledTag, FrozenTag>(e);
    }

    // Testler için: onUpdate her sistem adımının adını (çağrı sırasıyla) bu
    // listeye ekler. nullptr kapatır. Mimari değişiklikleri sırayı korumalı.
    void setSystemTrace(std::vector<std::string>* out) { m_systemTrace = out; }

    // Erişim
    entt::registry& getRegistry() { return m_registry; }
    const std::string& getName() const { return m_name; }
    void setName(const std::string& n) { m_name = n; }   // v3: yüklemede geri al
    // Süreç boyunca tekil, hiç yeniden kullanılmayan kimlik (1'den artar).
    // Adres anahtar olamaz: silinen sahnenin yerine kurulan yeni sahne aynı
    // adresi alabilir (çizicinin görüş başına durumu: göz uyumu, TAA geçmişi).
    std::uint64_t serial() const { return m_serial; }
    entt::entity       getPrimaryCamera() const;
    // Birincil 3D kamera (Camera3DComponent::primary; kapalı nesne sayılmaz).
    entt::entity       getPrimaryCamera3D() const;
    // Sahne çizilebilir mi: 2D ya da 3D birincil kamera var.
    bool               hasCamera() const {
        return getPrimaryCamera() != entt::null || getPrimaryCamera3D() != entt::null;
    }

    // Tag ile entity bul (birden fazlaysa ilkini döndürür)
    entt::entity findByTag(const std::string& tag) const;
    // Aynı ada sahip TÜM entity'ler ("Coin", "Enemy" ...).
    std::vector<Entity> findAllByTag(const std::string& tag);

    // ── Gruplar (Godot node groups) ────────────────────────────────────
    // Tag tek bir isimdir; grup ise bir entity'nin ait olabileceği çoklu,
    // sorgulanabilir kümedir. Oyun kodu tek tek nesne aramak yerine anlamlı
    // kümelerle çalışır: "enemy", "pickup", "solid", "checkpoint" ...
    void addToGroup(entt::entity e, const std::string& group);
    void removeFromGroup(entt::entity e, const std::string& group);
    bool isInGroup(entt::entity e, const std::string& group) const;
    std::vector<Entity> findAllInGroup(const std::string& group);
    Entity findFirstInGroup(const std::string& group);
    // Gruptaki her entity için çağır (silme güvenli: önce liste toplanır).
    void forEachInGroup(const std::string& group,
                        const std::function<void(Entity)>& fn);

    // Ad ya da grup adıyla arar — kamera takibi gibi "hangisi olursa" durumları
    // için tek çağrı yeter.
    entt::entity findByTagOrGroup(const std::string& name) const;

    // ── Sahne servisleri ───────────────────────────────────────────────
    // Üçü de sahneye aittir: oyun duraklayınca donar, sahne değişince silinir.
    TimerManager& timers() { return m_timers; }
    TweenManager& tweens() { return m_tweens; }
    EventBus&     events() { return m_events; }

    // Sahne ayarları (yerçekimi, müzik) — sahne dosyasıyla birlikte saklanır.
    SceneSettings&       settings()       { return m_settings; }
    const SceneSettings& settings() const { return m_settings; }

    // Kısayollar — en sık kullanılan üç çağrı.
    //   after(2.f, [&]{ ... });            // 2 saniye sonra bir kez
    //   every(0.5f, [&]{ ... });           // her yarım saniyede
    //   tween(e).moveBy({0,40}, 0.3f);     // özellik animasyonu
    TimerHandle after(float seconds, std::function<void()> fn,
                      entt::entity owner = entt::null) {
        return m_timers.after(seconds, std::move(fn), owner);
    }
    TimerHandle every(float seconds, std::function<void()> fn,
                      entt::entity owner = entt::null) {
        return m_timers.every(seconds, std::move(fn), owner);
    }
    void cancelTimer(TimerHandle handle) { m_timers.cancel(handle); }
    TweenManager::Builder tween(entt::entity e) { return m_tweens.on(e); }

    // Birincil kamerayı sarsar (hasar/patlama geri bildirimi). 2D: piksel,
    // 3D: metre genlik.
    void shakeCamera(float strength, float duration);
    void shakeCamera3D(float strength, float duration);

    // Render bildirimli hızlı yol isteğe bağlıdır. Varsayılan Compatibility,
    // bileşenlere doğrudan yazan eski kodu değer karşılaştırmasıyla izler.
    bool setRenderUpdateMode(entt::entity entity,RenderUpdateMode mode) {
        return RenderChanges::setMode(m_registry,entity,mode);
    }
    void markRenderDirty(entt::entity entity,RenderDirty flags=RenderDirty::All) {
        RenderChanges::mark(m_registry,entity,flags);
    }
    auto editTransform(entt::entity entity) {
        return RenderChanges::Edit<TransformComponent>(m_registry,entity,RenderDirty::Transform);
    }
    auto editSprite(entt::entity entity) {
        return RenderChanges::Edit<SpriteComponent>(m_registry,entity,RenderDirty::All);
    }

    // ── Servisler (Faz B7) ─────────────────────────────────────────────
    // Sahnenin sahip olduğu, üst katmanların kurduğu nesneler (fizik dünyası,
    // yol bulma durumu…); türe göre bir tane. Kayıt defterinden önce, eklenme
    // sırasının tersiyle kapanır. setService aynı türden eskisinin yerini alır.
    template <typename T> T* findService() const {
        for (const ServiceSlot& slot : m_services)
            if (slot.type == std::type_index(typeid(T))) return static_cast<T*>(slot.service.get());
        return nullptr;
    }
    template <typename T> T& setService(std::unique_ptr<T> service) {
        T& ref = *service;
        for (ServiceSlot& slot : m_services)
            if (slot.type == std::type_index(typeid(T))) {
                slot.service = std::move(service);   // eskisi burada kapanır
                return ref;
            }
        m_services.push_back({ std::type_index(typeid(T)), std::move(service) });
        return ref;
    }
    // Sahnenin saati: onUpdate'lerde geçen toplam süre (saniye).
    double time() const { return m_time; }

    // ── Fizik ──────────────────────────────────────────────────────────
    // Fizik dünyası sahnenin servisidir (Physics katmanı kurar; bu üyeler
    // Physics/PhysicsWorld.cpp'de tanımlıdır, sahne fiziği tanımaz).
    void enablePhysics(const glm::vec2& gravity = { 0.f, -600.f });
    PhysicsWorld* getPhysicsWorld() const;

    // Yol bulma ızgarası: ilk istekte sahnenin engellerinden kurulur. Statik
    // fizik engelleri değişince (kapı silindi, duvar taşındı) kendiliğinden
    // yenilenir; fiziksiz sahnede tilemap hücreleri değişince ya da hemen
    // yenilensin istenince invalidateNavigation() çağrılır.
    const Navigation::Grid& navigation();
    void invalidateNavigation() { m_navigationDirty = true; }
    // Kurulmuş ve güncel ızgara (F1 görünümü için; kurmaz). Yoksa nullptr.
    // (Systems/Navigation.cpp'de tanımlı: ızgara sahnenin servisidir.)
    const Navigation::Grid* builtNavigation() const;
    bool hasPhysics() const { return getPhysicsWorld() != nullptr; }

    // ── 3D fizik ───────────────────────────────────────────────────────
    // 3D fizik dünyası da sahnenin servisidir (Physics/PhysicsWorld3D.cpp'de
    // tanımlı). Oyun sahnesinde 3D fizik bileşeni varsa kendiliğinden kurulur.
    void enablePhysics3D(const glm::vec3& gravity = { 0.f, -9.81f, 0.f });
    PhysicsWorld3D* getPhysicsWorld3D() const;
    // 3D temaslar 2D ile aynı yoldan yayınlanır: sahnenin handler'ı,
    // CollisionStarted/CollisionEnded olayı, iki nesnenin dinleyicileri.
    void reportContact3D(entt::entity a, entt::entity b, bool began);

    // ── Collision handler (rebind edilebilir) ──────────────────────────
    // Bu callback'ler sahne tarafından hatırlanır. enablePhysics'ten sonra
    // tekrar setCollisionHandler çağırmak yeterli — yüklenen sahneler de
    // aynı handler'ı kullanır.
    using CollisionHandler = std::function<void(Scene&, const CollisionInfo&)>;
    void setOnCollisionBegin(CollisionHandler h);
    void setOnCollisionEnd(CollisionHandler h);
    // Temasları CollisionStarted / CollisionEnded olayı olarak yayınlar
    // (Script::onCollision açar; kimse dinlemiyorsa fizik olay okumaz).
    void enableCollisionEvents();

    // Bir nesnenin temaslarını dinler (Script::onCollision bunu kullanır).
    // Temas yalnız o nesnenin dinleyicilerine gider: 300 düşman dinlese de
    // her temas yalnız iki nesneye bakar. began=false → temas bitişi.
    // Dönen kimlikle unlistenCollisions kaldırır.
    using EntityCollisionFn = std::function<void(entt::entity other)>;
    std::uint64_t listenCollisions(entt::entity self, bool began, EntityCollisionFn fn);
    void          unlistenCollisions(std::uint64_t id);

    template<typename... Components, typename Func>
    void forEach(Func fn) {
        m_registry.view<Components...>().each(fn);
    }

protected:
    void bindCollisionDispatch();
    void dispatchCollision(entt::entity self, entt::entity other, bool began);
    void dropCollisionListeners(entt::entity self);

    std::string    m_name;
    std::uint64_t  m_serial = 0;
    entt::registry m_registry;
    // Servisler m_registry'den SONRA bildirilir: önce onlar kapanır (fizik
    // dünyası kapanırken kayıt defterinin görünümlerini gezer).
    struct ServiceSlot {
        std::type_index               type;
        std::unique_ptr<SceneService> service;
    };
    std::vector<ServiceSlot> m_services;
    bool   m_navigationDirty = true;   // statik engeller değişti: ızgara yeniden kurulsun
    double m_time = 0.0;               // sahnenin saati (time())

    TimerManager m_timers;
    TweenManager m_tweens;
    EventBus     m_events;
    SceneSettings m_settings;

    CollisionHandler m_onBegin;
    CollisionHandler m_onEnd;
    bool m_collisionEvents = false;

    std::vector<entt::entity> m_destroyQueue;   // queueDestroy: kare sonunda (sırayla)
    std::unordered_set<entt::entity> m_destroySet;   // isQueuedForDestroy: O(1)
    bool m_covered = false;
    bool m_paused = false;
    std::vector<std::string>* m_systemTrace = nullptr;
    SystemPipeline m_systems;
    bool m_systemsInstalled = false;

    // Nesne başına çarpışma dinleyicileri (listenCollisions).
    struct CollisionListener {
        std::uint64_t id = 0;
        bool began = true;
        bool alive = true;
        std::shared_ptr<EntityCollisionFn> fn;   // çağrı sırasında liste büyüse de güvende
    };
    std::unordered_map<entt::entity, std::vector<CollisionListener>> m_collisionListeners;
    std::unordered_map<std::uint64_t, entt::entity> m_collisionListenerOwner;
    std::uint64_t m_nextCollisionListener = 0;
    int  m_collisionDispatchDepth = 0;
    bool m_collisionListenersDirty = false;

    friend class Entity;
};

// ══════════════════════════════════════════════════════════════════════════════
//  Entity (ince sarmalayıcı)
// ══════════════════════════════════════════════════════════════════════════════
class Entity {
public:
    Entity() = default;
    Entity(entt::entity handle, Scene* scene) : m_handle(handle), m_scene(scene) {}

    template<typename T, typename... Args>
    T& addComponent(Args&&... args) {
        return m_scene->m_registry.emplace<T>(m_handle, std::forward<Args>(args)...);
    }

    template<typename T>
    T& getComponent() {
        if constexpr(std::is_same_v<T,TransformComponent>) m_scene->markRenderDirty(m_handle,RenderDirty::Transform);
        if constexpr(std::is_same_v<T,SpriteComponent>) m_scene->markRenderDirty(m_handle);
        return m_scene->m_registry.get<T>(m_handle);
    }

    template<typename T>
    bool hasComponent() const {
        return m_scene->m_registry.all_of<T>(m_handle);
    }

    template<typename T>
    void removeComponent() {
        m_scene->m_registry.remove<T>(m_handle);
    }

    bool isValid() const {
        return m_scene && m_scene->m_registry.valid(m_handle);
    }

    entt::entity getHandle() const { return m_handle; }
    operator bool() const { return isValid(); }
    bool operator==(const Entity& other) const { return m_handle == other.m_handle; }

private:
    entt::entity m_handle = entt::null;
    Scene* m_scene = nullptr;
};
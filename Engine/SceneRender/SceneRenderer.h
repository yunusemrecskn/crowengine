#pragma once
#include <glm/glm.hpp>
#include "Renderer/RenderMetrics.h"
#include "Renderer3D/Renderer3D.h"

class Scene;

// ══════════════════════════════════════════════════════════════════════════════
//  SceneRenderer — Bir sahnenin tek karelik çizimi
//
//  Kamera VP'si → görüş AABB'si → sprite culling → katman kovaları → her
//  katmanda tilemap, sprite ve parçacıklar → dünya içi metin → (F1) debug.
//
//  Eskiden Application::renderSceneTo'nun gövdesiydi. Ayrı bir birim olması
//  pencere/uygulama olmadan (ör. CrowEngineRenderBench) aynı yolun ölçülmesini
//  sağlar; Application::renderSceneTo artık buna ince bir sarmalayıcıdır.
//
//  Renderer2D başlatılmış ve bir render hedefi bağlı olmalıdır. Fonksiyon kendi
//  beginScene/endScene çiftini açar ve kapatır.
// ══════════════════════════════════════════════════════════════════════════════
class SceneRenderer {
public:
    struct Options {
        // nullptr → sahnenin primary kamerası kullanılır (yoksa çizim yapılmaz).
        const glm::mat4* overrideViewProj = nullptr;
        // Fizik collider'larını ve hızlarını çiz (F1 debug görünümü).
        bool drawColliders = false;
        // != nullptr ise bu karede cull edilen sprite + tilemap hücresi sayısı
        // üstüne EKLENİR (sıfırlamak çağıranın işidir).
        int* culledOut = nullptr;
        // Sahnenin ortam efektleri (parlama, renk ayarı, vinyet) uygulansın mı.
        // Açıksa ve sahnede efekt varsa sahne arka plan rengiyle temizlenmiş
        // HDR bir ara hedefe çizilir; sonuç bağlı hedefin TAMAMINI örter.
        bool postProcess = true;
        // Üst katman sahne (SceneSettings::overlay): alttaki sahnenin üstüne
        // çizilir; ekranı silen ara hedef (ekran efektleri, ekran okuyan
        // materyal) kullanılmaz.
        bool overlay = false;
        // > 0: kamera piksel ızgarasına oturur (bir ekran pikselinin dünya birimi, 1× yakınlıkta).
        float pixelSnap = 0.f;
        // Parallax kaydırması uygulansın mı (editörün düzenleme görünümünde
        // kapalı: nesneler yazıldıkları yerde görünür).
        bool applyParallax = true;
        // Kullanıcı shader'larının TIME değeri; < 0 → ShaderLibrary saati.
        // (Testler ve ölçümler sabit verir: her backend'de aynı kare.)
        float shaderTime = -1.f;
        // Arayüz (UI) çizilsin mi (alt görüntülerde ayarlanır).
        bool drawUI = true;
        // Sahnenin alt görüntüleri önce kendi dokularına çizilsin mi (alt
        // görüntünün kendi çiziminde kapalı: iç içe çizim olmaz).
        bool subViewports = true;
        RenderMetrics* metrics = nullptr;
        // ── 3D ──────────────────────────────────────────────────────────
        // 3D dünya çizilsin mi (editörün 2D görünümünde kapalı). Yeri sahnenin
        // 3D ortamındaki katmandır (Environment3DSettings::layer).
        bool draw3D = true;
        // 2D dünya, tuval katmanları, HUD ve arayüz çizilsin mi (editörün 3D
        // görünümünde kapalı).
        bool draw2D = true;
        // 3D çizim ayarları (editör kamerası, ızgara ve gizmo çizgileri);
        // nullptr: sahnenin birincil 3D kamerası.
        const Renderer3D::Options* world3D = nullptr;
    };

    // Çizim yapıldıysa true (2D ya da 3D kamera yoksa false). Sahnede yalnız
    // 3D kamera varsa 2D katmanı kameranın (0,0)'da durduğu varsayılan
    // görüntüyle çizilir. Ekrana sabit
    // metinler (TextComponent::screenSpace) width × height hedefine göre
    // sahnenin üstüne çizilir.
    static bool render(Scene& scene, int width, int height, const Options& options);

    // Sahnenin ana kamerasının görüntü-izdüşüm matrisi (sarsıntı dahil) —
    // çizimle aynı hesap. Kamera yoksa false.
    // pixelSnap > 0: kamera konumu bu adımın (1× yakınlıkta bir ekran
    // pikselinin dünya birimi) ızgarasına yuvarlanır (ekran ölçekleme, C1.6).
    static bool cameraViewProjection(Scene& scene, float width, float height, glm::mat4& out,
                                     float pixelSnap = 0.f);

    // Sahne geçişinin kararma perdesi: hedefin tamamını alpha opaklıkta siyahla
    // örter (SceneManager::transitionAlpha). alpha <= 0 ise hiçbir şey yapmaz.
    static void drawFadeOverlay(float alpha);
};

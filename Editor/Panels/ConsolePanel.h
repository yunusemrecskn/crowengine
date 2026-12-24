#pragma once
#include "Core/Log.h"
#include <deque>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>
#include <string>

// ══════════════════════════════════════════════════════════════════════════════
//  ConsolePanel — Motor loglarını editör içinde gösteren konsol
//
//  Log::setSink kancasıyla TÜM LOG_INFO/WARN/ERROR çağrılarını yakalar:
//  texture yükleme, sahne kaydetme, fizik uyarıları... terminale bakmadan
//  editörden takip edilir.
//  Başlık: seviye sayaçları (tıkla: göster/gizle) · ara · ⋯ (temizle, ayarlar).
//  Satırlar: uyarı/hata solda renkli şerit, art arda aynı satır tek satırda
//  "×N" olur, yeni satır bir an parlar. Liste en alttaysa yeni satırları
//  izler; yukarı kaydırılmışsa altta "yeni satır" hapı çıkar.
// ══════════════════════════════════════════════════════════════════════════════
class ConsolePanel {
public:
    void attach();                      // sink'i bağla (onInit'te BİR KEZ)
    void detach();                      // sink'i çöz (onShutdown)
    void draw(bool* open = nullptr);
    void clear();

    // Satır bir dosya konumu mu ("Scripts/Oyuncu.cpp:12:5: error: ...")?
    // open=true ise orayı açar. Konumlu satırlar tıklanabilir olur.
    std::function<bool(const std::string& message, bool open)> onLocation;

public:
    // Diğer iş parçacıklarından biriken satırları panele aktarır (her kare).
    void drainPending();

private:
    struct Entry {
        Log::Level  lvl;
        std::string msg;
        unsigned    timeMs;             // SDL_GetTicks anı (son tekrarın)
        int         repeat = 1;         // art arda aynı satır kaç kez geldi
    };

    void add(Log::Level lvl, const std::string& msg);

    std::deque<Entry> m_items;
    // Başka iş parçacıklarından gelen satırlar (derleme, dışa aktarma, fizik):
    // kilitle kuyruğa girer, panel çizilirken ana iş parçacığında eklenir.
    std::mutex m_pendingMutex;
    std::vector<std::pair<Log::Level, std::string>> m_pending;

    int  m_counts[3] = { 0, 0, 0 };     // Info / Warn / Error
    bool m_show[3]   = { true, true, true };
    bool m_autoScroll = true;
    bool m_collapse = true;             // art arda aynı satırları birleştir
    bool m_atBottom = true;             // liste en altta mı (geçen kare)
    bool m_jumpToBottom = false;
    int  m_unseen = 0;                  // yukarıdayken gelen satırlar
    char m_filter[128] = "";

    static constexpr size_t MAX_ITEMS = 2000;
};

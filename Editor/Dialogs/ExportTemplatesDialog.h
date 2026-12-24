#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

// ══════════════════════════════════════════════════════════════════════════════
//  ExportTemplatesDialog — "Dışa Aktarma Şablonları" penceresi
//
//  Platform başına bir satır: şablonun durumu (kurulumla geldi / kuruldu /
//  yok), yeri ve o duruma uyan eylemler: yayın sayfasından indir, zip'ten
//  kur, kaldır; bu bilgisayarın şablonunu başka bilgisayara götürmek için
//  zip'e yaz. Uzun işler (indirme, 30 MB'lık zip) arka planda çalışır.
//  Dışa aktarma penceresinin içinden açılır (iç içe modal).
// ══════════════════════════════════════════════════════════════════════════════
class ExportTemplatesDialog {
public:
    ~ExportTemplatesDialog();

    void open() { m_openRequest = true; }
    // Açık bir popup'ın içinden her kare çağrılır.
    void draw();
    // Önceki karede açıktı (üstteki pencere Esc'yi ona bırakır).
    bool visible() const { return m_visible || m_openRequest; }
    bool busy() const { return m_job && !m_job->done.load(); }
    // Biten işin özeti (editörün durum satırı için); yoksa boş.
    std::string takeStatus();

private:
    using Progress = std::function<void(const std::string&)>;
    using Work = std::function<bool(std::string& message, std::string& error, const Progress& progress)>;
    struct Job {
        std::thread       thread;
        std::atomic<bool> done{ false };
        std::mutex        mutex;
        std::string       progress;
        bool              ok = false;
        std::string       message, error;
    };
    void start(Work work);

    bool m_openRequest = false;
    bool m_visible = false;
    std::unique_ptr<Job> m_job;
    std::string m_message;   // son başarılı işin satırı
    std::string m_error;     // son hatanın satırı
    std::string m_status;    // takeStatus için
};

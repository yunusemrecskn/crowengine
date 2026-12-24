#include "Core/BackgroundTasks.h"
#include "Core/Log.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace BackgroundTasks {
namespace {

struct Job {
    TaskId                id = 0;
    std::function<void()> work;
    std::function<void()> done;
};

// Durum yalnız bu dosyada (başlıklarda değişebilir statik yok).
struct Pool {
    std::mutex              mutex;
    std::condition_variable wake;   // işçiler: yeni iş / kapanış
    std::condition_variable idle;   // waitIdle: kuyruk ve çalışanlar bitti
    std::deque<Job>         queue;
    std::vector<std::function<void()>> finished;   // ana iş parçacığında çağrılacaklar
    std::vector<std::thread> threads;
    int                      running = 0;
    bool                     stop = false;
    TaskId                   nextId = 0;

    void stopWorkers(bool restartable) {
        std::deque<Job> discarded;
        std::vector<std::function<void()>> callbacks;
        std::vector<std::thread> workers;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (stop) return;
            stop = true;
            discarded.swap(queue);
            callbacks.swap(finished);
            workers.swap(threads);
        }
        wake.notify_all();
        idle.notify_all();
        // Yakalanan son nesnenin yıkıcısı run() çağırabilir. Kilit serbest
        // ve stop hâlâ true iken yok et, yeni işçi başlatılmasın.
        discarded.clear();
        callbacks.clear();
        for (std::thread& t : workers)
            if (t.joinable()) t.join();
        if (restartable) {
            std::lock_guard<std::mutex> lock(mutex);
            stop = false;
        }
    }

    ~Pool() { stopWorkers(false); }
};

Pool& pool() {
    static Pool p;
    return p;
}

int configuredThreads() {
    if (const char* v = std::getenv("CROWENGINE_BACKGROUND_THREADS")) {
        const int n = std::atoi(v);
        if (n >= 1) return std::min(n, 8);
    }
    return 2;
}

void workerLoop() {
    Pool& p = pool();
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(p.mutex);
            p.wake.wait(lock, [&] { return p.stop || !p.queue.empty(); });
            if (p.stop && p.queue.empty()) return;
            job = std::move(p.queue.front());
            p.queue.pop_front();
            ++p.running;
        }
        bool ok = true;
        try {
            if (job.work) job.work();
        } catch (const std::exception& ex) {
            ok = false;
            LOG_ERROR("Arka plan işi hata verdi: " << ex.what());
        } catch (...) {
            ok = false;
            LOG_ERROR("Arka plan işi hata verdi (bilinmeyen istisna)");
        }
        {
            std::lock_guard<std::mutex> lock(p.mutex);
            if (ok && job.done && !p.stop) p.finished.push_back(std::move(job.done));
            --p.running;
            if (p.queue.empty() && p.running == 0) p.idle.notify_all();
        }
    }
}

// Kilit tutulurken çağrılır.
void ensureThreads(Pool& p) {
    if (!p.threads.empty()) return;
    p.stop = false;
    const int n = configuredThreads();
    for (int i = 0; i < n; ++i) p.threads.emplace_back(workerLoop);
}

} // namespace

TaskId run(std::function<void()> work, std::function<void()> done) {
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    // A running worker may try to enqueue more work while shutdown joins it.
    // Restarting the pool here would reset stop and keep the old workers alive.
    if (p.stop) return 0;
    ensureThreads(p);
    Job job;
    job.id = ++p.nextId;
    job.work = std::move(work);
    job.done = std::move(done);
    const TaskId id = job.id;
    p.queue.push_back(std::move(job));
    p.wake.notify_one();
    return id;
}

int pump(int maxCallbacks) {
    Pool& p = pool();
    std::vector<std::function<void()>> ready;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        if (p.finished.empty()) return 0;
        const std::size_t take = maxCallbacks < 0 ? p.finished.size()
                                                  : std::min(p.finished.size(), static_cast<std::size_t>(maxCallbacks));
        ready.assign(std::make_move_iterator(p.finished.begin()),
                     std::make_move_iterator(p.finished.begin() + static_cast<std::ptrdiff_t>(take)));
        p.finished.erase(p.finished.begin(), p.finished.begin() + static_cast<std::ptrdiff_t>(take));
    }
    // Kilit dışında: geri çağrı yeni iş kuyruğa koyabilir.
    for (auto& callback : ready) {
        try {
            callback();
        } catch (const std::exception& ex) {
            LOG_ERROR("Arka plan işinin geri çağrısı hata verdi: " << ex.what());
        } catch (...) {
            LOG_ERROR("Arka plan işinin geri çağrısı hata verdi (bilinmeyen istisna)");
        }
    }
    return static_cast<int>(ready.size());
}

std::size_t pending() {
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    return p.queue.size() + static_cast<std::size_t>(p.running) + p.finished.size();
}

bool waitIdle(double timeoutSeconds) {
    Pool& p = pool();
    std::unique_lock<std::mutex> lock(p.mutex);
    return p.idle.wait_for(lock, std::chrono::duration<double>(timeoutSeconds),
                           [&] { return p.queue.empty() && p.running == 0; });
}

int threadCount() {
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    return p.threads.empty() ? configuredThreads() : static_cast<int>(p.threads.size());
}

void shutdown() {
    pool().stopWorkers(true);
}

} // namespace BackgroundTasks

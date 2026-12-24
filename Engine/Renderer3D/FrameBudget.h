#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Renderer3D {

// GPU'yu beklemeden, yalnız tamamlanmış örneklerle karar verir. Dört boy
// hedef havuzuna sığar. Her görüşün kendi geçmişi vardır. Pencere sunumu,
// VSync, CPU ve yükleme süreleri ölçüme katılmaz.
class FrameBudget {
public:
    int update(int width, int height, int ceiling, int floor, int fps, std::uint64_t sample, float ms) {
        ceiling = std::clamp(ceiling, 50, 100);
        floor = std::clamp(floor, 50, ceiling);
        fps = fps > 0 ? std::clamp(fps, 30, 240) : 0;
        if (!fps || floor == ceiling) {
            *this = {};
            return ceiling;
        }
        if (width != m_width || height != m_height || ceiling != m_ceiling || floor != m_floor || fps != m_fps) {
            m_width = width;
            m_height = height;
            m_floor = floor;
            m_ceiling = ceiling;
            m_fps = fps;
            m_level = 0;
            m_lastSample = sample;
            settle();
        }
        if (sample <= m_lastSample) return percent();
        m_lastSample = sample;
        if (!std::isfinite(ms) || ms <= 0.f) return percent();
        if (m_warmup > 0) {
            --m_warmup;
            return percent();
        }

        // Anlık sıçrama ölçeği değiştirmez. Düşüş hızlı, toparlanma yavaş
        // ve bir sonraki basamağın tahmini piksel maliyeti kadar pay ister.
        const float budget = 1000.f / static_cast<float>(m_fps);
        const float cost = std::min(ms / budget, 2.f);
        m_average += 0.15f * (cost - m_average);
        const float next = static_cast<float>(percent(std::max(0, m_level - 1))) / percent();
        m_over = m_level < 3 && m_average > 1.02f && cost > 1.f ? m_over + 1 : 0;
        m_under = m_level > 0 && m_average * next * next < 0.94f && cost < 1.f ? m_under + 1 : 0;
        if (m_over >= 6 && m_level < 3) {
            ++m_level;
            settle();
        } else if (m_under >= 36 && m_level > 0) {
            --m_level;
            settle();
        }
        return percent();
    }

private:
    int percent(int level) const { return m_ceiling - ((m_ceiling - m_floor) * level + 1) / 3; }
    int percent() const { return percent(m_level); }
    void settle() {
        m_average = 1.f;
        m_warmup = 10;   // kuyruktaki eski boy ve yeni hedefin ilk kurulum maliyeti
        m_over = m_under = 0;
    }
    int m_width = 0, m_height = 0, m_floor = 0, m_ceiling = 0, m_fps = 0, m_level = 0;
    int m_warmup = 0, m_over = 0, m_under = 0;
    float m_average = 1.f;
    std::uint64_t m_lastSample = 0;
};

}  // namespace Renderer3D

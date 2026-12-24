#pragma once
#include <imgui.h>
#include "Editor/UI/EditorLang.h"
#include "Editor/UI/EditorWidgets.h"
#include "Renderer3D/Renderer3D.h"
#include "RHI/GraphicsDevice.h"
#include <array>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  ProfilerPanel — Kayan pencere performans grafikleri (header-only)
//
//  Son ~4 saniyenin (240 frame) frame süresi ve draw-call geçmişini çizer.
//  Anlık FPS sayısı yanıltır; TAKILMALAR (spike) ancak grafikte görünür —
//  jüri sunumunda "10.000 sprite'ta bile çizgi düz" demenin kanıtı budur.
// ══════════════════════════════════════════════════════════════════════════════
class ProfilerPanel {
public:
    static constexpr int N = 240;

    std::function<void(int)> onStressTest;
    std::function<void()> onClearStress;
    bool vsyncEnabled = true;

    // Benchmark düğmeleri edit sahnesini değiştirir. Editor host, Play gibi
    // güvenli olmayan durumlarda bu alanı false yaparak üç eylemi birlikte
    // kilitleyebilir; panel kullanıcıya nedenini kendi içinde açıklar.
    bool stressActionsEnabled = true;

    // sceneCpuMs: sahne çiziminin CPU süresi (Renderer2D::Stats::sceneCpuMs).
    // flushQuadFull / flushTextureFull: batch'in bu karede kaç kez quad
    // kapasitesi ya da 16 doku yuvası dolduğu için bölündüğü.
    void push(float frameMs, float drawCalls, float quads, float culled,
              float sceneCpuMs = 0.f, unsigned flushQuadFull = 0,
              unsigned flushTextureFull = 0) {
        m_frame[m_idx]  = frameMs;
        m_draws[m_idx]  = drawCalls;
        m_quads[m_idx]  = quads;
        m_culled[m_idx] = culled;
        m_sceneCpu[m_idx] = sceneCpuMs;
        m_lastFlushQuadFull    = flushQuadFull;
        m_lastFlushTextureFull = flushTextureFull;
        m_idx = (m_idx + 1) % N;
        if (m_count < N) m_count++;
    }

    // GPU kare süresi (ms; arka uç ölçemiyorsa < 0) ve arka ucun adı (C2.9).
    void pushGpu(float gpuMs, const char* backend) {
        m_backend = backend ? backend : "";
        m_gpuAvailable = gpuMs >= 0.f;
        m_gpu[(m_idx + N - 1) % N] = gpuMs >= 0.f ? gpuMs : -1.f;   // push'un yazdığı kare
    }
    // Tahmini GPU belleği ve en büyük dokular (saniyede birkaç kez verilir).
    struct MemoryInfo {
        int textures = 0;
        double textureMB = 0.0;
        int targets = 0;
        double targetMB = 0.0;
        std::vector<std::pair<std::string, std::pair<int, int>>> largest;   // yol, (gen, yük)
    };
    void setMemory(MemoryInfo info) { m_memory = std::move(info); }

    // Oynayan sahnenin sistemleri ve son kare süreleri (SystemPipeline); boşsa
    // bölüm gizlenir. Süreler kısa ortalamayla yumuşatılır (okunabilsin).
    void setSystems(const std::vector<std::pair<std::string, float>>& systems) {
        if (systems.size() != m_systems.size()) m_systems.assign(systems.begin(), systems.end());
        for (size_t i = 0; i < systems.size(); ++i) {
            if (m_systems[i].first != systems[i].first) m_systems[i] = systems[i];
            else m_systems[i].second = m_systems[i].second * 0.9f + systems[i].second * 0.1f;
        }
    }

    void draw(bool* open = nullptr) {
        if (open && !*open) return;
        // Başlık ⋯: yük testleri (edit sahnesine test sprite'ları koyar).
        EditorUI::BeginPanel("Profiler", open, 0, [this](EditorUI::HeaderActions& a) {
            if (a.menu("##prof_more", EditorUI::Icon::More, tr("Yük testi"))) {
                ImGui::TextDisabled(stressActionsEnabled ? tr("Yük testi (edit sahnesine sprite koyar)")
                                                         : tr("Yük testi için önce oyunu durdur"));
                ImGui::Separator();
                if (ImGui::MenuItem(tr("2.500 sprite"), nullptr, false, stressActionsEnabled) && onStressTest)
                    onStressTest(2500);
                if (ImGui::MenuItem(tr("10.000 sprite"), nullptr, false, stressActionsEnabled) && onStressTest)
                    onStressTest(10000);
                if (ImGui::MenuItem(tr("Test sprite'larını kaldır"), nullptr, false, stressActionsEnabled) &&
                    onClearStress)
                    onClearStress();
                a.endMenu();
            }
            if (vsyncEnabled) a.label("VSync");
        });

        // ── Frame süresi istatistikleri ─────────────────────────────────
        float mn = FLT_MAX, mx = 0.f, sum = 0.f;
        for (int i = 0; i < m_count; i++) {
            mn = std::min(mn, m_frame[i]);
            mx = std::max(mx, m_frame[i]);
            sum += m_frame[i];
        }
        float avg = m_count ? sum / m_count : 0.f;
        if (m_count == 0) mn = 0.f;

        std::array<float, N> sorted;
        std::copy_n(m_frame, m_count, sorted.begin());
        std::sort(sorted.begin(), sorted.begin() + m_count);
        const float p95 = m_count ? sorted[(m_count * 95 + 99) / 100 - 1] : 0.f;
        const int slowCount = (m_count + 99) / 100;
        float slowMs = 0.f;
        for (int i = 0; i < slowCount; ++i) slowMs += sorted[m_count - 1 - i];
        const int last = m_count ? (m_idx + N - 1) % N : 0;
        const float currentMs = m_count ? m_frame[last] : 0.f;
        const float currentFps = currentMs > 0.f ? 1000.f / currentMs : 0.f;
        const float lowOnePercent = slowMs > 0.f ? 1000.f * slowCount / slowMs : 0.f;

        if (ImGui::BeginTable("##perf_summary", 4,
                ImGuiTableFlags_SizingStretchSame |
                ImGuiTableFlags_BordersInnerV)) {
            auto metric = [](const char* label, const char* format, float value) {
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", label);
                ImGui::Text(format, value);
            };
            metric(tr("ANLIK FPS"), "%.0f", currentFps);
            metric("FRAME", tr("%.2f ms"), currentMs);
            metric("1% LOW", tr("%.0f FPS"), lowOnePercent);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                ImGui::SetTooltip("%s", tr("En yavaş yüzde birlik gruptaki karelerin ortalama süresinden hesaplanır."));
            metric("P95", tr("%.2f ms"), p95);
            ImGui::EndTable();
        }

        if (vsyncEnabled && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip(tr("VSync açık: FPS ekran yenileme hızına kilitli.\n"
                              "Ham ölçüm için CROWENGINE_VSYNC=0 ile başlat."));
        ImGui::Spacing();
        ImGui::Separator();

        drawRenderInfo();
        char overlay[64];
        std::snprintf(overlay, sizeof(overlay), tr("ort %.2f ms  (maks %.2f)"), avg, mx);
        // Ring dolmadan yalnız yazılmış örnekleri, doğal 0..count sırasıyla
        // göster. Aksi halde kullanılmamış sıfırlar grafiği ezer ve m_idx
        // offset'i geçerli örnekleri yanlış sıraya taşır. Ring dolduğunda ise
        // m_idx en eski örnektir ve standart dairesel tampon sırası kullanılır.
        const int plotCount = m_count < N ? m_count : N;
        const int plotOffset = m_count < N ? 0 : m_idx;
        ImGui::PlotLines("##frame", m_frame, plotCount, plotOffset, overlay,
                         0.f, std::max(20.f, mx * 1.2f), ImVec2(-1, 72));
        ImGui::Text(tr("Frame: min %.2f / ort %.2f / maks %.2f ms"), mn, avg, mx);
        ImGui::TextDisabled(tr("60 FPS hedefi = 16.6 ms; grafik düz kaldıkça takılma yok."));

        ImGui::Separator();

        // ── Draw call geçmişi ───────────────────────────────────────────
        float dmax = 1.f;
        for (int i = 0; i < m_count; i++) dmax = std::max(dmax, m_draws[i]);
        std::snprintf(overlay, sizeof(overlay), tr("draw call (maks %.0f)"), dmax);
        ImGui::PlotLines("##draws", m_draws, plotCount, plotOffset, overlay,
                         0.f, dmax * 1.3f, ImVec2(-1, 56));

        ImGui::Text(tr("Şimdi: %.0f draw call | %.0f quad | %.0f culled"),
                    m_draws[last], m_quads[last], m_culled[last]);
        ImGui::TextDisabled(tr("culled = frustum culling'in bu karede ATLADIĞI nesne sayısı"));
        ImGui::Text(tr("Batch bölünmesi: %u quad dolu | %u doku yuvası dolu"),
                    m_lastFlushQuadFull, m_lastFlushTextureFull);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(tr("Doku yuvası bölünmesi sık görülüyorsa aynı katmanda\n"
                              "16'dan fazla farklı doku iç içe çiziliyor demektir."));

        ImGui::Separator();

        // ── Sahne çiziminin CPU süresi ──────────────────────────────────
        float cmax = 0.f, csum = 0.f;
        for (int i = 0; i < m_count; i++) {
            cmax = std::max(cmax, m_sceneCpu[i]);
            csum += m_sceneCpu[i];
        }
        const float cavg = m_count ? csum / m_count : 0.f;
        std::snprintf(overlay, sizeof(overlay), tr("sahne CPU ort %.3f ms"), cavg);
        ImGui::PlotLines("##scenecpu", m_sceneCpu, plotCount, plotOffset, overlay,
                         0.f, std::max(1.f, cmax * 1.3f), ImVec2(-1, 56));
        ImGui::TextDisabled(tr("Culling + vertex üretimi + GPU'ya gönderim (CPU tarafı)"));

        // ── GPU kare süresi (C2.9) ──────────────────────────────────────
        ImGui::Separator();
        if (m_gpuAvailable) {
            float gmax = 0.f, gsum = 0.f;
            int measured = 0;
            for (int i = 0; i < m_count; i++) {
                if (m_gpu[i] < 0.f) continue;
                ++measured;
                gmax = std::max(gmax, m_gpu[i]);
                gsum += m_gpu[i];
            }
            std::snprintf(overlay, sizeof(overlay), tr("GPU ort %.2f ms (%s)"), measured ? gsum / measured : 0.f,
                          m_backend.c_str());
            ImGui::PlotLines("##gpu", m_gpu, plotCount, plotOffset, overlay, 0.f, std::max(4.f, gmax * 1.3f),
                             ImVec2(-1, 56));
            ImGui::TextDisabled(tr("Karenin GPU'daki süresi (zaman damgası); birkaç kare geriden gelir."));
        } else {
            ImGui::TextDisabled(tr("GPU süresi: %s arka ucunda ölçülemiyor."), m_backend.c_str());
        }

        // ── Bellek (tahmini GPU, C2.9) ──────────────────────────────────
        ImGui::Separator();
        ImGui::Text(tr("Bellek: %.1f MB"), m_memory.textureMB + m_memory.targetMB);
        ImGui::TextDisabled(tr("Dokular %d · %.1f MB   Hedefler %d · %.1f MB"), m_memory.textures, m_memory.textureMB,
                            m_memory.targets, m_memory.targetMB);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip(tr("Tahmini: dokular RGBA8 (mipmap'liyse ×4/3), render hedefleri\n"
                              "(editör görüntüleri, post-process, SubViewport) biçimlerine göre."));
        if (!m_memory.largest.empty() && ImGui::TreeNode(tr("En büyük dokular"))) {
            for (const auto& [path, size] : m_memory.largest)
                ImGui::TextDisabled(tr("%5d×%-5d  %.1f MB  %s"), size.first, size.second,
                                    size.first * static_cast<double>(size.second) * 4.0 / (1024.0 * 1024.0),
                                    path.c_str());
            ImGui::TreePop();
        }

        // ── Sahne sistemleri (yalnız oynarken) ──────────────────────────
        if (!m_systems.empty()) {
            ImGui::Separator();
            ImGui::TextUnformatted(tr("Sistemler (sahne güncellemesi, kare sırasıyla)"));
            float total = 0.f;
            for (const auto& s : m_systems) total += s.second;
            if (ImGui::BeginTable("##systems", 2, ImGuiTableFlags_SizingStretchProp |
                                                 ImGuiTableFlags_RowBg)) {
                for (const auto& [name, ms] : m_systems) {
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text(tr("%.3f ms"), ms);
                }
                ImGui::EndTable();
            }
            ImGui::TextDisabled(tr("Toplam %.3f ms"), total);
        }

        ImGui::End();
    }

private:
    // Çizim toplamına 3D zaten dahildir. Burada yalnızca son 3D görüşün
    // çözünürlüğünü ve gerçekleştirilen geçişlerini ayrıntılandır.
    static void drawRenderInfo() {
        const auto* dev = RHI::device();
        const auto& view = Renderer3D::lastStats();
        if (!dev || !view.frameNumber || view.frameNumber != dev->frameNumber()) return;
        const char* aa = view.temporalUpscale ? "TAAU" : view.temporal ? "TAA" : view.antialiased ? "FXAA" : "";
        const char* tracing = view.rayTracedReflections && view.rayTracedShadows ? tr("yansımalar ve güneş gölgeleri")
                              : view.rayTracedReflections ? tr("yansımalar")
                              : view.rayTracedShadows ? tr("güneş gölgeleri")
                              : dev->supportsRayTracingFromRender3D() ? tr("destekleniyor, bu karede kullanılmadı")
                              : tr("bu arka uç veya aygıt desteklemiyor");
        ImGui::TextWrapped(tr("Son 3D görünüm  ·  %d×%d  ·  %%%d  %s  ·  %d ışık"),
                           view.renderWidth, view.renderHeight, view.renderScale, aa, view.lights);
        ImGui::TextWrapped(tr("Işın izleme  ·  %s"), tracing);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(tr("Sahne ayarları > 3D ortam bölümünden seçilir. Burada bu karede çalışan etkiler görünür."));
            if (view.rayTracedReflections || view.rayTracedShadows)
                ImGui::Text(tr("%u örnek  ·  %u geometri"), view.rayTracing.instances, view.rayTracing.geometries);
            ImGui::EndTooltip();
        }
        if (view.lightProbes || view.probesUpdating)
            ImGui::TextDisabled(tr("%d ışık probu  ·  %.2f ms  %s"), view.lightProbes, view.probeBakeMs,
                                view.probesUpdating ? tr("hesaplanıyor") : "");
        ImGui::Separator();
    }

    float m_frame[N]  = {};
    float m_draws[N]  = {};
    float m_quads[N]  = {};
    float m_culled[N] = {};
    float m_sceneCpu[N] = {};
    float m_gpu[N] = {};
    bool  m_gpuAvailable = false;
    std::string m_backend;
    MemoryInfo m_memory;
    unsigned m_lastFlushQuadFull = 0, m_lastFlushTextureFull = 0;
    std::vector<std::pair<std::string, float>> m_systems;
    int m_idx = 0, m_count = 0;
};

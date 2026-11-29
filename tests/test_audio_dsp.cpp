#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "audio/noise_suppressor.hpp"
#include "audio/voice_dsp.hpp"

namespace {

// Deterministic broadband noise generator (zero external deps, reproducible across OSes)
struct LcgNoise {
    uint32_t state = 0x12345678u;
    float next_white() {
        state = state * 1664525u + 1013904223u;
        const float u = float(int32_t(state)) / 2147483648.0f;  // [-1, 1]
        return u;
    }
};

}  // namespace

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            std::exit(1);                                                                \
        }                                                                                \
    } while (0)

int main() {
    lvi::VoiceDsp dsp;
    dsp.set_mic_gain(1.0f);
    dsp.set_noise_gate(true, -40.0f);

    // 1. Quiet noise (-60 dBFS = 0.001) must remain gated closed
    std::vector<float> buf(480, 0.001f);
    bool gate_open = true;
    bool chime = true;
    float pk = dsp.process_mic(buf.data(), int(buf.size()), gate_open, chime);
    CHECK(!gate_open);
    CHECK(!chime);
    CHECK(pk < -55.0f);

    // 2. Loud voice (-12 dBFS = 0.25) opens gate cleanly
    for (int iter = 0; iter < 5; ++iter) {
        for (int i = 0; i < 480; ++i) {
            buf[size_t(i)] = 0.25f * std::sin(6.2831853f * 440.0f * float(i) / 48000.0f);
        }
        pk = dsp.process_mic(buf.data(), int(buf.size()), gate_open, chime);
    }
    CHECK(gate_open);
    CHECK(pk > -16.0f);

    // 3. Call chime synthesizes audible signal even with silent input
    dsp.trigger_chime();
    CHECK(dsp.is_chime_active());
    std::vector<float> silent(480, 0.0f);
    pk = dsp.process_mic(silent.data(), int(silent.size()), gate_open, chime);
    CHECK(chime);
    CHECK(pk > -25.0f);

    // Drain remainder of chime (~200 ms)
    for (int i = 0; i < 30 && dsp.is_chime_active(); ++i) {
        std::fill(silent.begin(), silent.end(), 0.0f);
        dsp.synthesize_chime_only(silent.data(), int(silent.size()));
    }
    CHECK(!dsp.is_chime_active());

    // 4. Smooth RX gain ramp
    std::vector<float> rx(480, 0.5f);
    float cur = 0.0f;
    const float rx_pk = lvi::VoiceDsp::apply_smooth_gain(rx.data(), int(rx.size()), 1.0f, cur);
    CHECK(std::fabs(cur - 1.0f) < 1e-4f);
    CHECK(rx_pk > -8.0f);
    CHECK(std::fabs(rx.front()) < 0.02f);
    CHECK(std::fabs(rx.back() - 0.5f) < 0.02f);

    // 5. SpectralNoiseSuppressor: OFF / 0% is bit-exact transparent bypass
    {
        lvi::SpectralNoiseSuppressor ns;
        ns.set_enabled(false);
        ns.set_intensity(0.8f);
        std::vector<float> orig(480);
        LcgNoise rng;
        for (int i = 0; i < 480; ++i) orig[size_t(i)] = rng.next_white() * 0.1f;
        std::vector<float> proc = orig;
        ns.process(proc.data(), int(proc.size()));
        for (size_t i = 0; i < orig.size(); ++i) {
            CHECK(std::fabs(proc[i] - orig[i]) == 0.0f);
        }
        CHECK(ns.reduction_db() == 0.0f);
    }

    // 6. SpectralNoiseSuppressor: broadband noise attenuation scales with intensity (50% vs 100%)
    auto measure_noise_out_rms = [](float intensity, float& out_red_db) -> float {
        lvi::SpectralNoiseSuppressor ns;
        ns.set_enabled(true);
        ns.set_intensity(intensity);
        LcgNoise rng;
        std::vector<float> blk(480);
        double tail_sq = 0.0;
        int tail_cnt = 0;
        for (int b = 0; b < 90; ++b) {  // 900 ms @ 48 kHz
            for (int i = 0; i < 480; ++i) {
                blk[size_t(i)] = rng.next_white() * 0.10f;  // RMS ~ 0.058 (-24.7 dBFS)
            }
            ns.process(blk.data(), 480);
            for (float v : blk) {
                CHECK(std::isfinite(v));
                CHECK(std::fabs(v) <= 1.0f);
            }
            if (b >= 60) {  // last 300 ms steady-state
                for (float v : blk) {
                    tail_sq += double(v) * double(v);
                    ++tail_cnt;
                }
            }
        }
        out_red_db = ns.reduction_db();
        return float(std::sqrt(tail_sq / std::max(1, tail_cnt)));
    };

    const float in_noise_rms = 0.10f / std::sqrt(3.0f);  // uniform [-0.1, 0.1] RMS = 0.0577
    float red50 = 0.0f, red100 = 0.0f;
    const float rms50 = measure_noise_out_rms(0.50f, red50);
    const float rms100 = measure_noise_out_rms(1.00f, red100);
    const float atten50_db = 20.0f * std::log10(in_noise_rms / std::max(rms50, 1e-6f));
    const float atten100_db = 20.0f * std::log10(in_noise_rms / std::max(rms100, 1e-6f));
    CHECK(atten50_db >= 12.0f);
    CHECK(atten100_db >= 20.0f);
    CHECK(rms100 < rms50);
    CHECK(red50 > 8.0f);
    CHECK(red100 > red50);

    // 7. SpectralNoiseSuppressor: speech harmonics preserved while background noise is suppressed
    {
        lvi::SpectralNoiseSuppressor ns;
        ns.set_enabled(true);
        ns.set_intensity(0.60f);
        LcgNoise rng;
        std::vector<float> blk(480);
        // 250 ms noise calibration
        for (int b = 0; b < 25; ++b) {
            for (int i = 0; i < 480; ++i) blk[size_t(i)] = rng.next_white() * 0.06f;
            ns.process(blk.data(), 480);
        }
        // 350 ms voiced multi-harmonic speech + same noise
        double sp_sq = 0.0;
        int sp_cnt = 0;
        int sample_idx = 0;
        for (int b = 0; b < 35; ++b) {
            for (int i = 0; i < 480; ++i, ++sample_idx) {
                const float t = float(sample_idx) / 48000.0f;
                const float voice = 0.22f * std::sin(6.2831853f * 320.0f * t) +
                                    0.14f * std::sin(6.2831853f * 960.0f * t) +
                                    0.08f * std::sin(6.2831853f * 1920.0f * t);
                blk[size_t(i)] = voice + rng.next_white() * 0.06f;
            }
            ns.process(blk.data(), 480);
            if (b >= 10) {
                for (float v : blk) {
                    sp_sq += double(v) * double(v);
                    ++sp_cnt;
                }
            }
        }
        const float speech_out_rms = float(std::sqrt(sp_sq / std::max(1, sp_cnt)));
        CHECK(speech_out_rms > 0.14f);  // Clean speech formants strongly preserved!
    }

    // 8. PTT-gated onset: immediate speech at hop 0 (no prior silence) must NOT be suppressed
    {
        lvi::SpectralNoiseSuppressor ns;
        ns.set_enabled(true);
        ns.set_intensity(0.65f);
        LcgNoise rng;
        std::vector<float> blk(480);
        double out_sq = 0.0;
        int out_cnt = 0;
        int idx = 0;
        for (int b = 0; b < 30; ++b) {
            for (int i = 0; i < 480; ++i, ++idx) {
                const float t = float(idx) / 48000.0f;
                blk[size_t(i)] = 0.28f * std::sin(6.2831853f * 440.0f * t) + rng.next_white() * 0.02f;
            }
            ns.process(blk.data(), 480);
            if (b >= 5) {
                for (float v : blk) {
                    out_sq += double(v) * double(v);
                    ++out_cnt;
                }
            }
        }
        const float onset_rms = float(std::sqrt(out_sq / std::max(1, out_cnt)));
        CHECK(onset_rms > 0.14f);
    }

    // 9. VoiceDsp integration: Call Chime remains crisp even with Director NR at 90%
    {
        lvi::VoiceDsp vdsp;
        vdsp.set_noise_gate(false, -48.0f);
        vdsp.set_noise_suppressor(true, 0.90f);
        vdsp.trigger_chime();
        std::vector<float> sil(480, 0.0f);
        bool go = false, ca = false;
        const float cpk = vdsp.process_mic(sil.data(), 480, go, ca);
        CHECK(ca);
        CHECK(cpk > -22.0f);
    }

    std::printf("[PASS] test_audio_dsp (NR50=-%.1fdB, NR100=-%.1fdB, meter50=%.1fdB, meter100=%.1fdB)\n",
                atten50_db, atten100_db, red50, red100);
    return 0;
}

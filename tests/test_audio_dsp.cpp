#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "audio/voice_dsp.hpp"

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

    std::printf("[PASS] test_audio_dsp\n");
    return 0;
}

#pragma once
// Real-time mono 48 kHz voice DSP for LanVid Intercom:
// - Mic input gain + soft limiter
// - Hysteresis Noise Gate with smooth attack / hold / release envelope (zero clicks)
// - Broadcast Call Alert Chime generator (clean two-tone 880 Hz -> 1175 Hz chime)
// - Smooth RX output gain ramp + peak dBFS metering

#include <atomic>
#include <cstdint>

#include "audio/noise_suppressor.hpp"

namespace lvi {

class VoiceDsp {
public:
    static constexpr int kSampleRate = 48000;

    VoiceDsp() noexcept;

    void reset() noexcept;

    void set_mic_gain(float gain) noexcept;
    void set_noise_gate(bool enabled, float threshold_db) noexcept;
    void set_noise_suppressor(bool enabled, float intensity) noexcept;
    void set_speech_clarity(bool enabled) noexcept;
    bool speech_clarity_enabled() const noexcept {
        return speech_clarity_.load(std::memory_order_relaxed);
    }
    bool noise_suppressor_enabled() const noexcept { return mic_ns_.enabled(); }
    float noise_suppressor_intensity() const noexcept { return mic_ns_.intensity(); }
    float nr_reduction_db() const noexcept { return mic_ns_.reduction_db(); }
    void trigger_chime() noexcept;

    // Processes mono 48 kHz mic samples in-place.
    // Returns peak level (dBFS) after gain/gate, and whether chime audio was mixed in.
    float process_mic(float* samples, int frames, bool& out_gate_open, bool& out_chime_active) noexcept;

    // Synthesizes call chime directly into buffer (when mic is idle or no mic hardware is open).
    // Returns true while chime is active.
    bool synthesize_chime_only(float* out_samples, int frames) noexcept;

    bool is_chime_active() const noexcept;
    bool is_gate_open() const noexcept { return gate_open_.load(std::memory_order_relaxed); }

    // Applies smooth gain ramp + soft clip to RX buffer and returns peak dBFS.
    static float apply_smooth_gain(float* samples, int frames, float target_gain,
                                   float& cur_gain) noexcept;

private:
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() noexcept { z1 = z2 = 0.0f; }
    };

    std::atomic<float> mic_gain_{1.0f};
    std::atomic<bool> gate_enabled_{true};
    std::atomic<bool> speech_clarity_{true};
    std::atomic<float> gate_open_lin_{0.00631f};   // -44 dBFS
    std::atomic<float> gate_close_lin_{0.00316f};  // -50 dBFS (6 dB hysteresis)
    std::atomic<bool> gate_open_{false};
    std::atomic<int> chime_remaining_{0};

    float env_ = 0.0f;
    float gate_gain_ = 0.0f;
    int hold_samples_ = 0;
    int chime_pos_ = 0;
    float chime_phase_ = 0.0f;
    Biquad hpf_160_;
    Biquad presence_2k8_;
    SpectralNoiseSuppressor mic_ns_;
};

}  // namespace lvi

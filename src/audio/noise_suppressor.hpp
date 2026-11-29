#pragma once
// Real-time 48 kHz STFT Spectral Noise Suppressor (512-pt FFT, 256-sample hop = 5.33 ms latency)
// for broadcast intercom voice:
// - 85 Hz 2nd-order Butterworth rumble/wind HPF
// - Adaptive Minimum-Statistics + Speech Presence Probability (SPP) noise PSD tracker
// - Decision-Directed Wiener / MMSE gain with 3-tap spectral smoothing (zero musical noise)
// - Smooth intensity control 0.0..1.0 (0% = transparent bypass, 100% = aggressive venue isolation)
// - Zero heap allocations during audio processing (RT-safe)

#include <array>
#include <atomic>
#include <cstdint>

namespace lvi {

class SpectralNoiseSuppressor {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kFftSize = 512;
    static constexpr int kHopSize = 256;
    static constexpr int kBins = kFftSize / 2 + 1;

    SpectralNoiseSuppressor();

    void reset() noexcept;
    // Thread-safe deferred reset (safe to call from poll/UI thread while audio callback runs)
    void request_reset() noexcept;
    void clear_reduction_meter() noexcept { reduction_db_.store(0.0f, std::memory_order_relaxed); }

    // Thread-safe real-time parameter setters (safe to call from UI thread)
    void set_enabled(bool enabled) noexcept;
    void set_intensity(float intensity_01) noexcept;  // 0.0 .. 1.0 (0% .. 100%)
    bool enabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }
    float intensity() const noexcept { return intensity_.load(std::memory_order_relaxed); }

    // Processes mono 48 kHz float32 buffer in-place (arbitrary block size, e.g. 128..1920 frames).
    void process(float* samples, int frames) noexcept;

    // Live smoothed gain reduction in dB (>= 0.0, e.g. 14.5 means -14.5 dB noise suppressed).
    float reduction_db() const noexcept { return reduction_db_.load(std::memory_order_relaxed); }

private:
    void process_hop() noexcept;
    void fft_inplace(std::array<float, kFftSize>& re, std::array<float, kFftSize>& im,
                     bool inverse) const noexcept;
    float run_hpf(float x) noexcept;

    std::atomic<bool> enabled_{false};
    std::atomic<float> intensity_{0.5f};
    std::atomic<float> reduction_db_{0.0f};
    std::atomic<bool> reset_requested_{false};

    // Precomputed lookup tables (immutable after construction)
    std::array<float, kFftSize> window_{};
    std::array<int, kFftSize> bitrev_{};
    std::array<float, kFftSize / 2> cos_lut_{};
    std::array<float, kFftSize / 2> sin_lut_{};

    // Streaming STFT overlap-add FIFOs (fixed size, zero allocations)
    std::array<float, kFftSize> in_frame_{};
    std::array<float, kHopSize> hop_in_{};
    std::array<float, kFftSize> ola_buf_{};
    std::array<float, kHopSize> out_ready_{};
    int hop_pos_ = 0;
    bool bypassed_ = true;  // true while fully bypassed (dry pass-through)

    // Scratch FFT buffers
    std::array<float, kFftSize> fft_re_{};
    std::array<float, kFftSize> fft_im_{};

    // Spectral noise tracking & decision-directed Wiener state
    std::array<float, kBins> smooth_power_{};
    std::array<float, kBins> noise_psd_{};
    std::array<float, kBins> min_psd_cur_{};
    std::array<float, kBins> min_psd_prev_{};
    std::array<float, kBins> prev_power_{};
    std::array<float, kBins> prev_gain_{};
    std::array<float, kBins> cur_gain_{};
    std::array<float, kBins> smooth_gain_{};

    int init_hops_ = 0;
    int min_window_hops_ = 0;
    float speech_prob_smooth_ = 0.0f;
    float reduction_smooth_ = 0.0f;
    float wet_mix_smooth_ = 0.0f;

    // 85 Hz 2nd-order Butterworth HPF state (Direct Form II Transposed)
    float hpf_z1_ = 0.0f;
    float hpf_z2_ = 0.0f;
    float hpf_b0_ = 1.0f;
    float hpf_b1_ = 0.0f;
    float hpf_b2_ = 0.0f;
    float hpf_a1_ = 0.0f;
    float hpf_a2_ = 0.0f;
};

}  // namespace lvi

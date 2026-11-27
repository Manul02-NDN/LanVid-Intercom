#include "audio/duplex_audio_io.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <thread>
#include <vector>

#include "common/util.hpp"

namespace lvi {

namespace {

// ---- Runtime-loaded PulseAudio Simple ABI (works transparently with PipeWire-Pulse & PulseAudio) ----
struct pa_simple;
struct pa_sample_spec {
    int format;
    uint32_t rate;
    uint8_t channels;
};
struct pa_buffer_attr {
    uint32_t maxlength;
    uint32_t tlength;
    uint32_t prebuf;
    uint32_t minreq;
    uint32_t fragsize;
};

constexpr int kPaStreamPlayback = 1;
constexpr int kPaStreamRecord = 2;
constexpr int kPaSampleFloat32Le = 5;

using FnPaSimpleNew = pa_simple* (*)(const char*, const char*, int, const char*, const char*,
                                     const pa_sample_spec*, const void*, const pa_buffer_attr*, int*);
using FnPaSimpleRead = int (*)(pa_simple*, void*, size_t, int*);
using FnPaSimpleWrite = int (*)(pa_simple*, const void*, size_t, int*);
using FnPaSimpleFree = void (*)(pa_simple*);

struct PulseApi {
    void* lib = nullptr;
    FnPaSimpleNew simple_new = nullptr;
    FnPaSimpleRead simple_read = nullptr;
    FnPaSimpleWrite simple_write = nullptr;
    FnPaSimpleFree simple_free = nullptr;

    bool load() {
        if (lib) return true;
        lib = dlopen("libpulse-simple.so.0", RTLD_LAZY | RTLD_LOCAL);
        if (!lib) return false;
        simple_new = reinterpret_cast<FnPaSimpleNew>(dlsym(lib, "pa_simple_new"));
        simple_read = reinterpret_cast<FnPaSimpleRead>(dlsym(lib, "pa_simple_read"));
        simple_write = reinterpret_cast<FnPaSimpleWrite>(dlsym(lib, "pa_simple_write"));
        simple_free = reinterpret_cast<FnPaSimpleFree>(dlsym(lib, "pa_simple_free"));
        if (!simple_new || !simple_read || !simple_write || !simple_free) {
            dlclose(lib);
            lib = nullptr;
            return false;
        }
        return true;
    }
    ~PulseApi() {
        if (lib) dlclose(lib);
    }
};

// ---- Runtime-loaded ALSA ABI ----
struct snd_pcm_t;
constexpr int kSndPcmStreamPlayback = 0;
constexpr int kSndPcmStreamCapture = 1;
constexpr int kSndPcmFormatFloatLe = 14;
constexpr int kSndPcmAccessRwInterleaved = 3;

using FnSndPcmOpen = int (*)(snd_pcm_t**, const char*, int, int);
using FnSndPcmSetParams = int (*)(snd_pcm_t*, int, int, unsigned int, unsigned int, int, unsigned int);
using FnSndPcmReadI = long (*)(snd_pcm_t*, void*, unsigned long);
using FnSndPcmWriteI = long (*)(snd_pcm_t*, const void*, unsigned long);
using FnSndPcmRecover = int (*)(snd_pcm_t*, int, int);
using FnSndPcmClose = int (*)(snd_pcm_t*);

struct AlsaApi {
    void* lib = nullptr;
    FnSndPcmOpen open = nullptr;
    FnSndPcmSetParams set_params = nullptr;
    FnSndPcmReadI readi = nullptr;
    FnSndPcmWriteI writei = nullptr;
    FnSndPcmRecover recover = nullptr;
    FnSndPcmClose close = nullptr;

    bool load() {
        if (lib) return true;
        lib = dlopen("libasound.so.2", RTLD_LAZY | RTLD_LOCAL);
        if (!lib) return false;
        open = reinterpret_cast<FnSndPcmOpen>(dlsym(lib, "snd_pcm_open"));
        set_params = reinterpret_cast<FnSndPcmSetParams>(dlsym(lib, "snd_pcm_set_params"));
        readi = reinterpret_cast<FnSndPcmReadI>(dlsym(lib, "snd_pcm_readi"));
        writei = reinterpret_cast<FnSndPcmWriteI>(dlsym(lib, "snd_pcm_writei"));
        recover = reinterpret_cast<FnSndPcmRecover>(dlsym(lib, "snd_pcm_recover"));
        close = reinterpret_cast<FnSndPcmClose>(dlsym(lib, "snd_pcm_close"));
        if (!open || !set_params || !readi || !writei || !recover || !close) {
            dlclose(lib);
            lib = nullptr;
            return false;
        }
        return true;
    }
    ~AlsaApi() {
        if (lib) dlclose(lib);
    }
};

class DuplexAudioLinux final : public IDuplexAudioIo {
public:
    ~DuplexAudioLinux() override { stop(); }

    bool start(const std::string& mic_device_id, const std::string& headphones_device_id,
               MicCallback on_mic, HeadphonesCallback on_headphones) override {
        stop();
        mic_id_ = mic_device_id;
        hp_id_ = headphones_device_id;
        on_mic_ = std::move(on_mic);
        on_headphones_ = std::move(on_headphones);
        stop_flag_.store(false, std::memory_order_release);

        render_thread_ = std::thread(&DuplexAudioLinux::render_loop, this);
        capture_thread_ = std::thread(&DuplexAudioLinux::capture_loop, this);
        return true;
    }

    void stop() override {
        stop_flag_.store(true, std::memory_order_release);
        if (capture_thread_.joinable()) capture_thread_.join();
        if (render_thread_.joinable()) render_thread_.join();
        in_active_.store(false, std::memory_order_release);
        out_active_.store(false, std::memory_order_release);
    }

    bool input_active() const noexcept override { return in_active_.load(std::memory_order_acquire); }
    bool output_active() const noexcept override { return out_active_.load(std::memory_order_acquire); }

private:
    void render_loop() {
        std::vector<float> mono(kFrameSamples, 0.0f);
        std::vector<float> stereo(size_t(kFrameSamples) * 2u, 0.0f);

        PulseApi pa;
        pa_simple* pa_out = nullptr;
        const bool force_alsa = (hp_id_.rfind("alsa:", 0) == 0);
        const bool force_null = (hp_id_ == "null");

        if (!force_alsa && !force_null && pa.load()) {
            pa_sample_spec spec{kPaSampleFloat32Le, kSampleRate, 2};
            pa_buffer_attr attr{};
            attr.maxlength = uint32_t(-1);
            attr.tlength = uint32_t(kFrameSamples * 8 * 3);
            attr.prebuf = uint32_t(-1);
            attr.minreq = uint32_t(-1);
            attr.fragsize = uint32_t(-1);
            const char* dev = (!hp_id_.empty() && hp_id_ != "default") ? hp_id_.c_str() : nullptr;
            int err = 0;
            pa_out = pa.simple_new(nullptr, "LanVid Intercom", kPaStreamPlayback, dev,
                                   "LanVid Intercom IFB", &spec, nullptr, &attr, &err);
        }

        AlsaApi alsa;
        snd_pcm_t* alsa_out = nullptr;
        if (!pa_out && !force_null && alsa.load()) {
            std::string dev = "default";
            if (force_alsa && hp_id_.size() > 5) dev = hp_id_.substr(5);
            if (alsa.open(&alsa_out, dev.c_str(), kSndPcmStreamPlayback, 0) == 0) {
                if (alsa.set_params(alsa_out, kSndPcmFormatFloatLe, kSndPcmAccessRwInterleaved, 2,
                                    kSampleRate, 1, 20000) < 0) {
                    alsa.close(alsa_out);
                    alsa_out = nullptr;
                }
            }
        }

        out_active_.store(pa_out != nullptr || alsa_out != nullptr, std::memory_order_release);

        while (!stop_flag_.load(std::memory_order_acquire)) {
            std::fill(mono.begin(), mono.end(), 0.0f);
            if (on_headphones_) on_headphones_(mono.data(), kFrameSamples);
            for (int i = 0; i < kFrameSamples; ++i) {
                stereo[size_t(2 * i + 0)] = mono[size_t(i)];
                stereo[size_t(2 * i + 1)] = mono[size_t(i)];
            }

            if (pa_out) {
                int err = 0;
                if (pa.simple_write(pa_out, stereo.data(), stereo.size() * sizeof(float), &err) < 0) {
                    pa.simple_free(pa_out);
                    pa_out = nullptr;
                    out_active_.store(false, std::memory_order_release);
                }
            } else if (alsa_out) {
                const long w = alsa.writei(alsa_out, stereo.data(), kFrameSamples);
                if (w < 0) alsa.recover(alsa_out, int(w), 1);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }

        if (pa_out) pa.simple_free(pa_out);
        if (alsa_out) alsa.close(alsa_out);
        out_active_.store(false, std::memory_order_release);
    }

    void capture_loop() {
        std::vector<float> mono(kFrameSamples, 0.0f);

        PulseApi pa;
        pa_simple* pa_in = nullptr;
        const bool force_alsa = (mic_id_.rfind("alsa:", 0) == 0);
        const bool force_null = (mic_id_ == "null");

        if (!force_alsa && !force_null && pa.load()) {
            pa_sample_spec spec{kPaSampleFloat32Le, kSampleRate, 1};
            pa_buffer_attr attr{};
            attr.maxlength = uint32_t(-1);
            attr.tlength = uint32_t(-1);
            attr.prebuf = uint32_t(-1);
            attr.minreq = uint32_t(-1);
            attr.fragsize = uint32_t(kFrameSamples * 4);
            const char* dev = (!mic_id_.empty() && mic_id_ != "default") ? mic_id_.c_str() : nullptr;
            int err = 0;
            pa_in = pa.simple_new(nullptr, "LanVid Intercom", kPaStreamRecord, dev,
                                  "LanVid Intercom Mic", &spec, nullptr, &attr, &err);
        }

        AlsaApi alsa;
        snd_pcm_t* alsa_in = nullptr;
        if (!pa_in && !force_null && alsa.load()) {
            std::string dev = "default";
            if (force_alsa && mic_id_.size() > 5) dev = mic_id_.substr(5);
            if (alsa.open(&alsa_in, dev.c_str(), kSndPcmStreamCapture, 0) == 0) {
                if (alsa.set_params(alsa_in, kSndPcmFormatFloatLe, kSndPcmAccessRwInterleaved, 1,
                                    kSampleRate, 1, 20000) < 0) {
                    alsa.close(alsa_in);
                    alsa_in = nullptr;
                }
            }
        }

        in_active_.store(pa_in != nullptr || alsa_in != nullptr, std::memory_order_release);

        while (!stop_flag_.load(std::memory_order_acquire)) {
            if (pa_in) {
                int err = 0;
                if (pa.simple_read(pa_in, mono.data(), mono.size() * sizeof(float), &err) < 0) {
                    pa.simple_free(pa_in);
                    pa_in = nullptr;
                    in_active_.store(false, std::memory_order_release);
                } else if (on_mic_) {
                    on_mic_(mono.data(), kFrameSamples);
                }
            } else if (alsa_in) {
                const long r = alsa.readi(alsa_in, mono.data(), kFrameSamples);
                if (r < 0) {
                    alsa.recover(alsa_in, int(r), 1);
                } else if (r > 0 && on_mic_) {
                    on_mic_(mono.data(), int(r));
                }
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }

        if (pa_in) pa.simple_free(pa_in);
        if (alsa_in) alsa.close(alsa_in);
        in_active_.store(false, std::memory_order_release);
    }

    std::string mic_id_;
    std::string hp_id_;
    MicCallback on_mic_;
    HeadphonesCallback on_headphones_;
    std::thread render_thread_;
    std::thread capture_thread_;
    std::atomic<bool> stop_flag_{false};
    std::atomic<bool> in_active_{false};
    std::atomic<bool> out_active_{false};
};

}  // namespace

std::vector<LviAudioDevice> IDuplexAudioIo::list_devices() {
    std::vector<LviAudioDevice> out;
    PulseApi pa;
    const bool has_pa = pa.load();
    AlsaApi alsa;
    const bool has_alsa = alsa.load();

    auto push = [&](const char* id, const char* name, int32_t is_in, int32_t is_def) {
        LviAudioDevice d{};
        detail::copy_cstr(d.id, id);
        detail::copy_cstr(d.name, name);
        d.is_input = is_in;
        d.is_default = is_def;
        d.sample_rate = kSampleRate;
        d.channels = is_in ? 1 : 2;
        out.push_back(d);
    };

    if (has_pa) {
        push("default", "System Default Mic (PulseAudio / PipeWire)", 1, 1);
        push("default", "System Default Headphones (PulseAudio / PipeWire)", 0, 1);
    }
    if (has_alsa) {
        push("alsa:default", "ALSA Default Microphone", 1, has_pa ? 0 : 1);
        push("alsa:default", "ALSA Default Headphones", 0, has_pa ? 0 : 1);
    }
    push("null", "Headless Null Input", 1, (!has_pa && !has_alsa) ? 1 : 0);
    push("null", "Headless Null Output", 0, (!has_pa && !has_alsa) ? 1 : 0);
    return out;
}

std::unique_ptr<IDuplexAudioIo> IDuplexAudioIo::create() {
    return std::make_unique<DuplexAudioLinux>();
}

}  // namespace lvi

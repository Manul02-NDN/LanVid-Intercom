#pragma once
// Cross-platform full-duplex 48 kHz mono float32 audio I/O for LanVid Intercom:
//   - macOS: CoreAudio + AudioQueue (10 ms / 480-sample Opus-aligned frames)
//   - Windows: WASAPI Shared Mode (Pro Audio MMCSS, capture + render)
//   - Linux: Runtime-loaded PulseAudio/PipeWire Simple -> ALSA -> Headless Null

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "lanvid_intercom/intercom_types.h"

namespace lvi {

class IDuplexAudioIo {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kFrameSamples = 480;  // 10 ms @ 48 kHz mono (exact Opus VOIP frame)

    using MicCallback = std::function<void(const float* mono_samples, int frames)>;
    using HeadphonesCallback = std::function<int(float* out_mono_samples, int frames)>;

    virtual ~IDuplexAudioIo() = default;

    virtual bool start(const std::string& mic_device_id, const std::string& headphones_device_id,
                       MicCallback on_mic, HeadphonesCallback on_headphones) = 0;
    virtual void stop() = 0;

    virtual bool input_active() const noexcept = 0;
    virtual bool output_active() const noexcept = 0;

    static std::vector<LviAudioDevice> list_devices();
    static std::unique_ptr<IDuplexAudioIo> create();
};

}  // namespace lvi

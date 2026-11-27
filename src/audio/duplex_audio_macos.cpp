#include "audio/duplex_audio_io.hpp"

#include <AudioToolbox/AudioQueue.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <vector>

#include "common/util.hpp"

namespace lvi {

namespace {

std::string cf_to_utf8(CFStringRef s) {
    if (!s) return {};
    char buf[256]{};
    if (CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        return std::string(buf);
    }
    return {};
}

uint32_t device_channels(AudioDeviceID id, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress addr{kAudioDevicePropertyStreamConfiguration, scope,
                                    kAudioObjectPropertyElementMain};
    UInt32 sz = 0;
    if (AudioObjectGetPropertyDataSize(id, &addr, 0, nullptr, &sz) != noErr || sz == 0) return 0;
    std::vector<uint8_t> raw(sz);
    auto* abl = reinterpret_cast<AudioBufferList*>(raw.data());
    if (AudioObjectGetPropertyData(id, &addr, 0, nullptr, &sz, abl) != noErr) return 0;
    uint32_t ch = 0;
    for (UInt32 i = 0; i < abl->mNumberBuffers; ++i) ch += abl->mBuffers[i].mNumberChannels;
    return ch;
}

std::string device_string_prop(AudioDeviceID id, AudioObjectPropertySelector sel) {
    AudioObjectPropertyAddress addr{sel, kAudioObjectPropertyScopeGlobal,
                                    kAudioObjectPropertyElementMain};
    CFStringRef str = nullptr;
    UInt32 sz = sizeof(str);
    if (AudioObjectGetPropertyData(id, &addr, 0, nullptr, &sz, &str) != noErr || !str) return {};
    std::string out = cf_to_utf8(str);
    CFRelease(str);
    return out;
}

AudioDeviceID default_device_id(bool is_input) {
    AudioObjectPropertyAddress addr{
        is_input ? kAudioHardwarePropertyDefaultInputDevice : kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain,
    };
    AudioDeviceID id = kAudioObjectUnknown;
    UInt32 sz = sizeof(id);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, nullptr, &sz, &id) != noErr) {
        return kAudioObjectUnknown;
    }
    return id;
}

class DuplexAudioMacOS final : public IDuplexAudioIo {
public:
    ~DuplexAudioMacOS() override { stop(); }

    bool start(const std::string& mic_device_id, const std::string& headphones_device_id,
               MicCallback on_mic, HeadphonesCallback on_headphones) override {
        stop();
        on_mic_ = std::move(on_mic);
        on_headphones_ = std::move(on_headphones);
        active_.store(true, std::memory_order_release);

        AudioStreamBasicDescription mono_fmt{};
        mono_fmt.mSampleRate = double(kSampleRate);
        mono_fmt.mFormatID = kAudioFormatLinearPCM;
        mono_fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        mono_fmt.mFramesPerPacket = 1;
        mono_fmt.mChannelsPerFrame = 1;
        mono_fmt.mBitsPerChannel = 32;
        mono_fmt.mBytesPerFrame = 4;
        mono_fmt.mBytesPerPacket = 4;

        // Stereo output format so both mono headsets and stereo studio headphones receive balanced L+R
        AudioStreamBasicDescription stereo_fmt = mono_fmt;
        stereo_fmt.mChannelsPerFrame = 2;
        stereo_fmt.mBytesPerFrame = 8;
        stereo_fmt.mBytesPerPacket = 8;

        // 1. Headphones / IFB Output Queue
        if (AudioQueueNewOutput(&stereo_fmt, &DuplexAudioMacOS::output_cb, this, nullptr, nullptr, 0,
                                &out_q_) == noErr &&
            out_q_) {
            if (!headphones_device_id.empty() && headphones_device_id != "default") {
                CFStringRef uid = CFStringCreateWithCString(nullptr, headphones_device_id.c_str(),
                                                            kCFStringEncodingUTF8);
                if (uid) {
                    AudioQueueSetProperty(out_q_, kAudioQueueProperty_CurrentDevice, &uid, sizeof(uid));
                    CFRelease(uid);
                }
            }
            for (int i = 0; i < kNumBuffers; ++i) {
                AudioQueueAllocateBuffer(out_q_, kFrameSamples * 2u * sizeof(float), &out_bufs_[i]);
                std::memset(out_bufs_[i]->mAudioData, 0, kFrameSamples * 2u * sizeof(float));
                out_bufs_[i]->mAudioDataByteSize = kFrameSamples * 2u * sizeof(float);
                AudioQueueEnqueueBuffer(out_q_, out_bufs_[i], 0, nullptr);
            }
            if (AudioQueueStart(out_q_, nullptr) == noErr) {
                out_active_.store(true, std::memory_order_release);
            } else {
                AudioQueueDispose(out_q_, true);
                out_q_ = nullptr;
            }
        }

        // 2. Microphone Input Queue (graceful fallback if mic permission is not granted yet)
        if (AudioQueueNewInput(&mono_fmt, &DuplexAudioMacOS::input_cb, this, nullptr, nullptr, 0,
                               &in_q_) == noErr &&
            in_q_) {
            if (!mic_device_id.empty() && mic_device_id != "default") {
                CFStringRef uid =
                    CFStringCreateWithCString(nullptr, mic_device_id.c_str(), kCFStringEncodingUTF8);
                if (uid) {
                    AudioQueueSetProperty(in_q_, kAudioQueueProperty_CurrentDevice, &uid, sizeof(uid));
                    CFRelease(uid);
                }
            }
            for (int i = 0; i < kNumBuffers; ++i) {
                AudioQueueAllocateBuffer(in_q_, kFrameSamples * sizeof(float), &in_bufs_[i]);
                AudioQueueEnqueueBuffer(in_q_, in_bufs_[i], 0, nullptr);
            }
            if (AudioQueueStart(in_q_, nullptr) == noErr) {
                in_active_.store(true, std::memory_order_release);
            } else {
                AudioQueueDispose(in_q_, true);
                in_q_ = nullptr;
            }
        }

        return in_active_.load(std::memory_order_acquire) || out_active_.load(std::memory_order_acquire);
    }

    void stop() override {
        active_.store(false, std::memory_order_release);
        if (in_q_) {
            AudioQueueStop(in_q_, true);
            AudioQueueDispose(in_q_, true);
            in_q_ = nullptr;
        }
        if (out_q_) {
            AudioQueueStop(out_q_, true);
            AudioQueueDispose(out_q_, true);
            out_q_ = nullptr;
        }
        in_active_.store(false, std::memory_order_release);
        out_active_.store(false, std::memory_order_release);
    }

    bool input_active() const noexcept override { return in_active_.load(std::memory_order_acquire); }
    bool output_active() const noexcept override { return out_active_.load(std::memory_order_acquire); }

private:
    static constexpr int kNumBuffers = 3;

    static void input_cb(void* ud, AudioQueueRef aq, AudioQueueBufferRef buf, const AudioTimeStamp*,
                         UInt32, const AudioStreamPacketDescription*) {
        auto* self = static_cast<DuplexAudioMacOS*>(ud);
        if (!self || !self->active_.load(std::memory_order_acquire)) return;
        const int frames = int(buf->mAudioDataByteSize / sizeof(float));
        if (frames > 0 && self->on_mic_) {
            self->on_mic_(static_cast<const float*>(buf->mAudioData), frames);
        }
        AudioQueueEnqueueBuffer(aq, buf, 0, nullptr);
    }

    static void output_cb(void* ud, AudioQueueRef aq, AudioQueueBufferRef buf) {
        auto* self = static_cast<DuplexAudioMacOS*>(ud);
        if (!self || !self->active_.load(std::memory_order_acquire)) return;
        float mono[kFrameSamples]{};
        if (self->on_headphones_) {
            self->on_headphones_(mono, kFrameSamples);
        }
        auto* dst = static_cast<float*>(buf->mAudioData);
        for (int i = 0; i < kFrameSamples; ++i) {
            dst[2 * i + 0] = mono[i];
            dst[2 * i + 1] = mono[i];
        }
        buf->mAudioDataByteSize = kFrameSamples * 2u * sizeof(float);
        AudioQueueEnqueueBuffer(aq, buf, 0, nullptr);
    }

    AudioQueueRef in_q_ = nullptr;
    AudioQueueRef out_q_ = nullptr;
    AudioQueueBufferRef in_bufs_[kNumBuffers]{};
    AudioQueueBufferRef out_bufs_[kNumBuffers]{};
    MicCallback on_mic_;
    HeadphonesCallback on_headphones_;
    std::atomic<bool> active_{false};
    std::atomic<bool> in_active_{false};
    std::atomic<bool> out_active_{false};
};

}  // namespace

std::vector<LviAudioDevice> IDuplexAudioIo::list_devices() {
    std::vector<LviAudioDevice> out;

    AudioObjectPropertyAddress addr{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
                                    kAudioObjectPropertyElementMain};
    UInt32 sz = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, nullptr, &sz) != noErr ||
        sz == 0) {
        return out;
    }
    std::vector<AudioDeviceID> ids(sz / sizeof(AudioDeviceID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, nullptr, &sz, ids.data()) !=
        noErr) {
        return out;
    }

    const AudioDeviceID def_in = default_device_id(true);
    const AudioDeviceID def_out = default_device_id(false);

    for (AudioDeviceID id : ids) {
        const std::string uid = device_string_prop(id, kAudioDevicePropertyDeviceUID);
        const std::string name = device_string_prop(id, kAudioObjectPropertyName);
        if (uid.empty() || name.empty()) continue;

        const uint32_t in_ch = device_channels(id, kAudioObjectPropertyScopeInput);
        if (in_ch > 0) {
            LviAudioDevice d{};
            detail::copy_cstr(d.id, uid);
            detail::copy_cstr(d.name, name);
            d.is_input = 1;
            d.is_default = (id == def_in) ? 1 : 0;
            d.sample_rate = kSampleRate;
            d.channels = int32_t(in_ch);
            out.push_back(d);
        }

        const uint32_t out_ch = device_channels(id, kAudioObjectPropertyScopeOutput);
        if (out_ch > 0) {
            LviAudioDevice d{};
            detail::copy_cstr(d.id, uid);
            detail::copy_cstr(d.name, name);
            d.is_input = 0;
            d.is_default = (id == def_out) ? 1 : 0;
            d.sample_rate = kSampleRate;
            d.channels = int32_t(out_ch);
            out.push_back(d);
        }
    }
    return out;
}

std::unique_ptr<IDuplexAudioIo> IDuplexAudioIo::create() {
    return std::make_unique<DuplexAudioMacOS>();
}

}  // namespace lvi

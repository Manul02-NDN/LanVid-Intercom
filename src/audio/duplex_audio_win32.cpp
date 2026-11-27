#include "audio/duplex_audio_io.hpp"

#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>
#include <vector>

#include "common/util.hpp"

namespace lvi {

namespace {

std::string wide_to_utf8(const wchar_t* w) {
    if (!w || !*w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(size_t(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

struct ComScope {
    bool ok = false;
    ComScope() { ok = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); }
    ~ComScope() {
        if (ok) CoUninitialize();
    }
};

class DuplexAudioWin32 final : public IDuplexAudioIo {
public:
    ~DuplexAudioWin32() override { stop(); }

    bool start(const std::string& mic_device_id, const std::string& headphones_device_id,
               MicCallback on_mic, HeadphonesCallback on_headphones) override {
        stop();
        mic_id_ = mic_device_id;
        hp_id_ = headphones_device_id;
        on_mic_ = std::move(on_mic);
        on_headphones_ = std::move(on_headphones);
        stop_flag_.store(false, std::memory_order_release);
        in_ready_.store(0, std::memory_order_release);
        out_ready_.store(0, std::memory_order_release);

        render_thread_ = std::thread(&DuplexAudioWin32::render_loop, this);
        capture_thread_ = std::thread(&DuplexAudioWin32::capture_loop, this);

        for (int i = 0; i < 150; ++i) {
            if (in_ready_.load(std::memory_order_acquire) != 0 &&
                out_ready_.load(std::memory_order_acquire) != 0) {
                break;
            }
            Sleep(5);
        }
        return in_active_.load(std::memory_order_acquire) || out_active_.load(std::memory_order_acquire);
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
        ComScope com;
        IMMDeviceEnumerator* enumerator = nullptr;
        IMMDevice* device = nullptr;
        IAudioClient* client = nullptr;
        IAudioRenderClient* render = nullptr;
        HANDLE evt = nullptr;
        HANDLE avrt = nullptr;

        auto cleanup = [&]() {
            if (client) client->Stop();
            if (avrt) AvRevertMmThreadCharacteristics(avrt);
            if (evt) CloseHandle(evt);
            if (render) render->Release();
            if (client) client->Release();
            if (device) device->Release();
            if (enumerator) enumerator->Release();
            out_active_.store(false, std::memory_order_release);
        };

        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void**>(&enumerator))) ||
            !enumerator) {
            out_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        HRESULT hr = E_FAIL;
        if (!hp_id_.empty() && hp_id_ != "default") {
            const std::wstring wid = utf8_to_wide(hp_id_);
            hr = enumerator->GetDevice(wid.c_str(), &device);
        } else {
            hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        }
        if (FAILED(hr) || !device) {
            out_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&client))) ||
            !client) {
            out_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        WAVEFORMATEX wfx{};
        wfx.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        wfx.nChannels = 2;
        wfx.nSamplesPerSec = kSampleRate;
        wfx.wBitsPerSample = 32;
        wfx.nBlockAlign = 8;
        wfx.nAvgBytesPerSec = kSampleRate * 8;

        constexpr DWORD kFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                                 AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                 AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, kFlags, 200000, 0, &wfx, nullptr))) {
            out_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        UINT32 buf_frames = 0;
        if (!evt || FAILED(client->SetEventHandle(evt)) ||
            FAILED(client->GetBufferSize(&buf_frames)) || buf_frames == 0 ||
            FAILED(client->GetService(__uuidof(IAudioRenderClient),
                                      reinterpret_cast<void**>(&render))) ||
            !render) {
            out_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        BYTE* data = nullptr;
        if (SUCCEEDED(render->GetBuffer(buf_frames, &data))) {
            std::memset(data, 0, size_t(buf_frames) * 8u);
            render->ReleaseBuffer(buf_frames, AUDCLNT_BUFFERFLAGS_SILENT);
        }

        if (FAILED(client->Start())) {
            out_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        DWORD task_idx = 0;
        avrt = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task_idx);
        out_active_.store(true, std::memory_order_release);
        out_ready_.store(1, std::memory_order_release);

        std::vector<float> mono;
        while (!stop_flag_.load(std::memory_order_acquire)) {
            const DWORD w = WaitForSingleObject(evt, 50);
            if (stop_flag_.load(std::memory_order_acquire)) break;
            if (w != WAIT_OBJECT_0 && w != WAIT_TIMEOUT) break;

            UINT32 padding = 0;
            if (FAILED(client->GetCurrentPadding(&padding)) || padding >= buf_frames) continue;
            const UINT32 avail = buf_frames - padding;

            BYTE* out_bytes = nullptr;
            if (FAILED(render->GetBuffer(avail, &out_bytes)) || !out_bytes) continue;

            mono.assign(avail, 0.0f);
            if (on_headphones_) {
                on_headphones_(mono.data(), int(avail));
            }
            auto* dst = reinterpret_cast<float*>(out_bytes);
            for (UINT32 i = 0; i < avail; ++i) {
                dst[2 * i + 0] = mono[i];
                dst[2 * i + 1] = mono[i];
            }
            render->ReleaseBuffer(avail, 0);
        }
        cleanup();
    }

    void capture_loop() {
        ComScope com;
        IMMDeviceEnumerator* enumerator = nullptr;
        IMMDevice* device = nullptr;
        IAudioClient* client = nullptr;
        IAudioCaptureClient* capture = nullptr;
        HANDLE evt = nullptr;
        HANDLE avrt = nullptr;

        auto cleanup = [&]() {
            if (client) client->Stop();
            if (avrt) AvRevertMmThreadCharacteristics(avrt);
            if (evt) CloseHandle(evt);
            if (capture) capture->Release();
            if (client) client->Release();
            if (device) device->Release();
            if (enumerator) enumerator->Release();
            in_active_.store(false, std::memory_order_release);
        };

        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void**>(&enumerator))) ||
            !enumerator) {
            in_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        HRESULT hr = E_FAIL;
        if (!mic_id_.empty() && mic_id_ != "default") {
            const std::wstring wid = utf8_to_wide(mic_id_);
            hr = enumerator->GetDevice(wid.c_str(), &device);
        } else {
            hr = enumerator->GetDefaultAudioEndpoint(eCapture, eCommunications, &device);
            if (FAILED(hr) || !device) {
                hr = enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device);
            }
        }
        if (FAILED(hr) || !device) {
            in_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&client))) ||
            !client) {
            in_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        WAVEFORMATEX wfx{};
        wfx.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        wfx.nChannels = 1;
        wfx.nSamplesPerSec = kSampleRate;
        wfx.wBitsPerSample = 32;
        wfx.nBlockAlign = 4;
        wfx.nAvgBytesPerSec = kSampleRate * 4;

        constexpr DWORD kFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                                 AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                 AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, kFlags, 200000, 0, &wfx, nullptr))) {
            in_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!evt || FAILED(client->SetEventHandle(evt)) ||
            FAILED(client->GetService(__uuidof(IAudioCaptureClient),
                                      reinterpret_cast<void**>(&capture))) ||
            !capture || FAILED(client->Start())) {
            in_ready_.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        DWORD task_idx = 0;
        avrt = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task_idx);
        in_active_.store(true, std::memory_order_release);
        in_ready_.store(1, std::memory_order_release);

        std::vector<float> silence;
        while (!stop_flag_.load(std::memory_order_acquire)) {
            const DWORD w = WaitForSingleObject(evt, 50);
            if (stop_flag_.load(std::memory_order_acquire)) break;
            if (w != WAIT_OBJECT_0 && w != WAIT_TIMEOUT) break;

            UINT32 pkt_len = 0;
            while (SUCCEEDED(capture->GetNextPacketSize(&pkt_len)) && pkt_len > 0) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
                if (frames > 0 && on_mic_) {
                    if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) || !data) {
                        silence.assign(frames, 0.0f);
                        on_mic_(silence.data(), int(frames));
                    } else {
                        on_mic_(reinterpret_cast<const float*>(data), int(frames));
                    }
                }
                capture->ReleaseBuffer(frames);
            }
        }
        cleanup();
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
    std::atomic<int> in_ready_{0};
    std::atomic<int> out_ready_{0};
};

void enum_flow(IMMDeviceEnumerator* enumerator, EDataFlow flow, int32_t is_input,
               std::vector<LviAudioDevice>& out) {
    std::string def_id;
    IMMDevice* def_dev = nullptr;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, &def_dev)) && def_dev) {
        LPWSTR wid = nullptr;
        if (SUCCEEDED(def_dev->GetId(&wid)) && wid) {
            def_id = wide_to_utf8(wid);
            CoTaskMemFree(wid);
        }
        def_dev->Release();
    }

    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT count = 0;
        col->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* dev = nullptr;
            if (FAILED(col->Item(i, &dev)) || !dev) continue;

            LviAudioDevice item{};
            LPWSTR wid = nullptr;
            if (SUCCEEDED(dev->GetId(&wid)) && wid) {
                detail::copy_cstr(item.id, wide_to_utf8(wid));
                CoTaskMemFree(wid);
            }
            IPropertyStore* props = nullptr;
            if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props)) && props) {
                PROPVARIANT pv;
                PropVariantInit(&pv);
                if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &pv)) &&
                    pv.vt == VT_LPWSTR && pv.pwszVal) {
                    detail::copy_cstr(item.name, wide_to_utf8(pv.pwszVal));
                }
                PropVariantClear(&pv);
                props->Release();
            }
            if (item.name[0] == '\0') detail::copy_cstr(item.name, item.id);
            item.is_input = is_input;
            item.is_default = (!def_id.empty() && def_id == item.id) ? 1 : 0;
            item.sample_rate = IDuplexAudioIo::kSampleRate;
            item.channels = is_input ? 1 : 2;
            out.push_back(item);
            dev->Release();
        }
        col->Release();
    }
}

}  // namespace

std::vector<LviAudioDevice> IDuplexAudioIo::list_devices() {
    std::vector<LviAudioDevice> out;
    ComScope com;
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void**>(&enumerator))) ||
        !enumerator) {
        return out;
    }
    enum_flow(enumerator, eCapture, 1, out);
    enum_flow(enumerator, eRender, 0, out);
    enumerator->Release();
    return out;
}

std::unique_ptr<IDuplexAudioIo> IDuplexAudioIo::create() {
    return std::make_unique<DuplexAudioWin32>();
}

}  // namespace lvi

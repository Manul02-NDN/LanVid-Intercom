#include <jni.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <lanvid/lanvid_sdk.h>

#include "audio/voice_dsp.hpp"

namespace {

struct MobileClientState {
    std::mutex mu;
    LvTallyIntercomHandle* sdk = nullptr;
    lvi::VoiceDsp dsp;
    bool initialized = false;

    std::atomic<bool> talk_active{false};
    std::atomic<bool> listen_muted{false};
    std::atomic<float> tx_peak_dbfs{-120.0f};
    std::atomic<float> rx_peak_dbfs{-120.0f};

    std::mutex cb_mu;
    uint8_t tally_state = 0;
    bool rec_trigger = false;
    std::string assigned_label;
    LV_IntercomGroupSync last_group_sync{};
};

MobileClientState g_state;

void on_tally_cb(const LV_TallyState* st, void* /*user*/) {
    if (!st) return;
    std::lock_guard<std::mutex> lk(g_state.cb_mu);
    g_state.tally_state = st->tally_state <= 2 ? st->tally_state : 0;
    g_state.rec_trigger = (st->flags & 0x01u) != 0;
    if (st->camera_label[0] != '\0') g_state.assigned_label = st->camera_label;
}

void on_group_sync_cb(const LV_IntercomGroupSync* gs, void* /*user*/) {
    if (!gs) return;
    std::lock_guard<std::mutex> lk(g_state.cb_mu);
    g_state.last_group_sync = *gs;
}

std::string jstring_to_utf8(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* raw = env->GetStringUTFChars(s, nullptr);
    std::string out = raw ? raw : "";
    if (raw) env->ReleaseStringUTFChars(s, raw);
    return out;
}

}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_lanvid_intercom_IntercomNative_nativeConnect(
    JNIEnv* env, jobject /*thiz*/, jstring jIp, jint port, jint cameraId, jstring jLabel,
    jint bitrateKbps, jint frameMs, jboolean inbandFec, jboolean dtx, jboolean wifiRedundancy) {
    const std::string ip = jstring_to_utf8(env, jIp);
    const std::string label = jstring_to_utf8(env, jLabel);
    if (ip.empty()) return JNI_FALSE;

    std::lock_guard<std::mutex> lk(g_state.mu);
    if (!g_state.initialized) {
        if (lv_init() < 0) return JNI_FALSE;
        g_state.initialized = true;
    }
    if (g_state.sdk) {
        lv_camera_set_tally_callback(g_state.sdk, nullptr, nullptr);
        lv_intercom_set_group_sync_callback(g_state.sdk, nullptr, nullptr);
        lv_tally_intercom_destroy(g_state.sdk);
        g_state.sdk = nullptr;
    }

    const uint16_t use_port = (port > 0 && port <= 65535) ? uint16_t(port) : 5024;
    const uint32_t cid = cameraId > 0 ? uint32_t(cameraId) : 100001u;
    LvTallyIntercomHandle* h =
        lv_tally_intercom_create_camera(ip.c_str(), use_port, cid, label.empty() ? "Android OP" : label.c_str());
    if (!h) return JNI_FALSE;

    lv_intercom_set_voice_profile(h, std::clamp(int(bitrateKbps), 8, 64) * 1000,
                                  frameMs <= 10 ? 10 : 20, inbandFec ? 1 : 0, dtx ? 1 : 0);
    lv_tally_intercom_set_wifi_redundancy(h, wifiRedundancy ? 1 : 0, 1500);
    lv_camera_set_tally_callback(h, &on_tally_cb, nullptr);
    lv_intercom_set_group_sync_callback(h, &on_group_sync_cb, nullptr);

    g_state.dsp.reset();
    g_state.dsp.set_noise_gate(false, -48.0f);
    g_state.sdk = h;
    {
        std::lock_guard<std::mutex> clk(g_state.cb_mu);
        g_state.tally_state = 0;
        g_state.rec_trigger = false;
        g_state.assigned_label = label;
        std::memset(&g_state.last_group_sync, 0, sizeof(g_state.last_group_sync));
    }
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativeDisconnect(
    JNIEnv* /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lk(g_state.mu);
    if (g_state.sdk) {
        lv_camera_set_tally_callback(g_state.sdk, nullptr, nullptr);
        lv_intercom_set_group_sync_callback(g_state.sdk, nullptr, nullptr);
        lv_tally_intercom_destroy(g_state.sdk);
        g_state.sdk = nullptr;
    }
    g_state.talk_active.store(false, std::memory_order_relaxed);
    g_state.tx_peak_dbfs.store(-120.0f, std::memory_order_relaxed);
    g_state.rx_peak_dbfs.store(-120.0f, std::memory_order_relaxed);
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativePoll(
    JNIEnv* /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lk(g_state.mu);
    if (g_state.sdk) lv_tally_intercom_poll(g_state.sdk);
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativeSetState(
    JNIEnv* /*env*/, jobject /*thiz*/, jboolean talkActive, jboolean listenMuted, jfloat rxGain) {
    g_state.talk_active.store(talkActive != JNI_FALSE, std::memory_order_relaxed);
    g_state.listen_muted.store(listenMuted != JNI_FALSE, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(g_state.mu);
    if (g_state.sdk) {
        lv_intercom_set_state(g_state.sdk, talkActive ? 1 : 0, listenMuted ? 1 : 0, rxGain, 0.0f);
    }
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativeSetAudioConfig(
    JNIEnv* /*env*/, jobject /*thiz*/, jfloat micGain, jboolean nrEnabled, jfloat nrIntensity,
    jboolean speechClarity, jint bitrateKbps, jint frameMs, jboolean inbandFec, jboolean dtx,
    jboolean wifiRedundancy) {
    g_state.dsp.set_mic_gain(micGain);
    g_state.dsp.set_noise_suppressor(nrEnabled != JNI_FALSE, nrIntensity);
    g_state.dsp.set_speech_clarity(speechClarity != JNI_FALSE);
    std::lock_guard<std::mutex> lk(g_state.mu);
    if (g_state.sdk) {
        lv_intercom_set_voice_profile(g_state.sdk, std::clamp(int(bitrateKbps), 8, 64) * 1000,
                                      frameMs <= 10 ? 10 : 20, inbandFec ? 1 : 0, dtx ? 1 : 0);
        lv_tally_intercom_set_wifi_redundancy(g_state.sdk, wifiRedundancy ? 1 : 0, 1500);
    }
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativeTriggerChime(
    JNIEnv* /*env*/, jobject /*thiz*/) {
    g_state.dsp.trigger_chime();
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativeJoinGroup(
    JNIEnv* /*env*/, jobject /*thiz*/, jint groupId) {
    std::lock_guard<std::mutex> lk(g_state.mu);
    if (g_state.sdk) {
        lv_intercom_request_group_join(g_state.sdk, uint8_t(std::clamp(int(groupId), 0, 8)));
    }
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativeUpdateDeviceTelemetry(
    JNIEnv* /*env*/, jobject /*thiz*/, jint batteryPct, jint tempC) {
    std::lock_guard<std::mutex> lk(g_state.mu);
    if (g_state.sdk) {
        lv_tally_intercom_update_camera_telemetry(
            g_state.sdk, uint8_t(std::clamp(int(batteryPct), 0, 100)),
            int8_t(std::clamp(int(tempC), -20, 90)));
    }
}

JNIEXPORT void JNICALL Java_com_lanvid_intercom_IntercomNative_nativePushMicPcm(
    JNIEnv* env, jobject /*thiz*/, jfloatArray jSamples, jint frames) {
    if (!jSamples || frames <= 0) return;
    const int n = std::min<int>(int(frames), 1920);
    float buf[1920];
    env->GetFloatArrayRegion(jSamples, 0, n, buf);

    bool gate_open = true;
    bool chime_active = false;
    const float pk = g_state.dsp.process_mic(buf, n, gate_open, chime_active);
    g_state.tx_peak_dbfs.store(pk, std::memory_order_relaxed);

    if (g_state.talk_active.load(std::memory_order_relaxed) || chime_active) {
        std::lock_guard<std::mutex> lk(g_state.mu);
        if (g_state.sdk) {
            if (chime_active && !g_state.talk_active.load(std::memory_order_relaxed)) {
                lv_intercom_set_state(g_state.sdk, 1,
                                      g_state.listen_muted.load(std::memory_order_relaxed) ? 1 : 0,
                                      1.0f, 0.0f);
            }
            lv_intercom_push_mic_pcm(g_state.sdk, buf, n);
        }
    }
}

JNIEXPORT jint JNICALL Java_com_lanvid_intercom_IntercomNative_nativePullRxPcm(
    JNIEnv* env, jobject /*thiz*/, jfloatArray jOut, jint frames) {
    if (!jOut || frames <= 0) return 0;
    const int n = std::min<int>(int(frames), 1920);
    float buf[1920]{};
    int got = 0;
    if (!g_state.listen_muted.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lk(g_state.mu);
        if (g_state.sdk) {
            got = lv_intercom_pull_rx_pcm(g_state.sdk, buf, n);
        }
    }
    float pk = 0.0f;
    for (int i = 0; i < n; ++i) pk = std::max(pk, std::fabs(buf[i]));
    const float db = (pk > 1e-6f) ? std::max(-120.0f, 20.0f * std::log10(pk)) : -120.0f;
    g_state.rx_peak_dbfs.store(db, std::memory_order_relaxed);
    env->SetFloatArrayRegion(jOut, 0, n, buf);
    return got;
}

JNIEXPORT jstring JNICALL Java_com_lanvid_intercom_IntercomNative_nativeGetSnapshot(
    JNIEnv* env, jobject /*thiz*/) {
    LV_IntercomStats st{};
    LV_IntercomVoiceMetrics vm{};
    {
        std::lock_guard<std::mutex> lk(g_state.mu);
        if (g_state.sdk) {
            lv_tally_intercom_get_stats(g_state.sdk, &st);
            lv_intercom_get_voice_metrics(g_state.sdk, &vm);
        }
    }
    uint8_t tally = 0;
    bool rec = false;
    std::string assigned;
    LV_IntercomGroupSync gs{};
    {
        std::lock_guard<std::mutex> clk(g_state.cb_mu);
        tally = g_state.tally_state;
        rec = g_state.rec_trigger;
        assigned = g_state.assigned_label;
        gs = g_state.last_group_sync;
    }

    auto sanitize = [](std::string s) {
        std::replace(s.begin(), s.end(), '|', '/');
        std::replace(s.begin(), s.end(), '~', '-');
        std::replace(s.begin(), s.end(), ';', ',');
        return s;
    };

    std::ostringstream os;
    // Header line: tally|rec|dir_speaking|tx_db|rx_db|nr_db|tx_bytes|rx_bytes|fec|plc|dup|br|fm|assigned|assigned_gid|allow_sw|partyline
    os << int(tally) << '|' << (rec ? 1 : 0) << '|' << int(st.director_speaking) << '|'
       << g_state.tx_peak_dbfs.load(std::memory_order_relaxed) << '|'
       << g_state.rx_peak_dbfs.load(std::memory_order_relaxed) << '|'
       << g_state.dsp.nr_reduction_db() << '|'
       << vm.tx_bytes << '|' << vm.rx_bytes << '|'
       << vm.fec_recovered << '|' << vm.plc_concealed << '|'
       << st.duplicates_dropped << '|' << (vm.bitrate_bps / 1000) << '|' << vm.frame_ms << '|'
       << sanitize(assigned) << '|'
       << int(gs.assigned_group_id) << '|'
       << ((gs.flags & LV_GROUP_SYNC_FLAG_ALLOW_SWITCH) ? 1 : 0) << '|'
       << ((gs.flags & LV_GROUP_SYNC_FLAG_PARTYLINE) ? 1 : 0) << ';';

    const int gc = std::min<int>(int(gs.group_count), LV_MAX_INTERCOM_GROUPS);
    for (int i = 0; i < gc; ++i) {
        const auto& e = gs.groups[i];
        if (e.id == 0) continue;
        if (i > 0) os << '|';
        os << int(e.id) << '~' << int(e.color_idx) << '~' << int(e.member_count) << '~'
           << int(e.speaking_count) << '~' << sanitize(std::string(e.name));
    }

    return env->NewStringUTF(os.str().c_str());
}

}  // extern "C"

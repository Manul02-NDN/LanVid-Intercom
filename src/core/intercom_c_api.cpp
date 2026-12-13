#include "lanvid_intercom/intercom_c_api.h"

#include <algorithm>
#include <cstring>
#include <new>

#include "audio/duplex_audio_io.hpp"
#include "config/config_store.hpp"
#include "core/intercom_engine.hpp"
#include "discovery/lan_advertiser.hpp"
#include "discovery/nic_manager.hpp"

struct LviHandle {
    lvi::IntercomEngine engine;
};

extern "C" {

void lvi_config_default(LviConfig* out_cfg) {
    if (!out_cfg) return;
    lvi::IntercomEngine::default_config(*out_cfg);
}

int lvi_get_runtime_info(LviRuntimeInfo* out_info) {
    if (!out_info) return LVI_ERR_INVALID_ARG;
    return int(lvi::IntercomEngine::runtime_info(*out_info));
}

int lvi_list_network_interfaces(LviNetInterface* out_list, int max_count, int include_disconnected) {
    const auto list = lvi::NicManager::list_interfaces(include_disconnected != 0);
    if (out_list && max_count > 0) {
        const int n = std::min<int>(int(list.size()), max_count);
        for (int i = 0; i < n; ++i) out_list[i] = list[size_t(i)];
        return n;
    }
    return int(list.size());
}

int lvi_list_audio_devices(LviAudioDevice* out_list, int max_count) {
    const auto list = lvi::IDuplexAudioIo::list_devices();
    if (out_list && max_count > 0) {
        const int n = std::min<int>(int(list.size()), max_count);
        for (int i = 0; i < n; ++i) out_list[i] = list[size_t(i)];
        return n;
    }
    return int(list.size());
}

int lvi_scan_lan_desks(int timeout_ms, uint16_t discovery_port, LviDiscoveredDesk* out_desks,
                       int max_desks) {
    const auto list = lvi::LanAdvertiser::scan_desks(timeout_ms, discovery_port);
    if (out_desks && max_desks > 0) {
        const int n = std::min<int>(int(list.size()), max_desks);
        for (int i = 0; i < n; ++i) out_desks[i] = list[size_t(i)];
        return n;
    }
    return int(list.size());
}

int lvi_load_config(const char* path, LviConfig* inout_cfg) {
    if (!inout_cfg) return LVI_ERR_INVALID_ARG;
    return lvi::ConfigStore::load(path ? path : "", *inout_cfg) ? LVI_OK : LVI_ERR_CONFIG_IO;
}

int lvi_save_config(const char* path, const LviConfig* cfg) {
    if (!cfg) return LVI_ERR_INVALID_ARG;
    return lvi::ConfigStore::save(path ? path : "", *cfg) ? LVI_OK : LVI_ERR_CONFIG_IO;
}

LviHandle* lvi_create(void) { return new (std::nothrow) LviHandle(); }
void lvi_destroy(LviHandle* handle) { delete handle; }

int lvi_start(LviHandle* handle, const LviConfig* cfg) {
    if (!handle || !cfg) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.start(*cfg));
}

void lvi_stop(LviHandle* handle) {
    if (handle) handle->engine.stop();
}

int lvi_is_running(LviHandle* handle) { return (handle && handle->engine.is_running()) ? 1 : 0; }

int lvi_get_config(LviHandle* handle, LviConfig* out_cfg) {
    if (!handle || !out_cfg) return LVI_ERR_INVALID_ARG;
    *out_cfg = handle->engine.config();
    return LVI_OK;
}

void lvi_set_ptt(LviHandle* handle, int held) {
    if (handle) handle->engine.set_ptt(held != 0);
}
void lvi_set_latch(LviHandle* handle, int enabled) {
    if (handle) handle->engine.set_latch(enabled != 0);
}
void lvi_set_mic_mute(LviHandle* handle, int muted) {
    if (handle) handle->engine.set_mic_mute(muted != 0);
}
void lvi_set_listen_mute(LviHandle* handle, int muted) {
    if (handle) handle->engine.set_listen_mute(muted != 0);
}
void lvi_set_mic_gain(LviHandle* handle, float gain) {
    if (handle) handle->engine.set_mic_gain(gain);
}
void lvi_set_rx_volume(LviHandle* handle, float volume) {
    if (handle) handle->engine.set_rx_volume(volume);
}
void lvi_set_sidetone_gain(LviHandle* handle, float gain) {
    if (handle) handle->engine.set_sidetone_gain(gain);
}
void lvi_set_noise_gate(LviHandle* handle, int enabled, float threshold_db) {
    if (handle) handle->engine.set_noise_gate(enabled != 0, threshold_db);
}
void lvi_set_director_nr(LviHandle* handle, int enabled, float intensity) {
    if (handle) handle->engine.set_director_nr(enabled != 0, intensity);
}
void lvi_set_cameras_global_nr(LviHandle* handle, int enabled, float intensity) {
    if (handle) handle->engine.set_cameras_global_nr(enabled != 0, intensity);
}
void lvi_apply_global_nr_to_all_channels(LviHandle* handle) {
    if (handle) handle->engine.apply_global_nr_to_all_channels();
}
void lvi_set_auto_ducking_db(LviHandle* handle, float ducking_db) {
    if (handle) handle->engine.set_auto_ducking_db(ducking_db);
}
void lvi_trigger_call_chime(LviHandle* handle) {
    if (handle) handle->engine.trigger_call_chime();
}
int lvi_set_audio_devices(LviHandle* handle, const char* mic_device_id,
                          const char* headphones_device_id) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_audio_devices(mic_device_id ? mic_device_id : "",
                                                headphones_device_id ? headphones_device_id : ""));
}
void lvi_set_wifi_redundancy(LviHandle* handle, int enabled, uint32_t stagger_us) {
    if (handle) handle->engine.set_wifi_redundancy(enabled != 0, stagger_us);
}
void lvi_set_exclusive_pgm_tally(LviHandle* handle, int enabled) {
    if (handle) handle->engine.set_exclusive_pgm_tally(enabled != 0);
}

void lvi_set_chime_enabled(LviHandle* handle, int enabled) {
    if (handle) handle->engine.set_chime_enabled(enabled != 0);
}

void lvi_set_all_call(LviHandle* handle, int enabled) {
    if (handle) handle->engine.set_all_call(enabled != 0);
}
void lvi_set_partyline_talk(LviHandle* handle, int group, int enabled) {
    if (handle) handle->engine.set_partyline_talk(LviPartylineGroup(group), enabled != 0);
}
int lvi_list_groups(LviHandle* handle, LviGroupInfo* out_groups, int max_count) {
    if (!handle) return 0;
    const auto list = handle->engine.list_groups();
    if (out_groups && max_count > 0) {
        const int n = std::min<int>(int(list.size()), max_count);
        for (int i = 0; i < n; ++i) out_groups[i] = list[size_t(i)];
        return n;
    }
    return int(list.size());
}
int lvi_create_group(LviHandle* handle, const char* name, uint8_t color_idx,
                     int partyline_enabled) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return handle->engine.create_group(name ? name : "", color_idx, partyline_enabled != 0);
}
int lvi_update_group(LviHandle* handle, uint8_t group_id, const char* name, uint8_t color_idx,
                     int partyline_enabled) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.update_group(group_id, name ? name : "", color_idx,
                                           partyline_enabled != 0));
}
int lvi_delete_group(LviHandle* handle, uint8_t group_id) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.delete_group(group_id));
}
int lvi_set_group_talk(LviHandle* handle, uint8_t group_id, int enabled) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_group_talk(group_id, enabled != 0));
}
void lvi_set_allow_client_group_switch(LviHandle* handle, int allow) {
    if (handle) handle->engine.set_allow_client_group_switch(allow != 0);
}
void lvi_set_voice_profile(LviHandle* handle, int bitrate_kbps, int frame_ms, int inband_fec,
                           int dtx, int speech_clarity_boost) {
    if (handle) {
        handle->engine.set_voice_profile(bitrate_kbps, frame_ms, inband_fec != 0, dtx != 0,
                                         speech_clarity_boost != 0);
    }
}
int lvi_set_channel_talk(LviHandle* handle, uint32_t slot, int talk_latched) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_talk(slot, talk_latched != 0));
}
int lvi_set_channel_momentary_talk(LviHandle* handle, uint32_t slot, int held) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_momentary_talk(slot, held != 0));
}
int lvi_set_channel_listen(LviHandle* handle, uint32_t slot, int listen) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_listen(slot, listen != 0));
}
int lvi_set_channel_group(LviHandle* handle, uint32_t slot, int group) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_group(slot, group));
}
int lvi_set_channel_label(LviHandle* handle, uint32_t slot, const char* label) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_label(slot, label ? label : ""));
}
int lvi_set_channel_tally(LviHandle* handle, uint32_t slot, uint8_t tally_state, int rec_trigger) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_tally(slot, tally_state, rec_trigger != 0));
}
int lvi_set_channel_nr(LviHandle* handle, uint32_t slot, int enabled, float intensity,
                       int is_custom) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.set_channel_nr(slot, enabled != 0, intensity, is_custom != 0));
}
int lvi_sync_channel_badge(LviHandle* handle, uint32_t slot) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.sync_channel_badge(slot));
}

void lvi_beltpack_update_telemetry(LviHandle* handle, uint8_t battery_pct, int8_t temp_c) {
    if (handle) handle->engine.beltpack_update_telemetry(battery_pct, temp_c);
}
int lvi_beltpack_join_group(LviHandle* handle, uint8_t group_id) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return int(handle->engine.beltpack_join_group(group_id));
}

int lvi_inject_mic_pcm(LviHandle* handle, const float* samples, int frames) {
    if (!handle) return LVI_ERR_INVALID_ARG;
    return handle->engine.inject_mic_pcm(samples, frames);
}
int lvi_pull_rx_pcm(LviHandle* handle, float* out_samples, int frames) {
    if (!handle) return 0;
    return handle->engine.pull_rx_pcm(out_samples, frames);
}

int lvi_list_channels(LviHandle* handle, LviChannelInfo* out_channels, int max_count) {
    if (!handle) return 0;
    const auto list = handle->engine.list_channels();
    if (out_channels && max_count > 0) {
        const int n = std::min<int>(int(list.size()), max_count);
        for (int i = 0; i < n; ++i) out_channels[i] = list[size_t(i)];
        return n;
    }
    return int(list.size());
}

int lvi_get_telemetry(LviHandle* handle, LviTelemetry* out_telemetry) {
    if (!handle || !out_telemetry) return LVI_ERR_INVALID_ARG;
    *out_telemetry = handle->engine.telemetry();
    return LVI_OK;
}

int lvi_get_connection_qr_uri(LviHandle* handle, char* out_buf, size_t cap) {
    if (!handle || !out_buf || cap == 0) return LVI_ERR_INVALID_ARG;
    const std::string uri = handle->engine.connection_qr_uri();
    const size_t n = std::min(uri.size(), cap - 1);
    std::memcpy(out_buf, uri.data(), n);
    out_buf[n] = '\0';
    return LVI_OK;
}

void lvi_set_event_callback(LviHandle* handle, LviEventCallback cb, void* user_data) {
    if (handle) handle->engine.set_event_callback(cb, user_data);
}

int lvi_poll_event(LviHandle* handle, LviEvent* out_event) {
    if (!handle || !out_event) return 0;
    return handle->engine.poll_event(*out_event);
}

}  // extern "C"

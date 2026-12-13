#pragma once

#include <optional>
#include <string>
#include <vector>

#include "intercom_c_api.h"

namespace lvi {

class Intercom {
public:
    Intercom() : handle_(lvi_create()) {}
    ~Intercom() {
        if (handle_) lvi_destroy(handle_);
    }

    Intercom(const Intercom&) = delete;
    Intercom& operator=(const Intercom&) = delete;

    static LviConfig default_config() {
        LviConfig cfg{};
        lvi_config_default(&cfg);
        return cfg;
    }

    static LviRuntimeInfo runtime_info() {
        LviRuntimeInfo info{};
        lvi_get_runtime_info(&info);
        return info;
    }

    static std::vector<LviNetInterface> list_network_interfaces(bool include_disconnected = false) {
        std::vector<LviNetInterface> out(64);
        const int n = lvi_list_network_interfaces(out.data(), int(out.size()), include_disconnected ? 1 : 0);
        out.resize(size_t(n > 0 ? n : 0));
        return out;
    }

    static std::vector<LviAudioDevice> list_audio_devices() {
        std::vector<LviAudioDevice> out(64);
        const int n = lvi_list_audio_devices(out.data(), int(out.size()));
        out.resize(size_t(n > 0 ? n : 0));
        return out;
    }

    static std::vector<LviDiscoveredDesk> scan_lan_desks(int timeout_ms = 350, uint16_t port = 0) {
        std::vector<LviDiscoveredDesk> out(32);
        const int n = lvi_scan_lan_desks(timeout_ms, port, out.data(), int(out.size()));
        out.resize(size_t(n > 0 ? n : 0));
        return out;
    }

    int start(const LviConfig& cfg) { return lvi_start(handle_, &cfg); }
    void stop() { lvi_stop(handle_); }
    bool is_running() const { return lvi_is_running(handle_) != 0; }

    LviConfig config() const {
        LviConfig cfg{};
        lvi_get_config(handle_, &cfg);
        return cfg;
    }

    bool save_config(const std::string& path = "") const {
        LviConfig cfg = config();
        return lvi_save_config(path.empty() ? nullptr : path.c_str(), &cfg) == LVI_OK;
    }

    void set_ptt(bool held) { lvi_set_ptt(handle_, held ? 1 : 0); }
    void set_latch(bool enabled) { lvi_set_latch(handle_, enabled ? 1 : 0); }
    void set_mic_mute(bool muted) { lvi_set_mic_mute(handle_, muted ? 1 : 0); }
    void set_listen_mute(bool muted) { lvi_set_listen_mute(handle_, muted ? 1 : 0); }
    void set_mic_gain(float g) { lvi_set_mic_gain(handle_, g); }
    void set_rx_volume(float v) { lvi_set_rx_volume(handle_, v); }
    void set_sidetone_gain(float g) { lvi_set_sidetone_gain(handle_, g); }
    void set_noise_gate(bool enabled, float db) { lvi_set_noise_gate(handle_, enabled ? 1 : 0, db); }
    void set_director_nr(bool enabled, float intensity) {
        lvi_set_director_nr(handle_, enabled ? 1 : 0, intensity);
    }
    void set_cameras_global_nr(bool enabled, float intensity) {
        lvi_set_cameras_global_nr(handle_, enabled ? 1 : 0, intensity);
    }
    void apply_global_nr_to_all_channels() { lvi_apply_global_nr_to_all_channels(handle_); }
    void set_auto_ducking_db(float db) { lvi_set_auto_ducking_db(handle_, db); }
    void set_chime_enabled(bool enabled) { lvi_set_chime_enabled(handle_, enabled ? 1 : 0); }
    void trigger_call_chime() { lvi_trigger_call_chime(handle_); }
    int set_audio_devices(const std::string& mic_id, const std::string& hp_id) {
        return lvi_set_audio_devices(handle_, mic_id.c_str(), hp_id.c_str());
    }
    void set_wifi_redundancy(bool enabled, uint32_t stagger_us = 1500) {
        lvi_set_wifi_redundancy(handle_, enabled ? 1 : 0, stagger_us);
    }
    void set_exclusive_pgm_tally(bool enabled) {
        lvi_set_exclusive_pgm_tally(handle_, enabled ? 1 : 0);
    }

    void set_all_call(bool enabled) { lvi_set_all_call(handle_, enabled ? 1 : 0); }
    void set_partyline_talk(LviPartylineGroup group, bool enabled) {
        lvi_set_partyline_talk(handle_, int(group), enabled ? 1 : 0);
    }
    std::vector<LviGroupInfo> list_groups() const {
        std::vector<LviGroupInfo> out(LVI_MAX_GROUPS);
        const int n = lvi_list_groups(handle_, out.data(), int(out.size()));
        out.resize(size_t(n > 0 ? n : 0));
        return out;
    }
    int create_group(const std::string& name, uint8_t color_idx, bool partyline_enabled = true) {
        return lvi_create_group(handle_, name.c_str(), color_idx, partyline_enabled ? 1 : 0);
    }
    int update_group(uint8_t group_id, const std::string& name, uint8_t color_idx,
                     bool partyline_enabled) {
        return lvi_update_group(handle_, group_id, name.c_str(), color_idx,
                                partyline_enabled ? 1 : 0);
    }
    int delete_group(uint8_t group_id) { return lvi_delete_group(handle_, group_id); }
    int set_group_talk(uint8_t group_id, bool enabled) {
        return lvi_set_group_talk(handle_, group_id, enabled ? 1 : 0);
    }
    void set_allow_client_group_switch(bool allow) {
        lvi_set_allow_client_group_switch(handle_, allow ? 1 : 0);
    }
    void set_voice_profile(int bitrate_kbps, int frame_ms, bool inband_fec, bool dtx,
                           bool speech_clarity_boost) {
        lvi_set_voice_profile(handle_, bitrate_kbps, frame_ms, inband_fec ? 1 : 0, dtx ? 1 : 0,
                              speech_clarity_boost ? 1 : 0);
    }
    int set_channel_talk(uint32_t slot, bool talk) {
        return lvi_set_channel_talk(handle_, slot, talk ? 1 : 0);
    }
    int set_channel_momentary_talk(uint32_t slot, bool held) {
        return lvi_set_channel_momentary_talk(handle_, slot, held ? 1 : 0);
    }
    int set_channel_listen(uint32_t slot, bool listen) {
        return lvi_set_channel_listen(handle_, slot, listen ? 1 : 0);
    }
    int set_channel_group(uint32_t slot, int group_id) {
        return lvi_set_channel_group(handle_, slot, group_id);
    }
    int set_channel_group(uint32_t slot, LviPartylineGroup group) {
        return lvi_set_channel_group(handle_, slot, int(group));
    }
    int set_channel_label(uint32_t slot, const std::string& label) {
        return lvi_set_channel_label(handle_, slot, label.c_str());
    }
    int set_channel_tally(uint32_t slot, LviTallyState tally, bool rec_trigger) {
        return lvi_set_channel_tally(handle_, slot, uint8_t(tally), rec_trigger ? 1 : 0);
    }
    int set_channel_nr(uint32_t slot, bool enabled, float intensity, bool is_custom) {
        return lvi_set_channel_nr(handle_, slot, enabled ? 1 : 0, intensity, is_custom ? 1 : 0);
    }
    int sync_channel_badge(uint32_t slot) { return lvi_sync_channel_badge(handle_, slot); }

    void beltpack_update_telemetry(uint8_t battery_pct, int8_t temp_c) {
        lvi_beltpack_update_telemetry(handle_, battery_pct, temp_c);
    }
    int beltpack_join_group(uint8_t group_id) {
        return lvi_beltpack_join_group(handle_, group_id);
    }

    int inject_mic_pcm(const float* samples, int frames) {
        return lvi_inject_mic_pcm(handle_, samples, frames);
    }
    int pull_rx_pcm(float* out_samples, int frames) {
        return lvi_pull_rx_pcm(handle_, out_samples, frames);
    }

    std::vector<LviChannelInfo> list_channels() const {
        std::vector<LviChannelInfo> out(LVI_MAX_CHANNELS);
        const int n = lvi_list_channels(handle_, out.data(), int(out.size()));
        out.resize(size_t(n > 0 ? n : 0));
        return out;
    }

    LviTelemetry telemetry() const {
        LviTelemetry t{};
        lvi_get_telemetry(handle_, &t);
        return t;
    }

    std::string connection_qr_uri() const {
        char buf[512]{};
        if (lvi_get_connection_qr_uri(handle_, buf, sizeof(buf)) == LVI_OK) {
            return std::string(buf);
        }
        return {};
    }

    std::optional<LviEvent> poll_event() {
        LviEvent ev{};
        if (lvi_poll_event(handle_, &ev) > 0) return ev;
        return std::nullopt;
    }

    LviHandle* raw_handle() const noexcept { return handle_; }

private:
    LviHandle* handle_ = nullptr;
};

}  // namespace lvi

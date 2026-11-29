#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "lanvid_intercom/intercom_types.h"

namespace lvi::ui {

enum class UiThemeMode { Dark = 0, Light = 1 };
enum class UiLang { Uk = 0, En = 1 };
enum class ActiveTab { Intercom = 0, Connections = 1, Monitoring = 2 };
enum class GroupFilter { All = 0, GroupA = 1, GroupB = 2, OnlineOnly = 3 };

struct TelemetrySample {
    float tx_kbps = 0.0f;
    float rx_kbps = 0.0f;
    float tx_peak_dbfs = -120.0f;
    float rx_peak_dbfs = -120.0f;
    uint32_t speaking_count = 0;
    bool dup_event = false;
};

class TelemetryHistory {
public:
    static constexpr size_t kCapacity = 240;  // 60 seconds @ 4 Hz

    void push(const TelemetrySample& s) {
        if (samples_.size() >= kCapacity) samples_.pop_front();
        samples_.push_back(s);
        if (s.dup_event) had_dup_ = true;
    }
    void reset() {
        samples_.clear();
        had_dup_ = false;
    }
    const std::deque<TelemetrySample>& samples() const noexcept { return samples_; }
    bool had_dup() const noexcept { return had_dup_; }

private:
    std::deque<TelemetrySample> samples_;
    bool had_dup_ = false;
};

struct AppLaunchOptions {
    UiThemeMode initial_theme = UiThemeMode::Dark;
    UiLang initial_lang = UiLang::Uk;
    ActiveTab initial_tab = ActiveTab::Intercom;
    int initial_role = -1;            // -1 = keep config
    uint16_t override_port = 0;
    std::string override_host;
    bool disable_audio = false;
    bool disable_config_io = false;
    bool allow_ephemeral_port = false;
};

struct AppState {
    UiThemeMode theme = UiThemeMode::Dark;
    UiLang lang = UiLang::Uk;
    ActiveTab tab = ActiveTab::Intercom;
    GroupFilter group_filter = GroupFilter::All;
    int group_filter_id = 0;  // 0 = All, -1 = OnlineOnly, 1..8 = specific isolated group ID
    float ui_scale = 1.0f;
    bool auto_save_config = true;

    LviRuntimeInfo runtime_info{};
    LviConfig config{};
    LviTelemetry telemetry{};
    std::vector<LviChannelInfo> channels;
    std::vector<LviGroupInfo> groups;
    std::vector<LviNetInterface> nics;
    std::vector<LviAudioDevice> audio_devices;
    std::vector<LviDiscoveredDesk> discovered_desks;
    std::string qr_uri;
    std::string local_lan_ip = "127.0.0.1";

    TelemetryHistory history;
    uint64_t last_sample_ms = 0;
    uint64_t prev_dup_drops = 0;

    // Editable UI fields
    char edit_desk_name[64] = "LanVid Intercom";
    char edit_studio_ip[64] = "127.0.0.1";
    int edit_intercom_port = 5024;
    int edit_discovery_port = 5025;
    int edit_studio_port = 5024;
    int edit_station_id = 1;
    char edit_station_label[32] = "OP 1";
    int edit_wifi_stagger_us = 1500;

    // Inline channel rename modal/popup state
    int renaming_slot = -1;
    char rename_buf[32]{};
    bool open_rename_popup = false;

    // Modals & scrolling
    bool show_qr_modal = false;
    bool show_manual_connect_modal = false;
    bool show_groups_modal = false;
    char new_group_name[24]{};
    int new_group_color = 0;
    bool new_group_partyline = true;
    float pending_monitoring_scroll_y = -1.0f;

    // Direct-talk hold tracking (click = latch toggle, hold >= 220 ms = momentary PTT)
    std::array<uint64_t, LVI_MAX_CHANNELS> talk_press_ms{};
    std::array<bool, LVI_MAX_CHANNELS> talk_is_down{};

    // Toast feedback
    std::string toast_text;
    uint64_t toast_until_ms = 0;
    bool toast_is_error = false;

    void show_toast(const std::string& msg, uint64_t now_ms, bool is_err = false) {
        toast_text = msg;
        toast_until_ms = now_ms + 2800ull;
        toast_is_error = is_err;
    }
};

}  // namespace lvi::ui

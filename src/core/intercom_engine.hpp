#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>

#include <lanvid/lanvid_sdk.h>

#include "audio/duplex_audio_io.hpp"
#include "audio/noise_suppressor.hpp"
#include "audio/voice_dsp.hpp"
#include "core/event_bus.hpp"
#include "discovery/lan_advertiser.hpp"
#include "discovery/mdns_advertiser.hpp"
#include "lanvid_intercom/intercom_types.h"

namespace lvi {

class IntercomEngine {
public:
    IntercomEngine();
    ~IntercomEngine();

    IntercomEngine(const IntercomEngine&) = delete;
    IntercomEngine& operator=(const IntercomEngine&) = delete;

    static void default_config(LviConfig& out_cfg);
    static LviErrorCode runtime_info(LviRuntimeInfo& out_info);

    LviErrorCode start(const LviConfig& cfg);
    void stop();
    bool is_running() const noexcept { return running_.load(std::memory_order_acquire); }
    LviConfig config() const;

    // Master controls
    void set_ptt(bool held);
    void set_latch(bool enabled);
    void set_mic_mute(bool muted);
    void set_listen_mute(bool muted);
    void set_mic_gain(float gain);
    void set_rx_volume(float volume);
    void set_sidetone_gain(float gain);
    void set_noise_gate(bool enabled, float threshold_db);
    void set_director_nr(bool enabled, float intensity);
    void set_cameras_global_nr(bool enabled, float intensity);
    void apply_global_nr_to_all_channels();
    void set_auto_ducking_db(float ducking_db);
    void set_chime_enabled(bool enabled);
    void trigger_call_chime();
    LviErrorCode set_audio_devices(const std::string& mic_id, const std::string& hp_id);
    void set_wifi_redundancy(bool enabled, uint32_t stagger_us);
    void set_exclusive_pgm_tally(bool enabled);

    // Director routing, isolated groups & tally
    void set_all_call(bool enabled);
    void set_partyline_talk(LviPartylineGroup group, bool enabled);
    std::vector<LviGroupInfo> list_groups() const;
    int create_group(const std::string& name, uint8_t color_idx, bool partyline_enabled);
    LviErrorCode update_group(uint8_t group_id, const std::string& name, uint8_t color_idx,
                              bool partyline_enabled);
    LviErrorCode delete_group(uint8_t group_id);
    LviErrorCode set_group_talk(uint8_t group_id, bool enabled);
    void set_allow_client_group_switch(bool allow);
    void set_voice_profile(int bitrate_kbps, int frame_ms, bool inband_fec, bool dtx,
                           bool speech_clarity_boost);
    LviErrorCode set_channel_talk(uint32_t slot, bool talk_latched);
    LviErrorCode set_channel_momentary_talk(uint32_t slot, bool held);
    LviErrorCode set_channel_listen(uint32_t slot, bool listen);
    LviErrorCode set_channel_group(uint32_t slot, int group_id);
    LviErrorCode set_channel_label(uint32_t slot, const std::string& label);
    LviErrorCode set_channel_tally(uint32_t slot, uint8_t tally_state, bool rec_trigger);
    LviErrorCode set_channel_nr(uint32_t slot, bool enabled, float intensity, bool is_custom);
    LviErrorCode sync_channel_badge(uint32_t slot);

    // Beltpack telemetry & dynamic group join
    void beltpack_update_telemetry(uint8_t battery_pct, int8_t temp_c);
    LviErrorCode beltpack_join_group(uint8_t group_id);

    // Direct 48 kHz mono float32 voice I/O (used by OS audio callbacks & headless tests)
    int inject_mic_pcm(const float* samples, int frames);
    int pull_rx_pcm(float* out_samples, int frames);

    // State & introspection
    std::vector<LviChannelInfo> list_channels() const;
    LviTelemetry telemetry() const;
    std::string connection_qr_uri() const;

    void set_event_callback(LviEventCallback cb, void* user_data);
    int poll_event(LviEvent& out_event);

private:
    struct ChannelSlot {
        uint32_t camera_id = 1;       // UI slot number (1..16)
        uint32_t sdk_camera_id = 0;   // Real remote camera_id (0 = unbound; 1..16 or 1000..999999 from iOS/Android/Beltpack)
        bool label_customized = false;
        std::string custom_label;     // User-edited slot name (persisted to config.json)
        std::string remote_label;     // Live label sent by connected camera/beltpack (never overwrites config)
        std::string label;            // Effective display label
        std::string address;
        uint8_t tally_state = LVI_TALLY_STANDBY;
        bool rec_trigger = false;
        bool talk_latched = false;
        bool talk_momentary = false;
        bool listen_from_op = true;
        uint8_t group = 1;  // 0 = Ungrouped/Director-only, 1..LVI_MAX_GROUPS = Isolated Group ID
        uint8_t battery_pct = 100;
        int8_t temp_c = 30;
        bool online = false;
        bool operator_speaking = false;
        float voice_peak_dbfs = -120.0f;
        uint64_t tally_tx_count = 0;
        uint64_t intercom_rx_pkts = 0;
        uint64_t intercom_tx_pkts = 0;
        uint8_t assigned_cam_number = 0;
        bool config_synced = false;
        std::string assigned_cam_tag;
        bool nr_enabled = true;
        bool nr_custom = false;
        float nr_intensity = 0.50f;
    };

    struct GroupSlot {
        bool active = false;
        uint8_t id = 0;  // 1..LVI_MAX_GROUPS
        uint8_t color_idx = 0;
        bool partyline_enabled = true;
        bool isolated = true;
        bool talk_active = false;
        std::string name;
    };

    static void on_sdk_tally(const LV_TallyState* state, void* user_data);
    static void on_sdk_vcfg(const LV_VideoConfigSync* cfg, void* user_data);
    static void on_sdk_group_sync(const LV_IntercomGroupSync* gs, void* user_data);

    void poll_loop();
    void process_director_audio_tick();
    void broadcast_group_sync_locked(uint32_t only_camera_id = 0);
    void sync_sdk_routing_locked();
    bool compute_effective_talk_locked(bool& out_effective_all_call) const;
    void start_audio_locked();
    void stop_audio_locked();

    mutable std::mutex api_mu_;
    mutable std::shared_mutex sdk_mu_;
    mutable std::mutex state_mu_;
    mutable std::mutex audio_mu_;
    mutable std::mutex mix_mu_;

    LviConfig cfg_{};
    bool sdk_initialized_ = false;
    LvTallyIntercomHandle* sdk_handle_ = nullptr;
    LanAdvertiser lan_adv_;
    MdnsAdvertiser mdns_adv_;
    std::unique_ptr<IDuplexAudioIo> audio_io_;
    VoiceDsp dsp_;
    std::array<SpectralNoiseSuppressor, LVI_MAX_CHANNELS> cam_ns_{};
    std::array<int, LVI_MAX_CHANNELS> cam_ns_tail_{};
    std::array<bool, LVI_MAX_CHANNELS> slot_tx_active_{};
    std::deque<float> director_tx_fifo_;
    std::deque<float> director_rx_ring_;
    std::deque<float> director_sidetone_fifo_;
    bool director_tx_primed_ = false;
    bool director_rx_primed_ = false;
    int director_rx_idle_ticks_ = 0;
    SpectralNoiseSuppressor fallback_rx_ns_;
    EventBus events_;

    std::thread poll_thread_;
    std::atomic<bool> stop_poll_{false};
    std::atomic<bool> running_{false};
    std::atomic<int32_t> state_{LVI_STATE_STOPPED};
    std::atomic<uint64_t> start_time_us_{0};

    // Routing & master states (guarded by state_mu_ or atomic mirrors for audio RT callback)
    std::array<ChannelSlot, LVI_MAX_CHANNELS> slots_{};
    std::array<GroupSlot, LVI_MAX_GROUPS> groups_{};
    bool allow_client_group_switch_ = true;
    uint32_t group_sync_rev_ = 1;
    bool ptt_held_ = false;
    bool latch_active_ = false;
    bool all_call_ = false;
    bool mic_muted_ = false;
    bool listen_muted_ = false;
    bool exclusive_pgm_tally_ = true;
    float rx_volume_ = 1.0f;
    float sidetone_gain_ = 0.0f;
    float auto_ducking_db_ = -12.0f;
    bool director_nr_enabled_ = true;
    float director_nr_intensity_ = 0.50f;
    bool cameras_nr_enabled_ = true;
    float cameras_nr_intensity_ = 0.50f;
    int voice_bitrate_kbps_ = 16;
    int voice_frame_ms_ = 20;
    bool voice_inband_fec_ = true;
    bool voice_dtx_ = false;
    bool speech_clarity_boost_ = true;

    std::atomic<int32_t> role_atomic_{LVI_ROLE_DIRECTOR};
    std::array<std::atomic<uint32_t>, LVI_MAX_CHANNELS> slot_sdk_id_atomic_{};
    std::array<std::atomic<bool>, LVI_MAX_CHANNELS> slot_listen_atomic_{};
    std::array<std::atomic<float>, LVI_MAX_CHANNELS> slot_post_nr_peak_atomic_{};
    std::atomic<bool> effective_talk_atomic_{false};
    std::atomic<bool> listen_muted_atomic_{false};
    std::atomic<float> rx_volume_atomic_{1.0f};
    std::atomic<float> sidetone_gain_atomic_{0.0f};
    std::atomic<float> tx_peak_dbfs_{-120.0f};
    std::atomic<float> rx_peak_dbfs_{-120.0f};
    std::atomic<bool> gate_open_atomic_{false};

    // Beltpack live state from studio
    uint8_t bp_tally_ = LVI_TALLY_STANDBY;
    bool bp_rec_trigger_ = false;
    uint32_t bp_tally_rev_ = 0;
    std::string bp_assigned_label_;
    uint8_t bp_group_id_ = 0;
    bool bp_allow_group_switch_ = true;
    bool bp_group_partyline_ = false;
    std::vector<LviGroupInfo> bp_groups_;

    // Rate tracking (updated in poll_loop)
    uint64_t rate_last_us_ = 0;
    uint64_t rate_prev_tx_bytes_ = 0;
    uint64_t rate_prev_rx_bytes_ = 0;
    uint64_t fec_recovered_ = 0;
    uint64_t plc_concealed_ = 0;
    double tx_kbps_ = 0.0;
    double rx_kbps_ = 0.0;
    float rx_smooth_gain_ = 1.0f;
};

}  // namespace lvi

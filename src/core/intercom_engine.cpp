#include "core/intercom_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

#include "common/util.hpp"
#include "discovery/nic_manager.hpp"

namespace lvi {

IntercomEngine::IntercomEngine() {
    default_config(cfg_);
    director_nr_enabled_ = (cfg_.director_nr_enabled != 0);
    director_nr_intensity_ = cfg_.director_nr_intensity;
    cameras_nr_enabled_ = (cfg_.cameras_nr_enabled != 0);
    cameras_nr_intensity_ = cfg_.cameras_nr_intensity;
    allow_client_group_switch_ = (cfg_.allow_client_group_switch != 0);
    voice_bitrate_kbps_ = cfg_.voice_bitrate_kbps;
    voice_frame_ms_ = cfg_.voice_frame_ms;
    voice_inband_fec_ = (cfg_.voice_inband_fec != 0);
    voice_dtx_ = (cfg_.voice_dtx != 0);
    speech_clarity_boost_ = (cfg_.speech_clarity_boost != 0);
    dsp_.set_noise_suppressor(director_nr_enabled_, director_nr_intensity_);
    dsp_.set_speech_clarity(speech_clarity_boost_);
    fallback_rx_ns_.set_enabled(cameras_nr_enabled_);
    fallback_rx_ns_.set_intensity(cameras_nr_intensity_);
    for (int g = 0; g < cfg_.group_count && g < LVI_MAX_GROUPS; ++g) {
        const auto& src = cfg_.groups[g];
        if (src.id >= 1 && src.id <= LVI_MAX_GROUPS) {
            auto& dst = groups_[size_t(src.id - 1)];
            dst.active = true;
            dst.id = src.id;
            dst.color_idx = src.color_idx % 8u;
            dst.partyline_enabled = (src.partyline_enabled != 0);
            dst.isolated = true;
            dst.talk_active = false;
            dst.name = src.name;
        }
    }
    for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
        slots_[i].camera_id = i + 1;
        slots_[i].label = cfg_.slot_labels[i];
        slots_[i].group = uint8_t(std::clamp(cfg_.slot_groups[i], 0, LVI_MAX_GROUPS));
        slots_[i].listen_from_op = true;
        slots_[i].nr_enabled = (cfg_.slot_nr_enabled[i] != 0);
        slots_[i].nr_intensity = cfg_.slot_nr_intensity[i];
        slots_[i].nr_custom = (cfg_.slot_nr_custom[i] != 0);
        cam_ns_[i].set_enabled(slots_[i].nr_enabled);
        cam_ns_[i].set_intensity(slots_[i].nr_intensity);
        slot_sdk_id_atomic_[i].store(0, std::memory_order_relaxed);
        slot_listen_atomic_[i].store(true, std::memory_order_relaxed);
        slot_post_nr_peak_atomic_[i].store(-120.0f, std::memory_order_relaxed);
    }
}

IntercomEngine::~IntercomEngine() {
    stop();
    if (sdk_initialized_) {
        lv_shutdown();
        sdk_initialized_ = false;
    }
}

void IntercomEngine::default_config(LviConfig& cfg) {
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.role = LVI_ROLE_DIRECTOR;
    detail::copy_cstr(cfg.desk_name, "LanVid Intercom");
    detail::copy_cstr(cfg.bind_ip, "0.0.0.0");
    cfg.intercom_port = 5024;
    cfg.discovery_port = 5025;
    cfg.video_discovery_port = 5023;
    cfg.allow_ephemeral_port = 0;
    cfg.enable_discovery = 1;
    cfg.enable_video_discovery = 0;
    cfg.enable_mdns = 1;

    detail::copy_cstr(cfg.studio_ip, "127.0.0.1");
    cfg.studio_port = 5024;
    cfg.station_id = 1;
    detail::copy_cstr(cfg.station_label, "OP 1");

    cfg.wifi_redundancy = 1;
    cfg.wifi_stagger_us = 1500;
    cfg.exclusive_pgm_tally = 1;
    cfg.chime_enabled = 1;

    cfg.enable_audio_io = 1;
    cfg.mic_gain = 1.0f;
    cfg.rx_volume = 1.0f;
    cfg.sidetone_gain = 0.0f;
    cfg.auto_ducking_db = -12.0f;
    cfg.noise_gate_enabled = 0;
    cfg.noise_gate_db = -48.0f;
    cfg.mic_muted = 0;
    cfg.listen_muted = 0;

    cfg.director_nr_enabled = 1;
    cfg.director_nr_intensity = 0.50f;
    cfg.cameras_nr_enabled = 1;
    cfg.cameras_nr_intensity = 0.50f;

    cfg.voice_bitrate_kbps = 16;
    cfg.voice_frame_ms = 20;
    cfg.voice_inband_fec = 1;
    cfg.voice_dtx = 0;
    cfg.speech_clarity_boost = 1;
    cfg.allow_client_group_switch = 1;
    cfg.group_count = 2;
    cfg.groups[0].id = 1;
    cfg.groups[0].color_idx = 2;  // Purple
    cfg.groups[0].partyline_enabled = 1;
    cfg.groups[0].isolated = 1;
    detail::copy_cstr(cfg.groups[0].name, "Group A");
    cfg.groups[1].id = 2;
    cfg.groups[1].color_idx = 3;  // Amber
    cfg.groups[1].partyline_enabled = 1;
    cfg.groups[1].isolated = 1;
    detail::copy_cstr(cfg.groups[1].name, "Group B");

    for (int i = 0; i < LVI_MAX_CHANNELS; ++i) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "CAM %d", i + 1);
        detail::copy_cstr(cfg.slot_labels[i], buf);
        cfg.slot_groups[i] = (i < 8) ? 1 : 2;
        cfg.slot_nr_enabled[i] = 1;
        cfg.slot_nr_intensity[i] = 0.50f;
        cfg.slot_nr_custom[i] = 0;
    }
}

LviErrorCode IntercomEngine::runtime_info(LviRuntimeInfo& out) {
    std::memset(&out, 0, sizeof(out));
    detail::copy_cstr(out.app_version, LVI_VERSION_STRING);
    detail::copy_cstr(out.platform_os, detail::current_platform_os());

    if (lv_init() < 0) return LVI_ERR_SDK_INIT;
    const char* ver = lv_get_version_string();
    detail::copy_cstr(out.sdk_version, ver ? ver : "unknown");
    out.sdk_abi_compatible =
        lv_check_abi_compatibility(LV_SDK_VERSION_MAJOR, LV_SDK_VERSION_MINOR) ? 1 : 0;
    const char* simd = lv_get_cpu_simd_info();
    detail::copy_cstr(out.simd_info, simd ? simd : "unknown");
    lv_shutdown();
    return LVI_OK;
}

void IntercomEngine::on_sdk_tally(const LV_TallyState* state, void* user_data) {
    auto* self = static_cast<IntercomEngine*>(user_data);
    if (!self || !state) return;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(self->state_mu_);
        changed = (self->bp_tally_ != state->tally_state) ||
                  (self->bp_rec_trigger_ != ((state->flags & 0x01u) != 0));
        self->bp_tally_ = state->tally_state <= 2 ? state->tally_state : 0;
        self->bp_rec_trigger_ = (state->flags & 0x01u) != 0;
        self->bp_tally_rev_ = state->revision;
        if (state->camera_label[0] != '\0') self->bp_assigned_label_ = state->camera_label;
    }
    if (changed) {
        const char* names[3] = {"Standby", "Preview", "Program ON AIR"};
        self->events_.emit(LVI_EVENT_TALLY_CHANGED, LviState(self->state_.load()), LVI_OK,
                           state->camera_id, names[state->tally_state <= 2 ? state->tally_state : 0]);
    }
}

void IntercomEngine::on_sdk_vcfg(const LV_VideoConfigSync* cfg, void* user_data) {
    auto* self = static_cast<IntercomEngine*>(user_data);
    if (!self || !cfg) return;
    if (cfg->assigned_cam_tag[0] != '\0') {
        std::lock_guard<std::mutex> lk(self->state_mu_);
        self->bp_assigned_label_ = cfg->assigned_cam_tag;
    }
}

void IntercomEngine::on_sdk_group_sync(const LV_IntercomGroupSync* gs, void* user_data) {
    auto* self = static_cast<IntercomEngine*>(user_data);
    if (!self || !gs) return;
    const int32_t role = self->role_atomic_.load(std::memory_order_acquire);
    if (role == LVI_ROLE_DIRECTOR) {
        if ((gs->flags & LV_GROUP_SYNC_FLAG_FROM_CLIENT) == 0) return;
        uint32_t changed_slot_cid = 0;
        {
            std::lock_guard<std::mutex> lk(self->state_mu_);
            if (!self->allow_client_group_switch_) return;
            const uint8_t req_gid = gs->assigned_group_id;
            if (req_gid != 0 &&
                (req_gid > LVI_MAX_GROUPS || !self->groups_[size_t(req_gid - 1)].active)) {
                return;
            }
            for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
                if (self->slots_[i].sdk_camera_id == gs->target_camera_id) {
                    self->slots_[i].group = req_gid;
                    changed_slot_cid = self->slots_[i].camera_id;
                    self->sync_sdk_routing_locked();
                    self->broadcast_group_sync_locked(0);
                    break;
                }
            }
        }
        if (changed_slot_cid != 0) {
            self->events_.emit(LVI_EVENT_GROUPS_CHANGED, LviState(self->state_.load()), LVI_OK,
                               changed_slot_cid, "Station switched isolated group");
        }
    } else {
        if ((gs->flags & LV_GROUP_SYNC_FLAG_FROM_CLIENT) != 0) return;
        {
            std::lock_guard<std::mutex> lk(self->state_mu_);
            self->bp_group_id_ = gs->assigned_group_id;
            self->bp_allow_group_switch_ = (gs->flags & LV_GROUP_SYNC_FLAG_ALLOW_SWITCH) != 0;
            self->bp_group_partyline_ = (gs->flags & LV_GROUP_SYNC_FLAG_PARTYLINE) != 0;
            self->bp_groups_.clear();
            const int cnt = std::min<int>(int(gs->group_count), LVI_MAX_GROUPS);
            for (int i = 0; i < cnt; ++i) {
                if (gs->groups[i].id == 0) continue;
                LviGroupInfo gi{};
                gi.id = gs->groups[i].id;
                gi.color_idx = gs->groups[i].color_idx % 8u;
                gi.partyline_enabled =
                    (gi.id == gs->assigned_group_id) ? (self->bp_group_partyline_ ? 1 : 0) : 1;
                gi.isolated = 1;
                gi.member_count = gs->groups[i].member_count;
                gi.speaking_count = gs->groups[i].speaking_count;
                detail::copy_cstr(gi.name, gs->groups[i].name);
                self->bp_groups_.push_back(gi);
            }
        }
        self->events_.emit(LVI_EVENT_GROUPS_CHANGED, LviState(self->state_.load()), LVI_OK, 0,
                           "Isolated groups updated from Director");
    }
}

LviErrorCode IntercomEngine::start(const LviConfig& cfg) {
    std::lock_guard<std::mutex> lk(api_mu_);
    if (running_.load(std::memory_order_acquire)) return LVI_ERR_ALREADY_RUNNING;

    if (!sdk_initialized_) {
        if (lv_init() < 0) {
            state_.store(LVI_STATE_ERROR, std::memory_order_release);
            events_.emit(LVI_EVENT_ERROR, LVI_STATE_ERROR, LVI_ERR_SDK_INIT, 0,
                         "Failed to initialize LanVidSDK");
            return LVI_ERR_SDK_INIT;
        }
        sdk_initialized_ = true;
    }
    if (!lv_check_abi_compatibility(LV_SDK_VERSION_MAJOR, LV_SDK_VERSION_MINOR)) {
        state_.store(LVI_STATE_ERROR, std::memory_order_release);
        events_.emit(LVI_EVENT_ERROR, LVI_STATE_ERROR, LVI_ERR_SDK_ABI, 0,
                     "LanVidSDK ABI version mismatch");
        return LVI_ERR_SDK_ABI;
    }

    state_.store(LVI_STATE_STARTING, std::memory_order_release);
    cfg_ = cfg;
    if (cfg_.desk_name[0] == '\0') detail::copy_cstr(cfg_.desk_name, "LanVid Intercom");
    if (cfg_.bind_ip[0] == '\0') detail::copy_cstr(cfg_.bind_ip, "0.0.0.0");
    if (cfg_.studio_ip[0] == '\0') detail::copy_cstr(cfg_.studio_ip, "127.0.0.1");
    if (cfg_.station_id < 1 || cfg_.station_id > LVI_MAX_CHANNELS) cfg_.station_id = 1;
    if (cfg_.station_label[0] == '\0') {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "OP %u", unsigned(cfg_.station_id));
        detail::copy_cstr(cfg_.station_label, buf);
    }
    cfg_.mic_gain = std::clamp(cfg_.mic_gain, 0.0f, 2.0f);
    cfg_.rx_volume = std::clamp(cfg_.rx_volume, 0.0f, 2.0f);
    cfg_.sidetone_gain = std::clamp(cfg_.sidetone_gain, 0.0f, 1.0f);
    cfg_.auto_ducking_db = std::clamp(cfg_.auto_ducking_db, -24.0f, 0.0f);
    cfg_.noise_gate_db = std::clamp(cfg_.noise_gate_db, -70.0f, -10.0f);
    cfg_.director_nr_intensity = std::clamp(cfg_.director_nr_intensity, 0.0f, 1.0f);
    cfg_.cameras_nr_intensity = std::clamp(cfg_.cameras_nr_intensity, 0.0f, 1.0f);
    cfg_.wifi_stagger_us = std::clamp<uint32_t>(cfg_.wifi_stagger_us ? cfg_.wifi_stagger_us : 1500u,
                                                250u, 10000u);
    cfg_.voice_bitrate_kbps =
        std::clamp(cfg_.voice_bitrate_kbps > 0 ? cfg_.voice_bitrate_kbps : 16, 8, 64);
    cfg_.voice_frame_ms = (cfg_.voice_frame_ms == 10) ? 10 : 20;

    dsp_.reset();
    dsp_.set_mic_gain(cfg_.mic_gain);
    dsp_.set_noise_gate(cfg_.noise_gate_enabled != 0, cfg_.noise_gate_db);
    dsp_.set_noise_suppressor(cfg_.director_nr_enabled != 0, cfg_.director_nr_intensity);
    dsp_.set_speech_clarity(cfg_.speech_clarity_boost != 0);
    role_atomic_.store(cfg_.role, std::memory_order_release);

    {
        std::lock_guard<std::mutex> mlk(mix_mu_);
        director_tx_fifo_.clear();
        director_rx_ring_.clear();
        director_sidetone_fifo_.clear();
        slot_tx_active_.fill(false);
    }

    {
        std::lock_guard<std::mutex> slk(state_mu_);
        ptt_held_ = false;
        latch_active_ = false;
        all_call_ = false;
        mic_muted_ = (cfg_.mic_muted != 0);
        listen_muted_ = (cfg_.listen_muted != 0);
        exclusive_pgm_tally_ = (cfg_.exclusive_pgm_tally != 0);
        rx_volume_ = cfg_.rx_volume;
        sidetone_gain_ = cfg_.sidetone_gain;
        auto_ducking_db_ = cfg_.auto_ducking_db;
        director_nr_enabled_ = (cfg_.director_nr_enabled != 0);
        director_nr_intensity_ = cfg_.director_nr_intensity;
        cameras_nr_enabled_ = (cfg_.cameras_nr_enabled != 0);
        cameras_nr_intensity_ = cfg_.cameras_nr_intensity;
        voice_bitrate_kbps_ = cfg_.voice_bitrate_kbps;
        voice_frame_ms_ = cfg_.voice_frame_ms;
        voice_inband_fec_ = (cfg_.voice_inband_fec != 0);
        voice_dtx_ = (cfg_.voice_dtx != 0);
        speech_clarity_boost_ = (cfg_.speech_clarity_boost != 0);
        allow_client_group_switch_ = (cfg_.allow_client_group_switch != 0);
        group_sync_rev_ = 1;

        for (auto& g : groups_) g = GroupSlot{};
        const int gcnt = std::clamp(cfg_.group_count, 0, LVI_MAX_GROUPS);
        for (int i = 0; i < gcnt; ++i) {
            const auto& src = cfg_.groups[i];
            if (src.id < 1 || src.id > LVI_MAX_GROUPS) continue;
            auto& dst = groups_[size_t(src.id - 1)];
            dst.active = true;
            dst.id = src.id;
            dst.color_idx = src.color_idx % 8u;
            dst.partyline_enabled = (src.partyline_enabled != 0);
            dst.isolated = true;
            dst.talk_active = false;
            dst.name = src.name[0] ? src.name : ("Group " + std::to_string(src.id));
        }

        bp_tally_ = LVI_TALLY_STANDBY;
        bp_rec_trigger_ = false;
        bp_tally_rev_ = 0;
        bp_assigned_label_ = cfg_.station_label;
        bp_group_id_ = 0;
        bp_allow_group_switch_ = true;
        bp_group_partyline_ = false;
        bp_groups_.clear();
        rate_last_us_ = detail::now_steady_us();
        rate_prev_tx_bytes_ = 0;
        rate_prev_rx_bytes_ = 0;
        fec_recovered_ = 0;
        plc_concealed_ = 0;
        tx_kbps_ = 0.0;
        rx_kbps_ = 0.0;
#ifdef LV_HAVE_PER_CAMERA_INTERCOM_RX
        rx_smooth_gain_ =
            listen_muted_ ? 0.0f : ((cfg_.role == LVI_ROLE_DIRECTOR) ? rx_volume_ : 1.0f);
#else
        rx_smooth_gain_ = listen_muted_ ? 0.0f : 1.0f;
#endif
        fallback_rx_ns_.reset();
        fallback_rx_ns_.set_enabled(cameras_nr_enabled_);
        fallback_rx_ns_.set_intensity(cameras_nr_intensity_);

        for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
            auto& s = slots_[i];
            s = ChannelSlot{};
            s.camera_id = i + 1;
            s.sdk_camera_id = 0;
            const std::string def_lbl = "CAM " + std::to_string(i + 1);
            const std::string cfg_lbl = cfg_.slot_labels[i][0] ? cfg_.slot_labels[i] : def_lbl;
            s.label_customized = (cfg_lbl != def_lbl);
            s.custom_label = s.label_customized ? cfg_lbl : std::string();
            s.remote_label.clear();
            s.label = cfg_lbl;
            const int req_g = std::clamp(cfg_.slot_groups[i], 0, LVI_MAX_GROUPS);
            s.group = (req_g >= 1 && groups_[size_t(req_g - 1)].active) ? uint8_t(req_g) : 0;
            s.listen_from_op = true;
            s.nr_custom = (cfg_.slot_nr_custom[i] != 0);
            s.nr_enabled = s.nr_custom ? (cfg_.slot_nr_enabled[i] != 0) : cameras_nr_enabled_;
            s.nr_intensity =
                s.nr_custom ? std::clamp(cfg_.slot_nr_intensity[i], 0.0f, 1.0f) : cameras_nr_intensity_;
            cfg_.slot_nr_enabled[i] = s.nr_enabled ? 1 : 0;
            cfg_.slot_nr_intensity[i] = s.nr_intensity;
            cfg_.slot_nr_custom[i] = s.nr_custom ? 1 : 0;

            cam_ns_[i].reset();
            cam_ns_[i].set_enabled(s.nr_enabled);
            cam_ns_[i].set_intensity(s.nr_intensity);
            cam_ns_tail_[i] = 0;
            slot_sdk_id_atomic_[i].store(0, std::memory_order_relaxed);
            slot_listen_atomic_[i].store(true, std::memory_order_relaxed);
            slot_post_nr_peak_atomic_[i].store(-120.0f, std::memory_order_relaxed);
        }
    }
    listen_muted_atomic_.store(cfg_.listen_muted != 0, std::memory_order_relaxed);
    rx_volume_atomic_.store(cfg_.rx_volume, std::memory_order_relaxed);
    sidetone_gain_atomic_.store(cfg_.sidetone_gain, std::memory_order_relaxed);
    tx_peak_dbfs_.store(-120.0f, std::memory_order_relaxed);
    rx_peak_dbfs_.store(-120.0f, std::memory_order_relaxed);

    // Create LanVidSDK TallyIntercomHandle
    LvTallyIntercomHandle* h = nullptr;
    if (cfg_.role == LVI_ROLE_DIRECTOR) {
        uint16_t try_port = cfg_.intercom_port;
        if (try_port == 0 && !cfg_.allow_ephemeral_port) try_port = 5024;
        h = lv_tally_intercom_create_studio(try_port);
        // Graceful fallback if primary intercom port is occupied (keeps OBS :5022 conflict-free)
        if (!h && !cfg_.allow_ephemeral_port) {
            const uint16_t fallback = (try_port == 5024) ? 5026 : 5024;
            h = lv_tally_intercom_create_studio(fallback);
        }
        if (!h) {
            state_.store(LVI_STATE_ERROR, std::memory_order_release);
            events_.emit(LVI_EVENT_ERROR, LVI_STATE_ERROR, LVI_ERR_SOCKET, 0,
                         "Failed to bind Director Intercom UDP port");
            return LVI_ERR_SOCKET;
        }
    } else {
        const uint16_t sp = cfg_.studio_port ? cfg_.studio_port : 5024;
        // Generate unique non-colliding camera_id (100000..999999) so multiple Beltpacks with
        // default station_id=1 never overwrite each other on the Director Desk!
        std::random_device rd;
        const uint32_t unique_cid =
            100000u + ((rd() ^ uint32_t(detail::now_steady_us())) % 899999u);
        h = lv_tally_intercom_create_camera(cfg_.studio_ip, sp, unique_cid, cfg_.station_label);
        if (!h) {
            state_.store(LVI_STATE_ERROR, std::memory_order_release);
            events_.emit(LVI_EVENT_ERROR, LVI_STATE_ERROR, LVI_ERR_SOCKET, cfg_.station_id,
                         "Failed to connect Beltpack to Studio IP:Port");
            return LVI_ERR_SOCKET;
        }
        lv_camera_set_tally_callback(h, &IntercomEngine::on_sdk_tally, this);
        lv_tally_intercom_set_video_config_sync_callback(h, &IntercomEngine::on_sdk_vcfg, this);

        // Advertise requested station slot (1..16) so Director binds us to that preferred slot when free
        LV_VideoConfigSync reg{};
        reg.camera_id = unique_cid;
        reg.assigned_cam_number = uint8_t(std::clamp<uint32_t>(cfg_.station_id, 1u, LVI_MAX_CHANNELS));
        detail::copy_cstr(reg.assigned_cam_tag, cfg_.station_label);
        lv_tally_intercom_send_video_config_sync(h, &reg);
    }

    lv_tally_intercom_set_wifi_redundancy(h, cfg_.wifi_redundancy ? 1 : 0, cfg_.wifi_stagger_us);
#ifdef LV_HAVE_INTERCOM_GROUPS_V2
    lv_intercom_set_voice_profile(h, cfg_.voice_bitrate_kbps * 1000, cfg_.voice_frame_ms,
                                  cfg_.voice_inband_fec ? 1 : 0, cfg_.voice_dtx ? 1 : 0);
    lv_intercom_set_group_sync_callback(h, &IntercomEngine::on_sdk_group_sync, this);
#endif

    {
        std::unique_lock<std::shared_mutex> slk(sdk_mu_);
        sdk_handle_ = h;
    }

    {
        std::lock_guard<std::mutex> stlk(state_mu_);
        sync_sdk_routing_locked();
    }

    const uint16_t bound = lv_tally_intercom_port(h);

    // LAN UDP Discovery + mDNS advertisement (Director Desk mode)
    if (cfg_.role == LVI_ROLE_DIRECTOR) {
        if (cfg_.enable_discovery) {
            const uint16_t p1 = cfg_.discovery_port ? cfg_.discovery_port : 5025;
            const uint16_t p2 = cfg_.enable_video_discovery
                                    ? (cfg_.video_discovery_port ? cfg_.video_discovery_port : 5023)
                                    : 0;
            lan_adv_.start(bound, cfg_.desk_name, p1, p2, cfg_.bind_ip);
        }
        if (cfg_.enable_mdns && bound != 0) {
            mdns_adv_.start(cfg_.desk_name, bound,
                            {{"role", "intercom"},
                             {"iport", std::to_string(bound)},
                             {"tport", std::to_string(bound)},
                             {"proto", "lvsp1"},
                             {"ver", LVI_VERSION_STRING},
                             {"app", "LanVidIntercom"}},
                            "_lanvid._udp");
        }
    }

    if (cfg_.enable_audio_io) {
        std::lock_guard<std::mutex> alk(audio_mu_);
        start_audio_locked();
    }

    {
        std::lock_guard<std::mutex> mlk(mix_mu_);
        director_tx_fifo_.clear();
        director_rx_ring_.clear();
        director_sidetone_fifo_.clear();
        director_tx_primed_ = false;
        director_rx_primed_ = false;
        director_rx_idle_ticks_ = 0;
        slot_tx_active_.fill(false);
    }

    start_time_us_.store(detail::now_steady_us(), std::memory_order_relaxed);
    stop_poll_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);
    const LviState init_state =
        (cfg_.role == LVI_ROLE_DIRECTOR) ? LVI_STATE_LISTENING : LVI_STATE_CONNECTED;
    state_.store(init_state, std::memory_order_release);

    poll_thread_ = std::thread(&IntercomEngine::poll_loop, this);
    events_.emit(LVI_EVENT_STATE_CHANGED, init_state, LVI_OK, 0,
                 cfg_.role == LVI_ROLE_DIRECTOR ? "Director Desk listening" : "Beltpack connected");
    return LVI_OK;
}

void IntercomEngine::stop() {
    std::lock_guard<std::mutex> lk(api_mu_);
    stop_poll_.store(true, std::memory_order_release);
    running_.store(false, std::memory_order_release);

    {
        std::lock_guard<std::mutex> alk(audio_mu_);
        stop_audio_locked();
    }

    if (poll_thread_.joinable()) poll_thread_.join();

    lan_adv_.stop();
    mdns_adv_.stop();

    {
        std::unique_lock<std::shared_mutex> slk(sdk_mu_);
        if (sdk_handle_) {
            lv_tally_intercom_destroy(sdk_handle_);
            sdk_handle_ = nullptr;
        }
    }

    effective_talk_atomic_.store(false, std::memory_order_relaxed);
    state_.store(LVI_STATE_STOPPED, std::memory_order_release);
}

LviConfig IntercomEngine::config() const {
    std::lock_guard<std::mutex> lk(api_mu_);
    LviConfig out = cfg_;
    std::lock_guard<std::mutex> slk(state_mu_);
    for (int i = 0; i < LVI_MAX_CHANNELS; ++i) {
        const auto& s = slots_[size_t(i)];
        const std::string saved_lbl =
            (s.label_customized && !s.custom_label.empty()) ? s.custom_label
                                                            : ("CAM " + std::to_string(i + 1));
        detail::copy_cstr(out.slot_labels[i], saved_lbl);
        out.slot_groups[i] = int32_t(s.group);
        out.slot_nr_enabled[i] = s.nr_enabled ? 1 : 0;
        out.slot_nr_intensity[i] = s.nr_intensity;
        out.slot_nr_custom[i] = s.nr_custom ? 1 : 0;
    }
    out.mic_muted = mic_muted_ ? 1 : 0;
    out.listen_muted = listen_muted_ ? 1 : 0;
    out.rx_volume = rx_volume_;
    out.sidetone_gain = sidetone_gain_;
    out.auto_ducking_db = auto_ducking_db_;
    out.exclusive_pgm_tally = exclusive_pgm_tally_ ? 1 : 0;
    out.director_nr_enabled = director_nr_enabled_ ? 1 : 0;
    out.director_nr_intensity = director_nr_intensity_;
    out.cameras_nr_enabled = cameras_nr_enabled_ ? 1 : 0;
    out.cameras_nr_intensity = cameras_nr_intensity_;
    out.voice_bitrate_kbps = voice_bitrate_kbps_;
    out.voice_frame_ms = voice_frame_ms_;
    out.voice_inband_fec = voice_inband_fec_ ? 1 : 0;
    out.voice_dtx = voice_dtx_ ? 1 : 0;
    out.speech_clarity_boost = speech_clarity_boost_ ? 1 : 0;
    out.allow_client_group_switch = allow_client_group_switch_ ? 1 : 0;
    out.group_count = 0;
    std::memset(out.groups, 0, sizeof(out.groups));
    for (const auto& g : groups_) {
        if (!g.active || out.group_count >= LVI_MAX_GROUPS) continue;
        auto& dst = out.groups[out.group_count++];
        dst.id = g.id;
        dst.color_idx = g.color_idx;
        dst.partyline_enabled = g.partyline_enabled ? 1 : 0;
        dst.isolated = 1;
        dst.talk_active = g.talk_active ? 1 : 0;
        detail::copy_cstr(dst.name, g.name);
    }
    return out;
}

void IntercomEngine::start_audio_locked() {
    stop_audio_locked();
    audio_io_ = IDuplexAudioIo::create();
    if (!audio_io_) return;
    audio_io_->start(
        cfg_.mic_device_id, cfg_.headphones_device_id,
        [this](const float* mono, int frames) { inject_mic_pcm(mono, frames); },
        [this](float* out_mono, int frames) { return pull_rx_pcm(out_mono, frames); });
}

void IntercomEngine::stop_audio_locked() {
    if (audio_io_) {
        audio_io_->stop();
        audio_io_.reset();
    }
}

bool IntercomEngine::compute_effective_talk_locked(bool& out_effective_all_call) const {
    out_effective_all_call = all_call_;
    if (mic_muted_) return false;

    if (cfg_.role == LVI_ROLE_BELTPACK) {
        return ptt_held_ || latch_active_;
    }

    bool any_channel_route = all_call_;
    if (!any_channel_route) {
        for (const auto& g : groups_) {
            if (g.active && g.talk_active) {
                any_channel_route = true;
                break;
            }
        }
    }
    if (!any_channel_route) {
        for (const auto& s : slots_) {
            if (s.talk_latched || s.talk_momentary) {
                any_channel_route = true;
                break;
            }
        }
    }

    // Pressing Master PTT or Latch with no individual channel/group selected broadcasts All Call.
    if ((ptt_held_ || latch_active_) && !any_channel_route) {
        out_effective_all_call = true;
        return true;
    }
    return any_channel_route || ptt_held_ || latch_active_;
}

void IntercomEngine::broadcast_group_sync_locked(uint32_t only_camera_id) {
#ifdef LV_HAVE_INTERCOM_GROUPS_V2
    if (cfg_.role != LVI_ROLE_DIRECTOR) return;
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (!sdk_handle_) return;

    LV_IntercomGroupSync base{};
    base.revision = ++group_sync_rev_;
    base.flags = allow_client_group_switch_ ? LV_GROUP_SYNC_FLAG_ALLOW_SWITCH : 0;
    base.group_count = 0;

    for (const auto& g : groups_) {
        if (!g.active || base.group_count >= LV_MAX_INTERCOM_GROUPS) continue;
        auto& dst = base.groups[base.group_count++];
        dst.id = g.id;
        dst.color_idx = g.color_idx;
        uint8_t members = 0;
        uint8_t speaking = 0;
        for (const auto& s : slots_) {
            if (s.online && s.group == g.id) {
                ++members;
                if (s.operator_speaking) ++speaking;
            }
        }
        dst.member_count = members;
        dst.speaking_count = speaking;
        detail::copy_cstr(dst.name, g.name);
    }

    for (const auto& s : slots_) {
        if (s.sdk_camera_id == 0) continue;
        if (only_camera_id != 0 && s.sdk_camera_id != only_camera_id) continue;
        LV_IntercomGroupSync pkt = base;
        pkt.target_camera_id = s.sdk_camera_id;
        pkt.assigned_group_id = s.group;
        if (s.group >= 1 && s.group <= LVI_MAX_GROUPS &&
            groups_[size_t(s.group - 1)].active &&
            groups_[size_t(s.group - 1)].partyline_enabled) {
            pkt.flags |= LV_GROUP_SYNC_FLAG_PARTYLINE;
        }
        lv_intercom_set_group_sync(sdk_handle_, s.sdk_camera_id, &pkt);
    }
#else
    (void)only_camera_id;
#endif
}

void IntercomEngine::sync_sdk_routing_locked() {
    bool eff_all_call = false;
    const bool eff_talk = compute_effective_talk_locked(eff_all_call);
    effective_talk_atomic_.store(eff_talk, std::memory_order_release);

    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (!sdk_handle_) return;

    const bool chime = dsp_.is_chime_active();
    const bool tx_open = eff_talk || chime;

    if (cfg_.role == LVI_ROLE_DIRECTOR) {
        const bool send_all_call = eff_all_call || (chime && !eff_talk);
        lv_tally_intercom_set_camera_intercom(sdk_handle_, 0, send_all_call ? 1 : 0, 1,
                                              send_all_call ? 1 : 0);
        for (const auto& s : slots_) {
            if (s.sdk_camera_id == 0) continue;
            const bool group_talk =
                (s.group >= 1 && s.group <= LVI_MAX_GROUPS &&
                 groups_[size_t(s.group - 1)].active &&
                 groups_[size_t(s.group - 1)].talk_active);
            const bool slot_talk =
                tx_open && (send_all_call || group_talk || s.talk_latched || s.talk_momentary);
            lv_tally_intercom_set_camera_intercom(sdk_handle_, s.sdk_camera_id, slot_talk ? 1 : 0,
                                                  s.listen_from_op ? 1 : 0, send_all_call ? 1 : 0);
        }
    }

    lv_intercom_set_state(sdk_handle_, tx_open ? 1 : 0, listen_muted_ ? 1 : 0, rx_volume_,
                          sidetone_gain_);
}

void IntercomEngine::process_director_audio_tick() {
#if defined(LV_HAVE_PER_CAMERA_INTERCOM_RX) && defined(LV_HAVE_INTERCOM_GROUPS_V2)
    if (role_atomic_.load(std::memory_order_acquire) != LVI_ROLE_DIRECTOR) return;

    constexpr int kTickSamples = 480;  // 10 ms @ 48 kHz mono

    // 1. Snapshot routing table cleanly under state_mu_ (no SDK or DSP work while holding state_mu_)
    uint32_t sdk_cid[LVI_MAX_CHANNELS]{};
    bool listen[LVI_MAX_CHANNELS]{};
    uint8_t group_id[LVI_MAX_CHANNELS]{};
    bool dir_talk_to_slot[LVI_MAX_CHANNELS]{};
    bool group_partyline[LVI_MAX_GROUPS + 1]{};
    bool eff_all_call = false;
    {
        std::lock_guard<std::mutex> stlk(state_mu_);
        const bool eff_talk = compute_effective_talk_locked(eff_all_call);
        const bool chime = dsp_.is_chime_active();
        const bool tx_open = eff_talk || chime;
        const bool send_all_call = eff_all_call || (chime && !eff_talk);
        eff_all_call = send_all_call;
        for (int g = 0; g < LVI_MAX_GROUPS; ++g) {
            if (groups_[size_t(g)].active && groups_[size_t(g)].partyline_enabled) {
                group_partyline[g + 1] = true;
            }
        }
        for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
            const auto& s = slots_[i];
            sdk_cid[i] = s.sdk_camera_id;
            listen[i] = s.listen_from_op;
            group_id[i] = s.group;
            const bool gtalk = (s.group >= 1 && s.group <= LVI_MAX_GROUPS &&
                                groups_[size_t(s.group - 1)].active &&
                                groups_[size_t(s.group - 1)].talk_active);
            dir_talk_to_slot[i] =
                tx_open && (send_all_call || gtalk || s.talk_latched || s.talk_momentary);
        }
    }

    // 2. Pull per-camera PCM -> per-camera STFT NR -> Director downmix + Isolated Mix-Minus TX
    float cam_buf[LVI_MAX_CHANNELS][kTickSamples];
    bool cam_active[LVI_MAX_CHANNELS]{};
    float dir_tx[kTickSamples]{};
    float dir_rx[kTickSamples]{};
    float downlink[kTickSamples]{};
    bool any_dir_rx = false;
    bool dir_has_audio = false;
    const bool talk_or_chime_open =
        effective_talk_atomic_.load(std::memory_order_acquire) || dsp_.is_chime_active();

    std::lock_guard<std::mutex> mlk(mix_mu_);
    // Smooth 10 ms phase-jitter cushion on director_tx_fifo_ (prime at 20 ms = 960 samples before
    // draining 480/tick). Never zero-pad partial remainders while PTT is held!
    if (director_tx_fifo_.size() > 2400) {
        while (director_tx_fifo_.size() > 960) director_tx_fifo_.pop_front();
    }
    if (!director_tx_primed_) {
        if (int(director_tx_fifo_.size()) >= (kTickSamples * 2) ||
            (!talk_or_chime_open && !director_tx_fifo_.empty())) {
            director_tx_primed_ = true;
        }
    }
    if (director_tx_primed_) {
        if (int(director_tx_fifo_.size()) >= kTickSamples) {
            for (int i = 0; i < kTickSamples; ++i) {
                dir_tx[i] = director_tx_fifo_.front();
                director_tx_fifo_.pop_front();
            }
            dir_has_audio = true;
        } else if (!talk_or_chime_open) {
            if (!director_tx_fifo_.empty()) {
                // End-of-talk tail flush once PTT/chime stops
                const int take = int(director_tx_fifo_.size());
                for (int i = 0; i < take; ++i) {
                    dir_tx[i] = director_tx_fifo_.front();
                    director_tx_fifo_.pop_front();
                }
                dir_has_audio = true;
            }
            director_tx_primed_ = false;
        }
    }

    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (!sdk_handle_) return;

    for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
        if (sdk_cid[i] == 0) {
            cam_ns_tail_[i] = 0;
            cam_ns_[i].clear_reduction_meter();
            slot_post_nr_peak_atomic_[i].store(-120.0f, std::memory_order_relaxed);
            continue;
        }
        std::memset(cam_buf[i], 0, sizeof(cam_buf[i]));
        const int got = lv_intercom_pull_camera_rx_pcm(sdk_handle_, sdk_cid[i], cam_buf[i], kTickSamples);
        if (got > 0) {
            cam_ns_tail_[i] = SpectralNoiseSuppressor::kFftSize;
            cam_ns_[i].process(cam_buf[i], kTickSamples);
            cam_active[i] = true;
            float cam_pk = 0.0f;
            for (int k = 0; k < kTickSamples; ++k) cam_pk = std::max(cam_pk, std::fabs(cam_buf[i][k]));
            slot_post_nr_peak_atomic_[i].store(detail::linear_to_dbfs(cam_pk), std::memory_order_relaxed);
            if (listen[i]) {
                for (int k = 0; k < kTickSamples; ++k) dir_rx[k] += cam_buf[i][k];
                any_dir_rx = true;
            }
        } else if (cam_ns_tail_[i] > 0) {
            cam_ns_[i].process(cam_buf[i], kTickSamples);
            cam_ns_tail_[i] = std::max(0, cam_ns_tail_[i] - kTickSamples);
            cam_active[i] = true;
            if (listen[i]) {
                for (int k = 0; k < kTickSamples; ++k) dir_rx[k] += cam_buf[i][k];
                any_dir_rx = true;
            }
        } else {
            cam_ns_[i].clear_reduction_meter();
            slot_post_nr_peak_atomic_[i].store(-120.0f, std::memory_order_relaxed);
        }
    }

    if (any_dir_rx) {
        director_rx_idle_ticks_ = 0;
        for (int k = 0; k < kTickSamples; ++k) {
            director_rx_ring_.push_back(std::clamp(dir_rx[k], -1.0f, 1.0f));
        }
        if (director_rx_ring_.size() > 2880) {
            while (director_rx_ring_.size() > 1440) director_rx_ring_.pop_front();
        }
    } else if (director_rx_idle_ticks_ < 10) {
        ++director_rx_idle_ticks_;
    }

    // Isolated per-camera Mix-Minus downlink: each station hears ONLY Director (when routed) +
    // OTHER stations (k != j) inside the EXACT SAME isolated group (group_id[k] == group_id[j] >= 1).
    for (uint32_t j = 0; j < LVI_MAX_CHANNELS; ++j) {
        if (sdk_cid[j] == 0) {
            slot_tx_active_[j] = false;
            continue;
        }
        const bool dir_to_j = dir_has_audio && dir_talk_to_slot[j];
        bool peer_to_j = false;
        std::memset(downlink, 0, sizeof(downlink));

        const uint8_t gj = group_id[j];
        if (gj >= 1 && gj <= LVI_MAX_GROUPS && group_partyline[gj]) {
            for (uint32_t k = 0; k < LVI_MAX_CHANNELS; ++k) {
                if (k == j || !cam_active[k] || group_id[k] != gj) continue;
                for (int s = 0; s < kTickSamples; ++s) downlink[s] += cam_buf[k][s];
                peer_to_j = true;
            }
        }
        if (dir_to_j) {
            for (int s = 0; s < kTickSamples; ++s) downlink[s] += dir_tx[s];
        }

        if (dir_to_j || peer_to_j) {
            for (int s = 0; s < kTickSamples; ++s) {
                float v = downlink[s];
                if (v > 0.94f) v = 0.94f + 0.06f * std::tanh((v - 0.94f) * 8.0f);
                else if (v < -0.94f) v = -0.94f + 0.06f * std::tanh((v + 0.94f) * 8.0f);
                downlink[s] = std::clamp(v, -1.0f, 1.0f);
            }
            lv_intercom_send_camera_pcm(sdk_handle_, sdk_cid[j], downlink, kTickSamples,
                                        dir_to_j ? 1 : 0, eff_all_call ? 1 : 0);
            slot_tx_active_[j] = true;
        } else if (slot_tx_active_[j] && !dir_talk_to_slot[j]) {
            // Only flush the trailing 10 ms half-frame AFTER Director actually stops talking
            // (never inject zero silence mid-sentence due to a 1-tick mic phase jitter!).
            lv_intercom_send_camera_pcm(sdk_handle_, sdk_cid[j], downlink, kTickSamples, 0, 0);
            slot_tx_active_[j] = false;
        }
    }
#endif
}

void IntercomEngine::poll_loop() {
    uint64_t last_chime_push_us = detail::now_steady_us();
    uint64_t last_mix_tick_us = detail::now_steady_us();
    std::array<bool, LVI_MAX_CHANNELS> prev_online{};

    while (!stop_poll_.load(std::memory_order_acquire)) {
        {
            std::shared_lock<std::shared_mutex> slk(sdk_mu_);
            if (sdk_handle_) {
                lv_tally_intercom_poll(sdk_handle_);
            }
        }

        const uint64_t now = detail::now_steady_us();

        // If a Call Chime is active while no physical mic callback is running, synthesize 10 ms chunks here.
        bool mic_hw_active = false;
        {
            std::lock_guard<std::mutex> alk(audio_mu_);
            mic_hw_active = (audio_io_ && audio_io_->input_active());
        }
        if (!mic_hw_active && dsp_.is_chime_active() && (now - last_chime_push_us) >= 10'000ull) {
            last_chime_push_us = now;
            float chime_buf[IDuplexAudioIo::kFrameSamples]{};
            if (dsp_.synthesize_chime_only(chime_buf, IDuplexAudioIo::kFrameSamples)) {
                if (role_atomic_.load(std::memory_order_acquire) == LVI_ROLE_DIRECTOR) {
                    std::lock_guard<std::mutex> mlk(mix_mu_);
                    for (int i = 0; i < IDuplexAudioIo::kFrameSamples; ++i) {
                        director_tx_fifo_.push_back(chime_buf[i]);
                    }
                    while (director_tx_fifo_.size() > 9600) director_tx_fifo_.pop_front();
                } else {
                    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
                    if (sdk_handle_) {
                        lv_intercom_push_mic_pcm(sdk_handle_, chime_buf, IDuplexAudioIo::kFrameSamples);
                    }
                }
            }
            if (!dsp_.is_chime_active()) {
                std::lock_guard<std::mutex> stlk(state_mu_);
                sync_sdk_routing_locked();
            }
        }

        // Unified 10.000 ms drift-free Director Audio Matrix & Isolated Group Mix-Minus Relay
        if (role_atomic_.load(std::memory_order_acquire) == LVI_ROLE_DIRECTOR) {
            if (now > last_mix_tick_us && (now - last_mix_tick_us) > 60'000ull) {
                last_mix_tick_us = now - 10'000ull;  // clamp after OS sleep / stall
            }
            int ticks = 0;
            while (now >= last_mix_tick_us + 10'000ull && ticks < 4) {
                last_mix_tick_us += 10'000ull;  // exact 10.000 ms accumulator -> 48.000 kHz zero drift!
                process_director_audio_tick();
                ++ticks;
            }
            // Also drain immediately if headless tests inject > 3 frames in a tight burst
            if (ticks == 0) {
                bool burst_pending = false;
                {
                    std::lock_guard<std::mutex> mlk(mix_mu_);
                    burst_pending = (director_tx_fifo_.size() >= 1440);
                }
                if (burst_pending) {
                    process_director_audio_tick();
                }
            }
        }

        // Sync Director camera/operator slots & compute exact measured kbps telemetry (~10 Hz)
        if (now - rate_last_us_ >= 100'000ull) {
            LV_IntercomStats stats{};
            LV_IntercomVoiceMetrics vm{};
            LV_StudioCameraInfo raw_cams[LVI_MAX_CHANNELS]{};
            int cam_count = 0;
            {
                std::shared_lock<std::shared_mutex> slk(sdk_mu_);
                if (sdk_handle_) {
                    lv_tally_intercom_get_stats(sdk_handle_, &stats);
#ifdef LV_HAVE_INTERCOM_GROUPS_V2
                    lv_intercom_get_voice_metrics(sdk_handle_, &vm);
#endif
                    if (cfg_.role == LVI_ROLE_DIRECTOR) {
                        cam_count = lv_tally_intercom_list_cameras(sdk_handle_, raw_cams, LVI_MAX_CHANNELS);
                    }
                }
            }

            std::vector<std::pair<uint32_t, bool>> conn_changes;
            {
                std::lock_guard<std::mutex> stlk(state_mu_);
                const double dt_s = std::max(0.05, double(now - rate_last_us_) / 1'000'000.0);
                const uint64_t dtx_b =
                    (vm.tx_bytes >= rate_prev_tx_bytes_) ? (vm.tx_bytes - rate_prev_tx_bytes_) : 0;
                const uint64_t drx_b =
                    (vm.rx_bytes >= rate_prev_rx_bytes_) ? (vm.rx_bytes - rate_prev_rx_bytes_) : 0;
                tx_kbps_ = (double(dtx_b) * 8.0) / (dt_s * 1000.0);
                rx_kbps_ = (double(drx_b) * 8.0) / (dt_s * 1000.0);
                rate_prev_tx_bytes_ = vm.tx_bytes;
                rate_prev_rx_bytes_ = vm.rx_bytes;
                fec_recovered_ = vm.fec_recovered;
                plc_concealed_ = vm.plc_concealed;
                rate_last_us_ = now;

                if (cfg_.role == LVI_ROLE_DIRECTOR) {
                    // Reset live-derived fields before applying active SDK snapshot
                    for (auto& s : slots_) {
                        s.online = false;
                        s.operator_speaking = false;
                        s.voice_peak_dbfs = -120.0f;
                    }
                    int online_total = 0;
                    bool any_newly_bound = false;
                    for (int i = 0; i < cam_count; ++i) {
                        const auto& c = raw_cams[i];
                        if (c.camera_id == 0) continue;

                        // 1. Look for existing slot bound to this exact remote camera_id
                        int target = -1;
                        for (int k = 0; k < LVI_MAX_CHANNELS; ++k) {
                            if (slots_[size_t(k)].sdk_camera_id == c.camera_id) {
                                target = k;
                                break;
                            }
                        }
                        // 2. If newly discovered, prefer assigned_cam_number (1..16) or exact station_id (1..16)
                        if (target < 0 && c.assigned_cam_number >= 1 &&
                            c.assigned_cam_number <= LVI_MAX_CHANNELS &&
                            slots_[size_t(c.assigned_cam_number - 1)].sdk_camera_id == 0) {
                            target = int(c.assigned_cam_number - 1);
                        }
                        if (target < 0 && c.camera_id >= 1 && c.camera_id <= LVI_MAX_CHANNELS &&
                            slots_[size_t(c.camera_id - 1)].sdk_camera_id == 0) {
                            target = int(c.camera_id - 1);
                        }
                        // 3. Otherwise bind to the first unbound slot (handles iOS/Android camera_id 1000..999999!)
                        if (target < 0) {
                            for (int k = 0; k < LVI_MAX_CHANNELS; ++k) {
                                if (slots_[size_t(k)].sdk_camera_id == 0) {
                                    target = k;
                                    break;
                                }
                            }
                        }
                        // 4. Last resort: reclaim an offline slot
                        if (target < 0) {
                            for (int k = 0; k < LVI_MAX_CHANNELS; ++k) {
                                if (!slots_[size_t(k)].online) {
                                    target = k;
                                    break;
                                }
                            }
                        }
                        if (target < 0) continue;

                        auto& s = slots_[size_t(target)];
                        if (s.sdk_camera_id != c.camera_id) {
                            s.sdk_camera_id = c.camera_id;
                            slot_sdk_id_atomic_[size_t(target)].store(c.camera_id,
                                                                      std::memory_order_release);
                            cam_ns_[size_t(target)].request_reset();
                            any_newly_bound = true;
                        }
                        if (c.label[0] != '\0') {
                            s.remote_label = c.label;
                        }
                        if (!s.label_customized) {
                            s.label = !s.remote_label.empty() ? s.remote_label
                                                              : ("CAM " + std::to_string(target + 1));
                        }
                        s.address = c.address;
                        s.online = (c.connected != 0);
                        s.operator_speaking = (c.operator_speaking != 0);
                        s.voice_peak_dbfs = c.connected ? c.voice_peak_dbfs : -120.0f;
                        s.battery_pct = c.battery_pct;
                        s.temp_c = c.temp_c;
                        s.tally_tx_count = c.tally_tx_count;
                        s.intercom_rx_pkts = c.intercom_rx_pkts;
                        s.intercom_tx_pkts = c.intercom_tx_pkts;
                        s.assigned_cam_number = c.assigned_cam_number;
                        s.config_synced = (c.config_synced != 0);
                        s.assigned_cam_tag = c.assigned_cam_tag;
                        if (s.online) ++online_total;
                    }
                    if (any_newly_bound) {
                        sync_sdk_routing_locked();
                        broadcast_group_sync_locked(0);
                        std::shared_lock<std::shared_mutex> slk(sdk_mu_);
                        if (sdk_handle_) {
                            for (const auto& s : slots_) {
                                if (s.sdk_camera_id != 0 &&
                                    (s.tally_state != LVI_TALLY_STANDBY || s.rec_trigger)) {
                                    lv_tally_intercom_set_camera_tally(
                                        sdk_handle_, s.sdk_camera_id, s.tally_state,
                                        s.label.c_str(), s.rec_trigger ? 1 : 0);
                                }
                            }
                        }
                    }
                    for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
                        if (!slots_[i].online) {
                            cam_ns_[i].clear_reduction_meter();
                            slot_post_nr_peak_atomic_[i].store(-120.0f, std::memory_order_relaxed);
                        }
                        if (slots_[i].online != prev_online[i]) {
                            prev_online[i] = slots_[i].online;
                            conn_changes.emplace_back(slots_[i].camera_id, slots_[i].online);
                        }
                    }
                    state_.store(online_total > 0 ? LVI_STATE_CONNECTED : LVI_STATE_LISTENING,
                                 std::memory_order_release);
                }
            }

            for (const auto& [cid, is_on] : conn_changes) {
                events_.emit(is_on ? LVI_EVENT_CHANNEL_CONNECTED : LVI_EVENT_CHANNEL_DISCONNECTED,
                             LviState(state_.load()), LVI_OK, cid,
                             is_on ? "Operator station connected" : "Operator station offline");
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

void IntercomEngine::set_ptt(bool held) {
    std::lock_guard<std::mutex> lk(state_mu_);
    if (ptt_held_ == held) return;
    ptt_held_ = held;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_latch(bool enabled) {
    std::lock_guard<std::mutex> lk(state_mu_);
    if (latch_active_ == enabled) return;
    latch_active_ = enabled;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_mic_mute(bool muted) {
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.mic_muted = muted ? 1 : 0;
    }
    std::lock_guard<std::mutex> lk(state_mu_);
    mic_muted_ = muted;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_listen_mute(bool muted) {
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.listen_muted = muted ? 1 : 0;
    }
    listen_muted_atomic_.store(muted, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(state_mu_);
    listen_muted_ = muted;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_mic_gain(float gain) {
    const float g = std::clamp(gain, 0.0f, 2.0f);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.mic_gain = g;
    }
    dsp_.set_mic_gain(g);
}

void IntercomEngine::set_rx_volume(float volume) {
    const float v = std::clamp(volume, 0.0f, 2.0f);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.rx_volume = v;
    }
    rx_volume_atomic_.store(v, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(state_mu_);
    rx_volume_ = v;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_sidetone_gain(float gain) {
    const float g = std::clamp(gain, 0.0f, 1.0f);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.sidetone_gain = g;
    }
    sidetone_gain_atomic_.store(g, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(state_mu_);
    sidetone_gain_ = g;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_noise_gate(bool enabled, float threshold_db) {
    const float db = std::clamp(threshold_db, -70.0f, -10.0f);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.noise_gate_enabled = enabled ? 1 : 0;
        cfg_.noise_gate_db = db;
    }
    dsp_.set_noise_gate(enabled, db);
}

void IntercomEngine::set_director_nr(bool enabled, float intensity) {
    const float inten = std::clamp(intensity, 0.0f, 1.0f);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.director_nr_enabled = enabled ? 1 : 0;
        cfg_.director_nr_intensity = inten;
    }
    dsp_.set_noise_suppressor(enabled, inten);
    std::lock_guard<std::mutex> slk(state_mu_);
    director_nr_enabled_ = enabled;
    director_nr_intensity_ = inten;
}

void IntercomEngine::set_cameras_global_nr(bool enabled, float intensity) {
    const float inten = std::clamp(intensity, 0.0f, 1.0f);
    std::lock_guard<std::mutex> lk(api_mu_);
    cfg_.cameras_nr_enabled = enabled ? 1 : 0;
    cfg_.cameras_nr_intensity = inten;

    std::lock_guard<std::mutex> slk(state_mu_);
    cameras_nr_enabled_ = enabled;
    cameras_nr_intensity_ = inten;
    fallback_rx_ns_.set_enabled(enabled);
    fallback_rx_ns_.set_intensity(inten);
    for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
        if (!slots_[i].nr_custom) {
            slots_[i].nr_enabled = enabled;
            slots_[i].nr_intensity = inten;
            cfg_.slot_nr_enabled[i] = enabled ? 1 : 0;
            cfg_.slot_nr_intensity[i] = inten;
            cam_ns_[i].set_enabled(enabled);
            cam_ns_[i].set_intensity(inten);
        }
    }
}

void IntercomEngine::apply_global_nr_to_all_channels() {
    std::lock_guard<std::mutex> lk(api_mu_);
    std::lock_guard<std::mutex> slk(state_mu_);
    for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
        slots_[i].nr_custom = false;
        slots_[i].nr_enabled = cameras_nr_enabled_;
        slots_[i].nr_intensity = cameras_nr_intensity_;
        cfg_.slot_nr_custom[i] = 0;
        cfg_.slot_nr_enabled[i] = cameras_nr_enabled_ ? 1 : 0;
        cfg_.slot_nr_intensity[i] = cameras_nr_intensity_;
        cam_ns_[i].set_enabled(cameras_nr_enabled_);
        cam_ns_[i].set_intensity(cameras_nr_intensity_);
    }
}

LviErrorCode IntercomEngine::set_channel_nr(uint32_t slot, bool enabled, float intensity,
                                            bool is_custom) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    const float inten = std::clamp(intensity, 0.0f, 1.0f);
    std::lock_guard<std::mutex> lk(api_mu_);
    std::lock_guard<std::mutex> slk(state_mu_);
    auto& s = slots_[slot];
    if (is_custom) {
        s.nr_custom = true;
        s.nr_enabled = enabled;
        s.nr_intensity = inten;
    } else {
        s.nr_custom = false;
        s.nr_enabled = cameras_nr_enabled_;
        s.nr_intensity = cameras_nr_intensity_;
    }
    cfg_.slot_nr_custom[slot] = s.nr_custom ? 1 : 0;
    cfg_.slot_nr_enabled[slot] = s.nr_enabled ? 1 : 0;
    cfg_.slot_nr_intensity[slot] = s.nr_intensity;
    cam_ns_[slot].set_enabled(s.nr_enabled);
    cam_ns_[slot].set_intensity(s.nr_intensity);
    return LVI_OK;
}

void IntercomEngine::set_auto_ducking_db(float ducking_db) {
    const float db = std::clamp(ducking_db, -24.0f, 0.0f);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.auto_ducking_db = db;
    }
    std::lock_guard<std::mutex> lk(state_mu_);
    auto_ducking_db_ = db;
}

void IntercomEngine::set_chime_enabled(bool enabled) {
    std::lock_guard<std::mutex> lk(api_mu_);
    cfg_.chime_enabled = enabled ? 1 : 0;
}

void IntercomEngine::trigger_call_chime() {
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        if (!cfg_.chime_enabled) return;
    }
    dsp_.trigger_chime();
    std::lock_guard<std::mutex> lk(state_mu_);
    sync_sdk_routing_locked();
}

LviErrorCode IntercomEngine::set_audio_devices(const std::string& mic_id, const std::string& hp_id) {
    std::lock_guard<std::mutex> lk(api_mu_);
    detail::copy_cstr(cfg_.mic_device_id, mic_id);
    detail::copy_cstr(cfg_.headphones_device_id, hp_id);
    if (running_.load(std::memory_order_acquire) && cfg_.enable_audio_io) {
        std::lock_guard<std::mutex> alk(audio_mu_);
        start_audio_locked();
    }
    events_.emit(LVI_EVENT_AUDIO_CHANGED, LviState(state_.load()), LVI_OK, 0, "Audio devices updated");
    return LVI_OK;
}

void IntercomEngine::set_wifi_redundancy(bool enabled, uint32_t stagger_us) {
    const uint32_t stag = std::clamp<uint32_t>(stagger_us ? stagger_us : 1500u, 250u, 10000u);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.wifi_redundancy = enabled ? 1 : 0;
        cfg_.wifi_stagger_us = stag;
    }
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (sdk_handle_) {
        lv_tally_intercom_set_wifi_redundancy(sdk_handle_, enabled ? 1 : 0, stag);
    }
}

void IntercomEngine::set_exclusive_pgm_tally(bool enabled) {
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        cfg_.exclusive_pgm_tally = enabled ? 1 : 0;
    }
    std::lock_guard<std::mutex> lk(state_mu_);
    exclusive_pgm_tally_ = enabled;
}

void IntercomEngine::set_all_call(bool enabled) {
    std::lock_guard<std::mutex> lk(state_mu_);
    all_call_ = enabled;
    sync_sdk_routing_locked();
}

void IntercomEngine::set_partyline_talk(LviPartylineGroup group, bool enabled) {
    if (group == LVI_GROUP_NONE) return;
    set_group_talk(uint8_t(group), enabled);
}

std::vector<LviGroupInfo> IntercomEngine::list_groups() const {
    std::lock_guard<std::mutex> lk(state_mu_);
    if (role_atomic_.load(std::memory_order_acquire) == LVI_ROLE_BELTPACK) {
        return bp_groups_;
    }
    std::vector<LviGroupInfo> out;
    for (const auto& g : groups_) {
        if (!g.active) continue;
        LviGroupInfo info{};
        info.id = g.id;
        info.color_idx = g.color_idx;
        info.partyline_enabled = g.partyline_enabled ? 1 : 0;
        info.isolated = 1;
        info.talk_active = g.talk_active ? 1 : 0;
        uint8_t mc = 0;
        uint8_t sc = 0;
        for (const auto& s : slots_) {
            if (s.group == g.id) {
                ++mc;
                if (s.online && s.operator_speaking) ++sc;
            }
        }
        info.member_count = mc;
        info.speaking_count = sc;
        detail::copy_cstr(info.name, g.name);
        out.push_back(info);
    }
    return out;
}

int IntercomEngine::create_group(const std::string& name, uint8_t color_idx,
                                 bool partyline_enabled) {
    int created_id = LVI_ERR_INVALID_ARG;
    {
        std::lock_guard<std::mutex> alk(api_mu_);
        std::lock_guard<std::mutex> slk(state_mu_);
        for (uint8_t idx = 0; idx < LVI_MAX_GROUPS; ++idx) {
            if (!groups_[idx].active) {
                auto& g = groups_[idx];
                g.active = true;
                g.id = uint8_t(idx + 1);
                g.color_idx = color_idx % 8u;
                g.partyline_enabled = partyline_enabled;
                g.isolated = true;
                g.talk_active = false;
                g.name = name.empty() ? ("Group " + std::to_string(g.id)) : name.substr(0, 23);
                created_id = int(g.id);
                // Keep cfg_ mirrored
                cfg_.group_count = 0;
                std::memset(cfg_.groups, 0, sizeof(cfg_.groups));
                for (const auto& gs : groups_) {
                    if (!gs.active || cfg_.group_count >= LVI_MAX_GROUPS) continue;
                    auto& dst = cfg_.groups[cfg_.group_count++];
                    dst.id = gs.id;
                    dst.color_idx = gs.color_idx;
                    dst.partyline_enabled = gs.partyline_enabled ? 1 : 0;
                    dst.isolated = 1;
                    detail::copy_cstr(dst.name, gs.name);
                }
                broadcast_group_sync_locked(0);
                break;
            }
        }
    }
    if (created_id > 0) {
        events_.emit(LVI_EVENT_GROUPS_CHANGED, LviState(state_.load()), LVI_OK,
                     uint32_t(created_id), "Isolated group created");
    }
    return created_id;
}

LviErrorCode IntercomEngine::update_group(uint8_t group_id, const std::string& name,
                                          uint8_t color_idx, bool partyline_enabled) {
    if (group_id < 1 || group_id > LVI_MAX_GROUPS) return LVI_ERR_INVALID_ARG;
    {
        std::lock_guard<std::mutex> alk(api_mu_);
        std::lock_guard<std::mutex> slk(state_mu_);
        auto& g = groups_[size_t(group_id - 1)];
        if (!g.active) return LVI_ERR_INVALID_ARG;
        if (!name.empty()) g.name = name.substr(0, 23);
        g.color_idx = color_idx % 8u;
        g.partyline_enabled = partyline_enabled;
        cfg_.group_count = 0;
        std::memset(cfg_.groups, 0, sizeof(cfg_.groups));
        for (const auto& gs : groups_) {
            if (!gs.active || cfg_.group_count >= LVI_MAX_GROUPS) continue;
            auto& dst = cfg_.groups[cfg_.group_count++];
            dst.id = gs.id;
            dst.color_idx = gs.color_idx;
            dst.partyline_enabled = gs.partyline_enabled ? 1 : 0;
            dst.isolated = 1;
            detail::copy_cstr(dst.name, gs.name);
        }
        broadcast_group_sync_locked(0);
    }
    events_.emit(LVI_EVENT_GROUPS_CHANGED, LviState(state_.load()), LVI_OK, group_id,
                 "Isolated group updated");
    return LVI_OK;
}

LviErrorCode IntercomEngine::delete_group(uint8_t group_id) {
    if (group_id < 1 || group_id > LVI_MAX_GROUPS) return LVI_ERR_INVALID_ARG;
    {
        std::lock_guard<std::mutex> alk(api_mu_);
        std::lock_guard<std::mutex> slk(state_mu_);
        auto& g = groups_[size_t(group_id - 1)];
        if (!g.active) return LVI_ERR_INVALID_ARG;
        g = GroupSlot{};
        for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
            if (slots_[i].group == group_id) {
                slots_[i].group = 0;
                cfg_.slot_groups[i] = 0;
            }
        }
        cfg_.group_count = 0;
        std::memset(cfg_.groups, 0, sizeof(cfg_.groups));
        for (const auto& gs : groups_) {
            if (!gs.active || cfg_.group_count >= LVI_MAX_GROUPS) continue;
            auto& dst = cfg_.groups[cfg_.group_count++];
            dst.id = gs.id;
            dst.color_idx = gs.color_idx;
            dst.partyline_enabled = gs.partyline_enabled ? 1 : 0;
            dst.isolated = 1;
            detail::copy_cstr(dst.name, gs.name);
        }
        sync_sdk_routing_locked();
        broadcast_group_sync_locked(0);
    }
    events_.emit(LVI_EVENT_GROUPS_CHANGED, LviState(state_.load()), LVI_OK, group_id,
                 "Isolated group deleted");
    return LVI_OK;
}

LviErrorCode IntercomEngine::set_group_talk(uint8_t group_id, bool enabled) {
    if (group_id < 1 || group_id > LVI_MAX_GROUPS) return LVI_ERR_INVALID_ARG;
    std::lock_guard<std::mutex> lk(state_mu_);
    auto& g = groups_[size_t(group_id - 1)];
    if (!g.active) return LVI_ERR_INVALID_ARG;
    g.talk_active = enabled;
    sync_sdk_routing_locked();
    return LVI_OK;
}

void IntercomEngine::set_allow_client_group_switch(bool allow) {
    {
        std::lock_guard<std::mutex> alk(api_mu_);
        cfg_.allow_client_group_switch = allow ? 1 : 0;
    }
    std::lock_guard<std::mutex> slk(state_mu_);
    allow_client_group_switch_ = allow;
    broadcast_group_sync_locked(0);
}

void IntercomEngine::set_voice_profile(int bitrate_kbps, int frame_ms, bool inband_fec, bool dtx,
                                       bool speech_clarity_boost) {
    const int br = std::clamp(bitrate_kbps, 8, 64);
    const int fm = (frame_ms <= 10) ? 10 : 20;
    {
        std::lock_guard<std::mutex> alk(api_mu_);
        cfg_.voice_bitrate_kbps = br;
        cfg_.voice_frame_ms = fm;
        cfg_.voice_inband_fec = inband_fec ? 1 : 0;
        cfg_.voice_dtx = dtx ? 1 : 0;
        cfg_.speech_clarity_boost = speech_clarity_boost ? 1 : 0;
    }
    dsp_.set_speech_clarity(speech_clarity_boost);
    {
        std::lock_guard<std::mutex> slk(state_mu_);
        voice_bitrate_kbps_ = br;
        voice_frame_ms_ = fm;
        voice_inband_fec_ = inband_fec;
        voice_dtx_ = dtx;
        speech_clarity_boost_ = speech_clarity_boost;
    }
#ifdef LV_HAVE_INTERCOM_GROUPS_V2
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (sdk_handle_) {
        lv_intercom_set_voice_profile(sdk_handle_, br * 1000, fm, inband_fec ? 1 : 0, dtx ? 1 : 0);
    }
#endif
}

LviErrorCode IntercomEngine::set_channel_talk(uint32_t slot, bool talk_latched) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    std::lock_guard<std::mutex> lk(state_mu_);
    slots_[slot].talk_latched = talk_latched;
    sync_sdk_routing_locked();
    return LVI_OK;
}

LviErrorCode IntercomEngine::set_channel_momentary_talk(uint32_t slot, bool held) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    std::lock_guard<std::mutex> lk(state_mu_);
    slots_[slot].talk_momentary = held;
    sync_sdk_routing_locked();
    return LVI_OK;
}

LviErrorCode IntercomEngine::set_channel_listen(uint32_t slot, bool listen) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    slot_listen_atomic_[slot].store(listen, std::memory_order_release);
    std::lock_guard<std::mutex> lk(state_mu_);
    slots_[slot].listen_from_op = listen;
    sync_sdk_routing_locked();
    return LVI_OK;
}

LviErrorCode IntercomEngine::set_channel_group(uint32_t slot, int group_id) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    const uint8_t gid = uint8_t(std::clamp(group_id, 0, LVI_MAX_GROUPS));
    {
        std::lock_guard<std::mutex> alk(api_mu_);
        std::lock_guard<std::mutex> slk(state_mu_);
        if (gid != 0 && !groups_[size_t(gid - 1)].active) return LVI_ERR_INVALID_ARG;
        cfg_.slot_groups[slot] = int32_t(gid);
        slots_[slot].group = gid;
        sync_sdk_routing_locked();
        broadcast_group_sync_locked(0);
    }
    events_.emit(LVI_EVENT_GROUPS_CHANGED, LviState(state_.load()), LVI_OK, slot + 1,
                 "Channel group changed");
    return LVI_OK;
}

LviErrorCode IntercomEngine::set_channel_label(uint32_t slot, const std::string& label) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    const std::string def_lbl = "CAM " + std::to_string(slot + 1);
    const std::string clean = label.empty() ? def_lbl : label.substr(0, 31);
    const bool is_custom = (clean != def_lbl);
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        detail::copy_cstr(cfg_.slot_labels[slot], clean);
    }
    uint32_t sdk_cid = 0;
    uint8_t tstate = 0;
    bool rec = false;
    {
        std::lock_guard<std::mutex> lk(state_mu_);
        slots_[slot].label_customized = is_custom;
        slots_[slot].custom_label = is_custom ? clean : std::string();
        slots_[slot].label = is_custom ? clean : (!slots_[slot].remote_label.empty() ? slots_[slot].remote_label : def_lbl);
        sdk_cid = slots_[slot].sdk_camera_id;
        tstate = slots_[slot].tally_state;
        rec = slots_[slot].rec_trigger;
    }
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (sdk_handle_ && cfg_.role == LVI_ROLE_DIRECTOR && sdk_cid != 0) {
        lv_tally_intercom_set_camera_tally(sdk_handle_, sdk_cid, tstate, clean.c_str(), rec ? 1 : 0);
    }
    return LVI_OK;
}

LviErrorCode IntercomEngine::set_channel_tally(uint32_t slot, uint8_t tally_state, bool rec_trigger) {
    if (slot >= LVI_MAX_CHANNELS || tally_state > LVI_TALLY_PROGRAM) return LVI_ERR_INVALID_ARG;

    struct TallyPush {
        uint32_t cid;
        uint8_t state;
        std::string label;
        bool rec;
    };
    std::vector<TallyPush> pushes;

    {
        std::lock_guard<std::mutex> lk(state_mu_);
        if (tally_state == LVI_TALLY_PROGRAM && exclusive_pgm_tally_) {
            for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
                if (i != slot && slots_[i].tally_state == LVI_TALLY_PROGRAM) {
                    slots_[i].tally_state = LVI_TALLY_STANDBY;
                    if (slots_[i].sdk_camera_id != 0) {
                        pushes.push_back({slots_[i].sdk_camera_id, LVI_TALLY_STANDBY,
                                          slots_[i].label, slots_[i].rec_trigger});
                    }
                }
            }
        }
        slots_[slot].tally_state = tally_state;
        slots_[slot].rec_trigger = rec_trigger;
        if (slots_[slot].sdk_camera_id != 0) {
            pushes.push_back({slots_[slot].sdk_camera_id, tally_state, slots_[slot].label, rec_trigger});
        }
    }

    {
        std::shared_lock<std::shared_mutex> slk(sdk_mu_);
        if (sdk_handle_ && cfg_.role == LVI_ROLE_DIRECTOR) {
            for (const auto& p : pushes) {
                lv_tally_intercom_set_camera_tally(sdk_handle_, p.cid, p.state, p.label.c_str(),
                                                   p.rec ? 1 : 0);
            }
        }
    }
    events_.emit(LVI_EVENT_TALLY_CHANGED, LviState(state_.load()), LVI_OK, slot + 1, "Tally updated");
    return LVI_OK;
}

LviErrorCode IntercomEngine::sync_channel_badge(uint32_t slot) {
    if (slot >= LVI_MAX_CHANNELS) return LVI_ERR_INVALID_ARG;
    LV_VideoConfigSync vc{};
    {
        std::lock_guard<std::mutex> lk(state_mu_);
        if (slots_[slot].sdk_camera_id == 0) return LVI_ERR_NOT_RUNNING;
        vc.camera_id = slots_[slot].sdk_camera_id;
        vc.assigned_cam_number = uint8_t(slot + 1);
        detail::copy_cstr(vc.assigned_cam_tag, slots_[slot].label);
        vc.flags = 0x08;  // SyncAck / badge update
    }
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (!sdk_handle_) return LVI_ERR_NOT_RUNNING;
    return lv_tally_intercom_send_video_config_sync(sdk_handle_, &vc) == LV_OK ? LVI_OK : LVI_ERR_SOCKET;
}

void IntercomEngine::beltpack_update_telemetry(uint8_t battery_pct, int8_t temp_c) {
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (sdk_handle_) {
        lv_tally_intercom_update_camera_telemetry(sdk_handle_, battery_pct, temp_c);
    }
}

LviErrorCode IntercomEngine::beltpack_join_group(uint8_t group_id) {
#ifdef LV_HAVE_INTERCOM_GROUPS_V2
    if (group_id > LVI_MAX_GROUPS) return LVI_ERR_INVALID_ARG;
    if (role_atomic_.load(std::memory_order_acquire) != LVI_ROLE_BELTPACK) {
        return LVI_ERR_INVALID_ARG;
    }
    std::shared_lock<std::shared_mutex> slk(sdk_mu_);
    if (!sdk_handle_) return LVI_ERR_NOT_RUNNING;
    return lv_intercom_request_group_join(sdk_handle_, group_id) == LV_OK ? LVI_OK : LVI_ERR_SOCKET;
#else
    (void)group_id;
    return LVI_ERR_NOT_RUNNING;
#endif
}

int IntercomEngine::inject_mic_pcm(const float* samples, int frames) {
    if (!samples || frames <= 0) return LVI_ERR_INVALID_ARG;
    if (!running_.load(std::memory_order_acquire)) return LVI_ERR_NOT_RUNNING;

    constexpr int kMaxChunk = 1920;
    float work[kMaxChunk];
    int offset = 0;
    float best_peak = -120.0f;
    bool any_gate_open = false;
    bool chime_was_active = false;
    const bool is_director = (role_atomic_.load(std::memory_order_acquire) == LVI_ROLE_DIRECTOR);
    const float st_gain = sidetone_gain_atomic_.load(std::memory_order_relaxed);

    while (offset < frames) {
        const int n = std::min(kMaxChunk, frames - offset);
        std::memcpy(work, samples + offset, size_t(n) * sizeof(float));
        bool g_open = false;
        bool c_act = false;
        const float pk = dsp_.process_mic(work, n, g_open, c_act);
        best_peak = std::max(best_peak, pk);
        any_gate_open = any_gate_open || g_open;
        chime_was_active = chime_was_active || c_act;

        if (effective_talk_atomic_.load(std::memory_order_acquire) || c_act) {
#if defined(LV_HAVE_PER_CAMERA_INTERCOM_RX) && defined(LV_HAVE_INTERCOM_GROUPS_V2)
            if (is_director) {
                std::lock_guard<std::mutex> mlk(mix_mu_);
                for (int k = 0; k < n; ++k) {
                    director_tx_fifo_.push_back(work[k]);
                    if (st_gain > 0.0f) {
                        director_sidetone_fifo_.push_back(work[k] * st_gain);
                    }
                }
                while (director_tx_fifo_.size() > 9600) director_tx_fifo_.pop_front();
                while (director_sidetone_fifo_.size() > 9600) director_sidetone_fifo_.pop_front();
            } else {
                std::shared_lock<std::shared_mutex> slk(sdk_mu_);
                if (sdk_handle_) {
                    lv_intercom_push_mic_pcm(sdk_handle_, work, n);
                }
            }
#else
            std::shared_lock<std::shared_mutex> slk(sdk_mu_);
            if (sdk_handle_) {
                lv_intercom_push_mic_pcm(sdk_handle_, work, n);
            }
#endif
        }
        offset += n;
    }

    tx_peak_dbfs_.store(best_peak, std::memory_order_relaxed);
    gate_open_atomic_.store(any_gate_open, std::memory_order_relaxed);

    if (chime_was_active && !dsp_.is_chime_active()) {
        std::lock_guard<std::mutex> stlk(state_mu_);
        sync_sdk_routing_locked();
    }
    return LVI_OK;
}

int IntercomEngine::pull_rx_pcm(float* out_samples, int frames) {
    if (!out_samples || frames <= 0) return 0;
    std::memset(out_samples, 0, size_t(frames) * sizeof(float));
    if (!running_.load(std::memory_order_acquire)) return 0;

#if defined(LV_HAVE_PER_CAMERA_INTERCOM_RX) && defined(LV_HAVE_INTERCOM_GROUPS_V2)
    if (role_atomic_.load(std::memory_order_acquire) == LVI_ROLE_DIRECTOR) {
        int got = 0;
        int st_got = 0;
        constexpr int kMaxStackFrames = 1920;
        const int cap = std::min(frames, kMaxStackFrames);
        float st_buf[kMaxStackFrames]{};
        {
            std::lock_guard<std::mutex> mlk(mix_mu_);
            if (!director_rx_primed_) {
                if (int(director_rx_ring_.size()) >= 960 ||
                    (director_rx_idle_ticks_ >= 3 && !director_rx_ring_.empty())) {
                    director_rx_primed_ = true;
                }
            }
            if (director_rx_primed_) {
                got = std::min<int>(frames, int(director_rx_ring_.size()));
                for (int i = 0; i < got; ++i) {
                    out_samples[i] = director_rx_ring_.front();
                    director_rx_ring_.pop_front();
                }
                if (director_rx_ring_.empty() && director_rx_idle_ticks_ >= 3) {
                    director_rx_primed_ = false;
                }
            }
            st_got = std::min<int>(cap, int(director_sidetone_fifo_.size()));
            for (int i = 0; i < st_got; ++i) {
                st_buf[i] = director_sidetone_fifo_.front();
                director_sidetone_fifo_.pop_front();
            }
        }
        const float target_rx = listen_muted_atomic_.load(std::memory_order_relaxed)
                                    ? 0.0f
                                    : rx_volume_atomic_.load(std::memory_order_relaxed);
        VoiceDsp::apply_smooth_gain(out_samples, frames, target_rx, rx_smooth_gain_);
        float overall_peak = 0.0f;
        for (int i = 0; i < frames; ++i) {
            float v = out_samples[i] + (i < st_got ? st_buf[i] : 0.0f);
            v = std::clamp(v, -1.0f, 1.0f);
            out_samples[i] = v;
            overall_peak = std::max(overall_peak, std::fabs(v));
        }
        rx_peak_dbfs_.store(detail::linear_to_dbfs(overall_peak), std::memory_order_relaxed);
        return std::max(got, st_got);
    }
#endif

    int got = 0;
    int st_got = 0;
    constexpr int kMaxBpFrames = 1920;
    const int bp_cap = std::min(frames, kMaxBpFrames);
    float bp_st_buf[kMaxBpFrames]{};
    {
        std::shared_lock<std::shared_mutex> slk(sdk_mu_);
        if (sdk_handle_) {
            got = lv_intercom_pull_rx_pcm(sdk_handle_, out_samples, frames);
            if (sidetone_gain_atomic_.load(std::memory_order_relaxed) > 0.0f) {
                st_got = lv_intercom_pull_sidetone_pcm(sdk_handle_, bp_st_buf, bp_cap);
            }
        }
    }
#ifndef LV_HAVE_PER_CAMERA_INTERCOM_RX
    if (got > 0 && role_atomic_.load(std::memory_order_acquire) == LVI_ROLE_DIRECTOR) {
        fallback_rx_ns_.process(out_samples, frames);
    }
#endif
    const float target = listen_muted_atomic_.load(std::memory_order_relaxed)
                             ? 0.0f
                             : rx_volume_atomic_.load(std::memory_order_relaxed);
    float pk = VoiceDsp::apply_smooth_gain(out_samples, frames, target > 0.0f ? 1.0f : 0.0f,
                                           rx_smooth_gain_);
    if (st_got > 0) {
        float overall_peak = 0.0f;
        for (int i = 0; i < frames; ++i) {
            const float v = std::clamp(out_samples[i] + (i < st_got ? bp_st_buf[i] : 0.0f), -1.0f, 1.0f);
            out_samples[i] = v;
            overall_peak = std::max(overall_peak, std::fabs(v));
        }
        pk = std::max(pk, detail::linear_to_dbfs(overall_peak));
    }
    rx_peak_dbfs_.store(pk, std::memory_order_relaxed);
    return std::max(got, st_got);
}

std::vector<LviChannelInfo> IntercomEngine::list_channels() const {
    std::lock_guard<std::mutex> lk(state_mu_);
    std::vector<LviChannelInfo> out(LVI_MAX_CHANNELS);
    for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
        const auto& s = slots_[i];
        auto& d = out[i];
        std::memset(&d, 0, sizeof(d));
        d.slot_index = i;
        d.camera_id = s.camera_id;
        std::string disp_lbl = s.label;
        if (s.online && !s.label_customized) {
            int same_cnt = 0;
            for (const auto& other : slots_) {
                if (other.online && other.label == s.label) ++same_cnt;
            }
            if (same_cnt > 1) {
                disp_lbl = s.label + " (#" + std::to_string(i + 1) + ")";
            }
        }
        detail::copy_cstr(d.label, disp_lbl);
        detail::copy_cstr(d.address, s.address);
        d.tally_state = s.tally_state;
        d.rec_trigger = s.rec_trigger ? 1 : 0;
        d.talk_to_op = s.talk_latched ? 1 : 0;
        d.talk_momentary = s.talk_momentary ? 1 : 0;
        d.listen_from_op = s.listen_from_op ? 1 : 0;
        d.group = int32_t(s.group);
        d.battery_pct = s.battery_pct;
        d.temp_c = s.temp_c;
        d.online = s.online ? 1 : 0;
        d.operator_speaking = s.operator_speaking ? 1 : 0;
        const float post_pk = slot_post_nr_peak_atomic_[i].load(std::memory_order_relaxed);
        d.voice_peak_dbfs =
            (s.online && s.listen_from_op && post_pk > -119.0f) ? post_pk : s.voice_peak_dbfs;
        d.tally_tx_count = s.tally_tx_count;
        d.intercom_rx_pkts = s.intercom_rx_pkts;
        d.intercom_tx_pkts = s.intercom_tx_pkts;
        d.assigned_cam_number = s.assigned_cam_number;
        d.config_synced = s.config_synced ? 1 : 0;
        detail::copy_cstr(d.assigned_cam_tag, s.assigned_cam_tag);
        d.nr_enabled = s.nr_enabled ? 1 : 0;
        d.nr_custom = s.nr_custom ? 1 : 0;
        d.nr_intensity = s.nr_intensity;
        d.nr_reduction_db = s.online ? cam_ns_[i].reduction_db() : 0.0f;
    }
    return out;
}

LviTelemetry IntercomEngine::telemetry() const {
    LviTelemetry t{};
    t.state = state_.load(std::memory_order_acquire);
    t.role = cfg_.role;

    LV_IntercomStats stats{};
    {
        std::shared_lock<std::shared_mutex> slk(sdk_mu_);
        if (sdk_handle_) {
            lv_tally_intercom_get_stats(sdk_handle_, &stats);
        }
    }

    t.bound_port = stats.bound_port;
    t.director_speaking = stats.director_speaking;
    t.wifi_redundancy = stats.wifi_redundancy;
    t.ducking_gain = stats.running ? stats.ducking_gain : 1.0f;
    t.tx_packets = stats.tx_packets;
    t.rx_packets = stats.rx_packets;
    t.duplicates_dropped = stats.duplicates_dropped;

    const float local_tx = tx_peak_dbfs_.load(std::memory_order_relaxed);
    const float local_rx = rx_peak_dbfs_.load(std::memory_order_relaxed);
    t.tx_peak_dbfs = (local_tx > -119.0f) ? local_tx : stats.tx_peak_dbfs;
    t.rx_peak_dbfs = (local_rx > -119.0f) ? local_rx : stats.rx_peak_dbfs;
    t.mic_gate_open = gate_open_atomic_.load(std::memory_order_relaxed) ? 1 : 0;
    t.chime_active = dsp_.is_chime_active() ? 1 : 0;
    t.talk_transmitting = effective_talk_atomic_.load(std::memory_order_relaxed) ? 1 : 0;
    t.director_nr_reduction_db = dsp_.nr_reduction_db();

    {
        std::lock_guard<std::mutex> alk(audio_mu_);
        if (audio_io_) {
            t.audio_input_active = audio_io_->input_active() ? 1 : 0;
            t.audio_output_active = audio_io_->output_active() ? 1 : 0;
        }
    }

    {
        std::lock_guard<std::mutex> stlk(state_mu_);
        t.ptt_held = ptt_held_ ? 1 : 0;
        t.latch_active = latch_active_ ? 1 : 0;
        t.all_call = all_call_ ? 1 : 0;
        t.group_a_talk = (groups_[0].active && groups_[0].talk_active) ? 1 : 0;
        t.group_b_talk = (groups_[1].active && groups_[1].talk_active) ? 1 : 0;
        t.mic_muted = mic_muted_ ? 1 : 0;
        t.listen_muted = listen_muted_ ? 1 : 0;
        t.beltpack_tally = bp_tally_;
        t.beltpack_rec_trigger = bp_rec_trigger_ ? 1 : 0;
        t.beltpack_tally_rev = bp_tally_rev_;
        detail::copy_cstr(t.beltpack_assigned_label, bp_assigned_label_);
        t.beltpack_group_id = bp_group_id_;
        t.beltpack_allow_group_switch = bp_allow_group_switch_ ? 1 : 0;
        t.beltpack_group_partyline = bp_group_partyline_ ? 1 : 0;
        t.beltpack_group_count = uint8_t(std::min<size_t>(bp_groups_.size(), LVI_MAX_GROUPS));
        t.beltpack_group_name[0] = '\0';
        for (const auto& g : bp_groups_) {
            if (g.id == bp_group_id_) {
                detail::copy_cstr(t.beltpack_group_name, g.name);
                break;
            }
        }
        t.fec_recovered = fec_recovered_;
        t.plc_concealed = plc_concealed_;
        t.voice_bitrate_kbps = voice_bitrate_kbps_;
        t.voice_frame_ms = voice_frame_ms_;
        t.tx_kbps = tx_kbps_;
        t.rx_kbps = rx_kbps_;
        t.director_nr_enabled = director_nr_enabled_ ? 1 : 0;
        t.director_nr_intensity = director_nr_intensity_;
        t.cameras_nr_enabled = cameras_nr_enabled_ ? 1 : 0;
        t.cameras_nr_intensity = cameras_nr_intensity_;

        for (const auto& s : slots_) {
            if (s.online) ++t.online_count;
            if (s.operator_speaking) ++t.speaking_count;
        }
    }

    const uint64_t t0 = start_time_us_.load(std::memory_order_relaxed);
    if (running_.load(std::memory_order_acquire) && t0 > 0) {
        t.uptime_ms = (detail::now_steady_us() - t0) / 1000ull;
    }
    return t;
}

std::string IntercomEngine::connection_qr_uri() const {
    std::string ip;
    std::string name;
    uint16_t port = 5024;
    {
        std::lock_guard<std::mutex> lk(api_mu_);
        ip = NicManager::resolve_advertised_ipv4(cfg_.bind_ip);
        name = cfg_.desk_name;
        port = cfg_.intercom_port ? cfg_.intercom_port : 5024;
    }
    {
        std::shared_lock<std::shared_mutex> slk(sdk_mu_);
        if (sdk_handle_) {
            const uint16_t bp = lv_tally_intercom_port(sdk_handle_);
            if (bp != 0) port = bp;
        }
    }
    return detail::build_intercom_qr_uri(ip, port, name);
}

void IntercomEngine::set_event_callback(LviEventCallback cb, void* user_data) {
    events_.set_callback(cb, user_data);
}

int IntercomEngine::poll_event(LviEvent& out_event) {
    return events_.poll(out_event);
}

}  // namespace lvi

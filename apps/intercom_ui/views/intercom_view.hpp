#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "app/app_state.hpp"
#include "theme/studio_theme.hpp"

namespace lvi::ui {

struct IntercomViewCallbacks {
    std::function<void(bool)> on_ptt_changed;
    std::function<void(bool)> on_latch_changed;
    std::function<void(bool)> on_all_call_changed;
    std::function<void(uint8_t, bool)> on_group_talk_changed;
    std::function<void(const std::string&, uint8_t, bool)> on_create_group;
    std::function<void(uint8_t, const std::string&, uint8_t, bool)> on_update_group;
    std::function<void(uint8_t)> on_delete_group;
    std::function<void(bool)> on_allow_client_group_switch_changed;
    std::function<void(uint8_t)> on_beltpack_join_group;
    std::function<void()> on_trigger_chime;
    std::function<void(bool)> on_mic_mute_changed;
    std::function<void(bool)> on_listen_mute_changed;
    std::function<void(float)> on_mic_gain_changed;
    std::function<void(float)> on_rx_volume_changed;
    std::function<void(float)> on_sidetone_changed;
    std::function<void(bool)> on_exclusive_pgm_changed;

    // Spectral Noise Suppressor (Director/Beltpack TX, Global Cameras RX, Per-Camera RX)
    std::function<void(bool, float)> on_director_nr_changed;
    std::function<void(bool, float)> on_cameras_global_nr_changed;
    std::function<void()> on_apply_global_nr_all;
    std::function<void(uint32_t, bool, float, bool)> on_channel_nr_changed;

    // Per-channel (Director mode)
    std::function<void(uint32_t, bool)> on_channel_talk_changed;
    std::function<void(uint32_t, bool)> on_channel_momentary_changed;
    std::function<void(uint32_t, bool)> on_channel_listen_changed;
    std::function<void(uint32_t, int)> on_channel_group_changed;
    std::function<void(uint32_t, const std::string&)> on_channel_rename;
    std::function<void(uint32_t, LviTallyState, bool)> on_channel_tally_changed;

    // Navigation & port retry
    std::function<void()> on_open_connections_tab;
    std::function<void()> on_retry_port_5022;
};

void render_intercom_view(AppState& state, uint64_t now_ms, const StudioPalette& pal,
                          const StudioFonts& fonts, const IntercomViewCallbacks& cbs);

}  // namespace lvi::ui

#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "app/app_state.hpp"
#include "theme/studio_theme.hpp"

namespace lvi::ui {

struct MonitoringViewCallbacks {
    std::function<void()> on_reset_counters;
    std::function<void(float)> on_mic_gain_changed;
    std::function<void(bool)> on_mic_mute_changed;
    std::function<void(float)> on_rx_volume_changed;
    std::function<void(bool)> on_listen_mute_changed;
    std::function<void(float)> on_sidetone_changed;
    std::function<void(bool, float)> on_noise_gate_changed;
    std::function<void(bool, float)> on_director_nr_changed;
    std::function<void(bool, float)> on_cameras_global_nr_changed;
    std::function<void()> on_apply_global_nr_all;
    std::function<void(float)> on_ducking_db_changed;
    std::function<void(const std::string&, const std::string&)> on_audio_devices_changed;
    std::function<void(bool, uint32_t)> on_wifi_redundancy_changed;
    std::function<void(bool)> on_exclusive_pgm_changed;
    std::function<void(bool)> on_chime_enabled_changed;
    std::function<void(int, int, bool, bool, bool)> on_voice_profile_changed;
    std::function<void(bool)> on_allow_client_group_switch_changed;
    std::function<void(const LviConfig&)> on_restart_with_config;
    std::function<void()> on_save_config;
};

void render_monitoring_view(AppState& state, const StudioPalette& pal, const StudioFonts& fonts,
                            const MonitoringViewCallbacks& cbs);

}  // namespace lvi::ui

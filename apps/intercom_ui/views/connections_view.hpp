#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "app/app_state.hpp"
#include "theme/studio_theme.hpp"

namespace lvi::ui {

struct ConnectionsViewCallbacks {
    std::function<void()> on_scan_lan;
    std::function<void()> on_copy_address;
    std::function<void()> on_copy_ip_port;
    std::function<void(LviRole)> on_switch_role;
    std::function<void(uint32_t, bool)> on_channel_talk_toggle;
    std::function<void(uint32_t)> on_sync_badge;
    std::function<void(const std::string& ip, uint16_t port, uint32_t station_id,
                       const std::string& label)>
        on_connect_beltpack;
};

void render_connections_view(AppState& state, const StudioPalette& pal, const StudioFonts& fonts,
                             const ConnectionsViewCallbacks& cbs);

}  // namespace lvi::ui

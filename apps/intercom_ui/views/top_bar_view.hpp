#pragma once

#include <functional>

#include "app/app_state.hpp"
#include "theme/studio_theme.hpp"

namespace lvi::ui {

struct TopBarCallbacks {
    std::function<void(ActiveTab)> on_tab_changed;
    std::function<void(LviRole)> on_role_changed;
    std::function<void(float)> on_scale_changed;
    std::function<void()> on_toggle_theme;
    std::function<void(UiLang)> on_lang_changed;
    std::function<void()> on_save_config;
    std::function<void()> on_trigger_chime;
};

void render_top_bar(AppState& state, const StudioPalette& pal, const StudioFonts& fonts,
                    const TopBarCallbacks& cbs);

}  // namespace lvi::ui

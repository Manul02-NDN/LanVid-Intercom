#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <string>

#include "app/app_state.hpp"
#include "lanvid_intercom/intercom_engine.hpp"
#include "theme/studio_theme.hpp"

namespace lvi::ui {

class IntercomApp {
public:
    bool init(SDL_Window* window, SDL_Renderer* renderer, const AppLaunchOptions& opts);
    void shutdown();

    void handle_sdl_event(const SDL_Event& ev, uint64_t now_ms);
    void tick_and_render(uint64_t now_ms);

    void set_theme(UiThemeMode mode);
    void set_lang(UiLang lang);
    void set_tab(ActiveTab tab) { state_.tab = tab; }
    void switch_role(LviRole role, uint64_t now_ms);

    uint16_t bound_port() const { return state_.telemetry.bound_port; }
    AppState& state() noexcept { return state_; }
    lvi::Intercom& engine() noexcept { return engine_; }

private:
    std::string ui_prefs_path() const;
    void save_ui_prefs() const;
    void load_ui_prefs();
    void sync_edit_fields_from_config();
    void refresh_backend_state(uint64_t now_ms);
    void restart_with_config(const LviConfig& next, uint64_t now_ms);
    void render_toast(uint64_t now_ms, const StudioPalette& pal);

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool disable_config_io_ = false;
    bool theme_dirty_ = true;
    bool space_ptt_held_ = false;

    lvi::Intercom engine_;
    AppState state_{};
    StudioFonts fonts_{};
};

}  // namespace lvi::ui

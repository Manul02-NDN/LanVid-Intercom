#include "app/intercom_app.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <imgui.h>

#include "theme/i18n.hpp"
#include "views/connections_view.hpp"
#include "views/intercom_view.hpp"
#include "views/monitoring_view.hpp"
#include "views/top_bar_view.hpp"

namespace lvi::ui {

std::string IntercomApp::ui_prefs_path() const {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    if (const char* app = std::getenv("APPDATA"); app && *app) {
        return (fs::path(app) / "LanVid Intercom" / "ui_prefs.txt").string();
    }
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / "Library" / "Application Support" / "LanVid Intercom" /
                "ui_prefs.txt")
            .string();
    }
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return (fs::path(xdg) / "lanvid-intercom" / "ui_prefs.txt").string();
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / ".config" / "lanvid-intercom" / "ui_prefs.txt").string();
    }
#endif
    return "lanvid_intercom_ui_prefs.txt";
}

void IntercomApp::save_ui_prefs() const {
    if (disable_config_io_) return;
    namespace fs = std::filesystem;
    const fs::path p(ui_prefs_path());
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::trunc);
    if (!out.is_open()) return;
    out << "lang=" << (state_.lang == UiLang::En ? "en" : "uk") << "\n";
    out << "theme=" << (state_.theme == UiThemeMode::Light ? "light" : "dark") << "\n";
    out << "scale=" << state_.ui_scale << "\n";
}

void IntercomApp::load_ui_prefs() {
    if (disable_config_io_) return;
    std::ifstream in(ui_prefs_path());
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq);
        const std::string v = line.substr(eq + 1);
        if (k == "lang") state_.lang = (v == "en") ? UiLang::En : UiLang::Uk;
        else if (k == "theme") state_.theme = (v == "light") ? UiThemeMode::Light : UiThemeMode::Dark;
        else if (k == "scale") state_.ui_scale = std::clamp(std::strtof(v.c_str(), nullptr), 0.75f, 1.50f);
    }
}

void IntercomApp::sync_edit_fields_from_config() {
    std::snprintf(state_.edit_desk_name, sizeof(state_.edit_desk_name), "%s", state_.config.desk_name);
    std::snprintf(state_.edit_studio_ip, sizeof(state_.edit_studio_ip), "%s", state_.config.studio_ip);
    state_.edit_intercom_port =
        int(state_.telemetry.bound_port ? state_.telemetry.bound_port : state_.config.intercom_port);
    state_.edit_discovery_port = int(state_.config.discovery_port);
    state_.edit_studio_port = int(state_.config.studio_port);
    state_.edit_station_id = int(state_.config.station_id);
    std::snprintf(state_.edit_station_label, sizeof(state_.edit_station_label), "%s",
                  state_.config.station_label);
    state_.edit_wifi_stagger_us = int(state_.config.wifi_stagger_us);

    // Extract resolved LAN IP from connection QR URI ("host=...") for crisp UI display
    state_.local_lan_ip = "127.0.0.1";
    const auto hpos = state_.qr_uri.find("host=");
    if (hpos != std::string::npos) {
        const size_t start = hpos + 5;
        const size_t end = state_.qr_uri.find('&', start);
        const std::string extracted =
            state_.qr_uri.substr(start, end == std::string::npos ? std::string::npos : (end - start));
        if (!extracted.empty()) state_.local_lan_ip = extracted;
    }
}

bool IntercomApp::init(SDL_Window* window, SDL_Renderer* renderer, const AppLaunchOptions& opts) {
    window_ = window;
    renderer_ = renderer;
    disable_config_io_ = opts.disable_config_io;

    state_.theme = opts.initial_theme;
    state_.lang = opts.initial_lang;
    state_.tab = opts.initial_tab;
    load_ui_prefs();
    if (opts.disable_config_io) {
        state_.theme = opts.initial_theme;
        state_.lang = opts.initial_lang;
    }

    const float density = window_ ? SDL_GetWindowPixelDensity(window_) : 1.0f;
    fonts_ = load_studio_fonts(density);
    theme_dirty_ = true;

    state_.runtime_info = lvi::Intercom::runtime_info();
    state_.nics = lvi::Intercom::list_network_interfaces(false);
    state_.audio_devices = lvi::Intercom::list_audio_devices();

    LviConfig cfg = lvi::Intercom::default_config();
    if (!disable_config_io_) {
        lvi_load_config(nullptr, &cfg);
    } else {
        std::snprintf(cfg.config_path, sizeof(cfg.config_path), "none");
    }

    if (opts.initial_role >= 0) cfg.role = opts.initial_role;
    if (!opts.override_host.empty()) {
        std::snprintf(cfg.studio_ip, sizeof(cfg.studio_ip), "%s", opts.override_host.c_str());
    }
    if (opts.allow_ephemeral_port) {
        cfg.allow_ephemeral_port = 1;
        cfg.intercom_port = opts.override_port;
        cfg.enable_discovery = 0;
        cfg.enable_video_discovery = 0;
        cfg.enable_mdns = 0;
    } else if (opts.override_port != 0) {
        cfg.intercom_port = opts.override_port;
        cfg.studio_port = opts.override_port;
    }
    if (opts.disable_audio) {
        cfg.enable_audio_io = 0;
    }

    const int rc = engine_.start(cfg);
    if (rc != LVI_OK) {
        cfg.allow_ephemeral_port = 1;
        cfg.intercom_port = 0;
        engine_.start(cfg);
    }

    state_.config = engine_.config();
    state_.telemetry = engine_.telemetry();
    state_.channels = engine_.list_channels();
    state_.qr_uri = engine_.connection_qr_uri();
    sync_edit_fields_from_config();
    return true;
}

void IntercomApp::shutdown() {
    if (state_.auto_save_config && !disable_config_io_) {
        engine_.save_config();
        save_ui_prefs();
    }
    engine_.stop();
    window_ = nullptr;
    renderer_ = nullptr;
}

void IntercomApp::set_theme(UiThemeMode mode) {
    if (state_.theme != mode) {
        state_.theme = mode;
        theme_dirty_ = true;
        save_ui_prefs();
    }
}

void IntercomApp::set_lang(UiLang lang) {
    if (state_.lang != lang) {
        state_.lang = lang;
        save_ui_prefs();
    }
}

void IntercomApp::switch_role(LviRole role, uint64_t now_ms) {
    if (state_.config.role == int32_t(role)) return;
    LviConfig next = state_.config;
    next.role = int32_t(role);
    restart_with_config(next, now_ms);
    if (role == LVI_ROLE_BELTPACK && !disable_config_io_) {
        state_.discovered_desks = lvi::Intercom::scan_lan_desks(350, 0);
    }
    state_.show_toast(tr(state_.lang, Str::ToastRoleSwitched), now_ms);
}

void IntercomApp::handle_sdl_event(const SDL_Event& ev, uint64_t now_ms) {
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_WINDOW_MINIMIZED ||
        ev.type == SDL_EVENT_WINDOW_HIDDEN) {
        if (space_ptt_held_) {
            space_ptt_held_ = false;
            engine_.set_ptt(false);
        }
        for (uint32_t i = 0; i < LVI_MAX_CHANNELS; ++i) {
            if (state_.talk_is_down[i]) {
                state_.talk_is_down[i] = false;
                engine_.set_channel_momentary_talk(i, false);
            }
        }
        return;
    }
    if (ev.type == SDL_EVENT_KEY_DOWN && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
            return;  // Let ImGui handle modal/popup keyboard navigation & Escape without firing PTT/Latch
        }
        const SDL_Keycode key = ev.key.key;
        const bool mod_cmd = (ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
        const bool mod_shift = (ev.key.mod & SDL_KMOD_SHIFT) != 0;

        if (key == SDLK_SPACE && !ev.key.repeat) {
            space_ptt_held_ = true;
            engine_.set_ptt(true);
        } else if (key == SDLK_L && !mod_cmd) {
            engine_.set_latch(state_.telemetry.latch_active == 0);
        } else if (key == SDLK_A && !mod_cmd && state_.config.role == LVI_ROLE_DIRECTOR) {
            engine_.set_all_call(state_.telemetry.all_call == 0);
        } else if (key == SDLK_G && !mod_cmd && state_.config.role == LVI_ROLE_DIRECTOR) {
            if (!state_.groups.empty()) {
                engine_.set_group_talk(state_.groups[0].id, state_.groups[0].talk_active == 0);
            }
        } else if (key == SDLK_H && !mod_cmd && state_.config.role == LVI_ROLE_DIRECTOR) {
            if (state_.groups.size() >= 2) {
                engine_.set_group_talk(state_.groups[1].id, state_.groups[1].talk_active == 0);
            }
        } else if (key == SDLK_M && !mod_cmd) {
            if (mod_shift) {
                const bool nm = (state_.telemetry.mic_muted == 0);
                state_.config.mic_muted = nm ? 1 : 0;
                engine_.set_mic_mute(nm);
            } else {
                const bool nl = (state_.telemetry.listen_muted == 0);
                state_.config.listen_muted = nl ? 1 : 0;
                engine_.set_listen_mute(nl);
            }
        } else if (key == SDLK_B && !mod_cmd) {
            if (state_.config.chime_enabled) {
                engine_.trigger_call_chime();
                state_.show_toast(tr(state_.lang, Str::ToastChimeSent), now_ms);
            }
        } else if (mod_cmd && (key == SDLK_EQUALS || key == SDLK_KP_PLUS)) {
            state_.ui_scale = std::clamp(state_.ui_scale + 0.05f, 0.75f, 1.50f);
            theme_dirty_ = true;
            save_ui_prefs();
        } else if (mod_cmd && (key == SDLK_MINUS || key == SDLK_KP_MINUS)) {
            state_.ui_scale = std::clamp(state_.ui_scale - 0.05f, 0.75f, 1.50f);
            theme_dirty_ = true;
            save_ui_prefs();
        } else if (mod_cmd && key == SDLK_0) {
            state_.ui_scale = 1.0f;
            theme_dirty_ = true;
            save_ui_prefs();
        } else if (state_.config.role == LVI_ROLE_DIRECTOR && key >= SDLK_1 && key <= SDLK_8) {
            const uint32_t slot = uint32_t(key - SDLK_1);
            if (slot < state_.channels.size()) {
                engine_.set_channel_talk(slot, state_.channels[slot].talk_to_op == 0);
            }
        }
    } else if (ev.type == SDL_EVENT_KEY_UP) {
        if (ev.key.key == SDLK_SPACE && space_ptt_held_) {
            space_ptt_held_ = false;
            engine_.set_ptt(false);
        }
    }
}

void IntercomApp::refresh_backend_state(uint64_t now_ms) {
    while (auto ev = engine_.poll_event()) {
        (void)ev;
    }

    // Live audio meters, isolated groups & channel states updated smoothly every frame
    state_.telemetry = engine_.telemetry();
    state_.channels = engine_.list_channels();
    state_.groups = engine_.list_groups();

    // Sample 60s history chart at 4 Hz (250 ms)
    if (now_ms >= state_.last_sample_ms + 250ull || state_.last_sample_ms == 0) {
        state_.last_sample_ms = now_ms;
        if (state_.qr_uri.empty()) state_.qr_uri = engine_.connection_qr_uri();

        const bool dup_ev = (state_.telemetry.duplicates_dropped > state_.prev_dup_drops);
        state_.prev_dup_drops = state_.telemetry.duplicates_dropped;

        TelemetrySample s{};
        s.tx_kbps = float(state_.telemetry.tx_kbps);
        s.rx_kbps = float(state_.telemetry.rx_kbps);
        s.tx_peak_dbfs = state_.telemetry.tx_peak_dbfs;
        s.rx_peak_dbfs = state_.telemetry.rx_peak_dbfs;
        s.speaking_count = state_.telemetry.speaking_count;
        s.dup_event = dup_ev;
        state_.history.push(s);
    }
}

void IntercomApp::restart_with_config(const LviConfig& next, uint64_t now_ms) {
    engine_.stop();
    const int rc = engine_.start(next);
    if (rc != LVI_OK) {
        engine_.start(state_.config);
        state_.show_toast(tr(state_.lang, Str::ToastRestartFailed), now_ms, true);
        return;
    }
    state_.config = engine_.config();
    state_.telemetry = engine_.telemetry();
    state_.channels = engine_.list_channels();
    state_.qr_uri = engine_.connection_qr_uri();
    sync_edit_fields_from_config();
    if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
    state_.show_toast(tr(state_.lang, Str::ToastSettingsApplied), now_ms);
}

void IntercomApp::render_toast(uint64_t now_ms, const StudioPalette& pal) {
    if (state_.toast_text.empty() || now_ms >= state_.toast_until_ms) return;
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const ImVec2 tsz = ImGui::CalcTextSize(state_.toast_text.c_str());
    const float w = std::min(disp.x - 40.0f, tsz.x + 28.0f);
    const float h = 34.0f;
    const float bottom_offset = (state_.tab == ActiveTab::Intercom) ? 94.0f : 24.0f;
    const ImVec2 p0((disp.x - w) * 0.5f, disp.y - h - bottom_offset);
    const ImVec2 p1(p0.x + w, p0.y + h);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec4 bg = state_.toast_is_error ? pal.accent_red_bg : pal.bg_card;
    const ImVec4 br = state_.toast_is_error ? pal.accent_red : pal.accent_blue;
    dl->AddRectFilled(p0, p1, to_u32(bg), 10.0f);
    dl->AddRect(p0, p1, to_u32(br), 10.0f);
    dl->AddText(ImVec2(p0.x + 14.0f, p0.y + (h - tsz.y) * 0.5f), to_u32(pal.text_primary),
                state_.toast_text.c_str());
}

void IntercomApp::tick_and_render(uint64_t now_ms) {
    refresh_backend_state(now_ms);

    const StudioPalette& pal = get_palette(state_.theme);
    if (theme_dirty_) {
        apply_imgui_theme(pal, state_.ui_scale);
        ImGui::GetIO().FontGlobalScale = state_.ui_scale;
        theme_dirty_ = false;
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);

    const ImGuiWindowFlags root_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoResize |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus |
                                        ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollbar |
                                        ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, pal.bg_canvas);
    ImGui::Begin("##LanVidIntercomRoot", nullptr, root_flags);
    ImGui::PopStyleColor();

    // ---- Top Navigation Bar ----
    {
        TopBarCallbacks tcbs;
        tcbs.on_tab_changed = [&](ActiveTab t) { state_.tab = t; };
        tcbs.on_role_changed = [&](LviRole r) { switch_role(r, now_ms); };
        tcbs.on_scale_changed = [&](float s) {
            state_.ui_scale = std::clamp(s, 0.75f, 1.50f);
            theme_dirty_ = true;
            save_ui_prefs();
        };
        tcbs.on_toggle_theme = [&]() {
            set_theme(state_.theme == UiThemeMode::Dark ? UiThemeMode::Light : UiThemeMode::Dark);
        };
        tcbs.on_lang_changed = [&](UiLang l) { set_lang(l); };
        tcbs.on_save_config = [&]() {
            engine_.save_config();
            save_ui_prefs();
            state_.show_toast(tr(state_.lang, Str::ToastConfigSaved), now_ms);
        };
        tcbs.on_trigger_chime = [&]() {
            engine_.trigger_call_chime();
            state_.show_toast(tr(state_.lang, Str::ToastChimeSent), now_ms);
        };
        render_top_bar(state_, pal, fonts_, tcbs);
    }

    // ---- Active Studio View ----
    if (state_.tab == ActiveTab::Intercom) {
        IntercomViewCallbacks icbs;
        icbs.on_ptt_changed = [&](bool h) { engine_.set_ptt(h); };
        icbs.on_latch_changed = [&](bool on) { engine_.set_latch(on); };
        icbs.on_all_call_changed = [&](bool on) { engine_.set_all_call(on); };
        icbs.on_group_talk_changed = [&](uint8_t gid, bool on) {
            engine_.set_group_talk(gid, on);
        };
        icbs.on_create_group = [&](const std::string& name, uint8_t color_idx, bool pl) {
            if (engine_.create_group(name, color_idx, pl) > 0) {
                state_.config = engine_.config();
                state_.groups = engine_.list_groups();
                if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
                state_.show_toast(tr(state_.lang, Str::ToastGroupCreated), now_ms);
            }
        };
        icbs.on_update_group = [&](uint8_t gid, const std::string& name, uint8_t color_idx,
                                   bool pl) {
            engine_.update_group(gid, name, color_idx, pl);
            state_.config = engine_.config();
            state_.groups = engine_.list_groups();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_delete_group = [&](uint8_t gid) {
            if (engine_.delete_group(gid) == LVI_OK) {
                if (state_.group_filter_id == int(gid)) state_.group_filter_id = 0;
                state_.config = engine_.config();
                state_.groups = engine_.list_groups();
                if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
                state_.show_toast(tr(state_.lang, Str::ToastGroupDeleted), now_ms);
            }
        };
        icbs.on_allow_client_group_switch_changed = [&](bool allow) {
            engine_.set_allow_client_group_switch(allow);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_beltpack_join_group = [&](uint8_t gid) {
            engine_.beltpack_join_group(gid);
        };
        icbs.on_trigger_chime = [&]() {
            if (state_.config.chime_enabled) {
                engine_.trigger_call_chime();
                state_.show_toast(tr(state_.lang, Str::ToastChimeSent), now_ms);
            }
        };
        icbs.on_mic_mute_changed = [&](bool m) {
            state_.config.mic_muted = m ? 1 : 0;
            engine_.set_mic_mute(m);
        };
        icbs.on_listen_mute_changed = [&](bool m) {
            state_.config.listen_muted = m ? 1 : 0;
            engine_.set_listen_mute(m);
        };
        icbs.on_mic_gain_changed = [&](float g) {
            state_.config.mic_gain = g;
            engine_.set_mic_gain(g);
        };
        icbs.on_rx_volume_changed = [&](float v) {
            state_.config.rx_volume = v;
            engine_.set_rx_volume(v);
        };
        icbs.on_sidetone_changed = [&](float s) {
            state_.config.sidetone_gain = s;
            engine_.set_sidetone_gain(s);
        };
        icbs.on_exclusive_pgm_changed = [&](bool ex) {
            state_.config.exclusive_pgm_tally = ex ? 1 : 0;
            engine_.set_exclusive_pgm_tally(ex);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_director_nr_changed = [&](bool en, float inten) {
            state_.config.director_nr_enabled = en ? 1 : 0;
            state_.config.director_nr_intensity = inten;
            engine_.set_director_nr(en, inten);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_cameras_global_nr_changed = [&](bool en, float inten) {
            engine_.set_cameras_global_nr(en, inten);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_apply_global_nr_all = [&]() {
            engine_.apply_global_nr_to_all_channels();
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
            state_.show_toast(tr(state_.lang, Str::ToastNrAppliedAll), now_ms);
        };
        icbs.on_channel_nr_changed = [&](uint32_t slot, bool en, float inten, bool is_custom) {
            engine_.set_channel_nr(slot, en, inten, is_custom);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_channel_talk_changed = [&](uint32_t slot, bool on) {
            engine_.set_channel_talk(slot, on);
        };
        icbs.on_channel_momentary_changed = [&](uint32_t slot, bool held) {
            engine_.set_channel_momentary_talk(slot, held);
        };
        icbs.on_channel_listen_changed = [&](uint32_t slot, bool on) {
            engine_.set_channel_listen(slot, on);
        };
        icbs.on_channel_group_changed = [&](uint32_t slot, int gid) {
            engine_.set_channel_group(slot, gid);
            state_.config = engine_.config();
            state_.groups = engine_.list_groups();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_channel_rename = [&](uint32_t slot, const std::string& nm) {
            engine_.set_channel_label(slot, nm);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        icbs.on_channel_tally_changed = [&](uint32_t slot, LviTallyState st, bool rec) {
            engine_.set_channel_tally(slot, st, rec);
        };
        icbs.on_open_connections_tab = [&]() { state_.tab = ActiveTab::Connections; };
        icbs.on_retry_port_5022 = [&]() {
            LviConfig next = state_.config;
            if (next.intercom_port == 0) next.intercom_port = 5024;
            next.allow_ephemeral_port = 0;
            restart_with_config(next, now_ms);
        };
        render_intercom_view(state_, now_ms, pal, fonts_, icbs);
    } else if (state_.tab == ActiveTab::Connections) {
        ConnectionsViewCallbacks ccbs;
        ccbs.on_scan_lan = [&]() {
            state_.nics = lvi::Intercom::list_network_interfaces(false);
            auto found = lvi::Intercom::scan_lan_desks(350, 0);
            if (state_.config.role == LVI_ROLE_DIRECTOR) {
                const uint16_t bp = state_.telemetry.bound_port;
                found.erase(std::remove_if(found.begin(), found.end(), [&](const LviDiscoveredDesk& d) {
                                return d.port == bp &&
                                       (std::strcmp(d.ip, "127.0.0.1") == 0 ||
                                        state_.local_lan_ip == d.ip);
                            }),
                            found.end());
            }
            state_.discovered_desks = std::move(found);
            state_.qr_uri = engine_.connection_qr_uri();
            sync_edit_fields_from_config();
            state_.show_toast(tr(state_.lang, Str::ToastScanComplete), now_ms);
        };
        ccbs.on_copy_address = [&]() {
            SDL_SetClipboardText(state_.qr_uri.c_str());
            state_.show_toast(tr(state_.lang, Str::ToastCopiedClipboard), now_ms);
        };
        ccbs.on_copy_ip_port = [&]() {
            const uint16_t bp =
                state_.telemetry.bound_port ? state_.telemetry.bound_port : state_.config.intercom_port;
            const std::string ep = state_.local_lan_ip + ":" + std::to_string(bp);
            SDL_SetClipboardText(ep.c_str());
            state_.show_toast(tr(state_.lang, Str::ToastCopiedClipboard), now_ms);
        };
        ccbs.on_switch_role = [&](LviRole r) { switch_role(r, now_ms); };
        ccbs.on_channel_talk_toggle = [&](uint32_t slot, bool on) {
            engine_.set_channel_talk(slot, on);
        };
        ccbs.on_sync_badge = [&](uint32_t slot) {
            engine_.sync_channel_badge(slot);
            state_.show_toast(tr(state_.lang, Str::ToastBadgeSynced), now_ms);
        };
        ccbs.on_connect_beltpack = [&](const std::string& ip, uint16_t port, uint32_t sid,
                                       const std::string& lbl) {
            LviConfig next = state_.config;
            next.role = LVI_ROLE_BELTPACK;
            std::snprintf(next.studio_ip, sizeof(next.studio_ip), "%s", ip.c_str());
            next.studio_port = port;
            next.station_id = sid;
            std::snprintf(next.station_label, sizeof(next.station_label), "%s", lbl.c_str());
            restart_with_config(next, now_ms);
            state_.tab = ActiveTab::Intercom;
        };
        render_connections_view(state_, pal, fonts_, ccbs);
    } else {
        MonitoringViewCallbacks mcbs;
        mcbs.on_reset_counters = [&]() {
            state_.history.reset();
            state_.show_toast(tr(state_.lang, Str::ToastCountersReset), now_ms);
        };
        mcbs.on_mic_gain_changed = [&](float g) {
            state_.config.mic_gain = g;
            engine_.set_mic_gain(g);
        };
        mcbs.on_mic_mute_changed = [&](bool m) {
            state_.config.mic_muted = m ? 1 : 0;
            engine_.set_mic_mute(m);
        };
        mcbs.on_rx_volume_changed = [&](float v) {
            state_.config.rx_volume = v;
            engine_.set_rx_volume(v);
        };
        mcbs.on_listen_mute_changed = [&](bool m) {
            state_.config.listen_muted = m ? 1 : 0;
            engine_.set_listen_mute(m);
        };
        mcbs.on_sidetone_changed = [&](float s) {
            state_.config.sidetone_gain = s;
            engine_.set_sidetone_gain(s);
        };
        mcbs.on_noise_gate_changed = [&](bool en, float db) {
            state_.config.noise_gate_enabled = en ? 1 : 0;
            state_.config.noise_gate_db = db;
            engine_.set_noise_gate(en, db);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_director_nr_changed = [&](bool en, float inten) {
            state_.config.director_nr_enabled = en ? 1 : 0;
            state_.config.director_nr_intensity = inten;
            engine_.set_director_nr(en, inten);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_cameras_global_nr_changed = [&](bool en, float inten) {
            engine_.set_cameras_global_nr(en, inten);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_apply_global_nr_all = [&]() {
            engine_.apply_global_nr_to_all_channels();
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
            state_.show_toast(tr(state_.lang, Str::ToastNrAppliedAll), now_ms);
        };
        mcbs.on_ducking_db_changed = [&](float db) {
            state_.config.auto_ducking_db = db;
            engine_.set_auto_ducking_db(db);
        };
        mcbs.on_audio_devices_changed = [&](const std::string& mic, const std::string& hp) {
            std::snprintf(state_.config.mic_device_id, sizeof(state_.config.mic_device_id), "%s",
                          mic.c_str());
            std::snprintf(state_.config.headphones_device_id,
                          sizeof(state_.config.headphones_device_id), "%s", hp.c_str());
            engine_.set_audio_devices(mic, hp);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_wifi_redundancy_changed = [&](bool en, uint32_t stag) {
            state_.config.wifi_redundancy = en ? 1 : 0;
            state_.config.wifi_stagger_us = stag;
            engine_.set_wifi_redundancy(en, stag);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_exclusive_pgm_changed = [&](bool ex) {
            state_.config.exclusive_pgm_tally = ex ? 1 : 0;
            engine_.set_exclusive_pgm_tally(ex);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_chime_enabled_changed = [&](bool en) {
            state_.config.chime_enabled = en ? 1 : 0;
            engine_.set_chime_enabled(en);
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_voice_profile_changed = [&](int br, int fm, bool fec, bool dtx, bool clar) {
            engine_.set_voice_profile(br, fm, fec, dtx, clar);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_allow_client_group_switch_changed = [&](bool allow) {
            engine_.set_allow_client_group_switch(allow);
            state_.config = engine_.config();
            if (state_.auto_save_config && !disable_config_io_) engine_.save_config();
        };
        mcbs.on_restart_with_config = [&](const LviConfig& next) {
            restart_with_config(next, now_ms);
        };
        mcbs.on_save_config = [&]() {
            engine_.save_config();
            save_ui_prefs();
            state_.show_toast(tr(state_.lang, Str::ToastConfigSaved), now_ms);
        };
        render_monitoring_view(state_, pal, fonts_, mcbs);
    }

    ImGui::End();
    render_toast(now_ms, pal);
}

}  // namespace lvi::ui

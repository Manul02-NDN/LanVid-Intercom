// LanVid Intercom — Native Cross-Platform Broadcast Intercom (macOS, Windows, Linux)
// Built on LanVid Protocol (LVSP v1 / Opus 48 kHz Duplex Intercom & Tally) + SDL3 + Studio UI.

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include <lanvid/lanvid_sdk.h>

#include "app/intercom_app.hpp"

namespace {

bool save_renderer_bmp(SDL_Renderer* renderer, const std::string& path) {
    SDL_Surface* surf = SDL_RenderReadPixels(renderer, nullptr);
    if (!surf) return false;
    const bool ok = SDL_SaveBMP(surf, path.c_str());
    SDL_DestroySurface(surf);
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    lvi::ui::AppLaunchOptions opts;
    bool demo_loopback = false;
    std::string capture_dir;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--theme" && i + 1 < argc) {
            const std::string t = argv[++i];
            opts.initial_theme =
                (t == "light") ? lvi::ui::UiThemeMode::Light : lvi::ui::UiThemeMode::Dark;
        } else if (arg == "--lang" && i + 1 < argc) {
            const std::string l = argv[++i];
            opts.initial_lang = (l == "en") ? lvi::ui::UiLang::En : lvi::ui::UiLang::Uk;
        } else if (arg == "--role" && i + 1 < argc) {
            const std::string r = argv[++i];
            opts.initial_role = (r == "beltpack") ? LVI_ROLE_BELTPACK : LVI_ROLE_DIRECTOR;
        } else if (arg == "--tab" && i + 1 < argc) {
            const std::string tab = argv[++i];
            if (tab == "connections") opts.initial_tab = lvi::ui::ActiveTab::Connections;
            else if (tab == "monitoring") opts.initial_tab = lvi::ui::ActiveTab::Monitoring;
            else opts.initial_tab = lvi::ui::ActiveTab::Intercom;
        } else if (arg == "--port" && i + 1 < argc) {
            opts.override_port = uint16_t(std::atoi(argv[++i]));
        } else if (arg == "--host" && i + 1 < argc) {
            opts.override_host = argv[++i];
        } else if (arg == "--no-audio") {
            opts.disable_audio = true;
        } else if (arg == "--demo-loopback") {
            demo_loopback = true;
            opts.disable_config_io = true;
            opts.allow_ephemeral_port = true;
            opts.disable_audio = true;
        } else if (arg == "--capture-screenshots" && i + 1 < argc) {
            capture_dir = argv[++i];
            opts.disable_config_io = true;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    const SDL_WindowFlags wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    SDL_Window* window = SDL_CreateWindow("LanVid Intercom", 1360, 840, wflags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 920, 600);

    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    lvi::ui::IntercomApp app;
    app.init(window, renderer, opts);

    // Optional built-in 3-station loopback simulator for live visual verification
    std::atomic<bool> stop_demo{false};
    std::thread demo_thread;
    if (demo_loopback) {
        const uint16_t port = app.bound_port();
        app.engine().set_channel_label(0, "CAM 1 — Wide");
        app.engine().set_channel_label(1, "CAM 2 — Stage");
        app.engine().set_channel_label(2, "Sound Desk");
        app.engine().set_channel_label(3, "Lighting OP");
        app.engine().set_channel_tally(0, LVI_TALLY_PROGRAM, true);
        app.engine().set_channel_tally(1, LVI_TALLY_PREVIEW, false);
        app.engine().set_channel_talk(0, true);
        app.engine().set_channel_nr(1, true, 0.85f, true);
        app.engine().set_channel_nr(2, false, 0.0f, true);

        demo_thread = std::thread([port, &stop_demo, &app]() {
            LvTallyIntercomHandle* c1 =
                lv_tally_intercom_create_camera("127.0.0.1", port, 1, "CAM 1 — Wide");
            LvTallyIntercomHandle* c2 =
                lv_tally_intercom_create_camera("127.0.0.1", port, 2, "CAM 2 — Stage");
            LvTallyIntercomHandle* c3 =
                lv_tally_intercom_create_camera("127.0.0.1", port, 3, "Sound Desk");
            if (c1) {
                lv_tally_intercom_update_camera_telemetry(c1, 88, 36);
                lv_intercom_set_state(c1, 1, 0, 1.0f, 0.0f);
            }
            if (c2) {
                lv_tally_intercom_update_camera_telemetry(c2, 74, 34);
                lv_intercom_set_state(c2, 0, 0, 1.0f, 0.0f);
            }
            if (c3) {
                lv_tally_intercom_update_camera_telemetry(c3, 100, 31);
                lv_intercom_set_state(c3, 1, 0, 1.0f, 0.0f);
            }

            float tone[480]{};
            float dir_tone[480]{};
            float rx_sink[480]{};
            double phase = 0.0;
            int tick = 0;
            while (!stop_demo.load(std::memory_order_acquire)) {
                for (int i = 0; i < 480; ++i) {
                    tone[i] = float(std::sin(phase) * 0.25);
                    dir_tone[i] = float(std::sin(phase * 1.25) * 0.22);
                    phase += 6.2831853 * 440.0 / 48000.0;
                }
                if (c1) {
                    lv_tally_intercom_poll(c1);
                    lv_intercom_push_mic_pcm(c1, tone, 480);
                    lv_intercom_pull_rx_pcm(c1, rx_sink, 480);
                }
                if (c2) {
                    lv_tally_intercom_poll(c2);
                    lv_intercom_pull_rx_pcm(c2, rx_sink, 480);
                }
                if (c3) {
                    lv_tally_intercom_poll(c3);
                    if ((tick / 30) % 2 == 0) lv_intercom_push_mic_pcm(c3, tone, 480);
                    lv_intercom_pull_rx_pcm(c3, rx_sink, 480);
                }
                if (app.state().config.role == LVI_ROLE_DIRECTOR) {
                    app.engine().inject_mic_pcm(dir_tone, 480);
                    app.engine().pull_rx_pcm(rx_sink, 480);
                }
                ++tick;
                SDL_Delay(10);
            }
            if (c1) lv_tally_intercom_destroy(c1);
            if (c2) lv_tally_intercom_destroy(c2);
            if (c3) lv_tally_intercom_destroy(c3);
        });
    }

    bool running = true;
    int frame_count = 0;
    if (!capture_dir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(capture_dir, ec);
    }

    while (running) {
        const uint64_t now_ms = SDL_GetTicks();

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT) running = false;
            if (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                ev.window.windowID == SDL_GetWindowID(window)) {
                running = false;
            }
            app.handle_sdl_event(ev, now_ms);
        }

        if (!capture_dir.empty()) {
            if (frame_count == 55) {
                app.set_tab(lvi::ui::ActiveTab::Intercom);
            } else if (frame_count == 75) {
                app.set_tab(lvi::ui::ActiveTab::Connections);
            } else if (frame_count == 95) {
                app.set_tab(lvi::ui::ActiveTab::Monitoring);
                app.state().pending_monitoring_scroll_y = 0.0f;
            } else if (frame_count == 112) {
                app.state().pending_monitoring_scroll_y = 430.0f;
            } else if (frame_count == 128) {
                app.set_theme(lvi::ui::UiThemeMode::Light);
                app.set_tab(lvi::ui::ActiveTab::Intercom);
            } else if (frame_count == 145) {
                app.set_lang(lvi::ui::UiLang::En);
                app.set_theme(lvi::ui::UiThemeMode::Dark);
                app.switch_role(LVI_ROLE_BELTPACK, now_ms);
                app.set_tab(lvi::ui::ActiveTab::Intercom);
            }
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        app.tick_and_render(now_ms);

        ImGui::Render();
        const auto& pal = lvi::ui::get_palette(app.state().theme);
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColorFloat(renderer, pal.bg_canvas.x, pal.bg_canvas.y, pal.bg_canvas.z,
                                    1.0f);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);

        if (!capture_dir.empty()) {
            if (frame_count == 65) save_renderer_bmp(renderer, capture_dir + "/01_intercom_dark_uk.bmp");
            else if (frame_count == 85) save_renderer_bmp(renderer, capture_dir + "/02_connections_dark_uk.bmp");
            else if (frame_count == 105) save_renderer_bmp(renderer, capture_dir + "/03_monitoring_dark_uk.bmp");
            else if (frame_count == 120) save_renderer_bmp(renderer, capture_dir + "/04_settings_dark_uk.bmp");
            else if (frame_count == 137) save_renderer_bmp(renderer, capture_dir + "/05_intercom_light_uk.bmp");
            else if (frame_count == 158) {
                save_renderer_bmp(renderer, capture_dir + "/06_beltpack_dark_en.bmp");
                running = false;
            }
        }

        SDL_RenderPresent(renderer);
        ++frame_count;
    }

    stop_demo.store(true, std::memory_order_release);
    if (demo_thread.joinable()) demo_thread.join();

    app.shutdown();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

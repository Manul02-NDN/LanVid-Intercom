#include "views/monitoring_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <imgui.h>

#include "theme/i18n.hpp"
#include "theme/studio_icons.hpp"
#include "theme/studio_widgets.hpp"

namespace lvi::ui {

namespace {

void draw_setting_row_header(const char* title, const char* sub, const StudioPalette& pal,
                             const StudioFonts& fonts) {
    ImGui::TextColored(pal.text_primary, "%s", title);
    if (sub && *sub) {
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_muted, "%s", sub);
        if (fonts.small) ImGui::PopFont();
    }
}

}  // namespace

void render_monitoring_view(AppState& state, const StudioPalette& pal, const StudioFonts& fonts,
                            const MonitoringViewCallbacks& cbs) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("##monitoring_scroll", ImGui::GetContentRegionAvail(), false);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    if (state.pending_monitoring_scroll_y >= 0.0f) {
        ImGui::SetScrollY(state.pending_monitoring_scroll_y);
        state.pending_monitoring_scroll_y = -1.0f;
    }

    const float full_w = ImGui::GetContentRegionAvail().x;
    const float content_w = std::min(1280.0f, std::max(700.0f, full_w - 56.0f));
    const float margin_x = std::max(20.0f, (full_w - content_w) * 0.5f);

    ImGui::SetCursorPos(ImVec2(margin_x, 22.0f));
    ImGui::BeginGroup();

    const LviTelemetry& tel = state.telemetry;

    // ---- Page Title ----
    if (fonts.title) ImGui::PushFont(fonts.title);
    ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::MonPageTitle));
    if (fonts.title) ImGui::PopFont();
    ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::MonPageSubtitle));
    ImGui::Dummy(ImVec2(0.0f, 16.0f));

    // ---- Section 1: Telemetry Header + 4 KPI Cards + Live Chart ----
    const ImVec2 sec_p = ImGui::GetCursorScreenPos();
    ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::SectionTelemetry));

    char proto_pill[96];
    std::snprintf(proto_pill, sizeof(proto_pill), "LanVid LVSP v1 · UDP :%u",
                  unsigned(tel.bound_port));
    const char* rst_lbl = tr(state.lang, Str::BtnResetCounters);
    const float rst_w = ImGui::CalcTextSize(rst_lbl).x + 22.0f;
    if (fonts.small) ImGui::PushFont(fonts.small);
    const float pill_w = ImGui::CalcTextSize(proto_pill).x + 16.0f;
    if (fonts.small) ImGui::PopFont();

    ImGui::SetCursorScreenPos(ImVec2(sec_p.x + content_w - (pill_w + 8.0f + rst_w), sec_p.y - 3.0f));
    studio_badge(proto_pill, pal.accent_blue_bg, pal.accent_blue_text, fonts);
    ImGui::SameLine(0.0f, 8.0f);
    if (studio_secondary_button("##mon_rst", rst_lbl, pal, 26.0f, rst_w)) {
        if (cbs.on_reset_counters) cbs.on_reset_counters();
    }

    ImGui::SetCursorScreenPos(ImVec2(sec_p.x, sec_p.y + 30.0f));

    const float kpi_gap = 12.0f;
    const float kpi_w = (content_w - kpi_gap * 3.0f) * 0.25f;
    const float kpi_h = 114.0f;

    // KPI 1: Voice Traffic
    char v_kbps[32], b_pkts[32], sub_kbps[96];
    const double total_kbps = tel.tx_kbps + tel.rx_kbps;
    std::snprintf(v_kbps, sizeof(v_kbps), "%.1f", total_kbps);
    std::snprintf(b_pkts, sizeof(b_pkts), "%llu pkt",
                  static_cast<unsigned long long>(tel.tx_packets + tel.rx_packets));
    std::snprintf(sub_kbps, sizeof(sub_kbps), "TX %.1f · RX %.1f %s · Opus", tel.tx_kbps, tel.rx_kbps,
                  tr(state.lang, Str::UnitKbps));
    studio_kpi_card("##kpi_voice", kpi_w, kpi_h, tr(state.lang, Str::KpiVoiceTraffic), b_pkts, v_kbps,
                    tr(state.lang, Str::UnitKbps), sub_kbps,
                    std::clamp(float(total_kbps / 240.0), 0.08f, 1.0f), pal.accent_blue, pal, fonts);

    // KPI 2: Active Stations
    ImGui::SameLine(0.0f, kpi_gap);
    char v_st[32], b_role[32], sub_st[96];
    if (state.config.role == LVI_ROLE_DIRECTOR) {
        std::snprintf(v_st, sizeof(v_st), "%u", unsigned(tel.online_count));
        std::snprintf(b_role, sizeof(b_role), "/ %d", LVI_MAX_CHANNELS);
        std::snprintf(sub_st, sizeof(sub_st),
                      state.lang == UiLang::Uk ? "Говорять: %u · Режим: Режисер"
                                               : "Speaking: %u · Role: Director",
                      unsigned(tel.speaking_count));
    } else {
        std::snprintf(v_st, sizeof(v_st), "#%u", unsigned(state.config.station_id));
        std::snprintf(b_role, sizeof(b_role), "Beltpack");
        std::snprintf(sub_st, sizeof(sub_st), "%s:%u", state.config.studio_ip,
                      unsigned(state.config.studio_port));
    }
    studio_kpi_card("##kpi_stations", kpi_w, kpi_h, tr(state.lang, Str::KpiActiveStations), b_role,
                    v_st, state.config.role == LVI_ROLE_DIRECTOR ? "ch" : "", sub_st,
                    state.config.role == LVI_ROLE_DIRECTOR
                        ? std::clamp(float(tel.online_count) / 8.0f, 0.08f, 1.0f)
                        : 1.0f,
                    pal.accent_green, pal, fonts);

    // KPI 3: Wi-Fi 1+1 + FEC/PLC Reliability (clickable pill toggles Wi-Fi redundancy!)
    ImGui::SameLine(0.0f, kpi_gap);
    char v_dup[32], sub_dup[96];
    std::snprintf(v_dup, sizeof(v_dup), "%llu",
                  static_cast<unsigned long long>(tel.fec_recovered + tel.duplicates_dropped));
    std::snprintf(sub_dup, sizeof(sub_dup),
                  state.lang == UiLang::Uk ? "FEC %llu · PLC %llu · Дубл %llu"
                                           : "FEC %llu · PLC %llu · Dup %llu",
                  static_cast<unsigned long long>(tel.fec_recovered),
                  static_cast<unsigned long long>(tel.plc_concealed),
                  static_cast<unsigned long long>(tel.duplicates_dropped));
    bool wifi_pill_clicked = false;
    studio_kpi_card("##kpi_wifi", kpi_w, kpi_h, tr(state.lang, Str::KpiReliability),
                    tel.wifi_redundancy ? "1+1 ON" : "1+1 OFF", v_dup, "rec", sub_dup,
                    tel.wifi_redundancy ? 0.92f : 0.35f,
                    tel.wifi_redundancy ? pal.accent_purple : pal.accent_amber, pal, fonts, true,
                    &wifi_pill_clicked, tel.wifi_redundancy != 0);
    if (wifi_pill_clicked && cbs.on_wifi_redundancy_changed) {
        cbs.on_wifi_redundancy_changed(tel.wifi_redundancy == 0, state.config.wifi_stagger_us);
    }

    // KPI 4: Audio Engine & Uptime
    ImGui::SameLine(0.0f, kpi_gap);
    char v_aud[32], b_io[32], sub_aud[96];
    std::snprintf(v_aud, sizeof(v_aud), "%d",
                  state.config.voice_bitrate_kbps > 0 ? state.config.voice_bitrate_kbps : 16);
    std::snprintf(b_io, sizeof(b_io), "%s/%s", tel.audio_input_active ? "MIC" : "--",
                  tel.audio_output_active ? "IFB" : "--");
    const uint64_t up_s = tel.uptime_ms / 1000ull;
    std::snprintf(sub_aud, sizeof(sub_aud), "%d ms Opus · %02llu:%02llu",
                  state.config.voice_frame_ms > 0 ? state.config.voice_frame_ms : 20,
                  static_cast<unsigned long long>(up_s / 60ull),
                  static_cast<unsigned long long>(up_s % 60ull));
    studio_kpi_card("##kpi_audio", kpi_w, kpi_h, tr(state.lang, Str::KpiAudioEngine), b_io, v_aud,
                    "kbps", sub_aud, (tel.audio_output_active || tel.audio_input_active) ? 0.90f : 0.25f,
                    (tel.audio_output_active || tel.audio_input_active) ? pal.accent_green
                                                                        : pal.accent_amber,
                    pal, fonts);

    ImGui::Dummy(ImVec2(0.0f, 14.0f));

    // ---- Real-Time Multi-Series Voice Chart ----
    studio_intercom_chart_card("##live_ic_chart", content_w, 244.0f, state.history, tel, state.config,
                               state.lang, pal, fonts);

    ImGui::Dummy(ImVec2(0.0f, 18.0f));

    // ---- Section 2: Studio Audio Console (Vertical MIC TX & IFB RX Faders + Hardware Pickers) ----
    if (begin_studio_card("##audio_console_card", ImVec2(content_w, 0.0f), pal, 18.0f, 14.0f, true)) {
        const float aw = ImGui::GetContentRegionAvail().x;
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::SectionAudioConsole));
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // Left: Dual Vertical Studio Faders (MIC TX + IFB RX)
        float mic_g = state.config.mic_gain;
        bool mic_m = (state.config.mic_muted != 0);
        if (studio_audio_fader_vertical("##fader_mic", tr(state.lang, Str::LabelFaderMic),
                                        tel.tx_peak_dbfs, &mic_g, 2.0f, &mic_m, pal, fonts)) {
            if (mic_g != state.config.mic_gain && cbs.on_mic_gain_changed) cbs.on_mic_gain_changed(mic_g);
            if ((mic_m ? 1 : 0) != state.config.mic_muted && cbs.on_mic_mute_changed) {
                cbs.on_mic_mute_changed(mic_m);
            }
        }
        ImGui::SameLine(0.0f, 14.0f);
        float rx_v = state.config.rx_volume;
        bool rx_m = (state.config.listen_muted != 0);
        if (studio_audio_fader_vertical("##fader_ifb", tr(state.lang, Str::LabelFaderIfb),
                                        tel.rx_peak_dbfs, &rx_v, 2.0f, &rx_m, pal, fonts)) {
            if (rx_v != state.config.rx_volume && cbs.on_rx_volume_changed) cbs.on_rx_volume_changed(rx_v);
            if ((rx_m ? 1 : 0) != state.config.listen_muted && cbs.on_listen_mute_changed) {
                cbs.on_listen_mute_changed(rx_m);
            }
        }

        // Right: Hardware Device Selectors + Sidetone + Noise Gate + Auto-Ducking
        ImGui::SameLine(0.0f, 26.0f);
        const float right_ctrl_w = std::max(280.0f, aw - 220.0f);
        ImGui::BeginGroup();

        // Microphone dropdown
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelMicDevice));
        std::string cur_mic = tr(state.lang, Str::DeviceSystemDefault);
        for (const auto& d : state.audio_devices) {
            if (!d.is_input) continue;
            if ((state.config.mic_device_id[0] != '\0' && std::strcmp(d.id, state.config.mic_device_id) == 0) ||
                (state.config.mic_device_id[0] == '\0' && d.is_default)) {
                cur_mic = d.name;
                break;
            }
        }
        ImGui::SetNextItemWidth(right_ctrl_w);
        if (ImGui::BeginCombo("##mic_dev_combo", cur_mic.c_str())) {
            if (ImGui::Selectable(tr(state.lang, Str::DeviceSystemDefault),
                                  state.config.mic_device_id[0] == '\0')) {
                if (cbs.on_audio_devices_changed) {
                    cbs.on_audio_devices_changed("", state.config.headphones_device_id);
                }
            }
            for (const auto& d : state.audio_devices) {
                if (!d.is_input) continue;
                const bool sel = (std::strcmp(d.id, state.config.mic_device_id) == 0);
                if (ImGui::Selectable(d.name, sel)) {
                    if (cbs.on_audio_devices_changed) {
                        cbs.on_audio_devices_changed(d.id, state.config.headphones_device_id);
                    }
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Dummy(ImVec2(0.0f, 6.0f));

        // Headphones dropdown
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelHeadphonesDevice));
        std::string cur_hp = tr(state.lang, Str::DeviceSystemDefault);
        for (const auto& d : state.audio_devices) {
            if (d.is_input) continue;
            if ((state.config.headphones_device_id[0] != '\0' &&
                 std::strcmp(d.id, state.config.headphones_device_id) == 0) ||
                (state.config.headphones_device_id[0] == '\0' && d.is_default)) {
                cur_hp = d.name;
                break;
            }
        }
        ImGui::SetNextItemWidth(right_ctrl_w);
        if (ImGui::BeginCombo("##hp_dev_combo", cur_hp.c_str())) {
            if (ImGui::Selectable(tr(state.lang, Str::DeviceSystemDefault),
                                  state.config.headphones_device_id[0] == '\0')) {
                if (cbs.on_audio_devices_changed) {
                    cbs.on_audio_devices_changed(state.config.mic_device_id, "");
                }
            }
            for (const auto& d : state.audio_devices) {
                if (d.is_input) continue;
                const bool sel = (std::strcmp(d.id, state.config.headphones_device_id) == 0);
                if (ImGui::Selectable(d.name, sel)) {
                    if (cbs.on_audio_devices_changed) {
                        cbs.on_audio_devices_changed(state.config.mic_device_id, d.id);
                    }
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // Sidetone monitoring slider (full width; dead Program Auto-Ducking stub removed)
        ImGui::BeginGroup();
        ImGui::TextColored(pal.text_secondary, "%s (%d%%)", tr(state.lang, Str::LabelSidetone),
                           int(state.config.sidetone_gain * 100.0f + 0.5f));
        float st = state.config.sidetone_gain;
        if (studio_slider_float("##sl_sidetone", &st, 0.0f, 1.0f, pal, right_ctrl_w)) {
            if (cbs.on_sidetone_changed) cbs.on_sidetone_changed(st);
        }
        ImGui::EndGroup();

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));

        // Spectral Noise Suppressor — Director/Mic TX (with quick presets)
        {
            bool dnr = (state.config.director_nr_enabled != 0);
            float dnr_i = state.config.director_nr_intensity;
            const int dnr_pct = int(dnr_i * 100.0f + 0.5f);
            const bool dnr_act = dnr && (dnr_pct > 0);
            if (studio_toggle("##mon_dir_nr_tog", &dnr, pal)) {
                if (cbs.on_director_nr_changed) {
                    cbs.on_director_nr_changed(dnr, (dnr && dnr_i <= 0.01f) ? 0.50f : dnr_i);
                }
            }
            ImGui::SameLine(0.0f, 10.0f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_primary, "%s · %d%%", tr(state.lang, Str::LabelDirectorNrFull),
                               dnr_act ? dnr_pct : 0);
            if (dnr_act && tel.director_nr_reduction_db >= 1.0f) {
                ImGui::SameLine(0.0f, 8.0f);
                char rdb[24];
                std::snprintf(rdb, sizeof(rdb), "-%.1f dB", tel.director_nr_reduction_db);
                studio_badge(rdb, pal.accent_blue_bg, pal.accent_blue_text, fonts);
            }
            if (studio_slider_float("##mon_dir_nr_sl", &dnr_i, 0.0f, 1.0f, pal, right_ctrl_w,
                                    &pal.accent_blue, !dnr_act)) {
                if (cbs.on_director_nr_changed) {
                    cbs.on_director_nr_changed(dnr_i > 0.005f, dnr_i);
                }
            }
            ImGui::Dummy(ImVec2(0.0f, 4.0f));
            const float pvals[4] = {0.0f, 0.30f, 0.55f, 0.85f};
            const Str plbls[4] = {Str::NrPresetOff, Str::NrPresetSoft, Str::NrPresetStudio,
                                  Str::NrPresetStrong};
            for (int pi = 0; pi < 4; ++pi) {
                if (pi > 0) ImGui::SameLine(0.0f, 6.0f);
                const bool sel = (pi == 0) ? !dnr_act
                                           : (dnr_act && std::fabs(dnr_i - pvals[pi]) < 0.04f);
                char pid[24];
                std::snprintf(pid, sizeof(pid), "##dnr_p_%d", pi);
                if (studio_preset_chip(pid, tr(state.lang, plbls[pi]), sel, pal, fonts)) {
                    if (cbs.on_director_nr_changed) {
                        cbs.on_director_nr_changed(pi != 0, pvals[pi]);
                    }
                }
            }
        }

        // Global Cameras RX Noise Suppressor (Director mode)
        if (state.config.role == LVI_ROLE_DIRECTOR) {
            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            bool cnr = (state.config.cameras_nr_enabled != 0);
            float cnr_i = state.config.cameras_nr_intensity;
            const int cnr_pct = int(cnr_i * 100.0f + 0.5f);
            const bool cnr_act = cnr && (cnr_pct > 0);
            int custom_cnt = 0;
            for (const auto& ch : state.channels) {
                if (ch.nr_custom) ++custom_cnt;
            }
            if (studio_toggle("##mon_cams_nr_tog", &cnr, pal)) {
                if (cbs.on_cameras_global_nr_changed) {
                    cbs.on_cameras_global_nr_changed(cnr, (cnr && cnr_i <= 0.01f) ? 0.50f : cnr_i);
                }
            }
            ImGui::SameLine(0.0f, 10.0f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_primary, "%s · %d%%", tr(state.lang, Str::LabelCamerasNrFull),
                               cnr_act ? cnr_pct : 0);
            ImGui::SameLine(0.0f, 10.0f);
            char apply_lbl[40];
            if (custom_cnt > 0) {
                std::snprintf(apply_lbl, sizeof(apply_lbl), "%s (%d)",
                              tr(state.lang, Str::BtnApplyAllNr), custom_cnt);
            } else {
                std::snprintf(apply_lbl, sizeof(apply_lbl), "%s", tr(state.lang, Str::BtnApplyAllNr));
            }
            if (studio_secondary_button("##mon_apply_nr_all", apply_lbl, pal, 24.0f, 0.0f,
                                        custom_cnt > 0)) {
                if (cbs.on_apply_global_nr_all) cbs.on_apply_global_nr_all();
            }
            if (studio_slider_float("##mon_cams_nr_sl", &cnr_i, 0.0f, 1.0f, pal, right_ctrl_w,
                                    &pal.accent_purple, !cnr_act)) {
                if (cbs.on_cameras_global_nr_changed) {
                    cbs.on_cameras_global_nr_changed(cnr_i > 0.005f, cnr_i);
                }
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));

        // Noise Gate toggle + threshold slider
        bool ng = (state.config.noise_gate_enabled != 0);
        if (studio_toggle("##tog_ng", &ng, pal)) {
            if (cbs.on_noise_gate_changed) cbs.on_noise_gate_changed(ng, state.config.noise_gate_db);
        }
        ImGui::SameLine(0.0f, 10.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(pal.text_primary, "%s (%.0f dBFS)", tr(state.lang, Str::LabelNoiseGate),
                           state.config.noise_gate_db);
        float ng_db = state.config.noise_gate_db;
        if (studio_slider_float("##sl_ng_db", &ng_db, -70.0f, -10.0f, pal, right_ctrl_w)) {
            if (cbs.on_noise_gate_changed) {
                cbs.on_noise_gate_changed(state.config.noise_gate_enabled != 0, ng_db);
            }
        }
        ImGui::EndGroup();
    }
    end_studio_card();

    ImGui::Dummy(ImVec2(0.0f, 18.0f));

    // ---- Section 3: 2-Column Settings Cards (matching LanVid Monitor exactly!) ----
    const float col_gap = 16.0f;
    const float col_w = (content_w - col_gap) * 0.5f;
    const ImVec2 sc_top = ImGui::GetCursorScreenPos();

    // LEFT CARD: Intercom & Operation Mode
    ImGui::BeginGroup();
    if (fonts.small) ImGui::PushFont(fonts.small);
    ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::CardIntercomAudio));
    if (fonts.small) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f));

    if (begin_studio_card("##card_intercom_mode", ImVec2(col_w, 0.0f), pal, 18.0f, 14.0f, true)) {
        const float iw = ImGui::GetContentRegionAvail().x;
        auto toggle_row = [&](const char* tid, const char* label, bool val) -> bool {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_secondary, "%s", label);
            ImGui::SameLine(18.0f + iw - 38.0f);
            bool v = val;
            return studio_toggle(tid, &v, pal);
        };

        // 1. Role segmented switcher
        draw_setting_row_header(tr(state.lang, Str::LabelOperationRole),
                                tr(state.lang, Str::SubOperationRole), pal, fonts);
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        int role_idx = state.config.role;
        const char* role_opts[2] = {tr(state.lang, Str::RoleDirector),
                                    tr(state.lang, Str::RoleBeltpack)};
        if (studio_segmented("##set_role", role_opts, 2, &role_idx, pal, 30.0f)) {
            LviConfig next = state.config;
            next.role = role_idx;
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // 2. Desk / Station Name
        draw_setting_row_header(tr(state.lang, Str::LabelDeskName), tr(state.lang, Str::SubDeskName),
                                pal, fonts);
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        ImGui::SetNextItemWidth(std::max(140.0f, iw - 110.0f));
        ImGui::InputText("##cfg_desk_name", state.edit_desk_name, sizeof(state.edit_desk_name));
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_secondary_button("##cfg_name_apply", tr(state.lang, Str::BtnApply), pal, 28.0f,
                                    100.0f)) {
            LviConfig next = state.config;
            std::snprintf(next.desk_name, sizeof(next.desk_name), "%s", state.edit_desk_name);
            std::snprintf(next.station_label, sizeof(next.station_label), "%s", state.edit_desk_name);
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // 3. Workflow toggles
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 gp = ImGui::GetCursorScreenPos();
            draw_icon_clock(dl, ImVec2(gp.x + 8.0f, gp.y + 9.0f), 14.0f, to_u32(pal.text_secondary));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
            ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::CardIntercomAudio));
            ImGui::Dummy(ImVec2(0.0f, 6.0f));

            const bool is_dir = (state.config.role == LVI_ROLE_DIRECTOR);
            if (is_dir) {
                if (toggle_row("##tog_ex_pgm", tr(state.lang, Str::ToggleExclusivePgm),
                               state.config.exclusive_pgm_tally != 0)) {
                    if (cbs.on_exclusive_pgm_changed) {
                        cbs.on_exclusive_pgm_changed(state.config.exclusive_pgm_tally == 0);
                    }
                }
            }
            if (toggle_row("##tog_chime_en", tr(state.lang, Str::ToggleCallChime),
                           state.config.chime_enabled != 0)) {
                const bool next_chime = (state.config.chime_enabled == 0);
                state.config.chime_enabled = next_chime ? 1 : 0;
                if (cbs.on_chime_enabled_changed) cbs.on_chime_enabled_changed(next_chime);
            }
            if (toggle_row("##tog_autosave", tr(state.lang, Str::ToggleAutoSave),
                           state.auto_save_config)) {
                state.auto_save_config = !state.auto_save_config;
                if (state.auto_save_config && cbs.on_save_config) cbs.on_save_config();
            }
            if (is_dir) {
                if (toggle_row("##tog_allow_grp_sw", tr(state.lang, Str::ToggleAllowClientGroupSwitch),
                               state.config.allow_client_group_switch != 0)) {
                    if (cbs.on_allow_client_group_switch_changed) {
                        cbs.on_allow_client_group_switch_changed(
                            state.config.allow_client_group_switch == 0);
                    }
                }
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // 4. Ultra-Low-Bandwidth High-Intelligibility Speech Codec Profile
        {
            ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::SectionVoiceCodec));
            ImGui::Dummy(ImVec2(0.0f, 6.0f));

            const int cur_br =
                state.config.voice_bitrate_kbps > 0 ? state.config.voice_bitrate_kbps : 16;
            const int cur_fm = (state.config.voice_frame_ms == 10) ? 10 : 20;
            const bool cur_fec = (state.config.voice_inband_fec != 0);
            const bool cur_dtx = (state.config.voice_dtx != 0);
            const bool cur_clar = (state.config.speech_clarity_boost != 0);

            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelVoiceBitrate));
            if (fonts.small) ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 3.0f));
            if (studio_preset_chip("##br_12", "12 kbps", cur_br == 12, pal, fonts)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(12, cur_fm, cur_fec, cur_dtx, cur_clar);
                }
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (studio_preset_chip("##br_16", "16 kbps (Rec)", cur_br == 16, pal, fonts)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(16, cur_fm, cur_fec, cur_dtx, cur_clar);
                }
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (studio_preset_chip("##br_24", "24 kbps", cur_br == 24, pal, fonts)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(24, cur_fm, cur_fec, cur_dtx, cur_clar);
                }
            }

            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelVoiceFrame));
            if (fonts.small) ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 3.0f));
            if (studio_preset_chip("##fm_20", "20 ms (FEC · Low Wi-Fi)", cur_fm == 20, pal, fonts)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(cur_br, 20, cur_fec, cur_dtx, cur_clar);
                }
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (studio_preset_chip("##fm_10", "10 ms (Ultra-Low Lat)", cur_fm == 10, pal, fonts)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(cur_br, 10, cur_fec, cur_dtx, cur_clar);
                }
            }

            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            if (toggle_row("##tog_vfec", tr(state.lang, Str::ToggleVoiceFec), cur_fec)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(cur_br, cur_fm, !cur_fec, cur_dtx, cur_clar);
                }
            }
            if (toggle_row("##tog_vdtx", tr(state.lang, Str::ToggleVoiceDtx), cur_dtx)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(cur_br, cur_fm, cur_fec, !cur_dtx, cur_clar);
                }
            }
            if (toggle_row("##tog_vclar", tr(state.lang, Str::ToggleSpeechClarity), cur_clar)) {
                if (cbs.on_voice_profile_changed) {
                    cbs.on_voice_profile_changed(cur_br, cur_fm, cur_fec, cur_dtx, !cur_clar);
                }
            }
        }
    }
    end_studio_card();
    ImGui::EndGroup();

    // RIGHT CARD: Network & Protocol
    ImGui::SetCursorScreenPos(ImVec2(sc_top.x + col_w + col_gap, sc_top.y));
    ImGui::BeginGroup();
    if (fonts.small) ImGui::PushFont(fonts.small);
    ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::CardNetworkProtocol));
    if (fonts.small) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f));

    if (begin_studio_card("##card_net_proto", ImVec2(col_w, 0.0f), pal, 18.0f, 14.0f, true)) {
        const float iw = ImGui::GetContentRegionAvail().x;
        auto toggle_row = [&](const char* tid, const char* label, bool val) -> bool {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_secondary, "%s", label);
            ImGui::SameLine(18.0f + iw - 38.0f);
            bool v = val;
            return studio_toggle(tid, &v, pal);
        };

        const bool is_dir_net = (state.config.role == LVI_ROLE_DIRECTOR);
        if (!is_dir_net) {
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.text_muted, "%s",
                               state.lang == UiLang::Uk
                                   ? "У режимі Белтпака серверні порти не слухаються — вкажіть IP:Порт режисера у вкладці «Підключення»."
                                   : "In Beltpack mode server bind/ports are inactive — set Director IP:Port in the Connections tab.");
            if (fonts.small) ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            ImGui::BeginDisabled();
        }

        // 1. Network Interface selector
        draw_setting_row_header(tr(state.lang, Str::LabelNetworkInterface),
                                tr(state.lang, Str::SubNetworkInterface), pal, fonts);
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        std::string cur_nic = tr(state.lang, Str::OptAllInterfaces);
        if (state.config.bind_ip[0] != '\0' && std::strcmp(state.config.bind_ip, "0.0.0.0") != 0) {
            cur_nic = state.config.bind_ip;
            for (const auto& n : state.nics) {
                if (std::strcmp(n.ipv4, state.config.bind_ip) == 0) {
                    cur_nic = std::string(n.friendly_name) + " (" + n.ipv4 + ")";
                    break;
                }
            }
        }
        ImGui::SetNextItemWidth(iw);
        if (ImGui::BeginCombo("##nic_ic_combo", cur_nic.c_str())) {
            const bool is_all = (state.config.bind_ip[0] == '\0' ||
                                 std::strcmp(state.config.bind_ip, "0.0.0.0") == 0);
            if (ImGui::Selectable(tr(state.lang, Str::OptAllInterfaces), is_all)) {
                LviConfig next = state.config;
                std::snprintf(next.bind_ip, sizeof(next.bind_ip), "0.0.0.0");
                if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
            }
            for (const auto& n : state.nics) {
                if (!n.is_up || n.ipv4[0] == '\0') continue;
                char lbl[192];
                std::snprintf(lbl, sizeof(lbl), "%s (%s)", n.friendly_name, n.ipv4);
                const bool sel = (std::strcmp(n.ipv4, state.config.bind_ip) == 0);
                if (ImGui::Selectable(lbl, sel)) {
                    LviConfig next = state.config;
                    std::snprintf(next.bind_ip, sizeof(next.bind_ip), "%s", n.ipv4);
                    if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // 2. Intercom Port + Quick Presets (5024 recommended alongside OBS vs 5022 legacy)
        draw_setting_row_header(tr(state.lang, Str::LabelIntercomPort),
                                tr(state.lang, Str::SubIntercomPort), pal, fonts);
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        if (studio_preset_chip("##port_5024", tr(state.lang, Str::PresetPortStandard),
                               state.telemetry.bound_port == 5024, pal, fonts)) {
            LviConfig next = state.config;
            next.intercom_port = 5024;
            state.edit_intercom_port = 5024;
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (studio_preset_chip("##port_5022", tr(state.lang, Str::PresetPortStandalone),
                               state.telemetry.bound_port == 5022, pal, fonts)) {
            LviConfig next = state.config;
            next.intercom_port = 5022;
            state.edit_intercom_port = 5022;
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        ImGui::SetNextItemWidth(84.0f);
        ImGui::InputInt("##cfg_ic_port", &state.edit_intercom_port, 0, 0);
        state.edit_intercom_port = std::clamp(state.edit_intercom_port, 1024, 65535);
        ImGui::SameLine(0.0f, 12.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelDiscoveryPort));
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::SetNextItemWidth(84.0f);
        ImGui::InputInt("##cfg_disc_port", &state.edit_discovery_port, 0, 0);
        state.edit_discovery_port = std::clamp(state.edit_discovery_port, 1024, 65535);
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_secondary_button("##cfg_ports_apply", tr(state.lang, Str::BtnApply), pal, 28.0f)) {
            LviConfig next = state.config;
            next.intercom_port = uint16_t(state.edit_intercom_port);
            next.discovery_port = uint16_t(state.edit_discovery_port);
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }

        if (!is_dir_net) ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // 3. Wi-Fi 1+1 Protection
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 gp = ImGui::GetCursorScreenPos();
            draw_icon_shield(dl, ImVec2(gp.x + 8.0f, gp.y + 9.0f), 14.0f, to_u32(pal.text_secondary));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
            ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::GroupWifiProtection));
            ImGui::Dummy(ImVec2(0.0f, 4.0f));

            if (toggle_row("##tog_wifi_red", tr(state.lang, Str::ToggleWifiRedundancy),
                           state.config.wifi_redundancy != 0)) {
                if (cbs.on_wifi_redundancy_changed) {
                    cbs.on_wifi_redundancy_changed(state.config.wifi_redundancy == 0,
                                                   uint32_t(state.edit_wifi_stagger_us));
                }
            }
            ImGui::Dummy(ImVec2(0.0f, 4.0f));
            ImGui::TextColored(pal.text_muted, "%s: %d us", tr(state.lang, Str::LabelWifiStagger),
                               state.edit_wifi_stagger_us);
            if (studio_slider_int("##sl_stagger", &state.edit_wifi_stagger_us, 250, 10000, pal, iw)) {
                if (cbs.on_wifi_redundancy_changed) {
                    cbs.on_wifi_redundancy_changed(state.config.wifi_redundancy != 0,
                                                   uint32_t(state.edit_wifi_stagger_us));
                }
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // 4. Discovery Services (Director server advertisements)
        if (!is_dir_net) ImGui::BeginDisabled();
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::GroupDiscoveryServices));
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        if (toggle_row("##tog_disc_ic", tr(state.lang, Str::ToggleLanDiscovery),
                       state.config.enable_discovery != 0)) {
            LviConfig next = state.config;
            next.enable_discovery = next.enable_discovery ? 0 : 1;
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }
        if (toggle_row("##tog_disc_vid", tr(state.lang, Str::ToggleVideoDiscovery),
                       state.config.enable_video_discovery != 0)) {
            LviConfig next = state.config;
            next.enable_video_discovery = next.enable_video_discovery ? 0 : 1;
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }
        if (toggle_row("##tog_mdns_ic", tr(state.lang, Str::ToggleMdns),
                       state.config.enable_mdns != 0)) {
            LviConfig next = state.config;
            next.enable_mdns = next.enable_mdns ? 0 : 1;
            if (cbs.on_restart_with_config) cbs.on_restart_with_config(next);
        }
        if (!is_dir_net) ImGui::EndDisabled();
    }
    end_studio_card();
    ImGui::EndGroup();

    ImGui::Dummy(ImVec2(0.0f, 28.0f));
    ImGui::EndGroup();
    ImGui::EndChild();
}

}  // namespace lvi::ui

#include "views/intercom_view.hpp"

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

ImVec4 group_accent_color(uint8_t color_idx, const StudioPalette& pal) {
    switch (color_idx % 8u) {
        case 0: return pal.accent_blue;
        case 1: return pal.accent_green;
        case 2: return pal.accent_purple;
        case 3: return pal.accent_amber;
        case 4: return pal.accent_red;
        case 5: return ImVec4(0.18f, 0.78f, 0.78f, 1.0f);  // Teal
        case 6: return ImVec4(0.92f, 0.42f, 0.68f, 1.0f);  // Pink
        default: return ImVec4(0.48f, 0.56f, 0.96f, 1.0f); // Indigo
    }
}

ImVec4 group_soft_bg(uint8_t color_idx, const StudioPalette& pal) {
    const ImVec4 c = group_accent_color(color_idx, pal);
    return ImVec4(c.x, c.y, c.z, 0.18f);
}

const LviGroupInfo* find_group_by_id(const std::vector<LviGroupInfo>& groups, int gid) {
    if (gid <= 0) return nullptr;
    for (const auto& g : groups) {
        if (int(g.id) == gid) return &g;
    }
    return nullptr;
}

void render_bottom_audio_dock(AppState& state, ImVec2 dk0, float dock_w, float dock_h,
                              const StudioPalette& pal, const StudioFonts& fonts,
                              const IntercomViewCallbacks& cbs) {
    ImGui::SetCursorScreenPos(dk0);
    if (begin_studio_card("##intercom_dock", ImVec2(dock_w, dock_h), pal, 14.0f, 14.0f)) {
        const float inner_cy = dk0.y + dock_h * 0.5f;
        const LviTelemetry& tel = state.telemetry;
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // ---- Left: Mic TX Mute + Gain + VU + Gate ----
        float lx = dk0.x + 14.0f;
        {
            const ImVec2 mp(lx, inner_cy - 14.0f);
            ImGui::SetCursorScreenPos(mp);
            if (ImGui::InvisibleButton("##dock_mic_mute", ImVec2(28.0f, 28.0f))) {
                if (cbs.on_mic_mute_changed) cbs.on_mic_mute_changed(!tel.mic_muted);
            }
            const bool hov = ImGui::IsItemHovered();
            if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(
                mp, ImVec2(mp.x + 28.0f, mp.y + 28.0f),
                to_u32(tel.mic_muted ? pal.accent_red_bg
                                     : (hov ? pal.btn_secondary_hover : pal.bg_pill_track)),
                7.0f);
            draw_icon_mic(dl, ImVec2(mp.x + 14.0f, mp.y + 14.0f), 14.0f,
                          to_u32(tel.mic_muted ? pal.accent_red : pal.text_primary),
                          tel.mic_muted != 0);
            lx += 36.0f;
        }

        if (fonts.small) ImGui::PushFont(fonts.small);
        const char* mic_lbl = tr(state.lang, Str::DockMicLabel);
        const ImVec2 mlsz = ImGui::CalcTextSize(mic_lbl);
        dl->AddText(ImVec2(lx, inner_cy - mlsz.y * 0.5f), to_u32(pal.text_secondary), mic_lbl);
        lx += mlsz.x + 8.0f;
        if (fonts.small) ImGui::PopFont();

        ImGui::SetCursorScreenPos(ImVec2(lx, inner_cy - 11.0f));
        float mg = state.config.mic_gain;
        if (studio_slider_float("##dock_mic_gain", &mg, 0.0f, 2.0f, pal, 78.0f)) {
            if (cbs.on_mic_gain_changed) cbs.on_mic_gain_changed(mg);
        }
        lx += 86.0f;

        ImGui::SetCursorScreenPos(ImVec2(lx, inner_cy - 5.0f));
        const ImVec4 mic_vu_col = tel.talk_transmitting ? pal.accent_blue : pal.accent_green;
        studio_vu_bar_horizontal(tel.mic_muted ? -120.0f : tel.tx_peak_dbfs, 76.0f, 10.0f, pal,
                                 &mic_vu_col);
        lx += 84.0f;

        // Compact clickable TX Noise Suppressor status pill
        if (dock_w > 940.0f) {
            const bool dnr_on = (state.config.director_nr_enabled != 0) &&
                                (state.config.director_nr_intensity > 0.005f);
            char nr_txt[32];
            if (dnr_on) {
                std::snprintf(nr_txt, sizeof(nr_txt), "NR %d%%",
                              int(state.config.director_nr_intensity * 100.0f + 0.5f));
            } else {
                std::snprintf(nr_txt, sizeof(nr_txt), "NR OFF");
            }
            if (fonts.small) ImGui::PushFont(fonts.small);
            const ImVec2 nsz = ImGui::CalcTextSize(nr_txt);
            const float npw = nsz.x + 14.0f;
            const float nph = 20.0f;
            const ImVec2 np0(lx, inner_cy - nph * 0.5f);
            ImGui::SetCursorScreenPos(np0);
            if (ImGui::InvisibleButton("##dock_nr_pill", ImVec2(npw, nph))) {
                if (cbs.on_director_nr_changed) {
                    const bool next_en = (state.config.director_nr_enabled == 0);
                    const float inten = (next_en && state.config.director_nr_intensity <= 0.01f)
                                            ? 0.50f
                                            : state.config.director_nr_intensity;
                    cbs.on_director_nr_changed(next_en, inten);
                }
            }
            const bool nhov = ImGui::IsItemHovered();
            if (nhov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(np0, ImVec2(np0.x + npw, np0.y + nph),
                              to_u32(dnr_on ? pal.accent_purple_bg
                                            : (nhov ? pal.btn_secondary_hover : pal.bg_pill_track)),
                              6.0f);
            dl->AddRect(np0, ImVec2(np0.x + npw, np0.y + nph),
                        to_u32(dnr_on ? pal.accent_purple : pal.border), 6.0f);
            dl->AddText(ImVec2(np0.x + 7.0f, np0.y + (nph - nsz.y) * 0.5f),
                        to_u32(dnr_on ? pal.accent_purple : pal.text_muted), nr_txt);
            if (fonts.small) ImGui::PopFont();
            lx += npw + 8.0f;
        }

        if (state.config.noise_gate_enabled && dock_w > 1100.0f) {
            ImGui::SetCursorScreenPos(ImVec2(lx, inner_cy - 9.5f));
            const bool gopen = (tel.mic_gate_open != 0) && !tel.mic_muted;
            studio_badge(gopen ? tr(state.lang, Str::DockGateOpen) : tr(state.lang, Str::DockGateClosed),
                         gopen ? pal.accent_green_bg : pal.bg_pill_track,
                         gopen ? pal.accent_green_text : pal.text_muted, fonts);
            lx += 62.0f;
        }

        // ---- Center: Clear Live Air & Routing Status Pill ----
        char air_buf[128];
        std::snprintf(air_buf, sizeof(air_buf), "%s", tr(state.lang, Str::DockAirIdle));
        ImVec4 air_bg = pal.bg_pill_track;
        ImVec4 air_br = pal.border;
        ImVec4 air_tc = pal.text_secondary;
        ImVec4 air_dot = pal.text_muted;
        bool clickable_wait = false;

        if (tel.mic_muted) {
            std::snprintf(air_buf, sizeof(air_buf), "%s", tr(state.lang, Str::DockAirMicMuted));
            air_bg = pal.accent_red_bg;
            air_br = pal.accent_red;
            air_tc = pal.accent_red;
            air_dot = pal.accent_red;
        } else if (tel.talk_transmitting) {
            if (state.config.role == LVI_ROLE_DIRECTOR) {
                // Show exact recipient(s) so Director always knows who hears them!
                std::string targets;
                int target_cnt = 0;
                bool eff_all = (tel.all_call != 0);
                if (!eff_all) {
                    bool any_sel = false;
                    for (const auto& g : state.groups) {
                        if (g.talk_active) {
                            any_sel = true;
                            break;
                        }
                    }
                    for (const auto& ch : state.channels) {
                        if (ch.talk_to_op || ch.talk_momentary) any_sel = true;
                    }
                    if (!any_sel && (tel.ptt_held || tel.latch_active)) eff_all = true;
                }
                if (eff_all) {
                    std::snprintf(air_buf, sizeof(air_buf), tr(state.lang, Str::DockTalkingAllFmt),
                                  unsigned(tel.online_count));
                } else {
                    for (const auto& g : state.groups) {
                        if (g.talk_active) {
                            if (target_cnt < 2) {
                                if (!targets.empty()) targets += ", ";
                                targets += g.name;
                            }
                            ++target_cnt;
                        }
                    }
                    for (const auto& ch : state.channels) {
                        const bool hit = (ch.talk_to_op != 0) || (ch.talk_momentary != 0);
                        if (hit) {
                            if (target_cnt < 2) {
                                if (!targets.empty()) targets += ", ";
                                targets += ch.label;
                            }
                            ++target_cnt;
                        }
                    }
                    if (target_cnt > 2) targets += " +" + std::to_string(target_cnt - 2);
                    if (targets.empty()) targets = tr(state.lang, Str::DockAirTransmitting);
                    std::snprintf(air_buf, sizeof(air_buf), tr(state.lang, Str::DockTalkingToFmt),
                                  targets.c_str());
                }
            } else {
                std::snprintf(air_buf, sizeof(air_buf), "%s", tr(state.lang, Str::DockAirTransmitting));
            }
            air_bg = tel.all_call ? pal.accent_amber_bg : pal.accent_red_bg;
            air_br = tel.all_call ? pal.accent_amber : pal.accent_red;
            air_tc = tel.all_call ? pal.accent_amber : pal.accent_red;
            air_dot = air_br;
        } else if (state.config.role == LVI_ROLE_DIRECTOR) {
            if (tel.online_count == 0) {
                const std::string ip = state.local_lan_ip.empty() ? "127.0.0.1" : state.local_lan_ip;
                const uint16_t bp = tel.bound_port ? tel.bound_port : state.config.intercom_port;
                std::snprintf(air_buf, sizeof(air_buf), tr(state.lang, Str::DockWaitingDevicesFmt),
                              ip.c_str(), unsigned(bp));
                air_br = pal.accent_blue;
                air_tc = pal.accent_blue_text;
                air_dot = pal.accent_blue;
                clickable_wait = true;
            } else {
                std::snprintf(air_buf, sizeof(air_buf), tr(state.lang, Str::DockReadyOnlineFmt),
                              unsigned(tel.online_count));
                air_dot = pal.accent_green;
            }
        }
        if (dock_w > 860.0f) {
            if (fonts.small) ImGui::PushFont(fonts.small);
            const ImVec2 asz = ImGui::CalcTextSize(air_buf);
            const float pw = asz.x + 34.0f;
            const float ph = 26.0f;
            const ImVec2 ap0(dk0.x + (dock_w - pw) * 0.5f, inner_cy - ph * 0.5f);
            const ImVec2 ap1(ap0.x + pw, ap0.y + ph);
            if (ap0.x > lx + 16.0f) {
                if (clickable_wait) {
                    ImGui::SetCursorScreenPos(ap0);
                    if (ImGui::InvisibleButton("##dock_wait_open_conn", ImVec2(pw, ph))) {
                        if (cbs.on_open_connections_tab) cbs.on_open_connections_tab();
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
                dl->AddRectFilled(ap0, ap1, to_u32(air_bg), 13.0f);
                dl->AddRect(ap0, ap1, to_u32(air_br), 13.0f);
                dl->AddCircleFilled(ImVec2(ap0.x + 12.0f, inner_cy), 3.8f, to_u32(air_dot), 12);
                dl->AddText(ImVec2(ap0.x + 22.0f, inner_cy - asz.y * 0.5f), to_u32(air_tc), air_buf);
            }
            if (fonts.small) ImGui::PopFont();
        }

        // ---- Right: IFB Headphones Mute + Volume + VU + Wi-Fi 1+1 badge ----
        float rx = dk0.x + dock_w - 14.0f;

        if (dock_w > 980.0f) {
            char wlbl[48];
            std::snprintf(wlbl, sizeof(wlbl), "%dk·%dms%s",
                          state.config.voice_bitrate_kbps > 0 ? state.config.voice_bitrate_kbps : 16,
                          state.config.voice_frame_ms > 0 ? state.config.voice_frame_ms : 20,
                          state.config.voice_inband_fec ? " FEC" : "");
            if (fonts.small) ImGui::PushFont(fonts.small);
            const float ww = ImGui::CalcTextSize(wlbl).x + 16.0f;
            if (fonts.small) ImGui::PopFont();
            rx -= ww;
            ImGui::SetCursorScreenPos(ImVec2(rx, inner_cy - 9.5f));
            studio_badge(wlbl, pal.accent_blue_bg, pal.accent_blue_text, fonts);
            rx -= 12.0f;
        }

        // IFB RX VU bar
        rx -= 78.0f;
        ImGui::SetCursorScreenPos(ImVec2(rx, inner_cy - 5.0f));
        studio_vu_bar_horizontal(tel.listen_muted ? -120.0f : tel.rx_peak_dbfs, 78.0f, 10.0f, pal);
        rx -= 10.0f;

        // IFB RX Volume slider
        rx -= 82.0f;
        ImGui::SetCursorScreenPos(ImVec2(rx, inner_cy - 11.0f));
        float rv = state.config.rx_volume;
        if (studio_slider_float("##dock_rx_vol", &rv, 0.0f, 2.0f, pal, 82.0f)) {
            if (cbs.on_rx_volume_changed) cbs.on_rx_volume_changed(rv);
        }
        rx -= 8.0f;

        if (fonts.small) ImGui::PushFont(fonts.small);
        const char* ifb_lbl = tr(state.lang, Str::DockIfbLabel);
        const ImVec2 ilsz = ImGui::CalcTextSize(ifb_lbl);
        rx -= ilsz.x;
        dl->AddText(ImVec2(rx, inner_cy - ilsz.y * 0.5f), to_u32(pal.text_secondary), ifb_lbl);
        rx -= 8.0f;
        if (fonts.small) ImGui::PopFont();

        // Speaker Mute button
        rx -= 28.0f;
        {
            const ImVec2 sp(rx, inner_cy - 14.0f);
            ImGui::SetCursorScreenPos(sp);
            if (ImGui::InvisibleButton("##dock_rx_mute", ImVec2(28.0f, 28.0f))) {
                if (cbs.on_listen_mute_changed) cbs.on_listen_mute_changed(!tel.listen_muted);
            }
            const bool hov = ImGui::IsItemHovered();
            if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(
                sp, ImVec2(sp.x + 28.0f, sp.y + 28.0f),
                to_u32(tel.listen_muted ? pal.accent_red_bg
                                        : (hov ? pal.btn_secondary_hover : pal.bg_pill_track)),
                7.0f);
            draw_icon_speaker(dl, ImVec2(sp.x + 14.0f, sp.y + 14.0f), 14.0f,
                              to_u32(tel.listen_muted ? pal.accent_red : pal.text_primary),
                              tel.listen_muted != 0);
        }
    }
    end_studio_card();
}

void render_operator_card(const LviChannelInfo& ch, float card_w, float card_h, uint64_t now_ms,
                          AppState& state, const StudioPalette& pal, const StudioFonts& fonts,
                          const IntercomViewCallbacks& cbs) {
    ImGui::PushID(int(ch.slot_index));

    const bool is_pgm = (ch.tally_state == LVI_TALLY_PROGRAM);
    const bool is_pvw = (ch.tally_state == LVI_TALLY_PREVIEW);
    const LviGroupInfo* ch_grp = find_group_by_id(state.groups, ch.group);
    const bool talking_via_group =
        (state.telemetry.all_call != 0) || (ch_grp != nullptr && ch_grp->talk_active != 0);
    const bool talking_direct = (ch.talk_to_op != 0) || (ch.talk_momentary != 0);
    const bool talking_now = (talking_direct || talking_via_group) && !state.telemetry.mic_muted;

    ImVec4 border_col = pal.border;
    if (is_pgm) border_col = pal.accent_red;
    else if (is_pvw) border_col = pal.accent_green;
    else if (talking_now) border_col = pal.accent_blue;
    else if (ch.operator_speaking) border_col = pal.accent_green;

    const ImVec2 c0 = ImGui::GetCursorScreenPos();
    char cid[32];
    std::snprintf(cid, sizeof(cid), "##op_card_%u", unsigned(ch.slot_index));

    if (begin_studio_card(cid, ImVec2(card_w, card_h), pal, 12.0f, 13.0f, false, &border_col)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float iw = ImGui::GetContentRegionAvail().x;

        // Top 3.5px broadcast Tally accent stripe across card top
        if (is_pgm || is_pvw || talking_now) {
            const ImVec4 stripe_col =
                is_pgm ? pal.accent_red : (is_pvw ? pal.accent_green : pal.accent_blue);
            dl->AddRectFilled(ImVec2(c0.x + 12.0f, c0.y + 1.0f),
                              ImVec2(c0.x + card_w - 12.0f, c0.y + 4.5f), to_u32(stripe_col), 2.0f);
        }

        // Row 1: Channel # pill + Operator Name (click to rename) + Online dot + Group badge (click to cycle)
        const ImVec2 r1 = ImGui::GetCursorScreenPos();
        char num_txt[8];
        std::snprintf(num_txt, sizeof(num_txt), "%02u", unsigned(ch.camera_id));
        if (fonts.small) ImGui::PushFont(fonts.small);
        const ImVec2 nsz = ImGui::CalcTextSize(num_txt);
        const float nw = nsz.x + 10.0f;
        dl->AddRectFilled(r1, ImVec2(r1.x + nw, r1.y + 20.0f),
                          to_u32(ch.online ? pal.accent_blue_bg : pal.bg_pill_track), 5.0f);
        dl->AddText(ImVec2(r1.x + 5.0f, r1.y + (20.0f - nsz.y) * 0.5f),
                    to_u32(ch.online ? pal.accent_blue_text : pal.text_muted), num_txt);
        if (fonts.small) ImGui::PopFont();

        // Clickable Isolated Group pill on far right of Row 1 (opens clean inline group picker popup)
        char g_txt[32];
        if (ch_grp && ch_grp->name[0]) {
            std::snprintf(g_txt, sizeof(g_txt), "%s", ch_grp->name);
        } else {
            std::snprintf(g_txt, sizeof(g_txt), "%s", tr(state.lang, Str::LabelNoGroupShort));
        }
        if (fonts.small) ImGui::PushFont(fonts.small);
        const ImVec2 gsz = ImGui::CalcTextSize(g_txt);
        const float gw = std::clamp(gsz.x + (ch_grp ? 20.0f : 14.0f), 26.0f, std::max(72.0f, iw * 0.42f));
        const ImVec2 gp0(r1.x + iw - gw, r1.y);
        ImGui::SetCursorScreenPos(gp0);
        if (ImGui::InvisibleButton("##grp_pick", ImVec2(gw, 20.0f))) {
            ImGui::OpenPopup("##grp_pick_pop");
        }
        const bool ghov = ImGui::IsItemHovered();
        if (ghov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const ImVec4 gcol = ch_grp ? group_accent_color(ch_grp->color_idx, pal) : pal.text_muted;
        const ImVec4 gbg = ch_grp ? group_soft_bg(ch_grp->color_idx, pal)
                                  : (ghov ? pal.btn_secondary_hover : pal.bg_pill_track);
        dl->AddRectFilled(gp0, ImVec2(gp0.x + gw, gp0.y + 20.0f), to_u32(gbg), 5.0f);
        if (ch_grp) {
            dl->AddRect(gp0, ImVec2(gp0.x + gw, gp0.y + 20.0f),
                        to_u32(ImVec4(gcol.x, gcol.y, gcol.z, 0.50f)), 5.0f);
            dl->AddCircleFilled(ImVec2(gp0.x + 8.0f, gp0.y + 10.0f), 3.0f, to_u32(gcol), 10);
            dl->PushClipRect(ImVec2(gp0.x + 13.0f, gp0.y), ImVec2(gp0.x + gw - 4.0f, gp0.y + 20.0f), true);
            dl->AddText(ImVec2(gp0.x + 14.0f, gp0.y + (20.0f - gsz.y) * 0.5f), to_u32(gcol), g_txt);
            dl->PopClipRect();
        } else {
            dl->AddText(ImVec2(gp0.x + (gw - gsz.x) * 0.5f, gp0.y + (20.0f - gsz.y) * 0.5f),
                        to_u32(pal.text_muted), g_txt);
        }
        if (fonts.small) ImGui::PopFont();

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
        if (ImGui::BeginPopup("##grp_pick_pop")) {
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::LabelIsolatedGroups));
            if (fonts.small) ImGui::PopFont();
            ImGui::Separator();
            if (ImGui::Selectable(tr(state.lang, Str::LabelNoGroup), ch.group == 0)) {
                if (cbs.on_channel_group_changed) cbs.on_channel_group_changed(ch.slot_index, 0);
            }
            for (const auto& g : state.groups) {
                char item_lbl[64];
                std::snprintf(item_lbl, sizeof(item_lbl), "●  %s (%u)", g.name, unsigned(g.member_count));
                ImGui::PushStyleColor(ImGuiCol_Text, group_accent_color(g.color_idx, pal));
                if (ImGui::Selectable(item_lbl, ch.group == int(g.id))) {
                    if (cbs.on_channel_group_changed) {
                        cbs.on_channel_group_changed(ch.slot_index, int(g.id));
                    }
                }
                ImGui::PopStyleColor();
            }
            ImGui::Separator();
            if (ImGui::Selectable(tr(state.lang, Str::BtnAddGroup))) {
                state.show_groups_modal = true;
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();

        // Operator label (clickable to rename)
        const float name_x = r1.x + nw + 8.0f;
        const float name_max_w = std::max(40.0f, gp0.x - name_x - 8.0f);
        ImGui::SetCursorScreenPos(ImVec2(name_x, r1.y));
        if (ImGui::InvisibleButton("##rename_hit", ImVec2(name_max_w, 20.0f))) {
            state.renaming_slot = int(ch.slot_index);
            std::snprintf(state.rename_buf, sizeof(state.rename_buf), "%s", ch.label);
            state.open_rename_popup = true;
        }
        const bool name_hov = ImGui::IsItemHovered();
        if (name_hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        dl->PushClipRect(ImVec2(name_x, r1.y - 2.0f), ImVec2(gp0.x - 6.0f, r1.y + 22.0f), true);
        dl->AddText(ImVec2(name_x, r1.y + 2.0f),
                    to_u32(name_hov ? pal.accent_blue_text : pal.text_primary), ch.label);
        dl->PopClipRect();

        // Row 2: Status dot + IP / Offline + Battery/Temp or Speaking pill
        ImGui::SetCursorScreenPos(ImVec2(r1.x, r1.y + 26.0f));
        const ImVec2 r2 = ImGui::GetCursorScreenPos();
        if (fonts.small) ImGui::PushFont(fonts.small);
        const ImVec4 dot_col = ch.operator_speaking
                                   ? pal.accent_green
                                   : (ch.online ? pal.accent_green : pal.text_muted);
        dl->AddCircleFilled(ImVec2(r2.x + 4.0f, r2.y + 7.5f), 3.3f, to_u32(dot_col), 10);

        char sub_txt[96];
        if (ch.online) {
            std::snprintf(sub_txt, sizeof(sub_txt), "%s · %u%% · %d°C",
                          ch.address[0] ? ch.address : tr(state.lang, Str::BadgeOnline),
                          unsigned(ch.battery_pct), int(ch.temp_c));
        } else {
            std::snprintf(sub_txt, sizeof(sub_txt), "%s", tr(state.lang, Str::BadgeOffline));
        }
        dl->AddText(ImVec2(r2.x + 12.0f, r2.y + 1.0f), to_u32(pal.text_muted), sub_txt);

        if (ch.operator_speaking) {
            const char* spk = tr(state.lang, Str::BadgeSpeaking);
            const ImVec2 ssz = ImGui::CalcTextSize(spk);
            const float bw = ssz.x + 10.0f;
            const ImVec2 bp(r2.x + iw - bw, r2.y - 1.0f);
            dl->AddRectFilled(bp, ImVec2(bp.x + bw, bp.y + 16.0f), to_u32(pal.accent_green_bg), 5.0f);
            dl->AddText(ImVec2(bp.x + 5.0f, bp.y + (16.0f - ssz.y) * 0.5f),
                        to_u32(pal.accent_green_text), spk);
        }
        if (fonts.small) ImGui::PopFont();

        // Row 3: Live operator voice VU meter
        ImGui::SetCursorScreenPos(ImVec2(r1.x, r1.y + 46.0f));
        studio_vu_bar_horizontal(ch.online ? ch.voice_peak_dbfs : -120.0f, iw, 6.0f, pal);

        // Row 4: Tactile TALK (Click = Latch, Hold >= 220ms = Momentary) + LISTEN toggle
        ImGui::SetCursorScreenPos(ImVec2(r1.x, r1.y + 59.0f));
        const float btn_gap = 6.0f;
        const float listen_w = std::min(74.0f, iw * 0.34f);
        const float talk_w = std::max(60.0f, iw - listen_w - btn_gap);

        bool talk_held_now = false;
        const char* talk_lbl = talking_now ? tr(state.lang, Str::BtnTalking) : tr(state.lang, Str::BtnTalk);
        const ImVec4 talk_bg = talking_now ? pal.accent_blue : pal.accent_blue_bg;
        const ImVec4 talk_tc = talking_now ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : pal.accent_blue_text;
        studio_accent_button("##btn_talk", talk_lbl, talking_now, talk_bg, pal.accent_blue, talk_tc,
                             pal, 34.0f, talk_w, &talk_held_now);

        // Dual-action Talk key (Clear-Com / Riedel ergonomics):
        // Short click (<220 ms) toggles latched TALK; holding >= 220 ms acts as momentary PTT!
        const size_t si = ch.slot_index;
        if (talk_held_now && !state.talk_is_down[si]) {
            state.talk_is_down[si] = true;
            state.talk_press_ms[si] = now_ms;
            if (!ch.talk_to_op && cbs.on_channel_momentary_changed) {
                cbs.on_channel_momentary_changed(ch.slot_index, true);
            }
        } else if (!talk_held_now && state.talk_is_down[si]) {
            state.talk_is_down[si] = false;
            const uint64_t dur = (now_ms >= state.talk_press_ms[si]) ? (now_ms - state.talk_press_ms[si]) : 0;
            if (cbs.on_channel_momentary_changed) {
                cbs.on_channel_momentary_changed(ch.slot_index, false);
            }
            if (dur < 220ull) {
                if (cbs.on_channel_talk_changed) {
                    cbs.on_channel_talk_changed(ch.slot_index, ch.talk_to_op == 0);
                }
            }
        }

        ImGui::SameLine(0.0f, btn_gap);
        const bool lst = (ch.listen_from_op != 0);
        if (studio_accent_button("##btn_listen", tr(state.lang, Str::BtnListen), lst,
                                 pal.accent_green_bg, pal.accent_green, pal.accent_green_text, pal,
                                 34.0f, listen_w)) {
            if (cbs.on_channel_listen_changed) cbs.on_channel_listen_changed(ch.slot_index, !lst);
        }

        // Row 5: Tally Strip (STBY | PVW | PGM) + REC pill
        ImGui::SetCursorScreenPos(ImVec2(r1.x, r1.y + 101.0f));
        const float rec_w = 46.0f;
        const float tgap = 4.0f;
        const float tw = std::max(36.0f, (iw - rec_w - tgap * 3.0f) / 3.0f);
        if (fonts.small) ImGui::PushFont(fonts.small);
        if (studio_accent_button("##t_stby", "STBY", ch.tally_state == LVI_TALLY_STANDBY,
                                 pal.bg_pill_active, pal.border, pal.text_primary, pal, 24.0f, tw)) {
            if (cbs.on_channel_tally_changed) {
                cbs.on_channel_tally_changed(ch.slot_index, LVI_TALLY_STANDBY, ch.rec_trigger != 0);
            }
        }
        ImGui::SameLine(0.0f, tgap);
        if (studio_accent_button("##t_pvw", "PVW", is_pvw, pal.accent_green_bg, pal.accent_green,
                                 pal.accent_green_text, pal, 24.0f, tw)) {
            if (cbs.on_channel_tally_changed) {
                cbs.on_channel_tally_changed(ch.slot_index, LVI_TALLY_PREVIEW, ch.rec_trigger != 0);
            }
        }
        ImGui::SameLine(0.0f, tgap);
        if (studio_accent_button("##t_pgm", "PGM", is_pgm, pal.accent_red, pal.accent_red,
                                 ImVec4(1, 1, 1, 1), pal, 24.0f, tw)) {
            if (cbs.on_channel_tally_changed) {
                cbs.on_channel_tally_changed(ch.slot_index, LVI_TALLY_PROGRAM, ch.rec_trigger != 0);
            }
        }
        ImGui::SameLine(0.0f, tgap);
        const bool rec = (ch.rec_trigger != 0);
        if (studio_accent_button("##t_rec", tr(state.lang, Str::BtnRec), rec, pal.accent_red_bg,
                                 pal.accent_red, pal.accent_red, pal, 24.0f, rec_w)) {
            if (cbs.on_channel_tally_changed) {
                cbs.on_channel_tally_changed(ch.slot_index, LviTallyState(ch.tally_state), !rec);
            }
        }
        if (fonts.small) ImGui::PopFont();

        // Row 6: Per-Camera Spectral Noise Suppressor (NR Toggle + Individual 0..100% Slider + Sync)
        const float nr_y = r1.y + 132.0f;
        const bool nr_en = (ch.nr_enabled != 0);
        const bool nr_cust = (ch.nr_custom != 0);
        float nr_val = ch.nr_intensity;
        const int nr_pct = int(nr_val * 100.0f + 0.5f);
        const bool nr_active = nr_en && (nr_pct > 0);
        const ImVec4& nr_col = nr_cust ? pal.accent_amber : pal.accent_purple;
        const ImVec4& nr_bg = nr_cust ? pal.accent_amber_bg : pal.accent_purple_bg;

        // Mini clickable NR toggle badge
        const float nr_btn_w = 32.0f;
        const float nr_btn_h = 20.0f;
        const ImVec2 nbp(r1.x, nr_y + 1.0f);
        ImGui::SetCursorScreenPos(nbp);
        if (ImGui::InvisibleButton("##cam_nr_tog", ImVec2(nr_btn_w, nr_btn_h))) {
            if (cbs.on_channel_nr_changed) {
                const bool next_en = !nr_en;
                const float next_int = (next_en && nr_val <= 0.01f) ? 0.50f : nr_val;
                cbs.on_channel_nr_changed(ch.slot_index, next_en, next_int, true);
            }
        }
        const bool nr_btn_hov = ImGui::IsItemHovered();
        if (nr_btn_hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        dl->AddRectFilled(
            nbp, ImVec2(nbp.x + nr_btn_w, nbp.y + nr_btn_h),
            to_u32(nr_active ? nr_bg : (nr_btn_hov ? pal.btn_secondary_hover : pal.bg_pill_track)),
            5.5f);
        dl->AddRect(nbp, ImVec2(nbp.x + nr_btn_w, nbp.y + nr_btn_h),
                    to_u32(nr_active ? nr_col : pal.border), 5.5f);
        if (fonts.small) ImGui::PushFont(fonts.small);
        const ImVec2 nbsz = ImGui::CalcTextSize("NR");
        dl->AddText(ImVec2(nbp.x + (nr_btn_w - nbsz.x) * 0.5f, nbp.y + (nr_btn_h - nbsz.y) * 0.5f),
                    to_u32(nr_active ? nr_col : pal.text_muted), "NR");

        // Compute right-side % label + optional Sync button width
        const char* sync_lbl = tr(state.lang, Str::BtnSyncNr);
        const float sync_w = nr_cust ? (ImGui::CalcTextSize(sync_lbl).x + 12.0f) : 0.0f;
        const float pct_w = 36.0f;
        const float right_reserve = pct_w + (nr_cust ? (sync_w + 4.0f) : 0.0f);
        const float sl_x = r1.x + nr_btn_w + 6.0f;
        const float sl_w = std::max(46.0f, iw - (nr_btn_w + 6.0f) - right_reserve - 4.0f);

        // Per-camera NR intensity slider (dragging automatically sets custom override; double-click resets to global!)
        ImGui::SetCursorScreenPos(ImVec2(sl_x, nr_y));
        if (studio_slider_float("##cam_nr_sl", &nr_val, 0.0f, 1.0f, pal, sl_w, &nr_col, !nr_active)) {
            if (cbs.on_channel_nr_changed) {
                const bool next_en = (nr_val > 0.005f);
                cbs.on_channel_nr_changed(ch.slot_index, next_en, nr_val, true);
            }
        }
        const bool sl_hov = ImGui::IsItemHovered();
        if (sl_hov && ImGui::IsMouseDoubleClicked(0)) {
            if (cbs.on_channel_nr_changed) {
                cbs.on_channel_nr_changed(ch.slot_index, state.config.cameras_nr_enabled != 0,
                                          state.config.cameras_nr_intensity, false);
            }
        }
        if (sl_hov || nr_btn_hov) {
            char tip[192];
            if (nr_cust) {
                std::snprintf(tip, sizeof(tip), tr(state.lang, Str::TooltipCamNrCustomFmt), nr_pct,
                              double(ch.nr_reduction_db));
            } else {
                std::snprintf(tip, sizeof(tip), tr(state.lang, Str::TooltipCamNrGlobalFmt), nr_pct);
            }
            ImGui::SetTooltip("%s", tip);
        }

        // Percentage readout
        char pct_txt[16];
        if (!nr_active) std::snprintf(pct_txt, sizeof(pct_txt), "%s", tr(state.lang, Str::NrOffShort));
        else std::snprintf(pct_txt, sizeof(pct_txt), "%d%%", nr_pct);
        const ImVec2 psz = ImGui::CalcTextSize(pct_txt);
        const float pct_x = r1.x + iw - right_reserve;
        dl->AddText(ImVec2(pct_x + (pct_w - psz.x) * 0.5f, nr_y + (22.0f - psz.y) * 0.5f),
                    to_u32(nr_active ? (nr_cust ? pal.accent_amber : pal.text_primary) : pal.text_muted),
                    pct_txt);

        // Optional Sync-back-to-global mini pill when customized
        if (nr_cust) {
            const ImVec2 sp0(r1.x + iw - sync_w, nr_y + 1.0f);
            ImGui::SetCursorScreenPos(sp0);
            if (ImGui::InvisibleButton("##cam_nr_sync", ImVec2(sync_w, nr_btn_h))) {
                if (cbs.on_channel_nr_changed) {
                    cbs.on_channel_nr_changed(ch.slot_index, state.config.cameras_nr_enabled != 0,
                                              state.config.cameras_nr_intensity, false);
                }
            }
            const bool shov = ImGui::IsItemHovered();
            if (shov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(sp0, ImVec2(sp0.x + sync_w, sp0.y + nr_btn_h),
                              to_u32(shov ? pal.btn_secondary_hover : pal.bg_pill_track), 5.5f);
            dl->AddRect(sp0, ImVec2(sp0.x + sync_w, sp0.y + nr_btn_h), to_u32(pal.border), 5.5f);
            const ImVec2 ssz = ImGui::CalcTextSize(sync_lbl);
            dl->AddText(ImVec2(sp0.x + (sync_w - ssz.x) * 0.5f, sp0.y + (nr_btn_h - ssz.y) * 0.5f),
                        to_u32(pal.text_secondary), sync_lbl);
        }
        if (fonts.small) ImGui::PopFont();
    }
    end_studio_card();
    ImGui::PopID();
}

void render_director_console(AppState& state, uint64_t now_ms, ImVec2 area0, ImVec2 area1,
                             const StudioPalette& pal, const StudioFonts& fonts,
                             const IntercomViewCallbacks& cbs) {
    const float w = std::max(320.0f, area1.x - area0.x);
    const LviTelemetry& tel = state.telemetry;

    // ---- Top Master Talkback, Isolated Groups & Noise Suppressor Card ----
    const float master_h = std::round(198.0f * std::max(1.0f, (state.ui_scale - 1.0f) * 0.65f + 1.0f));
    ImGui::SetCursorScreenPos(area0);
    if (begin_studio_card("##director_master_bar", ImVec2(w, master_h), pal, 14.0f, 14.0f)) {
        const float iw = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Row 1: PTT (Space) | LATCH | ALL CALL | Chime (clean spacious master deck)
        const float gap = 8.0f;
        const float usable = std::max(520.0f, iw - gap * 3.0f);
        const float ptt_w = std::floor(usable * 0.36f);
        const float latch_w = std::floor(usable * 0.18f);
        const float all_w = std::floor(usable * 0.28f);
        const float chime_w = std::max(96.0f, usable - ptt_w - latch_w - all_w);

        bool ptt_mouse_held = false;
        const bool ptt_lit = (tel.ptt_held != 0) || (tel.talk_transmitting && !tel.all_call);
        studio_accent_button("##master_ptt",
                             tel.talk_transmitting ? tr(state.lang, Str::BtnPttLive)
                                                   : tr(state.lang, Str::BtnPttHold),
                             ptt_lit, pal.accent_red, pal.accent_red, ImVec4(1, 1, 1, 1), pal, 38.0f,
                             ptt_w, &ptt_mouse_held);
        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) ptt_mouse_held = false;
        static bool s_prev_ptt_mouse = false;
        if (ptt_mouse_held != s_prev_ptt_mouse) {
            s_prev_ptt_mouse = ptt_mouse_held;
            if (cbs.on_ptt_changed) cbs.on_ptt_changed(ptt_mouse_held);
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_latch", tr(state.lang, Str::BtnLatch), tel.latch_active != 0,
                                 pal.accent_blue, pal.accent_blue, ImVec4(1, 1, 1, 1), pal, 38.0f,
                                 latch_w)) {
            if (cbs.on_latch_changed) cbs.on_latch_changed(tel.latch_active == 0);
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_allcall", tr(state.lang, Str::BtnAllCall), tel.all_call != 0,
                                 pal.accent_amber, pal.accent_amber, ImVec4(0.10f, 0.08f, 0.04f, 1.0f),
                                 pal, 38.0f, all_w)) {
            if (cbs.on_all_call_changed) cbs.on_all_call_changed(tel.all_call == 0);
        }

        ImGui::SameLine(0.0f, gap);
        if (!state.config.chime_enabled) ImGui::BeginDisabled();
        if (studio_accent_button("##master_chime", tr(state.lang, Str::BtnCallChime),
                                 tel.chime_active != 0, pal.accent_amber_bg, pal.accent_amber,
                                 pal.accent_amber, pal, 38.0f, chime_w)) {
            if (cbs.on_trigger_chime) cbs.on_trigger_chime();
        }
        if (!state.config.chime_enabled) ImGui::EndDisabled();

        // Row 2A: Dynamic Isolated Groups Talk Strip (click = Talk to Group, + Група = Manage modal)
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        const ImVec2 gbar0 = ImGui::GetCursorScreenPos();
        float gx = gbar0.x;
        const float gy = gbar0.y;
        const float gh = 28.0f;

        if (fonts.small) ImGui::PushFont(fonts.small);
        const char* glbl = tr(state.lang, Str::LabelIsolatedGroups);
        const ImVec2 glsz = ImGui::CalcTextSize(glbl);
        dl->AddText(ImVec2(gx, gy + (gh - glsz.y) * 0.5f), to_u32(pal.text_secondary), glbl);
        gx += glsz.x + 10.0f;

        const char* add_lbl = tr(state.lang, Str::BtnAddGroup);
        const float add_w = ImGui::CalcTextSize(add_lbl).x + 18.0f;
        const float max_gx = gbar0.x + iw - add_w - 8.0f;

        for (const auto& g : state.groups) {
            char pill_txt[48];
            std::snprintf(pill_txt, sizeof(pill_txt), "%s (%u)", g.name, unsigned(g.member_count));
            const ImVec2 psz = ImGui::CalcTextSize(pill_txt);
            const float pw = std::max(76.0f, psz.x + 28.0f);
            if (gx + pw > max_gx) break;

            const bool active_talk = (g.talk_active != 0);
            const ImVec4 gcol = group_accent_color(g.color_idx, pal);
            const ImVec4 gbg = active_talk ? gcol : group_soft_bg(g.color_idx, pal);
            const ImVec4 gtc = active_talk ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : gcol;

            ImGui::PushID(int(g.id));
            ImGui::SetCursorScreenPos(ImVec2(gx, gy));
            if (ImGui::InvisibleButton("##iso_grp_talk", ImVec2(pw, gh))) {
                if (cbs.on_group_talk_changed) cbs.on_group_talk_changed(g.id, !active_talk);
            }
            const bool hov = ImGui::IsItemHovered();
            if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(ImVec2(gx, gy), ImVec2(gx + pw, gy + gh),
                              to_u32(hov && !active_talk ? ImVec4(gcol.x, gcol.y, gcol.z, 0.28f) : gbg),
                              8.0f);
            dl->AddRect(ImVec2(gx, gy), ImVec2(gx + pw, gy + gh),
                        to_u32(active_talk ? gcol : ImVec4(gcol.x, gcol.y, gcol.z, 0.55f)), 8.0f);
            dl->AddCircleFilled(ImVec2(gx + 10.0f, gy + gh * 0.5f), 3.6f,
                                to_u32(active_talk ? ImVec4(1, 1, 1, 1) : gcol), 10);
            dl->AddText(ImVec2(gx + 19.0f, gy + (gh - psz.y) * 0.5f), to_u32(gtc), pill_txt);
            ImGui::PopID();

            gx += pw + 6.0f;
        }

        // Right-aligned "+ Група" button opening Manage Isolated Groups Modal
        ImGui::SetCursorScreenPos(ImVec2(gbar0.x + iw - add_w, gy));
        if (studio_accent_button("##btn_manage_groups", add_lbl, false, pal.accent_blue_bg,
                                 pal.accent_blue, pal.accent_blue_text, pal, gh, add_w)) {
            state.show_groups_modal = true;
        }
        if (fonts.small) ImGui::PopFont();
        ImGui::SetCursorScreenPos(ImVec2(gbar0.x, gy + gh));

        // Row 2B: Dynamic Grid Filter Pills (All | Isolated Groups... | Online) + Exclusive PGM toggle
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        const ImVec2 frow0 = ImGui::GetCursorScreenPos();
        float fx = frow0.x;
        const float fy = frow0.y;
        const float fh = 26.0f;
        if (fonts.small) ImGui::PushFont(fonts.small);

        auto draw_filter_chip = [&](const char* fid, const char* label, bool selected,
                                    const ImVec4* custom_accent = nullptr) -> bool {
            const ImVec2 tsz = ImGui::CalcTextSize(label);
            const float cw = tsz.x + 18.0f;
            ImGui::SetCursorScreenPos(ImVec2(fx, fy));
            const bool clicked = ImGui::InvisibleButton(fid, ImVec2(cw, fh));
            const bool hov = ImGui::IsItemHovered();
            if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const ImVec4 ac = custom_accent ? *custom_accent : pal.accent_blue;
            const ImVec4 bg = selected ? ImVec4(ac.x, ac.y, ac.z, 0.22f)
                                       : (hov ? pal.btn_secondary_hover : pal.bg_pill_track);
            const ImVec4 tc = selected ? ac : pal.text_secondary;
            dl->AddRectFilled(ImVec2(fx, fy), ImVec2(fx + cw, fy + fh), to_u32(bg), 7.0f);
            if (selected) {
                dl->AddRect(ImVec2(fx, fy), ImVec2(fx + cw, fy + fh),
                            to_u32(ImVec4(ac.x, ac.y, ac.z, 0.6f)), 7.0f);
            }
            dl->AddText(ImVec2(fx + 9.0f, fy + (fh - tsz.y) * 0.5f), to_u32(tc), label);
            fx += cw + 5.0f;
            return clicked;
        };

        if (draw_filter_chip("##flt_all", tr(state.lang, Str::FilterAll), state.group_filter_id == 0)) {
            state.group_filter_id = 0;
        }
        char online_lbl[32];
        std::snprintf(online_lbl, sizeof(online_lbl), "%s (%u)", tr(state.lang, Str::FilterOnline),
                      unsigned(tel.online_count));
        if (draw_filter_chip("##flt_online", online_lbl, state.group_filter_id == -1, &pal.accent_green)) {
            state.group_filter_id = -1;
        }

        const char* excl_lbl = tr(state.lang, Str::LabelExclusivePgm);
        const float excl_w = ImGui::CalcTextSize(excl_lbl).x + 54.0f;
        const float max_fx = frow0.x + iw - excl_w - 8.0f;
        for (const auto& g : state.groups) {
            const float need_w = ImGui::CalcTextSize(g.name).x + 22.0f;
            if (fx + need_w > max_fx) break;
            char fid[24];
            std::snprintf(fid, sizeof(fid), "##flt_g%u", unsigned(g.id));
            const ImVec4 gc = group_accent_color(g.color_idx, pal);
            if (draw_filter_chip(fid, g.name, state.group_filter_id == int(g.id), &gc)) {
                state.group_filter_id = int(g.id);
            }
        }
        if (fonts.small) ImGui::PopFont();

        // Right-aligned Exclusive PGM toggle
        if (iw > excl_w + 260.0f) {
            ImGui::SetCursorScreenPos(ImVec2(frow0.x + iw - excl_w, fy + 2.0f));
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_secondary, "%s", excl_lbl);
            ImGui::SameLine(0.0f, 8.0f);
            bool ex = (state.config.exclusive_pgm_tally != 0);
            if (studio_toggle("##tog_excl_pgm", &ex, pal)) {
                if (cbs.on_exclusive_pgm_changed) cbs.on_exclusive_pgm_changed(ex);
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(frow0.x, fy + fh));

        // Row 3: Real-time Spectral Noise Suppressor Strip (Left: Director TX NR | Right: Global Cameras RX NR + Apply All)
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        const ImVec2 sep_p = ImGui::GetCursorScreenPos();
        dl->AddLine(ImVec2(sep_p.x, sep_p.y), ImVec2(sep_p.x + iw, sep_p.y),
                    to_u32(pal.border_subtle), 1.0f);

        const float row3_y = sep_p.y + 8.0f;
        const float mid_gap = 20.0f;
        const float half_w = std::max(240.0f, (iw - mid_gap) * 0.5f);
        const float left_x = sep_p.x;
        const float right_x = sep_p.x + half_w + mid_gap;

        // Vertical hairline divider between Director NR and Global Cameras NR
        dl->AddLine(ImVec2(sep_p.x + half_w + mid_gap * 0.5f, row3_y + 1.0f),
                    ImVec2(sep_p.x + half_w + mid_gap * 0.5f, row3_y + 23.0f),
                    to_u32(pal.border_subtle), 1.0f);

        // --- Left Half: Director TX Noise Suppressor ---
        {
            bool d_en = (state.config.director_nr_enabled != 0);
            float d_int = state.config.director_nr_intensity;
            const int d_pct = int(d_int * 100.0f + 0.5f);
            const bool d_act = d_en && (d_pct > 0);

            ImGui::SetCursorScreenPos(ImVec2(left_x, row3_y + 1.5f));
            if (studio_toggle("##master_dir_nr_tog", &d_en, pal)) {
                if (cbs.on_director_nr_changed) {
                    const float ni = (d_en && d_int <= 0.01f) ? 0.50f : d_int;
                    cbs.on_director_nr_changed(d_en, ni);
                }
            }

            if (fonts.small) ImGui::PushFont(fonts.small);
            const char* dlbl = tr(state.lang, Str::LabelDirectorNrShort);
            const ImVec2 dlsz = ImGui::CalcTextSize(dlbl);
            float x = left_x + 46.0f;
            dl->AddText(ImVec2(x, row3_y + (24.0f - dlsz.y) * 0.5f),
                        to_u32(d_act ? pal.text_primary : pal.text_secondary), dlbl);
            x += dlsz.x + 10.0f;

            const bool show_db = (d_act && tel.director_nr_reduction_db >= 1.0f);
            const float db_badge_w = 54.0f;
            const float pct_w = 38.0f;
            const float sl_w = std::max(60.0f, (left_x + half_w) - x - pct_w - db_badge_w - 8.0f);

            ImGui::SetCursorScreenPos(ImVec2(x, row3_y + 1.0f));
            if (studio_slider_float("##master_dir_nr_sl", &d_int, 0.0f, 1.0f, pal, sl_w,
                                    &pal.accent_blue, !d_act)) {
                if (cbs.on_director_nr_changed) {
                    cbs.on_director_nr_changed(d_int > 0.005f, d_int);
                }
            }

            char dpct[16];
            if (!d_act) std::snprintf(dpct, sizeof(dpct), "%s", tr(state.lang, Str::NrOffShort));
            else std::snprintf(dpct, sizeof(dpct), "%d%%", d_pct);
            const ImVec2 dpsz = ImGui::CalcTextSize(dpct);
            const float px = left_x + half_w - db_badge_w - pct_w - 4.0f;
            dl->AddText(ImVec2(px + (pct_w - dpsz.x) * 0.5f, row3_y + (24.0f - dpsz.y) * 0.5f),
                        to_u32(d_act ? pal.accent_blue_text : pal.text_muted), dpct);

            const float bx = left_x + half_w - db_badge_w;
            char db_txt[16];
            if (show_db) std::snprintf(db_txt, sizeof(db_txt), "-%.0f dB", tel.director_nr_reduction_db);
            else std::snprintf(db_txt, sizeof(db_txt), "0 dB");
            const ImVec2 dbsz = ImGui::CalcTextSize(db_txt);
            dl->AddRectFilled(ImVec2(bx, row3_y + 2.0f), ImVec2(bx + db_badge_w, row3_y + 22.0f),
                              to_u32(show_db ? pal.accent_blue_bg : pal.bg_pill_track), 5.5f);
            dl->AddText(ImVec2(bx + (db_badge_w - dbsz.x) * 0.5f, row3_y + (24.0f - dbsz.y) * 0.5f),
                        to_u32(show_db ? pal.accent_blue_text : pal.text_muted), db_txt);
            if (fonts.small) ImGui::PopFont();
        }

        // --- Right Half: Global Cameras RX Noise Suppressor + Apply All ---
        {
            bool c_en = (state.config.cameras_nr_enabled != 0);
            float c_int = state.config.cameras_nr_intensity;
            const int c_pct = int(c_int * 100.0f + 0.5f);
            const bool c_act = c_en && (c_pct > 0);

            int custom_cnt = 0;
            for (const auto& ch : state.channels) {
                if (ch.nr_custom) ++custom_cnt;
            }

            ImGui::SetCursorScreenPos(ImVec2(right_x, row3_y + 1.5f));
            if (studio_toggle("##master_cams_nr_tog", &c_en, pal)) {
                if (cbs.on_cameras_global_nr_changed) {
                    const float ni = (c_en && c_int <= 0.01f) ? 0.50f : c_int;
                    cbs.on_cameras_global_nr_changed(c_en, ni);
                }
            }

            if (fonts.small) ImGui::PushFont(fonts.small);
            const char* clbl = tr(state.lang, Str::LabelCamerasNrGlobalShort);
            const ImVec2 clsz = ImGui::CalcTextSize(clbl);
            float x = right_x + 46.0f;
            dl->AddText(ImVec2(x, row3_y + (24.0f - clsz.y) * 0.5f),
                        to_u32(c_act ? pal.text_primary : pal.text_secondary), clbl);
            x += clsz.x + 10.0f;

            char apply_lbl[40];
            if (custom_cnt > 0) {
                std::snprintf(apply_lbl, sizeof(apply_lbl), "%s (%d)",
                              tr(state.lang, Str::BtnApplyAllNr), custom_cnt);
            } else {
                std::snprintf(apply_lbl, sizeof(apply_lbl), "%s", tr(state.lang, Str::BtnApplyAllNr));
            }
            const float apply_w = ImGui::CalcTextSize(apply_lbl).x + 18.0f;
            const float pct_w = 38.0f;
            const float sl_w = std::max(60.0f, (right_x + half_w) - x - pct_w - apply_w - 10.0f);

            ImGui::SetCursorScreenPos(ImVec2(x, row3_y + 1.0f));
            if (studio_slider_float("##master_cams_nr_sl", &c_int, 0.0f, 1.0f, pal, sl_w,
                                    &pal.accent_purple, !c_act)) {
                if (cbs.on_cameras_global_nr_changed) {
                    cbs.on_cameras_global_nr_changed(c_int > 0.005f, c_int);
                }
            }

            char cpct[16];
            if (!c_act) std::snprintf(cpct, sizeof(cpct), "%s", tr(state.lang, Str::NrOffShort));
            else std::snprintf(cpct, sizeof(cpct), "%d%%", c_pct);
            const ImVec2 cpsz = ImGui::CalcTextSize(cpct);
            const float px = right_x + half_w - apply_w - pct_w - 6.0f;
            dl->AddText(ImVec2(px + (pct_w - cpsz.x) * 0.5f, row3_y + (24.0f - cpsz.y) * 0.5f),
                        to_u32(c_act ? pal.accent_purple : pal.text_muted), cpct);

            ImGui::SetCursorScreenPos(ImVec2(right_x + half_w - apply_w, row3_y));
            if (studio_accent_button("##btn_apply_nr_all", apply_lbl, custom_cnt > 0,
                                     pal.accent_purple_bg, pal.accent_purple, pal.accent_purple, pal,
                                     24.0f, apply_w)) {
                if (cbs.on_apply_global_nr_all) cbs.on_apply_global_nr_all();
            }
            if (fonts.small) ImGui::PopFont();
        }
    }
    end_studio_card();

    // ---- Optional Port Conflict Banner ONLY if explicitly requested port was occupied ----
    const bool port_fallback = (state.config.intercom_port != 0 && tel.bound_port != 0 &&
                                tel.bound_port != state.config.intercom_port &&
                                !state.config.allow_ephemeral_port);
    float top_offset = master_h + 12.0f;
    if (port_fallback) {
        const float ban_h = 44.0f;
        ImGui::SetCursorScreenPos(ImVec2(area0.x, area0.y + top_offset));
        if (begin_studio_card("##port_fallback_ban", ImVec2(w, ban_h), pal, 10.0f, 11.0f, false,
                              &pal.accent_amber)) {
            const float bw = ImGui::GetContentRegionAvail().x;
            const unsigned req_port = unsigned(state.config.intercom_port ? state.config.intercom_port : 5024u);
            char btxt[260];
            std::snprintf(btxt, sizeof(btxt), tr(state.lang, Str::PortFallbackBannerFmt),
                          req_port, unsigned(tel.bound_port), unsigned(tel.bound_port), req_port);
            ImGui::AlignTextToFramePadding();
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.accent_amber, "%s", btxt);
            if (fonts.small) ImGui::PopFont();
            char rlbl[64];
            std::snprintf(rlbl, sizeof(rlbl), tr(state.lang, Str::BtnRetryPort5022), req_port);
            const float rw = ImGui::CalcTextSize(rlbl).x + 22.0f;
            ImGui::SameLine(std::max(300.0f, 10.0f + bw - rw));
            if (studio_accent_button("##btn_retry_5022", rlbl, true, pal.accent_amber_bg,
                                     pal.accent_amber, pal.accent_amber, pal, 24.0f, rw)) {
                if (cbs.on_retry_port_5022) cbs.on_retry_port_5022();
            }
        }
        end_studio_card();
        top_offset += ban_h + 10.0f;
    }

    // ---- Scrollable Operator Matrix Grid ----
    const ImVec2 grid_top(area0.x, area0.y + top_offset);
    const float grid_h = std::max(140.0f, area1.y - grid_top.y);
    ImGui::SetCursorScreenPos(grid_top);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("##op_matrix_scroll", ImVec2(w, grid_h), false);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    std::vector<const LviChannelInfo*> visible;
    for (const auto& ch : state.channels) {
        if (state.group_filter_id == -1 && !ch.online) continue;
        if (state.group_filter_id > 0 && ch.group != state.group_filter_id) continue;
        visible.push_back(&ch);
    }

    if (visible.empty()) {
        const float cw = std::min(520.0f, w - 24.0f);
        ImGui::SetCursorPos(ImVec2((w - cw) * 0.5f, 36.0f));
        if (begin_studio_card("##empty_online_card", ImVec2(cw, 0.0f), pal, 20.0f, 14.0f, true)) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw - 40.0f);
            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::NoOnlineChannelsHint));
            ImGui::PopTextWrapPos();
            ImGui::Dummy(ImVec2(0.0f, 12.0f));
            if (studio_primary_button("##empty_open_conn", tr(state.lang, Str::TabConnections), pal,
                                      32.0f, 160.0f)) {
                if (cbs.on_open_connections_tab) cbs.on_open_connections_tab();
            }
        }
        end_studio_card();
    } else {
        const float avail_w = ImGui::GetContentRegionAvail().x;
        const float gap = 12.0f;
        const int cols = (avail_w >= 1120.0f) ? 4 : ((avail_w >= 820.0f) ? 3 : 2);
        const float card_w = std::floor((avail_w - gap * float(cols - 1)) / float(cols));
        const float card_h = 178.0f;

        for (size_t i = 0; i < visible.size(); ++i) {
            if (int(i) % cols != 0) ImGui::SameLine(0.0f, gap);
            render_operator_card(*visible[i], card_w, card_h, now_ms, state, pal, fonts, cbs);
        }
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
    }

    ImGui::EndChild();

    // ---- Channel Rename Modal ----
    if (state.open_rename_popup) {
        ImGui::OpenPopup("##modal_rename_op");
        state.open_rename_popup = false;
    }
    ImGui::SetNextWindowSize(ImVec2(360.0f, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
    if (ImGui::BeginPopupModal("##modal_rename_op", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (fonts.medium) ImGui::PushFont(fonts.medium);
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::RenameModalTitle));
        if (fonts.medium) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::SetNextItemWidth(-1.0f);
        const bool enter = ImGui::InputTextWithHint("##rename_in", tr(state.lang, Str::RenamePlaceholder),
                                                    state.rename_buf, sizeof(state.rename_buf),
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        if (enter || studio_primary_button("##ren_ok", tr(state.lang, Str::BtnApply), pal, 30.0f, 110.0f)) {
            if (state.renaming_slot >= 0 && cbs.on_channel_rename) {
                cbs.on_channel_rename(uint32_t(state.renaming_slot), state.rename_buf);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_secondary_button("##ren_cancel", tr(state.lang, Str::BtnCancel), pal, 30.0f, 96.0f)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();

    // ---- Manage Isolated Groups Modal ----
    if (state.show_groups_modal) {
        ImGui::OpenPopup("##modal_manage_groups");
        state.show_groups_modal = false;
    }
    ImGui::SetNextWindowSize(ImVec2(500.0f, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f, 20.0f));
    if (ImGui::BeginPopupModal("##modal_manage_groups", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (fonts.medium) ImGui::PushFont(fonts.medium);
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::ModalGroupsTitle));
        if (fonts.medium) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 456.0f);
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ModalGroupsSubtitle));
        ImGui::PopTextWrapPos();
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 12.0f));

        // Existing isolated groups list
        ImDrawList* mdl = ImGui::GetWindowDrawList();
        for (const auto& g : state.groups) {
            ImGui::PushID(int(g.id));
            const ImVec2 rp = ImGui::GetCursorScreenPos();
            const float rw = 456.0f;
            const float rh = 38.0f;
            const ImVec4 gc = group_accent_color(g.color_idx, pal);
            mdl->AddRectFilled(rp, ImVec2(rp.x + rw, rp.y + rh), to_u32(pal.bg_pill_track), 9.0f);
            mdl->AddRect(rp, ImVec2(rp.x + rw, rp.y + rh), to_u32(pal.border), 9.0f);
            mdl->AddCircleFilled(ImVec2(rp.x + 14.0f, rp.y + rh * 0.5f), 5.0f, to_u32(gc), 12);

            char gtitle[64];
            std::snprintf(gtitle, sizeof(gtitle), "%s  (%u)", g.name, unsigned(g.member_count));
            mdl->AddText(ImVec2(rp.x + 28.0f, rp.y + 11.0f), to_u32(pal.text_primary), gtitle);

            // In-group Mix-Minus Partyline toggle
            ImGui::SetCursorScreenPos(ImVec2(rp.x + rw - 170.0f, rp.y + 9.0f));
            bool pl = (g.partyline_enabled != 0);
            if (studio_toggle("##grp_pl_tog", &pl, pal)) {
                if (cbs.on_update_group) cbs.on_update_group(g.id, g.name, g.color_idx, pl);
            }
            if (fonts.small) ImGui::PushFont(fonts.small);
            mdl->AddText(ImVec2(rp.x + rw - 126.0f, rp.y + 12.0f),
                         to_u32(pl ? pal.accent_green_text : pal.text_muted), "Mix-Minus");
            if (fonts.small) ImGui::PopFont();

            // Delete button (use Latin-1/Cyrillic guaranteed '×' instead of missing U+2715 '✕')
            ImGui::SetCursorScreenPos(ImVec2(rp.x + rw - 64.0f, rp.y + 6.0f));
            if (studio_accent_button("##grp_del", "\xC3\x97", false, pal.accent_red_bg, pal.accent_red,
                                     pal.accent_red, pal, 26.0f, 54.0f)) {
                if (cbs.on_delete_group) cbs.on_delete_group(g.id);
            }

            ImGui::SetCursorScreenPos(ImVec2(rp.x, rp.y + rh + 6.0f));
            ImGui::PopID();
        }

        // Create new isolated group form (up to LVI_MAX_GROUPS)
        if (state.groups.size() < LVI_MAX_GROUPS) {
            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0.0f, 10.0f));

            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelNewGroupName));
            if (fonts.small) ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 4.0f));
            ImGui::SetNextItemWidth(456.0f);
            const bool enter_create = ImGui::InputTextWithHint(
                "##new_grp_name", tr(state.lang, Str::PlaceholderGroupName), state.new_group_name,
                sizeof(state.new_group_name), ImGuiInputTextFlags_EnterReturnsTrue);

            // Color swatch selector (8 Studio colors)
            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            const ImVec2 sw0 = ImGui::GetCursorScreenPos();
            for (int c = 0; c < 8; ++c) {
                const ImVec2 cp(sw0.x + float(c) * 32.0f, sw0.y);
                ImGui::PushID(c);
                ImGui::SetCursorScreenPos(cp);
                if (ImGui::InvisibleButton("##sw_col", ImVec2(24.0f, 24.0f))) {
                    state.new_group_color = c;
                }
                if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                const ImVec4 col = group_accent_color(uint8_t(c), pal);
                mdl->AddCircleFilled(ImVec2(cp.x + 12.0f, cp.y + 12.0f), 9.0f, to_u32(col), 16);
                if (state.new_group_color == c) {
                    mdl->AddCircle(ImVec2(cp.x + 12.0f, cp.y + 12.0f), 11.5f,
                                   to_u32(pal.text_primary), 16, 2.0f);
                }
                ImGui::PopID();
            }
            ImGui::SetCursorScreenPos(ImVec2(sw0.x, sw0.y + 30.0f));

            // Partyline Mix-Minus checkbox for new group
            studio_toggle("##new_grp_pl", &state.new_group_partyline, pal);
            ImGui::SameLine(0.0f, 8.0f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ToggleGroupPartyline));

            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            const bool has_name = state.new_group_name[0] != '\0';
            if ((enter_create && has_name) ||
                studio_primary_button("##btn_create_grp", tr(state.lang, Str::BtnCreateGroup), pal,
                                      32.0f, 160.0f)) {
                if (has_name && cbs.on_create_group) {
                    cbs.on_create_group(state.new_group_name, uint8_t(state.new_group_color),
                                        state.new_group_partyline);
                    state.new_group_name[0] = '\0';
                    state.new_group_color = (state.new_group_color + 1) % 8;
                }
            }
        }

        // Allow mobile/beltpack client group switching toggle
        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        bool allow_sw = (state.config.allow_client_group_switch != 0);
        if (studio_toggle("##tog_allow_sw", &allow_sw, pal)) {
            if (cbs.on_allow_client_group_switch_changed) {
                cbs.on_allow_client_group_switch_changed(allow_sw);
            }
        }
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ToggleAllowClientGroupSwitch));

        ImGui::Dummy(ImVec2(0.0f, 14.0f));
        if (studio_secondary_button("##grp_modal_close", tr(state.lang, Str::BtnApply), pal, 30.0f,
                                    110.0f)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void render_beltpack_console(AppState& state, ImVec2 area0, ImVec2 area1, const StudioPalette& pal,
                             const StudioFonts& fonts, const IntercomViewCallbacks& cbs) {
    const float full_w = std::max(320.0f, area1.x - area0.x);
    const float full_h = std::max(240.0f, area1.y - area0.y);
    const float content_w = std::min(780.0f, full_w);
    const float mx = area0.x + (full_w - content_w) * 0.5f;
    const LviTelemetry& tel = state.telemetry;

    ImGui::SetCursorScreenPos(area0);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("##beltpack_scroll", ImVec2(full_w, full_h), false);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::SetCursorScreenPos(ImVec2(mx, area0.y + 6.0f));
    ImGui::BeginGroup();

    // 1. High-Visibility Broadcast Tally Banner
    const bool is_pgm = (tel.beltpack_tally == LVI_TALLY_PROGRAM);
    const bool is_pvw = (tel.beltpack_tally == LVI_TALLY_PREVIEW);
    const ImVec4 banner_bg = is_pgm ? pal.accent_red : (is_pvw ? pal.accent_green : pal.bg_card);
    const ImVec4 banner_br = is_pgm ? pal.accent_red : (is_pvw ? pal.accent_green : pal.border);
    const ImVec4 banner_fg = (is_pgm || is_pvw) ? ImVec4(1, 1, 1, 1) : pal.text_primary;
    const char* banner_txt = is_pgm ? tr(state.lang, Str::BeltpackProgramBanner)
                                    : (is_pvw ? tr(state.lang, Str::BeltpackPreviewBanner)
                                              : tr(state.lang, Str::BeltpackStandbyBanner));

    const float banner_h = 92.0f;
    const ImVec2 bp0 = ImGui::GetCursorScreenPos();
    const ImVec2 bp1(bp0.x + content_w, bp0.y + banner_h);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(bp0, bp1, to_u32(banner_bg), 16.0f);
    dl->AddRect(bp0, bp1, to_u32(banner_br), 16.0f, 0, 2.0f);

    if (fonts.title) ImGui::PushFont(fonts.title);
    const ImVec2 btsz = ImGui::CalcTextSize(banner_txt);
    dl->AddText(ImVec2(bp0.x + (content_w - btsz.x) * 0.5f, bp0.y + 20.0f), to_u32(banner_fg),
                banner_txt);
    if (fonts.title) ImGui::PopFont();

    char sub_station[128];
    const char* assigned =
        tel.beltpack_assigned_label[0] ? tel.beltpack_assigned_label : state.config.station_label;
    std::snprintf(sub_station, sizeof(sub_station), "#%u · %s%s", unsigned(state.config.station_id),
                  assigned, tel.beltpack_rec_trigger ? "  ·  ● REC" : "");
    if (fonts.regular) ImGui::PushFont(fonts.regular);
    const ImVec2 ssz = ImGui::CalcTextSize(sub_station);
    dl->AddText(ImVec2(bp0.x + (content_w - ssz.x) * 0.5f, bp0.y + 58.0f),
                to_u32((is_pgm || is_pvw) ? ImVec4(1, 1, 1, 0.90f) : pal.text_secondary), sub_station);
    if (fonts.regular) ImGui::PopFont();
    ImGui::Dummy(ImVec2(content_w, banner_h + 14.0f));

    // 2. Director IFB Status & Program Ducking Strip
    const bool dir_spk = (tel.director_speaking != 0);
    const ImVec4 ifb_border = dir_spk ? pal.accent_amber : pal.border;
    if (begin_studio_card("##bp_ifb_card", ImVec2(content_w, 72.0f), pal, 16.0f, 14.0f, false,
                          &ifb_border)) {
        const float iw = ImGui::GetContentRegionAvail().x;
        ImGui::TextColored(dir_spk ? pal.accent_amber : pal.text_secondary, "%s",
                           dir_spk ? tr(state.lang, Str::BeltpackDirectorSpeaking)
                                   : tr(state.lang, Str::BeltpackDirectorIdle));
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        studio_vu_bar_horizontal(tel.listen_muted ? -120.0f : tel.rx_peak_dbfs, iw, 8.0f, pal);
    }
    end_studio_card();
    ImGui::Dummy(ImVec2(0.0f, 14.0f));

    // 2B. Beltpack Isolated Group Card & Group Switcher
    {
        const LviGroupInfo* cur_g = find_group_by_id(state.groups, int(tel.beltpack_group_id));
        const ImVec4 gcol = cur_g ? group_accent_color(cur_g->color_idx, pal) : pal.border;
        if (begin_studio_card("##bp_group_card", ImVec2(content_w, 0.0f), pal, 16.0f, 14.0f, true,
                              cur_g ? &gcol : nullptr)) {
            const float iw = ImGui::GetContentRegionAvail().x;
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_primary, "%s:", tr(state.lang, Str::BeltpackGroupCardTitle));
            ImGui::SameLine(0.0f, 8.0f);
            if (cur_g) {
                studio_badge(cur_g->name, group_soft_bg(cur_g->color_idx, pal), gcol, fonts);
            } else {
                studio_badge(tr(state.lang, Str::LabelNoGroup), pal.bg_pill_track, pal.text_muted, fonts);
            }

            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::Dummy(ImVec2(0.0f, 2.0f));
            ImGui::TextColored(pal.text_muted, "%s",
                               tel.beltpack_allow_group_switch
                                   ? tr(state.lang, Str::BeltpackGroupIsolatedHint)
                                   : tr(state.lang, Str::BeltpackGroupSwitchLocked));
            if (fonts.small) ImGui::PopFont();

            if (tel.beltpack_allow_group_switch && !state.groups.empty()) {
                ImGui::Dummy(ImVec2(0.0f, 8.0f));
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                float px = p0.x;
                float py = p0.y;
                const float ph = 28.0f;
                ImDrawList* gdl = ImGui::GetWindowDrawList();
                if (fonts.small) ImGui::PushFont(fonts.small);

                auto draw_bp_grp = [&](const char* id, const char* lbl, bool sel, uint8_t target_gid,
                                       const ImVec4& col) {
                    const ImVec2 tsz = ImGui::CalcTextSize(lbl);
                    const float bw = tsz.x + 22.0f;
                    if (px + bw > p0.x + iw && px > p0.x) {
                        px = p0.x;
                        py += ph + 6.0f;
                    }
                    ImGui::SetCursorScreenPos(ImVec2(px, py));
                    if (ImGui::InvisibleButton(id, ImVec2(bw, ph))) {
                        if (cbs.on_beltpack_join_group) cbs.on_beltpack_join_group(target_gid);
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    gdl->AddRectFilled(
                        ImVec2(px, py), ImVec2(px + bw, py + ph),
                        to_u32(sel ? col : ImVec4(col.x, col.y, col.z, 0.16f)), 8.0f);
                    gdl->AddRect(ImVec2(px, py), ImVec2(px + bw, py + ph),
                                 to_u32(sel ? col : ImVec4(col.x, col.y, col.z, 0.5f)), 8.0f);
                    gdl->AddText(ImVec2(px + 11.0f, py + (ph - tsz.y) * 0.5f),
                                 to_u32(sel ? ImVec4(1, 1, 1, 1) : col), lbl);
                    px += bw + 6.0f;
                };

                draw_bp_grp("##bp_g_none", tr(state.lang, Str::LabelNoGroup),
                            tel.beltpack_group_id == 0, 0, pal.text_secondary);
                for (const auto& g : state.groups) {
                    char gid_s[24];
                    char glbl_s[48];
                    std::snprintf(gid_s, sizeof(gid_s), "##bp_g_%u", unsigned(g.id));
                    std::snprintf(glbl_s, sizeof(glbl_s), "%s (%u)", g.name, unsigned(g.member_count));
                    draw_bp_grp(gid_s, glbl_s, tel.beltpack_group_id == g.id, g.id,
                                group_accent_color(g.color_idx, pal));
                }
                if (fonts.small) ImGui::PopFont();
                ImGui::SetCursorScreenPos(ImVec2(p0.x, py + ph));
                ImGui::Dummy(ImVec2(iw, 2.0f));
            }
        }
        end_studio_card();
        ImGui::Dummy(ImVec2(0.0f, 14.0f));
    }

    // 3. Main Beltpack PTT Deck
    if (begin_studio_card("##bp_ptt_card", ImVec2(content_w, 0.0f), pal, 20.0f, 14.0f, true)) {
        const float iw = ImGui::GetContentRegionAvail().x;
        bool bp_ptt_held = false;
        const bool tx_now = (tel.talk_transmitting != 0);
        if (fonts.medium) ImGui::PushFont(fonts.medium);
        studio_accent_button("##bp_big_ptt",
                             tx_now ? tr(state.lang, Str::BeltpackPttTalking)
                                    : tr(state.lang, Str::BeltpackPttBig),
                             tx_now, pal.accent_red, pal.accent_red, ImVec4(1, 1, 1, 1), pal, 84.0f,
                             iw, &bp_ptt_held);
        if (fonts.medium) ImGui::PopFont();

        if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) bp_ptt_held = false;
        static bool s_bp_prev_ptt = false;
        if (bp_ptt_held != s_bp_prev_ptt) {
            s_bp_prev_ptt = bp_ptt_held;
            if (cbs.on_ptt_changed) cbs.on_ptt_changed(bp_ptt_held);
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        const float gap = 10.0f;
        const float bw = (iw - gap * 3.0f) * 0.25f;
        if (studio_accent_button("##bp_latch", tr(state.lang, Str::BtnLatch), tel.latch_active != 0,
                                 pal.accent_blue, pal.accent_blue, ImVec4(1, 1, 1, 1), pal, 40.0f, bw)) {
            if (cbs.on_latch_changed) cbs.on_latch_changed(tel.latch_active == 0);
        }
        ImGui::SameLine(0.0f, gap);
        if (!state.config.chime_enabled) ImGui::BeginDisabled();
        if (studio_accent_button("##bp_chime", tr(state.lang, Str::BeltpackCallDirector),
                                 tel.chime_active != 0, pal.accent_amber_bg, pal.accent_amber,
                                 pal.accent_amber, pal, 40.0f, bw)) {
            if (cbs.on_trigger_chime) cbs.on_trigger_chime();
        }
        if (!state.config.chime_enabled) ImGui::EndDisabled();
        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##bp_micmute", tr(state.lang, Str::BeltpackMicMute),
                                 tel.mic_muted != 0, pal.accent_red_bg, pal.accent_red, pal.accent_red,
                                 pal, 40.0f, bw)) {
            if (cbs.on_mic_mute_changed) cbs.on_mic_mute_changed(tel.mic_muted == 0);
        }
        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##bp_ifbmute", tr(state.lang, Str::BeltpackListenMute),
                                 tel.listen_muted != 0, pal.accent_red_bg, pal.accent_red, pal.accent_red,
                                 pal, 40.0f, bw)) {
            if (cbs.on_listen_mute_changed) cbs.on_listen_mute_changed(tel.listen_muted == 0);
        }

        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // Beltpack Microphone Noise Suppressor strip
        {
            bool bp_nr_en = (state.config.director_nr_enabled != 0);
            float bp_nr_int = state.config.director_nr_intensity;
            const int bp_pct = int(bp_nr_int * 100.0f + 0.5f);
            const bool bp_act = bp_nr_en && (bp_pct > 0);
            const ImVec2 row0 = ImGui::GetCursorScreenPos();
            ImDrawList* bdl = ImGui::GetWindowDrawList();

            ImGui::SetCursorScreenPos(ImVec2(row0.x, row0.y + 1.5f));
            if (studio_toggle("##bp_nr_tog", &bp_nr_en, pal)) {
                if (cbs.on_director_nr_changed) {
                    const float ni = (bp_nr_en && bp_nr_int <= 0.01f) ? 0.50f : bp_nr_int;
                    cbs.on_director_nr_changed(bp_nr_en, ni);
                }
            }

            const char* bp_lbl = tr(state.lang, Str::LabelBeltpackMicNr);
            const ImVec2 lsz = ImGui::CalcTextSize(bp_lbl);
            const float lx = row0.x + 48.0f;
            bdl->AddText(ImVec2(lx, row0.y + (24.0f - lsz.y) * 0.5f),
                         to_u32(bp_act ? pal.text_primary : pal.text_secondary), bp_lbl);

            char bp_txt[32];
            if (!bp_act) std::snprintf(bp_txt, sizeof(bp_txt), "%s", tr(state.lang, Str::NrOffShort));
            else if (tel.director_nr_reduction_db >= 1.0f) {
                std::snprintf(bp_txt, sizeof(bp_txt), "%d%% (-%.0f dB)", bp_pct,
                              tel.director_nr_reduction_db);
            } else {
                std::snprintf(bp_txt, sizeof(bp_txt), "%d%%", bp_pct);
            }
            if (fonts.small) ImGui::PushFont(fonts.small);
            const ImVec2 bsz = ImGui::CalcTextSize(bp_txt);
            const float bw = bsz.x + 16.0f;
            const float bh = 20.0f;
            const float bx = row0.x + iw - bw;
            bdl->AddRectFilled(ImVec2(bx, row0.y + 2.0f), ImVec2(bx + bw, row0.y + 2.0f + bh),
                               to_u32(bp_act ? pal.accent_purple_bg : pal.bg_pill_track), 6.0f);
            bdl->AddText(ImVec2(bx + 8.0f, row0.y + 2.0f + (bh - bsz.y) * 0.5f),
                         to_u32(bp_act ? pal.accent_purple : pal.text_muted), bp_txt);
            if (fonts.small) ImGui::PopFont();

            const float sl_x = lx + lsz.x + 14.0f;
            const float sl_w = std::max(100.0f, bx - sl_x - 12.0f);
            ImGui::SetCursorScreenPos(ImVec2(sl_x, row0.y + 1.0f));
            if (studio_slider_float("##bp_nr_sl", &bp_nr_int, 0.0f, 1.0f, pal, sl_w,
                                    &pal.accent_purple, !bp_act)) {
                if (cbs.on_director_nr_changed) {
                    cbs.on_director_nr_changed(bp_nr_int > 0.005f, bp_nr_int);
                }
            }
            ImGui::SetCursorScreenPos(ImVec2(row0.x, row0.y));
            ImGui::Dummy(ImVec2(iw, 26.0f));
        }

        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // Connected Desk endpoint strip
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::BeltpackStudioEndpoint));
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::TextColored(pal.text_primary, "%s:%u", state.config.studio_ip,
                           unsigned(state.config.studio_port));
        ImGui::SameLine(std::max(260.0f, 20.0f + iw - 150.0f));
        if (studio_secondary_button("##bp_change_desk", tr(state.lang, Str::BtnChangeStudio), pal,
                                    30.0f, 150.0f)) {
            if (cbs.on_open_connections_tab) cbs.on_open_connections_tab();
        }
    }
    end_studio_card();

    ImGui::Dummy(ImVec2(0.0f, 16.0f));
    ImGui::EndGroup();
    ImGui::EndChild();
}

}  // namespace

void render_intercom_view(AppState& state, uint64_t now_ms, const StudioPalette& pal,
                          const StudioFonts& fonts, const IntercomViewCallbacks& cbs) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float pad_x = 20.0f;
    const float pad_y = 14.0f;
    const float dock_h = 66.0f;
    const float gap_y = 12.0f;

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 area0(origin.x + pad_x, origin.y + pad_y);
    const ImVec2 area1(origin.x + avail.x - pad_x,
                       std::max(area0.y + 200.0f, origin.y + avail.y - pad_y - dock_h - gap_y));

    if (state.config.role == LVI_ROLE_DIRECTOR) {
        render_director_console(state, now_ms, area0, area1, pal, fonts, cbs);
    } else {
        render_beltpack_console(state, area0, area1, pal, fonts, cbs);
    }

    const ImVec2 dk0(area0.x, area1.y + gap_y);
    render_bottom_audio_dock(state, dk0, std::max(320.0f, area1.x - area0.x), dock_h, pal, fonts, cbs);
}

}  // namespace lvi::ui

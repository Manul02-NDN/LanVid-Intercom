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

        if (state.config.noise_gate_enabled && dock_w > 980.0f) {
            ImGui::SetCursorScreenPos(ImVec2(lx, inner_cy - 9.5f));
            const bool gopen = (tel.mic_gate_open != 0) && !tel.mic_muted;
            studio_badge(gopen ? tr(state.lang, Str::DockGateOpen) : tr(state.lang, Str::DockGateClosed),
                         gopen ? pal.accent_green_bg : pal.bg_pill_track,
                         gopen ? pal.accent_green_text : pal.text_muted, fonts);
        }

        // ---- Center: Live Air Status Pill ----
        const char* air_txt = tr(state.lang, Str::DockAirIdle);
        ImVec4 air_bg = pal.bg_pill_track;
        ImVec4 air_br = pal.border;
        ImVec4 air_tc = pal.text_secondary;
        ImVec4 air_dot = pal.text_muted;
        if (tel.mic_muted) {
            air_txt = tr(state.lang, Str::DockAirMicMuted);
            air_bg = pal.accent_red_bg;
            air_br = pal.accent_red;
            air_tc = pal.accent_red;
            air_dot = pal.accent_red;
        } else if (tel.talk_transmitting) {
            air_txt = tel.all_call ? tr(state.lang, Str::DockAirAllCall)
                                   : tr(state.lang, Str::DockAirTransmitting);
            air_bg = tel.all_call ? pal.accent_amber_bg : pal.accent_red_bg;
            air_br = tel.all_call ? pal.accent_amber : pal.accent_red;
            air_tc = tel.all_call ? pal.accent_amber : pal.accent_red;
            air_dot = air_br;
        }
        if (dock_w > 860.0f) {
            if (fonts.small) ImGui::PushFont(fonts.small);
            const ImVec2 asz = ImGui::CalcTextSize(air_txt);
            const float pw = asz.x + 34.0f;
            const float ph = 26.0f;
            const ImVec2 ap0(dk0.x + (dock_w - pw) * 0.5f, inner_cy - ph * 0.5f);
            const ImVec2 ap1(ap0.x + pw, ap0.y + ph);
            if (ap0.x > lx + 20.0f) {
                dl->AddRectFilled(ap0, ap1, to_u32(air_bg), 13.0f);
                dl->AddRect(ap0, ap1, to_u32(air_br), 13.0f);
                dl->AddCircleFilled(ImVec2(ap0.x + 12.0f, inner_cy), 3.8f, to_u32(air_dot), 12);
                dl->AddText(ImVec2(ap0.x + 22.0f, inner_cy - asz.y * 0.5f), to_u32(air_tc), air_txt);
            }
            if (fonts.small) ImGui::PopFont();
        }

        // ---- Right: IFB Headphones Mute + Volume + VU + Wi-Fi 1+1 badge ----
        float rx = dk0.x + dock_w - 14.0f;

        if (dock_w > 980.0f) {
            const char* wlbl = "Wi-Fi 1+1";
            if (fonts.small) ImGui::PushFont(fonts.small);
            const float ww = ImGui::CalcTextSize(wlbl).x + 16.0f;
            if (fonts.small) ImGui::PopFont();
            rx -= ww;
            ImGui::SetCursorScreenPos(ImVec2(rx, inner_cy - 9.5f));
            studio_badge(wlbl, tel.wifi_redundancy ? pal.accent_blue_bg : pal.bg_pill_track,
                         tel.wifi_redundancy ? pal.accent_blue_text : pal.text_muted, fonts);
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
    const bool talking_via_group =
        (state.telemetry.all_call != 0) ||
        (state.telemetry.group_a_talk != 0 && ch.group == LVI_GROUP_A) ||
        (state.telemetry.group_b_talk != 0 && ch.group == LVI_GROUP_B);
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

        // Clickable Group chip on far right of Row 1 (cycles A -> B -> None)
        const char* g_txt = (ch.group == LVI_GROUP_A) ? "A" : ((ch.group == LVI_GROUP_B) ? "B" : "-");
        const float gw = 24.0f;
        const ImVec2 gp0(r1.x + iw - gw, r1.y);
        ImGui::SetCursorScreenPos(gp0);
        if (ImGui::InvisibleButton("##grp_cycle", ImVec2(gw, 20.0f))) {
            const LviPartylineGroup next_g =
                (ch.group == LVI_GROUP_A)
                    ? LVI_GROUP_B
                    : ((ch.group == LVI_GROUP_B) ? LVI_GROUP_NONE : LVI_GROUP_A);
            if (cbs.on_channel_group_changed) cbs.on_channel_group_changed(ch.slot_index, next_g);
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const ImVec4 gbg = (ch.group == LVI_GROUP_A)
                               ? pal.accent_blue_bg
                               : ((ch.group == LVI_GROUP_B) ? pal.accent_purple_bg : pal.bg_pill_track);
        const ImVec4 gtc = (ch.group == LVI_GROUP_A)
                               ? pal.accent_blue_text
                               : ((ch.group == LVI_GROUP_B) ? pal.accent_purple : pal.text_muted);
        dl->AddRectFilled(gp0, ImVec2(gp0.x + gw, gp0.y + 20.0f), to_u32(gbg), 5.0f);
        if (fonts.small) ImGui::PushFont(fonts.small);
        const ImVec2 gsz = ImGui::CalcTextSize(g_txt);
        dl->AddText(ImVec2(gp0.x + (gw - gsz.x) * 0.5f, gp0.y + (20.0f - gsz.y) * 0.5f), to_u32(gtc),
                    g_txt);
        if (fonts.small) ImGui::PopFont();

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
    }
    end_studio_card();
    ImGui::PopID();
}

void render_director_console(AppState& state, uint64_t now_ms, ImVec2 area0, ImVec2 area1,
                             const StudioPalette& pal, const StudioFonts& fonts,
                             const IntercomViewCallbacks& cbs) {
    const float w = std::max(320.0f, area1.x - area0.x);
    const LviTelemetry& tel = state.telemetry;

    // ---- Top Master Talkback Card ----
    const float master_h = 112.0f;
    ImGui::SetCursorScreenPos(area0);
    if (begin_studio_card("##director_master_bar", ImVec2(w, master_h), pal, 14.0f, 14.0f)) {
        const float iw = ImGui::GetContentRegionAvail().x;

        // Row 1: PTT (Space) | LATCH | ALL CALL | Group A | Group B | Chime (full-width balanced deck)
        const float gap = 8.0f;
        const float usable = std::max(540.0f, iw - gap * 5.0f);
        const float ptt_w = std::floor(usable * 0.27f);
        const float latch_w = std::floor(usable * 0.13f);
        const float all_w = std::floor(usable * 0.18f);
        const float grp_w = std::floor(usable * 0.14f);
        const float chime_w = std::max(84.0f, usable - ptt_w - latch_w - all_w - grp_w * 2.0f);

        bool ptt_mouse_held = false;
        const bool ptt_lit = (tel.ptt_held != 0) || (tel.talk_transmitting && !tel.all_call);
        studio_accent_button("##master_ptt",
                             tel.talk_transmitting ? tr(state.lang, Str::BtnPttLive)
                                                   : tr(state.lang, Str::BtnPttHold),
                             ptt_lit, pal.accent_red, pal.accent_red, ImVec4(1, 1, 1, 1), pal, 40.0f,
                             ptt_w, &ptt_mouse_held);
        static bool s_prev_ptt_mouse = false;
        if (ptt_mouse_held != s_prev_ptt_mouse) {
            s_prev_ptt_mouse = ptt_mouse_held;
            if (cbs.on_ptt_changed) cbs.on_ptt_changed(ptt_mouse_held);
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_latch", tr(state.lang, Str::BtnLatch), tel.latch_active != 0,
                                 pal.accent_blue, pal.accent_blue, ImVec4(1, 1, 1, 1), pal, 40.0f,
                                 latch_w)) {
            if (cbs.on_latch_changed) cbs.on_latch_changed(tel.latch_active == 0);
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_allcall", tr(state.lang, Str::BtnAllCall), tel.all_call != 0,
                                 pal.accent_amber, pal.accent_amber, ImVec4(0.10f, 0.08f, 0.04f, 1.0f),
                                 pal, 40.0f, all_w)) {
            if (cbs.on_all_call_changed) cbs.on_all_call_changed(tel.all_call == 0);
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_grpa", tr(state.lang, Str::BtnGroupA),
                                 tel.group_a_talk != 0, pal.accent_blue_bg, pal.accent_blue,
                                 pal.accent_blue_text, pal, 40.0f, grp_w)) {
            if (cbs.on_group_talk_changed) {
                cbs.on_group_talk_changed(LVI_GROUP_A, tel.group_a_talk == 0);
            }
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_grpb", tr(state.lang, Str::BtnGroupB),
                                 tel.group_b_talk != 0, pal.accent_purple_bg, pal.accent_purple,
                                 pal.accent_purple, pal, 40.0f, grp_w)) {
            if (cbs.on_group_talk_changed) {
                cbs.on_group_talk_changed(LVI_GROUP_B, tel.group_b_talk == 0);
            }
        }

        ImGui::SameLine(0.0f, gap);
        if (studio_accent_button("##master_chime", tr(state.lang, Str::BtnCallChime),
                                 tel.chime_active != 0, pal.accent_amber_bg, pal.accent_amber,
                                 pal.accent_amber, pal, 40.0f, chime_w)) {
            if (cbs.on_trigger_chime) cbs.on_trigger_chime();
        }

        // Row 2: Filter segmented pills + Exclusive PGM toggle
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        const char* fopts[4] = {tr(state.lang, Str::FilterAll), tr(state.lang, Str::FilterGroupA),
                                tr(state.lang, Str::FilterGroupB), tr(state.lang, Str::FilterOnline)};
        int fcur = int(state.group_filter);
        if (studio_segmented("##grp_filter", fopts, 4, &fcur, pal, 28.0f)) {
            state.group_filter = GroupFilter(fcur);
        }

        // Right-aligned Exclusive PGM toggle
        const char* excl_lbl = tr(state.lang, Str::LabelExclusivePgm);
        const float excl_w = ImGui::CalcTextSize(excl_lbl).x + 48.0f;
        if (iw > excl_w + 340.0f) {
            ImGui::SameLine(14.0f + iw - excl_w);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(pal.text_secondary, "%s", excl_lbl);
            ImGui::SameLine(0.0f, 8.0f);
            bool ex = (state.config.exclusive_pgm_tally != 0);
            if (studio_toggle("##tog_excl_pgm", &ex, pal)) {
                if (cbs.on_exclusive_pgm_changed) cbs.on_exclusive_pgm_changed(ex);
            }
        }
    }
    end_studio_card();

    // ---- Optional Port Conflict Banner when :5022 was occupied by OBS / another app ----
    const bool port_fallback = (state.config.intercom_port == 5022 && tel.bound_port != 0 &&
                                tel.bound_port != 5022 && !state.config.allow_ephemeral_port);
    float top_offset = master_h + 12.0f;
    if (port_fallback) {
        const float ban_h = 44.0f;
        ImGui::SetCursorScreenPos(ImVec2(area0.x, area0.y + top_offset));
        if (begin_studio_card("##port_fallback_ban", ImVec2(w, ban_h), pal, 10.0f, 11.0f, false,
                              &pal.accent_amber)) {
            const float bw = ImGui::GetContentRegionAvail().x;
            char btxt[220];
            std::snprintf(btxt, sizeof(btxt), tr(state.lang, Str::PortFallbackBannerFmt),
                          unsigned(tel.bound_port), unsigned(tel.bound_port));
            ImGui::AlignTextToFramePadding();
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::TextColored(pal.accent_amber, "%s", btxt);
            if (fonts.small) ImGui::PopFont();
            const char* rlbl = tr(state.lang, Str::BtnRetryPort5022);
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
        if (state.group_filter == GroupFilter::GroupA && ch.group != LVI_GROUP_A) continue;
        if (state.group_filter == GroupFilter::GroupB && ch.group != LVI_GROUP_B) continue;
        if (state.group_filter == GroupFilter::OnlineOnly && !ch.online) continue;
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
        const float card_h = 148.0f;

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
        const float duck_db = (tel.ducking_gain < 0.98f) ? (20.0f * std::log10(std::max(0.05f, tel.ducking_gain)))
                                                         : 0.0f;
        char dtxt[32];
        std::snprintf(dtxt, sizeof(dtxt), tr(state.lang, Str::BeltpackDuckingFmt), duck_db);
        ImGui::SameLine(std::max(260.0f, 16.0f + iw - 125.0f));
        studio_badge(dtxt, dir_spk ? pal.accent_amber_bg : pal.bg_pill_track,
                     dir_spk ? pal.accent_amber : pal.text_muted, fonts);

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        studio_vu_bar_horizontal(tel.listen_muted ? -120.0f : tel.rx_peak_dbfs, iw, 8.0f, pal);
    }
    end_studio_card();
    ImGui::Dummy(ImVec2(0.0f, 14.0f));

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
        if (studio_accent_button("##bp_chime", tr(state.lang, Str::BeltpackCallDirector),
                                 tel.chime_active != 0, pal.accent_amber_bg, pal.accent_amber,
                                 pal.accent_amber, pal, 40.0f, bw)) {
            if (cbs.on_trigger_chime) cbs.on_trigger_chime();
        }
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

        ImGui::Dummy(ImVec2(0.0f, 14.0f));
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

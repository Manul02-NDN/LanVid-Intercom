#include "views/connections_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <imgui.h>

#include "theme/i18n.hpp"
#include "theme/qr_code.hpp"
#include "theme/studio_icons.hpp"
#include "theme/studio_widgets.hpp"

namespace lvi::ui {

namespace {

void draw_station_row(const LviChannelInfo& ch, int row_idx, AppState& state,
                      const StudioPalette& pal, const StudioFonts& fonts,
                      const ConnectionsViewCallbacks& cbs) {
    ImGui::PushID(200 + row_idx);
    const float row_w = ImGui::GetContentRegionAvail().x;
    const float row_h = 62.0f;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + row_w, p0.y + row_h);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    if (ch.online) {
        dl->AddRectFilled(p0, p1, with_alpha(pal.accent_blue_bg, pal.is_dark ? 0.25f : 0.35f), 10.0f);
    }

    const float cy = p0.y + row_h * 0.5f;
    const ImVec2 ic0(p0.x + 12.0f, cy - 16.0f);
    const ImVec2 ic1(ic0.x + 32.0f, ic0.y + 32.0f);
    dl->AddRectFilled(ic0, ic1, to_u32(ch.online ? pal.accent_blue_bg : pal.bg_pill_track), 8.0f);
    draw_icon_camera(dl, ImVec2((ic0.x + ic1.x) * 0.5f, cy), 14.0f,
                     to_u32(ch.online ? pal.accent_blue_text : pal.text_secondary));

    const float tx = ic1.x + 12.0f;
    dl->AddText(ImVec2(tx, p0.y + 11.0f), to_u32(pal.text_primary), ch.label);
    float bx = tx + ImGui::CalcTextSize(ch.label).x + 8.0f;

    const char* tlbl = (ch.tally_state == LVI_TALLY_PROGRAM)
                           ? "PGM"
                           : ((ch.tally_state == LVI_TALLY_PREVIEW) ? "PVW" : "STBY");
    const ImVec4 tbg = (ch.tally_state == LVI_TALLY_PROGRAM)
                           ? pal.accent_red_bg
                           : ((ch.tally_state == LVI_TALLY_PREVIEW) ? pal.accent_green_bg
                                                                    : pal.bg_pill_track);
    const ImVec4 ttc = (ch.tally_state == LVI_TALLY_PROGRAM)
                           ? pal.accent_red
                           : ((ch.tally_state == LVI_TALLY_PREVIEW) ? pal.accent_green_text
                                                                    : pal.text_muted);
    ImGui::SetCursorScreenPos(ImVec2(bx, p0.y + 10.0f));
    studio_badge(tlbl, tbg, ttc, fonts);
    bx += ImGui::GetItemRectSize().x + 6.0f;

    if (ch.online) {
        char bat[24];
        std::snprintf(bat, sizeof(bat), "%u%% · %d°C", unsigned(ch.battery_pct), int(ch.temp_c));
        ImGui::SetCursorScreenPos(ImVec2(bx, p0.y + 10.0f));
        studio_badge(bat, pal.accent_amber_bg, pal.accent_amber, fonts);
    }

    if (fonts.small) ImGui::PushFont(fonts.small);
    dl->AddCircleFilled(ImVec2(tx + 3.5f, p0.y + 41.0f), 3.2f,
                        to_u32(ch.online ? pal.accent_green : pal.text_muted), 10);
    char sub[160];
    std::snprintf(sub, sizeof(sub), "%s · %s · RX %llu / TX %llu pkt",
                  ch.online ? tr(state.lang, Str::BadgeOnline) : tr(state.lang, Str::BadgeOffline),
                  ch.address[0] ? ch.address : "—",
                  static_cast<unsigned long long>(ch.intercom_rx_pkts),
                  static_cast<unsigned long long>(ch.intercom_tx_pkts));
    dl->AddText(ImVec2(tx + 12.0f, p0.y + 34.5f), to_u32(pal.text_muted), sub);
    if (fonts.small) ImGui::PopFont();

    // Right controls: Sync Tag button + Direct Talk toggle
    const float toggle_x = p1.x - 14.0f - 38.0f;
    bool talk_val = (ch.talk_to_op != 0);
    ImGui::SetCursorScreenPos(ImVec2(toggle_x, cy - 10.5f));
    if (studio_toggle("##st_talk_tog", &talk_val, pal)) {
        if (cbs.on_channel_talk_toggle) cbs.on_channel_talk_toggle(ch.slot_index, talk_val);
    }

    const char* sync_lbl = tr(state.lang, Str::BtnSyncBadge);
    const float sw = ImGui::CalcTextSize(sync_lbl).x + 20.0f;
    ImGui::SetCursorScreenPos(ImVec2(toggle_x - sw - 12.0f, cy - 13.0f));
    if (studio_secondary_button("##st_sync_btn", sync_lbl, pal, 26.0f, sw)) {
        if (cbs.on_sync_badge) cbs.on_sync_badge(ch.slot_index);
    }

    dl->AddLine(ImVec2(p0.x + 12.0f, p1.y - 1.0f), ImVec2(p1.x - 12.0f, p1.y - 1.0f),
                to_u32(pal.border_subtle), 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p1.y));
    ImGui::Dummy(ImVec2(row_w, 2.0f));
    ImGui::PopID();
}

void draw_desk_row(const LviDiscoveredDesk& d, int row_idx, AppState& state,
                   const StudioPalette& pal, const StudioFonts& fonts,
                   const ConnectionsViewCallbacks& cbs) {
    ImGui::PushID(400 + row_idx);
    const float row_w = ImGui::GetContentRegionAvail().x;
    const float row_h = 62.0f;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + row_w, p0.y + row_h);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const bool is_cur = (state.config.role == LVI_ROLE_BELTPACK) &&
                        (std::strcmp(state.config.studio_ip, d.ip) == 0) &&
                        (state.config.studio_port == d.port);
    if (is_cur) {
        dl->AddRectFilled(p0, p1, with_alpha(pal.accent_blue_bg, pal.is_dark ? 0.35f : 0.45f), 10.0f);
        dl->AddRect(p0, p1, with_alpha(pal.accent_blue, 0.55f), 10.0f);
    }

    const float cy = p0.y + row_h * 0.5f;
    const ImVec2 ic0(p0.x + 12.0f, cy - 16.0f);
    const ImVec2 ic1(ic0.x + 32.0f, ic0.y + 32.0f);
    dl->AddRectFilled(ic0, ic1, to_u32(is_cur ? pal.accent_blue_bg : pal.bg_pill_track), 8.0f);
    draw_icon_headset(dl, ImVec2((ic0.x + ic1.x) * 0.5f, cy), 14.0f,
                      to_u32(is_cur ? pal.accent_blue_text : pal.text_secondary));

    const float tx = ic1.x + 12.0f;
    const char* dname = d.name[0] ? d.name : d.ip;
    dl->AddText(ImVec2(tx, p0.y + 11.0f), to_u32(pal.text_primary), dname);
    float bx = tx + ImGui::CalcTextSize(dname).x + 8.0f;
    ImGui::SetCursorScreenPos(ImVec2(bx, p0.y + 10.0f));
    const bool is_ic = (std::strcmp(d.role, "intercom") == 0);
    studio_badge(is_ic ? "INTERCOM" : "STUDIO", is_ic ? pal.accent_blue_bg : pal.accent_purple_bg,
                 is_ic ? pal.accent_blue_text : pal.accent_purple, fonts);

    if (fonts.small) ImGui::PushFont(fonts.small);
    dl->AddCircleFilled(ImVec2(tx + 3.5f, p0.y + 41.0f), 3.2f, to_u32(pal.accent_green), 10);
    char sub[128];
    std::snprintf(sub, sizeof(sub), "%s:%u · %s · %u ms", d.ip, unsigned(d.port),
                  d.os[0] ? d.os : "LAN", unsigned(d.rtt_ms));
    dl->AddText(ImVec2(tx + 12.0f, p0.y + 34.5f), to_u32(pal.text_muted), sub);
    if (fonts.small) ImGui::PopFont();

    const char* act_lbl = is_cur ? tr(state.lang, Str::BtnConnectedAction)
                                 : tr(state.lang, Str::BtnConnectAction);
    char act_txt[64];
    std::snprintf(act_txt, sizeof(act_txt), "%s \xE2\x86\x92", act_lbl);
    const float aw = ImGui::CalcTextSize(act_txt).x + 22.0f;
    ImGui::SetCursorScreenPos(ImVec2(p1.x - aw - 12.0f, cy - 14.0f));
    if (studio_secondary_button("##desk_conn_btn", act_txt, pal, 28.0f, aw, is_cur)) {
        if (cbs.on_connect_beltpack) {
            cbs.on_connect_beltpack(d.ip, d.port, uint32_t(state.edit_station_id),
                                    state.edit_station_label);
        }
    }

    dl->AddLine(ImVec2(p0.x + 12.0f, p1.y - 1.0f), ImVec2(p1.x - 12.0f, p1.y - 1.0f),
                to_u32(pal.border_subtle), 1.0f);
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p1.y));
    ImGui::Dummy(ImVec2(row_w, 2.0f));
    ImGui::PopID();
}

}  // namespace

void render_connections_view(AppState& state, const StudioPalette& pal, const StudioFonts& fonts,
                             const ConnectionsViewCallbacks& cbs) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("##connections_scroll", ImGui::GetContentRegionAvail(), false);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    const float full_w = ImGui::GetContentRegionAvail().x;
    const float content_w = std::min(1260.0f, std::max(640.0f, full_w - 56.0f));
    const float margin_x = std::max(20.0f, (full_w - content_w) * 0.5f);

    ImGui::SetCursorPos(ImVec2(margin_x, 22.0f));
    ImGui::BeginGroup();

    // ---- Role-Aware Header & Top-Right Action Buttons ----
    const bool is_director = (state.config.role == LVI_ROLE_DIRECTOR);
    const std::string lan_ip = state.local_lan_ip.empty() ? "127.0.0.1" : state.local_lan_ip;
    const uint16_t live_port =
        state.telemetry.bound_port ? state.telemetry.bound_port : state.config.intercom_port;

    const ImVec2 hdr_start = ImGui::GetCursorScreenPos();
    if (fonts.title) ImGui::PushFont(fonts.title);
    ImGui::TextColored(pal.text_primary, "%s",
                       tr(state.lang, is_director ? Str::ConnDirectorTitle : Str::ConnBeltpackTitle));
    if (fonts.title) ImGui::PopFont();

    char subtitle[192];
    if (is_director) {
        std::snprintf(subtitle, sizeof(subtitle), tr(state.lang, Str::ConnDirectorSubFmt),
                      unsigned(state.telemetry.online_count), lan_ip.c_str(), unsigned(live_port));
    } else {
        std::snprintf(subtitle, sizeof(subtitle), tr(state.lang, Str::ConnBeltpackSubFmt),
                      unsigned(state.config.station_id), state.config.station_label,
                      state.config.studio_ip, unsigned(state.config.studio_port));
    }
    ImGui::TextColored(pal.text_muted, "%s", subtitle);

    if (is_director) {
        const char* copy_lbl = tr(state.lang, Str::BtnCopyIpPort);
        const char* qr_lbl = tr(state.lang, Str::BtnQrPair);
        const float copy_w = ImGui::CalcTextSize(copy_lbl).x + 24.0f;
        const float qr_w = ImGui::CalcTextSize(qr_lbl).x + 26.0f;
        const float right_total = copy_w + 8.0f + qr_w;
        ImGui::SetCursorScreenPos(ImVec2(hdr_start.x + content_w - right_total, hdr_start.y + 8.0f));
        if (studio_secondary_button("##conn_copy_ip_top", copy_lbl, pal, 32.0f, copy_w)) {
            if (cbs.on_copy_ip_port) cbs.on_copy_ip_port();
        }
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_primary_button("##conn_qr_btn", qr_lbl, pal, 32.0f, qr_w)) {
            state.show_qr_modal = true;
        }
    } else {
        const char* scan_lbl = tr(state.lang, Str::BtnRefreshScan);
        const char* dir_lbl = tr(state.lang, Str::BtnSwitchToDirector);
        const float scan_w = ImGui::CalcTextSize(scan_lbl).x + 24.0f;
        const float dir_w = ImGui::CalcTextSize(dir_lbl).x + 24.0f;
        const float right_total = scan_w + 8.0f + dir_w;
        ImGui::SetCursorScreenPos(ImVec2(hdr_start.x + content_w - right_total, hdr_start.y + 8.0f));
        if (studio_primary_button("##conn_scan_btn", scan_lbl, pal, 32.0f, scan_w)) {
            if (cbs.on_scan_lan) cbs.on_scan_lan();
        }
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_secondary_button("##conn_to_dir_btn", dir_lbl, pal, 32.0f, dir_w)) {
            if (cbs.on_switch_role) cbs.on_switch_role(LVI_ROLE_DIRECTOR);
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(hdr_start.x, hdr_start.y + 66.0f));

    // ---- Two-Column Role-Specific Layout ----
    const float col_gap = 18.0f;
    const float left_w = std::floor((content_w - col_gap) * (is_director ? 0.52f : 0.56f));
    const float right_w = content_w - col_gap - left_w;
    const ImVec2 cols_top = ImGui::GetCursorScreenPos();

    if (is_director) {
        // ============================================================
        // DIRECTOR MODE: Left = Connected Devices | Right = Desk Address, QR & 3-Step Multi-Device Guide
        // ============================================================
        ImGui::BeginGroup();
        if (fonts.small) ImGui::PushFont(fonts.small);
        char st_hdr[96];
        std::snprintf(st_hdr, sizeof(st_hdr), "%s (%u / %d)",
                      tr(state.lang, Str::ColConnectedStations),
                      unsigned(state.telemetry.online_count), LVI_MAX_CHANNELS);
        ImGui::TextColored(pal.text_secondary, "%s", st_hdr);
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));

        if (begin_studio_card("##stations_list_card", ImVec2(left_w, 0.0f), pal, 16.0f, 14.0f, true)) {
            char proto_lbl[64];
            std::snprintf(proto_lbl, sizeof(proto_lbl), "Intercom UDP :%u", unsigned(live_port));
            studio_badge(proto_lbl, pal.accent_green_bg, pal.accent_green_text, fonts);
            ImGui::SameLine(0.0f, 6.0f);
            studio_badge("LAN :5025 + mDNS",
                         (state.config.enable_discovery || state.config.enable_mdns)
                             ? pal.accent_blue_bg
                             : pal.bg_pill_track,
                         (state.config.enable_discovery || state.config.enable_mdns)
                             ? pal.accent_blue_text
                             : pal.text_muted,
                         fonts);
            ImGui::Dummy(ImVec2(0.0f, 8.0f));

            std::vector<const LviChannelInfo*> active_st;
            for (const auto& ch : state.channels) {
                if (ch.online || ch.intercom_rx_pkts > 0 || ch.tally_tx_count > 0) {
                    active_st.push_back(&ch);
                }
            }

            if (active_st.empty()) {
                ImGui::Dummy(ImVec2(0.0f, 16.0f));
                char wait_txt[256];
                std::snprintf(wait_txt, sizeof(wait_txt), tr(state.lang, Str::DirectorWaitingFmt),
                              lan_ip.c_str(), unsigned(live_port));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left_w - 40.0f);
                ImGui::TextColored(pal.text_secondary, "%s", wait_txt);
                ImGui::PopTextWrapPos();
                ImGui::Dummy(ImVec2(0.0f, 18.0f));
            } else {
                int idx = 0;
                for (const LviChannelInfo* cp : active_st) {
                    draw_station_row(*cp, idx++, state, pal, fonts, cbs);
                }
            }
        }
        end_studio_card();
        ImGui::EndGroup();

        // RIGHT COLUMN: Prominent IP:Port Address + QR + 3-Step Multi-Device Guide
        ImGui::SetCursorScreenPos(ImVec2(cols_top.x + left_w + col_gap, cols_top.y));
        ImGui::BeginGroup();
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ColPairingCard));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));

        if (begin_studio_card("##pair_desk_card", ImVec2(right_w, 0.0f), pal, 18.0f, 14.0f, true)) {
            const float inner_w = ImGui::GetContentRegionAvail().x;
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // 1. Prominent Address Box (clear IP : Port at a glance!)
            const ImVec2 ab0 = ImGui::GetCursorScreenPos();
            const float ab_h = 64.0f;
            const ImVec2 ab1(ab0.x + inner_w, ab0.y + ab_h);
            dl->AddRectFilled(ab0, ab1, to_u32(pal.bg_inset), 11.0f);
            dl->AddRect(ab0, ab1, to_u32(pal.accent_blue), 11.0f);

            if (fonts.small) ImGui::PushFont(fonts.small);
            dl->AddCircleFilled(ImVec2(ab0.x + 16.0f, ab0.y + 18.0f), 3.6f, to_u32(pal.accent_green), 10);
            dl->AddText(ImVec2(ab0.x + 26.0f, ab0.y + 11.0f), to_u32(pal.text_muted),
                        tr(state.lang, Str::DirectorAddressCaption));
            if (fonts.small) ImGui::PopFont();

            char addr_big[96];
            std::snprintf(addr_big, sizeof(addr_big), "%s : %u", lan_ip.c_str(), unsigned(live_port));
            if (fonts.medium) ImGui::PushFont(fonts.medium);
            dl->AddText(ImVec2(ab0.x + 14.0f, ab0.y + 33.0f), to_u32(pal.text_primary), addr_big);
            if (fonts.medium) ImGui::PopFont();

            const char* cp_lbl = tr(state.lang, Str::BtnCopyIpPort);
            const float cp_w = ImGui::CalcTextSize(cp_lbl).x + 20.0f;
            ImGui::SetCursorScreenPos(ImVec2(ab1.x - cp_w - 12.0f, ab0.y + (ab_h - 30.0f) * 0.5f));
            if (studio_secondary_button("##copy_ip_port_box", cp_lbl, pal, 30.0f, cp_w, true)) {
                if (cbs.on_copy_ip_port) cbs.on_copy_ip_port();
            }
            ImGui::SetCursorScreenPos(ab0);
            ImGui::Dummy(ImVec2(inner_w, ab_h + 10.0f));

            // 2. Centered QR Code + Copy URI
            const float qr_px = 136.0f;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (inner_w - qr_px) * 0.5f));
            draw_qr_box(state.qr_uri, qr_px);
            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            if (studio_secondary_button("##copy_uri_btn", tr(state.lang, Str::ConnectCopyAddress), pal,
                                        28.0f, inner_w)) {
                if (cbs.on_copy_address) cbs.on_copy_address();
            }

            ImGui::Dummy(ImVec2(0.0f, 12.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0.0f, 10.0f));

            // 3. Crystal-clear 3-Step Multi-Device Guide
            ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::GuideTitle));
            ImGui::Dummy(ImVec2(0.0f, 6.0f));

            auto draw_step = [&](const char* num, const ImVec4& bg, const ImVec4& fg,
                                 const char* title, const char* body) {
                const ImVec2 sp = ImGui::GetCursorScreenPos();
                dl->AddRectFilled(sp, ImVec2(sp.x + 22.0f, sp.y + 22.0f), to_u32(bg), 6.0f);
                if (fonts.small) ImGui::PushFont(fonts.small);
                const ImVec2 nsz = ImGui::CalcTextSize(num);
                dl->AddText(ImVec2(sp.x + (22.0f - nsz.x) * 0.5f, sp.y + (22.0f - nsz.y) * 0.5f),
                            to_u32(fg), num);
                if (fonts.small) ImGui::PopFont();

                ImGui::SetCursorScreenPos(ImVec2(sp.x + 30.0f, sp.y));
                ImGui::BeginGroup();
                ImGui::TextColored(pal.text_primary, "%s", title);
                if (fonts.small) ImGui::PushFont(fonts.small);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(120.0f, inner_w - 34.0f));
                ImGui::TextColored(pal.text_muted, "%s", body);
                ImGui::PopTextWrapPos();
                if (fonts.small) ImGui::PopFont();
                ImGui::EndGroup();
                ImGui::Dummy(ImVec2(0.0f, 6.0f));
            };

            const char* desk_nm = state.config.desk_name[0] ? state.config.desk_name : "LanVid Intercom";
            char s1[256], s2[256];
            std::snprintf(s1, sizeof(s1), tr(state.lang, Str::GuideStepPhoneFmt), desk_nm,
                          lan_ip.c_str(), unsigned(live_port));
            std::snprintf(s2, sizeof(s2), tr(state.lang, Str::GuideStepPcFmt), lan_ip.c_str(),
                          unsigned(live_port));

            draw_step("1", pal.accent_green_bg, pal.accent_green_text,
                      tr(state.lang, Str::GuideStepPhoneTitle), s1);
            draw_step("2", pal.accent_blue_bg, pal.accent_blue_text,
                      tr(state.lang, Str::GuideStepPcTitle), s2);
            draw_step("3", pal.accent_purple_bg, pal.accent_purple,
                      tr(state.lang, Str::GuideStepMultiTitle), tr(state.lang, Str::GuideStepMultiDesc));

            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0.0f, 8.0f));

            // Subtle role-switch footer (no accidental Beltpack connect form inside Director mode!)
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner_w);
            ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::DirectorBeltpackFooterHint));
            ImGui::PopTextWrapPos();
            if (fonts.small) ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            if (studio_secondary_button("##switch_to_bp_btn", tr(state.lang, Str::BtnSwitchToBeltpack),
                                        pal, 28.0f, inner_w)) {
                if (cbs.on_switch_role) cbs.on_switch_role(LVI_ROLE_BELTPACK);
            }
        }
        end_studio_card();
        ImGui::EndGroup();
    } else {
        // ============================================================
        // BELTPACK MODE: Left = Discovered Director Desks | Right = Manual IP Connect
        // ============================================================
        ImGui::BeginGroup();
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ColDiscoveredDesks));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));

        if (begin_studio_card("##desks_list_card", ImVec2(left_w, 0.0f), pal, 16.0f, 14.0f, true)) {
            if (state.discovered_desks.empty()) {
                ImGui::Dummy(ImVec2(0.0f, 12.0f));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left_w - 40.0f);
                ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::EmptyDesksHint));
                ImGui::PopTextWrapPos();
                ImGui::Dummy(ImVec2(0.0f, 14.0f));
            } else {
                int idx = 0;
                for (const auto& d : state.discovered_desks) {
                    draw_desk_row(d, idx++, state, pal, fonts, cbs);
                }
            }
        }
        end_studio_card();
        ImGui::EndGroup();

        // RIGHT COLUMN: Manual Connect to Director Desk
        ImGui::SetCursorScreenPos(ImVec2(cols_top.x + left_w + col_gap, cols_top.y));
        ImGui::BeginGroup();
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ManualConnectTitle));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));

        if (begin_studio_card("##bp_manual_card", ImVec2(right_w, 0.0f), pal, 18.0f, 14.0f, true)) {
            const float inner_w = ImGui::GetContentRegionAvail().x;
            if (fonts.small) ImGui::PushFont(fonts.small);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner_w);
            ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::ManualConnectSubtitle));
            ImGui::PopTextWrapPos();
            if (fonts.small) ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 10.0f));

            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStudioIp));
            ImGui::SetNextItemWidth(inner_w);
            ImGui::InputTextWithHint("##bp_ip_in", "192.168.1.24", state.edit_studio_ip,
                                     sizeof(state.edit_studio_ip));
            ImGui::Dummy(ImVec2(0.0f, 6.0f));

            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStudioPort));
            ImGui::SetNextItemWidth(120.0f);
            ImGui::InputInt("##bp_port_in", &state.edit_studio_port, 0, 0);
            state.edit_studio_port = std::clamp(state.edit_studio_port, 1024, 65535);
            ImGui::Dummy(ImVec2(0.0f, 6.0f));

            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStationName));
            ImGui::SetNextItemWidth(inner_w);
            ImGui::InputTextWithHint("##bp_lbl_in", "OP 1", state.edit_station_label,
                                     sizeof(state.edit_station_label));
            ImGui::Dummy(ImVec2(0.0f, 6.0f));

            ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStationId));
            ImGui::SetNextItemWidth(120.0f);
            ImGui::InputInt("##bp_id_in", &state.edit_station_id, 1, 1);
            state.edit_station_id = std::clamp(state.edit_station_id, 1, LVI_MAX_CHANNELS);

            ImGui::Dummy(ImVec2(0.0f, 12.0f));
            if (studio_primary_button("##bp_connect_now", tr(state.lang, Str::BtnConnectNow), pal,
                                      34.0f, inner_w)) {
                if (cbs.on_connect_beltpack) {
                    cbs.on_connect_beltpack(state.edit_studio_ip, uint16_t(state.edit_studio_port),
                                            uint32_t(state.edit_station_id),
                                            state.edit_station_label);
                }
            }
        }
        end_studio_card();
        ImGui::EndGroup();
    }

    ImGui::Dummy(ImVec2(0.0f, 24.0f));
    ImGui::EndGroup();

    // ---- Modal: Manual Connect ----
    if (state.show_manual_connect_modal) {
        ImGui::OpenPopup("##modal_manual_bp");
        state.show_manual_connect_modal = false;
    }
    ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
    if (ImGui::BeginPopupModal("##modal_manual_bp", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (fonts.medium) ImGui::PushFont(fonts.medium);
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::ManualConnectTitle));
        if (fonts.medium) ImGui::PopFont();
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextWrapped("%s", tr(state.lang, Str::ManualConnectSubtitle));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStudioIp));
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##m_ip", state.edit_studio_ip, sizeof(state.edit_studio_ip));

        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStudioPort));
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputInt("##m_port", &state.edit_studio_port, 0, 0);
        state.edit_studio_port = std::clamp(state.edit_studio_port, 1024, 65535);

        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStationId));
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputInt("##m_sid", &state.edit_station_id, 1, 1);
        state.edit_station_id = std::clamp(state.edit_station_id, 1, LVI_MAX_CHANNELS);

        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::LabelStationName));
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##m_slbl", state.edit_station_label, sizeof(state.edit_station_label));

        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        if (studio_primary_button("##m_ok", tr(state.lang, Str::BtnConnectNow), pal, 32.0f, 170.0f)) {
            if (cbs.on_connect_beltpack) {
                cbs.on_connect_beltpack(state.edit_studio_ip, uint16_t(state.edit_studio_port),
                                        uint32_t(state.edit_station_id), state.edit_station_label);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_secondary_button("##m_cancel", tr(state.lang, Str::BtnCancel), pal, 32.0f, 96.0f)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();

    // ---- Modal: Large QR Pairing ----
    if (state.show_qr_modal) {
        ImGui::OpenPopup("##modal_qr_intercom");
        state.show_qr_modal = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
    if (ImGui::BeginPopupModal("##modal_qr_intercom", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (fonts.medium) ImGui::PushFont(fonts.medium);
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::ModalQrTitle));
        if (fonts.medium) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 30.0f);
        draw_qr_box(state.qr_uri, 220.0f);
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_muted, "%s", state.qr_uri.c_str());
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 12.0f));
        if (studio_primary_button("##qr_copy_m", tr(state.lang, Str::ConnectCopyAddress), pal, 30.0f,
                                  160.0f)) {
            if (cbs.on_copy_address) cbs.on_copy_address();
        }
        ImGui::SameLine(0.0f, 8.0f);
        if (studio_secondary_button("##qr_close_m", tr(state.lang, Str::BtnCancel), pal, 30.0f, 96.0f)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();

    ImGui::EndChild();
}

}  // namespace lvi::ui

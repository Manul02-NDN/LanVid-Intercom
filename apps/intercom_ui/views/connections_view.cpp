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

    // ---- Header & Top-Right Action Buttons (matching LanVid Monitor Sources view) ----
    const ImVec2 hdr_start = ImGui::GetCursorScreenPos();
    if (fonts.title) ImGui::PushFont(fonts.title);
    ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::ConnPageTitle));
    if (fonts.title) ImGui::PopFont();

    char subtitle[160];
    if (state.config.role == LVI_ROLE_DIRECTOR) {
        std::snprintf(subtitle, sizeof(subtitle), tr(state.lang, Str::ConnPageSubtitleDirectorFmt),
                      unsigned(state.telemetry.online_count),
                      unsigned(state.telemetry.bound_port));
    } else {
        std::snprintf(subtitle, sizeof(subtitle), tr(state.lang, Str::ConnPageSubtitleBeltpackFmt),
                      state.config.studio_ip, unsigned(state.config.studio_port));
    }
    ImGui::TextColored(pal.text_muted, "%s", subtitle);

    const char* qr_lbl = tr(state.lang, Str::BtnQrPair);
    const char* ip_lbl = tr(state.lang, Str::BtnConnectByIp);
    const char* scan_lbl = tr(state.lang, Str::BtnRefreshScan);
    const float qr_w = ImGui::CalcTextSize(qr_lbl).x + 26.0f;
    const float ip_w = ImGui::CalcTextSize(ip_lbl).x + 24.0f;
    const float scan_w = ImGui::CalcTextSize(scan_lbl).x + 24.0f;
    const float right_total = scan_w + 8.0f + ip_w + 8.0f + qr_w;
    ImGui::SetCursorScreenPos(ImVec2(hdr_start.x + content_w - right_total, hdr_start.y + 8.0f));

    if (studio_secondary_button("##conn_scan_btn", scan_lbl, pal, 32.0f, scan_w)) {
        if (cbs.on_scan_lan) cbs.on_scan_lan();
    }
    ImGui::SameLine(0.0f, 8.0f);
    if (studio_secondary_button("##conn_ip_btn", ip_lbl, pal, 32.0f, ip_w)) {
        state.show_manual_connect_modal = true;
    }
    ImGui::SameLine(0.0f, 8.0f);
    if (studio_primary_button("##conn_qr_btn", qr_lbl, pal, 32.0f, qr_w)) {
        state.show_qr_modal = true;
    }

    ImGui::SetCursorScreenPos(ImVec2(hdr_start.x, hdr_start.y + 66.0f));

    // ---- Two-Column Layout (Left 58%: Stations & Desks, Right 42%: QR & Manual Pairing) ----
    const float col_gap = 18.0f;
    const float left_w = std::floor((content_w - col_gap) * 0.58f);
    const float right_w = content_w - col_gap - left_w;
    const ImVec2 cols_top = ImGui::GetCursorScreenPos();

    // LEFT COLUMN
    ImGui::BeginGroup();
    if (state.config.role == LVI_ROLE_DIRECTOR) {
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ColConnectedStations));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));

        if (begin_studio_card("##stations_list_card", ImVec2(left_w, 0.0f), pal, 16.0f, 14.0f, true)) {
            char proto_lbl[64];
            std::snprintf(proto_lbl, sizeof(proto_lbl), "LanVid LVSP v1 · Intercom :%u",
                          unsigned(state.telemetry.bound_port));
            studio_badge(proto_lbl, pal.accent_blue_bg, pal.accent_blue_text, fonts);
            ImGui::Dummy(ImVec2(0.0f, 8.0f));

            std::vector<const LviChannelInfo*> active_st;
            for (const auto& ch : state.channels) {
                if (ch.online || ch.intercom_rx_pkts > 0 || ch.tally_tx_count > 0) {
                    active_st.push_back(&ch);
                }
            }

            if (active_st.empty()) {
                ImGui::Dummy(ImVec2(0.0f, 12.0f));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left_w - 40.0f);
                ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::EmptyStationsHint));
                ImGui::PopTextWrapPos();
                ImGui::Dummy(ImVec2(0.0f, 14.0f));
            } else {
                int idx = 0;
                for (const LviChannelInfo* cp : active_st) {
                    draw_station_row(*cp, idx++, state, pal, fonts, cbs);
                }
            }
        }
        end_studio_card();
        ImGui::Dummy(ImVec2(0.0f, 16.0f));
    }

    // Discovered LAN Desks card (always visible so users can jump into Beltpack mode in 1 click)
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

    // RIGHT COLUMN: Pairing QR Card + Manual Beltpack Connect
    ImGui::SetCursorScreenPos(ImVec2(cols_top.x + left_w + col_gap, cols_top.y));
    ImGui::BeginGroup();
    if (fonts.small) ImGui::PushFont(fonts.small);
    ImGui::TextColored(pal.text_secondary, "%s", tr(state.lang, Str::ColPairingCard));
    if (fonts.small) ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f));

    if (begin_studio_card("##pair_desk_card", ImVec2(right_w, 0.0f), pal, 18.0f, 14.0f, true)) {
        const float inner_w = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 hp = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(hp, ImVec2(hp.x + 34.0f, hp.y + 34.0f), to_u32(pal.accent_blue_bg), 9.0f);
        draw_icon_headset(dl, ImVec2(hp.x + 17.0f, hp.y + 17.0f), 15.0f,
                          to_u32(pal.accent_blue_text));
        dl->AddText(ImVec2(hp.x + 46.0f, hp.y + 1.0f), to_u32(pal.text_primary),
                    state.config.desk_name[0] ? state.config.desk_name : "LanVid Intercom");
        if (fonts.small) ImGui::PushFont(fonts.small);
        char ep[96];
        std::snprintf(ep, sizeof(ep), "Intercom UDP :%u · Discovery :%u",
                      unsigned(state.telemetry.bound_port), unsigned(state.config.discovery_port));
        dl->AddCircleFilled(ImVec2(hp.x + 50.0f, hp.y + 25.0f), 3.2f, to_u32(pal.accent_green), 10);
        dl->AddText(ImVec2(hp.x + 58.0f, hp.y + 18.5f), to_u32(pal.text_muted), ep);
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(inner_w, 42.0f));

        const float qr_px = 152.0f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (inner_w - qr_px) * 0.5f));
        draw_qr_box(state.qr_uri, qr_px);
        ImGui::Dummy(ImVec2(0.0f, 6.0f));

        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner_w);
        ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::ConnectQrHint));
        ImGui::PopTextWrapPos();
        if (fonts.small) ImGui::PopFont();

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        if (studio_secondary_button("##copy_uri_btn", tr(state.lang, Str::ConnectCopyAddress), pal,
                                    30.0f, inner_w)) {
            if (cbs.on_copy_address) cbs.on_copy_address();
        }

        ImGui::Dummy(ImVec2(0.0f, 14.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::ConnectDiscoveryServices));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 4.0f));

        studio_badge("UDP :5025",
                     state.config.enable_discovery ? pal.accent_green_bg : pal.bg_pill_track,
                     state.config.enable_discovery ? pal.accent_green_text : pal.text_muted, fonts);
        ImGui::SameLine(0.0f, 6.0f);
        studio_badge("UDP :5023",
                     state.config.enable_video_discovery ? pal.accent_green_bg : pal.bg_pill_track,
                     state.config.enable_video_discovery ? pal.accent_green_text : pal.text_muted,
                     fonts);
        ImGui::SameLine(0.0f, 6.0f);
        studio_badge("mDNS _lanvid._udp",
                     state.config.enable_mdns ? pal.accent_blue_bg : pal.bg_pill_track,
                     state.config.enable_mdns ? pal.accent_blue_text : pal.text_muted, fonts);

        ImGui::Dummy(ImVec2(0.0f, 14.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        // Quick Beltpack Direct Connect form
        ImGui::TextColored(pal.text_primary, "%s", tr(state.lang, Str::ManualConnectTitle));
        if (fonts.small) ImGui::PushFont(fonts.small);
        ImGui::TextColored(pal.text_muted, "%s", tr(state.lang, Str::ManualConnectSubtitle));
        if (fonts.small) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 6.0f));

        ImGui::SetNextItemWidth(std::max(120.0f, inner_w - 94.0f));
        ImGui::InputTextWithHint("##bp_ip_in", "192.168.1.24", state.edit_studio_ip,
                                 sizeof(state.edit_studio_ip));
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::SetNextItemWidth(88.0f);
        ImGui::InputInt("##bp_port_in", &state.edit_studio_port, 0, 0);
        state.edit_studio_port = std::clamp(state.edit_studio_port, 1024, 65535);

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        ImGui::SetNextItemWidth(116.0f);
        ImGui::InputInt("##bp_id_in", &state.edit_station_id, 1, 1);
        state.edit_station_id = std::clamp(state.edit_station_id, 1, LVI_MAX_CHANNELS);
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::SetNextItemWidth(std::max(100.0f, inner_w - 122.0f));
        ImGui::InputTextWithHint("##bp_lbl_in", "OP 1", state.edit_station_label,
                                 sizeof(state.edit_station_label));

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        if (studio_primary_button("##bp_connect_now", tr(state.lang, Str::BtnConnectNow), pal, 32.0f,
                                  inner_w)) {
            if (cbs.on_connect_beltpack) {
                cbs.on_connect_beltpack(state.edit_studio_ip, uint16_t(state.edit_studio_port),
                                        uint32_t(state.edit_station_id), state.edit_station_label);
            }
        }
    }
    end_studio_card();
    ImGui::EndGroup();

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

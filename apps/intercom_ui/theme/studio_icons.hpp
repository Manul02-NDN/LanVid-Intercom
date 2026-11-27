#pragma once

#include <imgui.h>

namespace lvi::ui {

void draw_logo_mark(ImDrawList* dl, ImVec2 center, float radius, ImU32 circle_col, ImU32 wave_col);
void draw_icon_headset(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_mic(ImDrawList* dl, ImVec2 center, float size, ImU32 col, bool muted);
void draw_icon_speaker(ImDrawList* dl, ImVec2 center, float size, ImU32 col, bool muted);
void draw_icon_devices(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_telemetry(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_bell(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_refresh(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_theme(ImDrawList* dl, ImVec2 center, float size, ImU32 col, bool dark_mode);
void draw_icon_more(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_shield(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_clock(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_camera(ImDrawList* dl, ImVec2 center, float size, ImU32 col);
void draw_icon_pencil(ImDrawList* dl, ImVec2 center, float size, ImU32 col);

}  // namespace lvi::ui

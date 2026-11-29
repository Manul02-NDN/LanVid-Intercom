#pragma once

#include <imgui.h>

#include "app/app_state.hpp"
#include "theme/studio_theme.hpp"

namespace lvi::ui {

bool begin_studio_card(const char* id, ImVec2 size, const StudioPalette& pal, float padding = 16.0f,
                       float rounding = 14.0f, bool auto_resize_y = false,
                       const ImVec4* border_override = nullptr);
void end_studio_card();

bool studio_toggle(const char* id, bool* value, const StudioPalette& pal);

bool studio_segmented(const char* id, const char* const* labels, int count, int* current,
                      const StudioPalette& pal, float height = 30.0f);

void studio_badge(const char* text, const ImVec4& bg_col, const ImVec4& text_col,
                  const StudioFonts& fonts, const ImVec4* border_col = nullptr);

bool studio_preset_chip(const char* id, const char* label, bool selected, const StudioPalette& pal,
                        const StudioFonts& fonts);

bool studio_primary_button(const char* id, const char* label, const StudioPalette& pal,
                           float height = 32.0f, float min_width = 0.0f);

bool studio_secondary_button(const char* id, const char* label, const StudioPalette& pal,
                             float height = 30.0f, float min_width = 0.0f, bool active = false);

// High-visibility broadcast console button (PTT red, All Call amber, Talk blue, Tally green/red)
bool studio_accent_button(const char* id, const char* label, bool active, const ImVec4& active_bg,
                          const ImVec4& active_border, const ImVec4& active_text,
                          const StudioPalette& pal, float height = 36.0f, float width = 0.0f,
                          bool* out_is_held = nullptr);

bool studio_slider_int(const char* id, int* value, int min_v, int max_v, const StudioPalette& pal,
                       float width);

bool studio_slider_float(const char* id, float* value, float min_v, float max_v,
                         const StudioPalette& pal, float width,
                         const ImVec4* fill_color_override = nullptr, bool dimmed = false);

void studio_kpi_card(const char* id, float width, float height, const char* title,
                     const char* right_badge, const char* big_value, const char* unit,
                     const char* subtitle, float bar_progress_01, const ImVec4& bar_color,
                     const StudioPalette& pal, const StudioFonts& fonts,
                     bool badge_is_pill = false, bool* out_badge_clicked = nullptr,
                     bool badge_active = false);

void studio_intercom_chart_card(const char* id, float width, float height,
                                const TelemetryHistory& history, const LviTelemetry& tel,
                                const LviConfig& cfg, UiLang lang, const StudioPalette& pal,
                                const StudioFonts& fonts);

bool studio_audio_fader_vertical(const char* id, const char* title, float peak_dbfs, float* gain,
                                 float max_gain, bool* muted, const StudioPalette& pal,
                                 const StudioFonts& fonts);

void studio_vu_bar_horizontal(float peak_dbfs, float width, float height, const StudioPalette& pal,
                              const ImVec4* active_col = nullptr);

}  // namespace lvi::ui

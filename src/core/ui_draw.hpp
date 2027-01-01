#pragma once

#include "app.hpp"
#include "canvas.hpp"

#include <vector>

namespace piko {

struct DrawMetrics {
    float chat_max_scroll = 0.0f;
    float mail_max_scroll = 0.0f;
    float home_looks_max_scroll = 0.0f;
    float spotlight_max_scroll = 0.0f;
    bool has_dock_pill = false;
    float dock_pill_x = 0.0f;
    float dock_pill_w = 0.0f;
};

struct SpotlightBubbleGeom {
    float dx = 0.0f; // left edge relative to horizontal window center (view_w * 0.5f)
    float dy = 0.0f; // top edge relative to pill top (py)
    float w = 0.0f;
    float h = 0.0f;
    float r = 26.0f;
    float alpha = 1.0f;
    bool visible = false;
};

struct ShellVisuals {
    IslandMode mode = IslandMode::Idle;
    ExpandedTab active_tab = ExpandedTab::Home;
    float pill_w = 86.0f;
    float pill_h = 26.0f;
    float pill_r = 13.0f;
    float tl = 13.0f;
    float tr = 13.0f;
    float br = 13.0f;
    float bl = 13.0f;
    float target_w = 86.0f;
    float target_h = 26.0f;
    float expanded_w = 700.0f;
    float expanded_h = 248.0f;
    float idle_w = 86.0f;
    float idle_h = 26.0f;
    bool split_music_bubble = false;
    float split_main_x = 0.0f;
    float split_main_w = 86.0f;
    float split_gap = 8.0f;
    float split_music_x = 0.0f;
    float split_bubble_d = 26.0f;
    bool hw_pill_visible = false;
    float hw_pill_x = 0.0f;
    float hw_pill_w = 0.0f;
    bool spot_btn_visible = false;
    float spot_btn_x = 0.0f;
    float spot_btn_d = 26.0f;
    bool spotlight_compact_circles = false;
    float spotlight_bar_w = 440.0f;
    float spotlight_circle_d = 52.0f;
    float spotlight_circle_gap = 8.0f;
    float spotlight_bar_gap = 10.0f;
    SpotlightBubbleGeom spotlight_bubbles[5];
    float window_alpha = 1.0f;
    float window_scale_x = 1.0f;
    float window_scale_y = 1.0f;
    float window_y_nudge = 0.0f;
    float spotlight_panel_fade = 1.0f;
    float env_w = 86.0f;
    float env_h = 26.0f;
    float top_off = 6.0f;
    float shadow_pad = 28.0f;
    float content_fade = 0.0f;
    float eye_fade = 1.0f;
    Color border_col {};
    Color glow_col {};
    Color accent_col {};
    Color shell_top = Color::rgba(28, 28, 30, 0.72f);
    Color shell_bot = Color::rgba(10, 10, 11, 0.84f);
    float shadow_opacity = 0.48f;
    float glow_a = 0.0f;
    bool use_accent_glow = false;
    bool use_gpu_shell = true;
    bool slide_from_top = false;
};

void draw_eye_disc(
    Canvas& c,
    Point center,
    float diameter,
    MascotMood mood,
    bool eyes_closed,
    Point eye_offset,
    double anim_time_sec,
    bool draw_disc = true);

ShellVisuals compute_shell_visuals(
    const AppState& s,
    float env_w,
    float env_h,
    float shadow_pad,
    float expanded_w_hint = 700.0f,
    float expanded_h_hint = 248.0f);

void draw_island_expanded_content(
    Canvas& c,
    const AppState& s,
    Rect target_pill,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics = nullptr);

void draw_island_idle_content(
    Canvas& c,
    const AppState& s,
    Rect idle_pill,
    std::vector<HitRegion>* out_hits);

void draw_island_drop_content(
    Canvas& c,
    const AppState& s,
    Rect drop_pill,
    std::vector<HitRegion>* out_hits);

void draw_island_mail_alert_content(
    Canvas& c,
    const AppState& s,
    Rect alert_pill,
    std::vector<HitRegion>* out_hits);

void draw_island_update_alert_content(
    Canvas& c,
    const AppState& s,
    Rect alert_pill,
    std::vector<HitRegion>* out_hits);

void draw_island_spotlight_content(
    Canvas& c,
    const AppState& s,
    Rect panel,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics = nullptr);

void draw_island(
    Canvas& c,
    const AppState& s,
    float view_w,
    float view_h,
    float shadow_pad,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics = nullptr);

} // namespace piko

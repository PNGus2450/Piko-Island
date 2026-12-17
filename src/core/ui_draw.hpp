#pragma once

#include "app.hpp"
#include "canvas.hpp"

#include <vector>

namespace piko {

struct DrawMetrics {
    float chat_max_scroll = 0.0f;
    float mail_max_scroll = 0.0f;
    float home_looks_max_scroll = 0.0f;
    Rect accent_spectrum_rect {};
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
    float env_w = 86.0f;
    float env_h = 26.0f;
    float top_off = 6.0f;
    float shadow_pad = 28.0f;
    float content_fade = 0.0f;
    float eye_fade = 1.0f;
    Color border_col {};
    Color glow_col {};
    Color accent_col {};
    Color shell_top = Color::rgba(8, 8, 10, 0.97f);
    Color shell_bot = Color::rgba(14, 15, 19, 0.97f);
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
    bool draw_disc = true,
    SurfaceTheme surface = SurfaceTheme::Black);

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

void draw_island(
    Canvas& c,
    const AppState& s,
    float view_w,
    float view_h,
    float shadow_pad,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics = nullptr);

} // namespace piko

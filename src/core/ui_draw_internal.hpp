#pragma once

#include "i18n.hpp"
#include "ui_draw.hpp"
#include <cstdio>
#include <string>
#include <vector>

namespace piko {
namespace ui {

inline const char* tr_text(Language lang, const char* en, const char* tr) {
    return translate_ui(lang, en, tr);
}

inline void add_hit(std::vector<HitRegion>* out, Rect r, HitAction a, int param = 0, bool is_mascot = false) {
    if (out) {
        out->push_back(HitRegion{r, a, param, is_mascot});
    }
}

inline void draw_text_vcenter(
    Canvas& c,
    const std::string& text,
    Rect box,
    float font_size,
    FontWeight weight,
    bool monospace,
    Color color,
    TextAlign align = TextAlign::Left) {
    float th = font_size * 1.24f;
    Rect tr{box.x, box.y + (box.h - th) * 0.5f, box.w, th};
    c.draw_text(text, tr, font_size, weight, monospace, color, align, false);
}

inline void draw_pill_btn(
    Canvas& c,
    Rect r,
    const std::string& label,
    Color bg,
    Color border,
    Color text_col,
    float font_sz = 11.5f,
    FontWeight weight = FontWeight::SemiBold) {
    float rad = r.h * 0.5f;
    c.fill_rounded_rect(r, rad, rad, rad, rad, bg);
    if (border.a > 0.01f) {
        c.stroke_rounded_rect(r, rad, rad, rad, rad, border, 1.0f);
    }
    draw_text_vcenter(c, label, r.inset(4.0f, 0.0f), font_sz, weight, false, text_col, TextAlign::Center);
}

inline void draw_ios_toggle(Canvas& c, Rect r, bool on, Color off_bg = Color::rgba(45, 47, 56)) {
    float rad = r.h * 0.5f;
    Color bg = on ? Color::rgba(74, 222, 128) : off_bg;
    c.fill_rounded_rect(r, rad, rad, rad, rad, bg);
    float knob_r = (r.h - 4.0f) * 0.5f;
    float kx = on ? (r.x + r.w - 2.0f - knob_r) : (r.x + 2.0f + knob_r);
    c.fill_circle({kx, r.y + r.h * 0.5f}, knob_r, Color::rgba(255, 255, 255));
}

inline std::string format_mmss(int total_sec) {
    if (total_sec < 0) total_sec = 0;
    int m = total_sec / 60;
    int sec = total_sec % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d:%02d", m, sec);
    return buf;
}

inline std::string format_hhmm(int total_min) {
    if (total_min < 0) total_min = 0;
    int h = (total_min / 60) % 24;
    int m = total_min % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
    return buf;
}

inline std::string format_stopwatch(double sec) {
    if (sec < 0.0) sec = 0.0;
    int tenths_total = static_cast<int>(sec * 10.0 + 0.001);
    int total_s = tenths_total / 10;
    int tenth = tenths_total % 10;
    char buf[24];
    if (total_s >= 3600) {
        int h = total_s / 3600;
        int m = (total_s / 60) % 60;
        int s = total_s % 60;
        std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", h, m, s);
    } else {
        int m = total_s / 60;
        int s = total_s % 60;
        std::snprintf(buf, sizeof(buf), "%02d:%02d.%d", m, s, tenth);
    }
    return buf;
}

inline std::string format_compact_count(int n, Language lang) {
    if (n < 0) n = 0;
    if (n < 1000) return std::to_string(n);
    char buf[32];
    if (n >= 1000000) {
        double m = static_cast<double>(n) / 1000000.0;
        if (m >= 10.0) std::snprintf(buf, sizeof(buf), "%dM", static_cast<int>(m + 0.5));
        else {
            std::snprintf(buf, sizeof(buf), "%.1fM", m);
            std::string s = buf;
            size_t dot0 = s.find(".0M");
            if (dot0 != std::string::npos) s.replace(dot0, 3, "M");
            return s;
        }
        return buf;
    }
    const char* suf = (lang == Language::TR) ? "B" : "K";
    double k = static_cast<double>(n) / 1000.0;
    if (n >= 100000) {
        std::snprintf(buf, sizeof(buf), "%d%s", static_cast<int>(k + 0.5), suf);
        return buf;
    }
    std::snprintf(buf, sizeof(buf), "%.1f%s", k, suf);
    std::string s = buf;
    std::string tz = std::string(".0") + suf;
    size_t pos = s.find(tz);
    if (pos != std::string::npos) s.replace(pos, tz.size(), suf);
    return s;
}

struct ThemePalette {
    bool is_light = false;
    Color shell_top {};
    Color shell_bot {};
    Color shell_border {};
    float shadow_opacity = 0.48f;

    Color text {};
    Color muted {};
    Color dim {};
    Color card {};
    Color card_alt {};
    Color card_hover {};
    Color input_bg {};
    Color pill_bg {};
    Color pill_active_bg {};
    Color pill_active_text {};
    Color nav_active_bg {};
    Color nav_hover_bg {};
    Color nav_muted {};
    Color border {};
    Color border_strong {};
    Color scroll_track {};
    Color scroll_thumb {};
    Color toggle_off {};
    Color disc_bg {};
    Color disc_border {};
    Color eye_color {};

    Color c_cyan {};
    Color c_blue {};
    Color c_purple {};
    Color c_pink {};
    Color c_amber {};
    Color c_green {};
    Color c_red {};
};

ThemePalette resolve_theme_palette(SurfaceTheme t);
const char* tab_label(ExpandedTab tab, Language lang);

void draw_black_glass_shell(
    Canvas& c,
    Rect pill,
    float tl,
    float tr,
    float br,
    float bl,
    Color border_col,
    Color glow_col,
    float glow_alpha,
    SurfaceTheme surface = SurfaceTheme::Black);

Color accent_color_for_theme(AccentTheme t);
Color resolve_accent_color(const Settings& s);
bool is_neutral_accent(const Settings& s);

void draw_nav_icon(Canvas& c, ExpandedTab tab, Point p, float s, Color col);
void draw_weather_icon(Canvas& c, int weather_code, Point center, float size, bool light_surface = false);
void draw_offline_panel(Canvas& c, Rect box, Language lang, SurfaceTheme surface = SurfaceTheme::Black);
void draw_icon_apps_grid(Canvas& c, Point p, float s, Color col);
void draw_icon_prev(Canvas& c, Point p, float s, Color col);
void draw_icon_next(Canvas& c, Point p, float s, Color col);
void draw_icon_play(Canvas& c, Point p, float s, Color col);
void draw_icon_pause(Canvas& c, Point p, float s, Color col);
void draw_icon_stop(Canvas& c, Point p, float s, Color col);
void draw_icon_plus(Canvas& c, Point p, float s, Color col);
void draw_turkish_flag(Canvas& c, Rect r);
void draw_icon_camera(Canvas& c, Point p, float s, Color col);
void draw_icon_up_arrow(Canvas& c, Point p, float s, Color col);
void draw_icon_down_arrow(Canvas& c, Point p, float s, Color col);
void draw_icon_pin(Canvas& c, Point p, float s, Color col, bool filled);
void draw_bouncing_dots(Canvas& c, Point center, float dot_r, float spacing, double anim_t, Color col);
void draw_app_badge_fallback(Canvas& c, Rect box, const std::string& name, float radius);

// Tab renderers implemented in ui_draw_tabs.cpp
void draw_home_look_picker(Canvas& c, const AppState& s, Rect area, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_tab_home(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_tab_music(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_piko(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_tab_clock(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_modes(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_clips(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_tray(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_calendar(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_mail(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_tab_weather(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_settings(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_language_onboarding(Canvas& c, const AppState& s, Rect logical, std::vector<HitRegion>* out_hits);

} // namespace ui
} // namespace piko

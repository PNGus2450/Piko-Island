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

inline GlassTheme& active_glass_theme_tls() {
    thread_local GlassTheme theme = GlassTheme::Titanium;
    return theme;
}

inline bool& active_is_macos_tls() {
    thread_local bool is_mac = false;
    return is_mac;
}

struct ScopedGlassTheme {
    GlassTheme prev;
    bool prev_mac;
    explicit ScopedGlassTheme(GlassTheme next, bool is_mac = false)
        : prev(active_glass_theme_tls()), prev_mac(active_is_macos_tls()) {
        active_glass_theme_tls() = next;
        active_is_macos_tls() = is_mac;
    }
    ~ScopedGlassTheme() {
        active_glass_theme_tls() = prev;
        active_is_macos_tls() = prev_mac;
    }
};

struct ThemePalette {
    bool is_light = false;
    Color shell_top = Color::rgba(18, 18, 22, 0.44f);
    Color shell_bot = Color::rgba(8, 8, 11, 0.54f);
    Color compact_top = Color::rgba(18, 18, 22, 0.24f);
    Color compact_bot = Color::rgba(8, 8, 11, 0.32f);
    Color shell_border = Color::rgba(255, 255, 255, 0.24f);
    Color shell_rim_hi = Color::rgba(255, 255, 255, 0.46f);
    Color specular_hi = Color::rgba(255, 255, 255, 0.085f);
    Color specular_mid = Color::rgba(255, 255, 255, 0.055f);
    Color bevel = Color::rgba(255, 255, 255, 0.15f);
    Color card_shine = Color::rgba(255, 255, 255, 0.18f);
    Color popover_bg = Color::rgba(22, 22, 26, 0.96f);
    Color slider_track = Color::rgba(0, 0, 0, 0.48f);
    Color slider_fill = Color::rgba(248, 248, 252, 0.96f);
    Color slider_thumb = Color::rgba(252, 252, 255, 0.99f);
    float shadow_opacity = 0.48f;

    Color text = Color::rgba(250, 250, 250, 0.96f);
    Color muted = Color::rgba(176, 176, 180, 0.90f);
    Color dim = Color::rgba(118, 118, 122, 0.88f);
    Color card = Color::rgba(255, 255, 255, 0.055f);
    Color card_top = Color::rgba(255, 255, 255, 0.085f);
    Color card_bot = Color::rgba(255, 255, 255, 0.025f);
    Color card_alt = Color::rgba(255, 255, 255, 0.095f);
    Color card_hover = Color::rgba(255, 255, 255, 0.145f);
    Color input_bg = Color::rgba(0, 0, 0, 0.36f);
    Color dock_bg = Color::rgba(0, 0, 0, 0.36f);
    Color pill_bg = Color::rgba(255, 255, 255, 0.085f);
    Color pill_active_bg = Color::rgba(248, 248, 248, 0.95f);
    Color pill_active_text = Color::rgba(12, 12, 13, 1.0f);
    Color nav_active_bg = Color::rgba(248, 248, 248, 0.94f);
    Color nav_hover_bg = Color::rgba(255, 255, 255, 0.11f);
    Color nav_muted = Color::rgba(255, 255, 255, 0.56f);
    Color border = Color::rgba(255, 255, 255, 0.12f);
    Color border_strong = Color::rgba(255, 255, 255, 0.32f);
    Color scroll_track = Color::rgba(255, 255, 255, 0.08f);
    Color scroll_thumb = Color::rgba(255, 255, 255, 0.42f);
    Color toggle_off = Color::rgba(255, 255, 255, 0.14f);
    Color toggle_off_border = Color::rgba(255, 255, 255, 0.22f);
    Color toggle_off_knob = Color::rgba(225, 225, 228, 0.85f);
    Color disc_bg = Color::rgba(255, 255, 255, 0.06f);
    Color disc_border = Color::rgba(255, 255, 255, 0.22f);
    Color eye_color = Color::rgba(250, 250, 250, 0.98f);

    Color hi = Color::rgba(248, 248, 248, 0.96f);
    Color mid = Color::rgba(205, 205, 208, 0.92f);
    Color soft = Color::rgba(152, 152, 156, 0.88f);
};

inline ThemePalette resolve_glass_palette(GlassTheme theme) {
    ThemePalette tp;
    switch (theme) {
        case GlassTheme::Black:
            return tp;
        case GlassTheme::White:
            tp.is_light = true;
            tp.shell_top = Color::rgba(248, 250, 255, 0.68f);
            tp.shell_bot = Color::rgba(232, 237, 246, 0.76f);
            tp.compact_top = Color::rgba(248, 250, 255, 0.56f);
            tp.compact_bot = Color::rgba(234, 238, 246, 0.64f);
            tp.shell_border = Color::rgba(255, 255, 255, 0.78f);
            tp.shell_rim_hi = Color::rgba(255, 255, 255, 0.92f);
            tp.specular_hi = Color::rgba(255, 255, 255, 0.36f);
            tp.specular_mid = Color::rgba(255, 255, 255, 0.22f);
            tp.bevel = Color::rgba(255, 255, 255, 0.58f);
            tp.card_shine = Color::rgba(255, 255, 255, 0.62f);
            tp.popover_bg = Color::rgba(246, 248, 253, 0.96f);
            tp.slider_track = Color::rgba(18, 22, 32, 0.16f);
            tp.slider_fill = Color::rgba(20, 24, 34, 0.90f);
            tp.slider_thumb = Color::rgba(16, 20, 28, 0.96f);
            tp.shadow_opacity = 0.28f;
            tp.text = Color::rgba(16, 18, 24, 0.95f);
            tp.muted = Color::rgba(62, 68, 82, 0.84f);
            tp.dim = Color::rgba(96, 104, 120, 0.76f);
            tp.card = Color::rgba(255, 255, 255, 0.44f);
            tp.card_top = Color::rgba(255, 255, 255, 0.56f);
            tp.card_bot = Color::rgba(242, 245, 252, 0.36f);
            tp.card_alt = Color::rgba(255, 255, 255, 0.60f);
            tp.card_hover = Color::rgba(255, 255, 255, 0.74f);
            tp.input_bg = Color::rgba(18, 24, 36, 0.075f);
            tp.dock_bg = Color::rgba(255, 255, 255, 0.52f);
            tp.pill_bg = Color::rgba(18, 24, 36, 0.075f);
            tp.pill_active_bg = Color::rgba(18, 20, 28, 0.92f);
            tp.pill_active_text = Color::rgba(255, 255, 255, 1.0f);
            tp.nav_active_bg = Color::rgba(18, 20, 28, 0.92f);
            tp.nav_hover_bg = Color::rgba(18, 24, 36, 0.09f);
            tp.nav_muted = Color::rgba(46, 52, 66, 0.72f);
            tp.border = Color::rgba(18, 24, 36, 0.13f);
            tp.border_strong = Color::rgba(18, 24, 36, 0.28f);
            tp.scroll_track = Color::rgba(18, 24, 36, 0.08f);
            tp.scroll_thumb = Color::rgba(18, 24, 36, 0.34f);
            tp.toggle_off = Color::rgba(18, 24, 36, 0.15f);
            tp.toggle_off_border = Color::rgba(18, 24, 36, 0.20f);
            tp.toggle_off_knob = Color::rgba(255, 255, 255, 0.96f);
            tp.disc_bg = Color::rgba(18, 24, 36, 0.07f);
            tp.disc_border = Color::rgba(18, 24, 36, 0.18f);
            tp.eye_color = Color::rgba(18, 20, 26, 0.95f);
            tp.hi = Color::rgba(18, 20, 28, 0.95f);
            tp.mid = Color::rgba(52, 58, 72, 0.88f);
            tp.soft = Color::rgba(104, 112, 128, 0.80f);
            return tp;
        case GlassTheme::Cream:
            tp.is_light = true;
            tp.shell_top = Color::rgba(249, 243, 232, 0.72f);
            tp.shell_bot = Color::rgba(236, 226, 210, 0.80f);
            tp.compact_top = Color::rgba(248, 242, 231, 0.58f);
            tp.compact_bot = Color::rgba(236, 226, 210, 0.68f);
            tp.shell_border = Color::rgba(255, 250, 242, 0.80f);
            tp.shell_rim_hi = Color::rgba(255, 252, 246, 0.94f);
            tp.specular_hi = Color::rgba(255, 252, 246, 0.36f);
            tp.specular_mid = Color::rgba(255, 250, 242, 0.22f);
            tp.bevel = Color::rgba(255, 250, 242, 0.58f);
            tp.card_shine = Color::rgba(255, 252, 246, 0.64f);
            tp.popover_bg = Color::rgba(247, 240, 228, 0.97f);
            tp.slider_track = Color::rgba(52, 38, 24, 0.16f);
            tp.slider_fill = Color::rgba(46, 35, 24, 0.90f);
            tp.slider_thumb = Color::rgba(40, 30, 20, 0.96f);
            tp.shadow_opacity = 0.28f;
            tp.text = Color::rgba(36, 28, 20, 0.95f);
            tp.muted = Color::rgba(96, 80, 64, 0.84f);
            tp.dim = Color::rgba(130, 114, 96, 0.78f);
            tp.card = Color::rgba(255, 251, 244, 0.44f);
            tp.card_top = Color::rgba(255, 252, 246, 0.58f);
            tp.card_bot = Color::rgba(244, 236, 222, 0.36f);
            tp.card_alt = Color::rgba(255, 251, 244, 0.62f);
            tp.card_hover = Color::rgba(255, 252, 246, 0.76f);
            tp.input_bg = Color::rgba(58, 44, 28, 0.08f);
            tp.dock_bg = Color::rgba(255, 250, 242, 0.54f);
            tp.pill_bg = Color::rgba(58, 44, 28, 0.08f);
            tp.pill_active_bg = Color::rgba(44, 34, 24, 0.92f);
            tp.pill_active_text = Color::rgba(252, 247, 238, 1.0f);
            tp.nav_active_bg = Color::rgba(44, 34, 24, 0.92f);
            tp.nav_hover_bg = Color::rgba(58, 44, 28, 0.10f);
            tp.nav_muted = Color::rgba(82, 68, 52, 0.76f);
            tp.border = Color::rgba(62, 46, 30, 0.14f);
            tp.border_strong = Color::rgba(62, 46, 30, 0.30f);
            tp.scroll_track = Color::rgba(62, 46, 30, 0.08f);
            tp.scroll_thumb = Color::rgba(62, 46, 30, 0.34f);
            tp.toggle_off = Color::rgba(62, 46, 30, 0.16f);
            tp.toggle_off_border = Color::rgba(62, 46, 30, 0.22f);
            tp.toggle_off_knob = Color::rgba(255, 252, 246, 0.96f);
            tp.disc_bg = Color::rgba(58, 44, 28, 0.08f);
            tp.disc_border = Color::rgba(62, 46, 30, 0.20f);
            tp.eye_color = Color::rgba(38, 29, 20, 0.95f);
            tp.hi = Color::rgba(44, 34, 24, 0.95f);
            tp.mid = Color::rgba(86, 70, 54, 0.88f);
            tp.soft = Color::rgba(134, 118, 98, 0.80f);
            return tp;
        case GlassTheme::Titanium:
            tp.shell_top = Color::rgba(54, 57, 64, 0.42f);
            tp.shell_bot = Color::rgba(32, 34, 40, 0.50f);
            tp.compact_top = Color::rgba(54, 57, 64, 0.24f);
            tp.compact_bot = Color::rgba(32, 34, 40, 0.32f);
            tp.shell_border = Color::rgba(235, 238, 246, 0.32f);
            tp.shell_rim_hi = Color::rgba(248, 250, 255, 0.56f);
            tp.popover_bg = Color::rgba(40, 42, 48, 0.95f);
            tp.card_top = Color::rgba(255, 255, 255, 0.11f);
            tp.card_bot = Color::rgba(255, 255, 255, 0.04f);
            tp.input_bg = Color::rgba(0, 0, 0, 0.26f);
            tp.dock_bg = Color::rgba(16, 18, 22, 0.34f);
            tp.muted = Color::rgba(202, 204, 212, 0.92f);
            tp.dim = Color::rgba(150, 154, 164, 0.88f);
            return tp;
        case GlassTheme::Midnight:
            tp.shell_top = Color::rgba(16, 26, 46, 0.48f);
            tp.shell_bot = Color::rgba(8, 14, 28, 0.58f);
            tp.compact_top = Color::rgba(16, 26, 46, 0.30f);
            tp.compact_bot = Color::rgba(8, 14, 28, 0.40f);
            tp.shell_border = Color::rgba(192, 216, 255, 0.28f);
            tp.shell_rim_hi = Color::rgba(218, 234, 255, 0.52f);
            tp.popover_bg = Color::rgba(14, 22, 38, 0.96f);
            tp.text = Color::rgba(244, 248, 255, 0.96f);
            tp.muted = Color::rgba(168, 186, 214, 0.90f);
            tp.dim = Color::rgba(114, 134, 164, 0.86f);
            tp.card_top = Color::rgba(190, 218, 255, 0.095f);
            tp.card_bot = Color::rgba(160, 196, 255, 0.03f);
            tp.card_alt = Color::rgba(190, 218, 255, 0.11f);
            tp.card_hover = Color::rgba(204, 226, 255, 0.17f);
            tp.border = Color::rgba(190, 218, 255, 0.14f);
            tp.border_strong = Color::rgba(206, 228, 255, 0.34f);
            tp.pill_active_bg = Color::rgba(236, 244, 255, 0.95f);
            tp.pill_active_text = Color::rgba(10, 16, 28, 1.0f);
            tp.nav_active_bg = Color::rgba(236, 244, 255, 0.94f);
            tp.hi = Color::rgba(236, 244, 255, 0.96f);
            return tp;
        case GlassTheme::Sage:
            tp.shell_top = Color::rgba(20, 34, 28, 0.48f);
            tp.shell_bot = Color::rgba(11, 21, 17, 0.58f);
            tp.compact_top = Color::rgba(20, 34, 28, 0.30f);
            tp.compact_bot = Color::rgba(11, 21, 17, 0.40f);
            tp.shell_border = Color::rgba(196, 232, 214, 0.28f);
            tp.shell_rim_hi = Color::rgba(220, 244, 232, 0.50f);
            tp.popover_bg = Color::rgba(16, 28, 23, 0.96f);
            tp.text = Color::rgba(244, 250, 247, 0.96f);
            tp.muted = Color::rgba(168, 196, 182, 0.90f);
            tp.dim = Color::rgba(114, 144, 130, 0.86f);
            tp.card_top = Color::rgba(194, 234, 214, 0.095f);
            tp.card_bot = Color::rgba(168, 216, 192, 0.03f);
            tp.card_alt = Color::rgba(194, 234, 214, 0.11f);
            tp.card_hover = Color::rgba(206, 240, 222, 0.17f);
            tp.border = Color::rgba(194, 234, 214, 0.14f);
            tp.border_strong = Color::rgba(208, 240, 224, 0.34f);
            tp.pill_active_bg = Color::rgba(238, 248, 242, 0.95f);
            tp.pill_active_text = Color::rgba(12, 22, 18, 1.0f);
            tp.nav_active_bg = Color::rgba(238, 248, 242, 0.94f);
            tp.hi = Color::rgba(238, 248, 242, 0.96f);
            return tp;
    }
    return tp;
}

inline ThemePalette resolve_glass_palette() {
    return resolve_glass_palette(active_glass_theme_tls());
}

inline void draw_ios_toggle(Canvas& c, Rect r, bool on, Color off_bg = Color::rgba(255, 255, 255, 0.14f)) {
    ThemePalette tp = resolve_glass_palette();
    float rad = r.h * 0.5f;
    Color bg = on ? tp.pill_active_bg : off_bg;
    c.fill_rounded_rect(r, rad, rad, rad, rad, bg);
    if (!on) {
        c.stroke_rounded_rect(r, rad, rad, rad, rad, tp.toggle_off_border, 0.9f);
    }
    float knob_r = (r.h - 4.0f) * 0.5f;
    float kx = on ? (r.x + r.w - 2.0f - knob_r) : (r.x + 2.0f + knob_r);
    c.fill_circle({kx, r.y + r.h * 0.5f}, knob_r,
                  on ? tp.pill_active_text : tp.toggle_off_knob);
}

inline void draw_glass_card(
    Canvas& c,
    Rect r,
    float radius,
    bool elevated = false,
    bool active_border = false) {
    ThemePalette tp = resolve_glass_palette();
    Color top = elevated ? tp.card_hover : tp.card_top;
    Color bot = elevated ? tp.card_alt : tp.card_bot;
    c.fill_rounded_rect_linear_gradient(
        r, radius, radius, radius, radius,
        {r.x, r.y}, {r.x, r.y + r.h}, top, bot);
    c.stroke_rounded_rect(r, radius, radius, radius, radius,
                          active_border ? tp.border_strong : tp.border,
                          active_border ? 1.25f : 1.0f);
}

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
    float glow_alpha);

void draw_nav_icon(Canvas& c, ExpandedTab tab, Point p, float s, Color col);
void draw_weather_icon(Canvas& c, int weather_code, Point center, float size);
void draw_offline_panel(Canvas& c, Rect box, Language lang);
void draw_icon_apps_grid(Canvas& c, Point p, float s, Color col);
void draw_icon_prev(Canvas& c, Point p, float s, Color col);
void draw_icon_next(Canvas& c, Point p, float s, Color col);
void draw_icon_play(Canvas& c, Point p, float s, Color col);
void draw_icon_pause(Canvas& c, Point p, float s, Color col);
void draw_icon_volume(Canvas& c, Point p, float s, float level, bool muted, Color col);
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
void draw_tab_clips(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_tray(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_calendar(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_mail(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_tab_weather(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits);
void draw_tab_settings(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics = nullptr);
void draw_language_onboarding(Canvas& c, const AppState& s, Rect logical, std::vector<HitRegion>* out_hits);

} // namespace ui
} // namespace piko

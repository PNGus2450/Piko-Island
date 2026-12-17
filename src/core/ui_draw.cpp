#include "ui_draw_internal.hpp"
#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace piko {
namespace ui {

ThemePalette resolve_theme_palette(SurfaceTheme t) {
    ThemePalette p;
    switch (t) {
        case SurfaceTheme::DarkGray:
            p.is_light = false;
            p.shell_top = Color::rgba(29, 32, 40, 0.97f);
            p.shell_bot = Color::rgba(38, 42, 52, 0.97f);
            p.shell_border = Color::rgba(255, 255, 255, 0.16f);
            p.shadow_opacity = 0.44f;
            p.text = Color::rgba(244, 245, 248);
            p.muted = Color::rgba(166, 172, 185);
            p.dim = Color::rgba(118, 125, 140);
            p.card = Color::rgba(45, 49, 61);
            p.card_alt = Color::rgba(53, 58, 72);
            p.card_hover = Color::rgba(60, 66, 82);
            p.input_bg = Color::rgba(27, 30, 38);
            p.pill_bg = Color::rgba(56, 61, 76);
            p.pill_active_bg = Color::rgba(244, 245, 248);
            p.pill_active_text = Color::rgba(20, 22, 29);
            p.nav_active_bg = Color::rgba(59, 64, 80);
            p.nav_hover_bg = Color::rgba(255, 255, 255, 0.10f);
            p.nav_muted = Color::rgba(255, 255, 255, 0.56f);
            p.border = Color::rgba(255, 255, 255, 0.12f);
            p.border_strong = Color::rgba(255, 255, 255, 0.24f);
            p.scroll_track = Color::rgba(255, 255, 255, 0.10f);
            p.scroll_thumb = Color::rgba(255, 255, 255, 0.42f);
            p.toggle_off = Color::rgba(69, 74, 89);
            p.disc_bg = Color::rgba(34, 38, 49);
            p.disc_border = Color::rgba(255, 255, 255, 0.12f);
            p.eye_color = Color::rgba(248, 249, 252);
            p.c_cyan = Color::rgba(34, 211, 238);
            p.c_blue = Color::rgba(96, 165, 250);
            p.c_purple = Color::rgba(168, 85, 247);
            p.c_pink = Color::rgba(244, 114, 182);
            p.c_amber = Color::rgba(251, 191, 36);
            p.c_green = Color::rgba(74, 222, 128);
            p.c_red = Color::rgba(248, 113, 113);
            return p;
        case SurfaceTheme::WarmSand:
            p.is_light = true;
            p.shell_top = Color::rgba(245, 239, 228, 0.98f);
            p.shell_bot = Color::rgba(235, 225, 207, 0.98f);
            p.shell_border = Color::rgba(60, 46, 28, 0.18f);
            p.shadow_opacity = 0.24f;
            p.text = Color::rgba(42, 36, 28);
            p.muted = Color::rgba(107, 95, 80);
            p.dim = Color::rgba(143, 129, 111);
            p.card = Color::rgba(252, 249, 243);
            p.card_alt = Color::rgba(239, 230, 213);
            p.card_hover = Color::rgba(228, 215, 192);
            p.input_bg = Color::rgba(255, 255, 255);
            p.pill_bg = Color::rgba(229, 218, 197);
            p.pill_active_bg = Color::rgba(42, 36, 28);
            p.pill_active_text = Color::rgba(255, 255, 255);
            p.nav_active_bg = Color::rgba(223, 210, 186);
            p.nav_hover_bg = Color::rgba(42, 36, 28, 0.08f);
            p.nav_muted = Color::rgba(42, 36, 28, 0.58f);
            p.border = Color::rgba(60, 46, 28, 0.14f);
            p.border_strong = Color::rgba(60, 46, 28, 0.28f);
            p.scroll_track = Color::rgba(42, 36, 28, 0.10f);
            p.scroll_thumb = Color::rgba(42, 36, 28, 0.36f);
            p.toggle_off = Color::rgba(203, 191, 169);
            p.disc_bg = Color::rgba(228, 216, 195);
            p.disc_border = Color::rgba(60, 46, 28, 0.16f);
            p.eye_color = Color::rgba(34, 29, 23);
            p.c_cyan = Color::rgba(2, 132, 199);
            p.c_blue = Color::rgba(37, 99, 235);
            p.c_purple = Color::rgba(124, 58, 237);
            p.c_pink = Color::rgba(219, 39, 119);
            p.c_amber = Color::rgba(180, 83, 9);
            p.c_green = Color::rgba(21, 128, 61);
            p.c_red = Color::rgba(220, 38, 38);
            return p;
        case SurfaceTheme::White:
            p.is_light = true;
            p.shell_top = Color::rgba(250, 250, 252, 0.98f);
            p.shell_bot = Color::rgba(239, 239, 244, 0.98f);
            p.shell_border = Color::rgba(18, 22, 33, 0.16f);
            p.shadow_opacity = 0.22f;
            p.text = Color::rgba(24, 25, 31);
            p.muted = Color::rgba(90, 95, 110);
            p.dim = Color::rgba(130, 136, 152);
            p.card = Color::rgba(255, 255, 255);
            p.card_alt = Color::rgba(236, 238, 245);
            p.card_hover = Color::rgba(226, 228, 236);
            p.input_bg = Color::rgba(255, 255, 255);
            p.pill_bg = Color::rgba(231, 232, 239);
            p.pill_active_bg = Color::rgba(24, 25, 31);
            p.pill_active_text = Color::rgba(255, 255, 255);
            p.nav_active_bg = Color::rgba(225, 227, 236);
            p.nav_hover_bg = Color::rgba(24, 25, 31, 0.07f);
            p.nav_muted = Color::rgba(24, 25, 31, 0.55f);
            p.border = Color::rgba(18, 22, 33, 0.11f);
            p.border_strong = Color::rgba(18, 22, 33, 0.25f);
            p.scroll_track = Color::rgba(24, 25, 31, 0.10f);
            p.scroll_thumb = Color::rgba(24, 25, 31, 0.36f);
            p.toggle_off = Color::rgba(200, 203, 214);
            p.disc_bg = Color::rgba(230, 232, 240);
            p.disc_border = Color::rgba(18, 22, 33, 0.14f);
            p.eye_color = Color::rgba(24, 25, 31);
            p.c_cyan = Color::rgba(2, 132, 199);
            p.c_blue = Color::rgba(37, 99, 235);
            p.c_purple = Color::rgba(124, 58, 237);
            p.c_pink = Color::rgba(219, 39, 119);
            p.c_amber = Color::rgba(180, 83, 9);
            p.c_green = Color::rgba(21, 128, 61);
            p.c_red = Color::rgba(220, 38, 38);
            return p;
        case SurfaceTheme::Black:
        default:
            p.is_light = false;
            p.shell_top = Color::rgba(8, 8, 10, 0.97f);
            p.shell_bot = Color::rgba(14, 15, 19, 0.97f);
            p.shell_border = Color::rgba(255, 255, 255, 0.14f);
            p.shadow_opacity = 0.48f;
            p.text = Color::rgba(245, 245, 247);
            p.muted = Color::rgba(148, 152, 162);
            p.dim = Color::rgba(92, 96, 108);
            p.card = Color::rgba(16, 17, 22);
            p.card_alt = Color::rgba(22, 24, 32);
            p.card_hover = Color::rgba(28, 30, 38);
            p.input_bg = Color::rgba(11, 12, 16);
            p.pill_bg = Color::rgba(24, 25, 32);
            p.pill_active_bg = Color::rgba(245, 245, 247);
            p.pill_active_text = Color::rgba(10, 10, 12);
            p.nav_active_bg = Color::rgba(30, 31, 37);
            p.nav_hover_bg = Color::rgba(255, 255, 255, 0.08f);
            p.nav_muted = Color::rgba(255, 255, 255, 0.48f);
            p.border = Color::rgba(255, 255, 255, 0.08f);
            p.border_strong = Color::rgba(255, 255, 255, 0.16f);
            p.scroll_track = Color::rgba(255, 255, 255, 0.08f);
            p.scroll_thumb = Color::rgba(255, 255, 255, 0.38f);
            p.toggle_off = Color::rgba(45, 47, 56);
            p.disc_bg = Color::rgba(14, 15, 18);
            p.disc_border = Color::rgba(255, 255, 255, 0.08f);
            p.eye_color = Color::rgba(248, 249, 252);
            p.c_cyan = Color::rgba(34, 211, 238);
            p.c_blue = Color::rgba(96, 165, 250);
            p.c_purple = Color::rgba(168, 85, 247);
            p.c_pink = Color::rgba(244, 114, 182);
            p.c_amber = Color::rgba(251, 191, 36);
            p.c_green = Color::rgba(74, 222, 128);
            p.c_red = Color::rgba(248, 113, 113);
            return p;
    }
}

const char* tab_label(ExpandedTab tab, Language lang) {
    return tab_label_i18n(tab, lang);
}

Color accent_color_for_theme(AccentTheme t) {
    switch (t) {
        case AccentTheme::Midnight: return Color::rgba(245, 245, 247);
        case AccentTheme::Ocean: return Color::rgba(56, 189, 248);
        case AccentTheme::Amethyst: return Color::rgba(168, 85, 247);
        case AccentTheme::Emerald: return Color::rgba(52, 211, 153);
        case AccentTheme::Rose: return Color::rgba(251, 113, 133);
    }
    return Color::rgba(245, 245, 247);
}

Color resolve_accent_color(const Settings& s) {
    if (s.use_custom_accent) {
        uint8_t r = static_cast<uint8_t>((s.custom_accent_rgb >> 16) & 0xFFu);
        uint8_t g = static_cast<uint8_t>((s.custom_accent_rgb >> 8) & 0xFFu);
        uint8_t b = static_cast<uint8_t>(s.custom_accent_rgb & 0xFFu);
        return Color::rgba(r, g, b);
    }
    return accent_color_for_theme(s.accent_theme);
}

bool is_neutral_accent(const Settings& s) {
    return !s.use_custom_accent && s.accent_theme == AccentTheme::Midnight;
}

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
    SurfaceTheme surface) {
    ThemePalette tp = resolve_theme_palette(surface);
    // 4 smooth outer shadow passes for soft elevation with low raster cost (fade out when collapsed)
    float sh_scale = std::max(0.0f, std::min(1.0f, (pill.h - 60.0f) / 40.0f));
    if (sh_scale > 0.01f) {
        for (int i = 4; i >= 1; --i) {
            float fi = static_cast<float>(i);
            float exp = fi * 2.4f;
            Rect sr{pill.x - exp, pill.y - exp * 0.2f + fi * 1.1f, pill.w + exp * 2.0f, pill.h + exp * 1.25f};
            float srad = std::max(tl, br) + exp * 0.52f;
            float a = (tp.shadow_opacity * 0.17f) * sh_scale * (1.0f - (fi - 1.0f) / 4.4f);
            c.fill_rounded_rect(sr,
                                tl <= 4.0f ? tl : srad,
                                tr <= 4.0f ? tr : srad,
                                srad, srad,
                                Color::rgba(0, 0, 0, a));
        }
    }

    if (glow_alpha > 0.01f) {
        Rect gr{pill.x - 3.0f, pill.y - 2.0f, pill.w + 6.0f, pill.h + 5.0f};
        c.fill_rounded_rect(gr, tl + 2.0f, tr + 2.0f, br + 3.0f, bl + 3.0f, glow_col.with_alpha(glow_alpha * 0.28f));
    }

    c.fill_rounded_rect_linear_gradient(
        pill, tl, tr, br, bl,
        {pill.x, pill.y}, {pill.x, pill.y + pill.h},
        tp.shell_top, tp.shell_bot);

    c.stroke_rounded_rect(pill, tl, tr, br, bl, border_col, 1.0f);
}

void draw_icon_apps_grid(Canvas& c, Point p, float s, Color col) {
    float box = s * 0.36f;
    float gap = s * 0.14f;
    float left = p.x - box - gap * 0.5f;
    float top = p.y - box - gap * 0.5f;
    float right = p.x + gap * 0.5f;
    float bot = p.y + gap * 0.5f;
    float rad = std::max(1.2f, box * 0.28f);
    c.stroke_rounded_rect(Rect{left, top, box, box}, rad, rad, rad, rad, col, 1.25f);
    c.stroke_rounded_rect(Rect{right, top, box, box}, rad, rad, rad, rad, col, 1.25f);
    c.stroke_rounded_rect(Rect{left, bot, box, box}, rad, rad, rad, rad, col, 1.25f);
    c.stroke_rounded_rect(Rect{right, bot, box, box}, rad, rad, rad, rad, col, 1.25f);
}

void draw_icon_prev(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.34f;
    c.draw_line({p.x - r * 0.72f, p.y - r * 0.72f}, {p.x - r * 0.72f, p.y + r * 0.72f}, col, 1.7f);
    c.draw_line({p.x + r * 0.65f, p.y - r * 0.72f}, {p.x - r * 0.35f, p.y}, col, 1.7f);
    c.draw_line({p.x - r * 0.35f, p.y}, {p.x + r * 0.65f, p.y + r * 0.72f}, col, 1.7f);
}

void draw_icon_next(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.34f;
    c.draw_line({p.x + r * 0.72f, p.y - r * 0.72f}, {p.x + r * 0.72f, p.y + r * 0.72f}, col, 1.7f);
    c.draw_line({p.x - r * 0.65f, p.y - r * 0.72f}, {p.x + r * 0.35f, p.y}, col, 1.7f);
    c.draw_line({p.x + r * 0.35f, p.y}, {p.x - r * 0.65f, p.y + r * 0.72f}, col, 1.7f);
}

void draw_icon_play(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.36f;
    c.draw_line({p.x - r * 0.5f, p.y - r * 0.85f}, {p.x + r * 0.9f, p.y}, col, 1.8f);
    c.draw_line({p.x + r * 0.9f, p.y}, {p.x - r * 0.5f, p.y + r * 0.85f}, col, 1.8f);
    c.draw_line({p.x - r * 0.5f, p.y + r * 0.85f}, {p.x - r * 0.5f, p.y - r * 0.85f}, col, 1.8f);
}

void draw_icon_pause(Canvas& c, Point p, float s, Color col) {
    float h = s * 0.36f;
    float w = s * 0.22f;
    c.draw_line({p.x - w, p.y - h}, {p.x - w, p.y + h}, col, 2.2f);
    c.draw_line({p.x + w, p.y - h}, {p.x + w, p.y + h}, col, 2.2f);
}

void draw_icon_stop(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.30f;
    c.fill_rounded_rect(Rect{p.x - r, p.y - r, r * 2.0f, r * 2.0f}, 2.0f, 2.0f, 2.0f, 2.0f, col);
}

void draw_icon_plus(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.36f;
    c.draw_line({p.x - r, p.y}, {p.x + r, p.y}, col, 1.5f);
    c.draw_line({p.x, p.y - r}, {p.x, p.y + r}, col, 1.5f);
}

void draw_turkish_flag(Canvas& c, Rect r) {
    Color red = Color::rgba(227, 10, 23);
    Color white = Color::rgba(255, 255, 255);
    c.fill_rounded_rect(r, 2.0f, 2.0f, 2.0f, 2.0f, red);
    Point cc{r.x + r.w * 0.39f, r.y + r.h * 0.50f};
    c.fill_circle(cc, r.h * 0.29f, white);
    c.fill_circle({r.x + r.w * 0.455f, r.y + r.h * 0.50f}, r.h * 0.23f, red);

    Point sc{r.x + r.w * 0.68f, r.y + r.h * 0.50f};
    float sr = r.h * 0.165f;
    float sw = std::max(0.95f, r.h * 0.085f);
    for (int k = 0; k < 5; ++k) {
        float ang = (-180.0f + static_cast<float>(k) * 72.0f) * 3.14159265f / 180.0f;
        c.draw_line(sc, {sc.x + std::cos(ang) * sr, sc.y + std::sin(ang) * sr}, white, sw);
    }
    c.fill_circle(sc, sr * 0.44f, white);
    c.stroke_rounded_rect(r, 2.0f, 2.0f, 2.0f, 2.0f, Color::rgba(0, 0, 0, 0.22f), 0.6f);
}

void draw_icon_camera(Canvas& c, Point p, float s, Color col) {
    float w = s * 0.92f;
    float h = s * 0.66f;
    c.stroke_rounded_rect(Rect{p.x - w * 0.5f, p.y - h * 0.42f, w, h}, 2.5f, 2.5f, 2.5f, 2.5f, col, 1.3f);
    c.stroke_circle({p.x, p.y + h * 0.08f}, s * 0.17f, col, 1.3f);
}

void draw_icon_up_arrow(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.36f;
    c.draw_line({p.x, p.y + r}, {p.x, p.y - r}, col, 1.7f);
    c.draw_line({p.x, p.y - r}, {p.x - r * 0.72f, p.y - r * 0.2f}, col, 1.7f);
    c.draw_line({p.x, p.y - r}, {p.x + r * 0.72f, p.y - r * 0.2f}, col, 1.7f);
}

void draw_icon_down_arrow(Canvas& c, Point p, float s, Color col) {
    float r = s * 0.38f;
    c.draw_line({p.x, p.y - r}, {p.x, p.y + r}, col, 1.8f);
    c.draw_line({p.x, p.y + r}, {p.x - r * 0.72f, p.y + r * 0.2f}, col, 1.8f);
    c.draw_line({p.x, p.y + r}, {p.x + r * 0.72f, p.y + r * 0.2f}, col, 1.8f);
}

void draw_icon_pin(Canvas& c, Point p, float s, Color col, bool filled) {
    float r = s * 0.44f;
    // Angled 45-deg pushpin (raptiye) pointing down-left
    c.draw_line({p.x + r * 0.16f, p.y - r * 0.96f}, {p.x + r * 0.96f, p.y - r * 0.16f}, col, 1.9f);
    if (filled) {
        c.draw_line({p.x + r * 0.48f, p.y - r * 0.48f}, {p.x - r * 0.04f, p.y + r * 0.04f}, col,
                    std::max(2.6f, s * 0.28f));
    } else {
        c.draw_line({p.x + r * 0.30f, p.y - r * 0.72f}, {p.x - r * 0.18f, p.y - r * 0.18f}, col, 1.2f);
        c.draw_line({p.x + r * 0.72f, p.y - r * 0.30f}, {p.x + r * 0.18f, p.y + r * 0.18f}, col, 1.2f);
    }
    c.draw_line({p.x - r * 0.48f, p.y - r * 0.32f}, {p.x + r * 0.32f, p.y + r * 0.48f}, col, 1.85f);
    c.draw_line({p.x - r * 0.08f, p.y + r * 0.08f}, {p.x - r * 0.88f, p.y + r * 0.88f}, col, 1.45f);
}

void draw_weather_icon(Canvas& c, int code, Point center, float size, bool light_surface) {
    float r = size * 0.42f;
    Color sun = light_surface ? Color::rgba(234, 150, 12) : Color::rgba(251, 191, 36);
    Color sun_hi = light_surface ? Color::rgba(250, 190, 30) : Color::rgba(253, 224, 71);
    Color cloud_light = light_surface ? Color::rgba(148, 163, 184) : Color::rgba(226, 232, 240);
    Color cloud_dark = light_surface ? Color::rgba(100, 116, 139) : Color::rgba(148, 163, 184);
    Color rain_col = light_surface ? Color::rgba(2, 132, 199) : Color::rgba(56, 189, 248);
    Color snow_col = light_surface ? Color::rgba(14, 116, 144) : Color::rgba(186, 230, 253);
    Color bolt_col = light_surface ? Color::rgba(217, 119, 6) : Color::rgba(250, 204, 21);

    auto draw_cloud = [&](Point cc, float s, Color fill_col) {
        c.fill_circle({cc.x - s * 0.28f, cc.y + s * 0.06f}, s * 0.28f, fill_col);
        c.fill_circle({cc.x - s * 0.02f, cc.y - s * 0.12f}, s * 0.34f, fill_col);
        c.fill_circle({cc.x + s * 0.28f, cc.y + s * 0.05f}, s * 0.26f, fill_col);
        c.fill_rounded_rect(Rect{cc.x - s * 0.42f, cc.y + s * 0.04f, s * 0.84f, s * 0.30f},
                            s * 0.15f, s * 0.15f, s * 0.15f, s * 0.15f, fill_col);
    };

    if (code == 0) {
        // Clear bright sun + rays
        c.fill_radial_glow(center, r * 1.45f, sun.with_alpha(0.32f), Color{0, 0, 0, 0});
        for (int i = 0; i < 8; ++i) {
            float ang = static_cast<float>(i) * 3.14159265f / 4.0f;
            c.draw_line({center.x + std::cos(ang) * r * 0.68f, center.y + std::sin(ang) * r * 0.68f},
                        {center.x + std::cos(ang) * r * 1.02f, center.y + std::sin(ang) * r * 1.02f},
                        sun_hi, std::max(1.2f, size * 0.06f));
        }
        c.fill_circle(center, r * 0.50f, sun);
        c.fill_circle({center.x - r * 0.10f, center.y - r * 0.10f}, r * 0.26f, sun_hi.with_alpha(0.65f));
        return;
    }

    if (code <= 2) {
        // Partly cloudy: warm sun + cloud
        Point sc{center.x + r * 0.36f, center.y - r * 0.28f};
        c.fill_radial_glow(sc, r * 0.95f, sun.with_alpha(0.28f), Color{0, 0, 0, 0});
        c.fill_circle(sc, r * 0.34f, sun);
        draw_cloud({center.x - r * 0.06f, center.y + r * 0.12f}, size * 0.72f, cloud_light);
        return;
    }

    if (code == 3) {
        draw_cloud({center.x + r * 0.18f, center.y - r * 0.10f}, size * 0.56f, cloud_dark.with_alpha(0.85f));
        draw_cloud({center.x - r * 0.08f, center.y + r * 0.12f}, size * 0.72f, cloud_light);
        return;
    }

    if (code == 45 || code == 48) {
        draw_cloud({center.x, center.y - r * 0.12f}, size * 0.68f, cloud_dark);
        for (int i = 0; i < 3; ++i) {
            float fy = center.y + r * (0.28f + static_cast<float>(i) * 0.20f);
            float hw = r * (0.68f - static_cast<float>(i) * 0.12f);
            c.draw_line({center.x - hw, fy}, {center.x + hw, fy}, cloud_light.with_alpha(0.75f), std::max(1.3f, size * 0.055f));
        }
        return;
    }

    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
        draw_cloud({center.x, center.y - r * 0.16f}, size * 0.70f, cloud_light);
        for (int i = -1; i <= 1; ++i) {
            float rx0 = center.x + static_cast<float>(i) * r * 0.34f;
            float ry0 = center.y + r * 0.28f;
            c.draw_line({rx0, ry0}, {rx0 - r * 0.12f, ry0 + r * 0.36f}, rain_col, std::max(1.4f, size * 0.065f));
        }
        return;
    }

    if (code >= 71 && code <= 77) {
        draw_cloud({center.x, center.y - r * 0.16f}, size * 0.70f, cloud_light);
        for (int i = -1; i <= 1; ++i) {
            float sx0 = center.x + static_cast<float>(i) * r * 0.34f;
            float sy0 = center.y + r * (i == 0 ? 0.46f : 0.36f);
            float arm = std::max(1.8f, size * 0.07f);
            c.draw_line({sx0 - arm, sy0}, {sx0 + arm, sy0}, snow_col, std::max(1.1f, size * 0.045f));
            c.draw_line({sx0, sy0 - arm}, {sx0, sy0 + arm}, snow_col, std::max(1.1f, size * 0.045f));
        }
        return;
    }

    if (code >= 95) {
        draw_cloud({center.x, center.y - r * 0.18f}, size * 0.70f, cloud_dark);
        Point b0{center.x + r * 0.04f, center.y + r * 0.12f};
        Point b1{center.x - r * 0.18f, center.y + r * 0.42f};
        Point b2{center.x + r * 0.08f, center.y + r * 0.42f};
        Point b3{center.x - r * 0.10f, center.y + r * 0.76f};
        float bw = std::max(1.5f, size * 0.075f);
        c.draw_line(b0, b1, bolt_col, bw);
        c.draw_line(b1, b2, bolt_col, bw);
        c.draw_line(b2, b3, bolt_col, bw);
        return;
    }

    draw_cloud(center, size * 0.72f, cloud_light);
}

void draw_offline_panel(Canvas& c, Rect box, Language lang, SurfaceTheme surface) {
    ThemePalette tp = resolve_theme_palette(surface);
    c.fill_rounded_rect(box, 14, 14, 14, 14, tp.card);
    c.stroke_rounded_rect(box, 14, 14, 14, 14, tp.border, 1.0f);

    float cy = box.y + box.h * 0.5f;
    Point ic{box.x + box.w * 0.5f, cy - 12.0f};
    c.fill_circle(ic, 22.0f, tp.c_amber.with_alpha(0.14f));
    c.stroke_arc({ic.x, ic.y + 8.0f}, 14.0f, -135.0f, 90.0f, tp.muted, 1.8f);
    c.stroke_arc({ic.x, ic.y + 8.0f}, 9.5f, -135.0f, 90.0f, tp.muted, 1.8f);
    c.fill_circle({ic.x, ic.y + 9.0f}, 2.0f, tp.c_amber);
    c.draw_line({ic.x - 11.0f, ic.y + 11.0f}, {ic.x + 11.0f, ic.y - 11.0f}, tp.c_amber, 2.0f);

    draw_text_vcenter(c, tr_text(lang, "Connect to the internet", "İnternete bağlanın"),
                      Rect{box.x + 24.0f, cy + 16.0f, box.w - 48.0f, 22.0f},
                      14.0f, FontWeight::SemiBold, false, tp.text, TextAlign::Center);
    draw_text_vcenter(c, tr_text(lang, "Waiting for network connection...", "Ağ bağlantısı bekleniyor..."),
                      Rect{box.x + 24.0f, cy + 38.0f, box.w - 48.0f, 18.0f},
                      11.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center);
}

void draw_app_badge_fallback(Canvas& c, Rect box, const std::string& name, float radius) {
    static constexpr Color kPalette[6] = {
        Color::rgba(59, 130, 246),
        Color::rgba(168, 85, 247),
        Color::rgba(16, 185, 129),
        Color::rgba(245, 158, 11),
        Color::rgba(236, 72, 153),
        Color::rgba(6, 182, 212),
    };
    unsigned int hash = 0;
    for (unsigned char ch : name) hash = hash * 31u + ch;
    Color bg = kPalette[hash % 6u];
    c.fill_rounded_rect_linear_gradient(
        box, radius, radius, radius, radius,
        {box.x, box.y}, {box.x + box.w, box.y + box.h},
        bg.with_alpha(0.90f), bg.with_alpha(0.55f));
    c.stroke_rounded_rect(box, radius, radius, radius, radius, Color::rgba(255, 255, 255, 0.20f), 1.0f);

    std::string init;
    for (unsigned char ch : name) {
        if (std::isalnum(ch)) {
            init.push_back(static_cast<char>(std::toupper(ch)));
            break;
        }
    }
    if (init.empty()) init = "A";
    draw_text_vcenter(c, init, box, box.h * 0.48f, FontWeight::Bold, false, Color::rgba(255, 255, 255), TextAlign::Center);
}

void draw_nav_icon(Canvas& c, ExpandedTab tab, Point p, float s, Color col) {
    float r = s * 0.40f;
    switch (tab) {
        case ExpandedTab::Home:
            c.draw_line({p.x - r, p.y - r * 0.05f}, {p.x, p.y - r}, col, 1.45f);
            c.draw_line({p.x, p.y - r}, {p.x + r, p.y - r * 0.05f}, col, 1.45f);
            c.draw_line({p.x - r * 0.7f, p.y - r * 0.25f}, {p.x - r * 0.7f, p.y + r * 0.85f}, col, 1.45f);
            c.draw_line({p.x + r * 0.7f, p.y - r * 0.25f}, {p.x + r * 0.7f, p.y + r * 0.85f}, col, 1.45f);
            c.draw_line({p.x - r * 0.7f, p.y + r * 0.85f}, {p.x + r * 0.7f, p.y + r * 0.85f}, col, 1.45f);
            break;
        case ExpandedTab::Apps:
            draw_icon_apps_grid(c, p, s, col);
            break;
        case ExpandedTab::Music:
            c.fill_circle({p.x - r * 0.45f, p.y + r * 0.55f}, r * 0.28f, col);
            c.fill_circle({p.x + r * 0.5f, p.y + r * 0.42f}, r * 0.28f, col);
            c.draw_line({p.x - r * 0.22f, p.y + r * 0.5f}, {p.x - r * 0.22f, p.y - r * 0.7f}, col, 1.35f);
            c.draw_line({p.x + r * 0.73f, p.y + r * 0.38f}, {p.x + r * 0.73f, p.y - r * 0.85f}, col, 1.35f);
            c.draw_line({p.x - r * 0.22f, p.y - r * 0.7f}, {p.x + r * 0.73f, p.y - r * 0.85f}, col, 1.7f);
            break;
        case ExpandedTab::Piko:
            c.stroke_rounded_rect(Rect{p.x - r, p.y - r * 0.72f, r * 2.0f, r * 1.44f}, 3.5f, 3.5f, 3.5f, 3.5f, col, 1.35f);
            c.fill_circle({p.x - r * 0.36f, p.y}, 1.3f, col);
            c.fill_circle({p.x + r * 0.36f, p.y}, 1.3f, col);
            break;
        case ExpandedTab::Clock:
            c.stroke_circle(p, r * 0.85f, col, 1.35f);
            c.draw_line(p, {p.x, p.y - r * 0.45f}, col, 1.35f);
            c.draw_line(p, {p.x + r * 0.35f, p.y + r * 0.1f}, col, 1.35f);
            break;
        case ExpandedTab::Modes:
            c.stroke_arc(p, r * 0.78f, 35.0f, 220.0f, col, 1.4f);
            c.stroke_arc({p.x + r * 0.36f, p.y - r * 0.24f}, r * 0.62f, 80.0f, 125.0f, col, 1.3f);
            break;
        case ExpandedTab::Clips:
            c.stroke_rounded_rect(Rect{p.x - r * 0.7f, p.y - r * 0.75f, r * 1.4f, r * 1.65f}, 2.2f, 2.2f, 2.2f, 2.2f, col, 1.3f);
            c.draw_line({p.x - r * 0.3f, p.y - r * 0.75f}, {p.x + r * 0.3f, p.y - r * 0.75f}, col, 2.0f);
            break;
        case ExpandedTab::Tray:
            c.stroke_rounded_rect(Rect{p.x - r * 0.85f, p.y - r * 0.45f, r * 1.7f, r * 1.25f}, 2.2f, 2.2f, 2.2f, 2.2f, col, 1.3f);
            c.draw_line({p.x - r * 0.55f, p.y - r * 0.75f}, {p.x + r * 0.1f, p.y - r * 0.75f}, col, 1.3f);
            break;
        case ExpandedTab::Calendar:
            c.stroke_rounded_rect(Rect{p.x - r * 0.85f, p.y - r * 0.65f, r * 1.7f, r * 1.5f}, 2.2f, 2.2f, 2.2f, 2.2f, col, 1.3f);
            c.draw_line({p.x - r * 0.85f, p.y - r * 0.2f}, {p.x + r * 0.85f, p.y - r * 0.2f}, col, 1.1f);
            break;
        case ExpandedTab::Mail:
            c.stroke_rounded_rect(Rect{p.x - r * 0.9f, p.y - r * 0.62f, r * 1.8f, r * 1.24f}, 2.2f, 2.2f, 2.2f, 2.2f, col, 1.3f);
            c.draw_line({p.x - r * 0.85f, p.y - r * 0.5f}, {p.x, p.y + r * 0.1f}, col, 1.2f);
            c.draw_line({p.x + r * 0.85f, p.y - r * 0.5f}, {p.x, p.y + r * 0.1f}, col, 1.2f);
            break;
        case ExpandedTab::Weather:
            c.stroke_circle({p.x + r * 0.34f, p.y - r * 0.30f}, r * 0.34f, col, 1.2f);
            c.stroke_rounded_rect(Rect{p.x - r * 0.82f, p.y - r * 0.10f, r * 1.48f, r * 0.82f}, 3.0f, 3.0f, 3.0f, 3.0f, col, 1.3f);
            break;
        case ExpandedTab::Settings:
            c.fill_circle({p.x - r * 0.65f, p.y}, 1.4f, col);
            c.fill_circle({p.x, p.y}, 1.4f, col);
            c.fill_circle({p.x + r * 0.65f, p.y}, 1.4f, col);
            break;
    }
}

void draw_bouncing_dots(Canvas& c, Point center, float dot_r, float spacing, double anim_t, Color col) {
    for (int i = 0; i < 3; ++i) {
        float phase = static_cast<float>(anim_t) * 6.5f - static_cast<float>(i) * 0.85f;
        float wave = 0.5f + 0.5f * std::sin(phase);
        float r = dot_r * (0.78f + 0.34f * wave);
        float y_off = -dot_r * 0.55f * std::max(0.0f, std::sin(phase));
        c.fill_circle({center.x + static_cast<float>(i - 1) * spacing, center.y + y_off},
                      r, col.with_alpha(0.55f + 0.45f * wave));
    }
}

void draw_top_nav_bar(Canvas& c, const AppState& s, Rect pill, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);

    int order[11];
    for (int i = 0; i < 11; ++i) order[i] = s.settings.tab_order[i];
    sanitize_tab_order(order);

    ExpandedTab ordered[12];
    for (int i = 0; i < 11; ++i) ordered[i] = static_cast<ExpandedTab>(order[i]);
    ordered[11] = ExpandedTab::Settings;

    float tab_w[12];
    float total_w = 0.0f;
    for (int i = 0; i < 12; ++i) {
        bool is_set = (ordered[i] == ExpandedTab::Settings);
        if (s.active_tab == ordered[i] && !is_set) {
            const char* lbl = tab_label(ordered[i], lang);
            float tw = c.measure_text_width(lbl, 11.0f, FontWeight::SemiBold, false);
            tab_w[i] = std::max(62.0f, std::min(112.0f, 35.0f + tw));
        } else {
            tab_w[i] = 28.0f;
        }
        total_w += tab_w[i];
    }

    const float pad_x = 18.0f;
    const float avail_w = pill.w - pad_x * 2.0f;
    const float gap = std::max(2.0f, (avail_w - total_w) / 11.0f);

    float x = pill.x + pad_x;
    const float y = pill.y + 10.0f;
    const float h = 26.0f;
    const float hit_y = pill.y + 2.0f;
    const float hit_h = 40.0f;
    float prev_hit_right = pill.x + 4.0f;

    for (int i = 0; i < 12; ++i) {
        ExpandedTab tab = ordered[i];
        bool is_set = (tab == ExpandedTab::Settings);
        bool active = (s.active_tab == tab);
        bool hov = (!active && s.hovered_action == HitAction::SelectTab &&
                    s.hovered_param == static_cast<int>(tab));
        float w = tab_w[i];
        Rect r{x, y, w, h};
        if (active && !is_set) {
            const char* label = tab_label(tab, lang);
            c.fill_rounded_rect(r, h * 0.5f, h * 0.5f, h * 0.5f, h * 0.5f, tp.nav_active_bg);
            c.stroke_rounded_rect(r, h * 0.5f, h * 0.5f, h * 0.5f, h * 0.5f, tp.border_strong, 1.0f);
            draw_nav_icon(c, tab, {r.x + 16.0f, r.y + h * 0.5f}, 13.0f, tp.text);
            draw_text_vcenter(c, label, Rect{r.x + 27.0f, r.y, r.w - 33.0f, h}, 11.0f, FontWeight::SemiBold, false, tp.text);
        } else {
            if (active) {
                c.fill_rounded_rect(r, h * 0.5f, h * 0.5f, h * 0.5f, h * 0.5f, tp.nav_active_bg);
                c.stroke_rounded_rect(r, h * 0.5f, h * 0.5f, h * 0.5f, h * 0.5f, tp.border_strong, 1.0f);
            } else if (hov) {
                Rect hr{r.x - 1.0f, r.y - 1.0f, r.w + 2.0f, r.h + 2.0f};
                c.fill_rounded_rect(hr, (h + 2.0f) * 0.5f, (h + 2.0f) * 0.5f, (h + 2.0f) * 0.5f, (h + 2.0f) * 0.5f,
                                    tp.nav_hover_bg);
            }
            draw_nav_icon(c, tab, {r.x + w * 0.5f, r.y + h * 0.5f}, is_set ? 14.0f : 13.5f,
                          (active || hov) ? tp.text : tp.nav_muted);
        }

        float hit_left = prev_hit_right;
        float hit_right = (i == 11) ? (pill.x + pill.w - 4.0f) : (x + w + gap * 0.5f);
        add_hit(out_hits, Rect{hit_left, hit_y, std::max(28.0f, hit_right - hit_left), hit_h},
                HitAction::SelectTab, static_cast<int>(tab));
        prev_hit_right = hit_right;
        x += w + gap;
    }
}

void draw_tab_apps(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    int max_cap = sanitize_apps_max_count(s.settings.apps_max_count);

    std::vector<int> visible_indices;
    for (int i = 0; i < static_cast<int>(s.apps.size()); ++i) {
        if (!s.apps[i].hidden) visible_indices.push_back(i);
    }

    draw_text_vcenter(c, tr_text(lang, "Apps", "Uygulamalar"), Rect{content.x, content.y, 110.0f, 20.0f},
                      13.0f, FontWeight::SemiBold, false, tp.text);
    int shown_cnt = std::min(max_cap, static_cast<int>(visible_indices.size()));
    std::string sub;
    if (s.apps_loading) {
        sub = tr_text(lang, "Scanning...", "Taranıyor...");
    } else if (static_cast<int>(visible_indices.size()) > max_cap) {
        sub = std::to_string(shown_cnt) + "/" + std::to_string(visible_indices.size()) + " " +
              tr_text(lang, "apps", "uygulama");
    } else {
        sub = std::to_string(visible_indices.size()) + " " + tr_text(lang, "apps", "uygulama");
    }
    draw_text_vcenter(c, sub, Rect{content.x + 100.0f, content.y, 160.0f, 20.0f},
                      11.0f, FontWeight::Regular, false, tp.muted);

    Rect r_add{content.x + content.w - 76.0f, content.y - 1.0f, 76.0f, 22.0f};
    draw_pill_btn(c, r_add, tr_text(lang, "+ Add", "+ Ekle"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
    add_hit(out_hits, r_add, HitAction::AddAppPicker);

    if (visible_indices.empty()) {
        Rect emp{content.x, content.y + 30.0f, content.w, content.h - 32.0f};
        c.fill_rounded_rect(emp, 14, 14, 14, 14, tp.card);
        c.stroke_rounded_rect(emp, 14, 14, 14, 14, tp.border, 1.0f);
        draw_text_vcenter(c, tr_text(lang, "No apps listed yet", "Henüz uygulama eklenmedi"),
                          Rect{emp.x, emp.y + 26.0f, emp.w, 20.0f}, 13.0f, FontWeight::SemiBold, false, tp.text, TextAlign::Center);
        draw_text_vcenter(c, tr_text(lang, "Add your favorite apps or scan the PC for frequent ones.",
                                     "Sık kullandığınız uygulamaları tarayın veya kendiniz ekleyin."),
                          Rect{emp.x + 24.0f, emp.y + 48.0f, emp.w - 48.0f, 18.0f}, 11.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center);
        Rect r_emp_add{emp.x + emp.w * 0.5f - 58.0f, emp.y + 76.0f, 116.0f, 28.0f};
        draw_pill_btn(c, r_emp_add, tr_text(lang, "+ Add App", "+ Uygulama Ekle"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 11.0f);
        add_hit(out_hits, r_emp_add, HitAction::AddAppPicker);
        return;
    }

    const int rows = max_cap / 4;
    const float gap = (rows >= 4) ? 8.0f : 10.0f;
    const float tw = (content.w - gap * 3.0f) / 4.0f;
    const float th = std::min(68.0f, (content.h - 34.0f - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows));
    const float start_y = content.y + 30.0f;

    for (int slot = 0; slot < shown_cnt; ++slot) {
        const AppEntry& app = s.apps[visible_indices[slot]];
        int row = slot / 4;
        int col = slot % 4;
        Rect rt{content.x + static_cast<float>(col) * (tw + gap),
                start_y + static_cast<float>(row) * (th + gap),
                tw, th};
        bool hov = (s.hovered_action == HitAction::LaunchApp && s.hovered_param == slot);
        c.fill_rounded_rect(rt, 13, 13, 13, 13, hov ? tp.card_hover : tp.card);
        c.stroke_rounded_rect(rt, 13, 13, 13, 13,
                              hov ? tp.border_strong : tp.border, 1.0f);

        Rect icon_box{rt.x + 11.0f, rt.y + (th - 32.0f) * 0.5f, 32.0f, 32.0f};
        if (!c.draw_file_icon(app.path, icon_box, 8.0f)) {
            draw_app_badge_fallback(c, icon_box, app.name, 8.0f);
        }

        if (app.pinned) {
            draw_text_vcenter(c, app.name, Rect{rt.x + 50.0f, rt.y + th * 0.5f - 17.0f, rt.w - 76.0f, 16.0f},
                              11.5f, FontWeight::SemiBold, false, tp.text);
            draw_text_vcenter(c, tr_text(lang, "Pinned", "Sabitli"), Rect{rt.x + 50.0f, rt.y + th * 0.5f + 1.0f, rt.w - 76.0f, 14.0f},
                              9.5f, FontWeight::Medium, false, tp.c_amber);
        } else {
            draw_text_vcenter(c, app.name, Rect{rt.x + 50.0f, rt.y, rt.w - 76.0f, th},
                              11.5f, FontWeight::SemiBold, false, tp.text);
        }

        add_hit(out_hits, Rect{rt.x, rt.y, rt.w - 23.0f, rt.h}, HitAction::LaunchApp, slot);

        // Pushpin (raptiye, top right) and remove "×" (bottom right)
        Rect r_pin{rt.x + rt.w - 23.0f, rt.y + 3.0f, 20.0f, 20.0f};
        bool pin_hov = (s.hovered_action == HitAction::TogglePinApp && s.hovered_param == slot);
        draw_icon_pin(c, {r_pin.x + 10.0f, r_pin.y + 10.0f}, 12.0f,
                      app.pinned ? tp.c_amber : (pin_hov ? tp.text.with_alpha(0.85f) : tp.text.with_alpha(0.36f)),
                      app.pinned);
        add_hit(out_hits, r_pin, HitAction::TogglePinApp, slot);

        Rect r_rm{rt.x + rt.w - 22.0f, rt.y + rt.h - 22.0f, 18.0f, 18.0f};
        draw_text_vcenter(c, "×", r_rm, 11.5f, FontWeight::Bold, false, tp.text.with_alpha(0.38f), TextAlign::Center);
        add_hit(out_hits, r_rm, HitAction::HideApp, slot);
    }
}

namespace {

Color neon_pair_primary(const Settings& s, bool light, Color fallback_dark, Color fallback_light) {
    if (s.use_custom_accent) {
        Color c = resolve_accent_color(s);
        return light ? Color::lerp(c, Color::rgba(20, 20, 30), 0.22f) : c;
    }
    return light ? fallback_light : fallback_dark;
}

void draw_neon_card(
    Canvas& c,
    Rect r,
    float rad,
    Color base_fill,
    Color neon1,
    Color neon2,
    bool light,
    bool strong_glow = true) {
    if (strong_glow) {
        c.fill_rounded_rect(r.inset(-2.0f, -2.0f), rad + 2.0f, rad + 2.0f, rad + 2.0f, rad + 2.0f,
                            neon1.with_alpha(light ? 0.12f : 0.20f));
    }
    c.fill_rounded_rect_linear_gradient(
        r, rad, rad, rad, rad,
        {r.x, r.y}, {r.x + r.w, r.y + r.h},
        Color::lerp(base_fill, neon1, light ? 0.08f : 0.14f),
        Color::lerp(base_fill, neon2, light ? 0.05f : 0.08f));
    c.fill_radial_glow({r.x + r.w * 0.22f, r.y + r.h * 0.24f}, std::max(r.w, r.h) * 0.65f,
                       neon1.with_alpha(light ? 0.11f : 0.18f), Color{0, 0, 0, 0});
    c.stroke_rounded_rect(r.inset(-0.5f, -0.5f), rad + 0.5f, rad + 0.5f, rad + 0.5f, rad + 0.5f,
                          neon1.with_alpha(light ? 0.24f : 0.34f), 2.8f);
    c.stroke_rounded_rect(r, rad, rad, rad, rad, neon1.with_alpha(light ? 0.85f : 0.92f), 1.3f);
    float strip_w = std::max(12.0f, r.w - 36.0f);
    c.fill_rounded_rect_linear_gradient(
        Rect{r.x + 18.0f, r.y + 1.0f, strip_w, 2.0f}, 1.0f, 1.0f, 1.0f, 1.0f,
        {r.x + 18.0f, r.y + 1.0f}, {r.x + 18.0f + strip_w, r.y + 1.0f},
        neon1.with_alpha(0.90f), neon2.with_alpha(0.90f));
}

void draw_neon_circle(Canvas& c, Point center, float radius, Color fill, Color neon, bool light) {
    c.fill_radial_glow(center, radius * 1.38f, neon.with_alpha(light ? 0.18f : 0.30f), Color{0, 0, 0, 0});
    c.fill_circle(center, radius, fill);
    c.stroke_circle(center, radius, neon.with_alpha(light ? 0.25f : 0.36f), 3.4f);
    c.stroke_circle(center, radius, neon.with_alpha(0.95f), 1.4f);
}

void draw_neon_line(Canvas& c, Point a, Point b, Color neon, float w, bool light) {
    c.draw_line(a, b, neon.with_alpha(light ? 0.24f : 0.38f), w * 2.8f);
    c.draw_line(a, b, neon, w);
}

} // namespace

void draw_home_look_picker(Canvas& c, const AppState& s, Rect area, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) {
        out_metrics->home_looks_max_scroll = 0.0f;
        out_metrics->accent_spectrum_rect = Rect{};
    }
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color accent = resolve_accent_color(s.settings);
    bool neutral = is_neutral_accent(s.settings);

    // Top row: Surface themes (left) + Accent rainbow spectrum (right)
    const char* bg_lbl = tr_text(lang, "Background:", "Arka Plan:");
    float bg_lbl_w = std::min(88.0f, std::max(54.0f, c.measure_text_width(bg_lbl, 10.5f, FontWeight::Medium, false) + 6.0f));
    draw_text_vcenter(c, bg_lbl, Rect{area.x, area.y + 2.0f, bg_lbl_w, 24.0f},
                      10.5f, FontWeight::Medium, false, tp.muted);

    struct SurfOpt { const char* en; const char* tr; Color swatch; };
    const SurfOpt surf_opts[4] = {
        {"Black", "Siyah", Color::rgba(12, 13, 17)},
        {"Dark Gray", "Koyu Gri", Color::rgba(46, 51, 64)},
        {"Warm Sand", "Krem Kum", Color::rgba(235, 224, 205)},
        {"White", "Beyaz", Color::rgba(250, 250, 252)},
    };
    float sx = area.x + bg_lbl_w + 4.0f;
    for (int i = 0; i < 4; ++i) {
        const char* slbl = tr_text(lang, surf_opts[i].en, surf_opts[i].tr);
        float sw_dyn = std::max(50.0f, std::min(90.0f, c.measure_text_width(slbl, 9.5f, FontWeight::SemiBold, false) + 27.0f));
        Rect r_s{sx, area.y + 2.0f, sw_dyn, 24.0f};
        bool on = (static_cast<int>(s.settings.surface_theme) == i);
        c.fill_rounded_rect(r_s, 12.0f, 12.0f, 12.0f, 12.0f, on ? tp.pill_active_bg : tp.pill_bg);
        c.stroke_rounded_rect(r_s, 12.0f, 12.0f, 12.0f, 12.0f, on ? tp.pill_active_bg : tp.border, 1.0f);
        Point sc{r_s.x + 11.0f, r_s.y + 12.0f};
        c.fill_circle(sc, 5.0f, surf_opts[i].swatch);
        c.stroke_circle(sc, 5.0f, on ? tp.pill_active_text.with_alpha(0.55f) : tp.border_strong, 1.0f);
        draw_text_vcenter(c, slbl,
                          Rect{r_s.x + 19.0f, r_s.y, r_s.w - 23.0f, r_s.h},
                          9.5f, on ? FontWeight::SemiBold : FontWeight::Medium, false,
                          on ? tp.pill_active_text : tp.text);
        add_hit(out_hits, r_s, HitAction::SelectSurfaceTheme, i);
        sx += sw_dyn + 4.0f;
    }

    const char* acc_lbl = tr_text(lang, "Accent:", "Renk:");
    float acc_lbl_w = std::min(76.0f, std::max(38.0f, c.measure_text_width(acc_lbl, 10.0f, FontWeight::Regular, false) + 4.0f));
    float spec_w = std::min(158.0f, std::max(90.0f, (area.x + area.w) - (sx + 10.0f + acc_lbl_w + 34.0f)));
    Rect spec{area.x + area.w - spec_w - 4.0f, area.y + 7.0f, spec_w, 14.0f};
    Point neutral_c{spec.x - 16.0f, area.y + 14.0f};
    draw_text_vcenter(c, acc_lbl, Rect{neutral_c.x - 12.0f - acc_lbl_w, area.y + 2.0f, acc_lbl_w, 24.0f},
                      10.0f, FontWeight::Regular, false, tp.muted, TextAlign::Right);

    c.fill_circle(neutral_c, 6.0f, Color::rgba(46, 48, 58));
    c.stroke_circle(neutral_c, 6.0f, tp.border_strong, 1.0f);
    if (neutral) {
        c.stroke_circle(neutral_c, 8.2f, tp.text, 1.35f);
    }
    add_hit(out_hits, Rect{neutral_c.x - 10.0f, neutral_c.y - 10.0f, 20.0f, 20.0f}, HitAction::SelectAccentTheme, 0);
    c.save();
    c.clip_rounded_rect(spec, 7.0f, 7.0f, 7.0f, 7.0f);
    const int steps = 36;
    float strip_w = spec.w / static_cast<float>(steps);
    for (int k = 0; k < steps; ++k) {
        float hue = (static_cast<float>(k) + 0.5f) / static_cast<float>(steps);
        c.fill_rounded_rect(Rect{spec.x + static_cast<float>(k) * strip_w - 0.3f, spec.y, strip_w + 0.8f, spec.h},
                            0, 0, 0, 0, hsv_to_rgb_color(hue, 0.85f, 0.98f));
    }
    c.restore();
    c.stroke_rounded_rect(spec, 7.0f, 7.0f, 7.0f, 7.0f, tp.border_strong, 1.0f);
    if (s.settings.use_custom_accent) {
        float hx = spec.x + std::max(0.0f, std::min(1.0f, s.settings.custom_accent_hue)) * spec.w;
        c.fill_circle({hx, spec.y + spec.h * 0.5f}, 6.5f, Color::rgba(255, 255, 255));
        c.fill_circle({hx, spec.y + spec.h * 0.5f}, 4.2f, accent);
    }
    if (out_metrics) out_metrics->accent_spectrum_rect = spec;
    const int segs = 24;
    float seg_w = spec.w / static_cast<float>(segs);
    for (int k = 0; k < segs; ++k) {
        int param = (k * 1000) / (segs - 1);
        add_hit(out_hits, Rect{spec.x + static_cast<float>(k) * seg_w, spec.y - 3.0f, seg_w, spec.h + 6.0f},
                HitAction::PickAccentSpectrum, param);
    }

    // Subheader row
    draw_text_vcenter(c, tr_text(lang, "Home Look", "Ana Ekran Görünümü"), Rect{area.x, area.y + 32.0f, 240.0f, 18.0f},
                      11.5f, FontWeight::SemiBold, false, tp.text);
    draw_text_vcenter(c, tr_text(lang, "12 Classic · 12 Neon (scroll)", "12 Klasik · 12 Neon (kaydırın)"),
                      Rect{area.x + area.w - 220.0f, area.y + 32.0f, 220.0f, 18.0f},
                      10.0f, FontWeight::Regular, false, tp.muted, TextAlign::Right);

    const char* names_en[12] = {"Clock", "Summary", "Dials", "All tools", "Zen", "Bento", "Analog", "Horizon", "Pulse", "Atmosphere", "Terminal", "Split Deck"};
    const char* names_tr[12] = {"Saat", "Özet", "Kadranlar", "Kısayollar", "Zen", "Bento", "Analog", "Ufuk", "Nabız", "Atmosfer", "Terminal", "Çift Panel"};

    Rect vp{area.x, area.y + 54.0f, area.w, std::max(60.0f, area.h - 54.0f)};
    const float card_h = 68.0f;
    const float row_gap = 8.0f;
    const float col_gap = 8.0f;
    const float stride_y = card_h + row_gap;
    const float total_h = 8.0f * card_h + 7.0f * row_gap;
    const float max_sc = std::max(0.0f, total_h - vp.h);
    if (out_metrics) out_metrics->home_looks_max_scroll = max_sc;
    float eff_scroll = std::max(0.0f, std::min(s.home_looks_scroll_y, max_sc));
    bool show_sb = (max_sc > 1.0f);
    float grid_w = show_sb ? (vp.w - 10.0f) : vp.w;
    float cw = (grid_w - col_gap * 2.0f) / 3.0f;

    Color n_cyan = neon_pair_primary(s.settings, tp.is_light, Color::rgba(0, 229, 255), Color::rgba(2, 132, 199));
    Color n_pink = Color::rgba(255, 46, 151);
    Color n_purple = Color::rgba(168, 85, 247);
    Color n_green = tp.is_light ? Color::rgba(16, 185, 129) : Color::rgba(16, 245, 160);

    c.save();
    c.clip_rounded_rect(vp, 8.0f, 8.0f, 8.0f, 8.0f);
    for (int idx = 0; idx < 24; ++idx) {
        int row = idx / 3;
        int col = idx % 3;
        int i = idx % 12;
        bool is_neon = (idx >= 12);
        Rect rc{vp.x + static_cast<float>(col) * (cw + col_gap),
                vp.y + static_cast<float>(row) * stride_y - eff_scroll,
                cw, card_h};
        if (rc.y + rc.h < vp.y - 2.0f || rc.y > vp.y + vp.h + 2.0f) continue;

        bool sel = (static_cast<int>(s.settings.home_look) == i && s.settings.home_look_neon == is_neon);
        bool hov = (s.hovered_action == HitAction::SelectHomeLook && s.hovered_param == idx);
        Color ncol = (i % 3 == 0) ? n_cyan : ((i % 3 == 1) ? n_pink : n_purple);

        if (is_neon) {
            draw_neon_card(c, rc, 11.0f, hov ? tp.card_hover : tp.card_alt, ncol, n_pink, tp.is_light, sel);
            if (sel) {
                c.stroke_rounded_rect(rc, 11.0f, 11.0f, 11.0f, 11.0f, tp.text, 1.5f);
            }
        } else {
            c.fill_rounded_rect(rc, 11.0f, 11.0f, 11.0f, 11.0f, sel ? tp.card_hover : (hov ? tp.card_hover : tp.card_alt));
            c.stroke_rounded_rect(rc, 11.0f, 11.0f, 11.0f, 11.0f,
                                  sel ? (neutral ? tp.text : accent.with_alpha(0.90f)) : tp.border,
                                  sel ? 1.6f : 1.0f);
        }

        Color p_txt = tp.text;
        Color p_mut = tp.muted;
        Color p_acc = is_neon ? ncol : tp.c_cyan;
        Color p_blk = is_neon ? ncol.with_alpha(0.28f)
                            : (tp.is_light ? tp.pill_bg : tp.text.with_alpha(0.14f));

        if (i == 0) {
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 12.0f, rc.y + 10.0f, 48.0f, 18.0f}, 11.5f, FontWeight::Bold, false, p_txt);
            draw_eye_disc(c, {rc.x + rc.w * 0.56f, rc.y + 22.0f}, 16.0f, MascotMood::Idle, false, {0, 0}, 0.0, true, s.settings.surface_theme);
            c.draw_line({rc.x + rc.w * 0.72f, rc.y + 17.0f}, {rc.x + rc.w - 12.0f, rc.y + 17.0f}, p_mut, 1.8f);
            c.draw_line({rc.x + rc.w * 0.72f, rc.y + 25.0f}, {rc.x + rc.w - 16.0f, rc.y + 25.0f}, p_acc, 1.8f);
        } else if (i == 1) {
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 12.0f, rc.y + 10.0f, 46.0f, 18.0f}, 11.0f, FontWeight::Bold, false, p_txt);
            draw_eye_disc(c, {rc.x + rc.w * 0.52f, rc.y + 22.0f}, 15.0f, MascotMood::Idle, false, {0, 0}, 0.0, true, s.settings.surface_theme);
            for (int r = 0; r < 3; ++r) {
                c.fill_rounded_rect(Rect{rc.x + rc.w * 0.70f, rc.y + 9.0f + static_cast<float>(r) * 9.0f, 28.0f, 6.0f},
                                    2.0f, 2.0f, 2.0f, 2.0f, p_blk);
            }
        } else if (i == 2) {
            for (int d = 0; d < 3; ++d) {
                Point dc{rc.x + rc.w * 0.25f + static_cast<float>(d) * (rc.w * 0.25f), rc.y + 22.0f};
                c.stroke_circle(dc, 10.5f, (d == 2 || is_neon) ? p_acc : tp.border_strong, is_neon ? 1.8f : 1.4f);
            }
        } else if (i == 3) {
            float sx0 = rc.x + (rc.w - 94.0f) * 0.5f;
            for (int r = 0; r < 2; ++r) {
                for (int k = 0; k < 4; ++k) {
                    c.fill_rounded_rect(Rect{sx0 + static_cast<float>(k) * 25.0f,
                                             rc.y + 9.0f + static_cast<float>(r) * 14.0f, 20.0f, 11.0f},
                                        3.0f, 3.0f, 3.0f, 3.0f, p_blk);
                }
            }
        } else if (i == 4) {
            draw_eye_disc(c, {rc.x + rc.w * 0.5f, rc.y + 11.0f}, 10.0f, MascotMood::Idle, false, {0, 0}, 0.0, false, s.settings.surface_theme);
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 12.0f, rc.y + 18.0f, rc.w - 24.0f, 18.0f}, 13.0f, FontWeight::Bold, false, is_neon ? ncol : p_txt, TextAlign::Center);
        } else if (i == 5) {
            c.fill_rounded_rect(Rect{rc.x + 14.0f, rc.y + 9.0f, 44.0f, 26.0f}, 4, 4, 4, 4, p_blk);
            c.fill_rounded_rect(Rect{rc.x + 64.0f, rc.y + 9.0f, 56.0f, 26.0f}, 4, 4, 4, 4, p_blk);
            c.fill_rounded_rect(Rect{rc.x + 126.0f, rc.y + 9.0f, rc.w - 140.0f, 12.0f}, 3, 3, 3, 3, p_blk);
            c.fill_rounded_rect(Rect{rc.x + 126.0f, rc.y + 23.0f, rc.w - 140.0f, 12.0f}, 3, 3, 3, 3, p_blk);
        } else if (i == 6) {
            Point ac{rc.x + 34.0f, rc.y + 22.0f};
            c.stroke_circle(ac, 11.0f, is_neon ? ncol : tp.border_strong, 1.3f);
            c.draw_line(ac, {ac.x, ac.y - 6.0f}, p_txt, 1.3f);
            c.draw_line(ac, {ac.x + 5.0f, ac.y + 2.0f}, p_acc, 1.2f);
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 54.0f, rc.y + 13.0f, 54.0f, 18.0f}, 11.0f, FontWeight::Bold, false, p_txt);
            draw_eye_disc(c, {rc.x + rc.w - 28.0f, rc.y + 22.0f}, 14.0f, MascotMood::Idle, false, {0, 0}, 0.0, true, s.settings.surface_theme);
        } else if (i == 7) {
            c.fill_rounded_rect_linear_gradient(
                Rect{rc.x + 14.0f, rc.y + 7.0f, rc.w - 28.0f, 2.0f}, 1, 1, 1, 1,
                {rc.x + 14.0f, rc.y + 7.0f}, {rc.x + rc.w - 14.0f, rc.y + 7.0f},
                p_acc.with_alpha(is_neon ? 0.85f : 0.20f), n_pink.with_alpha(0.95f));
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 14.0f, rc.y + 14.0f, 50.0f, 16.0f}, 12.0f, FontWeight::Bold, false, p_txt);
            c.fill_rounded_rect(Rect{rc.x + 70.0f, rc.y + 13.0f, 52.0f, 18.0f}, 4, 4, 4, 4, p_blk);
            c.fill_rounded_rect(Rect{rc.x + 128.0f, rc.y + 13.0f, rc.w - 142.0f, 18.0f}, 4, 4, 4, 4, p_blk);
            c.fill_rounded_rect(Rect{rc.x + 14.0f, rc.y + 34.0f, rc.w - 28.0f, 10.0f}, 4, 4, 4, 4, p_blk);
        } else if (i == 8) {
            for (int b = 0; b < 8; ++b) {
                float bh = 7.0f + ((b * 7 + 3) % 15);
                float bx = rc.x + 18.0f + static_cast<float>(b) * 8.0f;
                c.fill_rounded_rect(Rect{bx, rc.y + 32.0f - bh, 4.5f, bh}, 2, 2, 2, 2,
                                    b % 2 == 0 ? n_pink : n_cyan);
            }
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 92.0f, rc.y + 14.0f, rc.w - 104.0f, 18.0f},
                              11.5f, FontWeight::Bold, false, p_txt, TextAlign::Right);
        } else if (i == 9) {
            draw_weather_icon(c, s.weather.loaded ? s.weather.weather_code : 1, {rc.x + 34.0f, rc.y + 22.0f}, 24.0f, tp.is_light);
            std::string t_p = s.weather.loaded ? (std::to_string(s.weather.current_temp) + "°") : "21°";
            draw_text_vcenter(c, t_p, Rect{rc.x + 56.0f, rc.y + 12.0f, 44.0f, 20.0f}, 14.0f, FontWeight::Bold, false, p_txt);
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 104.0f, rc.y + 13.0f, rc.w - 116.0f, 18.0f},
                              11.0f, FontWeight::SemiBold, false, p_mut, TextAlign::Right);
        } else if (i == 10) {
            c.fill_rounded_rect(Rect{rc.x + 12.0f, rc.y + 8.0f, rc.w - 24.0f, 34.0f}, 5, 5, 5, 5, tp.input_bg);
            draw_text_vcenter(c, "> status _", Rect{rc.x + 18.0f, rc.y + 10.0f, rc.w - 36.0f, 14.0f},
                              9.5f, FontWeight::SemiBold, true, is_neon ? n_green : tp.c_green);
            c.draw_line({rc.x + 18.0f, rc.y + 29.0f}, {rc.x + rc.w - 42.0f, rc.y + 29.0f}, tp.border_strong, 2.0f);
        } else {
            draw_text_vcenter(c, s.clock_text, Rect{rc.x + 16.0f, rc.y + 13.0f, 70.0f, 20.0f}, 13.5f, FontWeight::Bold, false, p_txt);
            for (int t = 0; t < 4; ++t) {
                int tr = t / 2, tc = t % 2;
                c.fill_rounded_rect(Rect{rc.x + rc.w - 64.0f + static_cast<float>(tc) * 24.0f,
                                         rc.y + 9.0f + static_cast<float>(tr) * 14.0f, 20.0f, 11.0f},
                                    3, 3, 3, 3, (t == 0 || is_neon) ? p_acc.with_alpha(0.35f) : p_blk);
            }
        }

        std::string lbl = tr_text(lang, names_en[i], names_tr[i]);
        if (is_neon) lbl += " (Neon)";
        draw_text_vcenter(c, lbl,
                          Rect{rc.x + 8.0f, rc.y + rc.h - 21.0f, rc.w - 16.0f, 16.0f},
                          9.8f, FontWeight::SemiBold, false, sel ? p_txt : (is_neon ? ncol : p_mut), TextAlign::Center);
        float hy0 = std::max(rc.y, vp.y);
        float hy1 = std::min(rc.y + rc.h, vp.y + vp.h);
        if (hy1 - hy0 >= 6.0f) {
            add_hit(out_hits, Rect{rc.x, hy0, rc.w, hy1 - hy0}, HitAction::SelectHomeLook, idx);
        }
    }
    if (eff_scroll > 2.0f) {
        c.fill_rounded_rect_linear_gradient(
            Rect{vp.x, vp.y, grid_w, 10.0f}, 0, 0, 0, 0,
            {vp.x, vp.y}, {vp.x, vp.y + 10.0f},
            tp.card.with_alpha(0.86f), tp.card.with_alpha(0.0f));
    }
    if (eff_scroll < max_sc - 2.0f) {
        c.fill_rounded_rect_linear_gradient(
            Rect{vp.x, vp.y + vp.h - 10.0f, grid_w, 10.0f}, 0, 0, 0, 0,
            {vp.x, vp.y + vp.h - 10.0f}, {vp.x, vp.y + vp.h},
            tp.card.with_alpha(0.0f), tp.card.with_alpha(0.86f));
    }
    c.restore();

    if (show_sb) {
        Rect track{vp.x + vp.w - 4.0f, vp.y + 4.0f, 3.0f, vp.h - 8.0f};
        c.fill_rounded_rect(track, 1.5f, 1.5f, 1.5f, 1.5f, tp.scroll_track);
        float ratio = vp.h / std::max(vp.h + 1.0f, total_h);
        float thumb_h = std::max(22.0f, track.h * ratio);
        float thumb_y = track.y + (track.h - thumb_h) * (eff_scroll / max_sc);
        c.fill_rounded_rect(Rect{track.x, thumb_y, track.w, thumb_h},
                            1.5f, 1.5f, 1.5f, 1.5f, tp.scroll_thumb);
    }
}

void draw_tab_home(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) {
        out_metrics->home_looks_max_scroll = 0.0f;
        out_metrics->accent_spectrum_rect = Rect{};
    }
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color cyan = tp.c_cyan;
    Color blue = tp.c_blue;
    Color purple = tp.c_purple;
    Color pink = tp.c_pink;
    Color amber = tp.c_amber;
    Color accent = resolve_accent_color(s.settings);
    bool neutral = is_neutral_accent(s.settings);
    bool neon = s.settings.home_look_neon;

    Color n_cyan = neon_pair_primary(s.settings, tp.is_light, Color::rgba(0, 229, 255), Color::rgba(2, 132, 199));
    Color n_pink = tp.is_light ? Color::rgba(219, 39, 119) : Color::rgba(255, 46, 151);
    Color n_purple = tp.is_light ? Color::rgba(124, 58, 237) : Color::rgba(176, 38, 255);
    Color n_green = tp.is_light ? Color::rgba(21, 128, 61) : Color::rgba(16, 245, 160);
    Color n_amber = tp.is_light ? Color::rgba(217, 119, 6) : Color::rgba(251, 191, 36);

    HomeLook look = s.settings.home_look;

    auto active_subline = [&]() -> std::string {
        if (s.settings.weather_enabled && s.weather.loaded) {
            return s.weather.city + " · " + s.weather.summary;
        }
        for (const auto& ev : s.events) {
            if (ev.day_of_month == s.current_day && ev.end_min >= s.current_minute_of_day) {
                int diff = std::max(0, ev.start_min - s.current_minute_of_day);
                return ev.title + std::string(tr_text(lang, " · in ", " · ")) + std::to_string(diff) +
                       " " + tr_text(lang, "min", "dk");
            }
        }
        return tr_text(lang, "No upcoming events", "Yaklaşan etkinlik yok");
    };

    if (look == HomeLook::Zen) {
        if (neon) {
            c.fill_radial_glow({content.x + content.w * 0.5f, content.y + content.h * 0.45f}, 240.0f,
                               n_cyan.with_alpha(tp.is_light ? 0.14f : 0.22f), Color{0, 0, 0, 0});
        }
        Point disc_c{content.x + content.w * 0.5f, content.y + 24.0f};
        if (neon) {
            c.fill_radial_glow(disc_c, 26.0f, n_cyan.with_alpha(0.32f), Color{0, 0, 0, 0});
            c.stroke_circle(disc_c, 18.0f, n_cyan.with_alpha(0.85f), 1.4f);
        }
        draw_eye_disc(c, disc_c, 32.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        add_hit(out_hits, Rect{disc_c.x - 18.0f, disc_c.y - 18.0f, 36.0f, 36.0f}, HitAction::PokeMascot, 0, true);

        draw_text_vcenter(c, s.clock_text, Rect{content.x + 100.0f, content.y + 52.0f, content.w - 200.0f, 58.0f},
                          50.0f, FontWeight::Bold, false, neon ? n_cyan : white, TextAlign::Center);
        draw_text_vcenter(c, s.date_text, Rect{content.x + 100.0f, content.y + 114.0f, content.w - 200.0f, 20.0f},
                          13.0f, FontWeight::Medium, false,
                          neon ? n_pink : (neutral ? white.with_alpha(0.78f) : accent),
                          TextAlign::Center);

        if (s.media.active && !s.media.title.empty()) {
            std::string mline = s.media.title + (s.media.artist.empty() ? "" : (" — " + s.media.artist));
            draw_text_vcenter(c, mline, Rect{content.x + 48.0f, content.y + 144.0f, content.w - 96.0f, 20.0f},
                              11.5f, FontWeight::Medium, false, muted, TextAlign::Center);
            add_hit(out_hits, Rect{content.x + 100.0f, content.y + 140.0f, content.w - 200.0f, 28.0f},
                    HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
        } else {
            Rect r_sub{content.x + 100.0f, content.y + 144.0f, content.w - 200.0f, 20.0f};
            draw_text_vcenter(c, active_subline(), r_sub, 11.5f, FontWeight::Regular, false, muted, TextAlign::Center);
            if (s.settings.weather_enabled && s.weather.loaded) {
                add_hit(out_hits, r_sub, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));
            }
        }
        return;
    }

    if (look == HomeLook::Pulse) {
        Color p_accent = neon ? n_cyan : (neutral ? pink : accent);
        Color p_accent2 = neon ? n_pink : pink;

        Rect lc{content.x, content.y + 4.0f, 404.0f, content.h - 10.0f};
        if (neon) {
            draw_neon_card(c, lc, 16.0f, tp.card, p_accent, p_accent2, tp.is_light, true);
        } else {
            c.fill_rounded_rect(lc, 16, 16, 16, 16, tp.card);
            c.fill_radial_glow({lc.x + 68.0f, lc.y + 38.0f}, 170.0f, p_accent.with_alpha(0.14f), Color{0, 0, 0, 0});
            c.stroke_rounded_rect(lc, 16, 16, 16, 16, s.media.playing ? p_accent.with_alpha(0.35f) : tp.border, 1.0f);
        }

        Rect mart{lc.x + 16.0f, lc.y + 18.0f, 60.0f, 60.0f};
        c.fill_rounded_rect_linear_gradient(mart, 12, 12, 12, 12, {mart.x, mart.y}, {mart.x + mart.w, mart.y + mart.h},
                                            p_accent, n_purple);
        if (s.media.active && s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
            c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), mart, 12.0f);
        }
        c.stroke_rounded_rect(mart, 12, 12, 12, 12, neon ? p_accent.with_alpha(0.8f) : tp.border_strong, 1.0f);

        std::string ttl = s.media.active ? s.media.title : tr_text(lang, "Audio Pulse", "Ses Nabzı");
        std::string art = (s.media.active && !s.media.artist.empty())
                              ? s.media.artist
                              : tr_text(lang, "Start a track in Spotify or browser", "Spotify veya tarayıcıda müzik açın");
        float src_reserve = (s.media.active && !s.media.player.empty()) ? 104.0f : 24.0f;
        draw_text_vcenter(c, ttl, Rect{mart.x + 72.0f, lc.y + 22.0f, lc.w - 94.0f - src_reserve, 22.0f}, 14.5f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, art, Rect{mart.x + 72.0f, lc.y + 46.0f, lc.w - 102.0f, 18.0f}, 11.5f, FontWeight::Regular, false, muted);
        if (s.media.active && !s.media.player.empty()) {
            Rect r_src{lc.x + lc.w - 110.0f, lc.y + 20.0f, 94.0f, 22.0f};
            draw_pill_btn(c, r_src, s.media.player, tp.pill_bg, neon ? p_accent.with_alpha(0.55f) : tp.border, white, 9.5f);
        }

        // Full-width animated equalizer spectrum
        float eq_y = lc.y + lc.h - 30.0f;
        float eq_w = lc.w - 32.0f;
        int nb = 22;
        float bw = (eq_w - static_cast<float>(nb - 1) * 5.0f) / static_cast<float>(nb);
        for (int b = 0; b < nb; ++b) {
            float phase = static_cast<float>(s.elapsed_anim_sec) * (3.6f + 0.35f * (b % 4)) + static_cast<float>(b) * 0.60f;
            float frac = s.media.playing ? (0.28f + 0.72f * (0.5f + 0.5f * std::sin(phase))) : (0.20f + 0.14f * ((b * 3) % 4));
            float bh = 44.0f * frac;
            Color bc = Color::lerp(p_accent, p_accent2, static_cast<float>(b) / static_cast<float>(nb - 1));
            Rect bar_r{lc.x + 16.0f + static_cast<float>(b) * (bw + 5.0f), eq_y - bh, bw, bh};
            if (neon) {
                c.fill_rounded_rect(bar_r.inset(-1.0f, -1.5f), bw * 0.5f, bw * 0.5f, bw * 0.5f, bw * 0.5f, bc.with_alpha(0.28f));
            }
            c.fill_rounded_rect(bar_r, bw * 0.5f, bw * 0.5f, bw * 0.5f, bw * 0.5f, bc);
        }

        Rect pbar{lc.x + 16.0f, lc.y + lc.h - 14.0f, lc.w - 32.0f, 3.0f};
        c.fill_rounded_rect(pbar, 1.5f, 1.5f, 1.5f, 1.5f, tp.border);
        float prog = (s.media.duration_sec > 1.0)
                         ? std::min(1.0f, static_cast<float>(s.media.elapsed_sec / s.media.duration_sec))
                         : (s.media.playing ? 0.5f : 0.0f);
        c.fill_rounded_rect(Rect{pbar.x, pbar.y, pbar.w * prog, pbar.h}, 1.5f, 1.5f, 1.5f, 1.5f, p_accent);
        add_hit(out_hits, lc, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));

        // Right column: Clock, Date, Weather / Timer card
        float rx = lc.x + lc.w + 12.0f;
        float rw = content.x + content.w - rx;
        Rect rc{rx, content.y + 4.0f, rw, content.h - 10.0f};
        if (neon) {
            draw_neon_card(c, rc, 16.0f, tp.card, n_purple, p_accent, tp.is_light, true);
        } else {
            c.fill_rounded_rect(rc, 16, 16, 16, 16, tp.card);
            c.stroke_rounded_rect(rc, 16, 16, 16, 16, tp.border, 1.0f);
        }
        draw_text_vcenter(c, s.clock_text, Rect{rc.x + 16.0f, rc.y + 16.0f, rc.w - 32.0f, 44.0f},
                          38.0f, FontWeight::Bold, false, neon ? n_cyan : white);
        draw_text_vcenter(c, s.date_text, Rect{rc.x + 16.0f, rc.y + 62.0f, rc.w - 32.0f, 18.0f},
                          12.0f, FontWeight::Medium, false, muted);

        Rect r_wt{rc.x + 14.0f, rc.y + rc.h - 46.0f, rc.w - 28.0f, 32.0f};
        c.fill_rounded_rect(r_wt, 10, 10, 10, 10, tp.card_alt);
        if (neon) c.stroke_rounded_rect(r_wt, 10, 10, 10, 10, n_purple.with_alpha(0.55f), 1.0f);
        if (s.settings.weather_enabled && s.weather.loaded) {
            draw_weather_icon(c, s.weather.weather_code, {r_wt.x + 18.0f, r_wt.y + 16.0f}, 18.0f, tp.is_light);
            draw_text_vcenter(c, s.weather.city + " · " + s.weather.summary,
                              Rect{r_wt.x + 34.0f, r_wt.y, r_wt.w - 42.0f, 32.0f}, 11.0f, FontWeight::SemiBold, false, white);
            add_hit(out_hits, r_wt, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));
        } else {
            bool sw = s.stopwatch.running || (s.clock_stopwatch_mode && !s.focus.running);
            draw_nav_icon(c, ExpandedTab::Clock, {r_wt.x + 16.0f, r_wt.y + 16.0f}, 12.0f, p_accent);
            draw_text_vcenter(c, sw ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec),
                              Rect{r_wt.x + 30.0f, r_wt.y, r_wt.w - 38.0f, 32.0f}, 11.5f, FontWeight::SemiBold, true, white);
            add_hit(out_hits, r_wt, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));
        }
        return;
    }

    if (look == HomeLook::Atmosphere) {
        int wc = s.weather.loaded ? s.weather.weather_code : 1;
        Color sky = (wc == 0) ? n_amber : ((wc >= 51) ? n_cyan : n_purple);
        if (!neutral || neon) sky = Color::lerp(sky, neon ? n_cyan : accent, 0.35f);

        Rect wcard{content.x, content.y + 4.0f, 404.0f, content.h - 10.0f};
        if (neon) {
            draw_neon_card(c, wcard, 16.0f, tp.card, sky, n_pink, tp.is_light, true);
        } else {
            c.fill_rounded_rect_linear_gradient(
                wcard, 16, 16, 16, 16, {wcard.x, wcard.y}, {wcard.x + wcard.w, wcard.y + wcard.h},
                Color::lerp(tp.card, sky, 0.16f), tp.card);
            c.stroke_rounded_rect(wcard, 16, 16, 16, 16, sky.with_alpha(0.32f), 1.0f);
        }

        if (!s.is_online && !s.weather.loaded) {
            draw_text_vcenter(c, tr_text(lang, "Connect to the internet", "İnternete bağlanın"),
                              Rect{wcard.x + 16.0f, wcard.y + wcard.h * 0.5f - 10.0f, wcard.w - 32.0f, 20.0f},
                              12.5f, FontWeight::SemiBold, false, amber, TextAlign::Center);
        } else {
            draw_weather_icon(c, wc, {wcard.x + 48.0f, wcard.y + 48.0f}, 54.0f, tp.is_light);
            std::string t_big = s.weather.loaded ? (std::to_string(s.weather.current_temp) + "°") : "--°";
            draw_text_vcenter(c, t_big, Rect{wcard.x + 86.0f, wcard.y + 22.0f, 106.0f, 48.0f}, 40.0f, FontWeight::Bold, false, white);
            draw_text_vcenter(c, s.weather.city.empty() ? s.settings.weather_city : s.weather.city,
                              Rect{wcard.x + 196.0f, wcard.y + 26.0f, wcard.w - 210.0f, 20.0f}, 14.0f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, s.weather.loaded ? s.weather.summary : tr_text(lang, "Syncing...", "Yükleniyor..."),
                              Rect{wcard.x + 196.0f, wcard.y + 48.0f, wcard.w - 210.0f, 16.0f}, 11.5f, FontWeight::Regular, false, muted);

            int nd = std::min(3, static_cast<int>(s.weather.daily.size()));
            float mw = (wcard.w - 40.0f) / 3.0f;
            for (int d = 0; d < nd; ++d) {
                const auto& day = s.weather.daily[d];
                Rect md{wcard.x + 14.0f + static_cast<float>(d) * (mw + 6.0f), wcard.y + wcard.h - 70.0f, mw, 56.0f};
                c.fill_rounded_rect(md, 10, 10, 10, 10, tp.card_alt);
                if (neon) c.stroke_rounded_rect(md, 10, 10, 10, 10, sky.with_alpha(0.45f), 1.0f);
                draw_weather_icon(c, day.weather_code, {md.x + 22.0f, md.y + 28.0f}, 22.0f, tp.is_light);
                draw_text_vcenter(c, tr_text(lang, day.day_label_en.c_str(), day.day_label_tr.c_str()),
                                  Rect{md.x + 40.0f, md.y + 10.0f, md.w - 46.0f, 16.0f}, 10.0f, FontWeight::Medium, false, muted);
                draw_text_vcenter(c, std::to_string(day.temp_max) + "° / " + std::to_string(day.temp_min) + "°",
                                  Rect{md.x + 40.0f, md.y + 28.0f, md.w - 46.0f, 16.0f}, 11.0f, FontWeight::Bold, false, white);
            }
        }
        add_hit(out_hits, wcard, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        float rx = wcard.x + wcard.w + 12.0f;
        float rw = content.x + content.w - rx;
        Rect rcard{rx, content.y + 4.0f, rw, content.h - 10.0f};
        if (neon) {
            draw_neon_card(c, rcard, 16.0f, tp.card, n_cyan, sky, tp.is_light, true);
        } else {
            c.fill_rounded_rect(rcard, 16, 16, 16, 16, tp.card);
            c.stroke_rounded_rect(rcard, 16, 16, 16, 16, tp.border, 1.0f);
        }
        draw_text_vcenter(c, s.clock_text, Rect{rcard.x + 16.0f, rcard.y + 16.0f, rcard.w - 32.0f, 44.0f}, 38.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.date_text, Rect{rcard.x + 16.0f, rcard.y + 62.0f, rcard.w - 32.0f, 18.0f}, 12.0f, FontWeight::Medium, false, muted);

        Rect r_m{rcard.x + 14.0f, rcard.y + rcard.h - 46.0f, rcard.w - 28.0f, 32.0f};
        c.fill_rounded_rect(r_m, 10, 10, 10, 10, tp.card_alt);
        if (neon) c.stroke_rounded_rect(r_m, 10, 10, 10, 10, sky.with_alpha(0.50f), 1.0f);
        if (s.media.active) {
            draw_text_vcenter(c, s.media.title, Rect{r_m.x + 12.0f, r_m.y, r_m.w - 24.0f, 32.0f}, 11.0f, FontWeight::SemiBold, false, white);
            add_hit(out_hits, r_m, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
        } else {
            draw_nav_icon(c, ExpandedTab::Clock, {r_m.x + 16.0f, r_m.y + 16.0f}, 12.0f, sky);
            draw_text_vcenter(c, format_mmss(s.focus.remaining_sec), Rect{r_m.x + 30.0f, r_m.y, r_m.w - 38.0f, 32.0f}, 11.5f, FontWeight::SemiBold, true, white);
            add_hit(out_hits, r_m, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));
        }
        return;
    }

    if (look == HomeLook::Terminal) {
        Color t_col = neon ? neon_pair_primary(s.settings, tp.is_light, n_green, tp.c_green)
                           : (neutral ? tp.c_green : accent);
        Rect term{content.x, content.y + 4.0f, content.w, content.h - 10.0f};
        if (neon) {
            draw_neon_card(c, term, 14.0f, tp.input_bg, t_col, n_cyan, tp.is_light, true);
        } else {
            c.fill_rounded_rect(term, 14, 14, 14, 14, tp.input_bg);
            c.stroke_rounded_rect(term, 14, 14, 14, 14, t_col.with_alpha(0.32f), 1.0f);
        }

        draw_text_vcenter(c, "~/piko ❯ status", Rect{term.x + 14.0f, term.y + 8.0f, 220.0f, 18.0f},
                          11.5f, FontWeight::Bold, true, t_col);
        if (std::fmod(s.elapsed_anim_sec, 1.0) < 0.55) {
            c.fill_rounded_rect(Rect{term.x + 132.0f, term.y + 11.0f, 7.0f, 12.0f}, 1, 1, 1, 1, t_col);
        }
        draw_text_vcenter(c, s.clock_text + " · " + s.date_text,
                          Rect{term.x + term.w - 210.0f, term.y + 8.0f, 196.0f, 18.0f},
                          11.0f, FontWeight::SemiBold, true, white, TextAlign::Right);
        if (neon) {
            draw_neon_line(c, {term.x + 12.0f, term.y + 32.0f}, {term.x + term.w - 12.0f, term.y + 32.0f}, t_col, 1.2f, tp.is_light);
        } else {
            c.draw_line({term.x + 12.0f, term.y + 32.0f}, {term.x + term.w - 12.0f, term.y + 32.0f}, tp.border, 1.0f);
        }

        struct LineRow { const char* key; std::string val; ExpandedTab tab; Color tint; };
        std::string wval = !s.is_online ? tr_text(lang, "offline", "çevrimdışı")
                                        : (s.weather.loaded ? (s.weather.city + " " + s.weather.summary)
                                                            : tr_text(lang, "pending", "bekleniyor"));
        std::string mval = s.media.active ? (s.media.title + (s.media.artist.empty() ? "" : (" - " + s.media.artist)))
                                          : tr_text(lang, "idle", "boşta");
        std::string fval = s.stopwatch.running ? (std::string("stopwatch ") + format_stopwatch(s.stopwatch.elapsed_sec))
                                               : (std::string(s.focus.running ? "running " : "ready ") + format_mmss(s.focus.remaining_sec));
        std::string eval = s.mail.configured ? (std::to_string(s.mail.unread_count) + tr_text(lang, " unread", " okunmamış"))
                                             : tr_text(lang, "not linked", "bağlı değil");
        LineRow rows[4] = {
            {"WEATHER", wval, ExpandedTab::Weather, neon ? n_cyan : cyan},
            {"MEDIA  ", mval, ExpandedTab::Music, neon ? n_pink : pink},
            {"TIMER  ", fval, ExpandedTab::Clock, neon ? n_purple : purple},
            {"MAIL   ", eval, ExpandedTab::Mail, blue},
        };
        for (int i = 0; i < 4; ++i) {
            Rect rr{term.x + 10.0f, term.y + 38.0f + static_cast<float>(i) * 32.0f, term.w - 20.0f, 28.0f};
            bool hov = (s.hovered_action == HitAction::SelectTab && s.hovered_param == static_cast<int>(rows[i].tab));
            if (hov) c.fill_rounded_rect(rr, 7, 7, 7, 7, tp.nav_hover_bg);
            draw_text_vcenter(c, rows[i].key, Rect{rr.x + 8.0f, rr.y, 76.0f, 28.0f}, 11.0f, FontWeight::Bold, true, rows[i].tint);
            draw_text_vcenter(c, rows[i].val, Rect{rr.x + 88.0f, rr.y, rr.w - 116.0f, 28.0f}, 11.0f, FontWeight::Regular, true, white);
            draw_text_vcenter(c, "->", Rect{rr.x + rr.w - 24.0f, rr.y, 18.0f, 28.0f}, 11.0f, FontWeight::Bold, true, muted, TextAlign::Right);
            add_hit(out_hits, rr, HitAction::SelectTab, static_cast<int>(rows[i].tab));
        }
        return;
    }

    if (look == HomeLook::SplitDeck) {
        Color s_accent = neon ? n_cyan : (neutral ? cyan : accent);
        float lw = 320.0f;
        Rect lc{content.x, content.y + 4.0f, lw, content.h - 10.0f};
        if (neon) {
            draw_neon_card(c, lc, 16.0f, tp.card, s_accent, n_pink, tp.is_light, true);
        } else {
            c.fill_rounded_rect(lc, 16, 16, 16, 16, tp.card);
            c.stroke_rounded_rect(lc, 16, 16, 16, 16, tp.border, 1.0f);
        }

        std::string hh = (s.clock_text.size() >= 2) ? s.clock_text.substr(0, 2) : s.clock_text;
        std::string mm = (s.clock_text.size() >= 5) ? s.clock_text.substr(2) : "";
        draw_text_vcenter(c, hh, Rect{lc.x + 18.0f, lc.y + 16.0f, 70.0f, 48.0f}, 42.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, mm, Rect{lc.x + 76.0f, lc.y + 16.0f, 96.0f, 48.0f}, 42.0f, FontWeight::Bold, false, s_accent);
        draw_text_vcenter(c, s.date_text, Rect{lc.x + 20.0f, lc.y + 70.0f, lw - 40.0f, 18.0f}, 12.5f, FontWeight::Medium, false, muted);

        Rect r_np{lc.x + 14.0f, lc.y + lc.h - 48.0f, lw - 28.0f, 32.0f};
        c.fill_rounded_rect(r_np, 10, 10, 10, 10, tp.card_alt);
        if (neon) c.stroke_rounded_rect(r_np, 10, 10, 10, 10, n_pink.with_alpha(0.55f), 1.0f);
        if (s.media.active) {
            draw_text_vcenter(c, s.media.title, Rect{r_np.x + 12.0f, r_np.y, r_np.w - 24.0f, 32.0f}, 11.0f, FontWeight::SemiBold, false, white);
            add_hit(out_hits, r_np, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
        } else {
            draw_text_vcenter(c, tr_text(lang, "Ask Piko →", "Piko'ya sor →"), r_np.inset(12.0f, 0.0f), 11.0f, FontWeight::Medium, false, white);
            add_hit(out_hits, r_np, HitAction::SelectTab, static_cast<int>(ExpandedTab::Piko));
        }

        // Right 2x2 Quick Deck
        float rx = lc.x + lw + 12.0f;
        float rw = content.x + content.w - rx;
        float tw = (rw - 10.0f) * 0.5f;
        float th = (lc.h - 10.0f) * 0.5f;
        struct DeckTile { ExpandedTab tab; const char* title_en; const char* title_tr; std::string val; Color tint; };
        DeckTile deck[4] = {
            {ExpandedTab::Apps, "Apps", "Uygulamalar", std::to_string(s.apps.size()), neon ? n_cyan : cyan},
            {ExpandedTab::Mail, "Mail", "Posta", s.mail.configured ? format_compact_count(s.mail.unread_count, lang) : "-", blue},
            {ExpandedTab::Clock, "Timer", "Sayaç", s.stopwatch.running ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec), neon ? n_purple : purple},
            {ExpandedTab::Weather, "Weather", "Hava", s.weather.loaded ? (std::to_string(s.weather.current_temp) + "°") : "--°", n_amber},
        };
        for (int i = 0; i < 4; ++i) {
            int row = i / 2, col = i % 2;
            Rect rt{rx + static_cast<float>(col) * (tw + 10.0f), lc.y + static_cast<float>(row) * (th + 10.0f), tw, th};
            if (neon) {
                draw_neon_card(c, rt, 14.0f, tp.card, deck[i].tint, s_accent, tp.is_light, false);
            } else {
                c.fill_rounded_rect(rt, 14, 14, 14, 14, tp.card);
                c.stroke_rounded_rect(rt, 14, 14, 14, 14, tp.border, 1.0f);
            }
            draw_nav_icon(c, deck[i].tab, {rt.x + 20.0f, rt.y + 20.0f}, 12.5f, deck[i].tint);
            draw_text_vcenter(c, tr_text(lang, deck[i].title_en, deck[i].title_tr),
                              Rect{rt.x + 34.0f, rt.y + 11.0f, rt.w - 42.0f, 18.0f}, 10.5f, FontWeight::Medium, false, muted);
            draw_text_vcenter(c, deck[i].val, Rect{rt.x + 14.0f, rt.y + th - 32.0f, rt.w - 28.0f, 22.0f},
                              16.5f, FontWeight::Bold, false, white);
            add_hit(out_hits, rt, HitAction::SelectTab, static_cast<int>(deck[i].tab));
        }
        return;
    }

    if (look == HomeLook::Bento) {
        float ch = content.h - 10.0f;

        float w1 = 204.0f;
        float w2 = 232.0f;
        Rect c1{content.x, content.y + 4.0f, w1, ch};
        if (neon) {
            draw_neon_card(c, c1, 15.0f, tp.card, n_cyan, n_purple, tp.is_light, true);
        } else {
            c.fill_rounded_rect(c1, 15, 15, 15, 15, tp.card);
            c.stroke_rounded_rect(c1, 15, 15, 15, 15, tp.border, 1.0f);
        }
        draw_text_vcenter(c, s.clock_text, Rect{c1.x + 16.0f, c1.y + 18.0f, c1.w - 32.0f, 42.0f},
                          36.0f, FontWeight::Bold, false, neon ? n_cyan : white);
        draw_text_vcenter(c, s.date_text, Rect{c1.x + 16.0f, c1.y + 68.0f, c1.w - 32.0f, 20.0f}, 12.5f, FontWeight::SemiBold, false, white);
        Rect r_sub1{c1.x + 16.0f, c1.y + 96.0f, c1.w - 32.0f, 18.0f};
        draw_text_vcenter(c, active_subline(), r_sub1, 11.0f, FontWeight::Regular, false, muted);
        add_hit(out_hits, c1, HitAction::SelectTab, static_cast<int>(ExpandedTab::Calendar));
        if (s.settings.weather_enabled && s.weather.loaded) {
            add_hit(out_hits, r_sub1, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));
        }

        Rect c2{c1.x + c1.w + 10.0f, content.y + 4.0f, w2, ch};
        if (neon) {
            draw_neon_card(c, c2, 15.0f, tp.card, n_pink, n_purple, tp.is_light, true);
        } else {
            c.fill_rounded_rect(c2, 15, 15, 15, 15, tp.card);
            c.stroke_rounded_rect(c2, 15, 15, 15, 15, tp.border, 1.0f);
        }
        Rect mart{c2.x + 14.0f, c2.y + 18.0f, 54.0f, 54.0f};
        c.fill_rounded_rect_linear_gradient(mart, 10, 10, 10, 10, {mart.x, mart.y}, {mart.x + mart.w, mart.y + mart.h},
                                            pink, n_purple);
        if (s.media.active && s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
            c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), mart, 10.0f);
        }
        c.stroke_rounded_rect(mart, 10, 10, 10, 10, tp.border_strong, 1.0f);
        draw_text_vcenter(c, s.media.active ? s.media.title : tr_text(lang, "Nothing playing", "Çalan yok"),
                          Rect{mart.x + 64.0f, c2.y + 22.0f, c2.w - 86.0f, 20.0f}, 13.0f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, (s.media.active && !s.media.artist.empty()) ? s.media.artist : tr_text(lang, "Music", "Müzik"),
                          Rect{mart.x + 64.0f, c2.y + 44.0f, c2.w - 86.0f, 16.0f}, 11.0f, FontWeight::Regular, false, muted);

        Rect r_bp{c2.x + 14.0f, c2.y + c2.h - 42.0f, c2.w - 28.0f, 28.0f};
        std::string b_src = (s.media.active && !s.media.player.empty())
                                ? s.media.player
                                : tr_text(lang, "Open Music →", "Müzik sekmesini aç →");
        draw_pill_btn(c, r_bp, b_src, tp.pill_bg, neon ? n_pink.with_alpha(0.55f) : tp.border, white, 10.5f);
        add_hit(out_hits, c2, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));

        float cx3 = c2.x + c2.w + 10.0f;
        float cw3 = content.x + content.w - cx3;
        float sh = (ch - 10.0f) * 0.5f;
        Rect c3a{cx3, content.y + 4.0f, cw3, sh};
        if (neon) {
            draw_neon_card(c, c3a, 15.0f, tp.card, n_purple, n_cyan, tp.is_light, false);
        } else {
            c.fill_rounded_rect(c3a, 15, 15, 15, 15, tp.card);
            c.stroke_rounded_rect(c3a, 15, 15, 15, 15, tp.border, 1.0f);
        }
        bool show_sw = s.stopwatch.running || (s.clock_stopwatch_mode && !s.focus.running);
        draw_nav_icon(c, ExpandedTab::Clock, {c3a.x + 20.0f, c3a.y + sh * 0.5f}, 13.0f, show_sw ? cyan : purple);
        draw_text_vcenter(c, show_sw ? tr_text(lang, "Stopwatch", "Kronometre") : tr_text(lang, "Timer", "Sayaç"),
                          Rect{c3a.x + 34.0f, c3a.y + 18.0f, cw3 - 46.0f, 16.0f}, 10.5f, FontWeight::Medium, false, muted);
        draw_text_vcenter(c, show_sw ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec),
                          Rect{c3a.x + 34.0f, c3a.y + 38.0f, cw3 - 46.0f, 22.0f}, 15.5f, FontWeight::Bold, true, white);
        add_hit(out_hits, c3a, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));

        Rect c3b{cx3, c3a.y + sh + 10.0f, cw3, sh};
        if (neon) {
            draw_neon_card(c, c3b, 15.0f, tp.card, n_cyan, n_green, tp.is_light, false);
        } else {
            c.fill_rounded_rect(c3b, 15, 15, 15, 15, tp.card);
            c.stroke_rounded_rect(c3b, 15, 15, 15, 15, tp.border, 1.0f);
        }
        int shown = 0;
        for (int i = 0; i < static_cast<int>(s.apps.size()) && shown < 4; ++i) {
            if (s.apps[i].hidden) continue;
            Rect abox{c3b.x + 16.0f + static_cast<float>(shown) * 44.0f, c3b.y + (sh - 34.0f) * 0.5f, 34.0f, 34.0f};
            c.fill_rounded_rect(abox, 8, 8, 8, 8, tp.card_alt);
            if (!c.draw_file_icon(s.apps[i].path, abox.inset(2.0f, 2.0f), 6.0f)) {
                draw_app_badge_fallback(c, abox.inset(2.0f, 2.0f), s.apps[i].name, 6.0f);
            }
            add_hit(out_hits, abox, HitAction::LaunchApp, shown);
            ++shown;
        }
        if (shown == 0) {
            draw_text_vcenter(c, tr_text(lang, "Open Apps →", "Uygulamalar →"), c3b, 11.5f, FontWeight::Medium, false, muted, TextAlign::Center);
            add_hit(out_hits, c3b, HitAction::SelectTab, static_cast<int>(ExpandedTab::Apps));
        }
        return;
    }

    if (look == HomeLook::Analog) {
        Point ac{content.x + 98.0f, content.y + 84.0f};
        float ar = 64.0f;
        if (neon) {
            draw_neon_circle(c, ac, ar, tp.card, n_cyan, tp.is_light);
        } else {
            c.fill_circle(ac, ar, tp.card);
            c.stroke_circle(ac, ar, tp.border_strong, 1.2f);
        }
        for (int i = 0; i < 12; ++i) {
            float rad = static_cast<float>(i * 30 - 90) * 3.14159265f / 180.0f;
            float r0 = (i % 3 == 0) ? (ar - 11.0f) : (ar - 7.0f);
            float r1 = ar - 3.5f;
            c.draw_line({ac.x + std::cos(rad) * r0, ac.y + std::sin(rad) * r0},
                        {ac.x + std::cos(rad) * r1, ac.y + std::sin(rad) * r1},
                        neon ? n_cyan.with_alpha((i % 3 == 0) ? 0.90f : 0.36f)
                             : tp.text.with_alpha((i % 3 == 0) ? 0.55f : 0.22f),
                        (i % 3 == 0) ? 1.6f : 1.0f);
        }
        int hr = (s.current_minute_of_day / 60) % 12;
        int mn = s.current_minute_of_day % 60;
        float h_deg = (static_cast<float>(hr) + static_cast<float>(mn) / 60.0f) * 30.0f - 90.0f;
        float m_deg = static_cast<float>(mn) * 6.0f - 90.0f;
        float s_deg = static_cast<float>(s.current_second) * 6.0f - 90.0f;
        auto polar = [&](float deg, float len) -> Point {
            float r = deg * 3.14159265f / 180.0f;
            return Point{ac.x + std::cos(r) * len, ac.y + std::sin(r) * len};
        };
        c.draw_line(ac, polar(h_deg, 32.0f), white, 2.7f);
        c.draw_line(ac, polar(m_deg, 47.0f), white.with_alpha(0.9f), 1.9f);
        Color sec_col = neon ? n_pink : (neutral ? cyan : accent);
        if (neon) draw_neon_line(c, ac, polar(s_deg, 52.0f), sec_col, 1.3f, tp.is_light);
        else c.draw_line(ac, polar(s_deg, 52.0f), sec_col, 1.2f);
        c.fill_circle(ac, 3.2f, sec_col);
        add_hit(out_hits, Rect{ac.x - ar, ac.y - ar, ar * 2.0f, ar * 2.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));

        float mx = content.x + 190.0f;
        draw_text_vcenter(c, s.clock_text, Rect{mx, content.y + 26.0f, 260.0f, 44.0f},
                          38.0f, FontWeight::Bold, false, neon ? n_cyan : white);
        draw_text_vcenter(c, s.date_text, Rect{mx, content.y + 74.0f, 260.0f, 20.0f}, 13.0f, FontWeight::SemiBold, false, white);
        Rect r_asub{mx, content.y + 98.0f, 270.0f, 18.0f};
        draw_text_vcenter(c, active_subline(), r_asub, 11.5f, FontWeight::Regular, false, muted);
        if (s.settings.weather_enabled && s.weather.loaded) {
            add_hit(out_hits, r_asub, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));
        }
        if (s.media.active && !s.media.title.empty()) {
            std::string ml = s.media.title + (s.media.artist.empty() ? "" : (" · " + s.media.artist));
            draw_text_vcenter(c, ml, Rect{mx, content.y + 123.0f, 270.0f, 20.0f}, 11.5f, FontWeight::Medium, false, white);
            add_hit(out_hits, Rect{mx, content.y + 120.0f, 270.0f, 26.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
        }

        Point disc_c{content.x + content.w - 64.0f, content.y + 84.0f};
        if (neon) {
            c.fill_radial_glow(disc_c, 62.0f, n_pink.with_alpha(0.30f), Color{0, 0, 0, 0});
            c.stroke_circle(disc_c, 47.5f, n_pink.with_alpha(0.85f), 1.6f);
        }
        draw_eye_disc(c, disc_c, 92.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        add_hit(out_hits, Rect{disc_c.x - 46.0f, disc_c.y - 46.0f, 92.0f, 92.0f}, HitAction::PokeMascot, 0, true);
        return;
    }

    if (look == HomeLook::Horizon) {
        Color hcol = neon ? n_cyan : (neutral ? cyan : accent);
        Color hcol2 = neon ? n_pink : (neutral ? purple : Color::lerp(hcol, white, 0.45f));
        Color hmid = Color::lerp(hcol, neon ? hcol2 : white, 0.45f);

        // Top Horizon Beam + soft ambient mist
        c.fill_rounded_rect_linear_gradient(
            Rect{content.x, content.y, content.w, neon ? 34.0f : 22.0f}, 6, 6, 4, 4,
            {content.x, content.y}, {content.x, content.y + (neon ? 34.0f : 22.0f)},
            hcol.with_alpha(neon ? 0.18f : 0.08f), hcol.with_alpha(0.0f));
        float half_bw = content.w * 0.5f;
        float beam_y = content.y + 1.0f;
        if (neon) {
            c.fill_rounded_rect_linear_gradient(
                Rect{content.x, beam_y - 1.5f, content.w, 6.0f}, 3, 3, 3, 3,
                {content.x, beam_y}, {content.x + content.w, beam_y},
                hcol.with_alpha(0.28f), hcol2.with_alpha(0.28f));
        }
        c.fill_rounded_rect_linear_gradient(
            Rect{content.x, beam_y, half_bw, neon ? 2.8f : 2.0f}, 1, 0, 0, 1,
            {content.x, beam_y}, {content.x + half_bw, beam_y},
            hcol.with_alpha(neon ? 0.65f : 0.04f), hmid.with_alpha(0.95f));
        c.fill_rounded_rect_linear_gradient(
            Rect{content.x + half_bw, beam_y, content.w - half_bw, neon ? 2.8f : 2.0f}, 0, 1, 1, 0,
            {content.x + half_bw, beam_y}, {content.x + content.w, beam_y},
            hmid.with_alpha(0.95f), hcol2.with_alpha(neon ? 0.65f : 0.04f));
        c.fill_rounded_rect(Rect{content.x + half_bw - 24.0f, beam_y - 0.5f, 48.0f, 2.5f},
                            1.2f, 1.2f, 1.2f, 1.2f, white.with_alpha(0.32f));

        float row_y = content.y + 14.0f;
        float row_h = content.h - 68.0f;

        // Left: Hero Time & Greeting
        int hr24 = std::max(0, std::min(23, s.current_minute_of_day / 60));
        const char* greet_en = (hr24 < 5 || hr24 >= 22) ? "Good night" : ((hr24 < 12) ? "Good morning" : ((hr24 < 18) ? "Good afternoon" : "Good evening"));
        const char* greet_tr = (hr24 < 5 || hr24 >= 22) ? "İyi geceler" : ((hr24 < 12) ? "Günaydın" : ((hr24 < 18) ? "İyi günler" : "İyi akşamlar"));
        c.fill_circle({content.x + 12.0f, row_y + 18.0f}, 3.0f, hcol);
        draw_text_vcenter(c, tr_text(lang, greet_en, greet_tr), Rect{content.x + 21.0f, row_y + 10.0f, 168.0f, 16.0f},
                          10.5f, FontWeight::SemiBold, false, Color::lerp(muted, hcol, neon ? 0.65f : 0.35f));
        draw_text_vcenter(c, s.clock_text, Rect{content.x + 8.0f, row_y + 30.0f, 186.0f, 52.0f},
                          46.0f, FontWeight::Bold, false, white);
        std::string date_meta = s.date_text;
        if (s.settings.weather_enabled && s.weather.loaded) {
            date_meta += " · " + s.weather.summary;
        }
        Rect r_dm{content.x + 10.0f, row_y + 84.0f, 184.0f, 18.0f};
        draw_text_vcenter(c, date_meta, r_dm, 12.0f, FontWeight::Medium, false, muted);
        if (s.settings.weather_enabled && s.weather.loaded) {
            add_hit(out_hits, r_dm, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));
        }
        c.draw_line({content.x + 198.0f, row_y + 16.0f}, {content.x + 198.0f, row_y + row_h - 16.0f},
                    neon ? hcol.with_alpha(0.35f) : tp.border, 1.0f);

        // Center: Glass Mascot & Live Status Card
        float cx = content.x + 210.0f;
        float cy = row_y + 8.0f;
        float cw = 216.0f;
        float ch = row_h - 16.0f;
        Rect mid_card{cx, cy, cw, ch};
        if (neon) {
            draw_neon_card(c, mid_card, 16.0f, tp.card, hcol, hcol2, tp.is_light, true);
        } else {
            c.fill_rounded_rect_linear_gradient(
                mid_card, 16, 16, 16, 16,
                {mid_card.x, mid_card.y}, {mid_card.x, mid_card.y + mid_card.h},
                tp.card_alt, tp.card);
            c.stroke_rounded_rect(mid_card, 16, 16, 16, 16, tp.border, 1.0f);
            c.draw_line({cx + 18.0f, cy + 1.0f}, {cx + cw - 18.0f, cy + 1.0f}, tp.border_strong, 1.0f);
        }

        Point disc_c{cx + 38.0f, cy + ch * 0.5f};
        c.fill_radial_glow(disc_c, neon ? 48.0f : 42.0f, hcol.with_alpha(neon ? 0.28f : 0.12f), hcol.with_alpha(0.0f));
        c.stroke_circle(disc_c, 26.5f, hcol.with_alpha(neon ? 0.85f : 0.28f), neon ? 1.5f : 1.1f);
        draw_eye_disc(c, disc_c, 50.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
        add_hit(out_hits, Rect{disc_c.x - 27.0f, disc_c.y - 27.0f, 54.0f, 54.0f}, HitAction::PokeMascot, 0, true);

        float tx = cx + 72.0f;
        float tw = cw - 84.0f;
        float mid_top = cy + (ch - 48.0f) * 0.5f;
        draw_text_vcenter(c, active_subline(), Rect{tx, mid_top, tw, 18.0f}, 11.5f, FontWeight::SemiBold, false, white);
        Rect r_stat{tx, mid_top + 24.0f, tw, 24.0f};
        if (s.focus.running || s.stopwatch.running) {
            bool sw = s.stopwatch.running && (s.clock_stopwatch_mode || !s.focus.running);
            Color tc = sw ? cyan : purple;
            c.fill_rounded_rect(r_stat, 12, 12, 12, 12, tc.with_alpha(0.14f));
            c.stroke_rounded_rect(r_stat, 12, 12, 12, 12, tc.with_alpha(0.45f), 1.0f);
            c.fill_circle({r_stat.x + 12.0f, r_stat.y + 12.0f}, 3.0f, tc);
            std::string tm = std::string(sw ? tr_text(lang, "Watch ", "Krono ") : tr_text(lang, "Timer ", "Sayaç ")) +
                             (sw ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec));
            draw_text_vcenter(c, tm, Rect{r_stat.x + 20.0f, r_stat.y, r_stat.w - 26.0f, 24.0f}, 10.5f, FontWeight::SemiBold, true, white);
            add_hit(out_hits, r_stat, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));
        } else if (s.mail.configured) {
            c.fill_rounded_rect(r_stat, 12, 12, 12, 12, blue.with_alpha(0.14f));
            c.stroke_rounded_rect(r_stat, 12, 12, 12, 12, blue.with_alpha(0.45f), 1.0f);
            c.fill_circle({r_stat.x + 12.0f, r_stat.y + 12.0f}, 3.0f, blue);
            std::string m_lbl = (s.mail.today_unread > 0)
                                    ? (std::to_string(s.mail.today_unread) + tr_text(lang, " new today", " yeni posta"))
                                    : (format_compact_count(s.mail.unread_count, lang) + tr_text(lang, " unread", " okunmamış"));
            draw_text_vcenter(c, m_lbl,
                              Rect{r_stat.x + 20.0f, r_stat.y, r_stat.w - 26.0f, 24.0f}, 10.5f, FontWeight::SemiBold, false, white);
            add_hit(out_hits, r_stat, HitAction::SelectTab, static_cast<int>(ExpandedTab::Mail));
        } else {
            c.fill_rounded_rect(r_stat, 12, 12, 12, 12, hcol.with_alpha(0.13f));
            c.stroke_rounded_rect(r_stat, 12, 12, 12, 12, hcol.with_alpha(0.40f), 1.0f);
            draw_text_vcenter(c, tr_text(lang, "Ask Piko →", "Piko'ya sor →"),
                              Rect{r_stat.x + 8.0f, r_stat.y, r_stat.w - 16.0f, 24.0f}, 10.5f, FontWeight::SemiBold, false, white, TextAlign::Center);
            add_hit(out_hits, r_stat, HitAction::SelectTab, static_cast<int>(ExpandedTab::Piko));
        }

        // Right: Glass Now-Playing Card (opens Music tab)
        float mx = cx + cw + 10.0f;
        float my = cy;
        float mw = content.x + content.w - mx;
        float mh = ch;
        Rect mcard{mx, my, mw, mh};
        if (neon) {
            draw_neon_card(c, mcard, 16.0f, tp.card, hcol2, hcol, tp.is_light, true);
        } else {
            c.fill_rounded_rect_linear_gradient(
                mcard, 16, 16, 16, 16,
                {mcard.x, mcard.y}, {mcard.x, mcard.y + mcard.h},
                tp.card_alt, tp.card);
            c.stroke_rounded_rect(mcard, 16, 16, 16, 16,
                                  (s.media.active && s.media.playing) ? pink.with_alpha(0.28f) : tp.border, 1.0f);
            c.draw_line({mx + 18.0f, my + 1.0f}, {mx + mw - 18.0f, my + 1.0f}, tp.border_strong, 1.0f);
        }

        if (s.media.active && !s.media.title.empty()) {
            const float art_y = my + (mh - 54.0f) * 0.5f;
            Rect ma{mx + 12.0f, art_y, 54.0f, 54.0f};
            c.fill_rounded_rect_linear_gradient(ma, 10, 10, 10, 10, {ma.x, ma.y}, {ma.x + ma.w, ma.y + ma.h},
                                                pink, n_purple);
            if (s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
                c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), ma, 10.0f);
            }
            c.stroke_rounded_rect(ma, 10, 10, 10, 10, tp.border_strong, 1.0f);
            const bool has_player = !s.media.player.empty();
            const float title_y = has_player ? (art_y + 1.0f) : (art_y + 8.0f);
            draw_text_vcenter(c, s.media.title, Rect{mx + 74.0f, title_y, mw - 86.0f, 18.0f}, 12.5f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, s.media.artist, Rect{mx + 74.0f, title_y + 20.0f, mw - 86.0f, 15.0f}, 10.5f, FontWeight::Regular, false, muted);
            if (has_player) {
                draw_text_vcenter(c, s.media.player, Rect{mx + 74.0f, title_y + 37.0f, mw - 86.0f, 14.0f}, 9.5f, FontWeight::Medium, false, hcol2);
            }
            add_hit(out_hits, mcard, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
        } else {
            Rect disc{mx + 14.0f, my + (mh - 38.0f) * 0.5f, 38.0f, 38.0f};
            c.fill_rounded_rect(disc, 11, 11, 11, 11, tp.pill_bg);
            c.stroke_rounded_rect(disc, 11, 11, 11, 11, tp.border, 1.0f);
            draw_nav_icon(c, ExpandedTab::Music, {disc.x + 19.0f, disc.y + 19.0f}, 15.0f, pink.with_alpha(0.85f));
            draw_text_vcenter(c, tr_text(lang, "Nothing playing", "Çalan şarkı yok"),
                              Rect{mx + 62.0f, my + 32.0f, mw - 74.0f, 18.0f}, 12.0f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, tr_text(lang, "Open Music →", "Müzik sekmesini aç →"),
                              Rect{mx + 62.0f, my + 52.0f, mw - 74.0f, 16.0f}, 10.0f, FontWeight::Regular, false, muted);
            add_hit(out_hits, mcard, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
        }

        // Bottom Floating Glass Dock (no + button)
        Rect dock{content.x, content.y + content.h - 46.0f, content.w, 44.0f};
        if (neon) {
            draw_neon_card(c, dock, 15.0f, tp.card, hcol, hcol2, tp.is_light, false);
        } else {
            c.fill_rounded_rect(dock, 15, 15, 15, 15, tp.card);
            c.stroke_rounded_rect(dock, 15, 15, 15, 15, tp.border, 1.0f);
            c.draw_line({dock.x + 16.0f, dock.y + 1.0f}, {dock.x + dock.w - 16.0f, dock.y + 1.0f}, tp.border_strong, 1.0f);
        }

        int dock_i = 0;
        for (int i = 0; i < static_cast<int>(s.apps.size()) && dock_i < 10; ++i) {
            if (s.apps[i].hidden) continue;
            bool hov = (s.hovered_action == HitAction::LaunchApp && s.hovered_param == dock_i);
            Rect abox{dock.x + 10.0f + static_cast<float>(dock_i) * 38.0f, dock.y + 6.0f, 32.0f, 32.0f};
            c.fill_rounded_rect(abox, 8, 8, 8, 8, hov ? tp.card_hover : tp.card_alt);
            c.stroke_rounded_rect(abox, 8, 8, 8, 8, (hov || neon) ? hcol.with_alpha(hov ? 0.85f : 0.35f) : tp.border, 1.0f);
            if (!c.draw_file_icon(s.apps[i].path, abox.inset(3.0f, 3.0f), 6.0f)) {
                draw_app_badge_fallback(c, abox.inset(3.0f, 3.0f), s.apps[i].name, 6.0f);
            }
            add_hit(out_hits, abox, HitAction::LaunchApp, dock_i);
            ++dock_i;
        }
        if (dock_i == 0) {
            Rect r_dadd{dock.x + 12.0f, dock.y + 9.0f, 128.0f, 26.0f};
            draw_pill_btn(c, r_dadd, tr_text(lang, "Add app +", "Uygulama ekle +"),
                          tp.pill_bg, tp.border, muted, 10.5f);
            add_hit(out_hits, r_dadd, HitAction::AddAppPicker);
        }

        bool clk_run = s.focus.running || s.stopwatch.running;
        Rect r_clk{dock.x + dock.w - 190.0f, dock.y + 9.0f, 78.0f, 26.0f};
        draw_pill_btn(c, r_clk,
                      clk_run ? (s.stopwatch.running ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec))
                              : tr_text(lang, "Clock", "Saat"),
                      tp.pill_bg,
                      clk_run ? cyan.with_alpha(0.45f) : (neon ? hcol.with_alpha(0.45f) : tp.border),
                      clk_run ? white : muted, 10.5f);
        add_hit(out_hits, r_clk, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));

        Rect r_apps_pill{dock.x + dock.w - 104.0f, dock.y + 9.0f, 96.0f, 26.0f};
        draw_pill_btn(c, r_apps_pill, tr_text(lang, "All Apps →", "Tümü →"),
                      tp.card_alt, neon ? hcol2.with_alpha(0.55f) : tp.border_strong, white, 10.5f);
        add_hit(out_hits, r_apps_pill, HitAction::SelectTab, static_cast<int>(ExpandedTab::Apps));
        return;
    }

    if (look == HomeLook::Dials) {
        float dial_d = 132.0f;
        float gap = 42.0f;
        float x0 = content.x + (content.w - (dial_d * 3.0f + gap * 2.0f)) * 0.5f;
        float cy = content.y + content.h * 0.5f - 2.0f;

        Point c1{x0 + dial_d * 0.5f, cy};
        if (neon) draw_neon_circle(c, c1, dial_d * 0.5f, tp.card, n_pink, tp.is_light);
        else {
            c.fill_circle(c1, dial_d * 0.5f, tp.card);
            c.stroke_circle(c1, dial_d * 0.5f, tp.border, 1.0f);
        }
        Rect mart{c1.x - 16.0f, c1.y - 44.0f, 32.0f, 32.0f};
        c.fill_rounded_rect_linear_gradient(
            mart, 8, 8, 8, 8,
            {mart.x, mart.y}, {mart.x + mart.w, mart.y + mart.h},
            pink, n_purple);
        if (s.media.active && s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
            c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), mart, 8.0f);
        }
        draw_text_vcenter(c, s.media.active ? s.media.title : tr_text(lang, "Music", "Müzik"),
                          Rect{c1.x - 52.0f, c1.y - 4.0f, 104.0f, 18.0f}, 11.5f, FontWeight::SemiBold, false, white, TextAlign::Center);
        draw_text_vcenter(c, s.media.active ? s.media.artist : tr_text(lang, "Idle", "Boşta"),
                          Rect{c1.x - 50.0f, c1.y + 14.0f, 100.0f, 14.0f}, 9.5f, FontWeight::Regular, false, muted, TextAlign::Center);
        std::string dsrc = (s.media.active && !s.media.player.empty()) ? s.media.player : tr_text(lang, "Open →", "Aç →");
        draw_text_vcenter(c, dsrc, Rect{c1.x - 42.0f, c1.y + 33.0f, 84.0f, 15.0f}, 9.5f, FontWeight::SemiBold, false,
                          neon ? n_pink : pink, TextAlign::Center);
        add_hit(out_hits, Rect{c1.x - dial_d * 0.5f, c1.y - dial_d * 0.5f, dial_d, dial_d},
                HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));

        Point c2{x0 + dial_d + gap + dial_d * 0.5f, cy};
        if (neon) draw_neon_circle(c, c2, dial_d * 0.5f, tp.card, n_cyan, tp.is_light);
        else {
            c.fill_circle(c2, dial_d * 0.5f, tp.card);
            c.stroke_circle(c2, dial_d * 0.5f, tp.border, 1.0f);
        }
        if (s.mail.configured) {
            draw_nav_icon(c, ExpandedTab::Mail, {c2.x - 18.0f, c2.y - 34.0f}, 11.5f, blue);
            draw_text_vcenter(c, tr_text(lang, "Mail", "Posta"), Rect{c2.x - 6.0f, c2.y - 42.0f, 44.0f, 16.0f}, 11.0f, FontWeight::Medium, false, muted);
            draw_text_vcenter(c, format_compact_count(s.mail.unread_count, lang), Rect{c2.x - 44.0f, c2.y - 18.0f, 88.0f, 36.0f},
                              28.0f, FontWeight::Bold, false, white, TextAlign::Center);
            draw_text_vcenter(c, tr_text(lang, "unread", "okunmamış"), Rect{c2.x - 44.0f, c2.y + 22.0f, 88.0f, 14.0f},
                              10.0f, FontWeight::Regular, false, muted, TextAlign::Center);
            add_hit(out_hits, Rect{c2.x - dial_d * 0.5f, c2.y - dial_d * 0.5f, dial_d, dial_d}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Mail));
        } else {
            int app_cnt = 0;
            for (const auto& a : s.apps) { if (!a.hidden) ++app_cnt; }
            draw_icon_apps_grid(c, {c2.x - 18.0f, c2.y - 34.0f}, 10.5f, cyan);
            draw_text_vcenter(c, tr_text(lang, "Apps", "Uyg."), Rect{c2.x - 6.0f, c2.y - 42.0f, 44.0f, 16.0f}, 11.0f, FontWeight::Medium, false, muted);
            draw_text_vcenter(c, std::to_string(app_cnt), Rect{c2.x - 44.0f, c2.y - 18.0f, 88.0f, 36.0f},
                              28.0f, FontWeight::Bold, false, white, TextAlign::Center);
            draw_text_vcenter(c, tr_text(lang, "quick apps", "hızlı erişim"), Rect{c2.x - 44.0f, c2.y + 22.0f, 88.0f, 14.0f},
                              10.0f, FontWeight::Regular, false, muted, TextAlign::Center);
            add_hit(out_hits, Rect{c2.x - dial_d * 0.5f, c2.y - dial_d * 0.5f, dial_d, dial_d}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Apps));
        }

        Point c3{x0 + (dial_d + gap) * 2.0f + dial_d * 0.5f, cy};
        if (neon) draw_neon_circle(c, c3, dial_d * 0.5f, tp.card, n_purple, tp.is_light);
        else {
            c.fill_circle(c3, dial_d * 0.5f, tp.card);
            c.stroke_circle(c3, dial_d * 0.5f, tp.border, 1.0f);
        }
        bool show_sw = s.stopwatch.running || (s.clock_stopwatch_mode && !s.focus.running);
        if (show_sw) {
            float sec_mod = static_cast<float>(std::fmod(s.stopwatch.elapsed_sec, 60.0));
            c.stroke_arc(c3, dial_d * 0.5f - 2.0f, -90.0f, (sec_mod / 60.0f) * 360.0f, cyan, 2.5f);
            draw_text_vcenter(c, tr_text(lang, "Stopwatch", "Kronometre"), Rect{c3.x - 44.0f, c3.y - 40.0f, 88.0f, 16.0f},
                              10.0f, FontWeight::Medium, false, muted, TextAlign::Center);
            draw_text_vcenter(c, format_stopwatch(s.stopwatch.elapsed_sec), Rect{c3.x - 50.0f, c3.y - 14.0f, 100.0f, 30.0f},
                              20.0f, FontWeight::Bold, false, white, TextAlign::Center);
            draw_text_vcenter(c, std::to_string(s.stopwatch.laps.size()) + " " + tr_text(lang, "laps", "tur"),
                              Rect{c3.x - 44.0f, c3.y + 20.0f, 88.0f, 14.0f},
                              10.0f, FontWeight::Regular, false, muted, TextAlign::Center);
        } else {
            float frac = (s.focus.total_sec > 0) ? static_cast<float>(s.focus.remaining_sec) / static_cast<float>(s.focus.total_sec) : 0.0f;
            c.stroke_arc(c3, dial_d * 0.5f - 2.0f, -90.0f, 360.0f * frac, purple, 2.5f);
            draw_text_vcenter(c, tr_text(lang, "Clock", "Saat"), Rect{c3.x - 40.0f, c3.y - 40.0f, 80.0f, 16.0f},
                              10.5f, FontWeight::Medium, false, muted, TextAlign::Center);
            draw_text_vcenter(c, format_mmss(s.focus.remaining_sec), Rect{c3.x - 50.0f, c3.y - 14.0f, 100.0f, 30.0f},
                              23.0f, FontWeight::Bold, false, white, TextAlign::Center);
            char fsub[28];
            std::snprintf(fsub, sizeof(fsub), "%d %s", s.focus.remaining_sec / 60, tr_text(lang, "min left", "dk kaldı"));
            draw_text_vcenter(c, fsub, Rect{c3.x - 44.0f, c3.y + 20.0f, 88.0f, 14.0f},
                              10.0f, FontWeight::Regular, false, muted, TextAlign::Center);
        }
        add_hit(out_hits, Rect{c3.x - dial_d * 0.5f, c3.y - dial_d * 0.5f, dial_d, dial_d}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));
        return;
    }

    if (look == HomeLook::AllApps) {
        struct QuickTile { ExpandedTab tab; const char* en; const char* tr; Color tint; };
        const QuickTile tiles[8] = {
            {ExpandedTab::Apps, "Apps", "Uygulamalar", cyan},
            {ExpandedTab::Music, "Music", "Müzik", pink},
            {ExpandedTab::Clock, "Clock", "Saat", purple},
            {ExpandedTab::Mail, "Mail", "Posta", blue},
            {ExpandedTab::Tray, "Tray", "Tepsi", tp.c_green},
            {ExpandedTab::Clips, "Clips", "Pano", amber},
            {ExpandedTab::Piko, "Piko", "Piko", white},
            {ExpandedTab::Calendar, "Calendar", "Takvim", tp.c_red},
        };
        float tw = (content.w - 30.0f) / 4.0f;
        float th = 72.0f;
        for (int i = 0; i < 8; ++i) {
            int r = i / 4;
            int col = i % 4;
            Rect rt{content.x + static_cast<float>(col) * (tw + 10.0f),
                    content.y + 10.0f + static_cast<float>(r) * (th + 12.0f), tw, th};
            if (neon) {
                draw_neon_card(c, rt, 14.0f, tp.card, tiles[i].tint, n_cyan, tp.is_light, false);
            } else {
                c.fill_rounded_rect(rt, 14.0f, 14.0f, 14.0f, 14.0f, tp.card);
                c.stroke_rounded_rect(rt, 14.0f, 14.0f, 14.0f, 14.0f, tp.border, 1.0f);
            }
            draw_nav_icon(c, tiles[i].tab, {rt.x + 24.0f, rt.y + th * 0.5f}, 16.0f, tiles[i].tint);
            draw_text_vcenter(c, tr_text(lang, tiles[i].en, tiles[i].tr),
                              Rect{rt.x + 42.0f, rt.y, rt.w - 50.0f, th}, 12.0f, FontWeight::SemiBold, false, white);
            add_hit(out_hits, rt, HitAction::SelectTab, static_cast<int>(tiles[i].tab));
        }
        return;
    }

    // HomeLook::Clock (default) or HomeLook::CompactApps
    if (neon) {
        c.fill_radial_glow({content.x + 96.0f, content.y + 52.0f}, 130.0f, n_cyan.with_alpha(tp.is_light ? 0.10f : 0.18f), Color{0, 0, 0, 0});
    }
    draw_text_vcenter(c, s.clock_text, Rect{content.x + 6.0f, content.y + 18.0f, 196.0f, 50.0f},
                      42.0f, FontWeight::Bold, false, neon ? n_cyan : white);
    draw_text_vcenter(c, s.date_text, Rect{content.x + 8.0f, content.y + 76.0f, 196.0f, 20.0f},
                      12.5f, FontWeight::SemiBold, false, white);

    std::string sub_line = tr_text(lang, "No upcoming events", "Yaklaşan etkinlik yok");
    for (const auto& ev : s.events) {
        if (ev.day_of_month == s.current_day && ev.end_min >= s.current_minute_of_day) {
            int diff = std::max(0, ev.start_min - s.current_minute_of_day);
            sub_line = ev.title + std::string(tr_text(lang, " · in ", " · ")) + std::to_string(diff) +
                       " " + tr_text(lang, "min", "dk");
            break;
        }
    }
    if (s.settings.weather_enabled && s.weather.loaded) {
        sub_line = s.weather.city + " · " + s.weather.summary;
    }
    Rect r_subline{content.x + 8.0f, content.y + 98.0f, 198.0f, 18.0f};
    draw_text_vcenter(c, sub_line, r_subline, 11.5f, FontWeight::Regular, false, muted);
    if (s.settings.weather_enabled && s.weather.loaded) {
        add_hit(out_hits, r_subline, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));
    }

    // Center column: cursor-tracking Piko eye disc
    Point disc_c{content.x + content.w * 0.5f, content.y + content.h * 0.5f - 6.0f};
    if (neon) {
        draw_neon_circle(c, disc_c, 53.5f, tp.disc_bg, n_cyan, tp.is_light);
    }
    draw_eye_disc(c, disc_c, 104.0f, s.mood, s.eyes_closed,
                  {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
    add_hit(out_hits, Rect{disc_c.x - 52.0f, disc_c.y - 52.0f, 104.0f, 104.0f}, HitAction::PokeMascot, 0, true);

    // Right column: Music + Quick Apps row (+ Clock/Mail summary in CompactApps)
    float rx = content.x + content.w - 216.0f;
    float rw = 210.0f;

    if (s.media.active && !s.media.title.empty()) {
        float tx = rx;
        float tw = rw - 24.0f;
        if (s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
            Rect thumb{rx, content.y + 14.0f, 36.0f, 36.0f};
            c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), thumb, 8.0f);
            c.stroke_rounded_rect(thumb, 8, 8, 8, 8, neon ? n_pink.with_alpha(0.75f) : tp.border_strong, 1.0f);
            tx += 44.0f;
            tw -= 44.0f;
        }
        draw_text_vcenter(c, s.media.title, Rect{tx, content.y + 14.0f, tw + 20.0f, 19.0f}, 13.0f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, s.media.artist, Rect{tx, content.y + 34.0f, tw + 20.0f, 16.0f}, 11.0f, FontWeight::Regular, false, muted);
        Rect bar{rx, content.y + 56.0f, rw, 2.5f};
        c.fill_rounded_rect(bar, 1.2f, 1.2f, 1.2f, 1.2f, tp.border);
        float p = (s.media.duration_sec > 1.0) ? std::min(1.0f, static_cast<float>(s.media.elapsed_sec / s.media.duration_sec)) : (s.media.playing ? 1.0f : 0.0f);
        c.fill_rounded_rect(Rect{bar.x, bar.y, bar.w * p, bar.h}, 1.2f, 1.2f, 1.2f, 1.2f, neon ? n_pink : pink);
        add_hit(out_hits, Rect{rx, content.y + 10.0f, rw, 52.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
    } else {
        draw_text_vcenter(c, tr_text(lang, "Nothing playing", "Çalan şarkı yok"),
                          Rect{rx, content.y + 20.0f, rw, 18.0f}, 12.5f, FontWeight::Medium, false, muted);
        add_hit(out_hits, Rect{rx, content.y + 12.0f, rw, 34.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Music));
    }

    // 4 quick-launch app icons strip
    float apps_y = content.y + 74.0f;
    std::vector<int> vis_apps;
    for (int i = 0; i < static_cast<int>(s.apps.size()); ++i) {
        if (!s.apps[i].hidden) vis_apps.push_back(i);
        if (vis_apps.size() == 4) break;
    }
    if (!vis_apps.empty()) {
        for (int i = 0; i < static_cast<int>(vis_apps.size()); ++i) {
            const auto& app = s.apps[vis_apps[i]];
            Rect abox{rx + static_cast<float>(i) * 40.0f, apps_y, 32.0f, 32.0f};
            c.fill_rounded_rect(abox, 8, 8, 8, 8, tp.card_alt);
            if (neon) c.stroke_rounded_rect(abox, 8, 8, 8, 8, n_cyan.with_alpha(0.45f), 1.0f);
            if (!c.draw_file_icon(app.path, abox.inset(2.0f, 2.0f), 6.0f)) {
                draw_app_badge_fallback(c, abox.inset(2.0f, 2.0f), app.name, 6.0f);
            }
            add_hit(out_hits, abox, HitAction::LaunchApp, i);
        }
        Rect r_more{rx + 166.0f, apps_y, 40.0f, 32.0f};
        c.fill_rounded_rect(r_more, 8, 8, 8, 8, tp.card_alt);
        if (neon) c.stroke_rounded_rect(r_more, 8, 8, 8, 8, n_purple.with_alpha(0.45f), 1.0f);
        draw_icon_apps_grid(c, {r_more.x + 20.0f, r_more.y + 16.0f}, 13.0f, muted);
        add_hit(out_hits, r_more, HitAction::SelectTab, static_cast<int>(ExpandedTab::Apps));
    } else {
        Rect r_apps_link{rx, apps_y + 2.0f, rw, 26.0f};
        draw_icon_apps_grid(c, {rx + 8.0f, apps_y + 15.0f}, 12.0f, cyan);
        draw_text_vcenter(c, tr_text(lang, "Open Apps →", "Uygulamalar →"),
                          Rect{rx + 22.0f, apps_y + 2.0f, rw - 22.0f, 26.0f}, 12.0f, FontWeight::Medium, false, white);
        add_hit(out_hits, r_apps_link, HitAction::SelectTab, static_cast<int>(ExpandedTab::Apps));
    }

    if (look == HomeLook::CompactApps || s.focus.running || s.stopwatch.running || s.mail.configured) {
        float cy_fo = content.y + 122.0f;
        if (s.stopwatch.running || (s.clock_stopwatch_mode && !s.focus.running && look == HomeLook::CompactApps)) {
            draw_nav_icon(c, ExpandedTab::Clock, {rx + 6.0f, cy_fo + 9.0f}, 10.5f, cyan);
            draw_text_vcenter(c, tr_text(lang, "Stopwatch", "Kronometre"), Rect{rx + 18.0f, cy_fo, 100.0f, 18.0f}, 11.5f, FontWeight::Medium, false, muted);
            draw_text_vcenter(c, format_stopwatch(s.stopwatch.elapsed_sec),
                              Rect{rx + rw - 76.0f, cy_fo, 76.0f, 18.0f}, 11.5f, FontWeight::SemiBold, true, white, TextAlign::Right);
            add_hit(out_hits, Rect{rx, cy_fo - 2.0f, rw, 22.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));
        } else if (s.focus.running || look == HomeLook::CompactApps) {
            draw_nav_icon(c, ExpandedTab::Clock, {rx + 6.0f, cy_fo + 9.0f}, 10.5f, purple);
            draw_text_vcenter(c, tr_text(lang, "Timer", "Sayaç"), Rect{rx + 18.0f, cy_fo, 90.0f, 18.0f}, 11.5f, FontWeight::Medium, false, muted);
            draw_text_vcenter(c, format_mmss(s.focus.remaining_sec),
                              Rect{rx + rw - 64.0f, cy_fo, 64.0f, 18.0f}, 11.5f, FontWeight::SemiBold, true, white, TextAlign::Right);
            add_hit(out_hits, Rect{rx, cy_fo - 2.0f, rw, 22.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));
        } else if (s.mail.configured) {
            draw_nav_icon(c, ExpandedTab::Mail, {rx + 6.0f, cy_fo + 9.0f}, 10.5f, blue);
            draw_text_vcenter(c, tr_text(lang, "Unread mail", "Okunmamış posta"), Rect{rx + 18.0f, cy_fo, 126.0f, 18.0f}, 11.5f, FontWeight::Medium, false, muted);
            draw_text_vcenter(c, format_compact_count(s.mail.unread_count, lang),
                              Rect{rx + rw - 54.0f, cy_fo, 54.0f, 18.0f}, 11.5f, FontWeight::SemiBold, true, white, TextAlign::Right);
            add_hit(out_hits, Rect{rx, cy_fo - 2.0f, rw, 22.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Mail));
        }
    }
}

void draw_quick_menu(Canvas& c, const AppState& s, Rect full_rect, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;

    Rect top_pill{full_rect.x + (full_rect.w - 86.0f) * 0.5f, full_rect.y, 86.0f, 26.0f};
    float top_rad = (s.settings.top_offset_mode == 0) ? 0.0f : 13.0f;
    draw_black_glass_shell(c, top_pill, top_rad, top_rad, 13, 13, tp.shell_border, Color{0, 0, 0, 0}, 0.0f, s.settings.surface_theme);
    draw_eye_disc(c, {top_pill.x + 43.0f, top_pill.y + 13.0f}, 24.0f, s.mood, s.eyes_closed,
                  {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false, s.settings.surface_theme);
    add_hit(out_hits, top_pill, HitAction::CollapseIsland);

    Rect pop{full_rect.x, full_rect.y + 36.0f, full_rect.w, full_rect.h - 36.0f};
    draw_black_glass_shell(c, pop, 20, 20, 20, 20, tp.shell_border, Color{0, 0, 0, 0}, 0.0f, s.settings.surface_theme);

    c.fill_rounded_rect(Rect{pop.x + 14.0f, pop.y + 14.0f, 2.5f, 6.0f}, 1, 1, 1, 1, white);
    c.fill_rounded_rect(Rect{pop.x + 18.5f, pop.y + 14.0f, 2.5f, 6.0f}, 1, 1, 1, 1, white);
    draw_text_vcenter(c, "Piko", Rect{pop.x + 26.0f, pop.y + 9.0f, 100.0f, 16.0f}, 12.0f, FontWeight::SemiBold, false, white);
    draw_text_vcenter(c, "4.0.0", Rect{pop.x + pop.w - 64.0f, pop.y + 9.0f, 50.0f, 16.0f}, 10.5f, FontWeight::Regular, true, muted, TextAlign::Right);

    const char* labels_en[4] = {"Talk", "Tuck away", "Quiet", "Settings"};
    const char* labels_tr[4] = {"Konuş", "Gizle", "Sessiz", "Ayarlar"};
    HitAction acts[4] = {HitAction::SelectTab, HitAction::TuckIsland, HitAction::ToggleQuiet, HitAction::SelectTab};
    int params[4] = {static_cast<int>(ExpandedTab::Piko), 0, 0, static_cast<int>(ExpandedTab::Settings)};

    float tw = (pop.w - 36.0f) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        Rect rt{pop.x + 12.0f + static_cast<float>(i) * (tw + 4.0f), pop.y + 34.0f, tw, 48.0f};
        bool hi = (i == 2 && s.settings.quiet_mode);
        c.fill_rounded_rect(rt, 10, 10, 10, 10, hi ? tp.card_hover : tp.card_alt);
        c.stroke_rounded_rect(rt, 10, 10, 10, 10, tp.border, 1.0f);
        Point ic{rt.x + tw * 0.5f, rt.y + 17.0f};
        if (i == 0) draw_nav_icon(c, ExpandedTab::Piko, ic, 13.0f, white);
        else if (i == 1) c.draw_line({ic.x - 7.0f, ic.y}, {ic.x + 7.0f, ic.y}, white, 2.0f);
        else if (i == 2) draw_nav_icon(c, ExpandedTab::Modes, ic, 13.0f, hi ? tp.c_purple : white);
        else draw_nav_icon(c, ExpandedTab::Settings, ic, 13.0f, white);
        draw_text_vcenter(c, tr_text(lang, labels_en[i], labels_tr[i]),
                          Rect{rt.x + 2.0f, rt.y + 28.0f, tw - 4.0f, 16.0f}, 9.5f, FontWeight::Medium, false, white, TextAlign::Center);
        add_hit(out_hits, rt, acts[i], params[i]);
    }

    float ry = pop.y + 92.0f;
    Rect r1{pop.x + 12.0f, ry, pop.w - 24.0f, 30.0f};
    c.fill_rounded_rect(r1, 8, 8, 8, 8, tp.card_alt);
    draw_text_vcenter(c, tr_text(lang, "Open the island", "Adayı aç"), Rect{r1.x + 10.0f, r1.y, 120.0f, 30.0f}, 11.0f, FontWeight::Medium, false, white);
    draw_text_vcenter(c, s.is_macos ? "Ctrl+Opt+Spc" : "Alt+Shf+Spc",
                      Rect{r1.x + 128.0f, r1.y, r1.w - 138.0f, 30.0f}, 9.5f, FontWeight::Regular, true, muted, TextAlign::Right);
    add_hit(out_hits, r1, HitAction::ExpandIsland);

    Rect r2{pop.x + 12.0f, ry + 34.0f, pop.w - 24.0f, 28.0f};
    draw_text_vcenter(c, tr_text(lang, "Hide in games", "Oyunlarda gizle"), Rect{r2.x + 10.0f, r2.y, 150.0f, 28.0f}, 11.0f, FontWeight::Medium, false, white);
    draw_ios_toggle(c, Rect{r2.x + r2.w - 36.0f, r2.y + 5.0f, 32.0f, 18.0f}, s.settings.hide_in_games, tp.toggle_off);
    add_hit(out_hits, r2, HitAction::ToggleHideInGames);

    Rect r3{pop.x + 12.0f, ry + 64.0f, pop.w - 24.0f, 28.0f};
    draw_text_vcenter(c, tr_text(lang, "Open on hover", "Üzerine gelince aç"), Rect{r3.x + 10.0f, r3.y, 150.0f, 28.0f}, 11.0f, FontWeight::Medium, false, white);
    draw_ios_toggle(c, Rect{r3.x + r3.w - 36.0f, r3.y + 5.0f, 32.0f, 18.0f}, s.settings.hover_to_expand, tp.toggle_off);
    add_hit(out_hits, r3, HitAction::ToggleHoverExpand);

    c.draw_line({pop.x + 14.0f, ry + 98.0f}, {pop.x + pop.w - 14.0f, ry + 98.0f}, tp.border, 1.0f);
    Rect rq{pop.x + 12.0f, ry + 102.0f, pop.w - 24.0f, 26.0f};
    draw_text_vcenter(c, tr_text(lang, "Quit Piko", "Piko'dan Çık"), Rect{rq.x + 10.0f, rq.y, rq.w - 20.0f, 26.0f},
                      11.5f, FontWeight::Medium, false, tp.c_red);
    add_hit(out_hits, rq, HitAction::QuitApp);
}

} // namespace ui

void draw_eye_disc(
    Canvas& c,
    Point center,
    float diameter,
    MascotMood mood,
    bool eyes_closed,
    Point eye_offset,
    double anim_time_sec,
    bool draw_disc,
    SurfaceTheme surface) {
    ui::ThemePalette tp = ui::resolve_theme_palette(surface);
    float r = diameter * 0.5f;
    if (draw_disc) {
        c.fill_circle(center, r, tp.disc_bg);
        if (!tp.is_light) {
            c.fill_radial_glow({center.x, center.y - r * 0.25f}, r, Color::rgba(255, 255, 255, 0.05f), Color::rgba(0, 0, 0, 0.0f));
        }
        c.stroke_circle(center, r, tp.disc_border, 1.0f);
    }

    Color eye_col = tp.eye_color;
    if (mood == MascotMood::InLove) eye_col = Color::rgba(244, 114, 182);

    if (mood == MascotMood::Thinking) {
        ui::draw_bouncing_dots(c, center, std::max(2.0f, r * 0.11f), r * 0.36f, anim_time_sec, eye_col);
        return;
    }

    float ox = std::max(-1.0f, std::min(1.0f, eye_offset.x)) * (r * 0.16f);
    float oy = std::max(-1.0f, std::min(1.0f, eye_offset.y)) * (r * 0.16f);
    float sep = r * 0.24f;
    Point le{center.x - sep + ox, center.y + oy};
    Point re{center.x + sep + ox, center.y + oy};

    float ew = std::max(2.2f, r * 0.13f);
    float eh = std::max(4.5f, r * 0.30f);

    if (eyes_closed || mood == MascotMood::Sleepy) {
        float sw = std::max(1.5f, r * 0.08f);
        c.draw_line({le.x - ew * 0.85f, le.y + 1.0f}, {le.x + ew * 0.85f, le.y + 1.0f}, eye_col, sw);
        c.draw_line({re.x - ew * 0.85f, re.y + 1.0f}, {re.x + ew * 0.85f, re.y + 1.0f}, eye_col, sw);
        return;
    }

    switch (mood) {
        case MascotMood::Idle:
            c.fill_rounded_rect(Rect{le.x - ew * 0.5f, le.y - eh * 0.5f, ew, eh}, ew * 0.5f, ew * 0.5f, ew * 0.5f, ew * 0.5f, eye_col);
            c.fill_rounded_rect(Rect{re.x - ew * 0.5f, re.y - eh * 0.5f, ew, eh}, ew * 0.5f, ew * 0.5f, ew * 0.5f, ew * 0.5f, eye_col);
            break;
        case MascotMood::Focused:
            c.fill_rounded_rect(Rect{le.x - ew * 0.65f, le.y - eh * 0.3f, ew * 1.3f, eh * 0.6f}, ew * 0.4f, ew * 0.4f, ew * 0.4f, ew * 0.4f, eye_col);
            c.fill_rounded_rect(Rect{re.x - ew * 0.65f, re.y - eh * 0.3f, ew * 1.3f, eh * 0.6f}, ew * 0.4f, ew * 0.4f, ew * 0.4f, ew * 0.4f, eye_col);
            break;
        case MascotMood::Happy: {
            float sw = std::max(1.6f, r * 0.09f);
            c.stroke_arc({le.x, le.y + eh * 0.16f}, ew * 0.95f, -160.0f, 140.0f, eye_col, sw);
            c.stroke_arc({re.x, re.y + eh * 0.16f}, ew * 0.95f, -160.0f, 140.0f, eye_col, sw);
            break;
        }
        case MascotMood::Curious:
            c.fill_circle({le.x, le.y + 1.0f}, ew * 0.65f, eye_col);
            c.fill_circle({re.x, re.y - 1.5f}, ew * 0.92f, eye_col);
            break;
        case MascotMood::Wink:
            c.fill_rounded_rect(Rect{le.x - ew * 0.5f, le.y - eh * 0.5f, ew, eh}, ew * 0.5f, ew * 0.5f, ew * 0.5f, ew * 0.5f, eye_col);
            c.draw_line({re.x - ew * 0.8f, re.y}, {re.x + ew * 0.8f, re.y}, eye_col, std::max(1.6f, r * 0.09f));
            break;
        case MascotMood::Surprised:
            c.fill_circle(le, ew * 0.82f, eye_col);
            c.fill_circle(re, ew * 0.82f, eye_col);
            break;
        case MascotMood::Laugh: {
            float sw = std::max(1.6f, r * 0.09f);
            float d = ew * 0.72f;
            c.draw_line({le.x - d, le.y - d * 0.7f}, {le.x + d * 0.4f, le.y}, eye_col, sw);
            c.draw_line({le.x + d * 0.4f, le.y}, {le.x - d, le.y + d * 0.7f}, eye_col, sw);
            c.draw_line({re.x + d, re.y - d * 0.7f}, {re.x - d * 0.4f, re.y}, eye_col, sw);
            c.draw_line({re.x - d * 0.4f, re.y}, {re.x + d, re.y + d * 0.7f}, eye_col, sw);
            break;
        }
        case MascotMood::InLove:
            c.fill_heart(le, ew * 1.9f, eye_col);
            c.fill_heart(re, ew * 1.9f, eye_col);
            break;
        case MascotMood::Sad: {
            float sw = std::max(1.5f, r * 0.085f);
            c.draw_line({le.x - ew * 0.7f, le.y + 2.0f}, {le.x + ew * 0.7f, le.y - 2.0f}, eye_col, sw);
            c.draw_line({re.x - ew * 0.7f, re.y - 2.0f}, {re.x + ew * 0.7f, re.y + 2.0f}, eye_col, sw);
            break;
        }
        case MascotMood::Dizzy: {
            float sw = std::max(1.4f, r * 0.08f);
            float d = ew * 0.72f;
            c.draw_line({le.x - d, le.y - d}, {le.x + d, le.y + d}, eye_col, sw);
            c.draw_line({le.x - d, le.y + d}, {le.x + d, le.y - d}, eye_col, sw);
            c.draw_line({re.x - d, re.y - d}, {re.x + d, re.y + d}, eye_col, sw);
            c.draw_line({re.x - d, re.y + d}, {re.x + d, re.y - d}, eye_col, sw);
            break;
        }
        default:
            break;
    }
}

ShellVisuals compute_shell_visuals(
    const AppState& s,
    float env_w,
    float env_h,
    float shadow_pad,
    float expanded_w_hint,
    float expanded_h_hint) {
    ShellVisuals v;
    v.mode = s.mode;
    v.active_tab = s.active_tab;
    v.shadow_pad = shadow_pad;
    v.top_off = (s.mode == IslandMode::Tucked)
                    ? 0.0f
                    : top_offset_px_for_mode(s.settings.top_offset_mode);

    float w = std::max(60.0f, s.width_spring.value);
    float h = std::max(6.0f, s.height_spring.value);
    float r = std::min(s.radius_spring.value, std::min(w, h) * 0.5f);
    v.pill_w = w;
    v.pill_h = h;
    v.pill_r = r;
    v.env_w = (env_w > 1.0f) ? env_w : w;
    v.env_h = (env_h > 1.0f) ? env_h : h;

    float tw = w, th = h, tr = r;
    compute_target_geometry(s, tw, th, tr);
    v.target_w = tw;
    v.target_h = th;

    if (s.mode == IslandMode::Expanded) {
        v.expanded_w = tw;
        v.expanded_h = th;
    } else {
        v.expanded_w = std::max(420.0f, expanded_w_hint);
        v.expanded_h = std::max(150.0f, expanded_h_hint);
    }

    AppState idle_s = s;
    idle_s.mode = IslandMode::Idle;
    float iw = 86.0f, ih = 26.0f, ir = 13.0f;
    compute_target_geometry(idle_s, iw, ih, ir);
    v.idle_w = iw;
    v.idle_h = ih;

    v.use_gpu_shell = (s.mode != IslandMode::Hidden && s.mode != IslandMode::Tucked && s.mode != IslandMode::QuickMenu);

    ui::ThemePalette tp = ui::resolve_theme_palette(s.settings.surface_theme);
    v.shell_top = tp.shell_top;
    v.shell_bot = tp.shell_bot;
    v.shadow_opacity = tp.shadow_opacity;

    Color emerald_border = Color::rgba(52, 211, 153, 0.85f);
    Color purple_border = Color::rgba(168, 85, 247, 0.65f);
    Color cyan_border = Color::rgba(34, 211, 238, 0.65f);
    Color theme_accent = ui::resolve_accent_color(s.settings);
    bool neutral = ui::is_neutral_accent(s.settings);
    Color neutral_border = neutral
                               ? tp.shell_border
                               : Color::lerp(tp.shell_border, theme_accent.with_alpha(0.65f), 0.38f);

    v.accent_col = theme_accent;
    v.use_accent_glow = (s.mode == IslandMode::Expanded && !neutral);
    v.glow_col = Color::rgba(52, 211, 153);
    v.border_col = neutral_border;
    v.glow_a = s.glow_spring.value;

    if (s.mode == IslandMode::DropTarget) {
        float pulse = 0.55f + 0.35f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 5.0f);
        v.border_col = emerald_border;
        v.glow_col = Color::rgba(52, 211, 153);
        v.glow_a = std::max(v.glow_a, pulse);
    } else if (s.mode == IslandMode::Expanded && s.active_tab == ExpandedTab::Home && s.settings.home_look_neon) {
        Color ncol = s.settings.use_custom_accent ? theme_accent : Color::rgba(0, 229, 255);
        v.use_accent_glow = true;
        v.glow_col = ncol;
        v.glow_a = std::max(v.glow_a, tp.is_light ? 0.42f : 0.62f);
        v.border_col = ncol.with_alpha(tp.is_light ? 0.72f : 0.80f);
    } else if (s.mode == IslandMode::Idle && (s.focus.running || s.stopwatch.running)) {
        bool show_sw = s.stopwatch.running && (s.clock_stopwatch_mode || !s.focus.running);
        Color accent = show_sw ? Color::rgba(34, 211, 238) : Color::rgba(168, 85, 247);
        float pulse = 0.42f + 0.25f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 3.8f);
        v.border_col = Color::lerp(neutral_border, show_sw ? cyan_border : purple_border, pulse);
        v.glow_col = accent;
        v.glow_a = std::max(v.glow_a, pulse * 0.65f);
    } else if (s.mode == IslandMode::Idle && idle_music_active(s)) {
        Color accent = Color::rgba(236, 72, 153);
        Color pink_border = Color::rgba(244, 114, 182, 0.85f);
        float pulse = 0.42f + 0.25f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 3.8f);
        v.border_col = Color::lerp(neutral_border, pink_border, pulse);
        v.glow_col = accent;
        v.glow_a = std::max(v.glow_a, pulse * 0.65f);
    } else if (s.glow_spring.value > 0.05f) {
        v.border_col = Color::lerp(neutral_border, emerald_border, std::min(1.0f, s.glow_spring.value));
    }

    v.tl = r;
    v.tr = r;
    v.br = r;
    v.bl = r;
    if (s.settings.top_offset_mode == 0 &&
        (s.mode == IslandMode::Idle || s.mode == IslandMode::DropTarget || s.mode == IslandMode::Expanded)) {
        v.tl = 0.0f;
        v.tr = 0.0f;
    }

    v.slide_from_top = (s.mode == IslandMode::Expanded || s.mode == IslandMode::Idle) &&
                       (v.top_off <= 0.1f) && s.was_compact_transition;

    float fade_start = std::max(240.0f, v.idle_w + 24.0f);
    float fade_span = std::max(120.0f, (v.expanded_w - fade_start) * 0.65f);
    if (s.mode == IslandMode::Expanded) {
        if (s.was_compact_transition) {
            v.content_fade = std::max(0.0f, std::min(1.0f, (w - fade_start) / fade_span));
        } else {
            float u = std::max(0.0f, std::min(1.0f, s.tab_switch_fade));
            float eo = 1.0f - (1.0f - u) * (1.0f - u);
            v.content_fade = 0.25f + 0.75f * eo;
        }
        v.eye_fade = 0.0f;
    } else if (s.mode == IslandMode::DropTarget) {
        v.content_fade = std::max(0.0f, std::min(1.0f, (w - 150.0f) / 130.0f));
        v.eye_fade = 0.0f;
    } else if (s.mode == IslandMode::Idle) {
        v.content_fade = (w > fade_start && s.width_spring.target <= v.idle_w + 2.0f)
                             ? std::max(0.0f, std::min(1.0f, (w - fade_start) / fade_span))
                             : 0.0f;
        v.eye_fade = (w <= v.idle_w + 20.0f)
                         ? 1.0f
                         : std::max(0.0f, std::min(1.0f, (v.idle_w + 140.0f - w) / 120.0f));
    }
    return v;
}

namespace ui {

void draw_language_onboarding(Canvas& c, const AppState& s, Rect logical, std::vector<HitRegion>* out_hits) {
    ThemePalette tp = resolve_theme_palette(s.settings.surface_theme);
    Color accent = resolve_accent_color(s.settings);

    Point disc_c{logical.w * 0.5f, 40.0f};
    draw_eye_disc(c, disc_c, 36.0f, MascotMood::Happy, s.eyes_closed,
                  {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true, s.settings.surface_theme);
    draw_text_vcenter(c, "Choose your language  ·  Dilini seç",
                      Rect{20.0f, 66.0f, logical.w - 40.0f, 22.0f}, 15.0f, FontWeight::Bold, false, tp.text, TextAlign::Center);
    draw_text_vcenter(c, "Piko Island 4.0  ·  English · Türkçe · Français · Deutsch · Español · 日本語 · 中文",
                      Rect{20.0f, 90.0f, logical.w - 40.0f, 16.0f}, 10.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center);

    Rect card{20.0f, 114.0f, logical.w - 40.0f, logical.h - 128.0f};
    c.fill_rounded_rect(card, 16.0f, 16.0f, 16.0f, 16.0f, tp.card);
    c.stroke_rounded_rect(card, 16.0f, 16.0f, 16.0f, 16.0f, tp.border, 1.0f);

    static constexpr int kRows[3] = {5, 4, 4};
    static const Language kOrder[13] = {
        Language::EN, Language::TR, Language::FR, Language::IT, Language::DE,
        Language::ES, Language::PT_BR, Language::PL, Language::RU,
        Language::JA, Language::KO, Language::ZH_CN, Language::ZH_TW
    };
    static constexpr const char* kBtnLabel[13] = {
        "EN · English", "TR · Türkçe", "FR · Français", "IT · Italiano", "DE · Deutsch",
        "Español (España)", "Português (Brasil)", "PL · Polski", "RU · Русский",
        "JA · 日本語", "KO · 한국어", "简体中文", "繁體中文"
    };

    Rect inner = card.inset(14.0f, 13.0f);
    float row_gap = 9.0f;
    float pill_h = (inner.h - row_gap * 2.0f) / 3.0f;
    int idx = 0;
    for (int r = 0; r < 3; ++r) {
        int cols = kRows[r];
        float col_gap = 8.0f;
        float pw = (inner.w - static_cast<float>(cols - 1) * col_gap) / static_cast<float>(cols);
        float py = inner.y + static_cast<float>(r) * (pill_h + row_gap);
        for (int k = 0; k < cols; ++k) {
            Language lg = kOrder[idx];
            int lid = static_cast<int>(lg);
            Rect pr{inner.x + static_cast<float>(k) * (pw + col_gap), py, pw, pill_h};
            bool hov = (s.hovered_action == HitAction::SelectLanguage && s.hovered_param == lid);
            bool is_cur = (s.settings.language_chosen && s.settings.language == lg);
            Color fill = is_cur ? tp.pill_active_bg : (hov ? tp.card_hover : tp.card_alt);
            Color brd = is_cur ? tp.pill_active_bg : (hov ? accent.with_alpha(0.85f) : tp.border);
            Color txt = is_cur ? tp.pill_active_text : tp.text;
            c.fill_rounded_rect(pr, 11.0f, 11.0f, 11.0f, 11.0f, fill);
            c.stroke_rounded_rect(pr, 11.0f, 11.0f, 11.0f, 11.0f, brd, hov ? 1.4f : 1.0f);
            if (lg == Language::TR) {
                float fw = 17.0f;
                float fh = 11.5f;
                float gap = 6.0f;
                float tw = c.measure_text_width(kBtnLabel[idx], 10.5f, FontWeight::SemiBold, false);
                float fx = std::max(pr.x + 6.0f, pr.x + (pr.w - (fw + gap + tw)) * 0.5f);
                draw_turkish_flag(c, Rect{fx, pr.y + (pr.h - fh) * 0.5f, fw, fh});
                draw_text_vcenter(c, kBtnLabel[idx],
                                  Rect{fx + fw + gap, pr.y, std::max(10.0f, pr.x + pr.w - (fx + fw + gap) - 4.0f), pr.h},
                                  10.5f, FontWeight::SemiBold, false, txt, TextAlign::Left);
            } else {
                draw_text_vcenter(c, kBtnLabel[idx], pr.inset(6.0f, 0.0f),
                                  10.5f, FontWeight::SemiBold, false, txt, TextAlign::Center);
            }
            add_hit(out_hits, pr, HitAction::SelectLanguage, lid);
            ++idx;
        }
    }
}

} // namespace ui

void draw_island_expanded_content(
    Canvas& c,
    const AppState& s,
    Rect target_pill,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics) {
    if (out_hits) out_hits->clear();
    if (out_metrics) {
        out_metrics->chat_max_scroll = 0.0f;
        out_metrics->mail_max_scroll = 0.0f;
        out_metrics->home_looks_max_scroll = 0.0f;
        out_metrics->accent_spectrum_rect = Rect{};
    }

    float sc = std::max(0.5f, compute_expanded_scale(s));
    Rect logical{0.0f, 0.0f, target_pill.w / sc, target_pill.h / sc};
    std::vector<HitRegion> local_hits;
    DrawMetrics local_metrics {};
    std::vector<HitRegion>* hits_ptr = out_hits ? &local_hits : nullptr;

    c.save();
    c.translate(target_pill.x, target_pill.y);
    c.scale(sc, sc);

    Color theme_accent = ui::resolve_accent_color(s.settings);
    if (!ui::is_neutral_accent(s.settings)) {
        c.fill_radial_glow({logical.w * 0.5f, 0.0f}, logical.w * 0.45f,
                           theme_accent.with_alpha(0.08f), Color{0, 0, 0, 0});
    }
    if (s.show_language_onboarding) {
        ui::draw_language_onboarding(c, s, logical, hits_ptr);
    } else {
        ui::draw_top_nav_bar(c, s, logical, hits_ptr);
        Rect content{18.0f, 44.0f, logical.w - 36.0f, logical.h - 58.0f};
        switch (s.active_tab) {
            case ExpandedTab::Home: ui::draw_tab_home(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Apps: ui::draw_tab_apps(c, s, content, hits_ptr); break;
            case ExpandedTab::Music: ui::draw_tab_music(c, s, content, hits_ptr); break;
            case ExpandedTab::Piko: ui::draw_tab_piko(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Clock: ui::draw_tab_clock(c, s, content, hits_ptr); break;
            case ExpandedTab::Modes: ui::draw_tab_modes(c, s, content, hits_ptr); break;
            case ExpandedTab::Clips: ui::draw_tab_clips(c, s, content, hits_ptr); break;
            case ExpandedTab::Tray: ui::draw_tab_tray(c, s, content, hits_ptr); break;
            case ExpandedTab::Calendar: ui::draw_tab_calendar(c, s, content, hits_ptr); break;
            case ExpandedTab::Mail: ui::draw_tab_mail(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Weather: ui::draw_tab_weather(c, s, content, hits_ptr); break;
            case ExpandedTab::Settings: ui::draw_tab_settings(c, s, content, hits_ptr, &local_metrics); break;
        }
    }
    c.restore();

    if (out_hits) {
        out_hits->reserve(local_hits.size());
        for (auto hr : local_hits) {
            hr.rect.x = target_pill.x + hr.rect.x * sc;
            hr.rect.y = target_pill.y + hr.rect.y * sc;
            hr.rect.w *= sc;
            hr.rect.h *= sc;
            out_hits->push_back(hr);
        }
    }
    if (out_metrics) {
        out_metrics->chat_max_scroll = local_metrics.chat_max_scroll;
        out_metrics->mail_max_scroll = local_metrics.mail_max_scroll;
        out_metrics->home_looks_max_scroll = local_metrics.home_looks_max_scroll;
        if (local_metrics.accent_spectrum_rect.w > 0.0f) {
            out_metrics->accent_spectrum_rect = Rect{
                target_pill.x + local_metrics.accent_spectrum_rect.x * sc,
                target_pill.y + local_metrics.accent_spectrum_rect.y * sc,
                local_metrics.accent_spectrum_rect.w * sc,
                local_metrics.accent_spectrum_rect.h * sc
            };
        }
    }
}

void draw_island_idle_content(
    Canvas& c,
    const AppState& s,
    Rect idle_pill,
    std::vector<HitRegion>* out_hits) {
    if (out_hits) out_hits->clear();
    const bool notched = (s.has_notch && s.settings.top_offset_mode == 0);
    const bool idle_timer = s.focus.running || s.stopwatch.running;
    const bool idle_music = idle_music_active(s);
    float bw = notched ? 196.0f : 86.0f;
    float bh = (notched || idle_timer || idle_music) ? 28.0f : 26.0f;
    if (idle_timer || idle_music) {
        bw += kIdleActiveExtraW;
    }
    float s_iso = std::max(0.5f, std::min(idle_pill.w / bw, idle_pill.h / bh));
    Point center{idle_pill.x + idle_pill.w * 0.5f, idle_pill.y + idle_pill.h * 0.5f};

    c.save();
    c.translate(center.x, center.y);
    c.scale(s_iso, s_iso);
    c.translate(-bw * 0.5f, -bh * 0.5f);

    const float eff_w = idle_pill.w / s_iso;
    const float origin_x = -(eff_w - bw) * 0.5f;

    if (s.focus.running || s.stopwatch.running) {
        Language lang = s.settings.language;
        ui::ThemePalette tp = ui::resolve_theme_palette(s.settings.surface_theme);
        Color white = tp.text;
        Color muted = tp.muted;
        bool show_sw = s.stopwatch.running && (s.clock_stopwatch_mode || !s.focus.running);
        Color accent = show_sw ? tp.c_cyan : tp.c_purple;

        Point rc{origin_x + 15.0f, bh * 0.5f};
        c.stroke_circle(rc, 7.0f, tp.border_strong, 2.0f);
        if (show_sw) {
            float sec_mod = static_cast<float>(std::fmod(s.stopwatch.elapsed_sec, 60.0));
            float sweep = (sec_mod / 60.0f) * 360.0f;
            c.stroke_arc(rc, 7.0f, -90.0f, sweep, accent, 2.2f);
            float rad = (-90.0f + sweep) * 3.14159265f / 180.0f;
            c.fill_circle({rc.x + std::cos(rad) * 7.0f, rc.y + std::sin(rad) * 7.0f}, 2.0f, white);
        } else {
            float frac = (s.focus.total_sec > 0) ? static_cast<float>(s.focus.remaining_sec) / static_cast<float>(s.focus.total_sec) : 0.0f;
            float sweep = 360.0f * frac;
            c.stroke_arc(rc, 7.0f, -90.0f, sweep, accent, 2.2f);
            float pulse_r = 2.0f + 0.9f * std::fabs(std::sin(static_cast<float>(s.elapsed_anim_sec) * 3.8f));
            c.fill_circle(rc, pulse_r, accent);
        }

        const bool show_label = (eff_w >= 164.0f && !notched);
        if (show_label) {
            const char* lbl = show_sw ? ui::tr_text(lang, "Watch", "Krono") : ui::tr_text(lang, "Timer", "Sayaç");
            ui::draw_text_vcenter(c, lbl, Rect{origin_x + 28.0f, 0.0f, 64.0f, bh},
                                  11.0f, FontWeight::SemiBold, false, muted);
            if (s.focus.running && s.stopwatch.running) {
                Color other = show_sw ? tp.c_purple : tp.c_cyan;
                c.fill_circle({origin_x + 90.0f, bh * 0.5f}, 2.5f, other);
            }
        } else if (s.focus.running && s.stopwatch.running && !notched) {
            Color other = show_sw ? tp.c_purple : tp.c_cyan;
            c.fill_circle({origin_x + 27.0f, bh * 0.5f}, 2.2f, other);
        }

        std::string tstr = show_sw ? ui::format_stopwatch(s.stopwatch.elapsed_sec) : ui::format_mmss(s.focus.remaining_sec);
        ui::draw_text_vcenter(c, tstr, Rect{origin_x + 32.0f, 0.0f, eff_w - 43.0f, bh},
                              11.5f, FontWeight::Bold, true, white, TextAlign::Right);
        ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                    HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock), false);
    } else if (idle_music) {
        Rect art_r{origin_x + 5.0f, (bh - 19.0f) * 0.5f, 19.0f, 19.0f};
        c.fill_rounded_rect_linear_gradient(
            art_r, 5.0f, 5.0f, 5.0f, 5.0f,
            {art_r.x, art_r.y}, {art_r.x + art_r.w, art_r.y + art_r.h},
            Color::rgba(236, 72, 153), Color::rgba(139, 92, 246));
        if (s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
            c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), art_r, 5.0f);
        } else {
            const float ncx = art_r.x + art_r.w * 0.5f;
            const float ncy = art_r.y + art_r.h * 0.5f;
            const Color note_w = Color::rgba(255, 255, 255, 0.94f);
            c.fill_circle({ncx - 1.5f, ncy + 2.5f}, 2.4f, note_w);
            c.draw_line({ncx + 0.6f, ncy + 2.5f}, {ncx + 0.6f, ncy - 4.0f}, note_w, 1.4f);
            c.draw_line({ncx + 0.6f, ncy - 4.0f}, {ncx + 4.0f, ncy - 1.8f}, note_w, 1.4f);
        }
        c.stroke_rounded_rect(art_r, 5.0f, 5.0f, 5.0f, 5.0f, Color::rgba(255, 255, 255, 0.28f), 0.9f);
        draw_eye_disc(c, {origin_x + eff_w - 15.0f, bh * 0.5f}, 20.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false, s.settings.surface_theme);
        ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                    HitAction::SelectTab, static_cast<int>(ExpandedTab::Music), false);
    } else {
        ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                    HitAction::ExpandIsland, 0, false);
        draw_eye_disc(c, {bw * 0.5f, bh * 0.5f}, 24.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false, s.settings.surface_theme);
    }
    c.restore();
}

void draw_island_drop_content(
    Canvas& c,
    const AppState& s,
    Rect drop_pill,
    std::vector<HitRegion>* out_hits) {
    if (out_hits) out_hits->clear();
    Language lang = s.settings.language;
    ui::ThemePalette tp = ui::resolve_theme_palette(s.settings.surface_theme);
    Color white = tp.text;
    Color muted = tp.muted;
    Color emerald = tp.c_green;

    float w = drop_pill.w;
    float h = drop_pill.h;
    float r = std::min(24.0f, std::min(w, h) * 0.5f);
    Rect inner = drop_pill.inset(10.0f, 10.0f);
    float ir = std::max(8.0f, r - 8.0f);
    c.fill_rounded_rect(inner, ir, ir, ir, ir, emerald.with_alpha(tp.is_light ? 0.14f : 0.18f));
    c.stroke_rounded_rect(inner, ir, ir, ir, ir, emerald.with_alpha(0.65f), 1.4f);

    float bounce = 3.5f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 6.5f);
    Point icon_c{inner.x + 36.0f, inner.y + inner.h * 0.5f + bounce};
    c.fill_circle(icon_c, 18.0f, emerald.with_alpha(0.20f));
    c.stroke_circle(icon_c, 18.0f, emerald.with_alpha(0.65f), 1.2f);
    ui::draw_icon_down_arrow(c, icon_c, 17.0f, emerald);

    ui::draw_text_vcenter(c, ui::tr_text(lang, "Drop into Tray", "Tepsiye bırak"),
                          Rect{inner.x + 68.0f, inner.y + 20.0f, inner.w - 84.0f, 22.0f},
                          14.5f, FontWeight::SemiBold, false, white);
    std::string sub_drop = (s.drag_item_count > 1)
                               ? (std::to_string(s.drag_item_count) + " " + ui::tr_text(lang, "items ready to store", "öğe rafa eklenecek"))
                               : ui::tr_text(lang, "Release to place file or folder in Piko Tray", "Dosya veya klasörü rafa yerleştirmek için bırakın");
    ui::draw_text_vcenter(c, sub_drop,
                          Rect{inner.x + 68.0f, inner.y + 44.0f, inner.w - 84.0f, 18.0f},
                          11.0f, FontWeight::Regular, false, muted);
    ui::add_hit(out_hits, drop_pill, HitAction::SelectTab, static_cast<int>(ExpandedTab::Tray));
}

void draw_island(
    Canvas& c,
    const AppState& s,
    float view_w,
    float view_h,
    float shadow_pad,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics) {
    if (out_hits) out_hits->clear();
    if (out_metrics) {
        out_metrics->chat_max_scroll = 0.0f;
        out_metrics->mail_max_scroll = 0.0f;
    }
    if (s.mode == IslandMode::Hidden) return;

    ShellVisuals sv = compute_shell_visuals(s, view_w, view_h, shadow_pad);
    float w = sv.pill_w;
    float h = sv.pill_h;
    float px = (view_w - w) * 0.5f;
    float py = (s.mode == IslandMode::Tucked) ? 2.0f : (shadow_pad * 0.25f);
    if (py + h > view_h - 2.0f) py = std::max(0.0f, view_h - h - 2.0f);

    Rect pill{px, py, w, h};

    if (s.mode == IslandMode::Tucked) {
        ui::ThemePalette tp = ui::resolve_theme_palette(s.settings.surface_theme);
        Rect bar{pill.x + (pill.w - 72.0f) * 0.5f, pill.y + 2.0f, 72.0f, 3.5f};
        c.fill_rounded_rect(bar, 1.75f, 1.75f, 1.75f, 1.75f, tp.nav_muted);
        ui::add_hit(out_hits, Rect{pill.x - 4.0f, 0.0f, pill.w + 8.0f, pill.y + pill.h + 4.0f}, HitAction::UntuckIsland);
        return;
    }

    if (s.mode == IslandMode::QuickMenu) {
        ui::draw_quick_menu(c, s, pill, out_hits);
        return;
    }

    ui::draw_black_glass_shell(c, pill, sv.tl, sv.tr, sv.br, sv.bl, sv.border_col, sv.glow_col, sv.glow_a, s.settings.surface_theme);
    c.save();
    c.clip_rounded_rect(pill, sv.tl, sv.tr, sv.br, sv.bl);

    if (s.mode == IslandMode::Expanded && w >= 240.0f && h >= 80.0f) {
        float tw = sv.expanded_w;
        float th = sv.expanded_h;
        std::vector<HitRegion>* active_hits = (w >= tw * 0.72f && h >= th * 0.65f) ? out_hits : nullptr;

        c.save();
        c.set_alpha(sv.content_fade);
        if (sv.slide_from_top) {
            Rect vpill{pill.x + (pill.w - tw) * 0.5f, pill.y + (pill.h - th), tw, th};
            draw_island_expanded_content(c, s, vpill, active_hits, out_metrics);
        } else {
            float fit = std::max(0.50f, std::min(1.0f, std::min(w / std::max(1.0f, tw),
                                                                h / std::max(1.0f, th))));
            if (fit >= 0.999f) {
                Rect vpill{pill.x + (pill.w - tw) * 0.5f, pill.y, tw, th};
                draw_island_expanded_content(c, s, vpill, active_hits, out_metrics);
            } else {
                float dw = tw * fit;
                c.save();
                c.translate(pill.x + (pill.w - dw) * 0.5f, pill.y);
                c.scale(fit, fit);
                draw_island_expanded_content(c, s, Rect{0.0f, 0.0f, tw, th}, nullptr, out_metrics);
                c.restore();
            }
        }
        c.restore();
    } else if (s.mode == IslandMode::DropTarget && w >= 150.0f && h >= 48.0f) {
        float fade = std::max(0.0f, std::min(1.0f, (w - 150.0f) / 130.0f));
        c.save();
        c.set_alpha(fade);
        draw_island_drop_content(c, s, pill, out_hits);
        c.restore();
    } else {
        c.save();
        c.set_alpha(sv.eye_fade);
        draw_island_idle_content(c, s, pill, out_hits);
        c.restore();
    }

    c.restore();
}

} // namespace piko

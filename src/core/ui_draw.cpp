#include "ui_draw_internal.hpp"
#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace piko {
namespace ui {

const char* tab_label(ExpandedTab tab, Language lang) {
    return tab_label_i18n(tab, lang);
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
    float glow_alpha) {
    ThemePalette tp = resolve_glass_palette();

    // Soft multi-pass elevation shadow beneath the floating smoked-glass monolith
    float sh_scale = std::max(0.32f, std::min(1.0f, (pill.h - 20.0f) / 60.0f));
    for (int i = 4; i >= 1; --i) {
        float fi = static_cast<float>(i);
        float exp = fi * (pill.h < 50.0f ? 1.25f : 2.5f);
        Rect sr{pill.x - exp, pill.y - exp * 0.12f + fi * 1.15f, pill.w + exp * 2.0f, pill.h + exp * 1.35f};
        float srad = std::max(tl, br) + exp * 0.55f;
        float a = (tp.shadow_opacity * 0.18f) * sh_scale * (1.0f - (fi - 1.0f) / 4.4f);
        c.fill_rounded_rect(sr,
                            tl <= 4.0f ? tl : srad,
                            tr <= 4.0f ? tr : srad,
                            srad, srad,
                            Color::rgba(0, 0, 0, a));
    }

    // Pure achromatic silver outer breathing halo (only when requested, e.g. drag-over or active idle pulse)
    if (glow_alpha > 0.01f) {
        Rect gr{pill.x - 2.5f, pill.y - 1.5f, pill.w + 5.0f, pill.h + 4.0f};
        c.fill_rounded_rect(gr, tl + 2.0f, tr + 2.0f, br + 2.5f, bl + 2.5f,
                            glow_col.with_alpha(glow_alpha * 0.16f));
    }

    // Translucent liquid-glass base (clearer frosted glass when compact; deeper frost on macOS compact)
    bool is_compact_shell = (pill.h <= 46.0f);
    Color s_top = is_compact_shell
                      ? (active_is_macos_tls() ? Color::rgba(20, 20, 25, 0.40f) : tp.compact_top)
                      : tp.shell_top;
    Color s_bot = is_compact_shell
                      ? (active_is_macos_tls() ? Color::rgba(10, 10, 14, 0.52f) : tp.compact_bot)
                      : tp.shell_bot;
    c.fill_rounded_rect_linear_gradient(
        pill, tl, tr, br, bl,
        {pill.x, pill.y}, {pill.x, pill.y + pill.h},
        s_top, s_bot);

    // Layered optical glass reflections clipped inside the shell
    c.save();
    c.clip_rounded_rect(pill, tl, tr, br, bl);

    // Diagonal top-left frosted specular wash
    c.fill_rounded_rect_linear_gradient(
        pill, 0, 0, 0, 0,
        {pill.x, pill.y}, {pill.x + pill.w * 0.55f, pill.y + pill.h * 0.72f},
        tp.specular_mid,
        tp.specular_mid.with_alpha(0.0f));

    // Upper liquid-glass meniscus sheen
    float sheen_h = std::max(10.0f, pill.h * 0.42f);
    c.fill_rounded_rect_linear_gradient(
        Rect{pill.x, pill.y, pill.w, sheen_h}, 0, 0, 0, 0,
        {pill.x, pill.y}, {pill.x, pill.y + sheen_h},
        tp.specular_hi,
        tp.specular_hi.with_alpha(0.0f));

    // Bottom internal caustic light bounce
    float bounce_h = std::max(6.0f, pill.h * 0.18f);
    c.fill_rounded_rect_linear_gradient(
        Rect{pill.x, pill.y + pill.h - bounce_h, pill.w, bounce_h}, 0, 0, 0, 0,
        {pill.x, pill.y + pill.h - bounce_h}, {pill.x, pill.y + pill.h},
        tp.specular_mid.with_alpha(0.0f),
        tp.specular_mid.with_alpha(0.65f));

    // Inner optical refraction bevel
    Rect inner = pill.inset(1.0f, 1.0f);
    c.stroke_rounded_rect(
        inner,
        std::max(0.0f, tl - 1.0f), std::max(0.0f, tr - 1.0f),
        std::max(0.0f, br - 1.0f), std::max(0.0f, bl - 1.0f),
        tp.bevel, 1.0f);
    c.restore();

    // Crisp outer glass rim (high-contrast border on light themes, brushed silver on dark themes)
    Color rim = tp.is_light
                    ? Color::lerp(tp.border_strong, tp.shell_rim_hi, 0.35f)
                    : Color::lerp(border_col, tp.shell_rim_hi, 0.35f);
    c.stroke_rounded_rect(pill, tl, tr, br, bl, rim, 1.15f);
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

void draw_icon_volume(Canvas& c, Point p, float s, float level, bool muted, Color col) {
    float r = s * 0.44f;
    float x0 = p.x - r * 0.96f;
    float x1 = p.x - r * 0.48f;
    float x2 = p.x - r * 0.04f;
    float y_back = r * 0.30f;
    float y_mouth = r * 0.72f;
    // Crisp geometric speaker cone outline
    c.draw_line({x0, p.y - y_back}, {x1, p.y - y_back}, col, 1.45f);
    c.draw_line({x1, p.y - y_back}, {x2, p.y - y_mouth}, col, 1.45f);
    c.draw_line({x2, p.y - y_mouth}, {x2, p.y + y_mouth}, col, 1.45f);
    c.draw_line({x2, p.y + y_mouth}, {x1, p.y + y_back}, col, 1.45f);
    c.draw_line({x1, p.y + y_back}, {x0, p.y + y_back}, col, 1.45f);
    c.draw_line({x0, p.y + y_back}, {x0, p.y - y_back}, col, 1.45f);

    if (muted || level <= 0.005f) {
        Point xc{p.x + r * 0.56f, p.y};
        float xr = r * 0.32f;
        c.draw_line({xc.x - xr, xc.y - xr}, {xc.x + xr, xc.y + xr}, col, 1.45f);
        c.draw_line({xc.x + xr, xc.y - xr}, {xc.x - xr, xc.y + xr}, col, 1.45f);
    } else {
        Point wc{x2 + r * 0.06f, p.y};
        c.stroke_arc(wc, r * 0.46f, -45.0f, 90.0f, col, 1.35f);
        if (level >= 0.45f) {
            c.stroke_arc(wc, r * 0.84f, -48.0f, 96.0f, col, 1.35f);
        }
    }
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

void draw_weather_icon(Canvas& c, int code, Point center, float size) {
    ThemePalette tp = resolve_glass_palette();
    float r = size * 0.42f;
    // Theme-aware frosted monochrome weather icons
    Color sun = tp.is_light ? Color::rgba(44, 48, 58, 0.94f) : Color::rgba(246, 246, 246, 0.96f);
    Color sun_hi = tp.is_light ? Color::rgba(74, 80, 94, 0.78f) : Color::rgba(255, 255, 255, 0.78f);
    Color cloud_light = tp.is_light ? Color::rgba(76, 82, 96, 0.88f) : Color::rgba(232, 232, 235, 0.92f);
    Color cloud_dark = tp.is_light ? Color::rgba(116, 122, 136, 0.78f) : Color::rgba(164, 164, 168, 0.85f);
    Color rain_col = tp.is_light ? Color::rgba(56, 62, 76, 0.86f) : Color::rgba(222, 222, 226, 0.88f);
    Color snow_col = tp.is_light ? Color::rgba(48, 54, 68, 0.92f) : Color::rgba(248, 248, 250, 0.95f);
    Color bolt_col = tp.is_light ? Color::rgba(22, 24, 30, 0.96f) : Color::rgba(255, 255, 255, 0.98f);

    auto draw_cloud = [&](Point cc, float s, Color fill_col) {
        c.fill_circle({cc.x - s * 0.28f, cc.y + s * 0.06f}, s * 0.28f, fill_col);
        c.fill_circle({cc.x - s * 0.02f, cc.y - s * 0.12f}, s * 0.34f, fill_col);
        c.fill_circle({cc.x + s * 0.28f, cc.y + s * 0.05f}, s * 0.26f, fill_col);
        c.fill_rounded_rect(Rect{cc.x - s * 0.42f, cc.y + s * 0.04f, s * 0.84f, s * 0.30f},
                            s * 0.15f, s * 0.15f, s * 0.15f, s * 0.15f, fill_col);
    };

    if (code == 0) {
        c.fill_radial_glow(center, r * 1.45f, Color::rgba(255, 255, 255, 0.18f), Color{0, 0, 0, 0});
        for (int i = 0; i < 8; ++i) {
            float ang = static_cast<float>(i) * 3.14159265f / 4.0f;
            c.draw_line({center.x + std::cos(ang) * r * 0.68f, center.y + std::sin(ang) * r * 0.68f},
                        {center.x + std::cos(ang) * r * 1.02f, center.y + std::sin(ang) * r * 1.02f},
                        sun_hi, std::max(1.2f, size * 0.06f));
        }
        c.fill_circle(center, r * 0.50f, sun);
        c.fill_circle({center.x - r * 0.10f, center.y - r * 0.10f}, r * 0.24f, Color::rgba(255, 255, 255, 0.90f));
        return;
    }

    if (code <= 2) {
        Point sc{center.x + r * 0.36f, center.y - r * 0.28f};
        c.fill_radial_glow(sc, r * 0.95f, Color::rgba(255, 255, 255, 0.16f), Color{0, 0, 0, 0});
        c.fill_circle(sc, r * 0.34f, sun);
        draw_cloud({center.x - r * 0.06f, center.y + r * 0.12f}, size * 0.72f, cloud_light);
        return;
    }

    if (code == 3) {
        draw_cloud({center.x + r * 0.18f, center.y - r * 0.10f}, size * 0.56f, cloud_dark);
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

void draw_offline_panel(Canvas& c, Rect box, Language lang) {
    ThemePalette tp = resolve_glass_palette();
    draw_glass_card(c, box, 16.0f, false, false);

    float cy = box.y + box.h * 0.5f;
    Point ic{box.x + box.w * 0.5f, cy - 14.0f};
    c.fill_circle(ic, 23.0f, tp.pill_bg);
    c.stroke_circle(ic, 23.0f, tp.border, 1.0f);
    c.stroke_arc({ic.x, ic.y + 8.0f}, 14.0f, -135.0f, 90.0f, tp.muted, 1.8f);
    c.stroke_arc({ic.x, ic.y + 8.0f}, 9.5f, -135.0f, 90.0f, tp.muted, 1.8f);
    c.fill_circle({ic.x, ic.y + 9.0f}, 2.0f, tp.hi);
    c.draw_line({ic.x - 11.0f, ic.y + 11.0f}, {ic.x + 11.0f, ic.y - 11.0f}, tp.hi, 2.0f);

    draw_text_vcenter(c, tr_text(lang, "Connect to the internet", "İnternete bağlanın"),
                      Rect{box.x + 24.0f, cy + 16.0f, box.w - 48.0f, 22.0f},
                      14.0f, FontWeight::SemiBold, false, tp.text, TextAlign::Center);
    draw_text_vcenter(c, tr_text(lang, "Waiting for network connection...", "Ağ bağlantısı bekleniyor..."),
                      Rect{box.x + 24.0f, cy + 38.0f, box.w - 48.0f, 18.0f},
                      11.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center);
}

void draw_app_badge_fallback(Canvas& c, Rect box, const std::string& name, float radius) {
    ThemePalette tp = resolve_glass_palette();
    c.fill_rounded_rect_linear_gradient(
        box, radius, radius, radius, radius,
        {box.x, box.y}, {box.x + box.w, box.y + box.h},
        tp.card_hover, tp.pill_bg);
    c.stroke_rounded_rect(box, radius, radius, radius, radius, tp.border_strong, 1.0f);

    std::string init;
    for (unsigned char ch : name) {
        if (std::isalnum(ch)) {
            init.push_back(static_cast<char>(std::toupper(ch)));
            break;
        }
    }
    if (init.empty()) init = "A";
    draw_text_vcenter(c, init, box, box.h * 0.48f, FontWeight::Bold, false, tp.text, TextAlign::Center);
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
        case ExpandedTab::Settings: {
            // Detailed Apple-style precision gear (toothed ring + 3 inner spokes + hub)
            const float gr_out = r * 0.94f;
            const float gr_in = r * 0.66f;
            c.stroke_circle(p, gr_in, col, 1.35f);
            c.stroke_circle(p, r * 0.24f, col, 1.15f);
            for (int t = 0; t < 12; ++t) {
                float a = static_cast<float>(t) * (3.14159265f * 2.0f / 12.0f);
                float ca = std::cos(a), sa = std::sin(a);
                c.draw_line({p.x + ca * (gr_in + 0.3f), p.y + sa * (gr_in + 0.3f)},
                            {p.x + ca * gr_out, p.y + sa * gr_out}, col, 1.35f);
            }
            for (int sp = 0; sp < 3; ++sp) {
                float a = static_cast<float>(sp) * (3.14159265f * 2.0f / 3.0f) - 1.5707963f;
                float ca = std::cos(a), sa = std::sin(a);
                c.draw_line({p.x + ca * (r * 0.24f), p.y + sa * (r * 0.24f)},
                            {p.x + ca * gr_in, p.y + sa * gr_in}, col, 1.15f);
            }
            break;
        }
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

// Micro-Telemetry Top Header (clean minimal header without left orb or right collapse button)
static void draw_top_micro_header(Canvas& c, const AppState& s, Rect pill, std::vector<HitRegion>* out_hits) {
    (void)out_hits;
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();

    const char* tlabel = tab_label(s.active_tab, lang);
    float tw = std::min(160.0f, c.measure_text_width(tlabel, 12.2f, FontWeight::Bold, false) + 6.0f);
    draw_text_vcenter(c, tlabel, Rect{20.0f, 11.0f, tw, 22.0f}, 12.2f, FontWeight::Bold, false, tp.text);

    std::string sub_tag;
    if (!s.status_banner.empty()) {
        sub_tag = s.status_banner;
    } else if (s.active_tab == ExpandedTab::Home) {
        sub_tag = s.date_text;
    } else if (s.active_tab == ExpandedTab::Music && s.media.active && !s.media.player.empty()) {
        sub_tag = s.media.player;
    }

    if (!sub_tag.empty()) {
        float sx = 20.0f + tw + 4.0f;
        draw_text_vcenter(c, "·", Rect{sx, 11.0f, 10.0f, 22.0f}, 11.0f, FontWeight::Bold, false, tp.dim, TextAlign::Center);
        draw_text_vcenter(c, sub_tag, Rect{sx + 14.0f, 11.0f, 220.0f, 22.0f},
                          10.5f, FontWeight::Medium, false, !s.status_banner.empty() ? tp.hi : tp.muted);
    }

    // Right: Optional compact telemetry chip + Clock (no collapse button)
    float right_x = pill.w - 20.0f;

    draw_text_vcenter(c, s.clock_text, Rect{right_x - 46.0f, 11.0f, 46.0f, 22.0f},
                      11.2f, FontWeight::SemiBold, true, tp.muted, TextAlign::Right);
    right_x -= 54.0f;

    if (s.focus.running || s.stopwatch.running) {
        bool sw = s.stopwatch.running && (s.clock_stopwatch_mode || !s.focus.running);
        std::string tval = sw ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec);
        float cw = std::max(64.0f, c.measure_text_width(tval, 10.0f, FontWeight::SemiBold, true) + 24.0f);
        Rect rc{right_x - cw, 12.0f, cw, 20.0f};
        c.fill_rounded_rect(rc, 10.0f, 10.0f, 10.0f, 10.0f, tp.pill_bg);
        c.stroke_rounded_rect(rc, 10.0f, 10.0f, 10.0f, 10.0f, tp.border, 0.9f);
        c.fill_circle({rc.x + 10.0f, rc.y + 10.0f}, 2.4f, tp.hi);
        draw_text_vcenter(c, tval, Rect{rc.x + 16.0f, rc.y, rc.w - 22.0f, rc.h},
                          10.0f, FontWeight::SemiBold, true, tp.text, TextAlign::Center);
        right_x = rc.x - 8.0f;
    } else if (s.active_tab != ExpandedTab::Music && s.media.active && s.media.playing && !s.media.title.empty()) {
        float cw = 138.0f;
        Rect rc{right_x - cw, 12.0f, cw, 20.0f};
        c.fill_rounded_rect(rc, 10.0f, 10.0f, 10.0f, 10.0f, tp.pill_bg);
        c.stroke_rounded_rect(rc, 10.0f, 10.0f, 10.0f, 10.0f, tp.border, 0.9f);
        draw_nav_icon(c, ExpandedTab::Music, {rc.x + 13.0f, rc.y + 10.0f}, 11.0f, tp.hi);
        draw_text_vcenter(c, s.media.title, Rect{rc.x + 24.0f, rc.y, rc.w - 31.0f, rc.h},
                          9.8f, FontWeight::Medium, false, tp.text);
        right_x = rc.x - 8.0f;
    }

    // Specular micro-header separator
    c.draw_line({18.0f, 38.0f}, {pill.w - 18.0f, 38.0f}, tp.border, 1.0f);
}

// Floating Bottom Glass Capsule Dock (10 reorderable tabs + Settings gear + circular Reorder button)
static void draw_bottom_dock(Canvas& c, const AppState& s, Rect pill, float pill_origin_x, float pill_scale, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();

    int order[10];
    for (int i = 0; i < 10; ++i) order[i] = s.settings.tab_order[i];
    sanitize_tab_order(order);

    ExpandedTab ordered[11];
    for (int i = 0; i < 10; ++i) ordered[i] = static_cast<ExpandedTab>(order[i]);
    ordered[10] = ExpandedTab::Settings;

    float tab_w[11];
    float total_items_w = 0.0f;
    for (int i = 0; i < 11; ++i) {
        bool is_set = (ordered[i] == ExpandedTab::Settings);
        if (s.active_tab == ordered[i] && !is_set && !s.dock_reorder_mode) {
            const char* lbl = tab_label(ordered[i], lang);
            float tw = c.measure_text_width(lbl, 10.5f, FontWeight::Bold, false);
            tab_w[i] = std::max(64.0f, std::min(116.0f, 34.0f + tw));
        } else {
            tab_w[i] = 28.0f;
        }
        total_items_w += tab_w[i];
    }

    const float dock_margin = 18.0f;
    const float dock_h = 34.0f;
    const float dock_y = pill.h - 44.0f;
    const float pad_inner = 8.0f;
    const float sep_extra = 10.0f;
    const float reorder_btn_d = 34.0f;
    const float reorder_gap = 8.0f;
    const float max_dock_w = pill.w - dock_margin * 2.0f - reorder_btn_d - reorder_gap;
    const float ideal_gap = 10.0f;
    float desired_w = pad_inner * 2.0f + total_items_w + ideal_gap * 10.0f + sep_extra;
    float dock_w = std::min(max_dock_w, std::max(412.0f, desired_w));
    const float gap = std::max(3.0f, (dock_w - pad_inner * 2.0f - total_items_w - sep_extra) / 10.0f);

    float total_bar_w = dock_w + reorder_gap + reorder_btn_d;
    Rect dock{std::round((pill.w - total_bar_w) * 0.5f), dock_y, dock_w, dock_h};
    c.fill_rounded_rect(dock, dock_h * 0.5f, dock_h * 0.5f, dock_h * 0.5f, dock_h * 0.5f, tp.dock_bg);
    c.stroke_rounded_rect(dock, dock_h * 0.5f, dock_h * 0.5f, dock_h * 0.5f, dock_h * 0.5f,
                          s.dock_reorder_mode ? tp.border_strong : tp.border, 1.0f);

    const float item_y = dock.y + 4.0f;
    const float item_h = 26.0f;

    // Precompute active slot bounds so the sliding active pill glides smoothly at 120fps behind icons
    float active_target_x = 0.0f;
    float active_target_w = 0.0f;
    bool has_active_slot = false;
    {
        float px_scan = dock.x + pad_inner;
        for (int i = 0; i < 11; ++i) {
            if (s.active_tab == ordered[i] && !s.dock_reorder_mode) {
                active_target_x = px_scan;
                active_target_w = tab_w[i];
                has_active_slot = true;
                break;
            }
            px_scan += tab_w[i] + ((i == 9) ? (gap + sep_extra) : gap);
        }
    }
    if (out_metrics) {
        out_metrics->has_dock_pill = has_active_slot;
        out_metrics->dock_pill_x = active_target_x;
        out_metrics->dock_pill_w = active_target_w;
    }
    if (has_active_slot) {
        float px_draw = s.dock_pill_initialized ? s.dock_pill_x_spring.value : active_target_x;
        float pw_draw = s.dock_pill_initialized ? s.dock_pill_w_spring.value : active_target_w;
        pw_draw = std::max(24.0f, std::min(dock.w - pad_inner * 2.0f, pw_draw));
        px_draw = std::max(dock.x + 4.0f, std::min(dock.x + dock.w - pw_draw - 4.0f, px_draw));
        Rect sp{px_draw, item_y, pw_draw, item_h};
        c.fill_rounded_rect(sp, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, tp.nav_active_bg);
    }

    float x = dock.x + pad_inner;
    const float hit_y = dock.y - 2.0f;
    const float hit_h = dock_h + 6.0f;
    float prev_hit_right = dock.x + 2.0f;

    float dragged_draw_x = 0.0f;
    ExpandedTab dragged_tab = ExpandedTab::Home;
    bool has_dragged = false;

    for (int i = 0; i < 11; ++i) {
        ExpandedTab tab = ordered[i];
        bool is_set = (tab == ExpandedTab::Settings);
        bool active = (s.active_tab == tab);
        bool hov = (s.dock_reorder_mode && !is_set)
                       ? (s.hovered_action == HitAction::DockReorderSlot && s.hovered_param == i)
                       : (!active && s.hovered_action == HitAction::SelectTab &&
                          s.hovered_param == static_cast<int>(tab));
        bool is_being_dragged = (s.dock_reorder_mode && s.dragging_dock_tab && i == s.drag_dock_slot && !is_set);
        float w = tab_w[i];

        float jiggle_y = (s.dock_reorder_mode && !is_set && !is_being_dragged)
                             ? (1.1f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 9.0f + static_cast<float>(i) * 1.1f))
                             : 0.0f;
        Rect r{x, item_y + jiggle_y, w, item_h};

        if (is_set) {
            float div_x = x - (gap + sep_extra) * 0.5f;
            c.draw_line({div_x, dock.y + 8.0f}, {div_x, dock.y + dock_h - 8.0f}, tp.border, 1.0f);
        }

        if (is_being_dragged) {
            // Leave subtle recessed ghost placeholder in slot while floating pill follows cursor
            c.fill_rounded_rect(Rect{x, item_y, w, item_h}, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f,
                                Color::rgba(255, 255, 255, 0.06f));
            c.stroke_rounded_rect(Rect{x, item_y, w, item_h}, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f,
                                  tp.border_strong, 1.0f);
            has_dragged = true;
            dragged_tab = tab;
            if (s.drag_dock_x > 1.0f && pill_scale > 0.1f) {
                float lx = (s.drag_dock_x - pill_origin_x) / pill_scale - 14.0f;
                dragged_draw_x = std::max(dock.x + pad_inner, std::min(dock.x + dock.w - 46.0f, lx));
            } else {
                dragged_draw_x = std::max(dock.x + pad_inner, std::min(dock.x + dock.w - 46.0f, x));
            }
        } else if (active && !is_set && !s.dock_reorder_mode) {
            const char* label = tab_label(tab, lang);
            draw_nav_icon(c, tab, {r.x + 15.0f, r.y + item_h * 0.5f}, 12.5f, tp.pill_active_text);
            draw_text_vcenter(c, label, Rect{r.x + 25.0f, r.y, r.w - 31.0f, item_h},
                              10.5f, FontWeight::Bold, false, tp.pill_active_text);
        } else {
            if (s.dock_reorder_mode && !is_set) {
                c.fill_rounded_rect(r, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f,
                                    hov ? tp.card_hover : tp.pill_bg);
                c.stroke_rounded_rect(r, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f,
                                      hov ? tp.border_strong : tp.border, 0.9f);
            } else if (hov && !active) {
                c.fill_rounded_rect(r, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, item_h * 0.5f, tp.nav_hover_bg);
            }
            Color icol = (active && !s.dock_reorder_mode) ? tp.pill_active_text
                                                          : ((hov || (s.dock_reorder_mode && !is_set)) ? tp.text : tp.nav_muted);
            draw_nav_icon(c, tab, {r.x + w * 0.5f, r.y + item_h * 0.5f}, is_set ? 14.5f : 13.0f, icol);
        }

        float step_gap = (i == 9) ? (gap + sep_extra) : gap;
        float hit_left = prev_hit_right;
        float hit_right = (i == 10) ? (dock.x + dock.w - 2.0f) : (x + w + step_gap * 0.5f);
        if (s.dock_reorder_mode && !is_set) {
            add_hit(out_hits, Rect{hit_left, hit_y, std::max(26.0f, hit_right - hit_left), hit_h},
                    HitAction::DockReorderSlot, i);
        } else {
            add_hit(out_hits, Rect{hit_left, hit_y, std::max(26.0f, hit_right - hit_left), hit_h},
                    HitAction::SelectTab, static_cast<int>(tab));
        }
        prev_hit_right = hit_right;
        x += w + step_gap;
    }

    if (has_dragged) {
        Rect fr{dragged_draw_x - 2.0f, item_y - 3.0f, 32.0f, item_h + 2.0f};
        c.fill_rounded_rect(fr, 14.0f, 14.0f, 14.0f, 14.0f, tp.pill_active_bg);
        draw_nav_icon(c, dragged_tab, {fr.x + fr.w * 0.5f, fr.y + fr.h * 0.5f}, 13.5f, tp.pill_active_text);
    }

    // Rightmost detached circular Dock Reorder button (same rounded-rect stroke inset & exact height as dock)
    Rect r_ed{dock.x + dock.w + reorder_gap, dock.y, dock_h, dock_h};
    float ed_r = dock_h * 0.5f;
    Point ec{r_ed.x + ed_r, r_ed.y + ed_r};
    bool ed_hov = (s.hovered_action == HitAction::ToggleDockReorder);
    c.fill_rounded_rect(r_ed, ed_r, ed_r, ed_r, ed_r,
                        s.dock_reorder_mode ? tp.pill_active_bg : (ed_hov ? tp.card_hover : tp.dock_bg));
    c.stroke_rounded_rect(r_ed, ed_r, ed_r, ed_r, ed_r,
                          s.dock_reorder_mode ? tp.pill_active_bg : (ed_hov ? tp.border_strong : tp.border), 1.0f);
    Color ed_col = s.dock_reorder_mode ? tp.pill_active_text : (ed_hov ? tp.text : tp.nav_muted);
    if (s.dock_reorder_mode) {
        // Crisp checkmark when editing
        c.draw_line({ec.x - 4.5f, ec.y + 0.5f}, {ec.x - 1.2f, ec.y + 3.8f}, ed_col, 1.7f);
        c.draw_line({ec.x - 1.2f, ec.y + 3.8f}, {ec.x + 5.0f, ec.y - 3.6f}, ed_col, 1.7f);
    } else {
        // Clean left-right reorder arrows icon
        c.draw_line({ec.x - 5.5f, ec.y - 2.6f}, {ec.x + 5.5f, ec.y - 2.6f}, ed_col, 1.35f);
        c.draw_line({ec.x + 2.8f, ec.y - 5.0f}, {ec.x + 5.5f, ec.y - 2.6f}, ed_col, 1.35f);
        c.draw_line({ec.x + 2.8f, ec.y - 0.2f}, {ec.x + 5.5f, ec.y - 2.6f}, ed_col, 1.35f);
        c.draw_line({ec.x - 5.5f, ec.y + 2.6f}, {ec.x + 5.5f, ec.y + 2.6f}, ed_col, 1.35f);
        c.draw_line({ec.x - 2.8f, ec.y + 0.2f}, {ec.x - 5.5f, ec.y + 2.6f}, ed_col, 1.35f);
        c.draw_line({ec.x - 2.8f, ec.y + 5.0f}, {ec.x - 5.5f, ec.y + 2.6f}, ed_col, 1.35f);
    }
    add_hit(out_hits, r_ed.inset(-2.0f, -2.0f), HitAction::ToggleDockReorder);
}

void draw_tab_apps(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    int max_cap = sanitize_apps_max_count(s.settings.apps_max_count);

    std::vector<int> visible_indices;
    for (int i = 0; i < static_cast<int>(s.apps.size()); ++i) {
        if (!s.apps[i].hidden) visible_indices.push_back(i);
    }

    draw_text_vcenter(c, tr_text(lang, "Apps", "Uygulamalar"), Rect{content.x, content.y, 120.0f, 22.0f},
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
    draw_text_vcenter(c, sub, Rect{content.x + 112.0f, content.y, 170.0f, 22.0f},
                      11.0f, FontWeight::Regular, false, tp.muted);

    Rect r_add{content.x + content.w - 82.0f, content.y, 82.0f, 23.0f};
    draw_pill_btn(c, r_add, tr_text(lang, "+ Add", "+ Ekle"), tp.pill_active_bg, Color{0, 0, 0, 0}, tp.pill_active_text, 10.5f);
    add_hit(out_hits, r_add, HitAction::AddAppPicker);

    if (visible_indices.empty()) {
        Rect emp{content.x, content.y + 30.0f, content.w, content.h - 32.0f};
        draw_glass_card(c, emp, 16.0f, false, false);
        draw_text_vcenter(c, tr_text(lang, "No apps listed yet", "Henüz uygulama eklenmedi"),
                          Rect{emp.x, emp.y + 28.0f, emp.w, 20.0f}, 13.0f, FontWeight::SemiBold, false, tp.text, TextAlign::Center);
        draw_text_vcenter(c, tr_text(lang, "Add your favorite apps or scan the PC for frequent ones.",
                                     "Sık kullandığınız uygulamaları tarayın veya kendiniz ekleyin."),
                          Rect{emp.x + 24.0f, emp.y + 52.0f, emp.w - 48.0f, 18.0f}, 11.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center);
        Rect r_emp_add{emp.x + emp.w * 0.5f - 62.0f, emp.y + 82.0f, 124.0f, 28.0f};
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
        draw_glass_card(c, rt, 14.0f, hov, hov);

        Rect icon_box{rt.x + 11.0f, rt.y + (th - 32.0f) * 0.5f, 32.0f, 32.0f};
        if (!c.draw_file_icon(app.path, icon_box, 8.0f)) {
            draw_app_badge_fallback(c, icon_box, app.name, 8.0f);
        }

        if (app.pinned) {
            draw_text_vcenter(c, app.name, Rect{rt.x + 50.0f, rt.y + th * 0.5f - 17.0f, rt.w - 76.0f, 16.0f},
                              11.5f, FontWeight::SemiBold, false, tp.text);
            draw_text_vcenter(c, tr_text(lang, "Pinned", "Sabitli"), Rect{rt.x + 50.0f, rt.y + th * 0.5f + 1.0f, rt.w - 76.0f, 14.0f},
                              9.5f, FontWeight::Medium, false, tp.mid);
        } else {
            draw_text_vcenter(c, app.name, Rect{rt.x + 50.0f, rt.y, rt.w - 76.0f, th},
                              11.5f, FontWeight::SemiBold, false, tp.text);
        }

        add_hit(out_hits, Rect{rt.x, rt.y, rt.w - 23.0f, rt.h}, HitAction::LaunchApp, slot);

        Rect r_pin{rt.x + rt.w - 23.0f, rt.y + 3.0f, 20.0f, 20.0f};
        bool pin_hov = (s.hovered_action == HitAction::TogglePinApp && s.hovered_param == slot);
        draw_icon_pin(c, {r_pin.x + 10.0f, r_pin.y + 10.0f}, 12.0f,
                      app.pinned ? tp.hi : (pin_hov ? tp.text.with_alpha(0.85f) : tp.text.with_alpha(0.32f)),
                      app.pinned);
        add_hit(out_hits, r_pin, HitAction::TogglePinApp, slot);

        Rect r_rm{rt.x + rt.w - 22.0f, rt.y + rt.h - 22.0f, 18.0f, 18.0f};
        draw_text_vcenter(c, "×", r_rm, 11.5f, FontWeight::Bold, false, tp.text.with_alpha(0.38f), TextAlign::Center);
        add_hit(out_hits, r_rm, HitAction::HideApp, slot);
    }
}

void draw_home_look_picker(Canvas& c, const AppState& s, Rect area, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) {
        out_metrics->home_looks_max_scroll = 0.0f;
    }
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();

    // 6 Curated Home Layouts (spacious 3x2 grid — standard Titanium glass theme)
    draw_text_vcenter(c, tr_text(lang, "Home Layout", "Ana Ekran Düzeni"),
                      Rect{area.x, area.y + 2.0f, 240.0f, 18.0f},
                      11.8f, FontWeight::SemiBold, false, tp.text);
    draw_text_vcenter(c, tr_text(lang, "6 Curated Layouts", "6 Özel Düzen"),
                      Rect{area.x + area.w - 180.0f, area.y + 2.0f, 180.0f, 18.0f},
                      10.0f, FontWeight::Regular, false, tp.muted, TextAlign::Right);

    static constexpr const char* kNamesEn[kHomeLookCount] = {
        "Split", "Monolith", "Studio", "Ribbon", "Cinema", "Orbit"
    };
    static constexpr const char* kNamesTr[kHomeLookCount] = {
        "Bölünmüş", "Monolit", "Stüdyo", "Şerit", "Sinema", "Yörünge"
    };

    float gy = area.y + 28.0f;
    float gh = std::max(160.0f, (area.y + area.h) - gy);
    const float row_gap = 10.0f;
    const float col_gap = 10.0f;
    const float card_h = (gh - row_gap) * 0.5f;
    const float cw = (area.w - col_gap * 2.0f) / 3.0f;

    for (int i = 0; i < kHomeLookCount; ++i) {
        int row = i / 3;
        int col = i % 3;
        Rect rc{area.x + static_cast<float>(col) * (cw + col_gap),
                gy + static_cast<float>(row) * (card_h + row_gap),
                cw, card_h};

        bool sel = (static_cast<int>(s.settings.home_look) == i);
        bool hov = (s.hovered_action == HitAction::SelectHomeLook && s.hovered_param == i);
        draw_glass_card(c, rc, 13.0f, sel || hov, sel);
        if (sel) {
            c.stroke_rounded_rect(rc, 13.0f, 13.0f, 13.0f, 13.0f, tp.hi, 1.5f);
        }

        Color p_txt = tp.text;
        Color p_mut = tp.muted;
        Color p_blk = tp.text.with_alpha(0.11f);
        Color p_lin = tp.border_strong;
        float mid_y = rc.y + (rc.h - 24.0f) * 0.5f;

        switch (i) {
            case 0: // Swiss Rail
                draw_text_vcenter(c, s.clock_text, Rect{rc.x + 12.0f, mid_y - 10.0f, 56.0f, 22.0f}, 14.5f, FontWeight::Bold, false, p_txt);
                c.draw_line({rc.x + rc.w * 0.48f, mid_y - 18.0f}, {rc.x + rc.w * 0.48f, mid_y + 18.0f}, p_lin, 1.0f);
                c.draw_line({rc.x + rc.w * 0.56f, mid_y - 6.0f}, {rc.x + rc.w - 14.0f, mid_y - 6.0f}, p_txt.with_alpha(0.68f), 2.2f);
                c.draw_line({rc.x + rc.w * 0.56f, mid_y + 6.0f}, {rc.x + rc.w - 28.0f, mid_y + 6.0f}, p_mut, 1.8f);
                break;
            case 1: // Monolith (with small Piko eyes at top center)
                draw_eye_disc(c, {rc.x + rc.w * 0.5f, mid_y - 19.0f}, 11.0f, MascotMood::Idle, false, {0, 0}, 0.0, false);
                draw_text_vcenter(c, s.clock_text, Rect{rc.x + 10.0f, mid_y - 10.0f, rc.w - 20.0f, 22.0f}, 15.5f, FontWeight::Bold, false, p_txt, TextAlign::Center);
                c.fill_rounded_rect(Rect{rc.x + rc.w * 0.28f, mid_y + 15.0f, rc.w * 0.44f, 7.0f}, 3.5f, 3.5f, 3.5f, 3.5f, p_blk);
                break;
            case 2: // Studio
                c.fill_rounded_rect(Rect{rc.x + 12.0f, mid_y - 19.0f, (rc.w - 30.0f) * 0.5f, 38.0f}, 7, 7, 7, 7, p_blk);
                c.fill_rounded_rect(Rect{rc.x + 18.0f + (rc.w - 30.0f) * 0.5f, mid_y - 19.0f, (rc.w - 30.0f) * 0.5f, 38.0f}, 7, 7, 7, 7, p_blk);
                draw_text_vcenter(c, s.clock_text, Rect{rc.x + 14.0f, mid_y - 9.0f, 52.0f, 18.0f}, 11.5f, FontWeight::Bold, false, p_txt);
                break;
            case 3: // Ribbon
                c.fill_rounded_rect(Rect{rc.x + 11.0f, mid_y - 13.0f, rc.w - 22.0f, 26.0f}, 13, 13, 13, 13, p_blk);
                c.stroke_rounded_rect(Rect{rc.x + 11.0f, mid_y - 13.0f, rc.w - 22.0f, 26.0f}, 13, 13, 13, 13, p_lin, 0.9f);
                draw_text_vcenter(c, s.clock_text, Rect{rc.x + 18.0f, mid_y - 9.0f, 46.0f, 18.0f}, 11.0f, FontWeight::Bold, false, p_txt);
                c.draw_line({rc.x + rc.w * 0.50f, mid_y - 7.0f}, {rc.x + rc.w * 0.50f, mid_y + 7.0f}, p_lin, 0.9f);
                c.draw_line({rc.x + rc.w * 0.58f, mid_y}, {rc.x + rc.w - 19.0f, mid_y}, p_mut, 1.8f);
                break;
            case 4: // Cinema
                draw_text_vcenter(c, s.clock_text, Rect{rc.x + 13.0f, mid_y - 18.0f, 56.0f, 20.0f}, 14.0f, FontWeight::Bold, false, p_txt);
                c.fill_rounded_rect(Rect{rc.x + 13.0f, mid_y + 8.0f, rc.w - 26.0f, 12.0f}, 6, 6, 6, 6, p_blk);
                break;
            default: { // Orbit
                Point oc{rc.x + rc.w * 0.5f, mid_y};
                c.stroke_circle(oc, 20.0f, p_lin, 1.3f);
                c.stroke_arc(oc, 20.0f, -90.0f, 220.0f, tp.hi, 1.8f);
                c.fill_circle({oc.x + std::cos(130.0f * 3.14159265f / 180.0f) * 20.0f,
                               oc.y + std::sin(130.0f * 3.14159265f / 180.0f) * 20.0f}, 2.4f, tp.hi);
                draw_text_vcenter(c, s.clock_text, Rect{oc.x - 24.0f, oc.y - 8.0f, 48.0f, 16.0f}, 10.0f, FontWeight::Bold, false, p_txt, TextAlign::Center);
                break;
            }
        }

        std::string lbl = tr_text(lang, kNamesEn[i], kNamesTr[i]);
        draw_text_vcenter(c, lbl, Rect{rc.x + 8.0f, rc.y + rc.h - 24.0f, rc.w - 16.0f, 18.0f},
                          10.5f, FontWeight::SemiBold, false, sel ? p_txt : p_mut, TextAlign::Center);
        add_hit(out_hits, rc, HitAction::SelectHomeLook, i);
    }
}

void draw_tab_home(Canvas& c, const AppState& s, Rect content, std::vector<HitRegion>* out_hits, DrawMetrics* out_metrics) {
    if (out_metrics) {
        out_metrics->home_looks_max_scroll = 0.0f;
    }
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;
    Color hi = tp.hi;

    HomeLook look = s.settings.home_look;

    auto weather_line = [&]() -> std::string {
        if (s.settings.weather_enabled && s.weather.loaded) {
            return s.weather.city + " · " + std::to_string(s.weather.current_temp) + "° · " + s.weather.summary;
        }
        return s.date_text;
    };
    auto weather_short = [&]() -> std::string {
        if (s.settings.weather_enabled && s.weather.loaded) {
            return s.weather.city + " · " + std::to_string(s.weather.current_temp) + "°";
        }
        return s.date_text;
    };
    auto draw_media_art = [&](Rect art_r, float rad) {
        c.fill_rounded_rect(art_r, rad, rad, rad, rad, tp.pill_bg);
        if (s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
            c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(), art_r, rad);
        } else {
            draw_nav_icon(c, ExpandedTab::Music, {art_r.x + art_r.w * 0.5f, art_r.y + art_r.h * 0.5f},
                          art_r.h * 0.45f, s.media.active ? white : muted);
        }
        c.stroke_rounded_rect(art_r, rad, rad, rad, rad, tp.border_strong, 0.9f);
    };
    auto live_status_title = [&]() -> std::string {
        if (s.media.active && !s.media.title.empty()) return s.media.title;
        if (s.focus.running) return tr_text(lang, "Focus", "Odak") + std::string(" · ") + format_mmss(s.focus.remaining_sec);
        if (s.stopwatch.running) return tr_text(lang, "Stopwatch", "Kronometre") + std::string(" · ") + format_stopwatch(s.stopwatch.elapsed_sec);
        if (s.mail.configured && s.mail.connected) {
            return format_compact_count(s.mail.unread_count, lang) + " " + tr_text(lang, "unread", "okunmamış");
        }
        return tr_text(lang, "Nothing playing", "Çalan medya yok");
    };
    auto live_status_sub = [&]() -> std::string {
        if (s.media.active && !s.media.artist.empty()) return s.media.artist;
        if (s.media.active && !s.media.player.empty()) return s.media.player;
        if (s.focus.running) return tr_text(lang, "Timer active", "Sayaç çalışıyor");
        if (s.stopwatch.running) return tr_text(lang, "Stopwatch active", "Kronometre çalışıyor");
        if (s.mail.configured && s.mail.connected) return s.mail.account_email;
        return tr_text(lang, "Click to open Music", "Müziği açmak için tıklayın");
    };
    auto live_status_tab = [&]() -> ExpandedTab {
        if (s.media.active) return ExpandedTab::Music;
        if (s.focus.running || s.stopwatch.running) return ExpandedTab::Clock;
        if (s.mail.configured && s.mail.connected) return ExpandedTab::Mail;
        return ExpandedTab::Music;
    };
    const bool show_media_ctrls = (s.media.active && !s.media.title.empty());
    auto draw_mini_media_controls = [&](Point center, float btn_h) {
        float d_mid = btn_h;
        float d_side = std::round(btn_h * 0.84f);
        float gap = std::max(4.0f, std::round(btn_h * 0.22f));
        float r_mid = d_mid * 0.5f;
        float r_side = d_side * 0.5f;

        bool hov_prev = (s.hovered_action == HitAction::MediaPrev);
        bool hov_play = (s.hovered_action == HitAction::MediaPlayPause);
        bool hov_next = (s.hovered_action == HitAction::MediaNext);

        Rect r_prev{center.x - r_mid - gap - d_side, center.y - r_side, d_side, d_side};
        Rect r_play{center.x - r_mid, center.y - r_mid, d_mid, d_mid};
        Rect r_next{center.x + r_mid + gap, center.y - r_side, d_side, d_side};

        c.fill_rounded_rect(r_prev, r_side, r_side, r_side, r_side, hov_prev ? tp.card_hover : tp.pill_bg);
        c.stroke_rounded_rect(r_prev, r_side, r_side, r_side, r_side, hov_prev ? tp.border_strong : tp.border, 0.9f);
        draw_icon_prev(c, {r_prev.x + r_side, center.y}, d_side * 0.44f, hov_prev ? tp.hi : white);
        add_hit(out_hits, r_prev.inset(-1.5f, -1.5f), HitAction::MediaPrev);

        c.fill_rounded_rect(r_play, r_mid, r_mid, r_mid, r_mid,
                            hov_play ? tp.hi : tp.pill_active_bg);
        if (s.media.playing) {
            draw_icon_pause(c, {center.x, center.y}, d_mid * 0.42f, tp.pill_active_text);
        } else {
            draw_icon_play(c, {center.x + 1.0f, center.y}, d_mid * 0.42f, tp.pill_active_text);
        }
        add_hit(out_hits, r_play.inset(-1.5f, -1.5f), HitAction::MediaPlayPause);

        c.fill_rounded_rect(r_next, r_side, r_side, r_side, r_side, hov_next ? tp.card_hover : tp.pill_bg);
        c.stroke_rounded_rect(r_next, r_side, r_side, r_side, r_side, hov_next ? tp.border_strong : tp.border, 0.9f);
        draw_icon_next(c, {r_next.x + r_side, center.y}, d_side * 0.44f, hov_next ? tp.hi : white);
        add_hit(out_hits, r_next.inset(-1.5f, -1.5f), HitAction::MediaNext);
    };

    // 0: Split (Bölünmüş) — ultra-minimal typography + hairline vertical split
    if (look == HomeLook::SwissRail) {
        float div_x = content.x + content.w * 0.45f;
        draw_text_vcenter(c, s.clock_text, Rect{content.x + 8.0f, content.y + 34.0f, div_x - content.x - 24.0f, 64.0f},
                          54.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.date_text, Rect{content.x + 10.0f, content.y + 104.0f, div_x - content.x - 24.0f, 18.0f},
                          12.5f, FontWeight::Medium, false, muted);
        draw_text_vcenter(c, weather_short(), Rect{content.x + 10.0f, content.y + 126.0f, div_x - content.x - 24.0f, 16.0f},
                          11.0f, FontWeight::Regular, false, dim);
        add_hit(out_hits, Rect{content.x, content.y + 20.0f, div_x - content.x - 12.0f, content.h - 40.0f},
                HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        c.draw_line({div_x, content.y + 24.0f}, {div_x, content.y + content.h - 24.0f}, tp.border, 1.0f);

        float rx = div_x + 26.0f;
        float rw = content.x + content.w - rx - 8.0f;
        Rect r_med{rx, content.y + 30.0f, rw, 58.0f};
        draw_media_art(Rect{r_med.x, r_med.y + 5.0f, 48.0f, 48.0f}, 11.0f);
        float text_w = show_media_ctrls ? std::max(80.0f, r_med.w - 60.0f - 98.0f) : (r_med.w - 64.0f);
        draw_text_vcenter(c, live_status_title(), Rect{r_med.x + 60.0f, r_med.y + 8.0f, text_w, 20.0f},
                          13.5f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, live_status_sub(), Rect{r_med.x + 60.0f, r_med.y + 30.0f, text_w, 16.0f},
                          11.0f, FontWeight::Regular, false, muted);
        add_hit(out_hits, r_med, HitAction::SelectTab, static_cast<int>(live_status_tab()));
        if (show_media_ctrls) {
            draw_mini_media_controls({r_med.x + r_med.w - 46.0f, r_med.y + 29.0f}, 28.0f);
        }

        c.draw_line({rx, content.y + 104.0f}, {rx + rw, content.y + 104.0f}, tp.border, 1.0f);

        Rect r_t{rx, content.y + 116.0f, rw * 0.48f, 34.0f};
        draw_nav_icon(c, ExpandedTab::Clock, {r_t.x + 10.0f, r_t.y + 17.0f}, 12.0f, muted);
        draw_text_vcenter(c, s.stopwatch.running ? format_stopwatch(s.stopwatch.elapsed_sec) : format_mmss(s.focus.remaining_sec),
                          Rect{r_t.x + 24.0f, r_t.y, r_t.w - 28.0f, 34.0f}, 12.0f, FontWeight::SemiBold, true, white);
        add_hit(out_hits, r_t, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));

        Rect r_m{rx + rw * 0.52f, content.y + 116.0f, rw * 0.48f, 34.0f};
        draw_nav_icon(c, ExpandedTab::Mail, {r_m.x + 10.0f, r_m.y + 17.0f}, 12.0f, muted);
        std::string mval = s.mail.configured ? format_compact_count(s.mail.unread_count, lang) : "—";
        draw_text_vcenter(c, mval + " " + tr_text(lang, "mail", "posta"),
                          Rect{r_m.x + 24.0f, r_m.y, r_m.w - 28.0f, 34.0f}, 11.5f, FontWeight::Medium, false, muted);
        add_hit(out_hits, r_m, HitAction::SelectTab, static_cast<int>(ExpandedTab::Mail));
        return;
    }

    // 1: Monolith — quiet Zen-style Piko eyes top-center + serene hero clock + floating micro pill with media controls
    if (look == HomeLook::Monolith) {
        Point ec{content.x + content.w * 0.5f, content.y + 20.0f};
        draw_eye_disc(c, ec, 24.0f, s.mood, s.eyes_closed, {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false);
        add_hit(out_hits, Rect{ec.x - 18.0f, ec.y - 14.0f, 36.0f, 28.0f}, HitAction::PokeMascot, 0, true);

        draw_text_vcenter(c, s.clock_text, Rect{content.x, content.y + 38.0f, content.w, 60.0f},
                          52.0f, FontWeight::Bold, false, white, TextAlign::Center);
        draw_text_vcenter(c, weather_line(), Rect{content.x + 40.0f, content.y + 101.0f, content.w - 80.0f, 18.0f},
                          11.8f, FontWeight::Medium, false, muted, TextAlign::Center);
        add_hit(out_hits, Rect{content.x + 140.0f, content.y + 96.0f, content.w - 280.0f, 26.0f},
                HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        std::string pill_txt = live_status_title();
        float tw_pill = c.measure_text_width(pill_txt, 11.2f, FontWeight::Medium, false);
        float pw = show_media_ctrls
                       ? std::max(256.0f, std::min(440.0f, tw_pill + 142.0f))
                       : std::max(180.0f, std::min(340.0f, tw_pill + 52.0f));
        Rect mp{content.x + (content.w - pw) * 0.5f, content.y + 130.0f, pw, 34.0f};
        c.fill_rounded_rect(mp, 17.0f, 17.0f, 17.0f, 17.0f, tp.pill_bg);
        c.stroke_rounded_rect(mp, 17.0f, 17.0f, 17.0f, 17.0f, tp.border, 1.0f);
        draw_nav_icon(c, live_status_tab(), {mp.x + 18.0f, mp.y + 17.0f}, 11.5f, hi);
        float p_txt_w = show_media_ctrls ? std::max(60.0f, mp.w - 134.0f) : (mp.w - 44.0f);
        draw_text_vcenter(c, pill_txt, Rect{mp.x + 32.0f, mp.y, p_txt_w, mp.h},
                          11.2f, FontWeight::Medium, false, white, TextAlign::Left);
        add_hit(out_hits, mp, HitAction::SelectTab, static_cast<int>(live_status_tab()));
        if (show_media_ctrls) {
            c.draw_line({mp.x + mp.w - 92.0f, mp.y + 8.0f}, {mp.x + mp.w - 92.0f, mp.y + mp.h - 8.0f}, tp.border, 1.0f);
            draw_mini_media_controls({mp.x + mp.w - 47.0f, mp.y + 17.0f}, 24.0f);
        }
        return;
    }

    // 2: Studio — two balanced calm frosted glass cards
    if (look == HomeLook::Studio) {
        float hw = (content.w - 14.0f) * 0.5f;
        Rect lc{content.x, content.y + 8.0f, hw, content.h - 14.0f};
        Rect rc{content.x + hw + 14.0f, content.y + 8.0f, hw, content.h - 14.0f};
        draw_glass_card(c, lc, 16.0f, false, false);
        draw_glass_card(c, rc, 16.0f, false, false);

        draw_text_vcenter(c, s.clock_text, Rect{lc.x + 20.0f, lc.y + 20.0f, lc.w - 40.0f, 52.0f}, 44.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.date_text, Rect{lc.x + 22.0f, lc.y + 76.0f, lc.w - 44.0f, 18.0f}, 12.0f, FontWeight::Medium, false, muted);
        if (s.settings.weather_enabled && s.weather.loaded) {
            draw_weather_icon(c, s.weather.weather_code, {lc.x + 32.0f, lc.y + lc.h - 28.0f}, 22.0f);
            draw_text_vcenter(c, weather_line(), Rect{lc.x + 50.0f, lc.y + lc.h - 38.0f, lc.w - 66.0f, 20.0f},
                              11.2f, FontWeight::Medium, false, muted);
        }
        add_hit(out_hits, lc, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        draw_media_art(Rect{rc.x + 20.0f, rc.y + 18.0f, 52.0f, 52.0f}, 12.0f);
        draw_text_vcenter(c, live_status_title(), Rect{rc.x + 84.0f, rc.y + 22.0f, rc.w - 100.0f, 22.0f},
                          14.0f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, live_status_sub(), Rect{rc.x + 84.0f, rc.y + 45.0f, rc.w - 100.0f, 18.0f},
                          11.5f, FontWeight::Regular, false, muted);
        Rect bar{rc.x + 20.0f, rc.y + rc.h - 22.0f, rc.w - 40.0f, 4.0f};
        c.fill_rounded_rect(bar, 2, 2, 2, 2, tp.input_bg);
        float mf = (s.media.active && s.media.duration_sec > 1.0)
                       ? std::max(0.0f, std::min(1.0f, static_cast<float>(s.media.elapsed_sec / s.media.duration_sec)))
                       : 0.0f;
        if (mf > 0.01f) c.fill_rounded_rect(Rect{bar.x, bar.y, bar.w * mf, bar.h}, 2, 2, 2, 2, hi);
        add_hit(out_hits, rc, HitAction::SelectTab, static_cast<int>(live_status_tab()));
        if (show_media_ctrls) {
            Rect ctrl_cap{rc.x + (rc.w - 122.0f) * 0.5f, rc.y + 84.0f, 122.0f, 38.0f};
            c.fill_rounded_rect(ctrl_cap, 19.0f, 19.0f, 19.0f, 19.0f, tp.input_bg);
            c.stroke_rounded_rect(ctrl_cap, 19.0f, 19.0f, 19.0f, 19.0f, tp.border, 0.9f);
            draw_mini_media_controls({ctrl_cap.x + ctrl_cap.w * 0.5f, ctrl_cap.y + ctrl_cap.h * 0.5f}, 28.0f);
        }
        return;
    }

    // 3: Ribbon — single calm horizontal frosted capsule divided into 3 serene zones
    if (look == HomeLook::Ribbon) {
        Rect rib{content.x + 6.0f, content.y + (content.h - 94.0f) * 0.5f, content.w - 12.0f, 94.0f};
        draw_glass_card(c, rib, 22.0f, false, false);
        float z1 = rib.w * 0.30f;
        float z2 = rib.w * 0.30f;
        float z3 = rib.w - z1 - z2;

        draw_text_vcenter(c, s.clock_text, Rect{rib.x + 22.0f, rib.y + 18.0f, z1 - 28.0f, 38.0f}, 34.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.date_text, Rect{rib.x + 24.0f, rib.y + 60.0f, z1 - 28.0f, 16.0f}, 11.0f, FontWeight::Regular, false, muted);
        add_hit(out_hits, Rect{rib.x, rib.y, z1, rib.h}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));

        c.draw_line({rib.x + z1, rib.y + 20.0f}, {rib.x + z1, rib.y + rib.h - 20.0f}, tp.border, 1.0f);

        float x2 = rib.x + z1 + 18.0f;
        draw_weather_icon(c, s.weather.loaded ? s.weather.weather_code : 1, {x2 + 16.0f, rib.y + rib.h * 0.5f}, 26.0f);
        std::string tmp_s = s.weather.loaded ? (std::to_string(s.weather.current_temp) + "°") : "--°";
        draw_text_vcenter(c, tmp_s, Rect{x2 + 38.0f, rib.y + 20.0f, z2 - 60.0f, 32.0f}, 26.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.weather.loaded ? s.weather.city : s.settings.weather_city,
                          Rect{x2 + 38.0f, rib.y + 56.0f, z2 - 60.0f, 18.0f}, 11.2f, FontWeight::Medium, false, muted);
        add_hit(out_hits, Rect{rib.x + z1, rib.y, z2, rib.h}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        c.draw_line({rib.x + z1 + z2, rib.y + 20.0f}, {rib.x + z1 + z2, rib.y + rib.h - 20.0f}, tp.border, 1.0f);

        float x3 = rib.x + z1 + z2 + 18.0f;
        if (show_media_ctrls) {
            draw_media_art(Rect{x3, rib.y + 11.0f, 36.0f, 36.0f}, 8.0f);
            draw_text_vcenter(c, live_status_title(), Rect{x3 + 46.0f, rib.y + 11.0f, z3 - 78.0f, 18.0f}, 12.2f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, live_status_sub(), Rect{x3 + 46.0f, rib.y + 30.0f, z3 - 78.0f, 15.0f}, 10.4f, FontWeight::Regular, false, muted);
            add_hit(out_hits, Rect{rib.x + z1 + z2, rib.y, z3, rib.h}, HitAction::SelectTab, static_cast<int>(live_status_tab()));
            draw_mini_media_controls({rib.x + z1 + z2 + z3 * 0.5f, rib.y + 68.0f}, 24.0f);
        } else {
            draw_media_art(Rect{x3, rib.y + 24.0f, 46.0f, 46.0f}, 10.0f);
            draw_text_vcenter(c, live_status_title(), Rect{x3 + 58.0f, rib.y + 25.0f, z3 - 86.0f, 20.0f}, 12.8f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, live_status_sub(), Rect{x3 + 58.0f, rib.y + 47.0f, z3 - 86.0f, 16.0f}, 10.8f, FontWeight::Regular, false, muted);
            add_hit(out_hits, Rect{rib.x + z1 + z2, rib.y, z3, rib.h}, HitAction::SelectTab, static_cast<int>(live_status_tab()));
        }
        return;
    }

    // 4: Cinema — widescreen hero time top + sleek full-width glass media strip bottom
    if (look == HomeLook::Cinema) {
        draw_text_vcenter(c, s.clock_text, Rect{content.x + 12.0f, content.y + 14.0f, 260.0f, 60.0f}, 52.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.date_text, Rect{content.x + 14.0f, content.y + 76.0f, 260.0f, 18.0f}, 12.0f, FontWeight::Medium, false, muted);

        std::string tmp_s = s.weather.loaded ? (std::to_string(s.weather.current_temp) + "°") : "--°";
        draw_text_vcenter(c, tmp_s, Rect{content.x + content.w - 172.0f, content.y + 18.0f, 160.0f, 44.0f},
                          36.0f, FontWeight::Bold, false, white, TextAlign::Right);
        draw_text_vcenter(c, s.weather.loaded ? s.weather.city : s.settings.weather_city,
                          Rect{content.x + content.w - 172.0f, content.y + 66.0f, 160.0f, 18.0f},
                          11.5f, FontWeight::Regular, false, muted, TextAlign::Right);
        add_hit(out_hits, Rect{content.x + content.w - 176.0f, content.y + 14.0f, 164.0f, 74.0f},
                HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        Rect mb{content.x + 8.0f, content.y + content.h - 56.0f, content.w - 16.0f, 48.0f};
        draw_glass_card(c, mb, 14.0f, false, false);
        draw_media_art(Rect{mb.x + 9.0f, mb.y + 9.0f, 30.0f, 30.0f}, 7.0f);
        draw_text_vcenter(c, live_status_title(), Rect{mb.x + 50.0f, mb.y + 7.0f, mb.w - 176.0f, 18.0f}, 12.5f, FontWeight::SemiBold, false, white);
        draw_text_vcenter(c, live_status_sub(), Rect{mb.x + 50.0f, mb.y + 25.0f, mb.w - 176.0f, 15.0f}, 10.5f, FontWeight::Regular, false, muted);
        add_hit(out_hits, mb, HitAction::SelectTab, static_cast<int>(live_status_tab()));
        if (show_media_ctrls) {
            draw_mini_media_controls({mb.x + mb.w - 58.0f, mb.y + mb.h * 0.5f}, 30.0f);
        } else {
            draw_text_vcenter(c, tr_text(lang, "Open →", "Aç →"),
                              Rect{mb.x + mb.w - 110.0f, mb.y, 96.0f, mb.h}, 10.5f, FontWeight::Medium, false, muted, TextAlign::Right);
        }
        return;
    }

    // 5: Orbit — continuous smooth sweeping orbital seconds ring around centered time + floating side chips
    {
        Point oc{content.x + content.w * 0.5f, content.y + content.h * 0.50f};
        float rr = 64.0f;
        c.fill_circle(oc, rr, tp.card);
        c.stroke_circle(oc, rr, tp.border, 2.0f);
        double sec_smooth = std::fmod(std::max(0.0, s.current_second_smooth), 60.0);
        float frac = (s.focus.running && s.focus.total_sec > 0)
                         ? std::max(0.0f, std::min(1.0f, static_cast<float>(s.focus.remaining_sec) / static_cast<float>(s.focus.total_sec)))
                         : static_cast<float>(sec_smooth / 60.0);
        float sweep = frac * 360.0f;
        if (sweep > 0.4f) {
            c.stroke_arc(oc, rr, -90.0f, sweep, hi, 2.4f);
        }
        float tip_rad = (-90.0f + sweep) * 3.14159265f / 180.0f;
        Point tip{oc.x + std::cos(tip_rad) * rr, oc.y + std::sin(tip_rad) * rr};
        c.fill_circle(tip, 5.2f, hi.with_alpha(0.24f));
        c.fill_circle(tip, 3.0f, hi);

        draw_text_vcenter(c, s.clock_text, Rect{oc.x - 52.0f, oc.y - 20.0f, 104.0f, 30.0f}, 26.0f, FontWeight::Bold, false, white, TextAlign::Center);
        draw_text_vcenter(c, s.date_text, Rect{oc.x - 52.0f, oc.y + 12.0f, 104.0f, 14.0f}, 9.5f, FontWeight::Medium, false, muted, TextAlign::Center);
        add_hit(out_hits, Rect{oc.x - rr, oc.y - rr, rr * 2.0f, rr * 2.0f}, HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock));

        Rect lc{content.x + 12.0f, oc.y - 28.0f, 194.0f, 56.0f};
        draw_glass_card(c, lc, 14.0f, false, false);
        draw_weather_icon(c, s.weather.loaded ? s.weather.weather_code : 1, {lc.x + 26.0f, lc.y + 28.0f}, 24.0f);
        draw_text_vcenter(c, s.weather.loaded ? (std::to_string(s.weather.current_temp) + "°") : "--°",
                          Rect{lc.x + 48.0f, lc.y + 8.0f, lc.w - 58.0f, 22.0f}, 18.0f, FontWeight::Bold, false, white);
        draw_text_vcenter(c, s.weather.loaded ? s.weather.city : s.settings.weather_city,
                          Rect{lc.x + 48.0f, lc.y + 32.0f, lc.w - 58.0f, 16.0f}, 10.5f, FontWeight::Regular, false, muted);
        add_hit(out_hits, lc, HitAction::SelectTab, static_cast<int>(ExpandedTab::Weather));

        if (show_media_ctrls) {
            Rect rc{content.x + content.w - 208.0f, oc.y - 43.0f, 196.0f, 86.0f};
            draw_glass_card(c, rc, 14.0f, false, false);
            draw_media_art(Rect{rc.x + 10.0f, rc.y + 9.0f, 34.0f, 34.0f}, 8.0f);
            draw_text_vcenter(c, live_status_title(), Rect{rc.x + 52.0f, rc.y + 9.0f, rc.w - 62.0f, 17.0f}, 11.6f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, live_status_sub(), Rect{rc.x + 52.0f, rc.y + 27.0f, rc.w - 62.0f, 15.0f}, 10.0f, FontWeight::Regular, false, muted);
            c.draw_line({rc.x + 12.0f, rc.y + 49.0f}, {rc.x + rc.w - 12.0f, rc.y + 49.0f}, tp.border, 0.9f);
            add_hit(out_hits, rc, HitAction::SelectTab, static_cast<int>(live_status_tab()));
            draw_mini_media_controls({rc.x + rc.w * 0.5f, rc.y + 68.0f}, 24.0f);
        } else {
            Rect rc{content.x + content.w - 206.0f, oc.y - 28.0f, 194.0f, 56.0f};
            draw_glass_card(c, rc, 14.0f, false, false);
            draw_media_art(Rect{rc.x + 10.0f, rc.y + 10.0f, 36.0f, 36.0f}, 8.0f);
            draw_text_vcenter(c, live_status_title(), Rect{rc.x + 54.0f, rc.y + 10.0f, rc.w - 64.0f, 18.0f}, 11.8f, FontWeight::SemiBold, false, white);
            draw_text_vcenter(c, live_status_sub(), Rect{rc.x + 54.0f, rc.y + 30.0f, rc.w - 64.0f, 15.0f}, 10.2f, FontWeight::Regular, false, muted);
            add_hit(out_hits, rc, HitAction::SelectTab, static_cast<int>(live_status_tab()));
        }
    }
}

void draw_quick_menu(Canvas& c, const AppState& s, Rect full_rect, std::vector<HitRegion>* out_hits) {
    Language lang = s.settings.language;
    ThemePalette tp = resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    Rect top_pill{full_rect.x + (full_rect.w - 86.0f) * 0.5f, full_rect.y, 86.0f, 26.0f};
    float top_rad = (top_offset_px_for_settings(s.settings) <= 0.5f) ? 0.0f : 13.0f;
    draw_black_glass_shell(c, top_pill, top_rad, top_rad, 13, 13, tp.shell_border, Color{0, 0, 0, 0}, 0.0f);
    draw_eye_disc(c, {top_pill.x + 43.0f, top_pill.y + 13.0f}, 24.0f, s.mood, s.eyes_closed,
                  {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false);
    add_hit(out_hits, top_pill, HitAction::CollapseIsland);

    Rect pop{full_rect.x, full_rect.y + 36.0f, full_rect.w, full_rect.h - 36.0f};
    draw_black_glass_shell(c, pop, 20, 20, 20, 20, tp.shell_border, Color{0, 0, 0, 0}, 0.0f);

    c.fill_rounded_rect(Rect{pop.x + 14.0f, pop.y + 14.0f, 2.5f, 6.0f}, 1, 1, 1, 1, white);
    c.fill_rounded_rect(Rect{pop.x + 18.5f, pop.y + 14.0f, 2.5f, 6.0f}, 1, 1, 1, 1, white);
    draw_text_vcenter(c, "Piko", Rect{pop.x + 26.0f, pop.y + 9.0f, 92.0f, 16.0f}, 12.0f, FontWeight::SemiBold, false, white);

    const char* labels_en[4] = {"Talk", "Tuck away", "Quiet", "Settings"};
    const char* labels_tr[4] = {"Konuş", "Gizle", "Sessiz", "Ayarlar"};
    HitAction acts[4] = {HitAction::SelectTab, HitAction::TuckIsland, HitAction::ToggleQuiet, HitAction::SelectTab};
    int params[4] = {static_cast<int>(ExpandedTab::Piko), 0, 0, static_cast<int>(ExpandedTab::Settings)};

    float tw = (pop.w - 36.0f) / 4.0f;
    for (int i = 0; i < 4; ++i) {
        Rect rt{pop.x + 12.0f + static_cast<float>(i) * (tw + 4.0f), pop.y + 34.0f, tw, 48.0f};
        bool hi = (i == 2 && s.settings.quiet_mode);
        draw_glass_card(c, rt, 10.0f, hi, hi);
        Point ic{rt.x + tw * 0.5f, rt.y + 17.0f};
        if (i == 0) draw_nav_icon(c, ExpandedTab::Piko, ic, 13.0f, white);
        else if (i == 1) c.draw_line({ic.x - 7.0f, ic.y}, {ic.x + 7.0f, ic.y}, white, 2.0f);
        else if (i == 2) draw_nav_icon(c, ExpandedTab::Modes, ic, 13.0f, hi ? tp.hi : white);
        else draw_nav_icon(c, ExpandedTab::Settings, ic, 13.0f, white);
        draw_text_vcenter(c, tr_text(lang, labels_en[i], labels_tr[i]),
                          Rect{rt.x + 2.0f, rt.y + 28.0f, tw - 4.0f, 16.0f}, 9.5f, FontWeight::Medium, false, white, TextAlign::Center);
        add_hit(out_hits, rt, acts[i], params[i]);
    }

    float ry = pop.y + 92.0f;
    Rect r1{pop.x + 12.0f, ry, pop.w - 24.0f, 30.0f};
    c.fill_rounded_rect(r1, 8, 8, 8, 8, tp.card_alt);
    c.stroke_rounded_rect(r1, 8, 8, 8, 8, tp.border, 0.8f);
    draw_text_vcenter(c, tr_text(lang, "Open the island", "Adayı aç"), Rect{r1.x + 10.0f, r1.y, 120.0f, 30.0f}, 11.0f, FontWeight::Medium, false, white);
    draw_text_vcenter(c, format_hotkey_binding(s.settings.hotkeys[0], 1, s.is_macos),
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
                      11.5f, FontWeight::SemiBold, false, tp.muted);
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
    bool draw_disc) {
    ui::ThemePalette tp = ui::resolve_glass_palette();
    float r = diameter * 0.5f;
    if (draw_disc) {
        c.fill_circle(center, r, tp.disc_bg);
        c.fill_radial_glow({center.x, center.y - r * 0.25f}, r, Color::rgba(255, 255, 255, 0.08f), Color::rgba(0, 0, 0, 0.0f));
        c.stroke_circle(center, r, tp.disc_border, 1.0f);
    }

    Color eye_col = tp.eye_color;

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
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    ShellVisuals v;
    v.mode = s.mode;
    v.active_tab = s.active_tab;
    v.shadow_pad = shadow_pad;
    v.top_off = (s.mode == IslandMode::Tucked)
                    ? 0.0f
                    : (s.mode == IslandMode::Spotlight
                           ? std::max(60.0f, std::round(((s.screen_h > 320.0f) ? s.screen_h : 1280.0f) * 0.21f))
                           : top_offset_px_for_settings(s.settings));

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
    v.split_gap = 8.0f;
    v.split_bubble_d = h;
    bool want_music_bub = (s.mode == IslandMode::Idle && idle_split_music_active(s));
    bool want_hw_pill = (s.mode == IslandMode::Idle && hw_island_active(s));
    bool want_spot_btn = (s.mode == IslandMode::Idle && spotlight_btn_active(s));
    float want_hw_w = want_hw_pill ? compute_hw_pill_width(s) : 0.0f;
    float extra_w = (want_music_bub ? (v.split_gap + h) : 0.0f) +
                    (want_hw_pill ? (v.split_gap + want_hw_w) : 0.0f) +
                    (want_spot_btn ? (v.split_gap + h) : 0.0f);
    // Only split into detached side islands once collapsed close to compact pill height (prevents giant twin boxes during collapse)
    bool near_compact = (h <= v.idle_h + 10.0f && w <= v.idle_w + 32.0f);
    bool fit_detached = near_compact && (w >= extra_w + 46.0f);
    v.split_music_bubble = want_music_bub && fit_detached;
    v.hw_pill_visible = want_hw_pill && fit_detached;
    v.spot_btn_visible = want_spot_btn && fit_detached;
    v.spot_btn_d = h;
    v.hw_pill_w = v.hw_pill_visible ? want_hw_w : 0.0f;
    float used_extra = (v.split_music_bubble ? (v.split_gap + h) : 0.0f) +
                       (v.hw_pill_visible ? (v.split_gap + v.hw_pill_w) : 0.0f) +
                       (v.spot_btn_visible ? (v.split_gap + h) : 0.0f);
    v.split_main_w = std::max(40.0f, w - used_extra);
    if (v.hw_pill_visible && s.settings.hw_on_left) {
        v.hw_pill_x = 0.0f;
        v.split_main_x = v.hw_pill_w + v.split_gap;
        v.split_music_x = v.split_main_x + v.split_main_w + v.split_gap;
        v.spot_btn_x = v.split_music_bubble ? (v.split_music_x + v.split_bubble_d + v.split_gap)
                                            : (v.split_main_x + v.split_main_w + v.split_gap);
    } else {
        v.split_main_x = 0.0f;
        v.split_music_x = v.split_main_w + v.split_gap;
        v.hw_pill_x = v.split_music_bubble ? (v.split_music_x + v.split_bubble_d + v.split_gap)
                                           : (v.split_main_w + v.split_gap);
        float right_cursor = v.split_main_x + v.split_main_w;
        if (v.split_music_bubble) right_cursor = v.split_music_x + v.split_bubble_d;
        if (v.hw_pill_visible) right_cursor = v.hw_pill_x + v.hw_pill_w;
        v.spot_btn_x = right_cursor + v.split_gap;
    }

    bool spot_compact = (s.mode == IslandMode::Spotlight &&
                         s.spotlight_query.empty() &&
                         s.spotlight_scope == SpotlightScope::All &&
                         h <= 66.0f);
    v.spotlight_compact_circles = spot_compact;
    v.spotlight_bar_w = 440.0f;
    v.spotlight_circle_d = 52.0f;
    v.spotlight_circle_gap = 8.0f;
    v.spotlight_bar_gap = 10.0f;

    v.window_alpha = 1.0f;
    v.window_scale_x = 1.0f;
    v.window_scale_y = 1.0f;
    v.window_y_nudge = 0.0f;
    v.spotlight_panel_fade = s.spotlight_panel_fade;

    auto fill_resting_spotlight_bubbles = [&](float pill_p, const float circ_p[4],
                                              float pill_alpha, const float circ_alpha[4],
                                              float pill_y_off, const float circ_y_off[4]) {
        const float bw = v.spotlight_bar_w;
        const float cd = v.spotlight_circle_d;
        const float bg = v.spotlight_bar_gap;
        const float cg = v.spotlight_circle_gap;
        const float total_w = bw + bg + 4.0f * cd + 3.0f * cg;
        const float left0 = -total_w * 0.5f;

        // Bubble 0: Main search capsule
        float sx0 = 0.74f + 0.26f * pill_p;
        float sy0 = 0.68f + 0.32f * pill_p;
        float rx0 = left0 + bw * 0.5f;
        float ry0 = cd * 0.5f;
        float aw0 = std::max(44.0f, bw * sx0);
        float ah0 = std::max(16.0f, cd * sy0);
        v.spotlight_bubbles[0].dx = rx0 - aw0 * 0.5f;
        v.spotlight_bubbles[0].dy = ry0 - ah0 * 0.5f + pill_y_off;
        v.spotlight_bubbles[0].w = aw0;
        v.spotlight_bubbles[0].h = ah0;
        v.spotlight_bubbles[0].r = ah0 * 0.5f;
        v.spotlight_bubbles[0].alpha = std::max(0.0f, std::min(1.0f, pill_alpha));
        v.spotlight_bubbles[0].visible = (v.spotlight_bubbles[0].alpha > 0.01f);

        // Bubbles 1..4: 4 detached circular scope buttons sliding out like liquid droplets
        float pill_right = left0 + bw;
        for (int i = 0; i < 4; ++i) {
            float ci = circ_p[i];
            float rest_cx = pill_right + bg + (static_cast<float>(i) + 0.5f) * cd + static_cast<float>(i) * cg;
            float start_cx = pill_right - 10.0f + static_cast<float>(i) * 16.0f;
            float cx = start_cx + (rest_cx - start_cx) * ci;
            float d = std::max(12.0f, cd * (0.34f + 0.66f * ci));
            v.spotlight_bubbles[1 + i].dx = cx - d * 0.5f;
            v.spotlight_bubbles[1 + i].dy = (cd - d) * 0.5f + circ_y_off[i];
            v.spotlight_bubbles[1 + i].w = d;
            v.spotlight_bubbles[1 + i].h = d;
            v.spotlight_bubbles[1 + i].r = d * 0.5f;
            v.spotlight_bubbles[1 + i].alpha = std::max(0.0f, std::min(1.0f, circ_alpha[i]));
            v.spotlight_bubbles[1 + i].visible = (v.spotlight_bubbles[1 + i].alpha > 0.01f);
        }
    };

    if (s.spotlight_phase == SpotlightPhase::TopRetracting && s.mode != IslandMode::Spotlight) {
        float u = std::max(0.0f, std::min(1.0f, s.spotlight_phase_t / 0.13f));
        float e = u * u * (3.0f - 2.0f * u);
        float q = u * u;
        v.window_scale_x = 1.0f - 0.44f * e;
        v.window_scale_y = 1.0f - 0.54f * e;
        v.window_y_nudge = -22.0f * q;
        float fu = std::max(0.0f, std::min(1.0f, (u - 0.10f) / 0.85f));
        v.window_alpha = 1.0f - fu * fu * (3.0f - 2.0f * fu);
    } else if (s.spotlight_phase == SpotlightPhase::TopReemerging && s.mode != IslandMode::Spotlight) {
        float p = std::max(0.0f, s.top_bubble_spring.value);
        float p_cl = std::min(1.0f, p);
        v.window_scale_x = 0.56f + 0.44f * p;
        v.window_scale_y = 0.52f + 0.48f * p;
        v.window_y_nudge = -18.0f * (1.0f - p_cl) + 2.5f * std::max(0.0f, p - 1.0f);
        v.window_alpha = std::max(0.0f, std::min(1.0f, p / 0.42f));
    } else if (s.mode == IslandMode::Spotlight) {
        if (s.spotlight_phase == SpotlightPhase::SpotlightClosing) {
            float u = std::max(0.0f, std::min(1.0f, s.spotlight_phase_t / 0.13f));
            float e = u * u * (3.0f - 2.0f * u);
            float q = u * u;
            if (spot_compact) {
                float p0 = std::max(0.0f, 1.0f - e * 0.78f);
                float a0 = 1.0f - e;
                float cp[4], ca[4], cy[4];
                for (int i = 0; i < 4; ++i) {
                    float cu = std::max(0.0f, 1.0f - u * (1.35f + static_cast<float>(3 - i) * 0.12f));
                    float ce = cu * cu * (3.0f - 2.0f * cu);
                    cp[i] = ce;
                    ca[i] = ce;
                    cy[i] = 10.0f * (1.0f - ce);
                }
                fill_resting_spotlight_bubbles(p0, cp, a0, ca, 12.0f * q, cy);
                v.window_alpha = 1.0f;
            } else {
                v.window_scale_x = 1.0f - 0.14f * e;
                v.window_scale_y = 1.0f - 0.14f * e;
                v.window_y_nudge = 14.0f * q;
                v.window_alpha = 1.0f - e;
            }
        } else {
            float p = std::max(0.0f, s.spotlight_bubble_spring.value);
            float p_cl = std::min(1.0f, p);
            if (spot_compact) {
                float cp[4], ca[4], cy[4];
                for (int i = 0; i < 4; ++i) {
                    float ci = std::max(0.0f, s.spotlight_circle_springs[i].value);
                    float ci_cl = std::min(1.0f, ci);
                    cp[i] = ci;
                    ca[i] = std::max(0.0f, std::min(1.0f, ci / 0.40f));
                    cy[i] = (1.0f - ci_cl) * 14.0f;
                }
                fill_resting_spotlight_bubbles(p, cp, std::max(0.0f, std::min(1.0f, p / 0.42f)),
                                               ca, (1.0f - p_cl) * 18.0f, cy);
                v.window_alpha = 1.0f;
            } else {
                v.window_scale_x = 0.88f + 0.12f * p;
                v.window_scale_y = 0.88f + 0.12f * p;
                v.window_y_nudge = (1.0f - p_cl) * 16.0f;
                v.window_alpha = std::max(0.0f, std::min(1.0f, p / 0.40f));
            }
        }
    }

    v.use_gpu_shell = (s.mode != IslandMode::Hidden && s.mode != IslandMode::Tucked &&
                       s.mode != IslandMode::QuickMenu && !v.split_music_bubble &&
                       !v.hw_pill_visible && !v.spot_btn_visible && !v.spotlight_compact_circles);

    ui::ThemePalette tp = ui::resolve_glass_palette();
    if (s.is_macos && s.mode == IslandMode::Idle) {
        v.shell_top = Color::rgba(20, 20, 25, 0.46f);
        v.shell_bot = Color::rgba(10, 10, 14, 0.58f);
    } else {
        v.shell_top = tp.shell_top;
        v.shell_bot = tp.shell_bot;
    }
    v.shadow_opacity = tp.shadow_opacity;

    Color white_rim = tp.shell_rim_hi;
    v.accent_col = tp.hi;
    v.use_accent_glow = false;
    v.glow_col = tp.hi;
    v.border_col = tp.shell_border;
    v.glow_a = s.glow_spring.value;

    if (s.mode == IslandMode::DropTarget || s.mode == IslandMode::MailAlert || s.mode == IslandMode::UpdateAlert) {
        bool is_notif = (s.mode == IslandMode::MailAlert || s.mode == IslandMode::UpdateAlert);
        float pulse = 0.55f + 0.35f * std::sin(static_cast<float>(s.elapsed_anim_sec) * (is_notif ? 3.2f : 5.0f));
        v.border_col = Color::lerp(tp.shell_border, white_rim, pulse * (is_notif ? 0.65f : 1.0f));
        v.glow_a = std::max(v.glow_a, pulse * (is_notif ? 0.55f : 1.0f));
    } else if (s.mode == IslandMode::Idle && ((s.focus.running || s.stopwatch.running) || idle_music_active(s))) {
        float pulse = 0.35f + 0.25f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 3.8f);
        v.border_col = Color::lerp(tp.shell_border, white_rim, pulse);
        v.glow_a = std::max(v.glow_a, pulse * 0.5f);
    } else if (s.glow_spring.value > 0.05f) {
        v.border_col = Color::lerp(tp.shell_border, white_rim, std::min(1.0f, s.glow_spring.value));
    }

    v.tl = r;
    v.tr = r;
    v.br = r;
    v.bl = r;
    if (v.top_off <= 0.5f &&
        (s.mode == IslandMode::Idle || s.mode == IslandMode::DropTarget ||
         s.mode == IslandMode::MailAlert || s.mode == IslandMode::UpdateAlert || s.mode == IslandMode::Expanded)) {
        v.tl = 0.0f;
        v.tr = 0.0f;
    }

    v.slide_from_top = (s.mode == IslandMode::Expanded || s.mode == IslandMode::Idle) &&
                       (v.top_off <= 0.1f) && s.was_compact_transition;

    if (s.mode == IslandMode::Expanded) {
        if (s.was_compact_transition) {
            float pw = std::max(0.0f, std::min(1.0f, (w - v.idle_w) / std::max(80.0f, v.expanded_w - v.idle_w)));
            float ph = std::max(0.0f, std::min(1.0f, (h - v.idle_h) / std::max(60.0f, v.expanded_h - v.idle_h)));
            float p = std::min(pw, ph);
            float u = std::max(0.0f, std::min(1.0f, (p - 0.30f) / 0.56f));
            v.content_fade = u * u * (3.0f - 2.0f * u);
        } else {
            float u = std::max(0.0f, std::min(1.0f, s.tab_switch_fade));
            float eo = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
            v.content_fade = 0.15f + 0.85f * eo;
        }
        v.eye_fade = 0.0f;
    } else if (s.mode == IslandMode::DropTarget) {
        v.content_fade = std::max(0.0f, std::min(1.0f, (w - 150.0f) / 130.0f));
        v.eye_fade = 0.0f;
    } else if (s.mode == IslandMode::MailAlert || s.mode == IslandMode::UpdateAlert) {
        v.content_fade = std::max(0.0f, std::min(1.0f, (w - 170.0f) / 150.0f));
        v.eye_fade = 0.0f;
    } else if (s.mode == IslandMode::Spotlight) {
        v.content_fade = 1.0f;
        v.eye_fade = 0.0f;
    } else if (s.mode == IslandMode::Idle) {
        v.content_fade = 0.0f;
        float eh_fade = (h <= v.idle_h + 3.0f)
                            ? 1.0f
                            : std::max(0.0f, std::min(1.0f, (v.idle_h + 20.0f - h) / 17.0f));
        float ew_fade = (w <= v.idle_w + 14.0f)
                            ? 1.0f
                            : std::max(0.0f, std::min(1.0f, (v.idle_w + 70.0f - w) / 56.0f));
        v.eye_fade = std::min(eh_fade, ew_fade);
    }
    return v;
}

namespace ui {

void draw_language_onboarding(Canvas& c, const AppState& s, Rect logical, std::vector<HitRegion>* out_hits) {
    ThemePalette tp = resolve_glass_palette();

    Point disc_c{logical.w * 0.5f, 40.0f};
    draw_eye_disc(c, disc_c, 36.0f, MascotMood::Happy, s.eyes_closed,
                  {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, true);
    draw_text_vcenter(c, "Choose your language  ·  Dilini seç",
                      Rect{20.0f, 66.0f, logical.w - 40.0f, 22.0f}, 15.0f, FontWeight::Bold, false, tp.text, TextAlign::Center);
    draw_text_vcenter(c, "English · Türkçe · Français · Deutsch · Español · 日本語 · 한국어 · 中文",
                      Rect{20.0f, 90.0f, logical.w - 40.0f, 16.0f}, 10.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center);

    Rect card{20.0f, 114.0f, logical.w - 40.0f, logical.h - 128.0f};
    draw_glass_card(c, card, 16.0f, false, false);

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
            Color brd = is_cur ? tp.pill_active_bg : (hov ? tp.hi : tp.border);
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
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    if (out_hits) out_hits->clear();
    if (out_metrics) {
        out_metrics->chat_max_scroll = 0.0f;
        out_metrics->mail_max_scroll = 0.0f;
        out_metrics->home_looks_max_scroll = 0.0f;
    }

    float sc = std::max(0.5f, compute_expanded_scale(s));
    Rect logical{0.0f, 0.0f, target_pill.w / sc, target_pill.h / sc};
    std::vector<HitRegion> local_hits;
    DrawMetrics local_metrics {};
    std::vector<HitRegion>* hits_ptr = out_hits ? &local_hits : nullptr;

    c.save();
    c.translate(target_pill.x, target_pill.y);
    c.scale(sc, sc);

    if (s.show_language_onboarding) {
        ui::draw_language_onboarding(c, s, logical, hits_ptr);
    } else {
        ui::draw_top_micro_header(c, s, logical, hits_ptr);
        float tab_u = std::max(0.0f, std::min(1.0f, s.tab_switch_fade));
        float inv_u = 1.0f - tab_u;
        float tab_ease = 1.0f - inv_u * inv_u * inv_u;
        float tab_slide_y = (1.0f - tab_ease) * 6.0f;
        Rect content{18.0f, 44.0f + tab_slide_y, logical.w - 36.0f, logical.h - 94.0f};
        c.save();
        if (tab_ease < 0.999f) c.set_alpha(0.30f + 0.70f * tab_ease);
        switch (s.active_tab) {
            case ExpandedTab::Home: ui::draw_tab_home(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Apps: ui::draw_tab_apps(c, s, content, hits_ptr); break;
            case ExpandedTab::Music: ui::draw_tab_music(c, s, content, hits_ptr); break;
            case ExpandedTab::Piko: ui::draw_tab_piko(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Clock: ui::draw_tab_clock(c, s, content, hits_ptr); break;
            case ExpandedTab::Modes: ui::draw_tab_settings(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Clips: ui::draw_tab_clips(c, s, content, hits_ptr); break;
            case ExpandedTab::Tray: ui::draw_tab_tray(c, s, content, hits_ptr); break;
            case ExpandedTab::Calendar: ui::draw_tab_calendar(c, s, content, hits_ptr); break;
            case ExpandedTab::Mail: ui::draw_tab_mail(c, s, content, hits_ptr, &local_metrics); break;
            case ExpandedTab::Weather: ui::draw_tab_weather(c, s, content, hits_ptr); break;
            case ExpandedTab::Settings: ui::draw_tab_settings(c, s, content, hits_ptr, &local_metrics); break;
        }
        c.restore();
        ui::draw_bottom_dock(c, s, logical, target_pill.x, sc, hits_ptr, &local_metrics);

        // macOS-style Shortcut Confirmation Modal overlay (matches user reference Image 3)
        if (s.confirm_hotkey_open && s.confirm_hotkey_id >= 1 && s.confirm_hotkey_id <= kHotkeyCount) {
            if (hits_ptr) hits_ptr->clear();
            ui::ThemePalette tp = ui::resolve_glass_palette();
            Language lang = s.settings.language;
            c.fill_rounded_rect(logical, 0, 0, 0, 0, Color::rgba(0, 0, 0, 0.56f));

            const float mw = 310.0f;
            const float mh = 186.0f;
            Rect mod{(logical.w - mw) * 0.5f, (logical.h - mh) * 0.5f, mw, mh};
            c.fill_rounded_rect(mod, 18.0f, 18.0f, 18.0f, 18.0f, tp.popover_bg);
            c.stroke_rounded_rect(mod, 18.0f, 18.0f, 18.0f, 18.0f, tp.border_strong, 1.1f);

            // Top centered circular emblem + amber warning badge
            Point ic{mod.x + mod.w * 0.5f, mod.y + 38.0f};
            c.fill_circle(ic, 21.0f, tp.pill_bg);
            c.stroke_circle(ic, 21.0f, tp.border_strong, 1.1f);
            c.stroke_rounded_rect(Rect{ic.x - 10.0f, ic.y - 6.5f, 20.0f, 13.0f}, 3.0f, 3.0f, 3.0f, 3.0f, tp.text, 1.4f);
            c.fill_circle(ic, 1.7f, tp.text);
            c.fill_circle({ic.x + 15.0f, ic.y + 13.0f}, 7.5f, Color::rgba(255, 204, 0));
            ui::draw_text_vcenter(c, "!", Rect{ic.x + 9.0f, ic.y + 5.5f, 12.0f, 15.0f},
                                  10.5f, FontWeight::Bold, false, Color::rgba(16, 16, 18), TextAlign::Center);

            static constexpr const char* kHkEn[kHotkeyCount] = {
                "Expand / Collapse", "Start / Pause Timer", "Start / Pause Watch", "Ask Piko (Screen)", "Hide / Show Island", "Open Spotlight Search"
            };
            static constexpr const char* kHkTr[kHotkeyCount] = {
                "Aç / Kapat", "Sayacı Başlat / Durdur", "Kronometre Başlat / Durdur", "Ekranı Piko'ya Sor", "Gizle / Göster", "Spotlight Aramasını Aç"
            };
            int hidx = s.confirm_hotkey_id - 1;
            std::string act_lbl = ui::tr_text(lang, kHkEn[hidx], kHkTr[hidx]);
            std::string key_lbl = format_hotkey_binding(s.confirm_hotkey_binding, s.confirm_hotkey_id, s.is_macos);

            ui::draw_text_vcenter(c, ui::tr_text(lang, "Update Shortcut?", "Emin misiniz?"),
                                  Rect{mod.x + 16.0f, mod.y + 68.0f, mod.w - 32.0f, 20.0f},
                                  13.5f, FontWeight::Bold, false, tp.text, TextAlign::Center);
            std::string sub_msg = (lang == Language::TR)
                                      ? (act_lbl + " kısayolu " + key_lbl + " olarak değiştirilsin mi?")
                                      : ("Set " + act_lbl + " shortcut to " + key_lbl + "?");
            c.draw_text(sub_msg, Rect{mod.x + 20.0f, mod.y + 92.0f, mod.w - 40.0f, 38.0f},
                        11.0f, FontWeight::Regular, false, tp.muted, TextAlign::Center, true);

            const float bw = (mod.w - 44.0f) * 0.5f;
            const float by = mod.y + mod.h - 44.0f;
            Rect r_no{mod.x + 16.0f, by, bw, 30.0f};
            Rect r_yes{mod.x + 28.0f + bw, by, bw, 30.0f};
            bool no_hov = (s.hovered_action == HitAction::ConfirmHotkeyNo);
            bool yes_hov = (s.hovered_action == HitAction::ConfirmHotkeyYes);

            c.fill_rounded_rect(r_no, 9.0f, 9.0f, 9.0f, 9.0f,
                                no_hov ? tp.card_hover : tp.pill_bg);
            c.stroke_rounded_rect(r_no, 9.0f, 9.0f, 9.0f, 9.0f, tp.border, 0.9f);
            ui::draw_text_vcenter(c, ui::tr_text(lang, "No", "Hayır"), r_no,
                                  11.8f, FontWeight::SemiBold, false, tp.text, TextAlign::Center);

            c.fill_rounded_rect(r_yes, 9.0f, 9.0f, 9.0f, 9.0f,
                                yes_hov ? Color::rgba(36, 150, 255) : Color::rgba(10, 132, 255));
            ui::draw_text_vcenter(c, ui::tr_text(lang, "Yes", "Evet"), r_yes,
                                  11.8f, FontWeight::Bold, false, Color::rgba(255, 255, 255), TextAlign::Center);

            ui::add_hit(hits_ptr, r_no, HitAction::ConfirmHotkeyNo);
            ui::add_hit(hits_ptr, r_yes, HitAction::ConfirmHotkeyYes);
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
        out_metrics->has_dock_pill = local_metrics.has_dock_pill;
        out_metrics->dock_pill_x = local_metrics.dock_pill_x;
        out_metrics->dock_pill_w = local_metrics.dock_pill_w;
    }
}

void draw_island_idle_content(
    Canvas& c,
    const AppState& s,
    Rect idle_pill,
    std::vector<HitRegion>* out_hits) {
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    if (out_hits) out_hits->clear();
    const bool notched = (s.has_notch && top_offset_px_for_settings(s.settings) <= 0.5f);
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
        ui::ThemePalette tp = ui::resolve_glass_palette();
        Color white = tp.text;
        Color muted = tp.muted;
        bool show_sw = s.stopwatch.running && (s.clock_stopwatch_mode || !s.focus.running);

        Point rc{origin_x + 15.0f, bh * 0.5f};
        c.stroke_circle(rc, 7.0f, tp.border_strong, 2.0f);
        if (show_sw) {
            float sec_mod = static_cast<float>(std::fmod(s.stopwatch.elapsed_sec, 60.0));
            float sweep = (sec_mod / 60.0f) * 360.0f;
            c.stroke_arc(rc, 7.0f, -90.0f, sweep, tp.hi, 2.2f);
            float rad = (-90.0f + sweep) * 3.14159265f / 180.0f;
            c.fill_circle({rc.x + std::cos(rad) * 7.0f, rc.y + std::sin(rad) * 7.0f}, 2.0f, white);
        } else {
            float frac = (s.focus.total_sec > 0) ? static_cast<float>(s.focus.remaining_sec) / static_cast<float>(s.focus.total_sec) : 0.0f;
            float sweep = 360.0f * frac;
            c.stroke_arc(rc, 7.0f, -90.0f, sweep, tp.hi, 2.2f);
            float pulse_r = 2.0f + 0.9f * std::fabs(std::sin(static_cast<float>(s.elapsed_anim_sec) * 3.8f));
            c.fill_circle(rc, pulse_r, tp.hi);
        }

        const bool show_label = (eff_w >= 164.0f && !notched);
        if (show_label) {
            const char* lbl = show_sw ? ui::tr_text(lang, "Watch", "Krono") : ui::tr_text(lang, "Timer", "Sayaç");
            ui::draw_text_vcenter(c, lbl, Rect{origin_x + 28.0f, 0.0f, 64.0f, bh},
                                  11.0f, FontWeight::SemiBold, false, muted);
            if (s.focus.running && s.stopwatch.running) {
                c.fill_circle({origin_x + 90.0f, bh * 0.5f}, 2.5f, tp.mid);
            }
        } else if (s.focus.running && s.stopwatch.running && !notched) {
            c.fill_circle({origin_x + 27.0f, bh * 0.5f}, 2.2f, tp.mid);
        }

        std::string tstr = show_sw ? ui::format_stopwatch(s.stopwatch.elapsed_sec) : ui::format_mmss(s.focus.remaining_sec);
        ui::draw_text_vcenter(c, tstr, Rect{origin_x + 32.0f, 0.0f, eff_w - 43.0f, bh},
                              11.5f, FontWeight::Bold, true, white, TextAlign::Right);
        if (idle_split_music_active(s)) {
            ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                        HitAction::SelectTab, static_cast<int>(ExpandedTab::Clock), false);
        } else {
            ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                        HitAction::ExpandIsland, 0, false);
        }
    } else if (idle_music) {
        Rect art_r{origin_x + 5.0f, (bh - 19.0f) * 0.5f, 19.0f, 19.0f};
        c.fill_rounded_rect_linear_gradient(
            art_r, 5.0f, 5.0f, 5.0f, 5.0f,
            {art_r.x, art_r.y}, {art_r.x + art_r.w, art_r.y + art_r.h},
            Color::rgba(255, 255, 255, 0.22f), Color::rgba(255, 255, 255, 0.08f));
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
        c.stroke_rounded_rect(art_r, 5.0f, 5.0f, 5.0f, 5.0f, Color::rgba(255, 255, 255, 0.30f), 0.9f);
        draw_eye_disc(c, {origin_x + eff_w - 15.0f, bh * 0.5f}, 20.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false);
        ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                    HitAction::ExpandIsland, 0, false);
    } else {
        ui::add_hit(out_hits, Rect{idle_pill.x - 2.0f, 0.0f, idle_pill.w + 4.0f, idle_pill.y + idle_pill.h + 1.0f},
                    HitAction::ExpandIsland, 0, false);
        draw_eye_disc(c, {bw * 0.5f, bh * 0.5f}, 24.0f, s.mood, s.eyes_closed,
                      {s.eye_x_spring.value, s.eye_y_spring.value}, s.elapsed_anim_sec, false);
    }
    c.restore();
}

void draw_island_drop_content(
    Canvas& c,
    const AppState& s,
    Rect drop_pill,
    std::vector<HitRegion>* out_hits) {
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    if (out_hits) out_hits->clear();
    Language lang = s.settings.language;
    ui::ThemePalette tp = ui::resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    float w = drop_pill.w;
    float h = drop_pill.h;
    float r = std::min(24.0f, std::min(w, h) * 0.5f);
    Rect inner = drop_pill.inset(10.0f, 10.0f);
    float ir = std::max(8.0f, r - 8.0f);
    c.fill_rounded_rect(inner, ir, ir, ir, ir, tp.card_alt);
    c.stroke_rounded_rect(inner, ir, ir, ir, ir, tp.border_strong, 1.4f);

    float bounce = 3.5f * std::sin(static_cast<float>(s.elapsed_anim_sec) * 6.5f);
    Point icon_c{inner.x + 36.0f, inner.y + inner.h * 0.5f + bounce};
    c.fill_circle(icon_c, 18.0f, tp.pill_bg);
    c.stroke_circle(icon_c, 18.0f, tp.border_strong, 1.2f);
    ui::draw_icon_down_arrow(c, icon_c, 17.0f, tp.hi);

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

void draw_island_mail_alert_content(
    Canvas& c,
    const AppState& s,
    Rect alert_pill,
    std::vector<HitRegion>* out_hits) {
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    if (out_hits) out_hits->clear();
    Language lang = s.settings.language;
    ui::ThemePalette tp = ui::resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    bool card_hov = (s.hovered_action == HitAction::OpenMailAlert);
    bool close_hov = (s.hovered_action == HitAction::DismissMailAlert);

    // Subtle interactive inner sheen when hovering the notification card
    if (card_hov) {
        Rect hi = alert_pill.inset(5.0f, 5.0f);
        float hr = std::max(10.0f, std::min(20.0f, hi.h * 0.35f));
        c.fill_rounded_rect(hi, hr, hr, hr, hr, Color::rgba(255, 255, 255, 0.055f));
    }

    // Left frosted circular mail medallion + unread indicator dot
    Point ic{alert_pill.x + 36.0f, alert_pill.y + alert_pill.h * 0.5f - 1.0f};
    c.fill_circle(ic, 20.0f, tp.pill_bg);
    c.stroke_circle(ic, 20.0f, tp.border_strong, 1.15f);
    ui::draw_nav_icon(c, ExpandedTab::Mail, ic, 17.0f, white);
    c.fill_circle({ic.x + 13.5f, ic.y - 13.5f}, 4.2f, tp.hi);

    // Top-right close/dismiss button (geometric vector cross centered on circle center)
    Rect r_close{alert_pill.x + alert_pill.w - 32.0f, alert_pill.y + 11.0f, 20.0f, 20.0f};
    Point cc{r_close.x + 10.0f, r_close.y + 10.0f};
    c.fill_circle(cc, 10.0f, close_hov ? tp.card_hover : tp.input_bg);
    c.stroke_circle(cc, 10.0f, close_hov ? tp.border_strong : tp.border, 1.0f);
    Color xcol = close_hov ? white : muted;
    const float xr = 3.4f;
    c.draw_line({cc.x - xr, cc.y - xr}, {cc.x + xr, cc.y + xr}, xcol, 1.45f);
    c.draw_line({cc.x + xr, cc.y - xr}, {cc.x - xr, cc.y + xr}, xcol, 1.45f);

    // Right "Open ↗" pill button
    Rect r_open{alert_pill.x + alert_pill.w - 86.0f, alert_pill.y + alert_pill.h - 36.0f, 70.0f, 23.0f};
    ui::draw_pill_btn(c, r_open, ui::tr_text(lang, "Open ↗", "Aç ↗"),
                      card_hov ? tp.pill_active_bg : tp.pill_bg,
                      card_hov ? Color{0, 0, 0, 0} : tp.border_strong,
                      card_hov ? tp.pill_active_text : white,
                      10.0f, FontWeight::SemiBold);

    // Center text block: eyebrow + sender + subject
    float tx = alert_pill.x + 68.0f;
    float tw_top = alert_pill.w - 110.0f;
    float tw_body = alert_pill.w - 162.0f;

    std::string eyebrow = ui::tr_text(lang, "New Mail", "Yeni E-posta");
    if (s.mail_alert_extra_count > 0) {
        eyebrow += "  ·  +" + std::to_string(s.mail_alert_extra_count);
    }
    ui::draw_text_vcenter(c, eyebrow, Rect{tx, alert_pill.y + 10.0f, tw_top, 14.0f},
                          9.8f, FontWeight::SemiBold, false, muted);

    std::string sender = s.mail_alert_msg.sender_name.empty()
                             ? (s.mail_alert_msg.sender_email.empty() ? "Gmail" : s.mail_alert_msg.sender_email)
                             : s.mail_alert_msg.sender_name;
    ui::draw_text_vcenter(c, sender, Rect{tx, alert_pill.y + 26.0f, tw_body, 20.0f},
                          13.5f, FontWeight::SemiBold, false, white);

    std::string subj = s.mail_alert_msg.subject.empty()
                           ? ui::tr_text(lang, "(No subject)", "(Konu yok)")
                           : s.mail_alert_msg.subject;
    ui::draw_text_vcenter(c, subj, Rect{tx, alert_pill.y + 47.0f, tw_body, 18.0f},
                          11.2f, FontWeight::Regular, false, muted);

    // Bottom hairline countdown bar (pauses cleanly when hovered)
    float frac = (s.mail_alert_duration > 0.05)
                     ? std::max(0.0f, std::min(1.0f, static_cast<float>(s.mail_alert_ttl / s.mail_alert_duration)))
                     : 0.0f;
    Rect track{alert_pill.x + 24.0f, alert_pill.y + alert_pill.h - 6.0f, alert_pill.w - 48.0f, 2.2f};
    c.fill_rounded_rect(track, 1.1f, 1.1f, 1.1f, 1.1f, Color::rgba(255, 255, 255, 0.10f));
    if (frac > 0.01f) {
        c.fill_rounded_rect(Rect{track.x, track.y, track.w * frac, track.h},
                            1.1f, 1.1f, 1.1f, 1.1f,
                            Color::rgba(255, 255, 255, s.hovered ? 0.65f : 0.42f));
    }

    // Reverse hit-test order: add full card first, then dismiss button last so '×' takes priority
    ui::add_hit(out_hits, alert_pill, HitAction::OpenMailAlert);
    ui::add_hit(out_hits, r_close.inset(-3.0f, -3.0f), HitAction::DismissMailAlert);
}

void draw_island_update_alert_content(
    Canvas& c,
    const AppState& s,
    Rect alert_pill,
    std::vector<HitRegion>* out_hits) {
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    if (out_hits) out_hits->clear();
    Language lang = s.settings.language;
    ui::ThemePalette tp = ui::resolve_glass_palette();
    Color white = tp.text;
    Color muted = tp.muted;

    bool card_hov = (s.hovered_action == HitAction::OpenUpdateAlert);
    bool close_hov = (s.hovered_action == HitAction::DismissUpdateAlert);

    if (card_hov) {
        Rect hi = alert_pill.inset(5.0f, 5.0f);
        float hr = std::max(10.0f, std::min(20.0f, hi.h * 0.35f));
        c.fill_rounded_rect(hi, hr, hr, hr, hr, Color::rgba(255, 255, 255, 0.055f));
    }

    // Left frosted circular update medallion + live indicator dot (matches Gmail notification UI)
    Point ic{alert_pill.x + 36.0f, alert_pill.y + alert_pill.h * 0.5f - 1.0f};
    c.fill_circle(ic, 20.0f, tp.pill_bg);
    c.stroke_circle(ic, 20.0f, tp.border_strong, 1.15f);
    ui::draw_icon_down_arrow(c, {ic.x, ic.y - 1.5f}, 15.0f, white);
    c.draw_line({ic.x - 6.5f, ic.y + 7.5f}, {ic.x + 6.5f, ic.y + 7.5f}, white, 1.6f);
    c.fill_circle({ic.x + 13.5f, ic.y - 13.5f}, 4.2f, tp.hi);

    // Top-right close/dismiss button (symmetrical vector cross)
    Rect r_close{alert_pill.x + alert_pill.w - 32.0f, alert_pill.y + 11.0f, 20.0f, 20.0f};
    Point cc{r_close.x + 10.0f, r_close.y + 10.0f};
    c.fill_circle(cc, 10.0f, close_hov ? tp.card_hover : tp.input_bg);
    c.stroke_circle(cc, 10.0f, close_hov ? tp.border_strong : tp.border, 1.0f);
    Color xcol = close_hov ? white : muted;
    const float xr = 3.4f;
    c.draw_line({cc.x - xr, cc.y - xr}, {cc.x + xr, cc.y + xr}, xcol, 1.45f);
    c.draw_line({cc.x + xr, cc.y - xr}, {cc.x - xr, cc.y + xr}, xcol, 1.45f);

    // Right "Update ↗" / "Güncelle ↗" pill button
    Rect r_open{alert_pill.x + alert_pill.w - 98.0f, alert_pill.y + alert_pill.h - 36.0f, 82.0f, 23.0f};
    ui::draw_pill_btn(c, r_open, ui::tr_text(lang, "Update ↗", "Güncelle ↗"),
                      card_hov ? tp.pill_active_bg : tp.pill_bg,
                      card_hov ? Color{0, 0, 0, 0} : tp.border_strong,
                      card_hov ? tp.pill_active_text : white,
                      10.0f, FontWeight::SemiBold);

    // Center text block: eyebrow + release title + subtitle
    float tx = alert_pill.x + 68.0f;
    float tw_top = alert_pill.w - 110.0f;
    float tw_body = alert_pill.w - 174.0f;

    std::string eyebrow = ui::tr_text(lang, "Update Available", "Güncelleme Mevcut");
    if (!s.update.version_tag.empty()) {
        eyebrow += "  ·  " + s.update.version_tag;
    }
    ui::draw_text_vcenter(c, eyebrow, Rect{tx, alert_pill.y + 10.0f, tw_top, 14.0f},
                          9.8f, FontWeight::SemiBold, false, muted);

    std::string title = s.update.release_title.empty()
                            ? ("Piko Island " + s.update.version_tag)
                            : s.update.release_title;
    ui::draw_text_vcenter(c, title, Rect{tx, alert_pill.y + 26.0f, tw_body, 20.0f},
                          13.5f, FontWeight::SemiBold, false, white);

    std::string sub = ui::tr_text(lang, "Click to download on GitHub", "GitHub'dan indirmek için tıklayın");
    ui::draw_text_vcenter(c, sub, Rect{tx, alert_pill.y + 47.0f, tw_body, 18.0f},
                          11.0f, FontWeight::Regular, false, muted);

    // Bottom hairline countdown bar (pauses cleanly when hovered)
    float frac = (s.update_alert_duration > 0.05)
                     ? std::max(0.0f, std::min(1.0f, static_cast<float>(s.update_alert_ttl / s.update_alert_duration)))
                     : 0.0f;
    Rect track{alert_pill.x + 24.0f, alert_pill.y + alert_pill.h - 6.0f, alert_pill.w - 48.0f, 2.2f};
    c.fill_rounded_rect(track, 1.1f, 1.1f, 1.1f, 1.1f, Color::rgba(255, 255, 255, 0.10f));
    if (frac > 0.01f) {
        c.fill_rounded_rect(Rect{track.x, track.y, track.w * frac, track.h},
                            1.1f, 1.1f, 1.1f, 1.1f,
                            Color::rgba(255, 255, 255, s.hovered ? 0.65f : 0.42f));
    }

    // Reverse hit-test order: full card first, dismiss '×' last
    ui::add_hit(out_hits, alert_pill, HitAction::OpenUpdateAlert);
    ui::add_hit(out_hits, r_close.inset(-3.0f, -3.0f), HitAction::DismissUpdateAlert);
}

static void draw_spotlight_search_icon(Canvas& c, Point center, float sz, Color col) {
    float r = sz * 0.34f;
    float sw = std::max(1.55f, sz * 0.12f);
    Point cc{center.x - sz * 0.09f, center.y - sz * 0.09f};
    c.stroke_circle(cc, r, col, sw);
    float d = r * 0.72f;
    c.draw_line({cc.x + d, cc.y + d}, {center.x + sz * 0.42f, center.y + sz * 0.42f}, col, sw * 1.15f);
}

static void draw_spotlight_scope_glyph(Canvas& c, int scope_idx, Point center, float sz, Color col) {
    float r = sz * 0.42f;
    switch (scope_idx) {
        case 1: { // Apps: clean App-Store inspired geometric A-frame
            Point top{center.x, center.y - r * 0.88f};
            Point bl{center.x - r * 0.78f, center.y + r * 0.78f};
            Point br{center.x + r * 0.78f, center.y + r * 0.78f};
            c.draw_line(top, bl, col, 1.65f);
            c.draw_line(top, br, col, 1.65f);
            c.draw_line({center.x - r * 0.90f, center.y + r * 0.32f},
                        {center.x + r * 0.90f, center.y + r * 0.32f}, col, 1.65f);
            break;
        }
        case 2: { // Files & Folders: crisp rounded folder outline
            Rect body{center.x - r * 0.92f, center.y - r * 0.42f, r * 1.84f, r * 1.24f};
            Rect tab{center.x - r * 0.92f, center.y - r * 0.74f, r * 0.84f, r * 0.42f};
            c.stroke_rounded_rect(tab, 2.0f, 2.0f, 0.5f, 0.5f, col, 1.45f);
            c.stroke_rounded_rect(body, 2.5f, 2.5f, 2.8f, 2.8f, col, 1.55f);
            break;
        }
        case 3: { // Actions: crisp stacked diamond layers (matches Photo 1 circle #3)
            auto draw_diamond = [&](float cy, float rx, float ry) {
                Point p0{center.x, cy - ry};
                Point p1{center.x + rx, cy};
                Point p2{center.x, cy + ry};
                Point p3{center.x - rx, cy};
                c.draw_line(p0, p1, col, 1.5f);
                c.draw_line(p1, p2, col, 1.5f);
                c.draw_line(p2, p3, col, 1.5f);
                c.draw_line(p3, p0, col, 1.5f);
            };
            draw_diamond(center.y - r * 0.28f, r * 0.88f, r * 0.48f);
            c.draw_line({center.x - r * 0.82f, center.y + r * 0.26f}, {center.x, center.y + r * 0.74f}, col, 1.5f);
            c.draw_line({center.x, center.y + r * 0.74f}, {center.x + r * 0.82f, center.y + r * 0.26f}, col, 1.5f);
            break;
        }
        default: { // Clipboard: dual overlapping pages (matches Photo 1 circle #4)
            Rect back{center.x - r * 0.78f, center.y - r * 0.82f, r * 1.10f, r * 1.38f};
            Rect front{center.x - r * 0.26f, center.y - r * 0.46f, r * 1.10f, r * 1.38f};
            c.stroke_rounded_rect(back, 2.2f, 2.2f, 2.2f, 2.2f, col.with_alpha(0.65f), 1.35f);
            c.stroke_rounded_rect(front, 2.2f, 2.2f, 2.2f, 2.2f, col, 1.5f);
            c.draw_line({front.x + r * 0.24f, front.y + r * 0.46f}, {front.x + front.w - r * 0.24f, front.y + r * 0.46f}, col, 1.15f);
            c.draw_line({front.x + r * 0.24f, front.y + r * 0.82f}, {front.x + front.w - r * 0.34f, front.y + r * 0.82f}, col, 1.15f);
            break;
        }
    }
}

static void draw_spotlight_item_badge(
    Canvas& c,
    const SpotlightResult& r,
    Rect box,
    bool selected,
    const ui::ThemePalette& tp) {
    Point cc{box.x + box.w * 0.5f, box.y + box.h * 0.5f};
    Color bg = selected ? tp.pill_active_bg.with_alpha(0.22f) : tp.pill_bg;
    Color rim = selected ? tp.border_strong : tp.border;
    c.fill_rounded_rect(box, 9.0f, 9.0f, 9.0f, 9.0f, bg);
    c.stroke_rounded_rect(box, 9.0f, 9.0f, 9.0f, 9.0f, rim, 0.95f);

    Color fg = selected ? tp.hi : tp.text;
    switch (r.kind) {
        case SpotlightItemKind::App: {
            if (r.title.find("Piko") != std::string::npos || r.title.find("piko") != std::string::npos) {
                Rect face{cc.x - 9.0f, cc.y - 6.0f, 18.0f, 12.0f};
                c.fill_rounded_rect(face, 6.0f, 6.0f, 6.0f, 6.0f, Color::rgba(14, 15, 18, 0.92f));
                c.stroke_rounded_rect(face, 6.0f, 6.0f, 6.0f, 6.0f, fg, 1.0f);
                c.fill_circle({cc.x - 3.2f, cc.y}, 1.7f, fg);
                c.fill_circle({cc.x + 3.2f, cc.y}, 1.7f, fg);
            } else {
                draw_spotlight_scope_glyph(c, 1, cc, box.w * 0.56f, fg);
            }
            break;
        }
        case SpotlightItemKind::Folder: {
            draw_spotlight_scope_glyph(c, 2, cc, box.w * 0.58f, fg);
            break;
        }
        case SpotlightItemKind::File: {
            Rect doc{cc.x - 7.5f, cc.y - 9.5f, 15.0f, 19.0f};
            c.stroke_rounded_rect(doc, 2.4f, 2.4f, 2.4f, 2.4f, fg, 1.35f);
            if (!r.ext_upper.empty() && r.ext_upper.size() <= 4) {
                ui::draw_text_vcenter(c, r.ext_upper, Rect{box.x + 2.0f, cc.y - 5.0f, box.w - 4.0f, 12.0f},
                                      6.8f, FontWeight::Bold, true, fg, TextAlign::Center);
            } else {
                c.draw_line({doc.x + 3.2f, doc.y + 7.0f}, {doc.x + doc.w - 3.2f, doc.y + 7.0f}, fg, 1.15f);
                c.draw_line({doc.x + 3.2f, doc.y + 11.0f}, {doc.x + doc.w - 4.5f, doc.y + 11.0f}, fg, 1.15f);
            }
            break;
        }
        case SpotlightItemKind::Calculator: {
            ui::draw_text_vcenter(c, "=", box, 17.0f, FontWeight::Bold, true, fg, TextAlign::Center);
            break;
        }
        case SpotlightItemKind::Action: {
            draw_spotlight_scope_glyph(c, 3, cc, box.w * 0.56f, fg);
            break;
        }
        case SpotlightItemKind::Clipboard: {
            draw_spotlight_scope_glyph(c, 4, cc, box.w * 0.56f, fg);
            break;
        }
        case SpotlightItemKind::WebSearch: {
            float gr = box.w * 0.25f;
            c.stroke_circle(cc, gr, fg, 1.35f);
            c.draw_line({cc.x - gr, cc.y}, {cc.x + gr, cc.y}, fg, 1.05f);
            c.draw_line({cc.x, cc.y - gr}, {cc.x, cc.y + gr}, fg, 1.05f);
            break;
        }
        case SpotlightItemKind::AskPikoAi: {
            float sr = box.w * 0.27f;
            c.draw_line({cc.x, cc.y - sr}, {cc.x, cc.y + sr}, fg, 1.55f);
            c.draw_line({cc.x - sr, cc.y}, {cc.x + sr, cc.y}, fg, 1.55f);
            c.fill_circle(cc, 2.5f, fg);
            break;
        }
    }
}

void draw_island_spotlight_content(
    Canvas& c,
    const AppState& s,
    Rect panel,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics) {
    if (out_metrics) out_metrics->spotlight_max_scroll = 0.0f;
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme);
    ui::ThemePalette tp = ui::resolve_glass_palette();
    Language lang = s.settings.language;
    Color white = tp.text;
    Color muted = tp.muted;
    Color dim = tp.dim;

    // 1. Top Search Input Row (matches Photo 2 top search bar)
    const float header_h = 56.0f;
    draw_spotlight_search_icon(c, {panel.x + 28.0f, panel.y + header_h * 0.5f}, 19.0f, white);

    // Top-right preview badge (matches Photo 2 right Piko/result icon) + clear '×' button
    Rect top_badge{panel.x + panel.w - 46.0f, panel.y + 13.0f, 30.0f, 30.0f};
    if (!s.spotlight_results.empty()) {
        int sel = std::max(0, std::min(static_cast<int>(s.spotlight_results.size()) - 1, s.spotlight_selected_idx));
        draw_spotlight_item_badge(c, s.spotlight_results[static_cast<size_t>(sel)], top_badge, true, tp);
    } else {
        c.fill_rounded_rect(top_badge, 8.5f, 8.5f, 8.5f, 8.5f, tp.pill_bg);
        c.stroke_rounded_rect(top_badge, 8.5f, 8.5f, 8.5f, 8.5f, tp.border, 0.9f);
        draw_spotlight_search_icon(c, {top_badge.x + 15.0f, top_badge.y + 15.0f}, 13.0f, muted);
    }

    float right_limit = top_badge.x - 10.0f;
    if (!s.spotlight_query.empty()) {
        Rect r_clr{top_badge.x - 30.0f, panel.y + 18.0f, 20.0f, 20.0f};
        bool chov = (s.hovered_action == HitAction::SpotlightClearQuery);
        Point cc{r_clr.x + 10.0f, r_clr.y + 10.0f};
        c.fill_circle(cc, 10.0f, chov ? tp.card_hover : tp.input_bg);
        c.stroke_circle(cc, 10.0f, chov ? tp.border_strong : tp.border, 0.9f);
        Color xc = chov ? white : muted;
        c.draw_line({cc.x - 3.2f, cc.y - 3.2f}, {cc.x + 3.2f, cc.y + 3.2f}, xc, 1.4f);
        c.draw_line({cc.x + 3.2f, cc.y - 3.2f}, {cc.x - 3.2f, cc.y + 3.2f}, xc, 1.4f);
        ui::add_hit(out_hits, r_clr.inset(-3.0f, -3.0f), HitAction::SpotlightClearQuery);
        right_limit = r_clr.x - 8.0f;
    }

    float qx = panel.x + 52.0f;
    float qmax_w = std::max(80.0f, right_limit - qx);
    if (s.spotlight_query.empty()) {
        if (s.caret_visible) {
            c.fill_rounded_rect(Rect{qx, panel.y + 16.5f, 2.0f, 23.0f}, 1.0f, 1.0f, 1.0f, 1.0f, white);
        }
        ui::draw_text_vcenter(c, ui::tr_text(lang, "Spotlight Search", "Spotlight Araması"),
                              Rect{qx + 5.0f, panel.y, qmax_w - 5.0f, header_h},
                              18.0f, FontWeight::Medium, false, muted);
    } else {
        float qw = c.measure_text_width(s.spotlight_query, 18.5f, FontWeight::SemiBold, false);
        float draw_w = std::min(qw + 4.0f, qmax_w);
        if (s.text_select_all) {
            c.fill_rounded_rect(Rect{qx - 3.0f, panel.y + 14.0f, draw_w + 6.0f, 28.0f},
                                6.0f, 6.0f, 6.0f, 6.0f, tp.text.with_alpha(0.20f));
        }
        ui::draw_text_vcenter(c, s.spotlight_query, Rect{qx, panel.y, qmax_w, header_h},
                              18.5f, FontWeight::SemiBold, false, white);
        if (s.caret_visible && !s.text_select_all) {
            float cx_bar = std::min(qx + qw + 2.0f, right_limit - 3.0f);
            c.fill_rounded_rect(Rect{cx_bar, panel.y + 16.5f, 2.0f, 23.0f}, 1.0f, 1.0f, 1.0f, 1.0f, white);
        }
        // Inline ghost action chip right beside the typed query (matches "— Aç" in Photo 2!)
        if (!s.spotlight_results.empty() && qw + 18.0f < qmax_w - 54.0f) {
            int sel = std::max(0, std::min(static_cast<int>(s.spotlight_results.size()) - 1, s.spotlight_selected_idx));
            const auto& top = s.spotlight_results[static_cast<size_t>(sel)];
            std::string ghost = (top.kind == SpotlightItemKind::Calculator)
                                    ? ("  " + top.title)
                                    : ("— " + top.action_hint);
            float gw = std::min(qmax_w - (qw + 16.0f), c.measure_text_width(ghost, 12.5f, FontWeight::Medium, false) + 18.0f);
            if (gw >= 44.0f) {
                Rect gr{qx + qw + 12.0f, panel.y + 15.0f, gw, 26.0f};
                c.fill_rounded_rect(gr, 8.0f, 8.0f, 8.0f, 8.0f, tp.pill_bg);
                ui::draw_text_vcenter(c, ghost, gr.inset(8.0f, 0.0f), 12.0f, FontWeight::Medium, false, muted);
            }
        }
    }

    c.draw_line({panel.x + 16.0f, panel.y + header_h}, {panel.x + panel.w - 16.0f, panel.y + header_h}, tp.border, 1.0f);

    // 2. Category Filter Chips Row (matches Photo 2 horizontal pill row, smoothly fades/slides when opening)
    float pf_u = std::max(0.0f, std::min(1.0f, s.spotlight_panel_fade));
    float pf_inv = 1.0f - pf_u;
    float pf_ease = 1.0f - pf_inv * pf_inv * pf_inv;
    c.save();
    if (pf_ease < 0.999f) {
        c.set_alpha(pf_ease);
        c.translate(0.0f, (1.0f - pf_ease) * 8.0f);
    }
    static constexpr const char* kChipEn[5] = {"All", "Applications", "Files", "Actions", "Clipboard"};
    static constexpr const char* kChipTr[5] = {"Tümü", "Uygulamalar", "Dosyalar", "Eylemler", "Pano"};
    float chip_x = panel.x + 16.0f;
    float chip_y = panel.y + header_h + 8.0f;
    float chip_h = 26.0f;
    for (int i = 0; i < 5; ++i) {
        std::string lbl = ui::tr_text(lang, kChipEn[i], kChipTr[i]);
        bool active = (static_cast<int>(s.spotlight_scope) == i);
        bool hov = (!active && s.hovered_action == HitAction::SpotlightSelectScope && s.hovered_param == i);
        float cw = std::max(54.0f, c.measure_text_width(lbl, 11.0f, active ? FontWeight::SemiBold : FontWeight::Medium, false) + 22.0f);
        Rect cr{chip_x, chip_y, cw, chip_h};
        c.fill_rounded_rect(cr, 13.0f, 13.0f, 13.0f, 13.0f,
                            active ? tp.pill_active_bg : (hov ? tp.card_hover : tp.pill_bg));
        c.stroke_rounded_rect(cr, 13.0f, 13.0f, 13.0f, 13.0f,
                              active ? tp.pill_active_bg : (hov ? tp.border_strong : tp.border), 0.9f);
        ui::draw_text_vcenter(c, lbl, cr, 10.8f, active ? FontWeight::SemiBold : FontWeight::Medium, false,
                              active ? tp.pill_active_text : (hov ? white : muted), TextAlign::Center);
        ui::add_hit(out_hits, cr, HitAction::SpotlightSelectScope, i);
        chip_x += cw + 7.0f;
    }
    // Right subtle Tab hint
    Rect tab_hint{panel.x + panel.w - 50.0f, chip_y + 3.0f, 34.0f, 20.0f};
    c.fill_rounded_rect(tab_hint, 6.0f, 6.0f, 6.0f, 6.0f, tp.input_bg);
    c.stroke_rounded_rect(tab_hint, 6.0f, 6.0f, 6.0f, 6.0f, tp.border, 0.8f);
    ui::draw_text_vcenter(c, "tab", tab_hint, 9.2f, FontWeight::Medium, true, dim, TextAlign::Center);

    // 3. Scrollable Results List (6 visible rows, 54px/row, matches Photo 2!)
    const float list_top = panel.y + header_h + 42.0f;
    const float footer_h = 22.0f;
    const float list_h = std::max(54.0f, panel.h - (list_top - panel.y) - footer_h);
    Rect list_rect{panel.x + 12.0f, list_top, panel.w - 24.0f, list_h};

    const float row_h = 54.0f;
    int total_n = static_cast<int>(s.spotlight_results.size());
    float total_h = static_cast<float>(total_n) * row_h;
    float max_scroll = std::max(0.0f, total_h - list_rect.h);
    if (out_metrics) out_metrics->spotlight_max_scroll = max_scroll;
    float scroll_y = std::max(0.0f, std::min(max_scroll, s.spotlight_visual_scroll_y));

    if (total_n == 0) {
        ui::draw_text_vcenter(c, ui::tr_text(lang, "No results", "Sonuç bulunamadı"),
                              list_rect, 13.0f, FontWeight::Medium, false, muted, TextAlign::Center);
    } else {
        c.save();
        c.clip_rounded_rect(list_rect, 0.0f, 0.0f, 0.0f, 0.0f);
        for (int i = 0; i < total_n; ++i) {
            float ry = list_rect.y + static_cast<float>(i) * row_h - scroll_y;
            if (ry + row_h < list_rect.y - 2.0f || ry > list_rect.y + list_rect.h + 2.0f) continue;

            const auto& item = s.spotlight_results[static_cast<size_t>(i)];
            bool sel = (i == s.spotlight_selected_idx);
            Rect row_r{list_rect.x, ry + 2.0f, list_rect.w, row_h - 4.0f};
            if (sel) {
                c.fill_rounded_rect(row_r, 12.0f, 12.0f, 12.0f, 12.0f, tp.card_hover);
                c.stroke_rounded_rect(row_r, 12.0f, 12.0f, 12.0f, 12.0f, tp.border_strong, 1.0f);
            }

            Rect badge{row_r.x + 10.0f, row_r.y + (row_r.h - 34.0f) * 0.5f, 34.0f, 34.0f};
            draw_spotlight_item_badge(c, item, badge, sel, tp);

            float right_x = row_r.x + row_r.w - 10.0f;
            Rect reveal_hit_r{};
            bool has_reveal_btn = false;

            if (sel) {
                std::string hint_s = item.action_hint + "  ↵";
                float hw = std::max(54.0f, c.measure_text_width(hint_s, 10.0f, FontWeight::SemiBold, false) + 18.0f);
                Rect hr{right_x - hw, row_r.y + (row_r.h - 22.0f) * 0.5f, hw, 22.0f};
                c.fill_rounded_rect(hr, 7.5f, 7.5f, 7.5f, 7.5f, tp.input_bg);
                c.stroke_rounded_rect(hr, 7.5f, 7.5f, 7.5f, 7.5f, tp.border_strong, 0.9f);
                ui::draw_text_vcenter(c, hint_s, hr, 9.8f, FontWeight::SemiBold, false, white, TextAlign::Center);
                right_x = hr.x - 6.0f;

                if ((item.kind == SpotlightItemKind::File || item.kind == SpotlightItemKind::Folder) &&
                    !item.is_risky_exec) {
                    Rect rf{right_x - 24.0f, row_r.y + (row_r.h - 22.0f) * 0.5f, 24.0f, 22.0f};
                    bool rhov = (s.hovered_action == HitAction::SpotlightRevealItem && s.hovered_param == i);
                    c.fill_rounded_rect(rf, 7.0f, 7.0f, 7.0f, 7.0f, rhov ? tp.pill_active_bg : tp.input_bg);
                    c.stroke_rounded_rect(rf, 7.0f, 7.0f, 7.0f, 7.0f, tp.border, 0.85f);
                    draw_spotlight_scope_glyph(c, 2, {rf.x + 12.0f, rf.y + 11.0f}, 11.0f,
                                               rhov ? tp.pill_active_text : muted);
                    reveal_hit_r = rf;
                    has_reveal_btn = true;
                    right_x = rf.x - 6.0f;
                }
            }

            float tx = badge.x + badge.w + 12.0f;
            float tw = std::max(80.0f, right_x - tx);
            ui::draw_text_vcenter(c, item.title, Rect{tx, row_r.y + 5.0f, tw, 20.0f},
                                  13.4f, FontWeight::SemiBold, false, white);
            ui::draw_text_vcenter(c, item.subtitle, Rect{tx, row_r.y + 26.0f, tw, 17.0f},
                                  10.4f, FontWeight::Regular, false, sel ? tp.mid : muted);

            // Clamped visible hit rect inside list_rect
            float htop = std::max(list_rect.y, row_r.y);
            float hbot = std::min(list_rect.y + list_rect.h, row_r.y + row_r.h);
            if (hbot > htop + 4.0f) {
                ui::add_hit(out_hits, Rect{row_r.x, htop, row_r.w, hbot - htop}, HitAction::SpotlightSelectItem, i);
                if (has_reveal_btn) {
                    ui::add_hit(out_hits, reveal_hit_r.inset(-2.0f, -2.0f), HitAction::SpotlightRevealItem, i);
                }
            }
        }
        c.restore();
    }

    // 4. Calm bottom security & shortcut footer
    ui::draw_text_vcenter(c, ui::tr_text(lang, "Safe local search · No files uploaded",
                                         "Güvenli yerel arama · Dosyalar dışarı gönderilmez"),
                          Rect{panel.x + 16.0f, panel.y + panel.h - footer_h + 1.0f, panel.w - 32.0f, footer_h - 3.0f},
                          9.2f, FontWeight::Regular, false, dim, TextAlign::Center);
    c.restore();
}

static void draw_hw_mini_island_content(
    Canvas& c,
    const AppState& s,
    Rect hw_pill) {
    ui::ThemePalette tp = ui::resolve_glass_palette();
    const bool cu = s.settings.hw_show_cpu_usage;
    const bool gu = s.settings.hw_show_gpu_usage;
    const bool gt = s.settings.hw_show_gpu_temp;
    const bool has_cpu = cu;
    const bool has_gpu = gu || gt;
    if (!has_cpu && !has_gpu) return;

    const float sy = scale_factor_for_idle_y(s.settings.idle_scale_y_mode);
    const float fs_lbl = 8.4f * (0.90f + 0.10f * sy);
    const float fs_val = 9.6f * (0.90f + 0.10f * sy);
    const float pad = 10.0f;
    float cx = hw_pill.x + pad;
    float avail_w = std::max(28.0f, hw_pill.w - pad * 2.0f);

    auto draw_group = [&](float gx, float gw, const char* tag, bool show_u, bool show_t,
                          bool has_u, int u_val, bool has_t, int t_val) {
        std::string vals;
        if (show_u) {
            vals += (s.hw.hwinfo_connected && has_u) ? (std::to_string(u_val) + "%") : "--%";
        }
        if (show_t) {
            if (!vals.empty()) vals.push_back(' ');
            vals += (s.hw.hwinfo_connected && has_t) ? (std::to_string(t_val) + "°") : "--°";
        }
        ui::draw_text_vcenter(c, tag, Rect{gx, hw_pill.y, 24.0f, hw_pill.h},
                              fs_lbl, FontWeight::Bold, true, tp.dim, TextAlign::Left);
        ui::draw_text_vcenter(c, vals, Rect{gx + 24.0f, hw_pill.y, std::max(20.0f, gw - 24.0f), hw_pill.h},
                              fs_val, FontWeight::Bold, true,
                              s.hw.hwinfo_connected ? tp.text : tp.muted, TextAlign::Right);
    };

    if (has_cpu && has_gpu) {
        auto weight = [](bool u, bool t) { return 27.0f + (u ? 34.0f : 0.0f) + (t ? 32.0f : 0.0f) + ((u && t) ? 6.0f : 0.0f); };
        float wc = weight(cu, false);
        float wg = weight(gu, gt);
        float sep_w = 12.0f;
        float content_w = std::max(24.0f, avail_w - sep_w);
        float cw = content_w * (wc / (wc + wg));
        float gw = content_w - cw;
        draw_group(cx, cw, "CPU", cu, false, s.hw.has_cpu_usage, s.hw.cpu_usage_pct, false, 0);
        float sx = cx + cw + sep_w * 0.5f;
        c.draw_line({sx, hw_pill.y + hw_pill.h * 0.25f}, {sx, hw_pill.y + hw_pill.h * 0.75f}, tp.border_strong, 1.0f);
        draw_group(cx + cw + sep_w, gw, "GPU", gu, gt, s.hw.has_gpu_usage, s.hw.gpu_usage_pct, s.hw.has_gpu_temp, s.hw.gpu_temp_c);
    } else if (has_cpu) {
        draw_group(cx, avail_w, "CPU", cu, false, s.hw.has_cpu_usage, s.hw.cpu_usage_pct, false, 0);
    } else {
        draw_group(cx, avail_w, "GPU", gu, gt, s.hw.has_gpu_usage, s.hw.gpu_usage_pct, s.hw.has_gpu_temp, s.hw.gpu_temp_c);
    }
}

void draw_island(
    Canvas& c,
    const AppState& s,
    float view_w,
    float view_h,
    float shadow_pad,
    std::vector<HitRegion>* out_hits,
    DrawMetrics* out_metrics) {
    ui::ScopedGlassTheme theme_guard(s.settings.glass_theme, s.is_macos);
    if (out_hits) out_hits->clear();
    if (out_metrics) {
        out_metrics->chat_max_scroll = 0.0f;
        out_metrics->mail_max_scroll = 0.0f;
        out_metrics->home_looks_max_scroll = 0.0f;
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
        ui::ThemePalette tp = ui::resolve_glass_palette();
        Rect bar{pill.x + (pill.w - 72.0f) * 0.5f, pill.y + 2.0f, 72.0f, 3.5f};
        c.fill_rounded_rect(bar, 1.75f, 1.75f, 1.75f, 1.75f, tp.nav_muted);
        ui::add_hit(out_hits, Rect{pill.x - 4.0f, 0.0f, pill.w + 8.0f, pill.y + pill.h + 4.0f}, HitAction::UntuckIsland);
        return;
    }

    if (s.mode == IslandMode::QuickMenu) {
        ui::draw_quick_menu(c, s, pill, out_hits);
        return;
    }

    // Photo 1: Floating Liquid Glass Spotlight Pill + 4 Detached Circular Scope Buttons (with liquid bubble bloom!)
    if (sv.spotlight_compact_circles) {
        ui::ThemePalette tp = ui::resolve_glass_palette();
        Language lang = s.settings.language;
        const float cx_view = view_w * 0.5f;

        // Main Search Pill (Bubble 0)
        const auto& b0 = sv.spotlight_bubbles[0];
        if (b0.visible) {
            Rect search_pill{cx_view + b0.dx, py + b0.dy, b0.w, b0.h};
            float rad0 = b0.r;
            c.save();
            if (b0.alpha < 0.999f) c.set_alpha(b0.alpha);
            ui::draw_black_glass_shell(c, search_pill, rad0, rad0, rad0, rad0, sv.border_col, sv.glow_col, 0.0f);
            c.save();
            c.clip_rounded_rect(search_pill, rad0, rad0, rad0, rad0);
            float sc0 = std::max(0.55f, std::min(1.15f, search_pill.h / std::max(1.0f, sv.spotlight_circle_d)));
            draw_spotlight_search_icon(c, {search_pill.x + 27.0f * sc0, search_pill.y + search_pill.h * 0.5f},
                                       18.5f * sc0, tp.text);
            if (s.caret_visible && b0.alpha > 0.7f) {
                float ch = 23.0f * sc0;
                c.fill_rounded_rect(Rect{search_pill.x + 48.0f * sc0, search_pill.y + (search_pill.h - ch) * 0.5f, 2.0f, ch},
                                    1.0f, 1.0f, 1.0f, 1.0f, tp.text);
            }
            ui::draw_text_vcenter(c, ui::tr_text(lang, "Spotlight Search", "Spotlight Araması"),
                                  Rect{search_pill.x + 54.0f * sc0, search_pill.y,
                                       std::max(40.0f, search_pill.w - 70.0f * sc0), search_pill.h},
                                  17.5f * sc0, FontWeight::Medium, false, tp.text.with_alpha(0.78f));
            c.restore();
            c.restore();
        }

        // 4 Detached Circular Scope Buttons: Apps, Files, Actions, Clipboard (staggered liquid droplets!)
        for (int i = 0; i < 4; ++i) {
            const auto& bi = sv.spotlight_bubbles[1 + i];
            if (!bi.visible) continue;
            int scope_id = i + 1;
            Rect cr{cx_view + bi.dx, py + bi.dy, bi.w, bi.h};
            float rad = bi.r;
            bool hov = (s.hovered_action == HitAction::SpotlightSelectScope && s.hovered_param == scope_id);
            c.save();
            if (bi.alpha < 0.999f) c.set_alpha(bi.alpha);
            ui::draw_black_glass_shell(c, cr, rad, rad, rad, rad,
                                       hov ? tp.hi : sv.border_col, sv.glow_col,
                                       hov ? 0.50f : 0.0f);
            if (hov) {
                c.fill_circle({cr.x + rad, cr.y + rad}, std::max(1.0f, rad - 1.5f), tp.card_hover);
            }
            float icon_sc = std::max(0.35f, std::min(1.15f, cr.h / std::max(1.0f, sv.spotlight_circle_d)));
            draw_spotlight_scope_glyph(c, scope_id, {cr.x + rad, cr.y + rad}, 21.0f * icon_sc,
                                       hov ? tp.hi : tp.text);
            c.restore();
            if (s.spotlight_phase != SpotlightPhase::SpotlightClosing) {
                ui::add_hit(out_hits, cr, HitAction::SpotlightSelectScope, scope_id);
            }
        }
        return;
    }

    // Apply liquid bubble transform (Top retract / re-emerge & Photo 2 Spotlight bloom/close)
    const bool has_bubble_xform =
        (std::fabs(sv.window_scale_x - 1.0f) > 0.001f ||
         std::fabs(sv.window_scale_y - 1.0f) > 0.001f ||
         std::fabs(sv.window_y_nudge) > 0.05f);
    if (has_bubble_xform) {
        float pivot_x = view_w * 0.5f;
        float pivot_y = py + h * 0.5f;
        c.save();
        c.translate(pivot_x, pivot_y + sv.window_y_nudge);
        c.scale(sv.window_scale_x, sv.window_scale_y);
        c.translate(-pivot_x, -pivot_y);
    }

    if (sv.split_music_bubble || sv.hw_pill_visible || sv.spot_btn_visible) {
        // Multi-Island Compact Mode: Main pill + optional detached Music circle + Hardware pill + Spotlight button
        ui::ThemePalette tp = ui::resolve_glass_palette();

        Rect main_pill{px + sv.split_main_x, py, sv.split_main_w, h};
        float mr = std::min(sv.br, std::min(main_pill.w, main_pill.h) * 0.5f);
        float mtl = (sv.tl <= 0.5f) ? 0.0f : mr;
        float mtr = (sv.tr <= 0.5f) ? 0.0f : mr;
        ui::draw_black_glass_shell(c, main_pill, mtl, mtr, mr, mr, sv.border_col, sv.glow_col, sv.glow_a);
        c.save();
        c.clip_rounded_rect(main_pill, mtl, mtr, mr, mr);
        c.set_alpha(sv.eye_fade);
        draw_island_idle_content(c, s, main_pill, out_hits);
        c.restore();

        if (sv.split_music_bubble) {
            Rect bub{px + sv.split_music_x, py, sv.split_bubble_d, h};
            float br_c = h * 0.5f;
            Color b_border = s.hovering_split_music ? tp.hi : sv.border_col;
            ui::draw_black_glass_shell(c, bub, br_c, br_c, br_c, br_c, b_border, sv.glow_col,
                                       s.hovering_split_music ? 0.75f : sv.glow_a * 0.6f);
            c.save();
            c.clip_rounded_rect(bub, br_c, br_c, br_c, br_c);
            c.set_alpha(sv.eye_fade);
            float pad_art = std::max(3.0f, h * 0.14f);
            Rect art_r = bub.inset(pad_art, pad_art);
            if (s.media.artwork_id != 0 && s.media.artwork_bytes && !s.media.artwork_bytes->empty()) {
                c.draw_image_data(s.media.artwork_id, s.media.artwork_bytes->data(), s.media.artwork_bytes->size(),
                                  art_r, art_r.h * 0.5f);
                c.stroke_circle({bub.x + br_c, bub.y + br_c}, art_r.h * 0.5f, tp.border_strong, 0.9f);
            } else {
                ui::draw_nav_icon(c, ExpandedTab::Music, {bub.x + br_c, bub.y + br_c}, h * 0.52f, tp.text);
            }
            c.restore();
            ui::add_hit(out_hits, Rect{bub.x - 3.0f, 0.0f, bub.w + 6.0f, bub.y + bub.h + 2.0f},
                        HitAction::SplitMusicBubble, 0, false);
        }

        if (sv.hw_pill_visible && sv.hw_pill_w >= 32.0f) {
            Rect hwp{px + sv.hw_pill_x, py, sv.hw_pill_w, h};
            float hr = std::min(sv.br, std::min(hwp.w, hwp.h) * 0.5f);
            float htl = (sv.tl <= 0.5f) ? 0.0f : hr;
            float htr = (sv.tr <= 0.5f) ? 0.0f : hr;
            bool hw_hov = (s.hovered_action == HitAction::OpenHardwareSettings);
            ui::draw_black_glass_shell(c, hwp, htl, htr, hr, hr,
                                       hw_hov ? tp.hi : sv.border_col, sv.glow_col,
                                       hw_hov ? 0.55f : 0.0f);
            c.save();
            c.clip_rounded_rect(hwp, htl, htr, hr, hr);
            c.set_alpha(sv.eye_fade);
            draw_hw_mini_island_content(c, s, hwp);
            c.restore();
            ui::add_hit(out_hits, Rect{hwp.x - 2.0f, 0.0f, hwp.w + 4.0f, hwp.y + hwp.h + 2.0f},
                        HitAction::OpenHardwareSettings, 0, false);
        }

        if (sv.spot_btn_visible) {
            Rect sbtn{px + sv.spot_btn_x, py, sv.spot_btn_d, h};
            float sbr = h * 0.5f;
            bool sb_hov = (s.hovered_action == HitAction::OpenSpotlight);
            ui::draw_black_glass_shell(c, sbtn, sbr, sbr, sbr, sbr,
                                       sb_hov ? tp.hi : sv.border_col, sv.glow_col,
                                       sb_hov ? 0.65f : 0.0f);
            c.save();
            c.clip_rounded_rect(sbtn, sbr, sbr, sbr, sbr);
            c.set_alpha(sv.eye_fade);
            if (sb_hov) {
                c.fill_circle({sbtn.x + sbr, sbtn.y + sbr}, std::max(1.0f, sbr - 1.5f), tp.card_hover);
            }
            draw_spotlight_search_icon(c, {sbtn.x + sbr, sbtn.y + sbr}, h * 0.46f,
                                       sb_hov ? tp.hi : tp.text);
            c.restore();
            ui::add_hit(out_hits, Rect{sbtn.x - 2.0f, 0.0f, sbtn.w + 4.0f, sbtn.y + sbtn.h + 2.0f},
                        HitAction::OpenSpotlight, 0, false);
        }
        if (has_bubble_xform) c.restore();
        return;
    }

    ui::draw_black_glass_shell(c, pill, sv.tl, sv.tr, sv.br, sv.bl, sv.border_col, sv.glow_col, sv.glow_a);
    c.save();
    c.clip_rounded_rect(pill, sv.tl, sv.tr, sv.br, sv.bl);

    if (s.mode == IslandMode::Expanded && sv.content_fade > 0.01f && w >= 240.0f && h >= 80.0f) {
        float tw = sv.expanded_w;
        float th = sv.expanded_h;
        std::vector<HitRegion>* active_hits = (w >= tw * 0.85f && h >= th * 0.80f) ? out_hits : nullptr;

        c.save();
        c.set_alpha(sv.content_fade);
        if (sv.slide_from_top) {
            Rect vpill{pill.x + (pill.w - tw) * 0.5f, pill.y + (pill.h - th), tw, th};
            draw_island_expanded_content(c, s, vpill, active_hits, out_metrics);
        } else {
            float zoom = s.was_compact_transition ? (0.94f + 0.06f * sv.content_fade) : 1.0f;
            if (zoom >= 0.999f) {
                Rect vpill{pill.x + (pill.w - tw) * 0.5f, pill.y, tw, th};
                draw_island_expanded_content(c, s, vpill, active_hits, out_metrics);
            } else {
                float dw = tw * zoom;
                c.save();
                c.translate(pill.x + (pill.w - dw) * 0.5f, pill.y);
                c.scale(zoom, zoom);
                draw_island_expanded_content(c, s, Rect{0.0f, 0.0f, tw, th}, active_hits, out_metrics);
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
    } else if (s.mode == IslandMode::MailAlert && w >= 170.0f && h >= 44.0f) {
        float fade = std::max(0.0f, std::min(1.0f, (w - 170.0f) / 150.0f));
        c.save();
        c.set_alpha(fade);
        draw_island_mail_alert_content(c, s, pill, out_hits);
        c.restore();
    } else if (s.mode == IslandMode::UpdateAlert && w >= 170.0f && h >= 44.0f) {
        float fade = std::max(0.0f, std::min(1.0f, (w - 170.0f) / 150.0f));
        c.save();
        c.set_alpha(fade);
        draw_island_update_alert_content(c, s, pill, out_hits);
        c.restore();
    } else if (s.mode == IslandMode::Spotlight && w >= 300.0f && h >= 44.0f) {
        draw_island_spotlight_content(c, s, pill, out_hits, out_metrics);
    } else if (sv.eye_fade > 0.01f) {
        c.save();
        c.set_alpha(sv.eye_fade);
        draw_island_idle_content(c, s, pill, out_hits);
        c.restore();
    } else if (s.mode == IslandMode::Idle) {
        ui::add_hit(out_hits, pill, HitAction::ExpandIsland, 0, false);
    }

    c.restore();
    if (has_bubble_xform) c.restore();
}

} // namespace piko

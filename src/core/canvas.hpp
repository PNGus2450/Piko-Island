#pragma once

#include "types.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

namespace piko {

enum class TextAlign {
    Left,
    Center,
    Right
};

enum class FontWeight {
    Regular,
    Medium,
    SemiBold,
    Bold
};

class Canvas {
public:
    virtual ~Canvas() = default;

    virtual void save() = 0;
    virtual void restore() = 0;
    virtual void set_alpha(float alpha) = 0;
    virtual void translate(float dx, float dy) = 0;
    virtual void scale(float sx, float sy) = 0;
    virtual void clip_rounded_rect(Rect r, float tl, float tr, float br, float bl) = 0;

    virtual void fill_rounded_rect(Rect r, float tl, float tr, float br, float bl, Color c) = 0;
    virtual void fill_rounded_rect_linear_gradient(
        Rect r, float tl, float tr, float br, float bl,
        Point start_pt, Point end_pt, Color c0, Color c1) = 0;
    virtual void fill_radial_glow(Point center, float radius, Color inner, Color outer) = 0;
    virtual void stroke_rounded_rect(Rect r, float tl, float tr, float br, float bl, Color c, float stroke_w) = 0;

    virtual void fill_circle(Point center, float radius, Color c) = 0;
    virtual void stroke_circle(Point center, float radius, Color c, float stroke_w) = 0;
    virtual void stroke_arc(Point center, float radius, float start_deg, float sweep_deg, Color c, float stroke_w) = 0;
    virtual void draw_line(Point a, Point b, Color c, float stroke_w) = 0;
    virtual void fill_heart(Point center, float size, Color c) = 0;

    virtual bool draw_file_icon(const std::string& path, Rect box, float radius) = 0;
    virtual bool draw_image_data(uint64_t cache_key, const uint8_t* data, size_t len, Rect box, float radius) = 0;

    virtual void draw_text(
        const std::string& text,
        Rect box,
        float font_size,
        FontWeight weight,
        bool monospace,
        Color color,
        TextAlign align = TextAlign::Left,
        bool multiline = false) = 0;

    virtual float measure_text_width(
        const std::string& text,
        float font_size,
        FontWeight weight,
        bool monospace) = 0;

    virtual float measure_text_height(
        const std::string& text,
        float max_width,
        float font_size,
        FontWeight weight,
        bool monospace) = 0;
};

} // namespace piko

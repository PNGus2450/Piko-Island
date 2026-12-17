#pragma once

#include "../../core/canvas.hpp"
#include <CoreGraphics/CoreGraphics.h>
#include <vector>

namespace piko {

class CoreGraphicsCanvas : public Canvas {
public:
    explicit CoreGraphicsCanvas(CGContextRef ctx);

    void save() override;
    void restore() override;
    void set_alpha(float alpha) override;
    void translate(float dx, float dy) override;
    void scale(float sx, float sy) override;
    void clip_rounded_rect(piko::Rect r, float tl, float tr, float br, float bl) override;

    void fill_rounded_rect(piko::Rect r, float tl, float tr, float br, float bl, piko::Color c) override;
    void fill_rounded_rect_linear_gradient(
        piko::Rect r, float tl, float tr, float br, float bl,
        piko::Point start_pt, piko::Point end_pt, piko::Color c0, piko::Color c1) override;
    void fill_radial_glow(piko::Point center, float radius, piko::Color inner, piko::Color outer) override;
    void stroke_rounded_rect(piko::Rect r, float tl, float tr, float br, float bl, piko::Color c, float stroke_w) override;

    void fill_circle(piko::Point center, float radius, piko::Color c) override;
    void stroke_circle(piko::Point center, float radius, piko::Color c, float stroke_w) override;
    void stroke_arc(piko::Point center, float radius, float start_deg, float sweep_deg, piko::Color c, float stroke_w) override;
    void draw_line(piko::Point a, piko::Point b, piko::Color c, float stroke_w) override;
    void fill_heart(piko::Point center, float size, piko::Color c) override;
    bool draw_file_icon(const std::string& path, piko::Rect box, float radius) override;
    bool draw_image_data(uint64_t cache_key, const uint8_t* data, size_t len, piko::Rect box, float radius) override;

    void draw_text(
        const std::string& text,
        piko::Rect box,
        float font_size,
        FontWeight weight,
        bool monospace,
        piko::Color color,
        TextAlign align = TextAlign::Left,
        bool multiline = false) override;

    float measure_text_width(
        const std::string& text,
        float font_size,
        FontWeight weight,
        bool monospace) override;

    float measure_text_height(
        const std::string& text,
        float max_width,
        float font_size,
        FontWeight weight,
        bool monospace) override;

private:
    CGContextRef ctx_ = nullptr;
    float alpha_ = 1.0f;
    std::vector<float> alpha_stack_;
};

} // namespace piko

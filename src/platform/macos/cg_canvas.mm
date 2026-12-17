#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include "cg_canvas.hpp"

#include <algorithm>
#include <cmath>

@interface PikoCTLineBox : NSObject
@property(nonatomic, assign) CTLineRef line;
@property(nonatomic, assign) double width;
@property(nonatomic, assign) double ascent;
@property(nonatomic, assign) double descent;
@end

@implementation PikoCTLineBox
- (void)dealloc {
    if (_line) {
        CFRelease(_line);
        _line = nullptr;
    }
}
@end

@interface PikoCGImageBox : NSObject
@property(nonatomic, assign) CGImageRef image;
@end

@implementation PikoCGImageBox
- (void)dealloc {
    if (_image) {
        CFRelease(_image);
        _image = nullptr;
    }
}
@end

namespace piko {

namespace {

CGPathRef create_rounded_rect_path(piko::Rect r, float tl, float tr, float br, float bl) {
    CGMutablePathRef path = CGPathCreateMutable();
    float max_r = std::min(r.w, r.h) * 0.5f;
    tl = std::min(tl, max_r);
    tr = std::min(tr, max_r);
    br = std::min(br, max_r);
    bl = std::min(bl, max_r);

    float x = r.x;
    float y = r.y;
    float w = r.w;
    float h = r.h;

    CGPathMoveToPoint(path, nullptr, x + tl, y);
    CGPathAddLineToPoint(path, nullptr, x + w - tr, y);
    if (tr > 0.01f) {
        CGPathAddArcToPoint(path, nullptr, x + w, y, x + w, y + tr, tr);
    } else {
        CGPathAddLineToPoint(path, nullptr, x + w, y);
    }
    CGPathAddLineToPoint(path, nullptr, x + w, y + h - br);
    if (br > 0.01f) {
        CGPathAddArcToPoint(path, nullptr, x + w, y + h, x + w - br, y + h, br);
    } else {
        CGPathAddLineToPoint(path, nullptr, x + w, y + h);
    }
    CGPathAddLineToPoint(path, nullptr, x + bl, y + h);
    if (bl > 0.01f) {
        CGPathAddArcToPoint(path, nullptr, x, y + h, x, y + h - bl, bl);
    } else {
        CGPathAddLineToPoint(path, nullptr, x, y + h);
    }
    CGPathAddLineToPoint(path, nullptr, x, y + tl);
    if (tl > 0.01f) {
        CGPathAddArcToPoint(path, nullptr, x, y, x + tl, y, tl);
    } else {
        CGPathAddLineToPoint(path, nullptr, x, y);
    }
    CGPathCloseSubpath(path);
    return path;
}

CGColorSpaceRef shared_srgb_colorspace() {
    static CGColorSpaceRef cs = nullptr;
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    });
    return cs;
}

NSFont* make_ns_font(float size, FontWeight weight, bool monospace) {
    static NSCache<NSNumber*, NSFont*>* font_cache = nil;
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        font_cache = [[NSCache alloc] init];
        font_cache.countLimit = 96;
    });
    uint64_t qsz = static_cast<uint64_t>(std::max(1L, std::lround(size * 4.0f)));
    uint64_t key = (qsz << 4) | (static_cast<uint64_t>(weight) << 1) | (monospace ? 1ULL : 0ULL);
    NSNumber* key_num = @(key);
    NSFont* cached = [font_cache objectForKey:key_num];
    if (cached) return cached;

    NSFontWeight w = NSFontWeightRegular;
    switch (weight) {
        case FontWeight::Regular: w = NSFontWeightRegular; break;
        case FontWeight::Medium: w = NSFontWeightMedium; break;
        case FontWeight::SemiBold: w = NSFontWeightSemibold; break;
        case FontWeight::Bold: w = NSFontWeightBold; break;
    }
    NSFont* f = monospace ? [NSFont monospacedSystemFontOfSize:size weight:w]
                          : [NSFont systemFontOfSize:size weight:w];
    if (!f && monospace) f = [NSFont fontWithName:@"Menlo-Bold" size:size];
    if (!f) f = [NSFont systemFontOfSize:size];
    if (!f) f = [NSFont fontWithName:@"Helvetica" size:size];
    if (f) [font_cache setObject:f forKey:key_num];
    return f;
}

NSParagraphStyle* shared_paragraph_style(TextAlign align, bool multiline) {
    static NSMutableParagraphStyle* styles[6] = {};
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        NSTextAlignment aligns[3] = {NSTextAlignmentLeft, NSTextAlignmentCenter, NSTextAlignmentRight};
        for (int a = 0; a < 3; ++a) {
            for (int m = 0; m < 2; ++m) {
                NSMutableParagraphStyle* p = [[NSMutableParagraphStyle alloc] init];
                p.alignment = aligns[a];
                p.lineBreakMode = m ? NSLineBreakByWordWrapping : NSLineBreakByTruncatingTail;
                styles[a * 2 + m] = p;
            }
        }
    });
    int ai = (align == TextAlign::Center) ? 1 : ((align == TextAlign::Right) ? 2 : 0);
    return styles[ai * 2 + (multiline ? 1 : 0)];
}

NSDictionary* make_text_attrs(float size, FontWeight weight, bool monospace, piko::Color color, TextAlign align, bool multiline, float alpha_mul) {
    NSColor* col = [NSColor colorWithSRGBRed:color.r green:color.g blue:color.b alpha:(color.a * alpha_mul)];
    return @{
        NSFontAttributeName: make_ns_font(size, weight, monospace),
        NSForegroundColorAttributeName: col,
        NSParagraphStyleAttributeName: shared_paragraph_style(align, multiline),
    };
}

PikoCTLineBox* make_ct_ellipsis(float size, FontWeight weight, bool monospace) {
    static NSCache<NSNumber*, PikoCTLineBox*>* ell_cache = nil;
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        ell_cache = [[NSCache alloc] init];
        ell_cache.countLimit = 48;
    });
    uint64_t qsz = static_cast<uint64_t>(std::max(1L, std::lround(size * 4.0f)));
    uint64_t key = (qsz << 4) | (static_cast<uint64_t>(weight) << 1) | (monospace ? 1ULL : 0ULL);
    NSNumber* kn = @(key);
    PikoCTLineBox* cached = [ell_cache objectForKey:kn];
    if (cached) return cached;

    NSFont* font = make_ns_font(size, weight, monospace);
    NSDictionary* attrs = @{
        (__bridge id)kCTFontAttributeName: font,
        (__bridge id)kCTForegroundColorFromContextAttributeName: @YES,
    };
    CFAttributedStringRef as = CFAttributedStringCreate(
        kCFAllocatorDefault, CFSTR("\u2026"), (__bridge CFDictionaryRef)attrs);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : nullptr;
    if (as) CFRelease(as);
    if (!line) return nil;

    PikoCTLineBox* box = [[PikoCTLineBox alloc] init];
    box.line = line;
    CGFloat asc = 0, desc = 0, lead = 0;
    box.width = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    box.ascent = asc;
    box.descent = desc;
    [ell_cache setObject:box forKey:kn];
    return box;
}

PikoCTLineBox* get_cached_ct_line(NSString* ns, float size, FontWeight weight, bool monospace) {
    static NSCache<NSString*, PikoCTLineBox*>* line_cache = nil;
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        line_cache = [[NSCache alloc] init];
        line_cache.countLimit = 512;
    });
    long qsz = std::lround(size * 4.0f);
    NSString* key = [NSString stringWithFormat:@"%ld|%d|%d|%@", qsz, static_cast<int>(weight), monospace ? 1 : 0, ns];
    PikoCTLineBox* cached = [line_cache objectForKey:key];
    if (cached) return cached;

    NSFont* font = make_ns_font(size, weight, monospace);
    NSDictionary* attrs = @{
        (__bridge id)kCTFontAttributeName: font,
        (__bridge id)kCTForegroundColorFromContextAttributeName: @YES,
    };
    CFAttributedStringRef as = CFAttributedStringCreate(
        kCFAllocatorDefault, (__bridge CFStringRef)ns, (__bridge CFDictionaryRef)attrs);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : nullptr;
    if (as) CFRelease(as);
    if (!line) return nil;

    PikoCTLineBox* box = [[PikoCTLineBox alloc] init];
    box.line = line;
    CGFloat asc = 0, desc = 0, lead = 0;
    box.width = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    box.ascent = asc;
    box.descent = desc;
    [line_cache setObject:box forKey:key];
    return box;
}

PikoCTLineBox* get_cached_truncated_ct_line(
    PikoCTLineBox* raw,
    NSString* ns,
    float max_width,
    float size,
    FontWeight weight,
    bool monospace) {
    if (!raw || !raw.line) return nil;
    if (max_width <= 2.0f || raw.width <= static_cast<double>(max_width) + 0.5) {
        return raw;
    }
    static NSCache<NSString*, PikoCTLineBox*>* trunc_cache = nil;
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        trunc_cache = [[NSCache alloc] init];
        trunc_cache.countLimit = 256;
    });
    long qsz = std::lround(size * 4.0f);
    long qw = std::lround(max_width * 2.0f);
    NSString* key = [NSString stringWithFormat:@"%ld|%ld|%d|%d|%@", qsz, qw, static_cast<int>(weight), monospace ? 1 : 0, ns];
    PikoCTLineBox* cached = [trunc_cache objectForKey:key];
    if (cached) return cached;

    PikoCTLineBox* ell = make_ct_ellipsis(size, weight, monospace);
    CTLineRef tline = (ell && ell.line)
                          ? CTLineCreateTruncatedLine(raw.line, max_width, kCTLineTruncationEnd, ell.line)
                          : nullptr;
    if (!tline) return raw;

    PikoCTLineBox* box = [[PikoCTLineBox alloc] init];
    box.line = tline;
    CGFloat asc = 0, desc = 0, lead = 0;
    box.width = CTLineGetTypographicBounds(tline, &asc, &desc, &lead);
    box.ascent = (asc > 0.1) ? asc : raw.ascent;
    box.descent = (desc > 0.1) ? desc : raw.descent;
    [trunc_cache setObject:box forKey:key];
    return box;
}

} // namespace

CoreGraphicsCanvas::CoreGraphicsCanvas(CGContextRef ctx) : ctx_(ctx) {}

void CoreGraphicsCanvas::save() {
    alpha_stack_.push_back(alpha_);
    CGContextSaveGState(ctx_);
}

void CoreGraphicsCanvas::restore() {
    if (!alpha_stack_.empty()) {
        alpha_ = alpha_stack_.back();
        alpha_stack_.pop_back();
    }
    CGContextRestoreGState(ctx_);
}

void CoreGraphicsCanvas::set_alpha(float alpha) {
    alpha_ = std::max(0.0f, std::min(1.0f, alpha));
}

void CoreGraphicsCanvas::translate(float dx, float dy) {
    CGContextTranslateCTM(ctx_, dx, dy);
}

void CoreGraphicsCanvas::scale(float sx, float sy) {
    CGContextScaleCTM(ctx_, sx, sy);
}

void CoreGraphicsCanvas::clip_rounded_rect(piko::Rect r, float tl, float tr, float br, float bl) {
    CGPathRef p = create_rounded_rect_path(r, tl, tr, br, bl);
    CGContextAddPath(ctx_, p);
    CGContextClip(ctx_);
    CGPathRelease(p);
}

void CoreGraphicsCanvas::fill_rounded_rect(piko::Rect r, float tl, float tr, float br, float bl, piko::Color c) {
    float a = c.a * alpha_;
    if (a <= 0.001f) return;
    CGContextSetRGBFillColor(ctx_, c.r, c.g, c.b, a);
    CGPathRef p = create_rounded_rect_path(r, tl, tr, br, bl);
    CGContextAddPath(ctx_, p);
    CGContextFillPath(ctx_);
    CGPathRelease(p);
}

void CoreGraphicsCanvas::fill_rounded_rect_linear_gradient(
    piko::Rect r, float tl, float tr, float br, float bl,
    piko::Point start_pt, piko::Point end_pt, piko::Color c0, piko::Color c1) {
    float a0 = c0.a * alpha_;
    float a1 = c1.a * alpha_;
    if (a0 <= 0.001f && a1 <= 0.001f) return;
    CGContextSaveGState(ctx_);
    CGPathRef p = create_rounded_rect_path(r, tl, tr, br, bl);
    CGContextAddPath(ctx_, p);
    CGContextClip(ctx_);
    CGPathRelease(p);

    CGColorSpaceRef cs = shared_srgb_colorspace();
    CGFloat comps[8] = {c0.r, c0.g, c0.b, a0, c1.r, c1.g, c1.b, a1};
    CGFloat locs[2] = {0.0, 1.0};
    CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
    CGContextDrawLinearGradient(ctx_, grad, CGPointMake(start_pt.x, start_pt.y),
                                CGPointMake(end_pt.x, end_pt.y),
                                kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(grad);
    CGContextRestoreGState(ctx_);
}

void CoreGraphicsCanvas::fill_radial_glow(piko::Point center, float radius, piko::Color inner, piko::Color outer) {
    float ai = inner.a * alpha_;
    float ao = outer.a * alpha_;
    if (radius <= 0.5f || (ai <= 0.001f && ao <= 0.001f)) return;
    CGColorSpaceRef cs = shared_srgb_colorspace();
    CGFloat comps[8] = {inner.r, inner.g, inner.b, ai, outer.r, outer.g, outer.b, ao};
    CGFloat locs[2] = {0.0, 1.0};
    CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
    CGContextDrawRadialGradient(ctx_, grad, CGPointMake(center.x, center.y), 0.0,
                                CGPointMake(center.x, center.y), radius, 0);
    CGGradientRelease(grad);
}

void CoreGraphicsCanvas::stroke_rounded_rect(piko::Rect r, float tl, float tr, float br, float bl, piko::Color c, float stroke_w) {
    float a = c.a * alpha_;
    if (a <= 0.001f) return;
    CGContextSetRGBStrokeColor(ctx_, c.r, c.g, c.b, a);
    CGContextSetLineWidth(ctx_, stroke_w);
    piko::Rect inset_r = r.inset(stroke_w * 0.5f, stroke_w * 0.5f);
    CGPathRef p = create_rounded_rect_path(inset_r, tl, tr, br, bl);
    CGContextAddPath(ctx_, p);
    CGContextStrokePath(ctx_);
    CGPathRelease(p);
}

void CoreGraphicsCanvas::fill_circle(piko::Point center, float radius, piko::Color c) {
    float a = c.a * alpha_;
    if (a <= 0.001f) return;
    CGContextSetRGBFillColor(ctx_, c.r, c.g, c.b, a);
    CGRect ellipse = CGRectMake(center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
    CGContextFillEllipseInRect(ctx_, ellipse);
}

void CoreGraphicsCanvas::stroke_circle(piko::Point center, float radius, piko::Color c, float stroke_w) {
    float a = c.a * alpha_;
    if (a <= 0.001f) return;
    CGContextSetRGBStrokeColor(ctx_, c.r, c.g, c.b, a);
    CGContextSetLineWidth(ctx_, stroke_w);
    CGRect ellipse = CGRectMake(center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
    CGContextStrokeEllipseInRect(ctx_, ellipse);
}

void CoreGraphicsCanvas::stroke_arc(piko::Point center, float radius, float start_deg, float sweep_deg, piko::Color c, float stroke_w) {
    float a = c.a * alpha_;
    if (a <= 0.001f) return;
    CGContextSetRGBStrokeColor(ctx_, c.r, c.g, c.b, a);
    CGContextSetLineWidth(ctx_, stroke_w);
    CGContextSetLineCap(ctx_, kCGLineCapRound);
    float rad1 = start_deg * 3.14159265f / 180.0f;
    float rad2 = (start_deg + sweep_deg) * 3.14159265f / 180.0f;
    CGContextBeginPath(ctx_);
    CGContextAddArc(ctx_, center.x, center.y, radius, rad1, rad2, sweep_deg < 0 ? 1 : 0);
    CGContextStrokePath(ctx_);
}

void CoreGraphicsCanvas::draw_line(piko::Point a, piko::Point b, piko::Color c, float stroke_w) {
    float ca = c.a * alpha_;
    if (ca <= 0.001f) return;
    CGContextSetRGBStrokeColor(ctx_, c.r, c.g, c.b, ca);
    CGContextSetLineWidth(ctx_, stroke_w);
    CGContextSetLineCap(ctx_, kCGLineCapRound);
    CGContextBeginPath(ctx_);
    CGContextMoveToPoint(ctx_, a.x, a.y);
    CGContextAddLineToPoint(ctx_, b.x, b.y);
    CGContextStrokePath(ctx_);
}

void CoreGraphicsCanvas::fill_heart(piko::Point center, float size, piko::Color c) {
    float ca = c.a * alpha_;
    if (ca <= 0.001f) return;
    float s = size * 0.45f;
    CGContextSetRGBFillColor(ctx_, c.r, c.g, c.b, ca);
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathMoveToPoint(path, nullptr, center.x, center.y + s * 0.85f);
    CGPathAddCurveToPoint(path, nullptr, center.x - s * 1.4f, center.y + s * 0.1f,
                          center.x - s * 0.9f, center.y - s * 0.95f,
                          center.x, center.y - s * 0.35f);
    CGPathAddCurveToPoint(path, nullptr, center.x + s * 0.9f, center.y - s * 0.95f,
                          center.x + s * 1.4f, center.y + s * 0.1f,
                          center.x, center.y + s * 0.85f);
    CGPathCloseSubpath(path);
    CGContextAddPath(ctx_, path);
    CGContextFillPath(ctx_);
    CGPathRelease(path);
}

bool CoreGraphicsCanvas::draw_file_icon(const std::string& path, piko::Rect box, float radius) {
    if (path.empty() || box.w <= 1.0f || box.h <= 1.0f) return false;
    @autoreleasepool {
        NSString* ns = [NSString stringWithUTF8String:path.c_str()];
        if (!ns) return false;

        static NSCache<NSString*, id>* icon_cache = nil;
        static dispatch_once_t once_tok;
        dispatch_once(&once_tok, ^{
            icon_cache = [[NSCache alloc] init];
            icon_cache.countLimit = 64;
        });

        id cached = [icon_cache objectForKey:ns];
        if (cached == (id)[NSNull null]) return false;

        PikoCGImageBox* img_box = [cached isKindOfClass:[PikoCGImageBox class]] ? (PikoCGImageBox*)cached : nil;
        if (!img_box) {
            if (![[NSFileManager defaultManager] fileExistsAtPath:ns]) {
                [icon_cache setObject:[NSNull null] forKey:ns];
                return false;
            }
            NSImage* img = [[NSWorkspace sharedWorkspace] iconForFile:ns];
            if (!img) {
                [icon_cache setObject:[NSNull null] forKey:ns];
                return false;
            }
            const int dim = 64;
            CGContextRef bmp = CGBitmapContextCreate(
                nullptr, dim, dim, 8, dim * 4, shared_srgb_colorspace(),
                kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
            CGImageRef cg = nullptr;
            if (bmp) {
                CGContextClearRect(bmp, CGRectMake(0, 0, dim, dim));
                CGContextSaveGState(bmp);
                CGContextTranslateCTM(bmp, 0, dim);
                CGContextScaleCTM(bmp, 1.0, -1.0);
                NSGraphicsContext* prev = [NSGraphicsContext currentContext];
                NSGraphicsContext* nctx = [NSGraphicsContext graphicsContextWithCGContext:bmp flipped:YES];
                [NSGraphicsContext setCurrentContext:nctx];
                [img drawInRect:NSMakeRect(0, 0, dim, dim)
                       fromRect:NSZeroRect
                      operation:NSCompositingOperationSourceOver
                       fraction:1.0
                 respectFlipped:YES
                          hints:@{NSImageHintInterpolation: @(NSImageInterpolationHigh)}];
                [NSGraphicsContext setCurrentContext:prev];
                CGContextRestoreGState(bmp);
                cg = CGBitmapContextCreateImage(bmp);
                CGContextRelease(bmp);
            }
            if (!cg) return false;
            img_box = [[PikoCGImageBox alloc] init];
            img_box.image = cg;
            [icon_cache setObject:img_box forKey:ns];
        }
        if (!img_box || !img_box.image) return false;

        CGContextSaveGState(ctx_);
        CGPathRef p = create_rounded_rect_path(box, radius, radius, radius, radius);
        CGContextAddPath(ctx_, p);
        CGContextClip(ctx_);
        CGPathRelease(p);
        CGContextSetAlpha(ctx_, alpha_);
        CGContextSetInterpolationQuality(ctx_, kCGInterpolationLow);
        CGContextTranslateCTM(ctx_, box.x, box.y + box.h);
        CGContextScaleCTM(ctx_, 1.0, -1.0);
        CGContextDrawImage(ctx_, CGRectMake(0, 0, box.w, box.h), img_box.image);
        CGContextRestoreGState(ctx_);
        return true;
    }
}

bool CoreGraphicsCanvas::draw_image_data(uint64_t cache_key, const uint8_t* data, size_t len, piko::Rect box, float radius) {
    if (cache_key == 0 || !data || len == 0 || box.w <= 1.0f || box.h <= 1.0f) return false;
    @autoreleasepool {
        static NSCache<NSNumber*, PikoCGImageBox*>* img_cache = nil;
        static dispatch_once_t once_tok;
        dispatch_once(&once_tok, ^{
            img_cache = [[NSCache alloc] init];
            img_cache.countLimit = 24;
        });

        NSNumber* key_num = @(cache_key);
        PikoCGImageBox* img_box = [img_cache objectForKey:key_num];
        if (!img_box) {
            NSData* raw = [NSData dataWithBytesNoCopy:const_cast<uint8_t*>(data) length:len freeWhenDone:NO];
            CGImageSourceRef src = raw ? CGImageSourceCreateWithData((__bridge CFDataRef)raw, nil) : nullptr;
            CGImageRef cg = nullptr;
            if (src) {
                NSDictionary* opts = @{
                    (__bridge id)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
                    (__bridge id)kCGImageSourceCreateThumbnailWithTransform: @YES,
                    (__bridge id)kCGImageSourceShouldCacheImmediately: @YES,
                    (__bridge id)kCGImageSourceThumbnailMaxPixelSize: @(320),
                };
                cg = CGImageSourceCreateThumbnailAtIndex(src, 0, (__bridge CFDictionaryRef)opts);
                if (!cg) cg = CGImageSourceCreateImageAtIndex(src, 0, nil);
                CFRelease(src);
            }
            if (cg && CGImageGetWidth(cg) > 1 && CGImageGetHeight(cg) > 1) {
                img_box = [[PikoCGImageBox alloc] init];
                img_box.image = cg;
                [img_cache setObject:img_box forKey:key_num];
            } else if (cg) {
                CGImageRelease(cg);
            }
        }
        if (!img_box || !img_box.image) return false;

        CGFloat iw = static_cast<CGFloat>(CGImageGetWidth(img_box.image));
        CGFloat ih = static_cast<CGFloat>(CGImageGetHeight(img_box.image));
        if (iw <= 1.0 || ih <= 1.0) return false;

        // Aspect-fill draw rect inside clipped rounded rect
        CGFloat target_aspect = box.w / box.h;
        CGFloat src_aspect = iw / ih;
        CGFloat dw = box.w;
        CGFloat dh = box.h;
        CGFloat dx = 0.0;
        CGFloat dy = 0.0;
        if (src_aspect > target_aspect) {
            dw = box.h * src_aspect;
            dx = (box.w - dw) * 0.5;
        } else if (src_aspect < target_aspect) {
            dh = box.w / src_aspect;
            dy = (box.h - dh) * 0.5;
        }

        CGContextSaveGState(ctx_);
        CGPathRef p = create_rounded_rect_path(box, radius, radius, radius, radius);
        CGContextAddPath(ctx_, p);
        CGContextClip(ctx_);
        CGPathRelease(p);
        CGContextSetAlpha(ctx_, alpha_);
        CGContextSetInterpolationQuality(ctx_, kCGInterpolationMedium);
        CGContextTranslateCTM(ctx_, box.x, box.y + box.h);
        CGContextScaleCTM(ctx_, 1.0, -1.0);
        CGContextDrawImage(ctx_, CGRectMake(dx, dy, dw, dh), img_box.image);
        CGContextRestoreGState(ctx_);
        return true;
    }
}

void CoreGraphicsCanvas::draw_text(
    const std::string& text,
    piko::Rect box,
    float font_size,
    FontWeight weight,
    bool monospace,
    piko::Color color,
    TextAlign align,
    bool multiline) {
    if (text.empty() || box.w <= 1.0f || box.h <= 1.0f || (color.a * alpha_) <= 0.001f) return;
    @autoreleasepool {
        NSString* ns = [NSString stringWithUTF8String:text.c_str()];
        if (!ns) return;

        if (!multiline) {
            PikoCTLineBox* raw = get_cached_ct_line(ns, font_size, weight, monospace);
            PikoCTLineBox* line_box = get_cached_truncated_ct_line(raw, ns, box.w, font_size, weight, monospace);
            if (!line_box || !line_box.line) return;

            CGFloat line_w = line_box.width;
            CGFloat tx = box.x;
            if (align == TextAlign::Center) {
                tx = box.x + (box.w - line_w) * 0.5;
            } else if (align == TextAlign::Right) {
                tx = box.x + box.w - line_w;
            }
            CGFloat total_h = line_box.ascent + line_box.descent;
            CGFloat by = box.y + (box.h - total_h) * 0.5 + line_box.ascent;

            CGContextSaveGState(ctx_);
            CGContextSetRGBFillColor(ctx_, color.r, color.g, color.b, color.a * alpha_);
            CGContextSetTextDrawingMode(ctx_, kCGTextFill);
            CGContextSetTextMatrix(ctx_, CGAffineTransformMakeScale(1.0, -1.0));
            CGContextSetTextPosition(ctx_, tx, by);
            CTLineDraw(line_box.line, ctx_);
            CGContextRestoreGState(ctx_);
            return;
        }

        NSDictionary* attrs = make_text_attrs(font_size, weight, monospace, color, align, true, alpha_);
        NSAttributedString* attr_str = [[NSAttributedString alloc] initWithString:ns attributes:attrs];
        NSStringDrawingOptions opts = NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingTruncatesLastVisibleLine;
        CGRect rect = CGRectMake(box.x, box.y, box.w, box.h);
        [attr_str drawWithRect:rect options:opts context:nil];
    }
}

float CoreGraphicsCanvas::measure_text_width(
    const std::string& text,
    float font_size,
    FontWeight weight,
    bool monospace) {
    if (text.empty()) return 0.0f;
    @autoreleasepool {
        NSString* ns = [NSString stringWithUTF8String:text.c_str()];
        if (!ns) return 0.0f;
        PikoCTLineBox* box = get_cached_ct_line(ns, font_size, weight, monospace);
        return box ? static_cast<float>(box.width) : 0.0f;
    }
}

float CoreGraphicsCanvas::measure_text_height(
    const std::string& text,
    float max_width,
    float font_size,
    FontWeight weight,
    bool monospace) {
    if (text.empty() || max_width <= 1.0f) return font_size * 1.28f;
    @autoreleasepool {
        NSString* ns = [NSString stringWithUTF8String:text.c_str()];
        if (!ns) return font_size * 1.28f;

        static NSCache<NSString*, NSNumber*>* h_cache = nil;
        static dispatch_once_t once_tok;
        dispatch_once(&once_tok, ^{
            h_cache = [[NSCache alloc] init];
            h_cache.countLimit = 256;
        });
        long qw = std::lround(max_width * 2.0f);
        long qsz = std::lround(font_size * 4.0f);
        NSString* key = [NSString stringWithFormat:@"%ld|%ld|%d|%d|%@", qw, qsz, static_cast<int>(weight), monospace ? 1 : 0, ns];
        NSNumber* cached = [h_cache objectForKey:key];
        if (cached) return cached.floatValue;

        NSDictionary* attrs = make_text_attrs(font_size, weight, monospace, piko::Color{1, 1, 1, 1}, TextAlign::Left, true, 1.0f);
        NSAttributedString* attr_str = [[NSAttributedString alloc] initWithString:ns attributes:attrs];
        CGRect br = [attr_str boundingRectWithSize:CGSizeMake(max_width, 100000.0)
                                           options:NSStringDrawingUsesLineFragmentOrigin
                                           context:nil];
        float h = std::max(font_size * 1.25f, std::ceil(static_cast<float>(br.size.height)));
        [h_cache setObject:@(h) forKey:key];
        return h;
    }
}

} // namespace piko

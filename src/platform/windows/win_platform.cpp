#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <commdlg.h>
#include <d2d1.h>
#include <dwrite.h>
#include <mmsystem.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <winhttp.h>

#include "../../core/app.hpp"
#include "../../core/base64.hpp"
#include "../../core/canvas.hpp"
#include "../../core/config.hpp"
#include "../../core/ipc.hpp"
#include "../../core/json.hpp"
#include "../../core/platform.hpp"
#include "../../core/sound_gen.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace piko {

namespace {

constexpr UINT WM_PIKO_WAKE = WM_APP + 101;
constexpr UINT WM_PIKO_TRAY = WM_APP + 102;
constexpr UINT WM_PIKO_TOGGLE = WM_APP + 103;
constexpr UINT WM_PIKO_BOUNDS = WM_APP + 105;
constexpr UINT WM_PIKO_REDRAW = WM_APP + 106;
constexpr UINT WM_PIKO_ANIM = WM_APP + 107;
constexpr UINT WM_PIKO_TEXT_FOCUS = WM_APP + 108;
constexpr UINT WM_PIKO_NOTIFY = WM_APP + 109;
constexpr UINT_PTR kAnimTimerId = 1;
constexpr UINT_PTR kSecondTimerId = 2;

enum TrayCmd {
    ID_TRAY_TOGGLE = 1001,
    ID_TRAY_SETTINGS = 1003,
    ID_TRAY_HIDE = 1004,
    ID_TRAY_QUIT = 1005
};

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::string encode_ps_utf16le_b64(const std::wstring& script) {
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(script.data());
    size_t len = script.size() * sizeof(wchar_t);
    return base64_encode(ptr, len);
}

template <typename T>
void safe_release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

bool run_hidden_process(
    const std::wstring& exe_path,
    const std::wstring& cmd_line,
    const std::string& stdin_data,
    DWORD timeout_ms,
    std::string& out_stdout,
    DWORD& out_exit_code) {
    out_stdout.clear();
    out_exit_code = 1;

    SECURITY_ATTRIBUTES sa {sizeof(sa), nullptr, TRUE};
    HANDLE out_read = nullptr, out_write = nullptr;
    HANDLE in_read = nullptr, in_write = nullptr;
    if (!CreatePipe(&out_read, &out_write, &sa, 0)) return false;
    SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);

    if (!CreatePipe(&in_read, &in_write, &sa, 0)) {
        CloseHandle(out_read);
        CloseHandle(out_write);
        return false;
    }
    SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = out_write;
    si.hStdError = out_write;
    si.hStdInput = in_read;

    std::wstring mutable_cmd = cmd_line;
    PROCESS_INFORMATION pi {};
    BOOL ok = CreateProcessW(
        exe_path.empty() ? nullptr : exe_path.c_str(),
        &mutable_cmd[0],
        nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW,
        nullptr, nullptr,
        &si, &pi);

    CloseHandle(out_write);
    CloseHandle(in_read);

    if (!ok) {
        CloseHandle(out_read);
        CloseHandle(in_write);
        return false;
    }

    if (!stdin_data.empty()) {
        size_t off = 0;
        while (off < stdin_data.size()) {
            DWORD written = 0;
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(stdin_data.size() - off, 16384));
            if (!WriteFile(in_write, stdin_data.data() + off, chunk, &written, nullptr) || written == 0) break;
            off += written;
        }
    }
    CloseHandle(in_write);

    std::thread reader([out_read, &out_stdout]() {
        char buf[4096];
        DWORD rd = 0;
        while (ReadFile(out_read, buf, sizeof(buf), &rd, nullptr) && rd > 0) {
            out_stdout.append(buf, rd);
            if (out_stdout.size() > 256 * 1024) break;
        }
    });

    DWORD w = WaitForSingleObject(pi.hProcess, timeout_ms);
    if (w == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
    }
    GetExitCodeProcess(pi.hProcess, &out_exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    reader.join();
    CloseHandle(out_read);
    return (w == WAIT_OBJECT_0);
}

std::vector<std::string> split_tab_cols(const std::string& s) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (true) {
        size_t t = s.find('\t', pos);
        if (t == std::string::npos) {
            out.push_back(sanitize_single_line(s.substr(pos), false));
            break;
        }
        out.push_back(sanitize_single_line(s.substr(pos, t - pos), false));
        pos = t + 1;
    }
    return out;
}

class D2DCanvas final : public Canvas {
public:
    D2DCanvas(
        ID2D1Factory* d2d_factory,
        ID2D1DCRenderTarget* rt,
        IDWriteFactory* dw_factory,
        std::unordered_map<std::string, ID2D1Bitmap*>* icon_cache,
        std::unordered_map<uint64_t, ID2D1Bitmap*>* image_cache,
        std::unordered_map<uint64_t, IDWriteTextFormat*>* fmt_cache)
        : d2d_(d2d_factory),
          rt_(rt),
          dw_(dw_factory),
          icon_cache_(icon_cache),
          image_cache_(image_cache),
          fmt_cache_(fmt_cache) {
        rt_->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush_);
        IDWriteTextFormat* base_fmt = get_cached_format(12.0f, FontWeight::Regular, false, TextAlign::Left, false);
        if (base_fmt) {
            dw_->CreateEllipsisTrimmingSign(base_fmt, &ellipsis_sign_);
        }
    }

    ~D2DCanvas() override {
        safe_release(ellipsis_sign_);
        safe_release(brush_);
    }

    void save() override {
        D2D1_MATRIX_3X2_F xf {};
        rt_->GetTransform(&xf);
        xf_stack_.push_back(xf);
        clip_stack_.push_back(false);
        alpha_stack_.push_back(alpha_);
    }

    void restore() override {
        if (!alpha_stack_.empty()) {
            alpha_ = alpha_stack_.back();
            alpha_stack_.pop_back();
        }
        if (!clip_stack_.empty()) {
            if (clip_stack_.back()) {
                rt_->PopLayer();
            }
            clip_stack_.pop_back();
        }
        if (!xf_stack_.empty()) {
            rt_->SetTransform(xf_stack_.back());
            xf_stack_.pop_back();
        }
    }

    void set_alpha(float alpha) override {
        alpha_ = std::max(0.0f, std::min(1.0f, alpha));
    }

    void translate(float dx, float dy) override {
        D2D1_MATRIX_3X2_F cur {};
        rt_->GetTransform(&cur);
        D2D1_MATRIX_3X2_F tr = D2D1::Matrix3x2F::Translation(dx, dy);
        rt_->SetTransform(tr * cur);
    }

    void scale(float sx, float sy) override {
        D2D1_MATRIX_3X2_F cur {};
        rt_->GetTransform(&cur);
        D2D1_MATRIX_3X2_F sc = D2D1::Matrix3x2F::Scale(sx, sy);
        rt_->SetTransform(sc * cur);
    }

    void clip_rounded_rect(Rect r, float tl, float tr, float br, float bl) override {
        ID2D1PathGeometry* geom = make_rounded_geom(r, tl, tr, br, bl);
        if (!geom) return;
        ID2D1Layer* layer = nullptr;
        if (SUCCEEDED(rt_->CreateLayer(&layer)) && layer) {
            D2D1_LAYER_PARAMETERS params = D2D1::LayerParameters(
                D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h),
                geom,
                D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            rt_->PushLayer(params, layer);
            layer->Release();
            if (!clip_stack_.empty()) {
                clip_stack_.back() = true;
            }
        }
        geom->Release();
    }

    void fill_rounded_rect(Rect r, float tl, float tr, float br, float bl, Color c) override {
        if (!brush_) return;
        brush_->SetColor(to_d2d(c));
        if (std::fabs(tl - tr) < 0.1f && std::fabs(tl - br) < 0.1f && std::fabs(tl - bl) < 0.1f) {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h), tl, tl);
            rt_->FillRoundedRectangle(rr, brush_);
            return;
        }
        if (ID2D1PathGeometry* g = make_rounded_geom(r, tl, tr, br, bl)) {
            rt_->FillGeometry(g, brush_);
            g->Release();
        }
    }

    void fill_rounded_rect_linear_gradient(
        Rect r, float tl, float tr, float br, float bl,
        Point start_pt, Point end_pt, Color c0, Color c1) override {
        D2D1_GRADIENT_STOP stops[2] = {
            {0.0f, to_d2d(c0)},
            {1.0f, to_d2d(c1)},
        };
        ID2D1GradientStopCollection* col = nullptr;
        if (FAILED(rt_->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &col)) || !col) {
            fill_rounded_rect(r, tl, tr, br, bl, c0);
            return;
        }
        ID2D1LinearGradientBrush* lgb = nullptr;
        if (SUCCEEDED(rt_->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(
                    D2D1::Point2F(start_pt.x, start_pt.y),
                    D2D1::Point2F(end_pt.x, end_pt.y)),
                col, &lgb)) && lgb) {
            if (std::fabs(tl - tr) < 0.1f && std::fabs(tl - br) < 0.1f && std::fabs(tl - bl) < 0.1f) {
                D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h), tl, tl);
                rt_->FillRoundedRectangle(rr, lgb);
            } else if (ID2D1PathGeometry* g = make_rounded_geom(r, tl, tr, br, bl)) {
                rt_->FillGeometry(g, lgb);
                g->Release();
            }
            lgb->Release();
        }
        col->Release();
    }

    void fill_radial_glow(Point center, float radius, Color inner, Color outer) override {
        if (radius <= 0.5f) return;
        D2D1_GRADIENT_STOP stops[2] = {
            {0.0f, to_d2d(inner)},
            {1.0f, to_d2d(outer)},
        };
        ID2D1GradientStopCollection* col = nullptr;
        if (FAILED(rt_->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &col)) || !col) {
            return;
        }
        ID2D1RadialGradientBrush* rgb = nullptr;
        if (SUCCEEDED(rt_->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(
                    D2D1::Point2F(center.x, center.y),
                    D2D1::Point2F(0.0f, 0.0f),
                    radius, radius),
                col, &rgb)) && rgb) {
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y), radius, radius), rgb);
            rgb->Release();
        }
        col->Release();
    }

    void stroke_rounded_rect(Rect r, float tl, float tr, float br, float bl, Color c, float stroke_w) override {
        if (!brush_) return;
        brush_->SetColor(to_d2d(c));
        Rect ir = r.inset(stroke_w * 0.5f, stroke_w * 0.5f);
        if (std::fabs(tl - tr) < 0.1f && std::fabs(tl - br) < 0.1f && std::fabs(tl - bl) < 0.1f) {
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(ir.x, ir.y, ir.x + ir.w, ir.y + ir.h), tl, tl);
            rt_->DrawRoundedRectangle(rr, brush_, stroke_w);
            return;
        }
        if (ID2D1PathGeometry* g = make_rounded_geom(ir, tl, tr, br, bl)) {
            rt_->DrawGeometry(g, brush_, stroke_w);
            g->Release();
        }
    }

    void fill_circle(Point center, float radius, Color c) override {
        if (!brush_) return;
        brush_->SetColor(to_d2d(c));
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y), radius, radius), brush_);
    }

    void stroke_circle(Point center, float radius, Color c, float stroke_w) override {
        if (!brush_) return;
        brush_->SetColor(to_d2d(c));
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y), radius, radius), brush_, stroke_w);
    }

    void stroke_arc(Point center, float radius, float start_deg, float sweep_deg, Color c, float stroke_w) override {
        if (!brush_ || std::fabs(sweep_deg) < 0.5f) return;
        if (std::fabs(sweep_deg) >= 359.5f) {
            stroke_circle(center, radius, c, stroke_w);
            return;
        }
        float rad1 = start_deg * 3.14159265f / 180.0f;
        float rad2 = (start_deg + sweep_deg) * 3.14159265f / 180.0f;
        D2D1_POINT_2F p1 = D2D1::Point2F(center.x + std::cos(rad1) * radius, center.y + std::sin(rad1) * radius);
        D2D1_POINT_2F p2 = D2D1::Point2F(center.x + std::cos(rad2) * radius, center.y + std::sin(rad2) * radius);

        ID2D1PathGeometry* geom = nullptr;
        if (FAILED(d2d_->CreatePathGeometry(&geom)) || !geom) return;
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geom->Open(&sink)) && sink) {
            sink->BeginFigure(p1, D2D1_FIGURE_BEGIN_HOLLOW);
            D2D1_ARC_SEGMENT seg {};
            seg.point = p2;
            seg.size = D2D1::SizeF(radius, radius);
            seg.rotationAngle = 0.0f;
            seg.sweepDirection = (sweep_deg >= 0.0f) ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
            seg.arcSize = (std::fabs(sweep_deg) > 180.0f) ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
            sink->AddArc(seg);
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            sink->Release();
        }
        brush_->SetColor(to_d2d(c));
        rt_->DrawGeometry(geom, brush_, stroke_w);
        geom->Release();
    }

    void draw_line(Point a, Point b, Color c, float stroke_w) override {
        if (!brush_) return;
        brush_->SetColor(to_d2d(c));
        rt_->DrawLine(D2D1::Point2F(a.x, a.y), D2D1::Point2F(b.x, b.y), brush_, stroke_w);
    }

    void fill_heart(Point center, float size, Color c) override {
        if (!brush_) return;
        float s = size * 0.45f;
        ID2D1PathGeometry* geom = nullptr;
        if (FAILED(d2d_->CreatePathGeometry(&geom)) || !geom) return;
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geom->Open(&sink)) && sink) {
            sink->BeginFigure(D2D1::Point2F(center.x, center.y + s * 0.85f), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(center.x - s * 1.4f, center.y + s * 0.1f),
                D2D1::Point2F(center.x - s * 0.9f, center.y - s * 0.95f),
                D2D1::Point2F(center.x, center.y - s * 0.35f)));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(center.x + s * 0.9f, center.y - s * 0.95f),
                D2D1::Point2F(center.x + s * 1.4f, center.y + s * 0.1f),
                D2D1::Point2F(center.x, center.y + s * 0.85f)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
        brush_->SetColor(to_d2d(c));
        rt_->FillGeometry(geom, brush_);
        geom->Release();
    }

    bool draw_file_icon(const std::string& path, Rect box, float radius) override {
        if (path.empty() || !icon_cache_ || box.w <= 1.0f || box.h <= 1.0f) return false;
        ID2D1Bitmap* bmp = nullptr;
        auto it = icon_cache_->find(path);
        if (it != icon_cache_->end()) {
            bmp = it->second;
        } else {
            std::wstring wp = utf8_to_wide(path);
            if (GetFileAttributesW(wp.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
            SHFILEINFOW sfi {};
            if (!SHGetFileInfoW(wp.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) || !sfi.hIcon) {
                return false;
            }
            IWICImagingFactory* wic = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(&wic))) && wic) {
                IWICBitmap* wbmp = nullptr;
                IWICFormatConverter* conv = nullptr;
                if (SUCCEEDED(wic->CreateBitmapFromHICON(sfi.hIcon, &wbmp)) &&
                    SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                    SUCCEEDED(conv->Initialize(wbmp, GUID_WICPixelFormat32bppPBGRA,
                                               WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                    rt_->CreateBitmapFromWicBitmap(conv, nullptr, &bmp);
                }
                safe_release(conv);
                safe_release(wbmp);
                safe_release(wic);
            }
            DestroyIcon(sfi.hIcon);
            if (!bmp) return false;
            if (icon_cache_->size() >= 48) {
                auto first = icon_cache_->begin();
                if (first->second) first->second->Release();
                icon_cache_->erase(first);
            }
            (*icon_cache_)[path] = bmp;
        }
        if (!bmp) return false;
        save();
        clip_rounded_rect(box, radius, radius, radius, radius);
        rt_->DrawBitmap(bmp, D2D1::RectF(box.x, box.y, box.x + box.w, box.y + box.h), alpha_);
        restore();
        return true;
    }

    bool draw_image_data(uint64_t cache_key, const uint8_t* data, size_t len, Rect box, float radius) override {
        if (cache_key == 0 || !data || len == 0 || !image_cache_ || box.w <= 1.0f || box.h <= 1.0f) return false;
        ID2D1Bitmap* bmp = nullptr;
        auto it = image_cache_->find(cache_key);
        if (it != image_cache_->end()) {
            bmp = it->second;
        } else {
            IWICImagingFactory* wic = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(&wic))) && wic) {
                IWICStream* stream = nullptr;
                IWICBitmapDecoder* dec = nullptr;
                IWICBitmapFrameDecode* frame = nullptr;
                IWICFormatConverter* conv = nullptr;
                if (SUCCEEDED(wic->CreateStream(&stream)) &&
                    SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(reinterpret_cast<const BYTE*>(data)),
                                                           static_cast<DWORD>(len))) &&
                    SUCCEEDED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &dec)) &&
                    SUCCEEDED(dec->GetFrame(0, &frame)) &&
                    SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                    SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                               WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                    rt_->CreateBitmapFromWicBitmap(conv, nullptr, &bmp);
                }
                safe_release(conv);
                safe_release(frame);
                safe_release(dec);
                safe_release(stream);
                safe_release(wic);
            }
            if (!bmp) return false;
            if (image_cache_->size() >= 16) {
                auto first = image_cache_->begin();
                if (first->second) first->second->Release();
                image_cache_->erase(first);
            }
            (*image_cache_)[cache_key] = bmp;
        }
        if (!bmp) return false;
        D2D1_SIZE_F sz = bmp->GetSize();
        if (sz.width <= 1.0f || sz.height <= 1.0f) return false;
        float target_aspect = box.w / box.h;
        float src_aspect = sz.width / sz.height;
        D2D1_RECT_F src = D2D1::RectF(0.0f, 0.0f, sz.width, sz.height);
        if (src_aspect > target_aspect) {
            float nw = sz.height * target_aspect;
            src.left = (sz.width - nw) * 0.5f;
            src.right = src.left + nw;
        } else if (src_aspect < target_aspect) {
            float nh = sz.width / target_aspect;
            src.top = (sz.height - nh) * 0.5f;
            src.bottom = src.top + nh;
        }
        save();
        clip_rounded_rect(box, radius, radius, radius, radius);
        rt_->DrawBitmap(bmp, D2D1::RectF(box.x, box.y, box.x + box.w, box.y + box.h),
                        alpha_, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
        restore();
        return true;
    }

    void draw_text(
        const std::string& text,
        Rect box,
        float font_size,
        FontWeight weight,
        bool monospace,
        Color color,
        TextAlign align,
        bool multiline) override {
        if (text.empty() || !brush_ || box.w <= 1.0f || box.h <= 1.0f || (color.a * alpha_) <= 0.001f) return;
        std::wstring wtext = utf8_to_wide(text);
        if (wtext.empty()) return;

        IDWriteTextFormat* fmt = get_cached_format(font_size, weight, monospace, align, multiline);
        if (!fmt) return;

        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(dw_->CreateTextLayout(wtext.c_str(), static_cast<UINT32>(wtext.size()),
                                            fmt, box.w, box.h, &layout)) && layout) {
            if (!multiline && ellipsis_sign_) {
                DWRITE_TRIMMING trim {};
                trim.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
                layout->SetTrimming(&trim, ellipsis_sign_);
            }
            brush_->SetColor(to_d2d(color));
            rt_->DrawTextLayout(D2D1::Point2F(box.x, box.y), layout, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
            layout->Release();
        }
    }

    float measure_text_width(
        const std::string& text,
        float font_size,
        FontWeight weight,
        bool monospace) override {
        if (text.empty()) return 0.0f;
        std::wstring wtext = utf8_to_wide(text);
        if (wtext.empty()) return 0.0f;
        IDWriteTextFormat* fmt = get_cached_format(font_size, weight, monospace, TextAlign::Left, false);
        if (!fmt) return 0.0f;
        float width = 0.0f;
        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(dw_->CreateTextLayout(wtext.c_str(), static_cast<UINT32>(wtext.size()),
                                            fmt, 4000.0f, 200.0f, &layout)) && layout) {
            DWRITE_TEXT_METRICS metrics {};
            if (SUCCEEDED(layout->GetMetrics(&metrics))) {
                width = metrics.widthIncludingTrailingWhitespace;
            }
            layout->Release();
        }
        return width;
    }

    float measure_text_height(
        const std::string& text,
        float max_width,
        float font_size,
        FontWeight weight,
        bool monospace) override {
        if (text.empty() || max_width <= 1.0f) return font_size * 1.28f;
        std::wstring wtext = utf8_to_wide(text);
        if (wtext.empty()) return font_size * 1.28f;
        IDWriteTextFormat* fmt = get_cached_format(font_size, weight, monospace, TextAlign::Left, true);
        if (!fmt) return font_size * 1.28f;
        float height = font_size * 1.28f;
        IDWriteTextLayout* layout = nullptr;
        if (SUCCEEDED(dw_->CreateTextLayout(wtext.c_str(), static_cast<UINT32>(wtext.size()),
                                            fmt, max_width, 100000.0f, &layout)) && layout) {
            DWRITE_TEXT_METRICS metrics {};
            if (SUCCEEDED(layout->GetMetrics(&metrics))) {
                height = std::max(font_size * 1.25f, std::ceil(metrics.height));
            }
            layout->Release();
        }
        return height;
    }

private:
    D2D1_COLOR_F to_d2d(Color c) const {
        return D2D1::ColorF(c.r, c.g, c.b, c.a * alpha_);
    }

    IDWriteTextFormat* get_cached_format(float size, FontWeight weight, bool monospace, TextAlign align, bool multiline) {
        uint64_t qsz = static_cast<uint64_t>(std::max(1L, std::lround(size * 4.0f)));
        uint64_t key = (qsz << 8) |
                       (static_cast<uint64_t>(weight) << 4) |
                       (static_cast<uint64_t>(align) << 2) |
                       (monospace ? 2ULL : 0ULL) |
                       (multiline ? 1ULL : 0ULL);
        if (fmt_cache_) {
            auto it = fmt_cache_->find(key);
            if (it != fmt_cache_->end()) return it->second;
        }
        IDWriteTextFormat* fmt = create_format(size, weight, monospace, align, multiline);
        if (fmt && fmt_cache_) {
            (*fmt_cache_)[key] = fmt;
        }
        return fmt;
    }

    IDWriteTextFormat* create_format(float size, FontWeight weight, bool monospace, TextAlign align, bool multiline) {
        DWRITE_FONT_WEIGHT dw_w = DWRITE_FONT_WEIGHT_REGULAR;
        switch (weight) {
            case FontWeight::Regular: dw_w = DWRITE_FONT_WEIGHT_REGULAR; break;
            case FontWeight::Medium: dw_w = DWRITE_FONT_WEIGHT_MEDIUM; break;
            case FontWeight::SemiBold: dw_w = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
            case FontWeight::Bold: dw_w = DWRITE_FONT_WEIGHT_BOLD; break;
        }
        IDWriteTextFormat* fmt = nullptr;
        const wchar_t* family = monospace ? L"Cascadia Mono" : L"Segoe UI";
        if (FAILED(dw_->CreateTextFormat(family, nullptr, dw_w, DWRITE_FONT_STYLE_NORMAL,
                                         DWRITE_FONT_STRETCH_NORMAL, size, L"", &fmt)) || !fmt) {
            return nullptr;
        }
        if (align == TextAlign::Center) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        else if (align == TextAlign::Right) fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        else fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

        fmt->SetWordWrapping(multiline ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        return fmt;
    }

    ID2D1PathGeometry* make_rounded_geom(Rect r, float tl, float tr, float br, float bl) {
        float max_r = std::min(r.w, r.h) * 0.5f;
        tl = std::min(tl, max_r);
        tr = std::min(tr, max_r);
        br = std::min(br, max_r);
        bl = std::min(bl, max_r);

        ID2D1PathGeometry* geom = nullptr;
        if (FAILED(d2d_->CreatePathGeometry(&geom)) || !geom) return nullptr;
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geom->Open(&sink)) && sink) {
            float x = r.x, y = r.y, w = r.w, h = r.h;
            sink->BeginFigure(D2D1::Point2F(x + tl, y), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(x + w - tr, y));
            if (tr > 0.01f) {
                sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(x + w, y + tr), D2D1::SizeF(tr, tr),
                                              0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            }
            sink->AddLine(D2D1::Point2F(x + w, y + h - br));
            if (br > 0.01f) {
                sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(x + w - br, y + h), D2D1::SizeF(br, br),
                                              0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            }
            sink->AddLine(D2D1::Point2F(x + bl, y + h));
            if (bl > 0.01f) {
                sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(x, y + h - bl), D2D1::SizeF(bl, bl),
                                              0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            }
            sink->AddLine(D2D1::Point2F(x, y + tl));
            if (tl > 0.01f) {
                sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(x + tl, y), D2D1::SizeF(tl, tl),
                                              0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            }
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
        }
        return geom;
    }

    ID2D1Factory* d2d_ = nullptr;
    ID2D1DCRenderTarget* rt_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;
    IDWriteInlineObject* ellipsis_sign_ = nullptr;
    std::unordered_map<std::string, ID2D1Bitmap*>* icon_cache_ = nullptr;
    std::unordered_map<uint64_t, ID2D1Bitmap*>* image_cache_ = nullptr;
    std::unordered_map<uint64_t, IDWriteTextFormat*>* fmt_cache_ = nullptr;
    float alpha_ = 1.0f;
    std::vector<D2D1_MATRIX_3X2_F> xf_stack_;
    std::vector<bool> clip_stack_;
    std::vector<float> alpha_stack_;
};

class PikoDropTarget final : public IDropTarget {
public:
    explicit PikoDropTarget(AppController* ctrl) : ctrl_(ctrl), ref_count_(1) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget) {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return InterlockedIncrement(&ref_count_);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&ref_count_);
        if (c == 0) delete this;
        return c;
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override {
        int count = count_hdrop_files(pDataObj);
        if (count > 0 && ctrl_) {
            ctrl_->on_file_drag_enter(count);
            if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        } else if (pdwEffect) {
            *pdwEffect = DROPEFFECT_NONE;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (ctrl_) ctrl_->on_file_drag_leave();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override {
        std::vector<std::string> paths = extract_hdrop_files(pDataObj);
        if (!paths.empty() && ctrl_) {
            ctrl_->on_files_dropped(paths);
            if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        } else {
            if (ctrl_) ctrl_->on_file_drag_leave();
            if (pdwEffect) *pdwEffect = DROPEFFECT_NONE;
        }
        return S_OK;
    }

private:
    int count_hdrop_files(IDataObject* pDataObj) {
        if (!pDataObj) return 0;
        FORMATETC fmt {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM stg {};
        if (FAILED(pDataObj->GetData(&fmt, &stg))) return 0;
        int cnt = 0;
        if (stg.hGlobal) {
            HDROP hdrop = static_cast<HDROP>(GlobalLock(stg.hGlobal));
            if (hdrop) {
                cnt = static_cast<int>(DragQueryFileW(hdrop, 0xFFFFFFFF, nullptr, 0));
                GlobalUnlock(stg.hGlobal);
            }
        }
        ReleaseStgMedium(&stg);
        return cnt;
    }

    std::vector<std::string> extract_hdrop_files(IDataObject* pDataObj) {
        std::vector<std::string> out;
        if (!pDataObj) return out;
        FORMATETC fmt {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM stg {};
        if (FAILED(pDataObj->GetData(&fmt, &stg))) return out;
        if (stg.hGlobal) {
            HDROP hdrop = static_cast<HDROP>(GlobalLock(stg.hGlobal));
            if (hdrop) {
                UINT cnt = DragQueryFileW(hdrop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < cnt; ++i) {
                    UINT len = DragQueryFileW(hdrop, i, nullptr, 0);
                    std::wstring w(len + 1, L'\0');
                    if (DragQueryFileW(hdrop, i, &w[0], len + 1) > 0) {
                        w.resize(len);
                        out.push_back(wide_to_utf8(w));
                    }
                }
                GlobalUnlock(stg.hGlobal);
            }
        }
        ReleaseStgMedium(&stg);
        return out;
    }

    AppController* ctrl_ = nullptr;
    LONG ref_count_ = 1;
};

bool encode_hbitmap_to_png(HBITMAP bmp, int w, int h, std::vector<uint8_t>& out_png) {
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&wic))) || !wic) {
        return false;
    }
    IWICBitmap* wic_bmp = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    IStream* mem_stream = nullptr;
    bool ok = false;

    if (SUCCEEDED(wic->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &wic_bmp)) &&
        SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &mem_stream)) &&
        SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(mem_stream, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h)))) {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
        frame->SetPixelFormat(&fmt);
        if (SUCCEEDED(frame->WriteSource(wic_bmp, nullptr)) &&
            SUCCEEDED(frame->Commit()) &&
            SUCCEEDED(encoder->Commit())) {
            HGLOBAL hg = nullptr;
            if (SUCCEEDED(GetHGlobalFromStream(mem_stream, &hg)) && hg) {
                SIZE_T sz = GlobalSize(hg);
                void* ptr = GlobalLock(hg);
                if (ptr && sz > 0) {
                    const uint8_t* bytes = static_cast<const uint8_t*>(ptr);
                    out_png.assign(bytes, bytes + sz);
                    ok = true;
                    GlobalUnlock(hg);
                }
            }
        }
    }

    safe_release(frame);
    safe_release(encoder);
    safe_release(mem_stream);
    safe_release(stream);
    safe_release(wic_bmp);
    safe_release(wic);
    return ok;
}

class WinPlatform final : public Platform {
public:
    WinPlatform() {
        cfg_dir_ = default_config_dir();
        home_dir_ = default_home_dir();
        ensure_dir_exists(cfg_dir_);

        wchar_t buf[MAX_PATH] {};
        DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        if (len > 0) {
            exe_path_ = wide_to_utf8(std::wstring(buf, len));
        }

        for (int k = static_cast<int>(SoundKind::Done); k <= static_cast<int>(SoundKind::Dizzy); ++k) {
            sounds_[k] = generate_sound_wav(static_cast<SoundKind>(k));
        }
    }

    ~WinPlatform() override {
        if (anim_active_) {
            timeEndPeriod(1);
            anim_active_ = false;
        }
        cleanup_render_resources();
    }

    bool init_graphics_and_window(HINSTANCE hinst, AppController* ctrl) {
        ctrl_ = ctrl;
        ui_thread_id_ = GetCurrentThreadId();
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_factory_);
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(&dw_factory_));
        if (!d2d_factory_ || !dw_factory_) return false;

        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            0, 0, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
        d2d_factory_->CreateDCRenderTarget(&props, &dc_rt_);
        if (!dc_rt_) return false;

        WNDCLASSEXW wc {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WinPlatform::wnd_proc;
        wc.hInstance = hinst;
        wc.lpszClassName = L"PikoIslandWindowClass";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        RegisterClassExW(&wc);

        hwnd_ = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            wc.lpszClassName,
            L"Piko Island",
            WS_POPUP,
            0, 0, 260, 80,
            nullptr, nullptr, hinst, this);
        if (!hwnd_) return false;

        drop_target_ = new PikoDropTarget(ctrl_);
        RegisterDragDrop(hwnd_, drop_target_);

        tray_icon_ = create_piko_tray_icon();
        NOTIFYICONDATAW nid {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_PIKO_TRAY;
        nid.hIcon = tray_icon_ ? tray_icon_ : LoadIconW(nullptr, IDI_APPLICATION);
        lstrcpynW(nid.szTip, L"Piko Island", 128);
        Shell_NotifyIconW(NIM_ADD, &nid);
        tray_added_ = true;

        register_hotkeys();
        SetTimer(hwnd_, kSecondTimerId, 1000, nullptr);
        return true;
    }

    void register_hotkeys() {
        if (!hwnd_) return;
        struct Hk { HotkeyId id; UINT vk; };
        const Hk defs[5] = {
            {HotkeyId::ToggleExpand, VK_SPACE},
            {HotkeyId::ToggleTimer, 'T'},
            {HotkeyId::ToggleStopwatch, 'S'},
            {HotkeyId::AskScreen, 'A'},
            {HotkeyId::ToggleHide, 'I'},
        };
        for (const auto& d : defs) {
            BOOL ok = RegisterHotKey(hwnd_, static_cast<int>(d.id), MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, d.vk);
            hotkey_ok_[static_cast<int>(d.id)] = (ok != FALSE);
        }
    }

    void unregister_hotkeys() {
        if (!hwnd_) return;
        for (int i = 1; i <= 5; ++i) {
            UnregisterHotKey(hwnd_, i);
        }
    }

    void wake_ui() override {
        if (hwnd_) PostMessageW(hwnd_, WM_PIKO_WAKE, 0, 0);
    }

    void set_animating(bool animating) override {
        if (!hwnd_) return;
        if (GetCurrentThreadId() != ui_thread_id_) {
            PostMessageW(hwnd_, WM_PIKO_ANIM, animating ? 1 : 0, 0);
            return;
        }
        if (animating && !anim_active_) {
            anim_active_ = true;
            timeBeginPeriod(1);
            if (qpc_freq_.QuadPart == 0) QueryPerformanceFrequency(&qpc_freq_);
            QueryPerformanceCounter(&last_qpc_);
            SetTimer(hwnd_, kAnimTimerId, 8, nullptr);
        } else if (!animating && anim_active_) {
            anim_active_ = false;
            KillTimer(hwnd_, kAnimTimerId);
            timeEndPeriod(1);
        }
    }

    bool media_control_trusted() const override { return true; }
    void request_media_control_permission() override {}

    void play_sound(SoundKind kind) override {
        int idx = static_cast<int>(kind);
        if (idx >= 0 && idx < 8 && !sounds_[idx].empty()) {
            PlaySoundW(reinterpret_cast<LPCWSTR>(sounds_[idx].data()), nullptr,
                       SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        }
    }

    void media_command(
        const std::string& cmd,
        std::function<void(bool ok, std::string err)> cb) override {
        WORD vk = VK_MEDIA_PLAY_PAUSE;
        if (cmd == "prev") vk = VK_MEDIA_PREV_TRACK;
        else if (cmd == "next") vk = VK_MEDIA_NEXT_TRACK;
        INPUT inputs[2] {};
        inputs[0].type = INPUT_KEYBOARD;
        inputs[0].ki.wVk = vk;
        inputs[1].type = INPUT_KEYBOARD;
        inputs[1].ki.wVk = vk;
        inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
        UINT sent = SendInput(2, inputs, sizeof(INPUT));
        if (cb) {
            cb(sent == 2, sent == 2 ? "" : "SendInput failed.");
        }
    }

    void query_media_async(bool, std::function<void(MediaInfo)> cb) override {
        if (media_query_inflight_.exchange(true)) return;
        std::thread([this, cb = std::move(cb)]() {
            MediaInfo res;
            static const wchar_t* kPsScript =
                L"[Console]::OutputEncoding=[System.Text.Encoding]::UTF8;"
                L"[Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager,Windows.Media.Control,ContentType=WindowsRuntime]|Out-Null;"
                L"Add-Type -AssemblyName System.Runtime.WindowsRuntime;"
                L"$m=([System.WindowsRuntimeSystemExtensions].GetMethods()|?{$_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'})[0];"
                L"function Aw($o,$t){$g=$m.MakeGenericMethod($t).Invoke($null,@($o));$g.Wait(-1)|Out-Null;$g.Result};"
                L"$sm=Aw([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager]::RequestAsync())([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager]);"
                L"if($sm){$ss=$sm.GetSessions();$s=$sm.GetCurrentSession();"
                L"foreach($x in $ss){if($x.GetPlaybackInfo().PlaybackStatus -eq 'Playing'){$s=$x;break}};"
                L"if($s){$p=$s.GetPlaybackInfo();$mp=Aw($s.TryGetMediaPropertiesAsync())([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionMediaProperties]);"
                L"$tl=$s.GetTimelineProperties();$pos=if($tl){[math]::Round($tl.Position.TotalSeconds)}else{0};$end=if($tl){[math]::Round($tl.EndTime.TotalSeconds)}else{0};"
                L"if($mp -and $mp.Title){Write-Output \"$($p.PlaybackStatus)`t$($s.SourceAppUserModelId)`t$($mp.Title)`t$($mp.Artist)`t$pos`t$end\"}}}";

            std::string b64 = encode_ps_utf16le_b64(kPsScript);
            std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand " + utf8_to_wide(b64);
            std::string out;
            DWORD exit_code = 1;
            if (run_hidden_process(L"", cmd, "", 4000, out, exit_code) && !out.empty()) {
                std::string line = sanitize_single_line(out, false);
                auto cols = split_tab_cols(line);
                if (cols.size() >= 6 && !cols[2].empty()) {
                    res.active = true;
                    res.playing = (cols[0] == "Playing");
                    std::string app = cols[1];
                    size_t bang = app.find('!');
                    if (bang != std::string::npos) app = app.substr(0, bang);
                    size_t dot = app.rfind('.');
                    if (dot != std::string::npos && app.substr(dot) == ".exe") app.resize(dot);
                    res.player = app.empty() ? "Media" : app;
                    res.title = cols[2];
                    res.artist = cols[3];
                    res.elapsed_sec = std::max(0.0, std::atof(cols[4].c_str()));
                    res.duration_sec = std::max(0.0, std::atof(cols[5].c_str()));
                }
            }

            if (!res.active) {
                poll_spotify_window(res);
            }
            media_query_inflight_.store(false);
            cb(std::move(res));
        }).detach();
    }

    void http_get_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        std::function<void(HttpResponse)> cb) override {
        run_http("GET", url, headers, "", std::move(cb));
    }

    void http_post_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(HttpResponse)> cb) override {
        run_http("POST", url, headers, body, std::move(cb));
    }

    void http_post_stream_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(const std::string& chunk)> on_chunk,
        std::function<void(int status, const std::string& error_body, const std::string& transport_err)> on_done) override {
        run_http_stream(url, headers, body, std::move(on_chunk), std::move(on_done));
    }

    void fetch_gmail_counts_async(
        const std::string& email,
        const std::string& app_password,
        std::function<void(GmailFetchResult)> cb) override {
        std::thread([email, app_password, cb = std::move(cb)]() {
            GmailFetchResult res;
            std::string clean_email = sanitize_single_line(email, false);
            std::string clean_pass = sanitize_single_line(app_password, true);
            if (clean_email.empty() || clean_pass.empty()) {
                res.error = "Missing Gmail credentials.";
                cb(std::move(res));
                return;
            }

            static const wchar_t* kImapScript =
                L"[Console]::OutputEncoding=[System.Text.Encoding]::UTF8;"
                L"$em=[Console]::In.ReadLine();$pw=[Console]::In.ReadLine();"
                L"if(-not $em -or -not $pw){exit 67};"
                L"$tc=New-Object System.Net.Sockets.TcpClient('imap.gmail.com',993);"
                L"$ssl=New-Object System.Net.Security.SslStream($tc.GetStream(),$false);"
                L"$ssl.AuthenticateAsClient('imap.gmail.com');"
                L"$ssl.ReadTimeout=12000;$ssl.WriteTimeout=10000;"
                L"$rd=New-Object System.IO.StreamReader($ssl,[System.Text.Encoding]::UTF8);"
                L"$wr=New-Object System.IO.StreamWriter($ssl,(New-Object System.Text.UTF8Encoding($false)));$wr.NewLine=\"`r`n\";"
                L"function Rd($t){$sb=New-Object System.Text.StringBuilder;"
                L"while(($l=$rd.ReadLine()) -ne $null){[void]$sb.AppendLine($l);"
                L"if($t -eq '*'){if($l -match '^\\* (OK|PREAUTH|BYE|NO|BAD)'){break}}"
                L"elseif($l -match ('^'+$t+' (OK|NO|BAD)')){break}};$sb.ToString()};"
                L"function TailIds($s){$ids=@();foreach($ln in ($s -split \"`r?`n\")){"
                L"if($ln -match '^\\* SEARCH\\s+(.+)$'){$ids+=($Matches[1].Trim() -split '\\s+' | Where-Object {$_ -match '^\\d+$'} | ForEach-Object {[int64]$_})}};"
                L"@($ids | Sort-Object -Unique | Select-Object -Last 10)};"
                L"[void](Rd '*');"
                L"$wr.WriteLine(('A1 LOGIN \"{0}\" \"{1}\"' -f $em,$pw));$wr.Flush();$r1=Rd 'A1';"
                L"if($r1 -notmatch '(?m)^A1 OK'){$tc.Close();exit 67};"
                L"$wr.WriteLine('A2 EXAMINE INBOX');$wr.Flush();$r2=Rd 'A2';"
                L"$ex=0;if($r2 -match '(?i)\\* (\\d+) EXISTS'){$ex=[int]$Matches[1]};"
                L"$wr.WriteLine('A3 UID SEARCH RETURN (COUNT) X-GM-RAW \"in:inbox category:primary is:unread\"');$wr.Flush();$r3=Rd 'A3';"
                L"$wr.WriteLine('A4 UID SEARCH RETURN (COUNT) X-GM-RAW \"in:inbox category:primary newer_than:1d is:unread\"');$wr.Flush();$r4=Rd 'A4';"
                L"$wr.WriteLine('A5 UID SEARCH RETURN (COUNT) X-GM-RAW \"in:inbox is:starred\"');$wr.Flush();$r5=Rd 'A5';"
                L"$r6='';"
                L"if($ex -gt 0){"
                L"$wr.WriteLine('A6A UID SEARCH X-GM-RAW \"in:inbox category:primary newer_than:90d\"');$wr.Flush();$u=TailIds (Rd 'A6A');"
                L"if($u.Count -lt 10){$wr.WriteLine('A6B UID SEARCH X-GM-RAW \"in:inbox category:primary\"');$wr.Flush();$u2=TailIds (Rd 'A6B');if($u2.Count -gt $u.Count){$u=$u2}};"
                L"if($u.Count -gt 0){$us=($u -join ',');"
                L"$wr.WriteLine(\"A6F UID FETCH ${us} (UID FLAGS X-GM-THRID INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)])\");"
                L"$wr.Flush();$r6=Rd 'A6F'}};"
                L"try{$wr.WriteLine('A9 LOGOUT');$wr.Flush()}catch{};"
                L"$tc.Close();"
                L"Write-Output ($r3+\"---PIKO_SPLIT---`n\"+$r4+\"---PIKO_SPLIT---`n\"+$r5+\"---PIKO_SPLIT---`n\"+$r6)";

            std::string stdin_creds = escape_imap_quoted(clean_email) + "\n" + escape_imap_quoted(clean_pass) + "\n";
            std::string b64 = encode_ps_utf16le_b64(kImapScript);
            std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand " + utf8_to_wide(b64);

            std::string stdout_buf;
            DWORD exit_code = 1;
            bool ok = run_hidden_process(L"", cmd, stdin_creds, 20000, stdout_buf, exit_code);

            if (!ok || exit_code == 67) {
                res.error = (exit_code == 67)
                                ? "Invalid Gmail email or App Password."
                                : "Could not connect to Gmail IMAPS.";
                cb(std::move(res));
                return;
            }

            std::vector<std::string> sections;
            size_t pos = 0;
            const std::string delim = "---PIKO_SPLIT---";
            while (pos <= stdout_buf.size()) {
                size_t f = stdout_buf.find(delim, pos);
                if (f == std::string::npos) {
                    sections.push_back(stdout_buf.substr(pos));
                    break;
                }
                sections.push_back(stdout_buf.substr(pos, f - pos));
                pos = f + delim.size();
            }

            if (sections.size() < 4) {
                res.error = "IMAP search response incomplete.";
                cb(std::move(res));
                return;
            }

            int unrd = parse_imap_search_count(sections[0]);
            int tod = parse_imap_search_count(sections[1]);
            int strd = parse_imap_search_count(sections[2]);
            if (unrd < 0) {
                res.error = "Gmail search failed (check IMAP settings).";
                cb(std::move(res));
                return;
            }
            res.ok = true;
            res.unread_count = std::max(0, unrd);
            res.today_unread = std::max(0, tod);
            res.starred_count = std::max(0, strd);
            res.recent = parse_imap_fetch_messages(sections[3], 10);
            cb(std::move(res));
        }).detach();
    }

    void discover_most_used_apps_async(std::function<void(std::vector<AppEntry>)> cb) override {
        std::thread([cb = std::move(cb)]() {
            std::vector<AppEntry> found;
            std::unordered_map<std::string, size_t> seen;

            auto add_app = [&](const std::string& path, const std::string& name, int bonus) {
                if (path.empty() || name.empty()) return;
                std::string low = name;
                for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (low.find("uninstall") != std::string::npos ||
                    low.find("piko island") != std::string::npos ||
                    low.find("readme") != std::string::npos) return;
                if (seen.count(path)) {
                    found[seen[path]].use_count = std::max(found[seen[path]].use_count, bonus);
                    return;
                }
                AppEntry e;
                e.path = path;
                e.name = name;
                e.use_count = bonus;
                seen[path] = found.size();
                found.push_back(std::move(e));
            };

            struct WinEnumCtx {
                std::vector<std::pair<std::string, std::string>> items;
            } ctx;
            EnumWindows([](HWND hw, LPARAM lp) -> BOOL {
                if (!IsWindowVisible(hw)) return TRUE;
                DWORD pid = 0;
                GetWindowThreadProcessId(hw, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (hp) {
                    wchar_t exe[MAX_PATH] {};
                    DWORD sz = MAX_PATH;
                    if (QueryFullProcessImageNameW(hp, 0, exe, &sz)) {
                        std::string p = wide_to_utf8(std::wstring(exe, sz));
                        std::string n = fs::path(p).stem().string();
                        reinterpret_cast<WinEnumCtx*>(lp)->items.push_back({p, n});
                    }
                    CloseHandle(hp);
                }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&ctx));
            for (const auto& kv : ctx.items) {
                add_app(kv.first, kv.second, 3);
            }

            std::vector<std::string> roots;
            if (const char* ad = std::getenv("APPDATA")) {
                roots.push_back(std::string(ad) + "\\Microsoft\\Windows\\Start Menu\\Programs");
            }
            if (const char* pd = std::getenv("PROGRAMDATA")) {
                roots.push_back(std::string(pd) + "\\Microsoft\\Windows\\Start Menu\\Programs");
            }
            for (const auto& root : roots) {
                std::error_code ec;
                for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
                     !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (it.depth() > 3) continue;
                    std::error_code fec;
                    if (!it->is_regular_file(fec)) continue;
                    if (it->path().extension() == ".lnk") {
                        add_app(it->path().string(), it->path().stem().string(), 1);
                    }
                    if (found.size() >= 30) break;
                }
            }
            cb(std::move(found));
        }).detach();
    }

    void pick_application_async(std::function<void(bool ok, std::string path, std::string name)> cb) override {
        HWND owner = hwnd_;
        std::thread([this, owner, cb = std::move(cb)]() {
            picking_file_.store(true);
            wchar_t buf[MAX_PATH] {};
            OPENFILENAMEW ofn {};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = owner;
            ofn.lpstrFilter = L"Applications (*.exe;*.lnk)\0*.exe;*.lnk\0All Files (*.*)\0*.*\0";
            ofn.lpstrFile = buf;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NODEREFERENCELINKS;
            BOOL ok = GetOpenFileNameW(&ofn);
            picking_file_.store(false);
            if (ok) {
                std::string p = wide_to_utf8(buf);
                std::string n = fs::path(p).stem().string();
                cb(true, p, n);
            } else {
                cb(false, "", "");
            }
        }).detach();
    }

    void launch_application(const std::string& path) override {
        if (path.empty()) return;
        ShellExecuteW(nullptr, L"open", utf8_to_wide(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void capture_window_at(Point screen_pt, std::function<void(WindowCaptureResult)> cb) override {
        HWND self_hwnd = hwnd_;
        std::thread([screen_pt, self_hwnd, cb = std::move(cb)]() {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            WindowCaptureResult res;
            HWND target = nullptr;
            if (screen_pt.x > -9000.0f) {
                POINT pt{static_cast<LONG>(screen_pt.x), static_cast<LONG>(screen_pt.y)};
                target = WindowFromPoint(pt);
                if (target) target = GetAncestor(target, GA_ROOT);
            }
            if (!target || target == self_hwnd) {
                target = GetForegroundWindow();
                if (target == self_hwnd) target = GetWindow(self_hwnd, GW_HWNDNEXT);
            }
            if (!target || !IsWindow(target)) {
                res.error = "No target window found.";
                cb(std::move(res));
                CoUninitialize();
                return;
            }

            wchar_t title[256] {};
            GetWindowTextW(target, title, 256);
            res.window_title = wide_to_utf8(title);

            RECT wr {};
            GetWindowRect(target, &wr);
            int w = std::max(1, static_cast<int>(wr.right - wr.left));
            int h = std::max(1, static_cast<int>(wr.bottom - wr.top));

            HDC screen_dc = GetDC(nullptr);
            HDC mem_dc = CreateCompatibleDC(screen_dc);
            HBITMAP bmp = CreateCompatibleBitmap(screen_dc, w, h);
            HGDIOBJ old = SelectObject(mem_dc, bmp);
            BOOL printed = PrintWindow(target, mem_dc, PW_RENDERFULLCONTENT);
            if (!printed) {
                BitBlt(mem_dc, 0, 0, w, h, screen_dc, wr.left, wr.top, SRCCOPY);
            }
            SelectObject(mem_dc, old);

            res.ok = encode_hbitmap_to_png(bmp, w, h, res.png_bytes);
            if (!res.ok) res.error = "Failed to encode screenshot PNG.";

            DeleteObject(bmp);
            DeleteDC(mem_dc);
            ReleaseDC(nullptr, screen_dc);
            CoUninitialize();
            cb(std::move(res));
        }).detach();
    }

    void set_launch_at_login(bool enabled) override {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
                          L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                          0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
            if (enabled) {
                std::wstring cmd = L"\"" + utf8_to_wide(exe_path_) + L"\"";
                RegSetValueExW(key, L"PikoIsland", 0, REG_SZ,
                               reinterpret_cast<const BYTE*>(cmd.c_str()),
                               static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
            } else {
                RegDeleteValueW(key, L"PikoIsland");
            }
            RegCloseKey(key);
        }
    }

    void set_text_input_active(bool active) override {
        if (!hwnd_) return;
        if (GetCurrentThreadId() != ui_thread_id_) {
            PostMessageW(hwnd_, WM_PIKO_TEXT_FOCUS, active ? 1 : 0, 0);
            return;
        }
        LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
        if (active) {
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex & ~WS_EX_NOACTIVATE);
            SetForegroundWindow(hwnd_);
            SetFocus(hwnd_);
        } else {
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE);
        }
    }

    std::string get_clipboard_text() override {
        if (!OpenClipboard(hwnd_)) return "";
        std::string out;
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(h));
            if (ptr) {
                out = wide_to_utf8(ptr);
                GlobalUnlock(h);
            }
        }
        CloseClipboard();
        return out;
    }

    void set_clipboard_text(const std::string& text) override {
        std::wstring w = utf8_to_wide(text);
        if (!OpenClipboard(hwnd_)) return;
        EmptyClipboard();
        HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
        if (hg) {
            void* dst = GlobalLock(hg);
            if (dst) {
                memcpy(dst, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
                GlobalUnlock(hg);
                SetClipboardData(CF_UNICODETEXT, hg);
            } else {
                GlobalFree(hg);
            }
        }
        CloseClipboard();
    }

    uint64_t clipboard_change_count() override {
        return static_cast<uint64_t>(GetClipboardSequenceNumber());
    }

    void open_url(const std::string& url) override {
        std::wstring w = utf8_to_wide(url);
        if (!w.empty()) {
            ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }

    void reveal_file(const std::string& path) override {
        std::wstring arg = L"/select,\"" + utf8_to_wide(path) + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
    }

    bool is_fullscreen_app_active() override {
        QUERY_USER_NOTIFICATION_STATE state {};
        if (SUCCEEDED(SHQueryUserNotificationState(&state))) {
            if (state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE) {
                return true;
            }
        }
        return false;
    }

    void show_notification(const std::string& title, const std::string& body) override {
        if (!hwnd_) return;
        {
            std::lock_guard<std::mutex> lock(notify_mu_);
            pending_notify_title_ = title;
            pending_notify_body_ = body;
        }
        if (GetCurrentThreadId() != ui_thread_id_) {
            PostMessageW(hwnd_, WM_PIKO_NOTIFY, 0, 0);
            return;
        }
        show_pending_balloon();
    }

    void update_window_bounds(
        float env_w,
        float env_h,
        float pill_w,
        float pill_h,
        float top_offset,
        float shadow_pad,
        bool hidden) override {
        if (!hwnd_) return;
        if (GetCurrentThreadId() != ui_thread_id_) {
            {
                std::lock_guard<std::mutex> lock(bounds_mu_);
                pending_bounds_ = PendingBounds{env_w, env_h, pill_w, pill_h, top_offset, shadow_pad, hidden};
            }
            PostMessageW(hwnd_, WM_PIKO_BOUNDS, 0, 0);
            return;
        }
        if (hidden) {
            ShowWindow(hwnd_, SW_HIDE);
            return;
        }
        UINT dpi = 96;
        if (HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
            using GetDpiFn = UINT(WINAPI*)(HWND);
            if (auto fn = reinterpret_cast<GetDpiFn>(GetProcAddress(u32, "GetDpiForWindow"))) {
                UINT d = fn(hwnd_);
                if (d > 0) dpi = d;
            }
        }
        float scale = static_cast<float>(dpi) / 96.0f;
        dpi_scale_ = scale;

        logical_w_ = env_w + shadow_pad * 2.0f;
        logical_h_ = env_h + shadow_pad * 1.5f;
        int px_w = std::max(1, static_cast<int>(std::ceil(logical_w_ * scale)));
        int px_h = std::max(1, static_cast<int>(std::ceil(logical_h_ * scale)));

        int scr_w = GetSystemMetrics(SM_CXSCREEN);
        int x = (scr_w - px_w) / 2;
        int y = static_cast<int>(std::round((top_offset - shadow_pad * 0.25f) * scale));

        active_pill_x_ = (logical_w_ - pill_w) * 0.5f;
        active_pill_y_ = (pill_h <= 10.0f) ? 2.0f : (shadow_pad * 0.25f);
        active_pill_w_ = pill_w;
        active_pill_h_ = pill_h;

        bool was_vis = (IsWindowVisible(hwnd_) != FALSE);
        bool need_pos = (!was_vis || x != win_x_ || y != win_y_ || px_w != dib_w_ || px_h != dib_h_);
        win_x_ = x;
        win_y_ = y;
        if (need_pos) {
            ensure_dib(px_w, px_h);
        }
        render_layered();
        if (!was_vis) {
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, px_w, px_h,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOREDRAW);
        }
    }

    void request_redraw() override {
        if (!hwnd_) return;
        if (GetCurrentThreadId() != ui_thread_id_) {
            PostMessageW(hwnd_, WM_PIKO_REDRAW, 0, 0);
            return;
        }
        render_layered();
    }

    void request_quit() override {
        if (hwnd_) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    }

    std::string executable_path() const override { return exe_path_; }
    std::string config_dir() const override { return cfg_dir_; }
    std::string home_dir() const override { return home_dir_; }
    bool has_notch() const override { return false; }
    bool is_macos() const override { return false; }

    bool is_online() const override {
        using NetFn = BOOL(WINAPI*)(DWORD*, DWORD);
        static NetFn fn = []() -> NetFn {
            HMODULE mod = GetModuleHandleW(L"wininet.dll");
            if (!mod) mod = LoadLibraryW(L"wininet.dll");
            return mod ? reinterpret_cast<NetFn>(GetProcAddress(mod, "InternetGetConnectedState")) : nullptr;
        }();
        if (!fn) return true;
        DWORD flags = 0;
        return fn(&flags, 0) != FALSE;
    }

    void get_screen_size(float& out_w, float& out_h) const override {
        float sc = (dpi_scale_ > 0.1f) ? dpi_scale_ : 1.0f;
        if (hwnd_) {
            if (HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
                using GetDpiFn = UINT(WINAPI*)(HWND);
                if (auto fn = reinterpret_cast<GetDpiFn>(GetProcAddress(u32, "GetDpiForWindow"))) {
                    UINT d = fn(hwnd_);
                    if (d > 0) sc = static_cast<float>(d) / 96.0f;
                }
            }
        }
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        out_w = (sw > 0) ? (static_cast<float>(sw) / sc) : 1440.0f;
        out_h = (sh > 0) ? (static_cast<float>(sh) / sc) : 900.0f;
    }
    bool hotkey_bound(HotkeyId id) const override {
        int idx = static_cast<int>(id);
        return (idx >= 1 && idx <= 5) ? hotkey_ok_[idx] : false;
    }

    HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        WinPlatform* self = reinterpret_cast<WinPlatform*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = reinterpret_cast<WinPlatform*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        return self->handle_msg(hwnd, msg, wp, lp);
    }

    LRESULT handle_msg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_PIKO_WAKE:
                set_animating(true);
                render_layered();
                return 0;
            case WM_PIKO_TOGGLE:
                if (ctrl_) ctrl_->toggle_expand();
                return 0;
            case WM_PIKO_BOUNDS: {
                PendingBounds pb {};
                {
                    std::lock_guard<std::mutex> lock(bounds_mu_);
                    pb = pending_bounds_;
                }
                update_window_bounds(pb.env_w, pb.env_h, pb.pill_w, pb.pill_h, pb.top_off, pb.pad, pb.hidden);
                return 0;
            }
            case WM_PIKO_REDRAW:
                render_layered();
                return 0;
            case WM_PIKO_ANIM:
                set_animating(wp != 0);
                return 0;
            case WM_PIKO_TEXT_FOCUS:
                set_text_input_active(wp != 0);
                return 0;
            case WM_PIKO_NOTIFY:
                show_pending_balloon();
                return 0;
            case WM_TIMER:
                if (wp == kAnimTimerId && ctrl_) {
                    LARGE_INTEGER now {};
                    QueryPerformanceCounter(&now);
                    double dt = (qpc_freq_.QuadPart > 0)
                                    ? static_cast<double>(now.QuadPart - last_qpc_.QuadPart) /
                                          static_cast<double>(qpc_freq_.QuadPart)
                                    : (1.0 / 60.0);
                    last_qpc_ = now;
                    if (!ctrl_->on_tick(dt)) {
                        set_animating(false);
                    }
                } else if (wp == kSecondTimerId && ctrl_) {
                    ctrl_->on_second_tick();
                    if (IsWindowVisible(hwnd) && !picking_file_.load() && GetCapture() != hwnd) {
                        POINT cp {};
                        if (GetCursorPos(&cp) && ScreenToClient(hwnd, &cp)) {
                            Point lp{static_cast<float>(cp.x) / dpi_scale_, static_cast<float>(cp.y) / dpi_scale_};
                            bool compact = (active_pill_h_ <= 64.0f);
                            float pad_x = compact ? 2.0f : 14.0f;
                            float pad_top = compact ? active_pill_y_ : 10.0f;
                            float pad_bot = compact ? ((active_pill_h_ <= 10.0f) ? 4.0f : 2.0f) : 14.0f;
                            Rect infl{active_pill_x_ - pad_x, std::max(0.0f, active_pill_y_ - pad_top),
                                      active_pill_w_ + pad_x * 2.0f, active_pill_h_ + pad_top + pad_bot};
                            if (!infl.contains(lp)) {
                                ctrl_->on_mouse_leave();
                            }
                        }
                    }
                }
                return 0;
            case WM_HOTKEY:
                if (ctrl_ && wp >= 1 && wp <= 5) {
                    ctrl_->on_hotkey(static_cast<HotkeyId>(wp));
                }
                return 0;
            case WM_NCHITTEST: {
                POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                ScreenToClient(hwnd, &pt);
                Point p{static_cast<float>(pt.x) / dpi_scale_, static_cast<float>(pt.y) / dpi_scale_};
                bool compact = (active_pill_h_ <= 64.0f);
                float pad_x = compact ? 2.0f : 4.0f;
                float pad_top = compact ? active_pill_y_ : 4.0f;
                float pad_bot = compact ? ((active_pill_h_ <= 10.0f) ? 4.0f : 1.0f) : 4.0f;
                Rect hit{active_pill_x_ - pad_x, std::max(0.0f, active_pill_y_ - pad_top),
                         active_pill_w_ + pad_x * 2.0f, active_pill_h_ + pad_top + pad_bot};
                return hit.contains(p) ? HTCLIENT : HTTRANSPARENT;
            }
            case WM_MOUSEMOVE: {
                if (!tracking_mouse_) {
                    TRACKMOUSEEVENT tme {sizeof(tme), TME_LEAVE, hwnd, 0};
                    TrackMouseEvent(&tme);
                    tracking_mouse_ = true;
                }
                if (ctrl_) {
                    Point p = to_logical_pt(lp);
                    if (GetCapture() == hwnd) {
                        ctrl_->on_mouse_move(p);
                        return 0;
                    }
                    bool compact = (active_pill_h_ <= 64.0f);
                    float pad_x = compact ? 2.0f : 14.0f;
                    float pad_top = compact ? active_pill_y_ : 10.0f;
                    float pad_bot = compact ? ((active_pill_h_ <= 10.0f) ? 4.0f : 2.0f) : 14.0f;
                    Rect infl{active_pill_x_ - pad_x, std::max(0.0f, active_pill_y_ - pad_top),
                              active_pill_w_ + pad_x * 2.0f, active_pill_h_ + pad_top + pad_bot};
                    if (!infl.contains(p)) {
                        ctrl_->on_mouse_leave();
                    } else {
                        ctrl_->on_mouse_move(p);
                    }
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                tracking_mouse_ = false;
                if (GetCapture() != hwnd && ctrl_) ctrl_->on_mouse_leave();
                return 0;
            case WM_LBUTTONDOWN:
                SetCapture(hwnd);
                if (ctrl_) ctrl_->on_mouse_down(to_logical_pt(lp));
                return 0;
            case WM_LBUTTONUP: {
                ReleaseCapture();
                if (ctrl_) {
                    POINT sp {};
                    GetCursorPos(&sp);
                    ctrl_->on_mouse_up(to_logical_pt(lp),
                                       Point{static_cast<float>(sp.x), static_cast<float>(sp.y)});
                }
                return 0;
            }
            case WM_RBUTTONUP:
                if (ctrl_) ctrl_->on_right_click(to_logical_pt(lp));
                return 0;
            case WM_MOUSEWHEEL:
                if (ctrl_) {
                    short d = GET_WHEEL_DELTA_WPARAM(wp);
                    ctrl_->on_scroll((static_cast<float>(d) / 120.0f) * 36.0f);
                }
                return 0;
            case WM_ACTIVATE:
                if (LOWORD(wp) == WA_INACTIVE && !picking_file_.load() && ctrl_) {
                    ctrl_->on_outside_click();
                }
                return 0;
            case WM_CHAR:
                if (ctrl_) {
                    wchar_t wc = static_cast<wchar_t>(wp);
                    if (wc >= 0x20 && wc != 0x7F) {
                        ctrl_->on_key_char(wide_to_utf8(std::wstring(1, wc)));
                    }
                }
                return 0;
            case WM_KEYDOWN:
                if (ctrl_) {
                    bool ctrl_down = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                    if (wp == VK_BACK) ctrl_->on_key_special(1, ctrl_down);
                    else if (wp == VK_RETURN) ctrl_->on_key_special(2, ctrl_down);
                    else if (wp == VK_ESCAPE) ctrl_->on_key_special(3, ctrl_down);
                    else if (wp == VK_TAB) ctrl_->on_key_special(4, ctrl_down);
                    else if (wp == VK_UP) ctrl_->on_key_special(7, ctrl_down);
                    else if (wp == VK_DOWN) ctrl_->on_key_special(8, ctrl_down);
                    else if (wp == VK_PRIOR) ctrl_->on_key_special(9, ctrl_down);
                    else if (wp == VK_NEXT) ctrl_->on_key_special(10, ctrl_down);
                    else if (ctrl_down && wp == 'V') ctrl_->on_key_special(5, true);
                    else if (ctrl_down && wp == 'A') ctrl_->on_key_special(6, true);
                }
                return 0;
            case WM_PIKO_TRAY:
                if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                    show_tray_menu();
                } else if (lp == WM_LBUTTONDBLCLK && ctrl_) {
                    ctrl_->toggle_expand();
                }
                return 0;
            case WM_COMMAND:
                if (ctrl_) {
                    switch (LOWORD(wp)) {
                        case ID_TRAY_TOGGLE: ctrl_->toggle_expand(); break;
                        case ID_TRAY_SETTINGS: ctrl_->open_settings(); break;
                        case ID_TRAY_HIDE: ctrl_->toggle_hidden(); break;
                        case ID_TRAY_QUIT: DestroyWindow(hwnd); break;
                        default: break;
                    }
                }
                return 0;
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                KillTimer(hwnd, kAnimTimerId);
                KillTimer(hwnd, kSecondTimerId);
                if (anim_active_) {
                    timeEndPeriod(1);
                    anim_active_ = false;
                }
                RevokeDragDrop(hwnd);
                if (drop_target_) {
                    drop_target_->Release();
                    drop_target_ = nullptr;
                }
                unregister_hotkeys();
                if (tray_added_) {
                    NOTIFYICONDATAW nid {};
                    nid.cbSize = sizeof(nid);
                    nid.hWnd = hwnd;
                    nid.uID = 1;
                    Shell_NotifyIconW(NIM_DELETE, &nid);
                    tray_added_ = false;
                }
                if (tray_icon_) {
                    DestroyIcon(tray_icon_);
                    tray_icon_ = nullptr;
                }
                PostQuitMessage(0);
                return 0;
            default:
                return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    Point to_logical_pt(LPARAM lp) const {
        float x = static_cast<float>(static_cast<short>(LOWORD(lp))) / dpi_scale_;
        float y = static_cast<float>(static_cast<short>(HIWORD(lp))) / dpi_scale_;
        return Point{x, y};
    }

    void show_tray_menu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, ID_TRAY_TOGGLE, L"Toggle Island (Alt+Shift+Space)");
        AppendMenuW(menu, MF_STRING, ID_TRAY_SETTINGS, L"Settings...");
        AppendMenuW(menu, MF_STRING, ID_TRAY_HIDE, L"Hide / Show (Alt+Shift+I)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, ID_TRAY_QUIT, L"Quit Piko Island");

        POINT pt {};
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd_);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd_, nullptr);
        DestroyMenu(menu);
    }

    void poll_spotify_window(MediaInfo& out) {
        struct EnumCtx {
            std::wstring title;
        } ctx;
        EnumWindows([](HWND hw, LPARAM lp) -> BOOL {
            if (!IsWindowVisible(hw)) return TRUE;
            wchar_t cls[128] {};
            GetClassNameW(hw, cls, 128);
            wchar_t txt[512] {};
            GetWindowTextW(hw, txt, 512);
            std::wstring t(txt);
            if (t.find(L" - ") != std::wstring::npos && std::wstring(cls).find(L"Chrome_WidgetWin") != std::wstring::npos) {
                DWORD pid = 0;
                GetWindowThreadProcessId(hw, &pid);
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (hp) {
                    wchar_t exe[MAX_PATH] {};
                    DWORD sz = MAX_PATH;
                    if (QueryFullProcessImageNameW(hp, 0, exe, &sz)) {
                        std::wstring exew(exe, sz);
                        if (exew.find(L"Spotify.exe") != std::wstring::npos) {
                            reinterpret_cast<EnumCtx*>(lp)->title = t;
                            CloseHandle(hp);
                            return FALSE;
                        }
                    }
                    CloseHandle(hp);
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));

        if (!ctx.title.empty()) {
            size_t sep = ctx.title.find(L" - ");
            out.active = true;
            out.playing = true;
            out.player = "Spotify";
            out.artist = wide_to_utf8(ctx.title.substr(0, sep));
            out.title = wide_to_utf8(ctx.title.substr(sep + 3));
        }
    }

    void ensure_dib(int w, int h) {
        if (dib_w_ == w && dib_h_ == h && dib_dc_ && dib_bmp_) return;
        if (dib_old_ && dib_dc_) SelectObject(dib_dc_, dib_old_);
        if (dib_bmp_) { DeleteObject(dib_bmp_); dib_bmp_ = nullptr; }
        if (dib_dc_) { DeleteDC(dib_dc_); dib_dc_ = nullptr; }

        HDC screen_dc = GetDC(nullptr);
        dib_dc_ = CreateCompatibleDC(screen_dc);
        BITMAPINFO bmi {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        dib_bmp_ = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        dib_old_ = SelectObject(dib_dc_, dib_bmp_);
        ReleaseDC(nullptr, screen_dc);
        dib_w_ = w;
        dib_h_ = h;
    }

    void render_layered() {
        if (!ctrl_ || !dc_rt_ || !dib_dc_ || dib_w_ <= 0 || dib_h_ <= 0) return;
        RECT rc{0, 0, dib_w_, dib_h_};
        if (FAILED(dc_rt_->BindDC(dib_dc_, &rc))) return;
        dc_rt_->SetDpi(96.0f * dpi_scale_, 96.0f * dpi_scale_);
        dc_rt_->BeginDraw();
        dc_rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
        {
            D2DCanvas canvas(d2d_factory_, dc_rt_, dw_factory_, &icon_cache_, &image_cache_, &fmt_cache_);
            ctrl_->render(canvas, logical_w_, logical_h_);
        }
        dc_rt_->EndDraw();

        HDC screen_dc = GetDC(nullptr);
        POINT pt_dst{win_x_, win_y_};
        SIZE sz_dst{dib_w_, dib_h_};
        POINT pt_src{0, 0};
        BLENDFUNCTION bf {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screen_dc, &pt_dst, &sz_dst, dib_dc_, &pt_src, 0, &bf, ULW_ALPHA);
        ReleaseDC(nullptr, screen_dc);
    }

    void run_http(
        const std::string& method,
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(HttpResponse)> cb) {
        std::thread([method, url, headers, body, cb = std::move(cb)]() {
            HttpResponse out;
            std::wstring wurl = utf8_to_wide(url);
            URL_COMPONENTS uc {};
            uc.dwStructSize = sizeof(uc);
            wchar_t host[256] {};
            wchar_t path[2048] {};
            uc.lpszHostName = host;
            uc.dwHostNameLength = 256;
            uc.lpszUrlPath = path;
            uc.dwUrlPathLength = 2048;

            if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
                out.error = "Invalid URL";
                cb(std::move(out));
                return;
            }

            HINTERNET hSession = WinHttpOpen(L"PikoIsland/4.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            HINTERNET hConnect = hSession ? WinHttpConnect(hSession, host, uc.nPort, 0) : nullptr;
            DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
            std::wstring wmethod = utf8_to_wide(method);
            HINTERNET hReq = hConnect ? WinHttpOpenRequest(hConnect, wmethod.c_str(), path, nullptr,
                                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags)
                                      : nullptr;
            if (hReq) {
                WinHttpSetTimeouts(hReq, 10000, 10000, 15000, 45000);
                std::wstring hdr_block;
                for (const auto& kv : headers) {
                    hdr_block += utf8_to_wide(kv.first) + L": " + utf8_to_wide(kv.second) + L"\r\n";
                }
                const void* body_ptr = body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data();
                DWORD body_len = static_cast<DWORD>(body.size());
                if (WinHttpSendRequest(hReq, hdr_block.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr_block.c_str(),
                                       static_cast<DWORD>(hdr_block.size()),
                                       const_cast<void*>(body_ptr), body_len, body_len, 0) &&
                    WinHttpReceiveResponse(hReq, nullptr)) {
                    DWORD status = 0;
                    DWORD st_sz = sizeof(status);
                    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &st_sz, WINHTTP_NO_HEADER_INDEX);
                    out.status = static_cast<int>(status);

                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                        std::string chunk(avail, '\0');
                        DWORD read_b = 0;
                        if (WinHttpReadData(hReq, &chunk[0], avail, &read_b) && read_b > 0) {
                            out.body.append(chunk.data(), read_b);
                        } else {
                            break;
                        }
                    }
                } else {
                    out.error = "WinHTTP request failed.";
                }
            } else {
                out.error = "WinHTTP connection failed.";
            }

            if (hReq) WinHttpCloseHandle(hReq);
            if (hConnect) WinHttpCloseHandle(hConnect);
            if (hSession) WinHttpCloseHandle(hSession);
            cb(std::move(out));
        }).detach();
    }

    void run_http_stream(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(const std::string& chunk)> on_chunk,
        std::function<void(int status, const std::string& error_body, const std::string& transport_err)> on_done) {
        std::thread([url, headers, body, on_chunk = std::move(on_chunk), on_done = std::move(on_done)]() {
            int out_status = 0;
            std::string error_body;
            std::string transport_err;

            std::wstring wurl = utf8_to_wide(url);
            URL_COMPONENTS uc {};
            uc.dwStructSize = sizeof(uc);
            wchar_t host[256] {};
            wchar_t path[2048] {};
            uc.lpszHostName = host;
            uc.dwHostNameLength = 256;
            uc.lpszUrlPath = path;
            uc.dwUrlPathLength = 2048;

            if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
                if (on_done) on_done(0, "", "Invalid URL");
                return;
            }

            HINTERNET hSession = WinHttpOpen(L"PikoIsland/4.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            HINTERNET hConnect = hSession ? WinHttpConnect(hSession, host, uc.nPort, 0) : nullptr;
            DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
            HINTERNET hReq = hConnect ? WinHttpOpenRequest(hConnect, L"POST", path, nullptr,
                                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags)
                                      : nullptr;
            if (hReq) {
                WinHttpSetTimeouts(hReq, 10000, 10000, 15000, 25000);
                std::wstring hdr_block;
                for (const auto& kv : headers) {
                    hdr_block += utf8_to_wide(kv.first) + L": " + utf8_to_wide(kv.second) + L"\r\n";
                }
                const void* body_ptr = body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data();
                DWORD body_len = static_cast<DWORD>(body.size());
                if (WinHttpSendRequest(hReq, hdr_block.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr_block.c_str(),
                                       static_cast<DWORD>(hdr_block.size()),
                                       const_cast<void*>(body_ptr), body_len, body_len, 0) &&
                    WinHttpReceiveResponse(hReq, nullptr)) {
                    DWORD status = 0;
                    DWORD st_sz = sizeof(status);
                    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &st_sz, WINHTTP_NO_HEADER_INDEX);
                    out_status = static_cast<int>(status);

                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                        std::string chunk(avail, '\0');
                        DWORD read_b = 0;
                        if (WinHttpReadData(hReq, &chunk[0], avail, &read_b) && read_b > 0) {
                            chunk.resize(read_b);
                            if (out_status >= 200 && out_status < 300) {
                                if (on_chunk) on_chunk(chunk);
                            } else if (error_body.size() < 65536) {
                                error_body += chunk;
                            }
                        } else {
                            break;
                        }
                    }
                } else {
                    transport_err = "WinHTTP stream request failed.";
                }
            } else {
                transport_err = "WinHTTP connection failed.";
            }

            if (hReq) WinHttpCloseHandle(hReq);
            if (hConnect) WinHttpCloseHandle(hConnect);
            if (hSession) WinHttpCloseHandle(hSession);
            if (on_done) on_done(out_status, error_body, transport_err);
        }).detach();
    }

    HICON create_piko_tray_icon() {
        uint32_t pixels[16 * 16] {};
        for (int y = 3; y <= 12; ++y) {
            for (int x = 1; x <= 14; ++x) {
                if ((y == 3 || y == 12) && (x <= 2 || x >= 13)) continue;
                pixels[y * 16 + x] = 0xFF101116u;
            }
        }
        for (int y = 6; y <= 9; ++y) {
            pixels[y * 16 + 5] = 0xFFF5F5F7u;
            pixels[y * 16 + 6] = 0xFFF5F5F7u;
            pixels[y * 16 + 9] = 0xFFF5F5F7u;
            pixels[y * 16 + 10] = 0xFFF5F5F7u;
        }
        BITMAPINFO bi {};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = 16;
        bi.bmiHeader.biHeight = -16;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC sdc = GetDC(nullptr);
        HBITMAP hbm_color = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bits) memcpy(bits, pixels, sizeof(pixels));
        HBITMAP hbm_mask = CreateBitmap(16, 16, 1, 1, nullptr);
        ReleaseDC(nullptr, sdc);
        ICONINFO ii {};
        ii.fIcon = TRUE;
        ii.hbmMask = hbm_mask;
        ii.hbmColor = hbm_color;
        HICON ic = CreateIconIndirect(&ii);
        if (hbm_color) DeleteObject(hbm_color);
        if (hbm_mask) DeleteObject(hbm_mask);
        return ic;
    }

    void cleanup_render_resources() {
        for (auto& kv : icon_cache_) {
            if (kv.second) kv.second->Release();
        }
        icon_cache_.clear();
        for (auto& kv : image_cache_) {
            if (kv.second) kv.second->Release();
        }
        image_cache_.clear();
        for (auto& kv : fmt_cache_) {
            if (kv.second) kv.second->Release();
        }
        fmt_cache_.clear();
        if (dib_old_ && dib_dc_) SelectObject(dib_dc_, dib_old_);
        if (dib_bmp_) { DeleteObject(dib_bmp_); dib_bmp_ = nullptr; }
        if (dib_dc_) { DeleteDC(dib_dc_); dib_dc_ = nullptr; }
        safe_release(dc_rt_);
        safe_release(dw_factory_);
        safe_release(d2d_factory_);
    }

    struct PendingBounds {
        float env_w = 0.0f;
        float env_h = 0.0f;
        float pill_w = 0.0f;
        float pill_h = 0.0f;
        float top_off = 0.0f;
        float pad = 0.0f;
        bool hidden = false;
    };

    AppController* ctrl_ = nullptr;
    HWND hwnd_ = nullptr;
    DWORD ui_thread_id_ = 0;
    void show_pending_balloon() {
        if (!hwnd_ || !tray_added_) return;
        std::string t, b;
        {
            std::lock_guard<std::mutex> lock(notify_mu_);
            t = pending_notify_title_;
            b = pending_notify_body_;
        }
        if (t.empty() && b.empty()) return;
        NOTIFYICONDATAW nid {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        nid.uFlags = NIF_INFO;
        nid.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
        std::wstring wt = utf8_to_wide(t);
        std::wstring wb = utf8_to_wide(b);
        lstrcpynW(nid.szInfoTitle, wt.empty() ? L"Piko Island" : wt.c_str(), 64);
        lstrcpynW(nid.szInfo, wb.c_str(), 256);
        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }

    std::mutex bounds_mu_;
    PendingBounds pending_bounds_;
    std::mutex notify_mu_;
    std::string pending_notify_title_;
    std::string pending_notify_body_;
    ID2D1Factory* d2d_factory_ = nullptr;
    ID2D1DCRenderTarget* dc_rt_ = nullptr;
    IDWriteFactory* dw_factory_ = nullptr;
    PikoDropTarget* drop_target_ = nullptr;
    std::unordered_map<std::string, ID2D1Bitmap*> icon_cache_;
    std::unordered_map<uint64_t, ID2D1Bitmap*> image_cache_;
    std::unordered_map<uint64_t, IDWriteTextFormat*> fmt_cache_;

    HDC dib_dc_ = nullptr;
    HBITMAP dib_bmp_ = nullptr;
    HGDIOBJ dib_old_ = nullptr;
    int dib_w_ = 0;
    int dib_h_ = 0;
    int win_x_ = 0;
    int win_y_ = 0;
    float dpi_scale_ = 1.0f;
    float logical_w_ = 200.0f;
    float logical_h_ = 80.0f;
    float active_pill_x_ = 0.0f;
    float active_pill_y_ = 0.0f;
    float active_pill_w_ = 86.0f;
    float active_pill_h_ = 26.0f;

    bool anim_active_ = false;
    bool tracking_mouse_ = false;
    bool tray_added_ = false;
    HICON tray_icon_ = nullptr;
    LARGE_INTEGER qpc_freq_{};
    LARGE_INTEGER last_qpc_{};

    std::atomic<bool> media_query_inflight_{false};
    std::atomic<bool> picking_file_{false};

    std::string cfg_dir_;
    std::string home_dir_;
    std::string exe_path_;
    std::vector<uint8_t> sounds_[8];
    bool hotkey_ok_[6] = {false, false, false, false, false, false};
};

} // namespace

int run_platform_app() {
    OleInitialize(nullptr);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiFn = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<SetDpiFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn) fn(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)));
    }

    auto platform = std::make_unique<WinPlatform>();
    auto ctrl = std::make_unique<AppController>(platform.get());
    if (!platform->init_graphics_and_window(GetModuleHandleW(nullptr), ctrl.get())) {
        OleUninitialize();
        return 1;
    }

    ctrl->init();

    std::string token = generate_random_hex_token(16);
    int bound_port = 0;
    auto ipc = std::make_unique<IpcServer>();
    if (ipc->start(
            token,
            47821,
            [&]() {
                PostMessageW(platform->hwnd(), WM_PIKO_TOGGLE, 0, 0);
            },
            bound_port)) {
        RuntimeInfo rt;
        rt.port = bound_port;
        rt.token = token;
        rt.pid = static_cast<int64_t>(GetCurrentProcessId());
        save_runtime_info(platform->config_dir(), rt);
    }

    MSG msg {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    ctrl->shutdown();
    ipc->stop();
    remove_runtime_info(platform->config_dir());
    OleUninitialize();
    return 0;
}

} // namespace piko

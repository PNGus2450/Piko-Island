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
#include "../../core/spotlight.hpp"
#include "../../core/ui_draw.hpp"
#include "win_audio.hpp"
#include "win_comp.hpp"
#include "win_hw.hpp"
#include "win_smtc.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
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
constexpr UINT WM_PIKO_HOTKEYS = WM_APP + 110;
constexpr UINT WM_PIKO_FRAME = WM_APP + 111;
constexpr UINT_PTR kAnimTimerId = 1;
constexpr UINT_PTR kSecondTimerId = 2;

enum TrayCmd {
    ID_TRAY_TOGGLE = 1001,
    ID_TRAY_SPOTLIGHT = 1002,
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

std::mutex& process_spawn_mutex() {
    static std::mutex mu;
    return mu;
}

bool spawn_hidden_process_with_pipes(
    const std::wstring& exe_path,
    const std::wstring& cmd_line,
    PROCESS_INFORMATION& out_pi,
    HANDLE& out_stdout_read,
    HANDLE& out_stdin_write) {
    out_pi = PROCESS_INFORMATION{};
    out_stdout_read = nullptr;
    out_stdin_write = nullptr;

    // Serialize pipe creation + CreateProcessW + closing child ends so concurrent spawns
    // (e.g. startup Gmail sync + long-lived IMAP IDLE watcher) NEVER inherit each other's pipe handles.
    std::lock_guard<std::mutex> spawn_lock(process_spawn_mutex());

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

    HANDLE err_nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    STARTUPINFOEXW siex {};
    siex.StartupInfo.cb = sizeof(STARTUPINFOEXW);
    siex.StartupInfo.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    siex.StartupInfo.wShowWindow = SW_HIDE;
    siex.StartupInfo.hStdOutput = out_write;
    siex.StartupInfo.hStdError = (err_nul != INVALID_HANDLE_VALUE) ? err_nul : out_write;
    siex.StartupInfo.hStdInput = in_read;

    HANDLE inherit_handles[3] = {in_read, out_write, err_nul};
    DWORD inherit_count = (err_nul != INVALID_HANDLE_VALUE) ? 3u : 2u;

    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<uint8_t> attr_buf(attr_size);
    bool has_attr_list = false;
    if (attr_size > 0) {
        siex.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
        if (InitializeProcThreadAttributeList(siex.lpAttributeList, 1, 0, &attr_size)) {
            if (UpdateProcThreadAttribute(
                    siex.lpAttributeList,
                    0,
                    PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    inherit_handles,
                    inherit_count * sizeof(HANDLE),
                    nullptr,
                    nullptr)) {
                has_attr_list = true;
            } else {
                DeleteProcThreadAttributeList(siex.lpAttributeList);
                siex.lpAttributeList = nullptr;
            }
        } else {
            siex.lpAttributeList = nullptr;
        }
    }

    std::wstring mutable_cmd = cmd_line;
    DWORD flags = CREATE_NO_WINDOW | (has_attr_list ? EXTENDED_STARTUPINFO_PRESENT : 0);
    if (!has_attr_list) {
        siex.StartupInfo.cb = sizeof(STARTUPINFOW);
    }

    BOOL ok = CreateProcessW(
        exe_path.empty() ? nullptr : exe_path.c_str(),
        &mutable_cmd[0],
        nullptr, nullptr, TRUE,
        flags,
        nullptr, nullptr,
        &siex.StartupInfo,
        &out_pi);

    if (has_attr_list && siex.lpAttributeList) {
        DeleteProcThreadAttributeList(siex.lpAttributeList);
    }

    CloseHandle(out_write);
    CloseHandle(in_read);
    if (err_nul != INVALID_HANDLE_VALUE) CloseHandle(err_nul);

    if (!ok) {
        CloseHandle(out_read);
        CloseHandle(in_write);
        return false;
    }

    out_stdout_read = out_read;
    out_stdin_write = in_write;
    return true;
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

    PROCESS_INFORMATION pi {};
    HANDLE out_read = nullptr;
    HANDLE in_write = nullptr;
    if (!spawn_hidden_process_with_pipes(exe_path, cmd_line, pi, out_read, in_write)) {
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
            if (out_stdout.size() < 256 * 1024) {
                out_stdout.append(buf, std::min<size_t>(rd, 256 * 1024 - out_stdout.size()));
            }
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

class D2DCanvas final : public Canvas {
public:
    D2DCanvas(
        ID2D1Factory* d2d_factory,
        ID2D1RenderTarget* rt,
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

    void draw_backdrop_bitmap(
        ID2D1Bitmap* bmp,
        Rect dst_dip,
        Rect clip_rect,
        float tl,
        float tr,
        float br,
        float bl) {
        if (!bmp || dst_dip.w <= 1.0f || dst_dip.h <= 1.0f || clip_rect.w <= 1.0f || clip_rect.h <= 1.0f) return;
        save();
        clip_rounded_rect(clip_rect, tl, tr, br, bl);
        rt_->DrawBitmap(
            bmp,
            D2D1::RectF(dst_dip.x, dst_dip.y, dst_dip.x + dst_dip.w, dst_dip.y + dst_dip.h),
            1.0f,
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        restore();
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
    ID2D1RenderTarget* rt_ = nullptr;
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
    }

    ~WinPlatform() override {
        stop_gmail_idle_watcher();
        stop_pacing_thread();
        if (anim_active_) {
            timeEndPeriod(1);
            anim_active_ = false;
        }
        hw_mon_.shutdown();
        audio_vol_.shutdown();
        cleanup_render_resources();
    }

    bool init_graphics_and_window(HINSTANCE hinst, AppController* ctrl) {
        ctrl_ = ctrl;
        ui_thread_id_ = GetCurrentThreadId();
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                          nullptr, reinterpret_cast<void**>(&d2d_factory_));
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(&dw_factory_));
        if (!d2d_factory_ || !dw_factory_) return false;

        WNDCLASSEXW wc {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WinPlatform::wnd_proc;
        wc.hInstance = hinst;
        wc.lpszClassName = L"PikoIslandWindowClass";
        wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(1));
        if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
        RegisterClassExW(&wc);

        hwnd_ = CreateWindowExW(
            win_comp::kWsExNoRedirectionBitmap | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            wc.lpszClassName,
            L"Piko Island",
            WS_POPUP,
            0, 0, 260, 80,
            nullptr, nullptr, hinst, this);
        if (!hwnd_) return false;

        float init_scale = query_window_dpi_scale(hwnd_);
        dpi_scale_ = init_scale;
        use_gpu_comp_ = live_comp_.init(hwnd_, d2d_factory_, init_scale);
        if (!use_gpu_comp_) {
            // Graceful software fallback if Windows.UI.Composition HostBackdropBrush is unavailable
            LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
            ex = (ex & ~static_cast<LONG_PTR>(win_comp::kWsExNoRedirectionBitmap)) | WS_EX_LAYERED;
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
            D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                0, 0, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
            d2d_factory_->CreateDCRenderTarget(&props, &dc_rt_);
            if (!dc_rt_) return false;
        }

        drop_target_ = new PikoDropTarget(ctrl_);
        RegisterDragDrop(hwnd_, drop_target_);

        tray_icon_ = create_piko_tray_icon();
        NOTIFYICONDATAW nid {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = 1;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_PIKO_TRAY;
        nid.hIcon = tray_icon_ ? tray_icon_ : LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
        lstrcpynW(nid.szTip, L"Piko Island", 128);
        Shell_NotifyIconW(NIM_ADD, &nid);
        tray_added_ = true;

        register_hotkeys();
        SetTimer(hwnd_, kSecondTimerId, 1000, nullptr);
        start_pacing_thread();
        return true;
    }

    void register_hotkeys() {
        HotkeyBinding defaults[kHotkeyCount];
        apply_hotkeys_ui(defaults);
    }

    void update_hotkeys(const HotkeyBinding bindings[kHotkeyCount]) override {
        if (!hwnd_) return;
        if (GetCurrentThreadId() != ui_thread_id_) {
            {
                std::lock_guard<std::mutex> lock(hotkeys_mu_);
                for (int i = 0; i < kHotkeyCount; ++i) pending_hotkeys_[i] = bindings[i];
            }
            PostMessageW(hwnd_, WM_PIKO_HOTKEYS, 0, 0);
            return;
        }
        apply_hotkeys_ui(bindings);
    }

    void apply_hotkeys_ui(const HotkeyBinding bindings[kHotkeyCount]) {
        if (!hwnd_) return;
        unregister_hotkeys();
        Settings tmp_s;
        for (int i = 0; i < kHotkeyCount; ++i) tmp_s.hotkeys[i] = bindings[i];
        for (int i = 0; i < kHotkeyCount; ++i) {
            int id = i + 1;
            HotkeyBinding b = effective_hotkey_binding(tmp_s, id, false);
            hotkey_bindings_[i] = b;
            UINT mods = MOD_NOREPEAT;
            if (b.mods & kModCtrl) mods |= MOD_CONTROL;
            if (b.mods & kModAlt) mods |= MOD_ALT;
            if (b.mods & kModShift) mods |= MOD_SHIFT;
            if (b.mods & kModSuper) mods |= MOD_WIN;
            UINT vk = static_cast<UINT>(b.vk);
            BOOL ok = RegisterHotKey(hwnd_, id, mods, vk);
            hotkey_ok_[id] = (ok != FALSE);
        }
    }

    void unregister_hotkeys() {
        if (!hwnd_) return;
        for (int i = 1; i <= kHotkeyCount; ++i) {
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
            {
                std::lock_guard<std::mutex> lock(pacing_mu_);
                pacing_running_.store(true);
            }
            pacing_cv_.notify_one();
        } else if (!animating && anim_active_) {
            anim_active_ = false;
            pacing_running_.store(false);
            timeEndPeriod(1);
        }
    }

    bool media_control_trusted() const override { return true; }
    void request_media_control_permission() override {}

    void play_sound(SoundKind kind) override {
        if (kind != SoundKind::Done && kind != SoundKind::TimerDone) return;
        static const std::vector<uint8_t> kNotifWav = generate_sound_wav(SoundKind::Done);
        static const std::vector<uint8_t> kTimerWav = generate_sound_wav(SoundKind::TimerDone);
        const auto& wav = (kind == SoundKind::TimerDone) ? kTimerWav : kNotifWav;
        if (!wav.empty()) {
            PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        }
    }

    void media_command(
        const std::string& cmd,
        std::function<void(bool ok, std::string err)> cb) override {
        std::string cmd_copy = cmd;
        std::thread([cmd_copy, cb = std::move(cb)]() {
            WORD vk = VK_MEDIA_PLAY_PAUSE;
            if (cmd_copy == "prev") {
                vk = VK_MEDIA_PREV_TRACK;
            } else if (cmd_copy == "next") {
                vk = VK_MEDIA_NEXT_TRACK;
            }

            if (win_smtc::send_command(cmd_copy)) {
                if (cb) cb(true, "");
                return;
            }

            INPUT inputs[2] {};
            inputs[0].type = INPUT_KEYBOARD;
            inputs[0].ki.wVk = vk;
            inputs[1].type = INPUT_KEYBOARD;
            inputs[1].ki.wVk = vk;
            inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
            UINT sent = SendInput(2, inputs, sizeof(INPUT));
            if (cb) {
                cb(sent == 2, sent == 2 ? "" : "Media command failed.");
            }
        }).detach();
    }

    void media_seek(
        double position_sec,
        std::function<void(bool ok, std::string err)> cb) override {
        double target = std::max(0.0, position_sec);
        std::thread([target, cb = std::move(cb)]() {
            bool ok = win_smtc::seek_absolute(target);
            if (cb) cb(ok, ok ? "" : "Player does not support timeline seek.");
        }).detach();
    }

    void media_seek_delta(
        double delta_sec,
        std::function<void(bool ok, std::string err)> cb) override {
        std::thread([delta_sec, cb = std::move(cb)]() {
            bool ok = win_smtc::seek_delta(delta_sec);
            if (cb) cb(ok, ok ? "" : "Player does not support seek.");
        }).detach();
    }

    void query_media_async(bool, std::function<void(MediaInfo)> cb) override {
        if (media_query_inflight_.exchange(true)) return;
        std::thread([this, cb = std::move(cb)]() {
            MediaInfo res;
            if (!win_smtc::query_media(res)) {
                poll_media_window_fallback(res);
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
                L"$ProgressPreference='SilentlyContinue';"
                L"[Console]::InputEncoding=[System.Text.Encoding]::UTF8;"
                L"[Console]::OutputEncoding=[System.Text.Encoding]::UTF8;"
                L"$em=[Console]::In.ReadLine();$pw=[Console]::In.ReadLine();"
                L"if(-not $em -or -not $pw){exit 67};"
                L"$tc=New-Object System.Net.Sockets.TcpClient('imap.gmail.com',993);"
                L"$ssl=New-Object System.Net.Security.SslStream($tc.GetStream(),$false);"
                L"$ssl.AuthenticateAsClient('imap.gmail.com');"
                L"$ssl.ReadTimeout=12000;$ssl.WriteTimeout=10000;"
                L"$rd=New-Object System.IO.StreamReader($ssl,[System.Text.Encoding]::UTF8);"
                L"$wr=New-Object System.IO.StreamWriter($ssl,(New-Object System.Text.UTF8Encoding($false)));$wr.NewLine=\"`r`n\";"
                L"function ImapRead($t){$sb=New-Object System.Text.StringBuilder;"
                L"while(($l=$rd.ReadLine()) -ne $null){[void]$sb.AppendLine($l);"
                L"if($t -eq '*'){if($l -match '^\\* (OK|PREAUTH|BYE|NO|BAD)'){break}}"
                L"elseif($l -match ('^'+$t+' (OK|NO|BAD)')){break}};$sb.ToString()};"
                L"function TailIds($s){$ids=@();foreach($ln in ($s -split \"`r?`n\")){"
                L"if($ln -match '^\\* SEARCH\\s+(.+)$'){$ids+=@($Matches[1].Trim() -split '\\s+' | Where-Object {$_ -match '^\\d+$'} | ForEach-Object {[int64]$_})}};"
                L"@($ids | Sort-Object -Unique | Select-Object -Last 10)};"
                L"function CntSearch($s){$ec=-1;$sc=-1;foreach($ln in ($s -split \"`r?`n\")){"
                L"$t=$ln.Trim();"
                L"if($t -match '(?i)^\\* ESEARCH.*\\bCOUNT\\s+(\\d+)'){ $ec=[int]$Matches[1] }"
                L"elseif($t -match '(?i)^\\* SEARCH(?:\\s+(.*))?$'){ $sc=@($Matches[1] -split '\\s+' | Where-Object {$_ -match '^\\d+$'}).Count }};"
                L"if($ec -ge 0){$ec}else{$sc}};"
                L"function QCount($t,$expr,$fb){"
                L"$wr.WriteLine($t+' UID SEARCH RETURN (COUNT) '+$expr);$wr.Flush();$r=ImapRead $t;"
                L"if($r -match ('(?m)^'+$t+' OK')){$n=CntSearch $r;if($n -ge 0){return ('* ESEARCH (TAG '+$t+') UID COUNT '+$n+\"`r`n\")}};"
                L"$t2=$t+'B';$wr.WriteLine($t2+' UID SEARCH '+$expr);$wr.Flush();$r2=ImapRead $t2;"
                L"if($r2 -match ('(?m)^'+$t2+' OK')){$n=CntSearch $r2;if($n -ge 0){return ('* ESEARCH (TAG '+$t+') UID COUNT '+$n+\"`r`n\")}};"
                L"if($fb){$t3=$t+'C';$wr.WriteLine($t3+' UID SEARCH '+$fb);$wr.Flush();$r3=ImapRead $t3;"
                L"if($r3 -match ('(?m)^'+$t3+' OK')){$n=CntSearch $r3;if($n -ge 0){return ('* ESEARCH (TAG '+$t+') UID COUNT '+$n+\"`r`n\")}}};"
                L"return $r};"
                L"[void](ImapRead '*');$wr.WriteLine(('A1 LOGIN \"{0}\" \"{1}\"' -f $em,$pw));$wr.Flush();$r1=ImapRead 'A1';"
                L"if(-not ($r1 -and ($r1 -match '(?m)^A1 OK'))){$tc.Close();exit 67};"
                L"$wr.WriteLine('A2 EXAMINE INBOX');$wr.Flush();$r2=ImapRead 'A2';"
                L"if(-not ($r2 -and ($r2 -match '(?m)^A2 OK'))){$wr.WriteLine('A2B SELECT INBOX');$wr.Flush();$r2=ImapRead 'A2B'};"
                L"$ex=0;if($r2 -match '(?i)\\* (\\d+) EXISTS'){$ex=[int]$Matches[1]};"
                L"$today=(Get-Date).ToString('dd-MMM-yyyy',[System.Globalization.CultureInfo]::InvariantCulture);"
                L"$r3=QCount 'A3' 'X-GM-RAW \"in:inbox category:primary is:unread\"' 'UNSEEN';"
                L"if((CntSearch $r3) -lt 0){$wr.WriteLine('A3D STATUS INBOX (UNSEEN)');$wr.Flush();$r3s=ImapRead 'A3D';"
                L"if($r3s -match '(?i)UNSEEN\\s+(\\d+)'){$r3='* ESEARCH (TAG A3) UID COUNT '+$Matches[1]+\"`r`n\"}else{$r3=$r3+\"`n\"+$r2+\"`n\"+$r3s}};"
                L"$r4=QCount 'A4' 'X-GM-RAW \"in:inbox category:primary newer_than:1d is:unread\"' (\"UNSEEN SINCE $today\");"
                L"$r5=QCount 'A5' 'X-GM-RAW \"in:inbox is:starred\"' 'FLAGGED';"
                L"$r6='';"
                L"if($ex -gt 0){"
                L"$wr.WriteLine('A6A UID SEARCH X-GM-RAW \"in:inbox category:primary newer_than:90d\"');$wr.Flush();$u=TailIds (ImapRead 'A6A');"
                L"if($u.Count -lt 10){$wr.WriteLine('A6B UID SEARCH X-GM-RAW \"in:inbox category:primary\"');$wr.Flush();$u2=TailIds (ImapRead 'A6B');if($u2.Count -gt $u.Count){$u=$u2}};"
                L"if($u.Count -eq 0){$wr.WriteLine('A6C UID SEARCH ALL');$wr.Flush();$u=TailIds (ImapRead 'A6C')};"
                L"if($u.Count -gt 0){$us=($u -join ',');"
                L"$wr.WriteLine(\"A6F UID FETCH ${us} (UID FLAGS X-GM-THRID INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)])\");"
                L"$wr.Flush();$r6=ImapRead 'A6F'}else{"
                L"$st=[Math]::Max(1,$ex-9);"
                L"$wr.WriteLine(\"A6S FETCH ${st}:${ex} (UID FLAGS X-GM-THRID INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)])\");"
                L"$wr.Flush();$r6=ImapRead 'A6S'}};"
                L"try{$wr.WriteLine('A9 LOGOUT');$wr.Flush()}catch{};"
                L"$tc.Close();"
                L"Write-Output (\"`n\"+$r3+\"---PIKO_SPLIT---`n\"+$r4+\"---PIKO_SPLIT---`n\"+$r5+\"---PIKO_SPLIT---`n\"+$r6)";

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
                std::string diag;
                std::istringstream dss(sections[0]);
                std::string dl;
                std::string first_non_empty;
                while (std::getline(dss, dl)) {
                    while (!dl.empty() && (dl.back() == '\r' || dl.back() == ' ' || dl.back() == '\t')) dl.pop_back();
                    size_t lead = 0;
                    while (lead < dl.size() && (dl[lead] == ' ' || dl[lead] == '\t')) ++lead;
                    if (lead > 0) dl.erase(0, lead);
                    if (dl.empty()) continue;
                    if (first_non_empty.empty()) first_non_empty = dl;
                    if (dl.find(" NO ") != std::string::npos ||
                        dl.find(" BAD ") != std::string::npos ||
                        dl.find("ALERT") != std::string::npos) {
                        diag = dl;
                        break;
                    }
                }
                if (diag.empty()) diag = first_non_empty;
                if (diag.size() > 100) diag.resize(100);
                res.error = diag.empty() ? "Gmail search failed (check IMAP settings)." : ("Gmail IMAP: " + diag);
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

    void send_gmail_attachment_async(
        const std::string& from_email,
        const std::string& app_password,
        const std::string& to_email,
        const std::string& subject,
        const std::string& body,
        const std::string& file_path,
        std::function<void(bool ok, std::string err)> cb) override {
        std::thread([from_email, app_password, to_email, subject, body, file_path, cb = std::move(cb)]() {
            std::string clean_from = sanitize_single_line(from_email, false);
            std::string clean_pass = sanitize_single_line(app_password, true);
            std::string clean_to = sanitize_single_line(to_email, true);
            std::string clean_subj = sanitize_single_line(subject, false);
            std::string clean_body = sanitize_single_line(body, false);
            if (clean_from.empty() || clean_pass.empty() || clean_to.empty() || file_path.empty()) {
                if (cb) cb(false, "Missing email details or file.");
                return;
            }
            static const wchar_t* kSmtpScript =
                L"$ProgressPreference='SilentlyContinue';"
                L"[Console]::InputEncoding=[System.Text.Encoding]::UTF8;"
                L"[Console]::OutputEncoding=[System.Text.Encoding]::UTF8;"
                L"$from=[Console]::In.ReadLine();"
                L"$pass=[Console]::In.ReadLine();"
                L"$to=[Console]::In.ReadLine();"
                L"$subj=[Console]::In.ReadLine();"
                L"$bdy=[Console]::In.ReadLine();"
                L"$fpath=[Console]::In.ReadLine();"
                L"if(-not $from -or -not $pass -or -not $to -or -not $fpath){Write-Output 'Missing parameters';exit 1};"
                L"if(-not (Test-Path -LiteralPath $fpath)){Write-Output 'File not found';exit 1};"
                L"try{"
                L"$msg=New-Object System.Net.Mail.MailMessage;"
                L"$msg.From=$from;$msg.To.Add($to);$msg.Subject=$subj;$msg.Body=$bdy;"
                L"$att=New-Object System.Net.Mail.Attachment($fpath);"
                L"$msg.Attachments.Add($att);"
                L"$smtp=New-Object System.Net.Mail.SmtpClient('smtp.gmail.com',587);"
                L"$smtp.EnableSsl=$true;"
                L"$smtp.Timeout=30000;"
                L"$smtp.Credentials=New-Object System.Net.NetworkCredential($from,$pass);"
                L"$smtp.Send($msg);"
                L"$att.Dispose();$msg.Dispose();$smtp.Dispose();"
                L"exit 0"
                L"}catch{Write-Output $_.Exception.Message;exit 1}";

            std::string stdin_data = clean_from + "\n" + clean_pass + "\n" + clean_to + "\n" +
                                     clean_subj + "\n" + clean_body + "\n" + file_path + "\n";
            std::string b64 = encode_ps_utf16le_b64(kSmtpScript);
            std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand " + utf8_to_wide(b64);
            std::string out;
            DWORD exit_code = 1;
            bool ok = run_hidden_process(L"", cmd, stdin_data, 35000, out, exit_code) && exit_code == 0;
            if (cb) cb(ok, ok ? "" : sanitize_single_line(out, false));
        }).detach();
    }

    void start_gmail_idle_watcher(
        const std::string& email,
        const std::string& app_password,
        std::function<void(std::string raw_fetch)> on_new_mail) override {
        stop_gmail_idle_watcher();
        std::string clean_email = sanitize_single_line(email, false);
        std::string clean_pass = sanitize_single_line(app_password, true);
        if (clean_email.empty() || clean_pass.empty() || !on_new_mail) return;

        uint64_t my_gen = gmail_idle_gen_.fetch_add(1) + 1;
        std::thread([this, my_gen, clean_email, clean_pass, on_new_mail = std::move(on_new_mail)]() {
            static const wchar_t* kIdleScript =
                L"$ProgressPreference='SilentlyContinue';"
                L"[Console]::InputEncoding=[System.Text.Encoding]::UTF8;"
                L"[Console]::OutputEncoding=[System.Text.Encoding]::UTF8;"
                L"$em=[Console]::In.ReadLine();$pw=[Console]::In.ReadLine();"
                L"if(-not $em -or -not $pw){exit 67};"
                L"$tc=New-Object System.Net.Sockets.TcpClient('imap.gmail.com',993);"
                L"$ssl=New-Object System.Net.Security.SslStream($tc.GetStream(),$false);"
                L"$ssl.AuthenticateAsClient('imap.gmail.com');"
                L"$ssl.ReadTimeout=15000;$ssl.WriteTimeout=10000;"
                L"$rd=New-Object System.IO.StreamReader($ssl,[System.Text.Encoding]::UTF8);"
                L"$wr=New-Object System.IO.StreamWriter($ssl,(New-Object System.Text.UTF8Encoding($false)));$wr.NewLine=\"`r`n\";"
                L"function ImapIdleRead($t){$sb=New-Object System.Text.StringBuilder;"
                L"while(($l=$rd.ReadLine()) -ne $null){[void]$sb.AppendLine($l);"
                L"if($t -eq '*'){if($l -match '^\\* (OK|PREAUTH|BYE|NO|BAD)'){break}}"
                L"elseif($l -match ('^'+$t+' (OK|NO|BAD)')){break}};$sb.ToString()};"
                L"[void](ImapIdleRead '*');$wr.WriteLine(('A1 LOGIN \"{0}\" \"{1}\"' -f $em,$pw));$wr.Flush();$r1=ImapIdleRead 'A1';"
                L"if(-not ($r1 -and ($r1 -match '(?m)^A1 OK'))){$tc.Close();exit 67};"
                L"$wr.WriteLine('A2 SELECT INBOX');$wr.Flush();$r2=ImapIdleRead 'A2';"
                L"$lastEx=0;if($r2 -and ($r2 -match '(?i)\\* (\\d+) EXISTS')){$lastEx=[int]$Matches[1]};"
                L"$tag=3;"
                L"while($true){"
                L"$t='A'+$tag;$tag++;"
                L"$ssl.ReadTimeout=15000;$wr.WriteLine($t+' IDLE');$wr.Flush();"
                L"$idleReady=$false;$prePush=$false;$fetchSeq=0;"
                L"while($true){"
                L"$ack=$rd.ReadLine();"
                L"if($ack -eq $null){break};"
                L"if($ack -match '^\\+'){$idleReady=$true;break};"
                L"if($ack -match '(?i)^\\* (\\d+) EXISTS'){$n=[int]$Matches[1];if($n -gt $lastEx){$lastEx=$n;$fetchSeq=$n;$prePush=$true}else{$lastEx=$n}};"
                L"if($ack -match ('^'+$t+' (OK|NO|BAD)')){break};"
                L"};"
                L"if(-not $idleReady){break};"
                L"$ssl.ReadTimeout=240000;"
                L"$gotPush=$prePush;"
                L"if(-not $gotPush){"
                L"try{"
                L"while($true){"
                L"$ln=$rd.ReadLine();"
                L"if($ln -eq $null){throw 'EOF'};"
                L"if($ln -match '(?i)^\\* (\\d+) EXISTS'){"
                L"$n=[int]$Matches[1];if($n -gt $lastEx){$lastEx=$n;$fetchSeq=$n;$gotPush=$true;break}"
                L"else{$lastEx=$n}}"
                L"elseif($ln -match '(?i)^\\* (\\d+) RECENT'){$rc=[int]$Matches[1];if($rc -gt 0){$fetchSeq=$lastEx;$gotPush=$true;break}}"
                L"elseif($ln -match '(?i)^\\* BYE'){throw 'BYE'}"
                L"}}catch{if($_.Exception.InnerException -isnot [System.Net.Sockets.SocketException]){if($_.Exception.Message -eq 'EOF' -or $_.Exception.Message -eq 'BYE'){break}}}"
                L"};"
                L"$doneResp='';try{$ssl.ReadTimeout=10000;$wr.WriteLine('DONE');$wr.Flush();$doneResp=ImapIdleRead $t}catch{break};"
                L"if($doneResp -and ($doneResp -match '(?i)\\* (\\d+) EXISTS')){$dn=[int]$Matches[1];if($dn -gt $lastEx){$lastEx=$dn;$fetchSeq=$dn;$gotPush=$true}};"
                L"if($gotPush){"
                L"$fres='';"
                L"if($fetchSeq -gt 0){"
                L"try{"
                L"$ft='A'+$tag;$tag++;"
                L"$ssl.ReadTimeout=10000;"
                L"$wr.WriteLine($ft+' FETCH '+$fetchSeq+' (UID FLAGS X-GM-THRID INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)])');"
                L"$wr.Flush();$fres=ImapIdleRead $ft;"
                L"}catch{}"
                L"};"
                L"[Console]::WriteLine('PIKO_IDLE_BEGIN');"
                L"if($fres){[Console]::Write($fres);if(-not $fres.EndsWith(\"`n\")){[Console]::WriteLine('')}};"
                L"[Console]::WriteLine('PIKO_IDLE_END');"
                L"[Console]::Out.Flush();"
                L"}"
                L"};"
                L"try{$tc.Close()}catch{}";

            std::string stdin_creds = escape_imap_quoted(clean_email) + "\n" + escape_imap_quoted(clean_pass) + "\n";
            std::string b64 = encode_ps_utf16le_b64(kIdleScript);
            std::wstring cmd = L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand " + utf8_to_wide(b64);

            while (gmail_idle_gen_.load() == my_gen) {
                PROCESS_INFORMATION pi {};
                HANDLE out_read = nullptr;
                HANDLE in_write = nullptr;
                bool ok = spawn_hidden_process_with_pipes(L"", cmd, pi, out_read, in_write);

                if (ok) {
                    {
                        std::lock_guard<std::mutex> lock(gmail_idle_mu_);
                        if (gmail_idle_gen_.load() == my_gen) {
                            gmail_idle_proc_ = pi.hProcess;
                        } else {
                            TerminateProcess(pi.hProcess, 0);
                        }
                    }
                    DWORD written = 0;
                    WriteFile(in_write, stdin_creds.data(), static_cast<DWORD>(stdin_creds.size()), &written, nullptr);
                    CloseHandle(in_write);

                    std::string line_buf;
                    std::string fetch_payload;
                    bool capturing_fetch = false;
                    char buf[512];
                    DWORD rd = 0;
                    while (gmail_idle_gen_.load() == my_gen && ReadFile(out_read, buf, sizeof(buf), &rd, nullptr) && rd > 0) {
                        line_buf.append(buf, rd);
                        size_t nl = 0;
                        while ((nl = line_buf.find('\n')) != std::string::npos) {
                            std::string ln = line_buf.substr(0, nl);
                            line_buf.erase(0, nl + 1);
                            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
                            if (ln == "PIKO_IDLE_BEGIN") {
                                capturing_fetch = true;
                                fetch_payload.clear();
                            } else if (ln == "PIKO_IDLE_END") {
                                capturing_fetch = false;
                                if (gmail_idle_gen_.load() == my_gen) {
                                    on_new_mail(fetch_payload);
                                }
                                fetch_payload.clear();
                            } else if (capturing_fetch) {
                                fetch_payload += ln;
                                fetch_payload.push_back('\n');
                            }
                        }
                    }
                    WaitForSingleObject(pi.hProcess, 1500);
                    DWORD code = 0;
                    GetExitCodeProcess(pi.hProcess, &code);
                    {
                        std::lock_guard<std::mutex> lock(gmail_idle_mu_);
                        if (gmail_idle_proc_ == pi.hProcess) gmail_idle_proc_ = nullptr;
                    }
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                    CloseHandle(out_read);
                    if (code == 67) break; // Auth failure: don't spin reconnect
                }

                for (int w = 0; w < 25 && gmail_idle_gen_.load() == my_gen; ++w) {
                    Sleep(200);
                }
            }
        }).detach();
    }

    void stop_gmail_idle_watcher() override {
        gmail_idle_gen_.fetch_add(1);
        std::lock_guard<std::mutex> lock(gmail_idle_mu_);
        if (gmail_idle_proc_) {
            TerminateProcess(gmail_idle_proc_, 0);
            gmail_idle_proc_ = nullptr;
        }
    }

    void upload_temp_file_async(
        const std::string& file_path,
        std::function<void(bool ok, std::string url, std::string err)> cb) override {
        std::thread([file_path, cb = std::move(cb)]() {
            std::error_code ec;
            auto fsz = fs::file_size(fs::u8path(file_path), ec);
            if (ec) {
                if (cb) cb(false, "", "File not accessible.");
                return;
            }
            if (fsz > 200ULL * 1024ULL * 1024ULL) {
                if (cb) cb(false, "", "File exceeds 200 MB internet QR limit.");
                return;
            }

            std::wstring wpath = utf8_to_wide(file_path);
            // Primary: Litterbox (1h temporary direct HTTPS URL, no API key)
            {
                std::wstring cmd = L"curl.exe -sS -m 45 -F \"reqtype=fileupload\" -F \"time=1h\" -F \"fileToUpload=@\\\"" +
                                   wpath + L"\\\"\" https://litterbox.catbox.moe/resources/internals/api.php";
                std::string out;
                DWORD code = 1;
                if (run_hidden_process(L"", cmd, "", 50000, out, code) && code == 0) {
                    std::string u = sanitize_single_line(out, true);
                    if (u.rfind("https://", 0) == 0 && u.size() > 12) {
                        if (cb) cb(true, u, "");
                        return;
                    }
                }
            }

            // Fallback: tmpfiles.org (60 min expiry, rewrite to direct /dl/ download URL)
            {
                std::wstring cmd = L"curl.exe -sS -m 45 -F \"file=@\\\"" +
                                   wpath + L"\\\"\" https://tmpfiles.org/api/v1/upload";
                std::string out;
                DWORD code = 1;
                if (run_hidden_process(L"", cmd, "", 50000, out, code) && code == 0) {
                    Json j;
                    if (Json::parse(out, j) && j.is_object()) {
                        std::string u = j.get("data").get("url").as_string_or("");
                        if (!u.empty()) {
                            if (u.rfind("http://", 0) == 0) u.replace(0, 7, "https://");
                            size_t host_pos = u.find("tmpfiles.org/");
                            if (host_pos != std::string::npos && u.find("tmpfiles.org/dl/") == std::string::npos) {
                                u.insert(host_pos + 13, "dl/");
                            }
                            if (cb) cb(true, u, "");
                            return;
                        }
                    }
                }
            }

            if (cb) cb(false, "", "Temporary upload failed. Check internet connection.");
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

    void pick_file_async(std::function<void(bool ok, std::string path)> cb) override {
        HWND owner = hwnd_;
        std::thread([this, owner, cb = std::move(cb)]() {
            picking_file_.store(true);
            wchar_t buf[MAX_PATH] {};
            OPENFILENAMEW ofn {};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = owner;
            ofn.lpstrFilter = L"All Files (*.*)\0*.*\0";
            ofn.lpstrFile = buf;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            BOOL ok = GetOpenFileNameW(&ofn);
            picking_file_.store(false);
            if (ok) {
                cb(true, wide_to_utf8(buf));
            } else {
                cb(false, "");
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
            BringWindowToTop(hwnd_);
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

    bool is_clipboard_sensitive() override {
        static UINT fmt_exclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
        static UINT fmt_ignore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
        static UINT fmt_history = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
        if ((fmt_exclude && IsClipboardFormatAvailable(fmt_exclude)) ||
            (fmt_ignore && IsClipboardFormatAvailable(fmt_ignore))) {
            return true;
        }
        if (fmt_history && IsClipboardFormatAvailable(fmt_history)) {
            if (OpenClipboard(hwnd_)) {
                bool disallowed = false;
                HANDLE h = GetClipboardData(fmt_history);
                if (h) {
                    const DWORD* v = static_cast<const DWORD*>(GlobalLock(h));
                    if (v && *v == 0) disallowed = true;
                    if (v) GlobalUnlock(h);
                }
                CloseClipboard();
                if (disallowed) return true;
            }
        }
        return false;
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
        if (!is_safe_open_url(url, false)) return;
        std::wstring w = utf8_to_wide(url);
        if (!w.empty()) {
            ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }

    void reveal_file(const std::string& path) override {
        std::wstring w = utf8_to_wide(path);
        if (w.empty()) return;
        PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(w.c_str());
        if (pidl) {
            SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
            ILFree(pidl);
        }
    }

    void open_file_safely(const std::string& path) override {
        if (path.empty()) return;
        for (unsigned char ch : path) {
            if (ch < 0x20 || ch == 0x7F) return;
        }
        if ((path.size() >= 2 && path[0] == '\\' && path[1] == '\\') ||
            (path.size() >= 2 && path[0] == '/' && path[1] == '/')) {
            return;
        }
        std::error_code ec;
        fs::path fp = fs::u8path(path);
        fs::file_status sst = fs::symlink_status(fp, ec);
        if (ec || !fs::exists(sst) || fs::is_symlink(sst)) return;
        DWORD attrs = GetFileAttributesW(fp.wstring().c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return;
        std::string ext = fp.extension().u8string();
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (is_risky_executable_extension(ext)) {
            reveal_file(path);
            return;
        }
        std::wstring w = utf8_to_wide(path);
        if (!w.empty()) {
            ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }

    void lock_screen() override {
        LockWorkStation();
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
            backdrop_has_panel_ = false;
            if (use_gpu_comp_) live_comp_.set_backdrop_hidden();
            ShowWindow(hwnd_, SW_HIDE);
            return;
        }
        float scale = query_window_dpi_scale(hwnd_);
        dpi_scale_ = scale;

        logical_w_ = env_w + shadow_pad * 2.0f;
        logical_h_ = env_h + shadow_pad * 1.5f;
        int px_w = std::max(1, static_cast<int>(std::ceil(logical_w_ * scale)));
        int px_h = std::max(1, static_cast<int>(std::ceil(logical_h_ * scale)));

        int scr_w = GetSystemMetrics(SM_CXSCREEN);
        int x = (scr_w - px_w) / 2;
        int y = static_cast<int>(std::round((top_offset - shadow_pad * 0.25f) * scale));

        bool was_vis = (IsWindowVisible(hwnd_) != FALSE);

        active_shadow_pad_ = shadow_pad;
        flat_top_ = (top_offset <= 0.1f);
        active_pill_x_ = (logical_w_ - pill_w) * 0.5f;
        active_pill_y_ = (pill_h <= 10.0f) ? 2.0f : (shadow_pad * 0.25f);
        active_pill_w_ = pill_w;
        active_pill_h_ = pill_h;

        if (use_gpu_comp_) {
            bool need_pos = (!was_vis || x != win_x_ || y != win_y_ || px_w != win_px_w_ || px_h != win_px_h_);
            win_x_ = x;
            win_y_ = y;
            win_px_w_ = px_w;
            win_px_h_ = px_h;
            if (was_vis && need_pos) {
                SetWindowPos(hwnd_, HWND_TOPMOST, x, y, px_w, px_h, SWP_NOACTIVATE | SWP_NOREDRAW);
            }
            render_layered();
            if (!was_vis) {
                SetWindowPos(hwnd_, HWND_TOPMOST, x, y, px_w, px_h,
                             SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOREDRAW);
            }
            return;
        }

        RECT prev_pill_scr {
            win_x_ + static_cast<int>(std::floor(active_pill_x_ * scale)) - 6,
            win_y_ + static_cast<int>(std::floor(active_pill_y_ * scale)) - 2,
            win_x_ + static_cast<int>(std::ceil((active_pill_x_ + active_pill_w_) * scale)) + 6,
            win_y_ + static_cast<int>(std::ceil((active_pill_y_ + active_pill_h_) * scale)) + 8
        };

        ShellVisuals sv_now = ctrl_->shell_visuals();
        bool cur_panel = (sv_now.mode == IslandMode::Expanded ||
                          sv_now.mode == IslandMode::DropTarget ||
                          sv_now.mode == IslandMode::MailAlert ||
                          sv_now.mode == IslandMode::UpdateAlert ||
                          sv_now.mode == IslandMode::Spotlight ||
                          sv_now.mode == IslandMode::QuickMenu);
        bool prev_has_panel = backdrop_has_panel_;
        ULONGLONG now_ms = GetTickCount64();
        if (!cur_panel && prev_has_panel) {
            backdrop_panel_exit_ms_ = now_ms;
        }
        backdrop_has_panel_ = cur_panel;

        int vx0 = GetSystemMetrics(SM_XVIRTUALSCREEN);
        int vy0 = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (vw <= 0) { vx0 = 0; vw = scr_w; }
        if (vh <= 0) { vy0 = 0; vh = GetSystemMetrics(SM_CYSCREEN); }
        int vx1 = vx0 + vw;
        int vy1 = vy0 + vh;

        int cl_x = std::max(vx0, x);
        int cl_y = std::max(vy0, y);
        int cl_r = std::min(vx1, x + px_w);
        int cl_b = std::min(vy1, y + px_h);

        HWND fg = GetForegroundWindow();
        bool covered = (backdrop_bmp_ != nullptr &&
                        cl_x >= backdrop_px_x_ &&
                        cl_y >= backdrop_px_y_ &&
                        cl_r <= (backdrop_px_x_ + backdrop_px_w_) &&
                        cl_b <= (backdrop_px_y_ + backdrop_px_h_));
        bool fg_changed = (!cur_panel && was_vis && !prev_has_panel &&
                           fg != hwnd_ && fg != last_fg_hwnd_ &&
                           (now_ms - backdrop_panel_exit_ms_) > 450ULL &&
                           (now_ms - last_backdrop_cap_ms_) > 250ULL);
        bool moved_jump = (was_vis && (std::abs(x - win_x_) > 24 || std::abs(y - win_y_) > 24));
        bool need_cap = (sv_now.mode != IslandMode::Hidden && sv_now.mode != IslandMode::Tucked) &&
                        (!backdrop_bmp_ || !was_vis || moved_jump || (cur_panel && !prev_has_panel) ||
                         (!cur_panel && (!covered || fg_changed)));

        if (need_cap) {
            int env_pad = std::max(24, static_cast<int>(std::ceil(48.0f * scale)));
            int base_w = cur_panel
                             ? std::max(px_w + env_pad * 2, static_cast<int>(std::ceil(1400.0f * scale)))
                             : std::max(px_w + env_pad * 2, static_cast<int>(std::ceil(380.0f * scale)));
            int base_h = cur_panel
                             ? std::max(px_h + env_pad * 2, static_cast<int>(std::ceil(720.0f * scale)))
                             : std::max(px_h + env_pad * 2, static_cast<int>(std::ceil(140.0f * scale)));
            int want_l = std::max(vx0, x + (px_w - base_w) / 2);
            int want_t = std::max(vy0, y - env_pad);
            int want_r = std::min(vx1, want_l + base_w);
            int want_b = std::min(vy1, want_t + base_h);
            if (want_r > want_l && want_b > want_t) {
                pending_cap_x_ = want_l;
                pending_cap_y_ = want_t;
                pending_cap_w_ = want_r - want_l;
                pending_cap_h_ = want_b - want_t;
                pending_mask_valid_ = (was_vis && !prev_has_panel);
                pending_mask_rect_ = prev_pill_scr;
                backdrop_dirty_ = true;
                last_fg_hwnd_ = fg;
                last_backdrop_cap_ms_ = now_ms;
            }
        }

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
            return mod ? reinterpret_cast<NetFn>(reinterpret_cast<void*>(GetProcAddress(mod, "InternetGetConnectedState"))) : nullptr;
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
                if (auto fn = reinterpret_cast<GetDpiFn>(reinterpret_cast<void*>(GetProcAddress(u32, "GetDpiForWindow")))) {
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
        return (idx >= 1 && idx <= kHotkeyCount) ? hotkey_ok_[idx] : false;
    }

    bool poll_hwinfo_stats(HardwareStats& out) override {
        return hw_mon_.poll(out);
    }

    bool get_system_volume(float& out_level, bool& out_muted) override {
        return audio_vol_.get_volume(out_level, out_muted);
    }

    void set_system_volume(float level) override {
        audio_vol_.set_volume(level);
    }

    void set_system_mute(bool muted) override {
        audio_vol_.set_mute(muted);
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
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps {};
                BeginPaint(hwnd, &ps);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_PIKO_HOTKEYS: {
                HotkeyBinding hb[kHotkeyCount];
                {
                    std::lock_guard<std::mutex> lock(hotkeys_mu_);
                    for (int i = 0; i < kHotkeyCount; ++i) hb[i] = pending_hotkeys_[i];
                }
                apply_hotkeys_ui(hb);
                return 0;
            }
            case WM_PIKO_FRAME: {
                frame_posted_.store(false, std::memory_order_release);
                if (anim_active_ && ctrl_) {
                    LARGE_INTEGER now {};
                    QueryPerformanceCounter(&now);
                    double dt = (qpc_freq_.QuadPart > 0)
                                    ? static_cast<double>(now.QuadPart - last_qpc_.QuadPart) /
                                          static_cast<double>(qpc_freq_.QuadPart)
                                    : (1.0 / 120.0);
                    last_qpc_ = now;
                    if (!ctrl_->on_tick(dt)) {
                        set_animating(false);
                    }
                }
                return 0;
            }
            case WM_TIMER:
                if (wp == kSecondTimerId && ctrl_) {
                    ctrl_->on_second_tick();
                    if (IsWindowVisible(hwnd) && !picking_file_.load() && GetCapture() != hwnd) {
                        POINT cp {};
                        if (GetCursorPos(&cp) && ScreenToClient(hwnd, &cp)) {
                            Point lp{static_cast<float>(cp.x) / dpi_scale_, static_cast<float>(cp.y) / dpi_scale_};
                            bool compact = (active_pill_h_ <= 46.0f);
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
                if (ctrl_ && !ctrl_->is_recording_hotkey() && wp >= 1 && wp <= kHotkeyCount) {
                    ctrl_->on_hotkey(static_cast<HotkeyId>(wp));
                }
                return 0;
            case WM_NCHITTEST: {
                POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                ScreenToClient(hwnd, &pt);
                Point p{static_cast<float>(pt.x) / dpi_scale_, static_cast<float>(pt.y) / dpi_scale_};
                bool compact = (active_pill_h_ <= 46.0f);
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
                    bool compact = (active_pill_h_ <= 46.0f);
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
                    if (ctrl_->is_recording_hotkey()) return 0;
                    wchar_t wc = static_cast<wchar_t>(wp);
                    if (wc >= 0x20 && wc != 0x7F) {
                        ctrl_->on_key_char(wide_to_utf8(std::wstring(1, wc)));
                    }
                }
                return 0;
            case WM_SYSKEYDOWN:
            case WM_KEYDOWN:
                if (ctrl_ && ctrl_->is_recording_hotkey()) {
                    if (wp == VK_ESCAPE) {
                        ctrl_->on_key_special(3, false);
                    } else if (wp != VK_CONTROL && wp != VK_MENU && wp != VK_SHIFT &&
                               wp != VK_LWIN && wp != VK_RWIN && wp != VK_LCONTROL &&
                               wp != VK_RCONTROL && wp != VK_LMENU && wp != VK_RMENU &&
                               wp != VK_LSHIFT && wp != VK_RSHIFT) {
                        uint32_t mods = 0;
                        if (GetKeyState(VK_CONTROL) & 0x8000) mods |= kModCtrl;
                        if (GetKeyState(VK_MENU) & 0x8000) mods |= kModAlt;
                        if (GetKeyState(VK_SHIFT) & 0x8000) mods |= kModShift;
                        if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) mods |= kModSuper;
                        ctrl_->on_hotkey_record_key(mods, static_cast<uint32_t>(wp));
                    }
                    return 0;
                }
                if (msg == WM_SYSKEYDOWN) return DefWindowProcW(hwnd, msg, wp, lp);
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
                        case ID_TRAY_SPOTLIGHT: ctrl_->toggle_spotlight(); break;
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
                stop_gmail_idle_watcher();
                stop_pacing_thread();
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
        AppendMenuW(menu, MF_STRING, ID_TRAY_SPOTLIGHT, L"Spotlight Search (Alt+Space)");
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

    static std::string ascii_lower(std::string s) {
        for (char& c : s) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        return s;
    }

    static bool ends_with_str(const std::string& s, const std::string& suffix) {
        return s.size() >= suffix.size() &&
               s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    static std::string strip_badge_prefix(std::string s) {
        if (s.size() >= 4 && s[0] == '(') {
            size_t close = s.find(')');
            if (close != std::string::npos && close > 1 && close <= 5) {
                bool digits = true;
                for (size_t i = 1; i < close; ++i) {
                    if (s[i] < '0' || s[i] > '9') {
                        digits = false;
                        break;
                    }
                }
                if (digits && close + 1 < s.size() && s[close + 1] == ' ') {
                    return s.substr(close + 2);
                }
            }
        }
        return s;
    }

    void poll_media_window_fallback(MediaInfo& out) {
        struct EnumCtx {
            MediaInfo best;
            int best_prio = 0;
        } ctx;

        EnumWindows([](HWND hw, LPARAM lp) -> BOOL {
            if (!IsWindowVisible(hw)) return TRUE;
            wchar_t txt[512] {};
            int len = GetWindowTextW(hw, txt, 512);
            if (len <= 0) return TRUE;
            std::string raw_title = wide_to_utf8(std::wstring(txt, len));
            if (raw_title.empty()) return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(hw, &pid);
            if (!pid) return TRUE;
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!hp) return TRUE;
            wchar_t exe[MAX_PATH] {};
            DWORD sz = MAX_PATH;
            std::string exe_name;
            if (QueryFullProcessImageNameW(hp, 0, exe, &sz)) {
                std::string full = wide_to_utf8(std::wstring(exe, sz));
                size_t slash = full.find_last_of("\\/");
                exe_name = ascii_lower(slash != std::string::npos ? full.substr(slash + 1) : full);
            }
            CloseHandle(hp);
            if (exe_name.empty()) return TRUE;

            auto* ctx_ptr = reinterpret_cast<EnumCtx*>(lp);
            MediaInfo cand;
            int prio = 0;

            if (exe_name == "spotify.exe") {
                size_t sep = raw_title.find(" - ");
                if (sep != std::string::npos) {
                    cand.active = true;
                    cand.playing = true;
                    cand.is_browser = false;
                    cand.player = "Spotify";
                    cand.artist = raw_title.substr(0, sep);
                    cand.title = raw_title.substr(sep + 3);
                    prio = 3;
                }
            } else if (exe_name == "vlc.exe") {
                static const std::string kVlc = " - VLC media player";
                if (ends_with_str(raw_title, kVlc)) {
                    std::string sub = raw_title.substr(0, raw_title.size() - kVlc.size());
                    if (!sub.empty()) {
                        cand.active = true;
                        cand.playing = true;
                        cand.is_browser = false;
                        cand.player = "VLC";
                        size_t sep = sub.find(" - ");
                        if (sep != std::string::npos) {
                            cand.artist = sub.substr(0, sep);
                            cand.title = sub.substr(sep + 3);
                        } else {
                            cand.title = sub;
                            cand.artist = "VLC";
                        }
                        prio = 3;
                    }
                }
            } else {
                std::string browser;
                std::string tab = raw_title;
                struct SuffixMap {
                    const char* exe;
                    const char* suffix;
                    const char* label;
                };
                static const SuffixMap kBrowsers[] = {
                    {"chrome.exe", " - Google Chrome", "Chrome"},
                    {"msedge.exe", " - Microsoft Edge", "Edge"},
                    {"msedge.exe", " - Microsoft\xE2\x80\x8B Edge", "Edge"},
                    {"brave.exe", " - Brave", "Brave"},
                    {"firefox.exe", " \xE2\x80\x94 Mozilla Firefox", "Firefox"},
                    {"firefox.exe", " - Mozilla Firefox", "Firefox"},
                    {"opera.exe", " - Opera", "Opera"},
                    {"vivaldi.exe", " - Vivaldi", "Vivaldi"},
                };
                for (const auto& b : kBrowsers) {
                    if (exe_name == b.exe && ends_with_str(tab, b.suffix)) {
                        browser = b.label;
                        tab = tab.substr(0, tab.size() - std::string(b.suffix).size());
                        break;
                    }
                }
                if (!browser.empty()) {
                    tab = strip_badge_prefix(tab);
                    if (ends_with_str(tab, " - YouTube Music")) {
                        std::string sub = tab.substr(0, tab.size() - 16);
                        if (!sub.empty()) {
                            cand.active = true;
                            cand.playing = true;
                            cand.is_browser = true;
                            cand.player = "YouTube Music";
                            size_t sep = sub.find(" - ");
                            if (sep != std::string::npos && sep > 0 && sep + 3 < sub.size()) {
                                cand.title = sub.substr(0, sep);
                                cand.artist = sub.substr(sep + 3);
                            } else {
                                cand.title = sub;
                                cand.artist = "YouTube Music";
                            }
                            prio = 3;
                        }
                    } else if (tab == "YouTube Music") {
                        cand.active = true;
                        cand.playing = false;
                        cand.is_browser = true;
                        cand.player = "YouTube Music";
                        cand.title = "YouTube Music";
                        cand.artist = browser;
                        prio = 1;
                    } else if (ends_with_str(tab, " - YouTube")) {
                        std::string sub = tab.substr(0, tab.size() - 10);
                        if (!sub.empty()) {
                            cand.active = true;
                            cand.playing = true;
                            cand.is_browser = true;
                            cand.player = "YouTube";
                            size_t sep = sub.find(" - ");
                            if (sep != std::string::npos && sep > 0 && sep + 3 < sub.size()) {
                                cand.artist = sub.substr(0, sep);
                                cand.title = sub.substr(sep + 3);
                            } else {
                                cand.title = sub;
                                cand.artist = "YouTube";
                            }
                            prio = 2;
                        }
                    } else if (ends_with_str(tab, " - Spotify")) {
                        std::string sub = tab.substr(0, tab.size() - 10);
                        if (!sub.empty()) {
                            cand.active = true;
                            cand.playing = true;
                            cand.is_browser = true;
                            cand.player = "Spotify Web";
                            size_t bullet = sub.find(" \xE2\x80\xA2 ");
                            size_t sep = sub.find(" - ");
                            if (bullet != std::string::npos && bullet > 0 && bullet + 5 < sub.size()) {
                                cand.title = sub.substr(0, bullet);
                                cand.artist = sub.substr(bullet + 5);
                            } else if (sep != std::string::npos && sep > 0 && sep + 3 < sub.size()) {
                                cand.title = sub.substr(0, sep);
                                cand.artist = sub.substr(sep + 3);
                            } else {
                                cand.title = sub;
                                cand.artist = "Spotify Web";
                            }
                            prio = 3;
                        }
                    } else if (ends_with_str(tab, " - SoundCloud")) {
                        std::string sub = tab.substr(0, tab.size() - 13);
                        if (!sub.empty()) {
                            cand.active = true;
                            cand.playing = true;
                            cand.is_browser = true;
                            cand.player = "SoundCloud";
                            size_t by = sub.find(" by ");
                            if (by != std::string::npos && by > 0 && by + 4 < sub.size()) {
                                cand.title = sub.substr(0, by);
                                cand.artist = sub.substr(by + 4);
                            } else {
                                cand.title = sub;
                                cand.artist = "SoundCloud";
                            }
                            prio = 2;
                        }
                    }
                }
            }

            if (prio > ctx_ptr->best_prio) {
                ctx_ptr->best = std::move(cand);
                ctx_ptr->best_prio = prio;
                if (prio >= 3) return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));

        if (ctx.best_prio > 0) {
            out = std::move(ctx.best);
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

    void capture_and_build_backdrop() {
        backdrop_dirty_ = false;
        if (!dc_rt_ || pending_cap_w_ < 8 || pending_cap_h_ < 8) return;

        int cw = pending_cap_w_;
        int ch = pending_cap_h_;
        HDC scr_dc = GetDC(nullptr);
        if (!scr_dc) return;

        HDC mem_dc = CreateCompatibleDC(scr_dc);
        BITMAPINFO bmi {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = cw;
        bmi.bmiHeader.biHeight = -ch;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* raw_bits = nullptr;
        HBITMAP cap_bmp = CreateDIBSection(scr_dc, &bmi, DIB_RGB_COLORS, &raw_bits, nullptr, 0);
        if (!mem_dc || !cap_bmp || !raw_bits) {
            if (cap_bmp) DeleteObject(cap_bmp);
            if (mem_dc) DeleteDC(mem_dc);
            ReleaseDC(nullptr, scr_dc);
            return;
        }
        HGDIOBJ old_bmp = SelectObject(mem_dc, cap_bmp);
        BOOL blit_ok = BitBlt(mem_dc, 0, 0, cw, ch, scr_dc, pending_cap_x_, pending_cap_y_, SRCCOPY);
        SelectObject(mem_dc, old_bmp);
        ReleaseDC(nullptr, scr_dc);

        if (!blit_ok) {
            DeleteObject(cap_bmp);
            DeleteDC(mem_dc);
            return;
        }

        uint32_t* px = static_cast<uint32_t*>(raw_bits);

        // Inpaint previous small compact pill area using adjacent clean desktop pixels to avoid self-darkening
        if (pending_mask_valid_) {
            int ml = std::max(0, static_cast<int>(pending_mask_rect_.left) - pending_cap_x_);
            int mt = std::max(0, static_cast<int>(pending_mask_rect_.top) - pending_cap_y_);
            int mr = std::min(cw, static_cast<int>(pending_mask_rect_.right) - pending_cap_x_);
            int mb = std::min(ch, static_cast<int>(pending_mask_rect_.bottom) - pending_cap_y_);
            if (mr > ml && mb > mt && (mb - mt) < ch - 8) {
                int xl = std::max(0, ml - 4);
                int xr = std::min(cw - 1, mr + 3);
                int yb = std::min(ch - 1, mb + 4);
                int mw = std::max(1, mr - ml);
                for (int y = mt; y < mb; ++y) {
                    int row_off = y * cw;
                    uint32_t pl = px[row_off + xl];
                    uint32_t pr = px[row_off + xr];
                    for (int x = ml; x < mr; ++x) {
                        uint32_t pb = px[yb * cw + x];
                        float u = static_cast<float>(x - ml) / static_cast<float>(mw);
                        int hb = static_cast<int>((pl & 0xFF) * (1.0f - u) + (pr & 0xFF) * u);
                        int hg = static_cast<int>(((pl >> 8) & 0xFF) * (1.0f - u) + ((pr >> 8) & 0xFF) * u);
                        int hr = static_cast<int>(((pl >> 16) & 0xFF) * (1.0f - u) + ((pr >> 16) & 0xFF) * u);
                        int ob = (hb + static_cast<int>(pb & 0xFF)) >> 1;
                        int og = (hg + static_cast<int>((pb >> 8) & 0xFF)) >> 1;
                        int or_ = (hr + static_cast<int>((pb >> 16) & 0xFF)) >> 1;
                        px[row_off + x] = (0xFFu << 24) |
                                          (static_cast<uint32_t>(or_) << 16) |
                                          (static_cast<uint32_t>(og) << 8) |
                                          static_cast<uint32_t>(ob);
                    }
                }
            }
        }

        // 2x downsample for subtle crisp Gaussian approximation
        const int ds = 2;
        int dw = std::max(8, cw / ds);
        int dh = std::max(8, ch / ds);
        std::vector<uint32_t> buf(static_cast<size_t>(dw * dh), 0xFF000000u);
        std::vector<uint32_t> tmp(static_cast<size_t>(dw * dh), 0xFF000000u);

        for (int dy = 0; dy < dh; ++dy) {
            int y0 = dy * ds;
            int y1 = std::min(ch, y0 + ds);
            for (int dx = 0; dx < dw; ++dx) {
                int x0 = dx * ds;
                int x1 = std::min(cw, x0 + ds);
                int sb = 0, sg = 0, sr = 0, cnt = 0;
                for (int sy = y0; sy < y1; ++sy) {
                    const uint32_t* row = px + sy * cw;
                    for (int sx = x0; sx < x1; ++sx) {
                        uint32_t c = row[sx];
                        sb += static_cast<int>(c & 0xFF);
                        sg += static_cast<int>((c >> 8) & 0xFF);
                        sr += static_cast<int>((c >> 16) & 0xFF);
                        ++cnt;
                    }
                }
                if (cnt > 0) {
                    buf[static_cast<size_t>(dy * dw + dx)] =
                        (0xFFu << 24) |
                        (static_cast<uint32_t>(sr / cnt) << 16) |
                        (static_cast<uint32_t>(sg / cnt) << 8) |
                        static_cast<uint32_t>(sb / cnt);
                }
            }
        }

        DeleteObject(cap_bmp);
        DeleteDC(mem_dc);

        // Save crisp 2x downsampled copy for ultra-clear compact Idle pill glass (~2.3px light frost)
        std::vector<uint32_t> cbuf = buf;
        std::vector<uint32_t> ctmp(cbuf.size(), 0xFF000000u);
        {
            constexpr int CR = 1;
            constexpr int CK = 2 * CR + 1;
            for (int pass = 0; pass < 2; ++pass) {
                for (int y = 0; y < dh; ++y) {
                    const uint32_t* srow = cbuf.data() + y * dw;
                    uint32_t* drow = ctmp.data() + y * dw;
                    int sb = 0, sg = 0, sr = 0;
                    for (int k = -CR; k <= CR; ++k) {
                        uint32_t p = srow[std::max(0, std::min(dw - 1, k))];
                        sb += static_cast<int>(p & 0xFF);
                        sg += static_cast<int>((p >> 8) & 0xFF);
                        sr += static_cast<int>((p >> 16) & 0xFF);
                    }
                    for (int x = 0; x < dw; ++x) {
                        drow[x] = (0xFFu << 24) |
                                  (static_cast<uint32_t>(sr / CK) << 16) |
                                  (static_cast<uint32_t>(sg / CK) << 8) |
                                  static_cast<uint32_t>(sb / CK);
                        uint32_t p_out = srow[std::max(0, x - CR)];
                        uint32_t p_in = srow[std::min(dw - 1, x + CR + 1)];
                        sb += static_cast<int>(p_in & 0xFF) - static_cast<int>(p_out & 0xFF);
                        sg += static_cast<int>((p_in >> 8) & 0xFF) - static_cast<int>((p_out >> 8) & 0xFF);
                        sr += static_cast<int>((p_in >> 16) & 0xFF) - static_cast<int>((p_out >> 16) & 0xFF);
                    }
                }
                for (int x = 0; x < dw; ++x) {
                    int sb = 0, sg = 0, sr = 0;
                    for (int k = -CR; k <= CR; ++k) {
                        uint32_t p = ctmp[static_cast<size_t>(std::max(0, std::min(dh - 1, k)) * dw + x)];
                        sb += static_cast<int>(p & 0xFF);
                        sg += static_cast<int>((p >> 8) & 0xFF);
                        sr += static_cast<int>((p >> 16) & 0xFF);
                    }
                    for (int y = 0; y < dh; ++y) {
                        cbuf[static_cast<size_t>(y * dw + x)] =
                            (0xFFu << 24) |
                            (static_cast<uint32_t>(sr / CK) << 16) |
                            (static_cast<uint32_t>(sg / CK) << 8) |
                            static_cast<uint32_t>(sb / CK);
                        uint32_t p_out = ctmp[static_cast<size_t>(std::max(0, y - CR) * dw + x)];
                        uint32_t p_in = ctmp[static_cast<size_t>(std::min(dh - 1, y + CR + 1) * dw + x)];
                        sb += static_cast<int>(p_in & 0xFF) - static_cast<int>(p_out & 0xFF);
                        sg += static_cast<int>((p_in >> 8) & 0xFF) - static_cast<int>((p_out >> 8) & 0xFF);
                        sr += static_cast<int>((p_in >> 16) & 0xFF) - static_cast<int>((p_out >> 16) & 0xFF);
                    }
                }
            }
            for (size_t i = 0; i < cbuf.size(); ++i) {
                uint32_t c = cbuf[i];
                int b = static_cast<int>(c & 0xFF);
                int g = static_cast<int>((c >> 8) & 0xFF);
                int r = static_cast<int>((c >> 16) & 0xFF);
                int lum = (r * 30 + g * 59 + b * 11) / 100;
                if (lum > 175) {
                    float target = 175.0f + static_cast<float>(lum - 175) * 0.45f;
                    float sc = target / static_cast<float>(lum);
                    r = std::min(255, static_cast<int>(r * sc));
                    g = std::min(255, static_cast<int>(g * sc));
                    b = std::min(255, static_cast<int>(b * sc));
                }
                cbuf[i] = (0xFFu << 24) |
                          (static_cast<uint32_t>(r) << 16) |
                          (static_cast<uint32_t>(g) << 8) |
                          static_cast<uint32_t>(b);
            }
        }

        // 2-pass separable sliding box blur (R = 2 -> lighter translucent titanium glass frost)
        constexpr int R = 2;
        constexpr int K = 2 * R + 1;
        for (int pass = 0; pass < 2; ++pass) {
            // Horizontal pass: buf -> tmp
            for (int y = 0; y < dh; ++y) {
                const uint32_t* srow = buf.data() + y * dw;
                uint32_t* drow = tmp.data() + y * dw;
                int sb = 0, sg = 0, sr = 0;
                for (int k = -R; k <= R; ++k) {
                    uint32_t p = srow[std::max(0, std::min(dw - 1, k))];
                    sb += static_cast<int>(p & 0xFF);
                    sg += static_cast<int>((p >> 8) & 0xFF);
                    sr += static_cast<int>((p >> 16) & 0xFF);
                }
                for (int x = 0; x < dw; ++x) {
                    drow[x] = (0xFFu << 24) |
                              (static_cast<uint32_t>(sr / K) << 16) |
                              (static_cast<uint32_t>(sg / K) << 8) |
                              static_cast<uint32_t>(sb / K);
                    uint32_t p_out = srow[std::max(0, x - R)];
                    uint32_t p_in = srow[std::min(dw - 1, x + R + 1)];
                    sb += static_cast<int>(p_in & 0xFF) - static_cast<int>(p_out & 0xFF);
                    sg += static_cast<int>((p_in >> 8) & 0xFF) - static_cast<int>((p_out >> 8) & 0xFF);
                    sr += static_cast<int>((p_in >> 16) & 0xFF) - static_cast<int>((p_out >> 16) & 0xFF);
                }
            }
            // Vertical pass: tmp -> buf
            for (int x = 0; x < dw; ++x) {
                int sb = 0, sg = 0, sr = 0;
                for (int k = -R; k <= R; ++k) {
                    uint32_t p = tmp[static_cast<size_t>(std::max(0, std::min(dh - 1, k)) * dw + x)];
                    sb += static_cast<int>(p & 0xFF);
                    sg += static_cast<int>((p >> 8) & 0xFF);
                    sr += static_cast<int>((p >> 16) & 0xFF);
                }
                for (int y = 0; y < dh; ++y) {
                    buf[static_cast<size_t>(y * dw + x)] =
                        (0xFFu << 24) |
                        (static_cast<uint32_t>(sr / K) << 16) |
                        (static_cast<uint32_t>(sg / K) << 8) |
                        static_cast<uint32_t>(sb / K);
                    uint32_t p_out = tmp[static_cast<size_t>(std::max(0, y - R) * dw + x)];
                    uint32_t p_in = tmp[static_cast<size_t>(std::min(dh - 1, y + R + 1) * dw + x)];
                    sb += static_cast<int>(p_in & 0xFF) - static_cast<int>(p_out & 0xFF);
                    sg += static_cast<int>((p_in >> 8) & 0xFF) - static_cast<int>((p_out >> 8) & 0xFF);
                    sr += static_cast<int>((p_in >> 16) & 0xFF) - static_cast<int>((p_out >> 16) & 0xFF);
                }
            }
        }

        // Adaptive highlight-only shoulder: preserves dark/mid/colored wallpapers at full richness while taming bright white pages
        for (size_t i = 0; i < buf.size(); ++i) {
            uint32_t c = buf[i];
            int b = static_cast<int>(c & 0xFF);
            int g = static_cast<int>((c >> 8) & 0xFF);
            int r = static_cast<int>((c >> 16) & 0xFF);
            int lum = (r * 30 + g * 59 + b * 11) / 100;
            if (lum > 140) {
                float target = 140.0f + static_cast<float>(lum - 140) * 0.35f;
                float sc = target / static_cast<float>(lum);
                r = std::min(255, static_cast<int>(r * sc));
                g = std::min(255, static_cast<int>(g * sc));
                b = std::min(255, static_cast<int>(b * sc));
            }
            buf[i] = (0xFFu << 24) |
                     (static_cast<uint32_t>(r) << 16) |
                     (static_cast<uint32_t>(g) << 8) |
                     static_cast<uint32_t>(b);
        }

        safe_release(backdrop_bmp_);
        safe_release(backdrop_compact_bmp_);
        D2D1_BITMAP_PROPERTIES bprops = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (SUCCEEDED(dc_rt_->CreateBitmap(
                D2D1::SizeU(static_cast<UINT32>(dw), static_cast<UINT32>(dh)),
                buf.data(),
                static_cast<UINT32>(dw * 4),
                bprops,
                &backdrop_bmp_)) && backdrop_bmp_) {
            backdrop_px_x_ = pending_cap_x_;
            backdrop_px_y_ = pending_cap_y_;
            backdrop_px_w_ = cw;
            backdrop_px_h_ = ch;
            dc_rt_->CreateBitmap(
                D2D1::SizeU(static_cast<UINT32>(dw), static_cast<UINT32>(dh)),
                cbuf.data(),
                static_cast<UINT32>(dw * 4),
                bprops,
                &backdrop_compact_bmp_);
        }
    }

    static float query_window_dpi_scale(HWND hw) {
        UINT dpi = 96;
        if (hw) {
            if (HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
                using GetDpiFn = UINT(WINAPI*)(HWND);
                if (auto fn = reinterpret_cast<GetDpiFn>(reinterpret_cast<void*>(GetProcAddress(u32, "GetDpiForWindow")))) {
                    UINT d = fn(hw);
                    if (d > 0) dpi = d;
                }
            }
        }
        return static_cast<float>(dpi) / 96.0f;
    }

    void release_d2d_caches() {
        for (auto& kv : icon_cache_) {
            if (kv.second) kv.second->Release();
        }
        icon_cache_.clear();
        for (auto& kv : image_cache_) {
            if (kv.second) kv.second->Release();
        }
        image_cache_.clear();
    }

    void render_gpu_composition() {
        if (!ctrl_ || !live_comp_.ready() || win_px_w_ <= 0 || win_px_h_ <= 0) return;
        if (!live_comp_.resize_if_needed(win_px_w_, win_px_h_)) return;

        ShellVisuals sv = ctrl_->shell_visuals();
        const float sc = dpi_scale_;
        live_comp_.set_root_opacity(sv.window_alpha);
        if (sv.mode == IslandMode::Hidden || sv.mode == IslandMode::Tucked || sv.window_alpha <= 0.005f) {
            live_comp_.set_backdrop_hidden();
        } else {
            float px = (logical_w_ - sv.pill_w) * 0.5f;
            float py = active_shadow_pad_ * 0.25f;
            if (py + sv.pill_h > logical_h_ - 2.0f) {
                py = std::max(0.0f, logical_h_ - sv.pill_h - 2.0f);
            }
            const float pivot_x = logical_w_ * 0.5f;
            const float pivot_y = py + sv.pill_h * 0.5f;
            const float bx = sv.window_scale_x;
            const float by = sv.window_scale_y;
            const float b_rad_sc = std::min(bx, by);
            const float yn = sv.window_y_nudge;
            auto xform_slot = [&](int idx, float rx, float ry, float rw, float rh, float rr, bool ft, bool cb) {
                float nw = rw * bx;
                float nh = rh * by;
                float nx = pivot_x + (rx - pivot_x) * bx;
                float ny = pivot_y + yn + (ry - pivot_y) * by;
                live_comp_.set_backdrop_slot(idx, true, nx * sc, ny * sc, nw * sc, nh * sc,
                                             (rr * b_rad_sc) * sc, ft, cb, 1.0f);
            };
            if (sv.mode == IslandMode::QuickMenu) {
                float top_x = px + (sv.pill_w - 86.0f) * 0.5f;
                xform_slot(0, top_x, py, 86.0f, 26.0f, 13.0f, flat_top_, true);
                xform_slot(1, px, py + 36.0f, sv.pill_w, sv.pill_h - 36.0f, 20.0f, false, false);
                live_comp_.set_backdrop_slot(2, false, 0, 0, 0, 0, 0, false, false);
                live_comp_.set_backdrop_slot(3, false, 0, 0, 0, 0, 0, false, false);
                live_comp_.set_backdrop_slot(4, false, 0, 0, 0, 0, 0, false, false);
            } else if (sv.spotlight_compact_circles) {
                for (int i = 0; i < 5; ++i) {
                    const auto& b = sv.spotlight_bubbles[i];
                    if (b.visible && b.alpha > 0.01f) {
                        live_comp_.set_backdrop_slot(
                            i, true, (pivot_x + b.dx) * sc, (py + b.dy) * sc,
                            b.w * sc, b.h * sc, b.r * sc, false, false, b.alpha);
                    } else {
                        live_comp_.set_backdrop_slot(i, false, 0, 0, 0, 0, 0, false, false);
                    }
                }
            } else if (sv.split_music_bubble || sv.hw_pill_visible || sv.spot_btn_visible) {
                float mr = std::min(sv.br, std::min(sv.split_main_w, sv.pill_h) * 0.5f);
                xform_slot(0, px + sv.split_main_x, py, sv.split_main_w, sv.pill_h, mr, (sv.tl <= 0.5f), true);
                if (sv.split_music_bubble) {
                    xform_slot(1, px + sv.split_music_x, py, sv.split_bubble_d, sv.pill_h, sv.pill_h * 0.5f, false, true);
                } else {
                    live_comp_.set_backdrop_slot(1, false, 0, 0, 0, 0, 0, false, false);
                }
                if (sv.hw_pill_visible && sv.hw_pill_w >= 32.0f) {
                    float hr = std::min(sv.br, std::min(sv.hw_pill_w, sv.pill_h) * 0.5f);
                    xform_slot(2, px + sv.hw_pill_x, py, sv.hw_pill_w, sv.pill_h, hr, (sv.tl <= 0.5f), true);
                } else {
                    live_comp_.set_backdrop_slot(2, false, 0, 0, 0, 0, 0, false, false);
                }
                if (sv.spot_btn_visible) {
                    xform_slot(3, px + sv.spot_btn_x, py, sv.spot_btn_d, sv.pill_h, sv.pill_h * 0.5f, false, true);
                } else {
                    live_comp_.set_backdrop_slot(3, false, 0, 0, 0, 0, 0, false, false);
                }
                live_comp_.set_backdrop_slot(4, false, 0, 0, 0, 0, 0, false, false);
            } else {
                bool compact = (sv.mode == IslandMode::Idle && sv.pill_h <= sv.idle_h + 16.0f);
                xform_slot(0, px, py, sv.pill_w, sv.pill_h, sv.br, (sv.tl <= 0.5f), compact);
                live_comp_.set_backdrop_slot(1, false, 0, 0, 0, 0, 0, false, false);
                live_comp_.set_backdrop_slot(2, false, 0, 0, 0, 0, 0, false, false);
                live_comp_.set_backdrop_slot(3, false, 0, 0, 0, 0, 0, false, false);
                live_comp_.set_backdrop_slot(4, false, 0, 0, 0, 0, 0, false, false);
            }
        }

        ID2D1DeviceContext* ctx = live_comp_.d2d_context();
        if (!ctx) return;
        ctx->SetDpi(96.0f * sc, 96.0f * sc);
        ctx->BeginDraw();
        ctx->Clear(D2D1::ColorF(0, 0, 0, 0));
        {
            D2DCanvas canvas(d2d_factory_, ctx, dw_factory_, &icon_cache_, &image_cache_, &fmt_cache_);
            ctrl_->render(canvas, logical_w_, logical_h_);
        }
        HRESULT hr = ctx->EndDraw();
        if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
            release_d2d_caches();
            live_comp_.init(hwnd_, d2d_factory_, dpi_scale_);
            return;
        }
        live_comp_.present();
    }

    void render_layered() {
        if (use_gpu_comp_) {
            render_gpu_composition();
            return;
        }
        if (!ctrl_ || !dc_rt_ || !dib_dc_ || dib_w_ <= 0 || dib_h_ <= 0) return;
        RECT rc{0, 0, dib_w_, dib_h_};
        if (FAILED(dc_rt_->BindDC(dib_dc_, &rc))) return;
        if (backdrop_dirty_) {
            capture_and_build_backdrop();
        }
        dc_rt_->SetDpi(96.0f * dpi_scale_, 96.0f * dpi_scale_);
        dc_rt_->BeginDraw();
        dc_rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
        {
            D2DCanvas canvas(d2d_factory_, dc_rt_, dw_factory_, &icon_cache_, &image_cache_, &fmt_cache_);
            ShellVisuals sv = ctrl_->shell_visuals();
            if (sv.window_alpha > 0.005f) {
                canvas.save();
                if (sv.window_alpha < 0.999f) canvas.set_alpha(sv.window_alpha);
                if (backdrop_bmp_ && backdrop_px_w_ > 0 && backdrop_px_h_ > 0) {
                    if (sv.mode != IslandMode::Hidden && sv.mode != IslandMode::Tucked) {
                        float px = (logical_w_ - sv.pill_w) * 0.5f;
                        float py = active_shadow_pad_ * 0.25f;
                        if (py + sv.pill_h > logical_h_ - 2.0f) {
                            py = std::max(0.0f, logical_h_ - sv.pill_h - 2.0f);
                        }
                        const float pivot_x = logical_w_ * 0.5f;
                        const float pivot_y = py + sv.pill_h * 0.5f;
                        const float bx = sv.window_scale_x;
                        const float by = sv.window_scale_y;
                        const float yn = sv.window_y_nudge;
                        auto xrect = [&](Rect r) -> Rect {
                            return Rect{
                                pivot_x + (r.x - pivot_x) * bx,
                                pivot_y + yn + (r.y - pivot_y) * by,
                                r.w * bx,
                                r.h * by
                            };
                        };
                        Rect dst_dip{
                            static_cast<float>(backdrop_px_x_ - win_x_) / dpi_scale_,
                            static_cast<float>(backdrop_px_y_ - win_y_) / dpi_scale_,
                            static_cast<float>(backdrop_px_w_) / dpi_scale_,
                            static_cast<float>(backdrop_px_h_) / dpi_scale_
                        };
                        ID2D1Bitmap* active_bd = (sv.mode == IslandMode::Idle && backdrop_compact_bmp_)
                                                     ? backdrop_compact_bmp_
                                                     : backdrop_bmp_;
                        if (sv.mode == IslandMode::QuickMenu) {
                            Rect top_pill = xrect(Rect{px + (sv.pill_w - 86.0f) * 0.5f, py, 86.0f, 26.0f});
                            float top_rad = flat_top_ ? 0.0f : (13.0f * std::min(bx, by));
                            canvas.draw_backdrop_bitmap(active_bd, dst_dip, top_pill, top_rad, top_rad, 13.0f * std::min(bx, by), 13.0f * std::min(bx, by));
                            Rect pop = xrect(Rect{px, py + 36.0f, sv.pill_w, sv.pill_h - 36.0f});
                            float pr = 20.0f * std::min(bx, by);
                            canvas.draw_backdrop_bitmap(backdrop_bmp_, dst_dip, pop, pr, pr, pr, pr);
                        } else if (sv.spotlight_compact_circles) {
                            for (int i = 0; i < 5; ++i) {
                                const auto& b = sv.spotlight_bubbles[i];
                                if (!b.visible || b.alpha <= 0.01f) continue;
                                canvas.save();
                                if (b.alpha < 0.999f) canvas.set_alpha(b.alpha);
                                canvas.draw_backdrop_bitmap(backdrop_bmp_, dst_dip,
                                                            Rect{pivot_x + b.dx, py + b.dy, b.w, b.h},
                                                            b.r, b.r, b.r, b.r);
                                canvas.restore();
                            }
                        } else if (sv.split_music_bubble || sv.hw_pill_visible || sv.spot_btn_visible) {
                            Rect main_pill = xrect(Rect{px + sv.split_main_x, py, sv.split_main_w, sv.pill_h});
                            float mr = std::min(sv.br * std::min(bx, by), std::min(main_pill.w, main_pill.h) * 0.5f);
                            float mtl = (sv.tl <= 0.5f) ? 0.0f : mr;
                            float mtr = (sv.tr <= 0.5f) ? 0.0f : mr;
                            canvas.draw_backdrop_bitmap(active_bd, dst_dip, main_pill, mtl, mtr, mr, mr);
                            if (sv.split_music_bubble) {
                                Rect bub = xrect(Rect{px + sv.split_music_x, py, sv.split_bubble_d, sv.pill_h});
                                float br_c = std::min(bub.w, bub.h) * 0.5f;
                                canvas.draw_backdrop_bitmap(active_bd, dst_dip, bub, br_c, br_c, br_c, br_c);
                            }
                            if (sv.hw_pill_visible && sv.hw_pill_w >= 32.0f) {
                                Rect hwp = xrect(Rect{px + sv.hw_pill_x, py, sv.hw_pill_w, sv.pill_h});
                                float hr = std::min(sv.br * std::min(bx, by), std::min(hwp.w, hwp.h) * 0.5f);
                                float htl = (sv.tl <= 0.5f) ? 0.0f : hr;
                                float htr = (sv.tr <= 0.5f) ? 0.0f : hr;
                                canvas.draw_backdrop_bitmap(active_bd, dst_dip, hwp, htl, htr, hr, hr);
                            }
                            if (sv.spot_btn_visible) {
                                Rect sb = xrect(Rect{px + sv.spot_btn_x, py, sv.spot_btn_d, sv.pill_h});
                                float sbr = std::min(sb.w, sb.h) * 0.5f;
                                canvas.draw_backdrop_bitmap(active_bd, dst_dip, sb, sbr, sbr, sbr, sbr);
                            }
                        } else {
                            Rect pill = xrect(Rect{px, py, sv.pill_w, sv.pill_h});
                            float rs = std::min(bx, by);
                            canvas.draw_backdrop_bitmap(active_bd, dst_dip, pill, sv.tl * rs, sv.tr * rs, sv.br * rs, sv.bl * rs);
                        }
                    }
                }
                ctrl_->render(canvas, logical_w_, logical_h_);
                canvas.restore();
            }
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
        release_d2d_caches();
        for (auto& kv : fmt_cache_) {
            if (kv.second) kv.second->Release();
        }
        fmt_cache_.clear();
        live_comp_.shutdown();
        if (dib_old_ && dib_dc_) SelectObject(dib_dc_, dib_old_);
        if (dib_bmp_) { DeleteObject(dib_bmp_); dib_bmp_ = nullptr; }
        if (dib_dc_) { DeleteDC(dib_dc_); dib_dc_ = nullptr; }
        safe_release(backdrop_bmp_);
        safe_release(backdrop_compact_bmp_);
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
    ID2D1Factory1* d2d_factory_ = nullptr;
    ID2D1DCRenderTarget* dc_rt_ = nullptr;
    IDWriteFactory* dw_factory_ = nullptr;
    win_comp::WinLiveGlassCompositor live_comp_;
    bool use_gpu_comp_ = false;
    int win_px_w_ = 260;
    int win_px_h_ = 80;
    PikoDropTarget* drop_target_ = nullptr;
    std::unordered_map<std::string, ID2D1Bitmap*> icon_cache_;
    std::unordered_map<uint64_t, ID2D1Bitmap*> image_cache_;
    std::unordered_map<uint64_t, IDWriteTextFormat*> fmt_cache_;
    ID2D1Bitmap* backdrop_bmp_ = nullptr;
    ID2D1Bitmap* backdrop_compact_bmp_ = nullptr;
    std::mutex hotkeys_mu_;
    HotkeyBinding pending_hotkeys_[kHotkeyCount];
    HotkeyBinding hotkey_bindings_[kHotkeyCount];
    std::atomic<uint64_t> gmail_idle_gen_{0};
    std::mutex gmail_idle_mu_;
    HANDLE gmail_idle_proc_ = nullptr;
    int backdrop_px_x_ = 0;
    int backdrop_px_y_ = 0;
    int backdrop_px_w_ = 0;
    int backdrop_px_h_ = 0;
    int pending_cap_x_ = 0;
    int pending_cap_y_ = 0;
    int pending_cap_w_ = 0;
    int pending_cap_h_ = 0;
    RECT pending_mask_rect_{};
    bool pending_mask_valid_ = false;
    bool backdrop_dirty_ = false;
    bool backdrop_has_panel_ = false;
    bool flat_top_ = false;
    float active_shadow_pad_ = 28.0f;
    HWND last_fg_hwnd_ = nullptr;
    ULONGLONG last_backdrop_cap_ms_ = 0;
    ULONGLONG backdrop_panel_exit_ms_ = 0;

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

    void start_pacing_thread() {
        if (pacing_thread_.joinable()) return;
        pacing_stop_.store(false);
        pacing_thread_ = std::thread([this]() {
            using CreateWaitableTimerExWFn = HANDLE (WINAPI*)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
            HANDLE hTimer = nullptr;
            if (HMODULE k32 = GetModuleHandleW(L"kernel32.dll")) {
                auto fn = reinterpret_cast<CreateWaitableTimerExWFn>(
                    reinterpret_cast<void*>(GetProcAddress(k32, "CreateWaitableTimerExW")));
                if (fn) {
                    // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (0x00000002) -> sub-ms precision 120Hz pacing
                    hTimer = fn(nullptr, nullptr, 0x00000002u, TIMER_ALL_ACCESS);
                }
            }
            if (!hTimer) {
                hTimer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
            }

            constexpr LONGLONG kFrame120Hz100ns = -83333LL; // 8.3333 ms = exact 120.0 FPS
            while (!pacing_stop_.load(std::memory_order_acquire)) {
                {
                    std::unique_lock<std::mutex> lock(pacing_mu_);
                    pacing_cv_.wait(lock, [this]() {
                        return pacing_stop_.load(std::memory_order_acquire) ||
                               pacing_running_.load(std::memory_order_acquire);
                    });
                }
                while (!pacing_stop_.load(std::memory_order_acquire) &&
                       pacing_running_.load(std::memory_order_acquire)) {
                    if (hTimer) {
                        LARGE_INTEGER due {};
                        due.QuadPart = kFrame120Hz100ns;
                        SetWaitableTimer(hTimer, &due, 0, nullptr, nullptr, FALSE);
                        WaitForSingleObject(hTimer, 16);
                    } else {
                        Sleep(8);
                    }
                    if (!pacing_running_.load(std::memory_order_acquire) ||
                        pacing_stop_.load(std::memory_order_acquire)) {
                        break;
                    }
                    if (hwnd_ && !frame_posted_.exchange(true, std::memory_order_acq_rel)) {
                        if (!PostMessageW(hwnd_, WM_PIKO_FRAME, 0, 0)) {
                            frame_posted_.store(false, std::memory_order_release);
                        }
                    }
                }
            }
            if (hTimer) CloseHandle(hTimer);
        });
    }

    void stop_pacing_thread() {
        pacing_stop_.store(true, std::memory_order_release);
        pacing_running_.store(false, std::memory_order_release);
        pacing_cv_.notify_all();
        if (pacing_thread_.joinable()) {
            pacing_thread_.join();
        }
    }

    bool anim_active_ = false;
    std::thread pacing_thread_;
    std::mutex pacing_mu_;
    std::condition_variable pacing_cv_;
    std::atomic<bool> pacing_stop_{false};
    std::atomic<bool> pacing_running_{false};
    std::atomic<bool> frame_posted_{false};
    win_hw::WinNativeHwMonitor hw_mon_;
    win_audio::WinAudioVolume audio_vol_;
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
    bool hotkey_ok_[kHotkeyCount + 1] = {};
};

} // namespace

int run_platform_app() {
    OleInitialize(nullptr);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiFn = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<SetDpiFn>(reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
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

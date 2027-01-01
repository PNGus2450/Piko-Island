#import <ApplicationServices/ApplicationServices.h>
#import <AudioToolbox/AudioToolbox.h>
#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreServices/CoreServices.h>
#import <IOKit/hidsystem/ev_keymap.h>
#import <Network/Network.h>
#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>
#include <arpa/inet.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#include "cg_canvas.hpp"
#include "../../core/app.hpp"
#include "../../core/base64.hpp"
#include "../../core/config.hpp"
#include "../../core/ipc.hpp"
#include "../../core/json.hpp"
#include "../../core/platform.hpp"
#include "../../core/spotlight.hpp"
#include "../../core/ui_draw.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <mutex>
#include <sstream>
#include <unordered_map>

@class PikoView;

namespace piko {
class MacPlatform;
}

static piko::MacPlatform* g_mac_platform = nullptr;

@interface PikoPanel : NSPanel
@property(nonatomic, assign) BOOL allowKeyFocus;
@end

@implementation PikoPanel
- (BOOL)canBecomeKeyWindow {
    return self.allowKeyFocus;
}
- (BOOL)canBecomeMainWindow {
    return NO;
}
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen*)screen {
    (void)screen;
    return frameRect;
}
@end

@interface PikoView : NSView <NSDraggingDestination>
@property(nonatomic, assign) piko::AppController* controller;
@property(nonatomic, assign) piko::MacPlatform* platform;
@property(nonatomic, assign) NSRect activePillRect;
@property(nonatomic, assign) NSRect targetPillRect;
@property(nonatomic, strong) NSTrackingArea* tracking;
@property(nonatomic, assign) BOOL globalLeftNotified;
@property(nonatomic, assign) BOOL mouseDownInside;
- (NSRect)effectiveHitRect;
- (NSRect)effectiveExitRect;
- (NSPoint)liveLocalMousePoint;
@end

@interface PikoStreamDelegate : NSObject <NSURLSessionDataDelegate>
@property(nonatomic, assign) int status;
@property(nonatomic, assign) BOOL doneCalled;
- (instancetype)initWithOnChunk:(std::function<void(const std::string&)>)chunkCb
                         onDone:(std::function<void(int, const std::string&, const std::string&)>)doneCb;
@end

@implementation PikoStreamDelegate {
    std::function<void(const std::string&)> _onChunk;
    std::function<void(int, const std::string&, const std::string&)> _onDone;
    std::string _errorBody;
}

- (instancetype)initWithOnChunk:(std::function<void(const std::string&)>)chunkCb
                         onDone:(std::function<void(int, const std::string&, const std::string&)>)doneCb {
    self = [super init];
    if (self) {
        _onChunk = std::move(chunkCb);
        _onDone = std::move(doneCb);
        _status = 0;
        _doneCalled = NO;
    }
    return self;
}

- (void)URLSession:(NSURLSession*)session
          dataTask:(NSURLSessionDataTask*)dataTask
didReceiveResponse:(NSURLResponse*)response
 completionHandler:(void (^)(NSURLSessionResponseDisposition))completionHandler {
    (void)session;
    (void)dataTask;
    if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
        _status = static_cast<int>([(NSHTTPURLResponse*)response statusCode]);
    }
    completionHandler(NSURLSessionResponseAllow);
}

- (void)URLSession:(NSURLSession*)session
          dataTask:(NSURLSessionDataTask*)dataTask
    didReceiveData:(NSData*)data {
    (void)session;
    (void)dataTask;
    if (!data || data.length == 0) return;
    if (_status >= 200 && _status < 300) {
        if (_onChunk) {
            std::string chunk(static_cast<const char*>(data.bytes), data.length);
            _onChunk(chunk);
        }
    } else {
        if (_errorBody.size() < 65536) {
            _errorBody.append(static_cast<const char*>(data.bytes), data.length);
        }
    }
}

- (void)URLSession:(NSURLSession*)session
              task:(NSURLSessionTask*)task
didCompleteWithError:(NSError*)error {
    (void)task;
    if (!_doneCalled) {
        _doneCalled = YES;
        std::string transportErr;
        if (error) {
            transportErr = error.localizedDescription ? error.localizedDescription.UTF8String : "Network error";
        }
        if (_onDone) {
            _onDone(_status, _errorBody, transportErr);
        }
    }
    [session finishTasksAndInvalidate];
}

@end

namespace piko {

namespace {

CGPathRef create_local_rounded_rect_path(CGRect r, CGFloat tl, CGFloat tr, CGFloat br, CGFloat bl) {
    CGMutablePathRef path = CGPathCreateMutable();
    CGFloat max_r = std::min(r.size.width, r.size.height) * 0.5;
    tl = std::min(tl, max_r);
    tr = std::min(tr, max_r);
    br = std::min(br, max_r);
    bl = std::min(bl, max_r);

    CGFloat x = r.origin.x;
    CGFloat y = r.origin.y;
    CGFloat w = r.size.width;
    CGFloat h = r.size.height;

    CGPathMoveToPoint(path, nullptr, x + tl, y);
    CGPathAddLineToPoint(path, nullptr, x + w - tr, y);
    if (tr > 0.01) CGPathAddArcToPoint(path, nullptr, x + w, y, x + w, y + tr, tr);
    else CGPathAddLineToPoint(path, nullptr, x + w, y);

    CGPathAddLineToPoint(path, nullptr, x + w, y + h - br);
    if (br > 0.01) CGPathAddArcToPoint(path, nullptr, x + w, y + h, x + w - br, y + h, br);
    else CGPathAddLineToPoint(path, nullptr, x + w, y + h);

    CGPathAddLineToPoint(path, nullptr, x + bl, y + h);
    if (bl > 0.01) CGPathAddArcToPoint(path, nullptr, x, y + h, x, y + h - bl, bl);
    else CGPathAddLineToPoint(path, nullptr, x, y + h);

    CGPathAddLineToPoint(path, nullptr, x, y + tl);
    if (tl > 0.01) CGPathAddArcToPoint(path, nullptr, x, y, x + tl, y, tl);
    else CGPathAddLineToPoint(path, nullptr, x, y);

    CGPathCloseSubpath(path);
    return path;
}

void add_flipped_rounded_rect(
    CGMutablePathRef dst,
    CGFloat view_h,
    CGFloat x,
    CGFloat y,
    CGFloat w,
    CGFloat h,
    CGFloat tl,
    CGFloat tr,
    CGFloat br,
    CGFloat bl) {
    if (w < 1.0 || h < 1.0) return;
    CGFloat my = view_h - (y + h);
    CGPathRef sub = create_local_rounded_rect_path(CGRectMake(x, my, w, h), bl, br, tr, tl);
    CGPathAddPath(dst, nullptr, sub);
    CGPathRelease(sub);
}

CGColorRef make_cg_color(const Color& c) {
    return CGColorCreateSRGB(c.r, c.g, c.b, c.a);
}

NSDictionary* no_implicit_actions() {
    static NSDictionary* acts = nil;
    static dispatch_once_t once_tok;
    dispatch_once(&once_tok, ^{
        acts = @{
            @"bounds": [NSNull null],
            @"position": [NSNull null],
            @"frame": [NSNull null],
            @"hidden": [NSNull null],
            @"opacity": [NSNull null],
            @"cornerRadius": [NSNull null],
            @"borderColor": [NSNull null],
            @"borderWidth": [NSNull null],
            @"backgroundColor": [NSNull null],
            @"contents": [NSNull null],
            @"contentsScale": [NSNull null],
            @"shadowPath": [NSNull null],
            @"shadowColor": [NSNull null],
            @"shadowOpacity": [NSNull null],
            @"shadowRadius": [NSNull null],
            @"path": [NSNull null],
            @"strokeColor": [NSNull null],
            @"colors": [NSNull null],
        };
    });
    return acts;
}

struct OffscreenSurface {
    CGContextRef ctx = nullptr;
    int px_w = 0;
    int px_h = 0;
    float pt_w = 0.0f;
    float pt_h = 0.0f;
    double scale = 2.0;

    bool ensure(float w, float h, double sc) {
        int want_w = std::max(1, static_cast<int>(std::ceil(w * sc)));
        int want_h = std::max(1, static_cast<int>(std::ceil(h * sc)));
        if (ctx && px_w == want_w && px_h == want_h && std::fabs(scale - sc) < 0.01) {
            pt_w = w;
            pt_h = h;
            return true;
        }
        release();
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        if (!cs) return false;
        ctx = CGBitmapContextCreate(
            nullptr, want_w, want_h, 8, want_w * 4, cs,
            kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
        CGColorSpaceRelease(cs);
        if (!ctx) return false;
        px_w = want_w;
        px_h = want_h;
        pt_w = w;
        pt_h = h;
        scale = sc;
        return true;
    }

    void release() {
        if (ctx) {
            CGContextRelease(ctx);
            ctx = nullptr;
        }
        px_w = 0;
        px_h = 0;
        pt_w = 0.0f;
        pt_h = 0.0f;
    }

    ~OffscreenSurface() { release(); }
};

template <typename DrawFn>
CGImageRef render_surface(
    OffscreenSurface& surf,
    float pt_w,
    float pt_h,
    double scale,
    float off_x,
    float off_y,
    DrawFn&& fn) {
    if (!surf.ensure(pt_w, pt_h, scale) || !surf.ctx) return nullptr;
    CGContextClearRect(surf.ctx, CGRectMake(0, 0, surf.px_w, surf.px_h));
    CGContextSaveGState(surf.ctx);
    CGContextTranslateCTM(surf.ctx, 0.0, static_cast<CGFloat>(surf.px_h));
    CGContextScaleCTM(surf.ctx, static_cast<CGFloat>(scale), -static_cast<CGFloat>(scale));
    CGContextTranslateCTM(surf.ctx, -off_x, -off_y);

    NSGraphicsContext* prev = [NSGraphicsContext currentContext];
    NSGraphicsContext* ns_ctx = [NSGraphicsContext graphicsContextWithCGContext:surf.ctx flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ns_ctx];
    {
        CoreGraphicsCanvas canvas(surf.ctx);
        fn(canvas);
    }
    [NSGraphicsContext restoreGraphicsState];
    [NSGraphicsContext setCurrentContext:prev];
    CGContextRestoreGState(surf.ctx);
    return CGBitmapContextCreateImage(surf.ctx);
}

std::string run_ns_applescript(const std::string& script, std::string* out_err = nullptr, bool* out_ok = nullptr) {
    if (out_err) out_err->clear();
    if (out_ok) *out_ok = false;
    @autoreleasepool {
        NSTask* task = [[NSTask alloc] init];
        task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/osascript"];
        task.arguments = @[@"-"];
        NSPipe* in_pipe = [NSPipe pipe];
        NSPipe* out_pipe = [NSPipe pipe];
        NSPipe* err_pipe = [NSPipe pipe];
        task.standardInput = in_pipe;
        task.standardOutput = out_pipe;
        task.standardError = err_pipe;

        dispatch_semaphore_t done_sem = dispatch_semaphore_create(0);
        task.terminationHandler = ^(NSTask* _Nonnull) {
            dispatch_semaphore_signal(done_sem);
        };

        NSError* launch_err = nil;
        if (![task launchAndReturnError:&launch_err]) {
            if (out_err && launch_err && launch_err.localizedDescription) {
                *out_err = launch_err.localizedDescription.UTF8String;
            }
            return "";
        }

        @try {
            NSData* script_data = [NSData dataWithBytes:script.data() length:script.size()];
            [in_pipe.fileHandleForWriting writeData:script_data];
            [in_pipe.fileHandleForWriting closeFile];
        } @catch (...) {
        }

        __block NSData* out_data = nil;
        __block NSData* err_data = nil;
        dispatch_group_t io_grp = dispatch_group_create();
        dispatch_queue_t io_q = dispatch_get_global_queue(QOS_CLASS_UTILITY, 0);
        dispatch_group_async(io_grp, io_q, ^{
            @autoreleasepool {
                @try {
                    out_data = [out_pipe.fileHandleForReading readDataToEndOfFile];
                } @catch (...) {
                }
            }
        });
        dispatch_group_async(io_grp, io_q, ^{
            @autoreleasepool {
                @try {
                    err_data = [err_pipe.fileHandleForReading readDataToEndOfFile];
                } @catch (...) {
                }
            }
        });

        long waited = dispatch_semaphore_wait(
            done_sem, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(1800 * NSEC_PER_MSEC)));
        if (waited != 0) {
            if (task.isRunning) {
                [task terminate];
                dispatch_semaphore_wait(
                    done_sem, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(250 * NSEC_PER_MSEC)));
                if (task.isRunning) {
                    kill(task.processIdentifier, SIGKILL);
                }
            }
            if (out_err) *out_err = "AppleScript timed out";
            dispatch_group_wait(io_grp, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(150 * NSEC_PER_MSEC)));
            return "";
        }
        dispatch_group_wait(io_grp, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(250 * NSEC_PER_MSEC)));

        if (task.terminationStatus != 0) {
            if (out_err && err_data && err_data.length > 0) {
                out_err->assign(static_cast<const char*>(err_data.bytes), err_data.length);
            }
            return "";
        }
        if (out_ok) *out_ok = true;
        if (!out_data || out_data.length == 0) return "";
        std::string res(static_cast<const char*>(out_data.bytes), out_data.length);
        while (!res.empty() && (res.back() == '\n' || res.back() == '\r')) res.pop_back();
        return res;
    }
}

double parse_double_locale_safe(const std::string& raw) {
    if (raw.empty()) return 0.0;
    std::string norm = raw;
    for (char& ch : norm) {
        if (ch == ',') ch = '.';
    }
    char* endp = nullptr;
    double v = std::strtod(norm.c_str(), &endp);
    if (endp == norm.c_str() || !std::isfinite(v)) return 0.0;
    return v;
}

std::vector<std::string> split_tab_fields(const std::string& line) {
    std::vector<std::string> cols;
    std::string clean = sanitize_single_line(line, false);
    size_t start = 0;
    while (true) {
        size_t pos = line.find('\t', start);
        if (pos == std::string::npos) {
            cols.push_back(sanitize_single_line(line.substr(start), false));
            break;
        }
        cols.push_back(sanitize_single_line(line.substr(start, pos - start), false));
        start = pos + 1;
    }
    (void)clean;
    return cols;
}

bool nw_imap_exchange(
    nw_connection_t conn,
    dispatch_queue_t queue,
    std::string& buf,
    const std::string& tag,
    std::string& out_resp,
    bool& out_ok,
    std::string& out_err) {
    CFAbsoluteTime deadline = CFAbsoluteTimeGetCurrent() + 10.0;
    while (CFAbsoluteTimeGetCurrent() < deadline) {
        size_t pos = 0;
        while (pos < buf.size()) {
            size_t nl = buf.find('\n', pos);
            if (nl == std::string::npos) break;
            std::string line = buf.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pos = nl + 1;
            if (tag == "*") {
                if (line.rfind("* OK", 0) == 0 || line.rfind("* PREAUTH", 0) == 0) {
                    out_resp = line;
                    buf.erase(0, pos);
                    out_ok = true;
                    return true;
                }
                if (line.rfind("* BYE", 0) == 0 || line.rfind("* NO", 0) == 0 || line.rfind("* BAD", 0) == 0) {
                    out_err = line;
                    return false;
                }
            } else {
                if (line.rfind(tag + " OK", 0) == 0) {
                    out_resp += line + "\n";
                    buf.erase(0, pos);
                    out_ok = true;
                    return true;
                }
                if (line.rfind(tag + " NO", 0) == 0 || line.rfind(tag + " BAD", 0) == 0) {
                    out_resp += line + "\n";
                    out_err = line;
                    buf.erase(0, pos);
                    out_ok = false;
                    return true;
                }
                out_resp += line + "\n";
            }
        }
        buf.erase(0, pos);

        __block dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSMutableData* chunk = nil;
        __block bool eof = false;
        __block nw_error_t rerr = nil;
        nw_connection_receive(conn, 1, 16384, ^(dispatch_data_t content, nw_content_context_t, bool is_complete, nw_error_t error) {
            if (content) {
                NSMutableData* acc = [NSMutableData data];
                dispatch_data_apply(content, ^bool(dispatch_data_t, size_t, const void* buffer, size_t size) {
                    [acc appendBytes:buffer length:size];
                    return true;
                });
                chunk = acc;
            }
            eof = is_complete;
            rerr = error;
            dispatch_semaphore_signal(sem);
        });
        (void)queue;
        long w = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(5 * NSEC_PER_SEC)));
        if (w != 0) {
            out_err = "IMAP read timed out.";
            return false;
        }
        if (rerr) {
            out_err = "IMAP connection error.";
            return false;
        }
        if (chunk && chunk.length > 0) {
            buf.append(static_cast<const char*>(chunk.bytes), chunk.length);
        } else if (eof) {
            out_err = "IMAP server closed connection.";
            return false;
        }
    }
    out_err = "IMAP timeout.";
    return false;
}

bool nw_imap_send(nw_connection_t conn, const std::string& cmd) {
    NSData* nsdata = [NSData dataWithBytes:cmd.data() length:cmd.size()];
    dispatch_data_t ddata = dispatch_data_create(nsdata.bytes, nsdata.length, nil, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    __block dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block bool ok = true;
    nw_connection_send(conn, ddata, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, true, ^(nw_error_t error) {
        if (error) ok = false;
        dispatch_semaphore_signal(sem);
    });
    long w = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(5 * NSEC_PER_SEC)));
    return (w == 0 && ok);
}

} // namespace

class MacPlatform final : public Platform {
public:
    MacPlatform() {
        g_mac_platform = this;
        cfg_dir_ = default_config_dir();
        home_dir_ = default_home_dir();
        ensure_dir_exists(cfg_dir_);

        char raw_path[4096];
        uint32_t sz = sizeof(raw_path);
        if (_NSGetExecutablePath(raw_path, &sz) == 0) {
            char resolved[4096];
            if (realpath(raw_path, resolved)) {
                exe_path_ = resolved;
            } else {
                exe_path_ = raw_path;
            }
        }

        net_queue_ = dispatch_queue_create("com.pikoisland.netmonitor", DISPATCH_QUEUE_SERIAL);
        mr_queue_ = dispatch_queue_create("com.pikoisland.mediaremote", DISPATCH_QUEUE_SERIAL);
        path_monitor_ = nw_path_monitor_create();
        nw_path_monitor_set_queue(path_monitor_, net_queue_);
        nw_path_monitor_set_update_handler(path_monitor_, ^(nw_path_t path) {
            nw_path_status_t st = nw_path_get_status(path);
            bool sat = (st == nw_path_status_satisfied);
            bool prev = online_.exchange(sat);
            if (prev != sat) {
                wake_ui();
            }
        });
        nw_path_monitor_start(path_monitor_);
    }

    ~MacPlatform() override {
        if (path_monitor_) {
            nw_path_monitor_cancel(path_monitor_);
            path_monitor_ = nil;
        }
        stop_anim_handles();
        g_mac_platform = nullptr;
    }

    void attach_ui(AppController* ctrl, PikoPanel* panel, PikoView* view) {
        ctrl_ = ctrl;
        panel_ = panel;
        view_ = view;
        setup_layers();
    }

    void on_display_link_tick() {
        CFTimeInterval now = CACurrentMediaTime();
        double dt = now - last_tick_time_;
        last_tick_time_ = now;
        in_display_link_ = true;
        bool keep = (ctrl_ && ctrl_->on_tick(dt));
        in_display_link_ = false;
        if (!keep) {
            stop_anim_handles();
        }
        present_if_needed();
    }

    static bool ascii_to_mac_vk(uint32_t code, UInt32& out_vk) {
        if (code == 0x20) { out_vk = kVK_Space; return true; }
        switch (code) {
            case 'A': out_vk = kVK_ANSI_A; return true;
            case 'B': out_vk = kVK_ANSI_B; return true;
            case 'C': out_vk = kVK_ANSI_C; return true;
            case 'D': out_vk = kVK_ANSI_D; return true;
            case 'E': out_vk = kVK_ANSI_E; return true;
            case 'F': out_vk = kVK_ANSI_F; return true;
            case 'G': out_vk = kVK_ANSI_G; return true;
            case 'H': out_vk = kVK_ANSI_H; return true;
            case 'I': out_vk = kVK_ANSI_I; return true;
            case 'J': out_vk = kVK_ANSI_J; return true;
            case 'K': out_vk = kVK_ANSI_K; return true;
            case 'L': out_vk = kVK_ANSI_L; return true;
            case 'M': out_vk = kVK_ANSI_M; return true;
            case 'N': out_vk = kVK_ANSI_N; return true;
            case 'O': out_vk = kVK_ANSI_O; return true;
            case 'P': out_vk = kVK_ANSI_P; return true;
            case 'Q': out_vk = kVK_ANSI_Q; return true;
            case 'R': out_vk = kVK_ANSI_R; return true;
            case 'S': out_vk = kVK_ANSI_S; return true;
            case 'T': out_vk = kVK_ANSI_T; return true;
            case 'U': out_vk = kVK_ANSI_U; return true;
            case 'V': out_vk = kVK_ANSI_V; return true;
            case 'W': out_vk = kVK_ANSI_W; return true;
            case 'X': out_vk = kVK_ANSI_X; return true;
            case 'Y': out_vk = kVK_ANSI_Y; return true;
            case 'Z': out_vk = kVK_ANSI_Z; return true;
            case '0': out_vk = kVK_ANSI_0; return true;
            case '1': out_vk = kVK_ANSI_1; return true;
            case '2': out_vk = kVK_ANSI_2; return true;
            case '3': out_vk = kVK_ANSI_3; return true;
            case '4': out_vk = kVK_ANSI_4; return true;
            case '5': out_vk = kVK_ANSI_5; return true;
            case '6': out_vk = kVK_ANSI_6; return true;
            case '7': out_vk = kVK_ANSI_7; return true;
            case '8': out_vk = kVK_ANSI_8; return true;
            case '9': out_vk = kVK_ANSI_9; return true;
            case 0x70: out_vk = kVK_F1; return true;
            case 0x71: out_vk = kVK_F2; return true;
            case 0x72: out_vk = kVK_F3; return true;
            case 0x73: out_vk = kVK_F4; return true;
            case 0x74: out_vk = kVK_F5; return true;
            case 0x75: out_vk = kVK_F6; return true;
            case 0x76: out_vk = kVK_F7; return true;
            case 0x77: out_vk = kVK_F8; return true;
            case 0x78: out_vk = kVK_F9; return true;
            case 0x79: out_vk = kVK_F10; return true;
            case 0x7A: out_vk = kVK_F11; return true;
            case 0x7B: out_vk = kVK_F12; return true;
            default: return false;
        }
    }

    void register_hotkeys() {
        HotkeyBinding defaults[kHotkeyCount];
        update_hotkeys(defaults);
    }

    void update_hotkeys(const HotkeyBinding bindings[kHotkeyCount]) override {
        Settings tmp_s;
        for (int i = 0; i < kHotkeyCount; ++i) tmp_s.hotkeys[i] = bindings[i];
        auto apply = ^{
            if (!event_handler_ref_) {
                EventTypeSpec spec;
                spec.eventClass = kEventClassKeyboard;
                spec.eventKind = kEventHotKeyPressed;
                InstallApplicationEventHandler(&MacPlatform::hotkey_callback, 1, &spec, this, &event_handler_ref_);
            }
            for (EventHotKeyRef ref : hotkey_refs_) {
                UnregisterEventHotKey(ref);
            }
            hotkey_refs_.clear();
            for (int i = 0; i < kHotkeyCount; ++i) {
                int id = i + 1;
                HotkeyBinding b = effective_hotkey_binding(tmp_s, id, true);
                UInt32 vk = kVK_Space;
                if (!ascii_to_mac_vk(b.vk, vk)) {
                    hotkey_ok_[id] = false;
                    continue;
                }
                UInt32 mods = 0;
                if (b.mods & kModCtrl) mods |= controlKey;
                if (b.mods & kModAlt) mods |= optionKey;
                if (b.mods & kModShift) mods |= shiftKey;
                if (b.mods & kModSuper) mods |= cmdKey;
                EventHotKeyID hkid;
                hkid.signature = 'PIKO';
                hkid.id = static_cast<UInt32>(id);
                EventHotKeyRef ref = nullptr;
                OSStatus st = RegisterEventHotKey(vk, mods, hkid, GetApplicationEventTarget(), 0, &ref);
                hotkey_ok_[id] = (st == noErr && ref != nullptr);
                if (ref) hotkey_refs_.push_back(ref);
            }
        };
        if ([NSThread isMainThread]) apply();
        else dispatch_async(dispatch_get_main_queue(), apply);
    }

    void unregister_hotkeys() {
        for (EventHotKeyRef ref : hotkey_refs_) {
            UnregisterEventHotKey(ref);
        }
        hotkey_refs_.clear();
        if (event_handler_ref_) {
            RemoveEventHandler(event_handler_ref_);
            event_handler_ref_ = nullptr;
        }
    }

    void wake_ui() override {
        dispatch_async(dispatch_get_main_queue(), ^{
            set_animating(true);
            request_redraw();
        });
    }

    void set_animating(bool animating) override {
        auto apply = ^{
            if (animating) {
                if (@available(macOS 14.0, *)) {
                    if (view_ && !display_link_) {
                        last_tick_time_ = CACurrentMediaTime();
                        CADisplayLink* dl = [view_ displayLinkWithTarget:view_ selector:@selector(onDisplayLink:)];
                        dl.preferredFrameRateRange = CAFrameRateRangeMake(60.0f, 120.0f, 120.0f);
                        [dl addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
                        display_link_ = dl;
                        return;
                    } else if (display_link_) {
                        return;
                    }
                }
                if (!anim_timer_) {
                    last_tick_time_ = CACurrentMediaTime();
                    anim_timer_ = [NSTimer scheduledTimerWithTimeInterval:(1.0 / 120.0)
                                                                  repeats:YES
                                                                    block:^(NSTimer* _Nonnull) {
                        CFTimeInterval now = CACurrentMediaTime();
                        double dt = now - last_tick_time_;
                        last_tick_time_ = now;
                        in_display_link_ = true;
                        bool keep = (ctrl_ && ctrl_->on_tick(dt));
                        in_display_link_ = false;
                        if (!keep) {
                            stop_anim_handles();
                        }
                        present_if_needed();
                    }];
                    [[NSRunLoop mainRunLoop] addTimer:anim_timer_ forMode:NSRunLoopCommonModes];
                }
            } else {
                stop_anim_handles();
            }
        };
        if ([NSThread isMainThread]) apply();
        else dispatch_async(dispatch_get_main_queue(), apply);
    }

    void play_sound(SoundKind kind) override {
        if (kind != SoundKind::Done && kind != SoundKind::TimerDone) return;
        NSString* name = (kind == SoundKind::TimerDone) ? @"Hero" : @"Glass";
        dispatch_async(dispatch_get_main_queue(), ^{
            NSSound* snd = [[NSSound soundNamed:name] copy];
            if (!snd) snd = [[NSSound soundNamed:@"Glass"] copy];
            if (snd) {
                if (active_sound_ && active_sound_.isPlaying) {
                    [active_sound_ stop];
                }
                snd.volume = 0.55f;
                active_sound_ = snd;
                [snd play];
            }
        });
    }

    static AudioDeviceID default_output_audio_device() {
        AudioDeviceID dev = kAudioObjectUnknown;
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, nullptr, &sz, &dev) != noErr) {
            return kAudioObjectUnknown;
        }
        return dev;
    }

    bool get_system_volume(float& out_level, bool& out_muted) override {
        AudioDeviceID dev = default_output_audio_device();
        if (dev == kAudioObjectUnknown) return false;

        Float32 vol = 0.0f;
        UInt32 vsz = sizeof(vol);
        AudioObjectPropertyAddress vaddr = {
            kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
            kAudioDevicePropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        bool got_vol = false;
        if (AudioObjectHasProperty(dev, &vaddr) &&
            AudioObjectGetPropertyData(dev, &vaddr, 0, nullptr, &vsz, &vol) == noErr) {
            got_vol = true;
        } else {
            AudioObjectPropertyAddress saddr = {
                kAudioDevicePropertyVolumeScalar,
                kAudioDevicePropertyScopeOutput,
                kAudioObjectPropertyElementMain
            };
            if (AudioObjectHasProperty(dev, &saddr) &&
                AudioObjectGetPropertyData(dev, &saddr, 0, nullptr, &vsz, &vol) == noErr) {
                got_vol = true;
            }
        }
        if (!got_vol) return false;

        UInt32 muted = 0;
        UInt32 msz = sizeof(muted);
        AudioObjectPropertyAddress maddr = {
            kAudioDevicePropertyMute,
            kAudioDevicePropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectHasProperty(dev, &maddr)) {
            AudioObjectGetPropertyData(dev, &maddr, 0, nullptr, &msz, &muted);
        }
        out_level = std::max(0.0f, std::min(1.0f, static_cast<float>(vol)));
        out_muted = (muted != 0);
        return true;
    }

    void set_system_volume(float level) override {
        Float32 cl = static_cast<Float32>(std::max(0.0f, std::min(1.0f, level)));
        AudioDeviceID dev = default_output_audio_device();
        if (dev == kAudioObjectUnknown) return;

        AudioObjectPropertyAddress vaddr = {
            kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
            kAudioDevicePropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        Boolean settable = FALSE;
        if (AudioObjectHasProperty(dev, &vaddr) &&
            AudioObjectIsPropertySettable(dev, &vaddr, &settable) == noErr && settable) {
            AudioObjectSetPropertyData(dev, &vaddr, 0, nullptr, sizeof(cl), &cl);
        } else {
            AudioObjectPropertyAddress saddr = {
                kAudioDevicePropertyVolumeScalar,
                kAudioDevicePropertyScopeOutput,
                kAudioObjectPropertyElementMain
            };
            if (AudioObjectHasProperty(dev, &saddr) &&
                AudioObjectIsPropertySettable(dev, &saddr, &settable) == noErr && settable) {
                AudioObjectSetPropertyData(dev, &saddr, 0, nullptr, sizeof(cl), &cl);
            }
        }
        if (cl > 0.005f) {
            set_system_mute(false);
        }
    }

    void set_system_mute(bool muted) override {
        AudioDeviceID dev = default_output_audio_device();
        if (dev == kAudioObjectUnknown) return;
        UInt32 val = muted ? 1u : 0u;
        AudioObjectPropertyAddress maddr = {
            kAudioDevicePropertyMute,
            kAudioDevicePropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        Boolean settable = FALSE;
        if (AudioObjectHasProperty(dev, &maddr) &&
            AudioObjectIsPropertySettable(dev, &maddr, &settable) == noErr && settable) {
            AudioObjectSetPropertyData(dev, &maddr, 0, nullptr, sizeof(val), &val);
        }
    }

    bool poll_hwinfo_stats(HardwareStats& out) override {
        mach_port_t host = mach_host_self();
        host_cpu_load_info_data_t cpuinfo {};
        mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
        kern_return_t kr = host_statistics(
            host, HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&cpuinfo), &count);
        mach_port_deallocate(mach_task_self(), host);
        if (kr != KERN_SUCCESS) return false;

        uint64_t user = static_cast<uint64_t>(cpuinfo.cpu_ticks[CPU_STATE_USER]);
        uint64_t sys  = static_cast<uint64_t>(cpuinfo.cpu_ticks[CPU_STATE_SYSTEM]);
        uint64_t idle = static_cast<uint64_t>(cpuinfo.cpu_ticks[CPU_STATE_IDLE]);
        uint64_t nice = static_cast<uint64_t>(cpuinfo.cpu_ticks[CPU_STATE_NICE]);
        uint64_t total = user + sys + idle + nice;
        uint64_t busy  = user + sys + nice;

        if (has_prev_cpu_ && total > prev_cpu_total_) {
            uint64_t dt = total - prev_cpu_total_;
            uint64_t db = (busy >= prev_cpu_busy_) ? (busy - prev_cpu_busy_) : 0;
            double pct = 100.0 * static_cast<double>(db) / static_cast<double>(dt);
            last_cpu_pct_ = std::max(0, std::min(100, static_cast<int>(std::lround(pct))));
        } else if (!has_prev_cpu_ && total > 0) {
            double pct = 100.0 * static_cast<double>(busy) / static_cast<double>(total);
            last_cpu_pct_ = std::max(0, std::min(100, static_cast<int>(std::lround(pct))));
        }
        prev_cpu_total_ = total;
        prev_cpu_busy_ = busy;
        has_prev_cpu_ = true;

        out = HardwareStats{};
        out.hwinfo_connected = true;
        out.native_active = true;
        out.has_cpu_usage = true;
        out.cpu_usage_pct = last_cpu_pct_;
        out.cpu_sensor_name = "macOS CPU";
        return true;
    }

    bool media_control_trusted() const override {
        return AXIsProcessTrusted();
    }

    void request_media_control_permission() override {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(450 * NSEC_PER_MSEC)),
                       dispatch_get_main_queue(), ^{
            NSDictionary* opts = @{(__bridge id)kAXTrustedCheckOptionPrompt: @YES};
            AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)opts);
            CGRequestPostEventAccess();
            NSURL* u = [NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"];
            if (u) [[NSWorkspace sharedWorkspace] openURL:u];
        });
    }

    struct MediaRemoteApi {
        using GetNowPlayingInfoFn = void (*)(dispatch_queue_t, void (^)(CFDictionaryRef));
        using GetIsPlayingFn = void (*)(dispatch_queue_t, void (^)(Boolean));
        using GetNowPlayingClientFn = void (*)(dispatch_queue_t, void (^)(void*));
        using ClientGetStrFn = CFStringRef (*)(void*);
        using SendCommandFn = Boolean (*)(uint32_t, CFDictionaryRef);
        using SetElapsedTimeFn = void (*)(double);

        void* handle = nullptr;
        GetNowPlayingInfoFn get_info = nullptr;
        GetIsPlayingFn get_is_playing = nullptr;
        GetNowPlayingClientFn get_client = nullptr;
        ClientGetStrFn client_bundle_id = nullptr;
        ClientGetStrFn client_display_name = nullptr;
        SendCommandFn send_command = nullptr;
        SetElapsedTimeFn set_elapsed = nullptr;

        static const MediaRemoteApi& shared() {
            static MediaRemoteApi api = []() {
                MediaRemoteApi a;
                a.handle = dlopen("/System/Library/PrivateFrameworks/MediaRemote.framework/MediaRemote", RTLD_LAZY);
                if (a.handle) {
                    a.get_info = reinterpret_cast<GetNowPlayingInfoFn>(dlsym(a.handle, "MRMediaRemoteGetNowPlayingInfo"));
                    a.get_is_playing = reinterpret_cast<GetIsPlayingFn>(dlsym(a.handle, "MRMediaRemoteGetNowPlayingApplicationIsPlaying"));
                    a.get_client = reinterpret_cast<GetNowPlayingClientFn>(dlsym(a.handle, "MRMediaRemoteGetNowPlayingClient"));
                    a.client_bundle_id = reinterpret_cast<ClientGetStrFn>(dlsym(a.handle, "MRNowPlayingClientGetBundleIdentifier"));
                    a.client_display_name = reinterpret_cast<ClientGetStrFn>(dlsym(a.handle, "MRNowPlayingClientGetDisplayName"));
                    a.send_command = reinterpret_cast<SendCommandFn>(dlsym(a.handle, "MRMediaRemoteSendCommand"));
                    a.set_elapsed = reinterpret_cast<SetElapsedTimeFn>(dlsym(a.handle, "MRMediaRemoteSetElapsedTime"));
                }
                return a;
            }();
            return api;
        }
    };

    bool query_mediaremote_now_playing(MediaInfo& out, std::string& out_player, std::string& out_bid) {
        const auto& mr = MediaRemoteApi::shared();
        if (!mr.get_info || !mr_queue_) return false;

        CFTimeInterval now_t = CACurrentMediaTime();
        if (mr_fail_count_.load() >= 2 && now_t < mr_next_probe_ts_.load()) {
            return false;
        }

        __block NSDictionary* info_dict = nil;
        __block bool is_playing_flag = false;
        __block bool has_playing_flag = false;
        __block NSString* client_name_ns = nil;
        __block NSString* client_bid_ns = nil;

        dispatch_semaphore_t sem_info = dispatch_semaphore_create(0);
        mr.get_info(mr_queue_, ^(CFDictionaryRef info) {
            @autoreleasepool {
                if (info) {
                    info_dict = [(__bridge NSDictionary*)info copy];
                }
            }
            dispatch_semaphore_signal(sem_info);
        });
        if (dispatch_semaphore_wait(sem_info, dispatch_time(DISPATCH_TIME_NOW, 200 * NSEC_PER_MSEC)) != 0 ||
            !info_dict || info_dict.count == 0) {
            int fails = mr_fail_count_.fetch_add(1) + 1;
            if (fails >= 2) mr_next_probe_ts_.store(now_t + 60.0);
            return false;
        }

        id raw_title = info_dict[@"kMRMediaRemoteNowPlayingInfoTitle"];
        if (![raw_title isKindOfClass:[NSString class]] || [(NSString*)raw_title length] == 0) {
            return false;
        }
        mr_fail_count_.store(0);

        if (mr.get_is_playing) {
            dispatch_semaphore_t sem_play = dispatch_semaphore_create(0);
            mr.get_is_playing(mr_queue_, ^(Boolean playing) {
                is_playing_flag = (playing != 0);
                has_playing_flag = true;
                dispatch_semaphore_signal(sem_play);
            });
            dispatch_semaphore_wait(sem_play, dispatch_time(DISPATCH_TIME_NOW, 150 * NSEC_PER_MSEC));
        }

        if (mr.get_client && (mr.client_bundle_id || mr.client_display_name)) {
            dispatch_semaphore_t sem_cli = dispatch_semaphore_create(0);
            mr.get_client(mr_queue_, ^(void* client) {
                @autoreleasepool {
                    if (client) {
                        if (mr.client_bundle_id) {
                            CFStringRef b = mr.client_bundle_id(client);
                            if (b) client_bid_ns = [(__bridge NSString*)b copy];
                        }
                        if (mr.client_display_name) {
                            CFStringRef n = mr.client_display_name(client);
                            if (n) client_name_ns = [(__bridge NSString*)n copy];
                        }
                    }
                }
                dispatch_semaphore_signal(sem_cli);
            });
            dispatch_semaphore_wait(sem_cli, dispatch_time(DISPATCH_TIME_NOW, 150 * NSEC_PER_MSEC));
        }

        std::string client_name = (client_name_ns && client_name_ns.length > 0)
                                      ? sanitize_single_line(client_name_ns.UTF8String, false)
                                      : "";
        std::string client_bid = (client_bid_ns && client_bid_ns.length > 0)
                                     ? sanitize_single_line(client_bid_ns.UTF8String, false)
                                     : "";

        MediaInfo m;
        m.active = true;
        m.is_browser = false;
        m.title = sanitize_single_line([(NSString*)raw_title UTF8String], false);

        id raw_artist = info_dict[@"kMRMediaRemoteNowPlayingInfoArtist"];
        if ([raw_artist isKindOfClass:[NSString class]]) {
            m.artist = sanitize_single_line([(NSString*)raw_artist UTF8String], false);
        }
        if (m.artist.empty()) {
            id raw_album = info_dict[@"kMRMediaRemoteNowPlayingInfoAlbum"];
            if ([raw_album isKindOfClass:[NSString class]]) {
                m.artist = sanitize_single_line([(NSString*)raw_album UTF8String], false);
            }
        }

        id raw_rate = info_dict[@"kMRMediaRemoteNowPlayingInfoPlaybackRate"];
        double rate = [raw_rate isKindOfClass:[NSNumber class]] ? [(NSNumber*)raw_rate doubleValue] : -1.0;
        if (has_playing_flag) {
            m.playing = is_playing_flag;
        } else if (rate >= 0.0) {
            m.playing = (rate > 0.01);
        } else {
            m.playing = true;
        }

        id raw_dur = info_dict[@"kMRMediaRemoteNowPlayingInfoDuration"];
        if ([raw_dur isKindOfClass:[NSNumber class]]) {
            double d = [(NSNumber*)raw_dur doubleValue];
            if (std::isfinite(d) && d > 0.0) m.duration_sec = d;
        }

        id raw_el = info_dict[@"kMRMediaRemoteNowPlayingInfoElapsedTime"];
        double el = [raw_el isKindOfClass:[NSNumber class]] ? [(NSNumber*)raw_el doubleValue] : 0.0;
        if (!std::isfinite(el) || el < 0.0) el = 0.0;
        id raw_ts = info_dict[@"kMRMediaRemoteNowPlayingInfoTimestamp"];
        double eff_rate = (rate > 0.01) ? rate : (m.playing ? 1.0 : 0.0);
        if (m.playing && eff_rate > 0.01 && [raw_ts isKindOfClass:[NSDate class]]) {
            double delta = [[NSDate date] timeIntervalSinceDate:(NSDate*)raw_ts];
            if (std::isfinite(delta) && delta > 0.0 && delta < 36000.0) {
                el += delta * eff_rate;
            }
        }
        if (m.duration_sec > 0.0 && el > m.duration_sec) el = m.duration_sec;
        m.elapsed_sec = el;

        id raw_art = info_dict[@"kMRMediaRemoteNowPlayingInfoArtworkData"];
        if ([raw_art isKindOfClass:[NSData class]]) {
            NSData* ad = (NSData*)raw_art;
            if (ad.length > 64 && ad.length < 4 * 1024 * 1024) {
                m.artwork_bytes = std::make_shared<std::vector<uint8_t>>(
                    static_cast<const uint8_t*>(ad.bytes),
                    static_cast<const uint8_t*>(ad.bytes) + ad.length);
            }
        }

        m.player = client_name.empty() ? "Now Playing" : client_name;
        out = std::move(m);
        out_player = out.player;
        out_bid = client_bid;
        return true;
    }

    static std::string browser_app_name_for_bid(const std::string& bid, bool& out_is_webkit) {
        out_is_webkit = false;
        if (bid == "com.apple.Safari") { out_is_webkit = true; return "Safari"; }
        if (bid == "com.kagi.kagimacOS") { out_is_webkit = true; return "Orion"; }
        if (bid == "com.brave.Browser") return "Brave Browser";
        if (bid == "company.thebrowser.Browser") return "Arc";
        if (bid == "com.microsoft.edgemac") return "Microsoft Edge";
        if (bid == "com.operasoftware.Opera") return "Opera";
        if (bid == "com.operasoftware.OperaGX") return "Opera GX";
        if (bid == "com.vivaldi.Vivaldi") return "Vivaldi";
        return "Google Chrome";
    }

    void media_command(
        const std::string& cmd,
        std::function<void(bool ok, std::string err)> cb) override {
        std::string target;
        std::string bid;
        {
            std::lock_guard<std::mutex> lock(media_mu_);
            target = last_player_;
            bid = last_bundle_id_;
        }
        std::string cmd_copy = cmd;
        int nx_key = NX_KEYTYPE_PLAY;
        uint32_t mr_cmd = 2; // kMRTogglePlayPause
        if (cmd_copy == "next") {
            nx_key = NX_KEYTYPE_NEXT;
            mr_cmd = 4; // kMRNextTrack
        } else if (cmd_copy == "prev") {
            nx_key = NX_KEYTYPE_PREVIOUS;
            mr_cmd = 5; // kMRPreviousTrack
        }

        // Tier 1: Native macOS MediaRemote.framework (works identically to Control Center on macOS 12..15.3)
        if (mr_working_.load()) {
            const auto& mr = MediaRemoteApi::shared();
            if (mr.send_command) {
                dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                    Boolean ok = mr.send_command(mr_cmd, nullptr);
                    if (ok) {
                        if (cb) cb(true, "");
                        return;
                    }
                    if (media_control_trusted()) {
                        post_nx_media_key(nx_key);
                        if (cb) cb(true, "");
                    } else {
                        if (cb) cb(false, "NO_ACCESSIBILITY");
                    }
                });
                return;
            }
        }

        // Tier 2a: Direct AppleScript for native desktop players (Spotify, Apple Music, VLC)
        if (bid == "com.spotify.client" || bid == "com.apple.Music" || bid == "org.videolan.vlc") {
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                NSString* ns_bid = [NSString stringWithUTF8String:bid.c_str()];
                NSArray<NSRunningApplication*>* running = [NSRunningApplication runningApplicationsWithBundleIdentifier:ns_bid];
                OSStatus auth = -1;
                if (running && running.count > 0) {
                    NSAppleEventDescriptor* ae = [NSAppleEventDescriptor descriptorWithBundleIdentifier:ns_bid];
                    auth = AEDeterminePermissionToAutomateTarget(ae.aeDesc, typeWildCard, typeWildCard, true);
                    if (auth == noErr) {
                        std::string app_name = (bid == "com.apple.Music") ? "Music"
                                               : (bid == "org.videolan.vlc" ? "VLC" : "Spotify");
                        std::string verb;
                        if (bid == "org.videolan.vlc") {
                            verb = (cmd_copy == "prev") ? "previous" : (cmd_copy == "next" ? "next" : "play");
                        } else {
                            verb = (cmd_copy == "prev") ? "previous track" : (cmd_copy == "next" ? "next track" : "playpause");
                        }
                        bool ok_as = false;
                        std::string aerr;
                        run_ns_applescript("tell application \"" + app_name + "\" to " + verb, &aerr, &ok_as);
                        if (ok_as) {
                            if (cb) cb(true, "");
                            return;
                        }
                    }
                }
                if (media_control_trusted()) {
                    post_nx_media_key(nx_key);
                    if (cb) cb(true, "");
                } else {
                    if (cb) cb(false, (auth == errAEEventNotPermitted) ? "AE_DENIED" : "NO_ACCESSIBILITY");
                }
            });
            return;
        }

        // Tier 2b + Tier 3: Browser JS control (when enabled) + kCGHIDEventTap hardware media key fallback
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            bool tried_js_ok = false;
            std::string js_res;
            if (!bid.empty() && !target.empty()) {
                NSString* ns_bid = [NSString stringWithUTF8String:bid.c_str()];
                NSArray<NSRunningApplication*>* running = [NSRunningApplication runningApplicationsWithBundleIdentifier:ns_bid];
                if (running && running.count > 0) {
                    NSAppleEventDescriptor* ae = [NSAppleEventDescriptor descriptorWithBundleIdentifier:ns_bid];
                    OSStatus auth = AEDeterminePermissionToAutomateTarget(ae.aeDesc, typeWildCard, typeWildCard, true);
                    if (auth == noErr) {
                        std::string js;
                        if (cmd_copy == "playpause") {
                            js = "(function(){var es=Array.prototype.slice.call(document.querySelectorAll('video,audio'));var v=es.find(function(x){return !x.paused&&x.readyState>0;})||es.find(function(x){return x.readyState>0;})||es[0];if(v){if(v.paused){v.play();return 'PLAYING';}else{v.pause();return 'PAUSED';}}var b=document.querySelector('#play-pause-button,.ytp-play-button,[data-testid=control-button-playpause],.playControl');if(b){b.click();return 'OK';}return '';})()";
                        } else if (cmd_copy == "next") {
                            js = "(function(){var b=document.querySelector('.ytp-next-button,.next-button,[data-testid=control-button-skip-forward],.skipControl__next,#navigation-button-down button');if(b){b.click();return 'OK';}return '';})()";
                        } else {
                            js = "(function(){var b=document.querySelector('.ytp-prev-button,.previous-button,[data-testid=control-button-skip-back],.skipControl__previous,#navigation-button-up button');if(b){b.click();return 'OK';}return '';})()";
                        }

                        bool is_webkit = false;
                        std::string app = browser_app_name_for_bid(bid, is_webkit);
                        std::string s;
                        if (is_webkit) {
                            s =
                                "tell application \"" + app + "\"\n"
                                "  if (count of windows) is 0 then return \"\"\n"
                                "  set t to current tab of front window\n"
                                "  set tu to URL of t\n"
                                "  if (tu contains \"youtube.com\") or (tu contains \"music.youtube.com\") or (tu contains \"open.spotify.com\") or (tu contains \"soundcloud.com\") then\n"
                                "    set r to do JavaScript \"" + js + "\" in t\n"
                                "    if r is missing value then return \"\"\n"
                                "    return r as string\n"
                                "  end if\n"
                                "  repeat with w in windows\n"
                                "    repeat with tb in tabs of w\n"
                                "      set u to URL of tb\n"
                                "      if (u contains \"music.youtube.com\") or (u contains \"youtube.com/watch\") or (u contains \"youtube.com/shorts\") or (u contains \"open.spotify.com\") or (u contains \"soundcloud.com\") then\n"
                                "        set r to do JavaScript \"" + js + "\" in tb\n"
                                "        if r is missing value then return \"\"\n"
                                "        return r as string\n"
                                "      end if\n"
                                "    end repeat\n"
                                "  end repeat\n"
                                "  return \"\"\n"
                                "end tell";
                        } else {
                            s =
                                "tell application \"" + app + "\"\n"
                                "  if (count of windows) is 0 then return \"\"\n"
                                "  set t to active tab of front window\n"
                                "  set tu to URL of t\n"
                                "  if (tu contains \"youtube.com\") or (tu contains \"music.youtube.com\") or (tu contains \"open.spotify.com\") or (tu contains \"soundcloud.com\") then\n"
                                "    set r to execute t javascript \"" + js + "\"\n"
                                "    if r is missing value then return \"\"\n"
                                "    return r as string\n"
                                "  end if\n"
                                "  repeat with w in windows\n"
                                "    repeat with tb in tabs of w\n"
                                "      set u to URL of tb\n"
                                "      if (u contains \"music.youtube.com\") or (u contains \"youtube.com/watch\") or (u contains \"youtube.com/shorts\") or (u contains \"open.spotify.com\") or (u contains \"soundcloud.com\") then\n"
                                "        set r to execute tb javascript \"" + js + "\"\n"
                                "        if r is missing value then return \"\"\n"
                                "        return r as string\n"
                                "      end if\n"
                                "    end repeat\n"
                                "  end repeat\n"
                                "  return \"\"\n"
                                "end tell";
                        }
                        bool ok_as = false;
                        std::string aerr;
                        std::string out = sanitize_single_line(run_ns_applescript(s, &aerr, &ok_as), false);
                        if (ok_as && (out == "PLAYING" || out == "PAUSED" || out == "OK")) {
                            tried_js_ok = true;
                            js_res = (out == "OK") ? "" : out;
                        }
                    }
                }
            }
            if (tried_js_ok) {
                if (cb) cb(true, js_res);
                return;
            }
            if (media_control_trusted()) {
                post_nx_media_key(nx_key);
                if (cb) cb(true, "");
            } else {
                if (cb) cb(false, "NO_ACCESSIBILITY");
            }
        });
    }

    void media_seek(
        double position_sec,
        std::function<void(bool ok, std::string err)> cb) override {
        double target = std::max(0.0, position_sec);
        media_seek_impl(false, target, std::move(cb));
    }

    void media_seek_delta(
        double delta_sec,
        std::function<void(bool ok, std::string err)> cb) override {
        media_seek_impl(true, delta_sec, std::move(cb));
    }

    void media_seek_impl(
        bool is_delta,
        double val,
        std::function<void(bool ok, std::string err)> cb) {
        std::string target_player;
        std::string bid;
        double known_elapsed = 0.0;
        double known_duration = 0.0;
        {
            std::lock_guard<std::mutex> lock(media_mu_);
            target_player = last_player_;
            bid = last_bundle_id_;
            known_elapsed = last_mr_elapsed_;
            known_duration = last_mr_duration_;
        }
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            // Tier 1: Direct MediaRemote scrubbing (macOS 12..15.3)
            if (mr_working_.load()) {
                const auto& mr = MediaRemoteApi::shared();
                if (mr.set_elapsed) {
                    double target_pos = is_delta ? std::max(0.0, known_elapsed + val) : std::max(0.0, val);
                    if (known_duration > 0.0 && target_pos > known_duration) target_pos = known_duration;
                    mr.set_elapsed(target_pos);
                    {
                        std::lock_guard<std::mutex> lock(media_mu_);
                        last_mr_elapsed_ = target_pos;
                    }
                    if (cb) cb(true, "");
                    return;
                }
            }

            // Locale-safe rational seconds expression (works on tr_TR / de_DE / en_US)
            long long tenths = static_cast<long long>(std::llround(val * 10.0));
            std::string num_expr = "(" + std::to_string(tenths) + " / 10)";
            char num_buf[64];
            std::snprintf(num_buf, sizeof(num_buf), "%.3f", val);
            std::string num_s(num_buf);

            if (bid == "com.spotify.client" || bid == "com.apple.Music" || bid == "org.videolan.vlc") {
                NSString* ns_bid = [NSString stringWithUTF8String:bid.c_str()];
                NSAppleEventDescriptor* ae = [NSAppleEventDescriptor descriptorWithBundleIdentifier:ns_bid];
                AEDeterminePermissionToAutomateTarget(ae.aeDesc, typeWildCard, typeWildCard, true);

                std::string app_name = (bid == "com.apple.Music") ? "Music"
                                       : (bid == "org.videolan.vlc" ? "VLC" : "Spotify");
                std::string script;
                if (bid == "org.videolan.vlc") {
                    if (is_delta) {
                        script =
                            "tell application \"VLC\"\n"
                            "  set p to current time\n"
                            "  set np to p + " + num_expr + "\n"
                            "  if np < 0 then set np to 0\n"
                            "  set current time to np\n"
                            "end tell";
                    } else {
                        script = "tell application \"VLC\" to set current time to " + num_expr;
                    }
                } else if (is_delta) {
                    script =
                        "tell application \"" + app_name + "\"\n"
                        "  set p to player position\n"
                        "  set np to p + " + num_expr + "\n"
                        "  if np < 0 then set np to 0\n"
                        "  set player position to np\n"
                        "end tell";
                } else {
                    script = "tell application \"" + app_name + "\" to set player position to " + num_expr;
                }
                bool ok_as = false;
                std::string aerr;
                run_ns_applescript(script, &aerr, &ok_as);
                if (ok_as) {
                    std::lock_guard<std::mutex> lock(media_mu_);
                    if (dnc_media_.active && dnc_bid_ == bid) {
                        double now_el = dnc_media_.elapsed_sec;
                        if (dnc_media_.playing) {
                            double dt = CACurrentMediaTime() - dnc_ts_;
                            if (dt > 0.0 && dt < 36000.0) now_el += dt;
                        }
                        double next_el = is_delta ? std::max(0.0, now_el + val) : std::max(0.0, val);
                        if (dnc_media_.duration_sec > 0.0 && next_el > dnc_media_.duration_sec) {
                            next_el = dnc_media_.duration_sec;
                        }
                        dnc_media_.elapsed_sec = next_el;
                        dnc_ts_ = CACurrentMediaTime();
                    }
                }
                if (cb) cb(ok_as, ok_as ? "" : (aerr.empty() ? "Seek failed." : aerr));
                return;
            }

            if (!bid.empty() && !target_player.empty()) {
                std::string js;
                if (is_delta) {
                    js = "(function(){var es=Array.prototype.slice.call(document.querySelectorAll('video,audio'));"
                         "var v=es.find(function(x){return !x.paused&&x.readyState>0;})||es.find(function(x){return x.readyState>0;})||es[0];"
                         "if(v){var t=Math.max(0,(v.currentTime||0)+(" + num_s + "));"
                         "if(v.duration&&t>v.duration)t=v.duration;v.currentTime=t;return 'OK';}return '';})()";
                } else {
                    js = "(function(){var es=Array.prototype.slice.call(document.querySelectorAll('video,audio'));"
                         "var v=es.find(function(x){return !x.paused&&x.readyState>0;})||es.find(function(x){return x.readyState>0;})||es[0];"
                         "if(v){v.currentTime=" + num_s + ";return 'OK';}return '';})()";
                }
                bool is_webkit = false;
                std::string app = browser_app_name_for_bid(bid, is_webkit);
                std::string s;
                if (is_webkit) {
                    s =
                        "tell application \"" + app + "\"\n"
                        "  if (count of windows) is 0 then return \"\"\n"
                        "  set t to current tab of front window\n"
                        "  set tu to URL of t\n"
                        "  if (tu contains \"youtube.com\") or (tu contains \"music.youtube.com\") or (tu contains \"open.spotify.com\") or (tu contains \"soundcloud.com\") then\n"
                        "    set r to do JavaScript \"" + js + "\" in t\n"
                        "    if r is missing value then return \"\"\n"
                        "    return r as string\n"
                        "  end if\n"
                        "  repeat with w in windows\n"
                        "    repeat with tb in tabs of w\n"
                        "      set u to URL of tb\n"
                        "      if (u contains \"music.youtube.com\") or (u contains \"youtube.com/watch\") or (u contains \"youtube.com/shorts\") or (u contains \"open.spotify.com\") or (u contains \"soundcloud.com\") then\n"
                        "        set r to do JavaScript \"" + js + "\" in tb\n"
                        "        if r is missing value then return \"\"\n"
                        "        return r as string\n"
                        "      end if\n"
                        "    end repeat\n"
                        "  end repeat\n"
                        "  return \"\"\n"
                        "end tell";
                } else {
                    s =
                        "tell application \"" + app + "\"\n"
                        "  if (count of windows) is 0 then return \"\"\n"
                        "  set t to active tab of front window\n"
                        "  set tu to URL of t\n"
                        "  if (tu contains \"youtube.com\") or (tu contains \"music.youtube.com\") or (tu contains \"open.spotify.com\") or (tu contains \"soundcloud.com\") then\n"
                        "    set r to execute t javascript \"" + js + "\"\n"
                        "    if r is missing value then return \"\"\n"
                        "    return r as string\n"
                        "  end if\n"
                        "  repeat with w in windows\n"
                        "    repeat with tb in tabs of w\n"
                        "      set u to URL of tb\n"
                        "      if (u contains \"music.youtube.com\") or (u contains \"youtube.com/watch\") or (u contains \"youtube.com/shorts\") or (u contains \"open.spotify.com\") or (u contains \"soundcloud.com\") then\n"
                        "        set r to execute tb javascript \"" + js + "\"\n"
                        "        if r is missing value then return \"\"\n"
                        "        return r as string\n"
                        "      end if\n"
                        "    end repeat\n"
                        "  end repeat\n"
                        "  return \"\"\n"
                        "end tell";
                }
                bool ok_as = false;
                std::string aerr;
                std::string out = sanitize_single_line(run_ns_applescript(s, &aerr, &ok_as), false);
                if (ok_as && out == "OK") {
                    if (cb) cb(true, "");
                    return;
                }
            }
            if (cb) cb(false, "NO_PERMISSION_BROWSER");
        });
    }

    void query_media_async(bool request_permission, std::function<void(MediaInfo)> cb) override {
        if (media_query_inflight_.exchange(true)) return;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
            // Tier 1: Native macOS MediaRemote.framework (identical to Control Center Now Playing on macOS 12..15.3)
            MediaInfo mr_info;
            std::string mr_player;
            std::string mr_bid;
            if (query_mediaremote_now_playing(mr_info, mr_player, mr_bid)) {
                mr_working_.store(true);
                {
                    std::lock_guard<std::mutex> lock(media_mu_);
                    last_player_ = mr_player;
                    last_bundle_id_ = mr_bid;
                    last_mr_elapsed_ = mr_info.elapsed_sec;
                    last_mr_duration_ = mr_info.duration_sec;
                }
                media_query_inflight_.store(false);
                cb(std::move(mr_info));
                return;
            }
            mr_working_.store(false);

            MediaInfo result;
            std::string win_player;
            std::string win_bid;

            MediaInfo active_browser;
            bool has_active_browser = false;
            std::string active_browser_player;
            std::string active_browser_bid;

            MediaInfo paused_desktop;
            bool has_paused_desktop = false;
            std::string paused_desktop_player;
            std::string paused_desktop_bid;

            MediaInfo bg_browser;
            bool has_bg_browser = false;
            std::string bg_browser_player;
            std::string bg_browser_bid;

            struct PlayerSpec { const char* bid; const char* name; bool is_desktop; };
            static constexpr PlayerSpec kPlayers[] = {
                {"com.spotify.client", "Spotify", true},
                {"com.apple.Music", "Music", true},
                {"org.videolan.vlc", "VLC", true},
                {"com.google.Chrome", "Google Chrome", false},
                {"com.brave.Browser", "Brave Browser", false},
                {"company.thebrowser.Browser", "Arc", false},
                {"com.microsoft.edgemac", "Microsoft Edge", false},
                {"com.operasoftware.Opera", "Opera", false},
                {"com.operasoftware.OperaGX", "Opera GX", false},
                {"com.vivaldi.Vivaldi", "Vivaldi", false},
                {"com.apple.Safari", "Safari", false},
                {"com.kagi.kagimacOS", "Orion", false},
            };

            std::string first_need_perm;
            bool first_denied = false;

            const std::string browser_meta_js =
                "(function(){var es=Array.prototype.slice.call(document.querySelectorAll('video,audio'));"
                "var v=es.find(function(x){return !x.paused&&x.readyState>0;})||es.find(function(x){return x.readyState>0;})||es[0];"
                "var st=v?(v.paused?'0':'1'):'';"
                "var ct=(v&&isFinite(v.currentTime))?Math.floor(v.currentTime):0;"
                "var du=(v&&isFinite(v.duration)&&v.duration>0)?Math.floor(v.duration):0;"
                "var T=String.fromCharCode(9),N=String.fromCharCode(10),R=String.fromCharCode(13);"
                "var cl=function(x){return x?String(x).split(T).join(' ').split(N).join(' ').split(R).join(' ').trim():'';};"
                "var md=(navigator.mediaSession&&navigator.mediaSession.metadata)?navigator.mediaSession.metadata:null;"
                "var mt=md?cl(md.title):'';"
                "var ma=md?cl(md.artist):'';"
                "return st+T+ct+T+du+T+mt+T+ma;})()";

            for (const auto& sp : kPlayers) {
                NSString* ns_bid = [NSString stringWithUTF8String:sp.bid];
                NSArray<NSRunningApplication*>* apps = [NSRunningApplication runningApplicationsWithBundleIdentifier:ns_bid];
                if (!apps || apps.count == 0) continue;

                NSAppleEventDescriptor* target_desc = [NSAppleEventDescriptor descriptorWithBundleIdentifier:ns_bid];
                OSStatus auth = AEDeterminePermissionToAutomateTarget(
                    target_desc.aeDesc, typeWildCard, typeWildCard, request_permission ? true : false);
                if (auth != noErr) {
                    if (first_need_perm.empty()) {
                        first_need_perm = sp.name;
                        first_denied = (auth == errAEEventNotPermitted);
                    }
                    continue;
                }

                if (sp.is_desktop) {
                    std::string script;
                    if (std::string(sp.bid) == "com.spotify.client") {
                        script =
                            "tell application \"Spotify\"\n"
                            "  if player state is playing then\n"
                            "    set st to \"playing\"\n"
                            "  else if player state is paused then\n"
                            "    set st to \"paused\"\n"
                            "  else\n"
                            "    return \"STOPPED\"\n"
                            "  end if\n"
                            "  set nm to \"\"\n"
                            "  set ar to \"\"\n"
                            "  set du to 0\n"
                            "  set po to 0\n"
                            "  set au to \"\"\n"
                            "  try\n"
                            "    set nm to name of current track\n"
                            "  end try\n"
                            "  try\n"
                            "    set ar to artist of current track\n"
                            "  end try\n"
                            "  try\n"
                            "    set du to duration of current track\n"
                            "  end try\n"
                            "  try\n"
                            "    set po to player position\n"
                            "  end try\n"
                            "  try\n"
                            "    set au to artwork url of current track\n"
                            "    if au is missing value then set au to \"\"\n"
                            "  end try\n"
                            "  return st & \"\t\" & nm & \"\t\" & ar & \"\t\" & (du as string) & \"\t\" & (po as string) & \"\t\" & au\n"
                            "end tell";
                    } else if (std::string(sp.bid) == "org.videolan.vlc") {
                        script =
                            "tell application \"VLC\"\n"
                            "  set nm to name of current item\n"
                            "  if nm is missing value or nm is \"\" then return \"STOPPED\"\n"
                            "  set pl to playing\n"
                            "  set st to \"paused\"\n"
                            "  if pl then set st to \"playing\"\n"
                            "  set du to duration of current item\n"
                            "  set po to current time\n"
                            "  return st & \"\t\" & nm & \"\t\t\" & (du as string) & \"\t\" & (po as string)\n"
                            "end tell";
                    } else {
                        script =
                            "tell application \"Music\"\n"
                            "  if player state is playing then\n"
                            "    set st to \"playing\"\n"
                            "  else if player state is paused then\n"
                            "    set st to \"paused\"\n"
                            "  else\n"
                            "    return \"STOPPED\"\n"
                            "  end if\n"
                            "  set nm to \"\"\n"
                            "  set ar to \"\"\n"
                            "  set du to 0\n"
                            "  set po to 0\n"
                            "  try\n"
                            "    set nm to name of current track\n"
                            "  end try\n"
                            "  try\n"
                            "    set ar to artist of current track\n"
                            "  end try\n"
                            "  try\n"
                            "    set du to duration of current track\n"
                            "  end try\n"
                            "  try\n"
                            "    set po to player position\n"
                            "  end try\n"
                            "  return st & \"\t\" & nm & \"\t\" & ar & \"\t\" & (du as string) & \"\t\" & (po as string)\n"
                            "end tell";
                    }
                    bool ok_as = false;
                    std::string out = sanitize_single_line(run_ns_applescript(script, nullptr, &ok_as), false);
                    if (!ok_as || out.empty() || out == "STOPPED") continue;
                    auto cols = split_tab_fields(out);
                    if (cols.size() >= 5 && !cols[1].empty()) {
                        MediaInfo m;
                        m.active = true;
                        m.playing = (cols[0] == "playing");
                        m.player = sp.name;
                        m.title = cols[1];
                        m.artist = cols[2];
                        if (cols.size() >= 6 && !cols[5].empty()) {
                            m.artwork_url = cols[5];
                        }
                        double raw_dur = parse_double_locale_safe(cols[3]);
                        m.duration_sec = (std::string(sp.bid) == "com.spotify.client" && raw_dur > 600.0)
                                             ? (raw_dur / 1000.0)
                                             : raw_dur;
                        m.elapsed_sec = std::max(0.0, parse_double_locale_safe(cols[4]));
                        if (m.duration_sec > 0.0 && m.elapsed_sec > m.duration_sec) {
                            m.elapsed_sec = m.duration_sec;
                        }
                        if (std::string(sp.bid) == "com.spotify.client" || std::string(sp.bid) == "com.apple.Music") {
                            record_dnc_media(m, sp.bid);
                        }
                        if (m.playing) {
                            result = std::move(m);
                            win_player = sp.name;
                            win_bid = sp.bid;
                            break;
                        } else if (!has_paused_desktop) {
                            paused_desktop = std::move(m);
                            has_paused_desktop = true;
                            paused_desktop_player = sp.name;
                            paused_desktop_bid = sp.bid;
                        }
                    }
                } else {
                    bool is_webkit = false;
                    std::string app_str = browser_app_name_for_bid(sp.bid, is_webkit);
                    std::string script;
                    if (is_webkit) {
                        script =
                            "tell application \"" + app_str + "\"\n"
                            "  if (count of windows) is 0 then return \"\"\n"
                            "  set t to current tab of front window\n"
                            "  set tu to URL of t\n"
                            "  if (tu contains \"youtube.com\") or (tu contains \"music.youtube.com\") or (tu contains \"open.spotify.com\") or (tu contains \"soundcloud.com\") then\n"
                            "    set meta to \"\"\n"
                            "    try\n"
                            "      set r to do JavaScript \"" + browser_meta_js + "\" in t\n"
                            "      if r is not missing value then set meta to (r as string)\n"
                            "    end try\n"
                            "    return \"1\t\" & (name of t) & \"\t\" & tu & \"\t\" & meta\n"
                            "  end if\n"
                            "  repeat with w in windows\n"
                            "    repeat with tb in tabs of w\n"
                            "      set u to URL of tb\n"
                            "      if (u contains \"music.youtube.com\") or (u contains \"open.spotify.com\") or (u contains \"youtube.com/watch\") or (u contains \"youtube.com/shorts\") or (u contains \"soundcloud.com\") then\n"
                            "        set meta to \"\"\n"
                            "        try\n"
                            "          set r to do JavaScript \"" + browser_meta_js + "\" in tb\n"
                            "          if r is not missing value then set meta to (r as string)\n"
                            "        end try\n"
                            "        return \"0\t\" & (name of tb) & \"\t\" & u & \"\t\" & meta\n"
                            "      end if\n"
                            "    end repeat\n"
                            "  end repeat\n"
                            "  return \"\"\n"
                            "end tell";
                    } else {
                        script =
                            "tell application \"" + app_str + "\"\n"
                            "  if (count of windows) is 0 then return \"\"\n"
                            "  set t to active tab of front window\n"
                            "  set tu to URL of t\n"
                            "  if (tu contains \"youtube.com\") or (tu contains \"music.youtube.com\") or (tu contains \"open.spotify.com\") or (tu contains \"soundcloud.com\") then\n"
                            "    set meta to \"\"\n"
                            "    try\n"
                            "      set r to execute t javascript \"" + browser_meta_js + "\"\n"
                            "      if r is not missing value then set meta to (r as string)\n"
                            "    end try\n"
                            "    return \"1\t\" & (title of t) & \"\t\" & tu & \"\t\" & meta\n"
                            "  end if\n"
                            "  repeat with w in windows\n"
                            "    repeat with tb in tabs of w\n"
                            "      set u to URL of tb\n"
                            "      if (u contains \"music.youtube.com\") or (u contains \"open.spotify.com\") or (u contains \"youtube.com/watch\") or (u contains \"youtube.com/shorts\") or (u contains \"soundcloud.com\") then\n"
                            "        set meta to \"\"\n"
                            "        try\n"
                            "          set r to execute tb javascript \"" + browser_meta_js + "\"\n"
                            "          if r is not missing value then set meta to (r as string)\n"
                            "        end try\n"
                            "        return \"0\t\" & (title of tb) & \"\t\" & u & \"\t\" & meta\n"
                            "      end if\n"
                            "    end repeat\n"
                            "  end repeat\n"
                            "  return \"\"\n"
                            "end tell";
                    }
                    bool ok_as = false;
                    std::string out = run_ns_applescript(script, nullptr, &ok_as);
                    auto cols = split_tab_fields(out);
                    if (ok_as && cols.size() >= 3) {
                        bool is_active_tab = (cols[0] == "1");
                        MediaInfo bm;
                        if (parse_browser_media_tab(sp.name, cols[1], cols[2], bm)) {
                            if (cols.size() >= 6 && !cols[3].empty()) {
                                bm.playing = (cols[3] == "1");
                                double ct = std::max(0.0, std::atof(cols[4].c_str()));
                                double du = std::max(0.0, std::atof(cols[5].c_str()));
                                if (du > 0.0) {
                                    bm.duration_sec = du;
                                    bm.elapsed_sec = std::min(du, ct);
                                }
                                if (cols.size() >= 7 && !cols[6].empty()) bm.title = cols[6];
                                if (cols.size() >= 8 && !cols[7].empty()) bm.artist = cols[7];
                            }
                            if (is_active_tab && !has_active_browser) {
                                active_browser = std::move(bm);
                                has_active_browser = true;
                                active_browser_player = sp.name;
                                active_browser_bid = sp.bid;
                            } else if (!is_active_tab && !has_bg_browser) {
                                bg_browser = std::move(bm);
                                has_bg_browser = true;
                                bg_browser_player = sp.name;
                                bg_browser_bid = sp.bid;
                            }
                        }
                    }
                }
            }

            // Preserve live Spotify / Apple Music state received via NSDistributedNotificationCenter
            // even when macOS Automation permission has not yet been granted (prevents 1s disappearance!)
            MediaInfo dnc_copy;
            std::string dnc_bid_copy;
            double dnc_ts_copy = 0.0;
            {
                std::lock_guard<std::mutex> lock(media_mu_);
                dnc_copy = dnc_media_;
                dnc_bid_copy = dnc_bid_;
                dnc_ts_copy = dnc_ts_;
            }
            if (dnc_copy.active && !dnc_bid_copy.empty()) {
                NSString* ns_dbid = [NSString stringWithUTF8String:dnc_bid_copy.c_str()];
                NSArray<NSRunningApplication*>* dapps = [NSRunningApplication runningApplicationsWithBundleIdentifier:ns_dbid];
                if (!dapps || dapps.count == 0) {
                    clear_dnc_media();
                    dnc_copy.active = false;
                } else if (dnc_copy.playing) {
                    double dt = CACurrentMediaTime() - dnc_ts_copy;
                    if (dt > 0.0 && dt < 36000.0) {
                        dnc_copy.elapsed_sec += dt;
                        if (dnc_copy.duration_sec > 0.0 && dnc_copy.elapsed_sec > dnc_copy.duration_sec) {
                            dnc_copy.elapsed_sec = dnc_copy.duration_sec;
                        }
                    }
                }
            }

            if (!result.active) {
                if (dnc_copy.active && dnc_copy.playing) {
                    result = std::move(dnc_copy);
                    win_player = result.player;
                    win_bid = dnc_bid_copy;
                } else if (has_active_browser && active_browser.playing) {
                    result = std::move(active_browser);
                    win_player = active_browser_player;
                    win_bid = active_browser_bid;
                } else if (has_paused_desktop) {
                    result = std::move(paused_desktop);
                    win_player = paused_desktop_player;
                    win_bid = paused_desktop_bid;
                } else if (dnc_copy.active) {
                    result = std::move(dnc_copy);
                    win_player = result.player;
                    win_bid = dnc_bid_copy;
                } else if (has_active_browser) {
                    result = std::move(active_browser);
                    win_player = active_browser_player;
                    win_bid = active_browser_bid;
                } else if (has_bg_browser) {
                    result = std::move(bg_browser);
                    win_player = bg_browser_player;
                    win_bid = bg_browser_bid;
                }
            }
            if (result.active && !win_bid.empty()) {
                set_last_player(win_player, win_bid);
            }
            if (!result.active && !first_need_perm.empty()) {
                result.needs_permission_app = first_need_perm;
                result.permission_denied = first_denied;
            }
            media_query_inflight_.store(false);
            cb(std::move(result));
        });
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
        const std::string& url_str,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(const std::string& chunk)> on_chunk,
        std::function<void(int status, const std::string& error_body, const std::string& transport_err)> on_done) override {
        NSURL* url = [NSURL URLWithString:[NSString stringWithUTF8String:url_str.c_str()]];
        if (!url) {
            if (on_done) on_done(0, "", "Invalid URL");
            return;
        }
        NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:url
                                                           cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                       timeoutInterval:25.0];
        req.HTTPMethod = @"POST";
        for (const auto& kv : headers) {
            [req setValue:[NSString stringWithUTF8String:kv.second.c_str()]
                forHTTPHeaderField:[NSString stringWithUTF8String:kv.first.c_str()]];
        }
        if (!body.empty()) {
            req.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];
        }
        NSURLSessionConfiguration* cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.timeoutIntervalForRequest = 25.0;
        cfg.timeoutIntervalForResource = 90.0;
        cfg.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;

        NSOperationQueue* queue = [[NSOperationQueue alloc] init];
        queue.maxConcurrentOperationCount = 1;
        PikoStreamDelegate* del = [[PikoStreamDelegate alloc] initWithOnChunk:std::move(on_chunk)
                                                                       onDone:std::move(on_done)];
        NSURLSession* session = [NSURLSession sessionWithConfiguration:cfg delegate:del delegateQueue:queue];
        NSURLSessionDataTask* task = [session dataTaskWithRequest:req];
        [task resume];
    }

    void fetch_gmail_counts_async(
        const std::string& email,
        const std::string& app_password,
        std::function<void(GmailFetchResult)> cb) override {
        std::string clean_email = sanitize_single_line(email, false);
        std::string clean_pass = sanitize_single_line(app_password, true);
        if (clean_email.empty() || clean_pass.empty()) {
            if (cb) {
                GmailFetchResult res;
                res.error = "Missing Gmail credentials.";
                cb(std::move(res));
            }
            return;
        }
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            GmailFetchResult res;

            dispatch_queue_t nwq = dispatch_queue_create("com.pikoisland.imap", DISPATCH_QUEUE_SERIAL);
            nw_endpoint_t ep = nw_endpoint_create_host("imap.gmail.com", "993");
            nw_parameters_t params = nw_parameters_create_secure_tcp(
                NW_PARAMETERS_DEFAULT_CONFIGURATION, NW_PARAMETERS_DEFAULT_CONFIGURATION);
            nw_connection_t conn = nw_connection_create(ep, params);
            nw_connection_set_queue(conn, nwq);

            __block dispatch_semaphore_t ready_sem = dispatch_semaphore_create(0);
            __block bool conn_ready = false;
            __block std::string conn_err;

            nw_connection_set_state_changed_handler(conn, ^(nw_connection_state_t state, nw_error_t error) {
                if (state == nw_connection_state_ready) {
                    conn_ready = true;
                    dispatch_semaphore_signal(ready_sem);
                } else if (state == nw_connection_state_failed || state == nw_connection_state_cancelled) {
                    if (error) conn_err = "TLS connection failed.";
                    dispatch_semaphore_signal(ready_sem);
                }
            });
            nw_connection_start(conn);

            long w = dispatch_semaphore_wait(ready_sem, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(8 * NSEC_PER_SEC)));
            if (w != 0 || !conn_ready) {
                res.error = conn_err.empty() ? "Could not connect to imap.gmail.com:993." : conn_err;
                nw_connection_set_state_changed_handler(conn, nil);
                nw_connection_cancel(conn);
                cb(std::move(res));
                return;
            }

            std::string buf;
            std::string resp;
            bool ok = false;
            std::string err;

            if (!nw_imap_exchange(conn, nwq, buf, "*", resp, ok, err) || !ok) {
                res.error = err.empty() ? "IMAP greeting failed." : err;
            } else {
                std::string login_cmd = "A1 LOGIN \"" + escape_imap_quoted(clean_email) + "\" \"" +
                                        escape_imap_quoted(clean_pass) + "\"\r\n";
                resp.clear();
                if (!nw_imap_send(conn, login_cmd) || !nw_imap_exchange(conn, nwq, buf, "A1", resp, ok, err)) {
                    res.error = err.empty() ? "IMAP login failed." : err;
                } else if (!ok) {
                    if (err.find("AUTHENTICATIONFAILED") != std::string::npos ||
                        err.find("Invalid credentials") != std::string::npos) {
                        res.error = "Invalid Gmail email or App Password.";
                    } else if (err.find("Application-specific") != std::string::npos) {
                        res.error = "Use a 16-character Google App Password.";
                    } else {
                        res.error = err;
                    }
                } else {
                    resp.clear();
                    if (!nw_imap_send(conn, "A2 EXAMINE INBOX\r\n") ||
                        !nw_imap_exchange(conn, nwq, buf, "A2", resp, ok, err) || !ok) {
                        res.error = err.empty() ? "Cannot examine INBOX (enable IMAP in Gmail)." : err;
                    } else {
                        int exists = parse_imap_exists_count(resp);
                        auto query_count = [&](const std::string& tag, const std::string& expr, int& out_cnt) -> bool {
                            std::string cmd = tag + " UID SEARCH RETURN (COUNT) " + expr + "\r\n";
                            std::string r;
                            bool qok = false;
                            std::string qerr;
                            if (!nw_imap_send(conn, cmd) || !nw_imap_exchange(conn, nwq, buf, tag, r, qok, qerr)) {
                                res.error = qerr.empty() ? "Search failed." : qerr;
                                return false;
                            }
                            int cnt = parse_imap_search_count(r);
                            if (!qok || cnt < 0) {
                                std::string tag2 = tag + "B";
                                std::string cmd2 = tag2 + " UID SEARCH " + expr + "\r\n";
                                r.clear();
                                if (nw_imap_send(conn, cmd2) && nw_imap_exchange(conn, nwq, buf, tag2, r, qok, qerr) && qok) {
                                    cnt = parse_imap_search_count(r);
                                }
                            }
                            out_cnt = std::max(0, cnt);
                            return true;
                        };

                        if (query_count("A3", "X-GM-RAW \"in:inbox category:primary is:unread\"", res.unread_count) &&
                            query_count("A4", "X-GM-RAW \"in:inbox category:primary newer_than:1d is:unread\"", res.today_unread) &&
                            query_count("A5", "X-GM-RAW \"in:inbox is:starred\"", res.starred_count)) {
                            if (exists > 0) {
                                auto search_primary_tail = [&](const std::string& tag, const std::string& expr) -> std::vector<uint64_t> {
                                    std::string cmd = tag + " UID SEARCH " + expr + "\r\n";
                                    std::string sresp;
                                    bool sok = false;
                                    std::string serr;
                                    if (nw_imap_send(conn, cmd) && nw_imap_exchange(conn, nwq, buf, tag, sresp, sok, serr) && sok) {
                                        return parse_imap_search_tail_ids(sresp, 10);
                                    }
                                    return {};
                                };
                                std::vector<uint64_t> uids = search_primary_tail("A6A", "X-GM-RAW \"in:inbox category:primary newer_than:90d\"");
                                if (uids.size() < 10) {
                                    std::vector<uint64_t> all_uids = search_primary_tail("A6B", "X-GM-RAW \"in:inbox category:primary\"");
                                    if (all_uids.size() > uids.size()) uids = std::move(all_uids);
                                }
                                if (!uids.empty()) {
                                    std::string uid_set;
                                    for (size_t i = 0; i < uids.size(); ++i) {
                                        if (i > 0) uid_set.push_back(',');
                                        uid_set += std::to_string(uids[i]);
                                    }
                                    std::string fcmd = "A6F UID FETCH " + uid_set +
                                                       " (UID FLAGS X-GM-THRID INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)])\r\n";
                                    std::string fresp;
                                    bool fok = false;
                                    std::string ferr;
                                    if (nw_imap_send(conn, fcmd) && nw_imap_exchange(conn, nwq, buf, "A6F", fresp, fok, ferr) && fok) {
                                        res.recent = parse_imap_fetch_messages(fresp, 10);
                                    }
                                }
                            }
                            res.ok = true;
                        }
                    }
                }
                nw_imap_send(conn, "A9 LOGOUT\r\n");
            }

            nw_connection_set_state_changed_handler(conn, nil);
            nw_connection_cancel(conn);
            if (cb) cb(std::move(res));
        });
    }

    void send_gmail_attachment_async(
        const std::string& from_email,
        const std::string& app_password,
        const std::string& to_email,
        const std::string& subject,
        const std::string& body,
        const std::string& file_path,
        std::function<void(bool ok, std::string err)> cb) override {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            std::string clean_from = sanitize_single_line(from_email, false);
            std::string clean_pass = sanitize_single_line(app_password, true);
            std::string clean_to = sanitize_single_line(to_email, true);
            std::string clean_subj = sanitize_single_line(subject, false);
            if (clean_from.empty() || clean_pass.empty() || clean_to.empty() || file_path.empty()) {
                if (cb) cb(false, "Missing email details or file.");
                return;
            }
            NSString* ns_path = [NSString stringWithUTF8String:file_path.c_str()];
            NSData* fdata = ns_path ? [NSData dataWithContentsOfFile:ns_path] : nil;
            if (!fdata) {
                if (cb) cb(false, "Cannot read file.");
                return;
            }
            std::string fname = ns_path.lastPathComponent ? ns_path.lastPathComponent.UTF8String : "attachment";
            std::string safe_fname;
            for (unsigned char ch : fname) {
                if (ch >= 32 && ch < 127 && ch != '"' && ch != '\\') safe_fname.push_back(static_cast<char>(ch));
                else if (ch >= 128) safe_fname.push_back('_');
            }
            if (safe_fname.empty()) safe_fname = "attachment";

            std::string b64_file = base64_encode(static_cast<const uint8_t*>(fdata.bytes), fdata.length);
            std::string boundary = "----PikoIslandBoundary" + generate_random_hex_token(8);

            std::ostringstream mime;
            mime << "From: <" << clean_from << ">\r\n"
                 << "To: <" << clean_to << ">\r\n"
                 << "Subject: " << clean_subj << "\r\n"
                 << "MIME-Version: 1.0\r\n"
                 << "Content-Type: multipart/mixed; boundary=\"" << boundary << "\"\r\n\r\n"
                 << "--" << boundary << "\r\n"
                 << "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
                 << body << "\r\n\r\n"
                 << "--" << boundary << "\r\n"
                 << "Content-Type: application/octet-stream; name=\"" << safe_fname << "\"\r\n"
                 << "Content-Transfer-Encoding: base64\r\n"
                 << "Content-Disposition: attachment; filename=\"" << safe_fname << "\"\r\n\r\n";
            for (size_t off = 0; off < b64_file.size(); off += 76) {
                mime << b64_file.substr(off, 76) << "\r\n";
            }
            mime << "--" << boundary << "--\r\n";
            std::string mime_str = mime.str();

            // Write credentials to a temp 0600 curl config file so password is never in argv
            NSString* cfg_path = [NSTemporaryDirectory()
                stringByAppendingPathComponent:[NSString stringWithFormat:@"piko_smtp_%u.cfg", arc4random()]];
            auto esc_cfg = [](const std::string& s) -> std::string {
                std::string o;
                for (char c : s) {
                    if (c == '\\' || c == '"') o.push_back('\\');
                    o.push_back(c);
                }
                return o;
            };
            std::string cfg_txt = "user = \"" + esc_cfg(clean_from + ":" + clean_pass) + "\"\n";
            NSData* cfg_data = [NSData dataWithBytes:cfg_txt.data() length:cfg_txt.size()];
            [[NSFileManager defaultManager] createFileAtPath:cfg_path
                                                    contents:cfg_data
                                                  attributes:@{NSFilePosixPermissions: @0600}];

            NSPipe* in_pipe = [NSPipe pipe];
            NSPipe* err_pipe = [NSPipe pipe];
            NSTask* task = [[NSTask alloc] init];
            task.launchPath = @"/usr/bin/curl";
            task.arguments = @[
                @"--silent", @"--show-error",
                @"--url", @"smtps://smtp.gmail.com:465",
                @"--ssl-reqd",
                @"--config", cfg_path,
                @"--mail-from", [NSString stringWithUTF8String:clean_from.c_str()],
                @"--mail-rcpt", [NSString stringWithUTF8String:clean_to.c_str()],
                @"--upload-file", @"-"
            ];
            task.standardInput = in_pipe;
            task.standardError = err_pipe;

            bool ok = false;
            std::string err_msg;
            @try {
                [task launch];
                NSFileHandle* wh = in_pipe.fileHandleForWriting;
                NSData* mdata = [NSData dataWithBytes:mime_str.data() length:mime_str.size()];
                [wh writeData:mdata];
                [wh closeFile];
                [task waitUntilExit];
                ok = (task.terminationStatus == 0);
                if (!ok) {
                    NSData* ed = [err_pipe.fileHandleForReading readDataToEndOfFile];
                    if (ed && ed.length > 0) {
                        err_msg.assign(static_cast<const char*>(ed.bytes), ed.length);
                        err_msg = sanitize_single_line(err_msg, false);
                    }
                }
            } @catch (...) {
                ok = false;
                err_msg = "Failed to launch curl SMTP.";
            }
            [[NSFileManager defaultManager] removeItemAtPath:cfg_path error:nil];
            if (cb) cb(ok, ok ? "" : (err_msg.empty() ? "SMTP send failed." : err_msg));
        });
    }

    void upload_temp_file_async(
        const std::string& file_path,
        std::function<void(bool ok, std::string url, std::string err)> cb) override {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            NSString* ns_path = [NSString stringWithUTF8String:file_path.c_str()];
            NSDictionary* attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:ns_path error:nil];
            if (!attrs) {
                if (cb) cb(false, "", "File not accessible.");
                return;
            }
            if (attrs.fileSize > 200ULL * 1024ULL * 1024ULL) {
                if (cb) cb(false, "", "File exceeds 200 MB internet QR limit.");
                return;
            }
            auto run_curl = [](NSArray<NSString*>* args, std::string& out) -> bool {
                out.clear();
                NSPipe* pipe = [NSPipe pipe];
                NSTask* task = [[NSTask alloc] init];
                task.launchPath = @"/usr/bin/curl";
                task.arguments = args;
                task.standardOutput = pipe;
                @try {
                    [task launch];
                    NSData* d = [pipe.fileHandleForReading readDataToEndOfFile];
                    [task waitUntilExit];
                    if (d && d.length > 0) out.assign(static_cast<const char*>(d.bytes), d.length);
                    return (task.terminationStatus == 0);
                } @catch (...) {
                    return false;
                }
            };
            std::string out;
            NSString* farg = [NSString stringWithFormat:@"fileToUpload=@\"%@\"", ns_path];
            if (run_curl(@[@"-sS", @"-m", @"45", @"-F", @"reqtype=fileupload", @"-F", @"time=1h", @"-F", farg,
                           @"https://litterbox.catbox.moe/resources/internals/api.php"], out)) {
                std::string u = sanitize_single_line(out, true);
                if (u.rfind("https://", 0) == 0 && u.size() > 12) {
                    if (cb) cb(true, u, "");
                    return;
                }
            }
            NSString* farg2 = [NSString stringWithFormat:@"file=@\"%@\"", ns_path];
            if (run_curl(@[@"-sS", @"-m", @"45", @"-F", farg2, @"https://tmpfiles.org/api/v1/upload"], out)) {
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
            if (cb) cb(false, "", "Temporary upload failed. Check internet connection.");
        });
    }

    void discover_most_used_apps_async(std::function<void(std::vector<AppEntry>)> cb) override {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
            std::vector<AppEntry> found;
            std::unordered_map<std::string, size_t> seen;

            auto add_bundle = [&](NSString* path, int bonus_use) {
                if (!path || path.length == 0) return;
                NSString* last = path.lastPathComponent;
                if ([last isEqualToString:@"PikoIsland.app"]) return;
                std::string p = path.UTF8String;
                if (seen.count(p)) {
                    found[seen[p]].use_count = std::max(found[seen[p]].use_count, bonus_use);
                    return;
                }

                NSString* dname = [[NSFileManager defaultManager] displayNameAtPath:path];
                if ([dname hasSuffix:@".app"]) dname = [dname substringToIndex:dname.length - 4];
                if (!dname || dname.length == 0) {
                    dname = [last stringByDeletingPathExtension];
                }

                AppEntry entry;
                entry.path = p;
                entry.name = dname ? dname.UTF8String : last.UTF8String;
                entry.use_count = bonus_use;

                NSURL* u = [NSURL fileURLWithPath:path];
                if (u) {
                    MDItemRef md = MDItemCreateWithURL(kCFAllocatorDefault, (__bridge CFURLRef)u);
                    if (md) {
                        id uc = CFBridgingRelease(MDItemCopyAttribute(md, CFSTR("kMDItemUseCount")));
                        if ([uc isKindOfClass:[NSNumber class]]) {
                            entry.use_count = std::max(entry.use_count, [uc intValue]);
                        }
                        id lu = CFBridgingRelease(MDItemCopyAttribute(md, kMDItemLastUsedDate));
                        if ([lu isKindOfClass:[NSDate class]]) {
                            entry.last_used_epoch = static_cast<int64_t>([(NSDate*)lu timeIntervalSince1970]);
                        }
                        CFRelease(md);
                    }
                }
                seen[p] = found.size();
                found.push_back(std::move(entry));
            };

            NSArray<NSString*>* dirs = @[
                @"/Applications",
                [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"],
                @"/System/Applications",
            ];
            NSFileManager* fm = [NSFileManager defaultManager];
            for (NSString* dir in dirs) {
                NSArray<NSString*>* items = [fm contentsOfDirectoryAtPath:dir error:nil];
                for (NSString* item in items) {
                    if ([item.pathExtension.lowercaseString isEqualToString:@"app"]) {
                        add_bundle([dir stringByAppendingPathComponent:item], 0);
                    }
                }
            }
            for (NSRunningApplication* ra in [NSWorkspace sharedWorkspace].runningApplications) {
                if (ra.activationPolicy == NSApplicationActivationPolicyRegular && ra.bundleURL.path) {
                    add_bundle(ra.bundleURL.path, 3);
                }
            }
            cb(std::move(found));
        });
    }

    void pick_application_async(std::function<void(bool ok, std::string path, std::string name)> cb) override {
        dispatch_async(dispatch_get_main_queue(), ^{
            picking_file_.store(true);
            CGWindowLevel prev_level = panel_ ? panel_.level : (NSMainMenuWindowLevel + 4);
            if (panel_) panel_.level = NSNormalWindowLevel;

            NSOpenPanel* op = [NSOpenPanel openPanel];
            op.canChooseFiles = YES;
            op.canChooseDirectories = NO;
            op.allowsMultipleSelection = NO;
            op.treatsFilePackagesAsDirectories = NO;
            if (@available(macOS 11.0, *)) {
                op.allowedContentTypes = @[UTTypeApplicationBundle];
            }
            op.directoryURL = [NSURL fileURLWithPath:@"/Applications"];
            [NSApp activateIgnoringOtherApps:YES];

            NSModalResponse resp = [op runModal];
            if (panel_) {
                panel_.level = prev_level;
                [panel_ orderFrontRegardless];
            }
            picking_file_.store(false);

            if (resp == NSModalResponseOK && op.URL && op.URL.path) {
                NSString* p = op.URL.path;
                NSString* dn = [[NSFileManager defaultManager] displayNameAtPath:p];
                if ([dn hasSuffix:@".app"]) dn = [dn substringToIndex:dn.length - 4];
                cb(true, p.UTF8String, dn ? dn.UTF8String : p.lastPathComponent.UTF8String);
            } else {
                cb(false, "", "");
            }
        });
    }

    void pick_file_async(std::function<void(bool ok, std::string path)> cb) override {
        dispatch_async(dispatch_get_main_queue(), ^{
            picking_file_.store(true);
            CGWindowLevel prev_level = panel_ ? panel_.level : (NSMainMenuWindowLevel + 4);
            if (panel_) panel_.level = NSNormalWindowLevel;

            NSOpenPanel* op = [NSOpenPanel openPanel];
            op.canChooseFiles = YES;
            op.canChooseDirectories = NO;
            op.allowsMultipleSelection = NO;
            op.treatsFilePackagesAsDirectories = NO;
            [NSApp activateIgnoringOtherApps:YES];

            NSModalResponse resp = [op runModal];
            if (panel_) {
                panel_.level = prev_level;
                [panel_ orderFrontRegardless];
            }
            picking_file_.store(false);

            if (resp == NSModalResponseOK && op.URL && op.URL.path) {
                cb(true, op.URL.path.UTF8String);
            } else {
                cb(false, "");
            }
        });
    }

    void launch_application(const std::string& path) override {
        if (path.empty()) return;
        NSString* ns = [NSString stringWithUTF8String:path.c_str()];
        if (!ns) return;
        dispatch_async(dispatch_get_main_queue(), ^{
            NSURL* u = [NSURL fileURLWithPath:ns];
            if (!u) return;
            NSWorkspaceOpenConfiguration* cfg = [NSWorkspaceOpenConfiguration configuration];
            cfg.activates = YES;
            [[NSWorkspace sharedWorkspace] openApplicationAtURL:u configuration:cfg completionHandler:nil];
        });
    }

    void capture_window_at(
        piko::Point screen_pt,
        std::function<void(WindowCaptureResult)> cb) override {
        pid_t self_pid = getpid();
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            WindowCaptureResult res;
            CFArrayRef wins = CGWindowListCopyWindowInfo(
                kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
                kCGNullWindowID);
            if (!wins) {
                res.error = "Unable to enumerate windows (check Screen Recording permission).";
                cb(std::move(res));
                return;
            }

            bool use_point = (screen_pt.x > -9000.0f);
            float qx = screen_pt.x;
            float qy = screen_pt.y;
            if (use_point) {
                __block CGFloat primary_h = 900.0;
                dispatch_sync(dispatch_get_main_queue(), ^{
                    NSScreen* primary = NSScreen.screens.firstObject;
                    if (primary) primary_h = primary.frame.size.height;
                });
                qy = static_cast<float>(primary_h) - screen_pt.y;
            }

            CGWindowID target_wid = kCGNullWindowID;
            std::string target_title;

            CFIndex cnt = CFArrayGetCount(wins);
            for (CFIndex i = 0; i < cnt; ++i) {
                NSDictionary* info = (__bridge NSDictionary*)CFArrayGetValueAtIndex(wins, i);
                NSNumber* pid_num = info[(id)kCGWindowOwnerPID];
                if (!pid_num || pid_num.intValue == self_pid) continue;
                NSNumber* layer_num = info[(id)kCGWindowLayer];
                if (layer_num && layer_num.intValue != 0) continue;

                CGRect bounds = CGRectZero;
                NSDictionary* bdict = info[(id)kCGWindowBounds];
                if (!bdict || !CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)bdict, &bounds)) continue;
                if (bounds.size.width < 80.0 || bounds.size.height < 80.0) continue;

                if (use_point && !CGRectContainsPoint(bounds, CGPointMake(qx, qy))) continue;

                NSNumber* wid_num = info[(id)kCGWindowNumber];
                if (!wid_num) continue;
                target_wid = static_cast<CGWindowID>(wid_num.unsignedIntValue);
                NSString* owner = info[(id)kCGWindowOwnerName];
                NSString* title = info[(id)kCGWindowName];
                if (owner && title && title.length > 0) {
                    target_title = std::string(owner.UTF8String) + " — " + std::string(title.UTF8String);
                } else if (owner) {
                    target_title = owner.UTF8String;
                }
                break;
            }
            CFRelease(wins);

            if (target_wid == kCGNullWindowID) {
                res.error = "No target window found under cursor.";
                cb(std::move(res));
                return;
            }

            NSString* tmp_path = [NSTemporaryDirectory()
                stringByAppendingPathComponent:[NSString stringWithFormat:@"piko_cap_%u.png", arc4random()]];
            NSTask* task = [[NSTask alloc] init];
            task.launchPath = @"/usr/sbin/screencapture";
            task.arguments = @[@"-x", @"-o", @"-l", [NSString stringWithFormat:@"%u", target_wid], tmp_path];
            @try {
                [task launch];
                [task waitUntilExit];
            } @catch (...) {
                res.error = "screencapture failed.";
                cb(std::move(res));
                return;
            }

            NSData* png = [NSData dataWithContentsOfFile:tmp_path];
            [[NSFileManager defaultManager] removeItemAtPath:tmp_path error:nil];
            if (png && png.length > 0) {
                res.ok = true;
                res.window_title = target_title;
                const uint8_t* ptr = static_cast<const uint8_t*>(png.bytes);
                res.png_bytes.assign(ptr, ptr + png.length);
            } else {
                res.window_title = target_title;
                res.error = "Grant Screen Recording permission in System Settings -> Privacy & Security.";
            }
            cb(std::move(res));
        });
    }

    void set_launch_at_login(bool enabled) override {
        std::string plist_dir = path_join(path_join(home_dir_, "Library"), "LaunchAgents");
        std::string plist_path = path_join(plist_dir, "com.pikoisland.app.plist");
        if (!enabled) {
            remove_file_if_exists(plist_path);
            return;
        }
        std::string xml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            "<plist version=\"1.0\">\n<dict>\n"
            "  <key>Label</key><string>com.pikoisland.app</string>\n"
            "  <key>ProgramArguments</key>\n  <array>\n    <string>" + exe_path_ + "</string>\n  </array>\n"
            "  <key>RunAtLoad</key><true/>\n"
            "</dict>\n</plist>\n";
        write_text_file(plist_path, xml, false);
    }

    void set_text_input_active(bool active) override {
        auto apply = ^{
            if (!panel_) return;
            panel_.allowKeyFocus = active ? YES : NO;
            if (active) {
                [NSApp activateIgnoringOtherApps:YES];
                [panel_ makeKeyAndOrderFront:nil];
                [panel_ makeFirstResponder:view_];
            }
        };
        if ([NSThread isMainThread]) apply();
        else dispatch_async(dispatch_get_main_queue(), apply);
    }

    std::string get_clipboard_text() override {
        __block std::string out;
        if ([NSThread isMainThread]) {
            NSString* s = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
            if (s) out = s.UTF8String;
        } else {
            dispatch_sync(dispatch_get_main_queue(), ^{
                NSString* s = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
                if (s) out = s.UTF8String;
            });
        }
        return out;
    }

    bool is_clipboard_sensitive() override {
        __block bool sensitive = false;
        auto check = ^{
            NSPasteboard* pb = [NSPasteboard generalPasteboard];
            for (NSPasteboardType t in pb.types) {
                if ([t isEqualToString:@"org.nspasteboard.ConcealedType"] ||
                    [t isEqualToString:@"org.nspasteboard.TransientType"] ||
                    [t isEqualToString:@"org.nspasteboard.AutoGeneratedType"] ||
                    [t isEqualToString:@"com.agilebits.onepassword"]) {
                    sensitive = true;
                    break;
                }
            }
        };
        if ([NSThread isMainThread]) check();
        else dispatch_sync(dispatch_get_main_queue(), check);
        return sensitive;
    }

    void set_clipboard_text(const std::string& text) override {
        NSString* ns = [NSString stringWithUTF8String:text.c_str()];
        if (!ns) return;
        dispatch_async(dispatch_get_main_queue(), ^{
            NSPasteboard* pb = [NSPasteboard generalPasteboard];
            [pb clearContents];
            [pb setString:ns forType:NSPasteboardTypeString];
        });
    }

    uint64_t clipboard_change_count() override {
        return static_cast<uint64_t>([[NSPasteboard generalPasteboard] changeCount]);
    }

    void open_url(const std::string& url) override {
        if (!is_safe_open_url(url, true)) return;
        NSString* ns = [NSString stringWithUTF8String:url.c_str()];
        if (!ns) return;
        NSURL* u = [NSURL URLWithString:ns];
        if (u) {
            dispatch_async(dispatch_get_main_queue(), ^{
                [[NSWorkspace sharedWorkspace] openURL:u];
            });
        }
    }

    void reveal_file(const std::string& path) override {
        NSString* ns = [NSString stringWithUTF8String:path.c_str()];
        if (!ns) return;
        dispatch_async(dispatch_get_main_queue(), ^{
            [[NSWorkspace sharedWorkspace] selectFile:ns inFileViewerRootedAtPath:@""];
        });
    }

    void open_file_safely(const std::string& path) override {
        if (path.empty() || path[0] != '/') return;
        for (unsigned char ch : path) {
            if (ch < 0x20 || ch == 0x7F) return;
        }
        NSString* ns = [NSString stringWithUTF8String:path.c_str()];
        if (!ns) return;
        NSDictionary* attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:ns error:nil];
        if (!attrs || [[attrs objectForKey:NSFileType] isEqualToString:NSFileTypeSymbolicLink]) return;
        NSString* ext_ns = [[ns pathExtension] lowercaseString];
        if (ext_ns.length > 0) {
            std::string ext = std::string(".") + [ext_ns UTF8String];
            if (is_risky_executable_extension(ext)) {
                reveal_file(path);
                return;
            }
        }
        NSURL* u = [NSURL fileURLWithPath:ns];
        if (!u) return;
        dispatch_async(dispatch_get_main_queue(), ^{
            [[NSWorkspace sharedWorkspace] openURL:u];
        });
    }

    void lock_screen() override {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            using SacLockFn = void (*)();
            static SacLockFn lock_fn = []() -> SacLockFn {
                void* h = dlopen("/System/Library/PrivateFrameworks/login.framework/Versions/Current/login", RTLD_LAZY);
                return h ? reinterpret_cast<SacLockFn>(dlsym(h, "SACLockScreenImmediate")) : nullptr;
            }();
            if (lock_fn) {
                lock_fn();
                return;
            }
            @try {
                NSTask* task = [[NSTask alloc] init];
                task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/pmset"];
                task.arguments = @[@"displaysleepnow"];
                [task launchAndReturnError:nil];
            } @catch (...) {
            }
        });
    }

    bool is_fullscreen_app_active() override {
        __block bool fs = false;
        auto check = ^{
            NSRunningApplication* front = [[NSWorkspace sharedWorkspace] frontmostApplication];
            if (!front || front.processIdentifier == getpid()) return;
            NSScreen* scr = NSScreen.screens.firstObject ?: [NSScreen mainScreen];
            if (!scr) return;
            CGRect scr_rect = scr.frame;
            CFArrayRef wins = CGWindowListCopyWindowInfo(
                kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
                kCGNullWindowID);
            if (!wins) return;
            CFIndex cnt = CFArrayGetCount(wins);
            for (CFIndex i = 0; i < cnt; ++i) {
                NSDictionary* info = (__bridge NSDictionary*)CFArrayGetValueAtIndex(wins, i);
                NSNumber* pid_num = info[(id)kCGWindowOwnerPID];
                if (!pid_num || pid_num.intValue != front.processIdentifier) continue;
                NSNumber* layer_num = info[(id)kCGWindowLayer];
                if (layer_num && layer_num.intValue != 0) continue;
                CGRect b = CGRectZero;
                NSDictionary* bd = info[(id)kCGWindowBounds];
                if (bd && CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)bd, &b)) {
                    if (b.size.width >= scr_rect.size.width - 4.0 &&
                        b.size.height >= scr_rect.size.height - 4.0) {
                        fs = true;
                        break;
                    }
                }
            }
            CFRelease(wins);
        };
        if ([NSThread isMainThread]) check();
        else dispatch_sync(dispatch_get_main_queue(), check);
        return fs;
    }

    void show_notification(const std::string& title, const std::string& body) override {
        NSString* ns_title = [NSString stringWithUTF8String:title.c_str()] ?: @"Piko Island";
        NSString* ns_body = [NSString stringWithUTF8String:body.c_str()] ?: @"";
        dispatch_async(dispatch_get_main_queue(), ^{
            if (NSBundle.mainBundle.bundleIdentifier.length == 0) return;
            @try {
                UNUserNotificationCenter* nc = [UNUserNotificationCenter currentNotificationCenter];
                auto post_req = ^{
                    UNMutableNotificationContent* mc = [[UNMutableNotificationContent alloc] init];
                    mc.title = ns_title;
                    mc.body = ns_body;
                    mc.sound = [UNNotificationSound defaultSound];
                    NSString* ident = [[NSUUID UUID] UUIDString];
                    UNNotificationRequest* req =
                        [UNNotificationRequest requestWithIdentifier:ident content:mc trigger:nil];
                    [nc addNotificationRequest:req withCompletionHandler:^(NSError* _Nullable) {}];
                };
                [nc getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings* settings) {
                    if (settings.authorizationStatus == UNAuthorizationStatusAuthorized ||
                        settings.authorizationStatus == UNAuthorizationStatusProvisional) {
                        post_req();
                    } else if (settings.authorizationStatus == UNAuthorizationStatusNotDetermined) {
                        [nc requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
                                          completionHandler:^(BOOL granted, NSError* _Nullable) {
                            if (granted) post_req();
                        }];
                    }
                }];
            } @catch (...) {
            }
        });
    }

    void update_window_bounds(
        float env_w,
        float env_h,
        float pill_w,
        float pill_h,
        float top_offset,
        float shadow_pad,
        bool hidden) override {
        auto apply = ^{
            if (!panel_ || !view_) return;
            if (hidden) {
                view_.mouseDownInside = NO;
                panel_.ignoresMouseEvents = YES;
                [panel_ orderOut:nil];
                return;
            }
            NSScreen* screen = NSScreen.screens.firstObject ?: [NSScreen mainScreen];
            if (!screen) return;
            NSRect sf = screen.frame;
            CGFloat win_w = env_w + shadow_pad * 2.0;
            CGFloat win_h = env_h + shadow_pad * 1.5;
            CGFloat x = std::round(sf.origin.x + (sf.size.width - win_w) * 0.5);
            CGFloat top_y = sf.origin.y + sf.size.height - top_offset;
            CGFloat y = std::round(top_y - win_h + shadow_pad * 0.25);
            NSRect new_frame = NSMakeRect(x, y, win_w, win_h);

            NSRect cur = panel_.frame;
            bool frame_changed =
                (std::fabs(cur.origin.x - x) > 0.5 ||
                 std::fabs(cur.origin.y - y) > 0.5 ||
                 std::fabs(cur.size.width - win_w) > 0.5 ||
                 std::fabs(cur.size.height - win_h) > 0.5);
            bool size_changed =
                (std::fabs(cur.size.width - win_w) > 0.5 ||
                 std::fabs(cur.size.height - win_h) > 0.5);
            if (size_changed) {
                expanded_dirty_ = true;
                idle_dirty_ = true;
                drop_dirty_ = true;
                overlay_dirty_ = true;
            }
            CGFloat px = (win_w - pill_w) * 0.5;
            CGFloat py = (pill_h <= 10.0f) ? 2.0 : (shadow_pad * 0.25);
            view_.activePillRect = NSMakeRect(px, py, pill_w, pill_h);
            if (frame_changed) {
                [CATransaction begin];
                [CATransaction setDisableActions:YES];
                [panel_ setFrame:new_frame display:NO];
                view_.frame = NSMakeRect(0, 0, win_w, win_h);
                present_if_needed();
                [CATransaction commit];
                update_mouse_passthrough(([NSEvent pressedMouseButtons] & 1) != 0);
                if (!panel_.isVisible) {
                    [panel_ orderFrontRegardless];
                }
            } else {
                update_mouse_passthrough(([NSEvent pressedMouseButtons] & 1) != 0);
                if (!panel_.isVisible) {
                    [panel_ orderFrontRegardless];
                }
                schedule_present();
            }
        };
        if ([NSThread isMainThread]) apply();
        else dispatch_async(dispatch_get_main_queue(), apply);
    }

    void request_redraw() override {
        auto mark = ^{
            expanded_dirty_ = true;
            idle_dirty_ = true;
            drop_dirty_ = true;
            overlay_dirty_ = true;
            schedule_present();
        };
        if ([NSThread isMainThread]) mark();
        else dispatch_async(dispatch_get_main_queue(), mark);
    }

    void present_if_needed() {
        if (![NSThread isMainThread]) return;
        present_needs_commit_ = false;
        present_gpu_layers();
    }

    void request_quit() override {
        dispatch_async(dispatch_get_main_queue(), ^{
            [NSApp terminate:nil];
        });
    }

    std::string executable_path() const override { return exe_path_; }
    std::string config_dir() const override { return cfg_dir_; }
    std::string home_dir() const override { return home_dir_; }

    bool has_notch() const override {
        __block bool notch = false;
        auto check = ^{
            NSScreen* screen = NSScreen.screens.firstObject ?: [NSScreen mainScreen];
            if (@available(macOS 12.0, *)) {
                if (screen && screen.safeAreaInsets.top > 0.0) {
                    notch = true;
                }
            }
        };
        if ([NSThread isMainThread]) check();
        else dispatch_sync(dispatch_get_main_queue(), check);
        return notch;
    }

    bool is_macos() const override { return true; }

    bool is_online() const override {
        return online_.load();
    }

    void get_screen_size(float& out_w, float& out_h) const override {
        __block float sw = 1440.0f;
        __block float sh = 900.0f;
        auto read_sz = ^{
            NSScreen* screen = NSScreen.screens.firstObject ?: [NSScreen mainScreen];
            if (screen) {
                sw = static_cast<float>(screen.frame.size.width);
                sh = static_cast<float>(screen.frame.size.height);
            }
        };
        if ([NSThread isMainThread]) read_sz();
        else dispatch_sync(dispatch_get_main_queue(), read_sz);
        out_w = sw;
        out_h = sh;
    }

    bool hotkey_bound(HotkeyId id) const override {
        int idx = static_cast<int>(id);
        return (idx >= 1 && idx <= kHotkeyCount) ? hotkey_ok_[idx] : false;
    }

    void set_last_player(const std::string& p, const std::string& bid) {
        std::lock_guard<std::mutex> lock(media_mu_);
        last_player_ = p;
        last_bundle_id_ = bid;
    }

    void record_dnc_media(const MediaInfo& m, const std::string& bid) {
        std::lock_guard<std::mutex> lock(media_mu_);
        if (m.active && !m.title.empty()) {
            dnc_media_ = m;
            dnc_bid_ = bid;
            dnc_ts_ = CACurrentMediaTime();
        } else if (dnc_bid_ == bid) {
            dnc_media_ = MediaInfo{};
            dnc_bid_.clear();
            dnc_ts_ = 0.0;
        }
    }

    void clear_dnc_media() {
        std::lock_guard<std::mutex> lock(media_mu_);
        dnc_media_ = MediaInfo{};
        dnc_bid_.clear();
        dnc_ts_ = 0.0;
    }

    bool is_picking_file() const { return picking_file_.load(); }

    void update_mouse_passthrough(bool is_drag) {
        if (![NSThread isMainThread]) return;
        if (!panel_ || !view_ || !panel_.isVisible) {
            if (panel_ && !panel_.ignoresMouseEvents) panel_.ignoresMouseEvents = YES;
            return;
        }
        if (view_.mouseDownInside) {
            if (panel_.ignoresMouseEvents) panel_.ignoresMouseEvents = NO;
            return;
        }
        NSPoint sp = [NSEvent mouseLocation];
        NSRect pf = panel_.frame;
        CGFloat lx = sp.x - pf.origin.x;
        CGFloat ly = pf.size.height - (sp.y - pf.origin.y);
        NSPoint lp = NSMakePoint(lx, ly);
        NSRect hit = [view_ effectiveHitRect];
        if (is_drag && view_.activePillRect.size.height <= 46.0) {
            hit = NSInsetRect(hit, -8.0, -4.0);
        }
        BOOL inside = NSPointInRect(lp, hit);
        BOOL want_ignore = !inside;
        if (panel_.ignoresMouseEvents != want_ignore) {
            panel_.ignoresMouseEvents = want_ignore;
        }
    }

private:
    void stop_anim_handles() {
        if (display_link_) {
            if (@available(macOS 14.0, *)) {
                CADisplayLink* dl = (CADisplayLink*)display_link_;
                [dl invalidate];
            }
            display_link_ = nil;
        }
        if (anim_timer_) {
            [anim_timer_ invalidate];
            anim_timer_ = nil;
        }
    }

    void post_nx_media_key(int nx_key) {
        dispatch_async(dispatch_get_main_queue(), ^{
            auto send_evt = ^(bool down) {
                NSInteger data1 = (static_cast<NSInteger>(nx_key) << 16) | ((down ? 0xa : 0xb) << 8);
                NSTimeInterval ts = [[NSProcessInfo processInfo] systemUptime];
                NSEvent* ev = [NSEvent otherEventWithType:NSEventTypeSystemDefined
                                                 location:NSZeroPoint
                                            modifierFlags:(down ? 0xa00 : 0xb00)
                                                timestamp:ts
                                             windowNumber:0
                                                  context:nil
                                                  subtype:8
                                                    data1:data1
                                                    data2:-1];
                CGEventRef cev = [ev CGEvent];
                if (cev) CGEventPost(kCGHIDEventTap, cev);
            };
            send_evt(true);
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(18 * NSEC_PER_MSEC)),
                           dispatch_get_main_queue(), ^{
                send_evt(false);
            });
        });
    }

    void setup_layers() {
        if (!view_ || !view_.layer || shadow_layer_) return;
        CALayer* root = view_.layer;
        root.masksToBounds = NO;
        root.actions = no_implicit_actions();

        shadow_layer_ = [CALayer layer];
        shadow_layer_.masksToBounds = NO;
        shadow_layer_.zPosition = -2.0;
        shadow_layer_.actions = no_implicit_actions();
        {
            CGColorRef sh_col = make_cg_color(Color::rgba(0, 0, 0, 1.0f));
            shadow_layer_.shadowColor = sh_col;
            CGColorRelease(sh_col);
        }

        glow_layer_ = [CALayer layer];
        glow_layer_.masksToBounds = NO;
        glow_layer_.zPosition = -1.5;
        glow_layer_.actions = no_implicit_actions();

        glass_view_ = [[NSVisualEffectView alloc] initWithFrame:view_.bounds];
        glass_view_.autoresizingMask = NSViewNotSizable;
        glass_view_.blendingMode = NSVisualEffectBlendingModeBehindWindow;
        glass_view_.state = NSVisualEffectStateActive;
        glass_view_.material = NSVisualEffectMaterialHUDWindow;
        glass_view_.wantsLayer = YES;
        glass_view_.layer.masksToBounds = YES;
        glass_view_.layer.zPosition = -1.0;
        glass_view_.layer.actions = no_implicit_actions();
        glass_mask_ = [CAShapeLayer layer];
        glass_mask_.actions = no_implicit_actions();
        [view_ addSubview:glass_view_];

        shell_layer_ = [CALayer layer];
        shell_layer_.masksToBounds = YES;
        shell_layer_.zPosition = 0.0;
        shell_layer_.actions = no_implicit_actions();

        shell_mask_ = [CAShapeLayer layer];
        shell_mask_.actions = no_implicit_actions();

        grad_layer_ = [CAGradientLayer layer];
        grad_layer_.actions = no_implicit_actions();
        CGColorRef g0 = make_cg_color(Color::rgba(36, 40, 62, 0.72f));
        CGColorRef g1 = make_cg_color(Color::rgba(16, 19, 32, 0.78f));
        grad_layer_.colors = @[(__bridge id)g0, (__bridge id)g1];
        grad_layer_.startPoint = CGPointMake(0.5, 0.0);
        grad_layer_.endPoint = CGPointMake(0.5, 1.0);
        CGColorRelease(g0);
        CGColorRelease(g1);

        sheen_layer_ = [CAGradientLayer layer];
        sheen_layer_.actions = no_implicit_actions();
        {
            CGColorRef s0 = make_cg_color(Color::rgba(255, 255, 255, 0.22f));
            CGColorRef s1 = make_cg_color(Color::rgba(255, 255, 255, 0.0f));
            sheen_layer_.colors = @[(__bridge id)s0, (__bridge id)s1];
            sheen_layer_.startPoint = CGPointMake(0.5, 0.0);
            sheen_layer_.endPoint = CGPointMake(0.5, 1.0);
            CGColorRelease(s0);
            CGColorRelease(s1);
        }

        eye_layer_ = [CALayer layer];
        eye_layer_.contentsGravity = kCAGravityResize;
        eye_layer_.actions = no_implicit_actions();

        content_layer_ = [CALayer layer];
        content_layer_.contentsGravity = kCAGravityResize;
        content_layer_.minificationFilter = kCAFilterTrilinear;
        content_layer_.allowsEdgeAntialiasing = NO;
        content_layer_.actions = no_implicit_actions();

        drop_layer_ = [CALayer layer];
        drop_layer_.contentsGravity = kCAGravityResize;
        drop_layer_.actions = no_implicit_actions();

        border_shape_ = [CAShapeLayer layer];
        border_shape_.fillColor = nil;
        border_shape_.lineWidth = 1.15;
        border_shape_.actions = no_implicit_actions();

        overlay_layer_ = [CALayer layer];
        overlay_layer_.contentsGravity = kCAGravityResize;
        overlay_layer_.zPosition = 10.0;
        overlay_layer_.actions = no_implicit_actions();

        [shell_layer_ addSublayer:grad_layer_];
        [shell_layer_ addSublayer:sheen_layer_];
        [shell_layer_ addSublayer:content_layer_];
        [shell_layer_ addSublayer:eye_layer_];
        [shell_layer_ addSublayer:drop_layer_];
        [shell_layer_ addSublayer:border_shape_];

        [root addSublayer:shadow_layer_];
        [root addSublayer:glow_layer_];
        [root addSublayer:shell_layer_];
        [root addSublayer:overlay_layer_];
    }

    void schedule_present() {
        present_needs_commit_ = true;
        if (in_display_link_ || present_scheduled_) return;
        present_scheduled_ = true;
        dispatch_async(dispatch_get_main_queue(), ^{
            present_scheduled_ = false;
            if (present_needs_commit_) {
                present_needs_commit_ = false;
                present_gpu_layers();
            }
        });
    }

    void present_gpu_layers() {
        if (!ctrl_ || !view_ || !panel_) return;
        if (!shadow_layer_) setup_layers();
        if (!shadow_layer_) return;

        ShellVisuals sv = ctrl_->shell_visuals();
        float win_w = static_cast<float>(view_.bounds.size.width);
        float win_h = static_cast<float>(view_.bounds.size.height);
        double scale = (panel_.backingScaleFactor > 0.1) ? panel_.backingScaleFactor : 2.0;

        [CATransaction begin];
        [CATransaction setDisableActions:YES];

        if (sv.mode == IslandMode::Hidden || win_w < 1.0f || win_h < 1.0f) {
            shadow_layer_.hidden = YES;
            glow_layer_.hidden = YES;
            if (glass_view_) glass_view_.hidden = YES;
            shell_layer_.hidden = YES;
            overlay_layer_.hidden = YES;
            [CATransaction commit];
            return;
        }

        if (!sv.use_gpu_shell) {
            shadow_layer_.hidden = YES;
            glow_layer_.hidden = YES;
            shell_layer_.hidden = YES;
            const float wa = std::max(0.0f, std::min(1.0f, sv.window_alpha));
            if (glass_view_) {
                float sy = sv.shadow_pad * 0.25f;
                if (sy + sv.pill_h > win_h - 2.0f) sy = std::max(0.0f, win_h - sv.pill_h - 2.0f);
                const float pivot_x = win_w * 0.5f;
                const float pivot_y = sy + sv.pill_h * 0.5f;
                const float bx = sv.window_scale_x;
                const float by = sv.window_scale_y;
                const float rs = std::min(bx, by);
                const float yn = sv.window_y_nudge;
                auto add_xformed_pill = [&](CGMutablePathRef mp, float rx, float ry, float rw, float rh,
                                            float tl, float tr, float br, float bl) {
                    float nw = rw * bx;
                    float nh = rh * by;
                    float nx = pivot_x + (rx - pivot_x) * bx;
                    float ny = pivot_y + yn + (ry - pivot_y) * by;
                    add_flipped_rounded_rect(mp, win_h, nx, ny, nw, nh, tl * rs, tr * rs, br * rs, bl * rs);
                };

                if (sv.spotlight_compact_circles) {
                    CGMutablePathRef mp = CGPathCreateMutable();
                    bool any_vis = false;
                    for (int i = 0; i < 5; ++i) {
                        const auto& b = sv.spotlight_bubbles[i];
                        if (!b.visible || b.alpha <= 0.10f) continue;
                        add_flipped_rounded_rect(mp, win_h, pivot_x + b.dx, sy + b.dy, b.w, b.h,
                                                 b.r, b.r, b.r, b.r);
                        any_vis = true;
                    }
                    if (any_vis) {
                        glass_view_.hidden = NO;
                        glass_view_.appearance = [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark];
                        glass_view_.material = NSVisualEffectMaterialHUDWindow;
                        glass_view_.alphaValue = sv.spotlight_bubbles[0].alpha;
                        glass_view_.frame = CGRectMake(0.0, 0.0, win_w, win_h);
                        glass_mask_.frame = CGRectMake(0.0, 0.0, win_w, win_h);
                        glass_mask_.path = mp;
                        glass_view_.layer.mask = glass_mask_;
                        glass_view_.layer.cornerRadius = 0.0;
                        last_glass_light_ = -1;
                    } else {
                        glass_view_.hidden = YES;
                    }
                    CGPathRelease(mp);
                } else if ((sv.split_music_bubble || sv.hw_pill_visible || sv.spot_btn_visible) && wa > 0.01f) {
                    // macOS Compact Multi-Island: real frosted NSVisualEffectMaterialFullScreenUI blur!
                    float px = (win_w - sv.pill_w) * 0.5f;
                    CGMutablePathRef mp = CGPathCreateMutable();
                    float mr = std::min(sv.br, std::min(sv.split_main_w, sv.pill_h) * 0.5f);
                    float mtl = (sv.tl <= 0.5f) ? 0.0f : mr;
                    float mtr = (sv.tr <= 0.5f) ? 0.0f : mr;
                    add_xformed_pill(mp, px + sv.split_main_x, sy, sv.split_main_w, sv.pill_h, mtl, mtr, mr, mr);
                    if (sv.split_music_bubble) {
                        float br_c = sv.pill_h * 0.5f;
                        add_xformed_pill(mp, px + sv.split_music_x, sy, sv.split_bubble_d, sv.pill_h, br_c, br_c, br_c, br_c);
                    }
                    if (sv.hw_pill_visible && sv.hw_pill_w >= 32.0f) {
                        float hr = std::min(sv.br, std::min(sv.hw_pill_w, sv.pill_h) * 0.5f);
                        float htl = (sv.tl <= 0.5f) ? 0.0f : hr;
                        float htr = (sv.tr <= 0.5f) ? 0.0f : hr;
                        add_xformed_pill(mp, px + sv.hw_pill_x, sy, sv.hw_pill_w, sv.pill_h, htl, htr, hr, hr);
                    }
                    if (sv.spot_btn_visible) {
                        float sbr = sv.pill_h * 0.5f;
                        add_xformed_pill(mp, px + sv.spot_btn_x, sy, sv.spot_btn_d, sv.pill_h, sbr, sbr, sbr, sbr);
                    }
                    glass_view_.hidden = NO;
                    glass_view_.appearance = [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark];
                    glass_view_.material = NSVisualEffectMaterialFullScreenUI;
                    glass_view_.alphaValue = wa;
                    glass_view_.frame = CGRectMake(0.0, 0.0, win_w, win_h);
                    glass_mask_.frame = CGRectMake(0.0, 0.0, win_w, win_h);
                    glass_mask_.path = mp;
                    CGPathRelease(mp);
                    glass_view_.layer.mask = glass_mask_;
                    glass_view_.layer.cornerRadius = 0.0;
                    last_glass_light_ = -1;
                } else if (sv.mode == IslandMode::QuickMenu && wa > 0.01f) {
                    float px = (win_w - sv.pill_w) * 0.5f;
                    CGMutablePathRef mp = CGPathCreateMutable();
                    float top_x = px + (sv.pill_w - 86.0f) * 0.5f;
                    float top_r = (sv.top_off <= 0.5f) ? 0.0f : 13.0f;
                    add_xformed_pill(mp, top_x, sy, 86.0f, 26.0f, top_r, top_r, 13.0f, 13.0f);
                    add_xformed_pill(mp, px, sy + 36.0f, sv.pill_w, sv.pill_h - 36.0f, 20.0f, 20.0f, 20.0f, 20.0f);
                    glass_view_.hidden = NO;
                    glass_view_.appearance = [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark];
                    glass_view_.material = NSVisualEffectMaterialHUDWindow;
                    glass_view_.alphaValue = wa;
                    glass_view_.frame = CGRectMake(0.0, 0.0, win_w, win_h);
                    glass_mask_.frame = CGRectMake(0.0, 0.0, win_w, win_h);
                    glass_mask_.path = mp;
                    CGPathRelease(mp);
                    glass_view_.layer.mask = glass_mask_;
                    glass_view_.layer.cornerRadius = 0.0;
                    last_glass_light_ = -1;
                } else {
                    glass_view_.hidden = YES;
                }
            }
            overlay_layer_.hidden = (wa <= 0.005f);
            overlay_layer_.opacity = wa;
            overlay_layer_.frame = CGRectMake(0, 0, win_w, win_h);
            bool size_mismatch = (std::fabs(overlay_surf_.pt_w - win_w) > 0.5f ||
                                  std::fabs(overlay_surf_.pt_h - win_h) > 0.5f);
            if (!overlay_layer_.hidden && (overlay_dirty_ || !overlay_layer_.contents || size_mismatch)) {
                CGImageRef img = render_surface(overlay_surf_, win_w, win_h, scale, 0.0f, 0.0f, [&](Canvas& c) {
                    ctrl_->render(c, win_w, win_h);
                });
                if (img) {
                    overlay_layer_.contents = (__bridge_transfer id)img;
                    overlay_layer_.contentsScale = scale;
                }
                overlay_dirty_ = false;
            }
            [CATransaction commit];
            return;
        }

        const float wa = std::max(0.0f, std::min(1.0f, sv.window_alpha));
        overlay_layer_.hidden = YES;
        shadow_layer_.hidden = (wa <= 0.005f);
        if (glass_view_) {
            glass_view_.hidden = (wa <= 0.005f);
            glass_view_.alphaValue = wa;
        }
        shell_layer_.hidden = (wa <= 0.005f);
        shadow_layer_.opacity = wa;
        glow_layer_.opacity = wa;
        shell_layer_.opacity = wa;

        auto snap_px = [&](float v) -> CGFloat {
            return std::round(static_cast<double>(v) * scale) / scale;
        };
        const bool resizing_w = (std::fabs(sv.pill_w - sv.target_w) > 0.25f);
        CGFloat base_spw = resizing_w ? (std::round(static_cast<double>(sv.pill_w) * scale * 0.5) * 2.0 / scale)
                                      : snap_px(sv.pill_w);
        CGFloat base_sph = snap_px(sv.pill_h);
        float raw_py = sv.shadow_pad * 0.25f;
        if (raw_py + sv.pill_h > win_h - 2.0f) raw_py = std::max(0.0f, win_h - sv.pill_h - 2.0f);

        const float bx = sv.window_scale_x;
        const float by = sv.window_scale_y;
        const float r_sc = std::min(bx, by);
        const bool has_bubble_scale = (std::fabs(bx - 1.0f) > 0.001f || std::fabs(by - 1.0f) > 0.001f);
        CGFloat spw = std::max<CGFloat>(2.0, snap_px(static_cast<float>(base_spw) * bx));
        CGFloat sph = std::max<CGFloat>(2.0, snap_px(static_cast<float>(base_sph) * by));
        CGFloat px = snap_px((win_w - static_cast<float>(spw)) * 0.5f);
        CGFloat py = snap_px(raw_py + (static_cast<float>(base_sph) - static_cast<float>(sph)) * 0.5f + sv.window_y_nudge);
        CGRect pill_fr = CGRectMake(px, py, spw, sph);
        const float s_tl = sv.tl * r_sc;
        const float s_tr = sv.tr * r_sc;
        const float s_br = sv.br * r_sc;
        const float s_bl = sv.bl * r_sc;
        view_.targetPillRect = NSMakeRect((win_w - sv.target_w) * 0.5f, raw_py, sv.target_w, sv.target_h);

        float sh_t = std::max(0.32f, std::min(1.0f, (sv.pill_h - 20.0f) / 60.0f));
        shadow_layer_.hidden = (wa <= 0.005f);
        shadow_layer_.frame = pill_fr;
        if (std::fabs(last_sh_w_ - static_cast<float>(spw)) > 0.05f ||
            std::fabs(last_sh_h_ - static_cast<float>(sph)) > 0.05f ||
            std::fabs(last_sh_tl_ - s_tl) > 0.05f ||
            std::fabs(last_sh_br_ - s_br) > 0.05f) {
            CGPathRef sp = create_local_rounded_rect_path(
                CGRectMake(0, 0, spw, sph), s_tl, s_tr, s_br, s_bl);
            shadow_layer_.shadowPath = sp;
            CGPathRelease(sp);
            last_sh_w_ = static_cast<float>(spw);
            last_sh_h_ = static_cast<float>(sph);
            last_sh_tl_ = s_tl;
            last_sh_br_ = s_br;
        }
        shadow_layer_.shadowOpacity = sv.shadow_opacity * sh_t;
        shadow_layer_.shadowRadius = 10.0 * sh_t;
        shadow_layer_.shadowOffset = CGSizeMake(0.0, 4.0 * sh_t);

        if (sv.glow_a > 0.01f && wa > 0.01f) {
            glow_layer_.hidden = NO;
            glow_layer_.frame = CGRectMake(px - 2.0, py - 1.5, spw + 4.0, sph + 3.5);
            CGFloat gr = std::min(static_cast<CGFloat>(s_br + 2.0f),
                                  std::min(glow_layer_.frame.size.width, glow_layer_.frame.size.height) * 0.5);
            glow_layer_.cornerRadius = gr;
            if (s_tl <= 0.5f && s_tr <= 0.5f) {
                glow_layer_.maskedCorners = (kCALayerMinXMaxYCorner | kCALayerMaxXMaxYCorner);
            } else {
                glow_layer_.maskedCorners =
                    (kCALayerMinXMinYCorner | kCALayerMaxXMinYCorner |
                     kCALayerMinXMaxYCorner | kCALayerMaxXMaxYCorner);
            }
            CGColorRef gc_bg = make_cg_color(sv.glow_col.with_alpha(sv.glow_a * 0.22f));
            CGColorRef gc_sh = make_cg_color(sv.glow_col);
            glow_layer_.backgroundColor = gc_bg;
            glow_layer_.shadowColor = gc_sh;
            glow_layer_.shadowOpacity = std::min(0.85f, sv.glow_a * 0.65f);
            glow_layer_.shadowRadius = 7.0;
            glow_layer_.shadowOffset = CGSizeZero;
            CGColorRelease(gc_bg);
            CGColorRelease(gc_sh);
        } else {
            glow_layer_.hidden = YES;
        }

        auto pack_rgba32 = [](const Color& c) -> uint32_t {
            auto q = [](float v) -> uint32_t {
                int iv = static_cast<int>(std::max(0.0f, std::min(1.0f, v)) * 255.0f + 0.5f);
                return static_cast<uint32_t>(std::max(0, std::min(255, iv)));
            };
            return (q(c.r) << 24) | (q(c.g) << 16) | (q(c.b) << 8) | q(c.a);
        };
        uint32_t top_rgba = pack_rgba32(sv.shell_top);
        uint32_t bot_rgba = pack_rgba32(sv.shell_bot);
        if (top_rgba != last_shell_top_rgba_ || bot_rgba != last_shell_bot_rgba_) {
            CGColorRef g0 = make_cg_color(sv.shell_top);
            CGColorRef g1 = make_cg_color(sv.shell_bot);
            grad_layer_.colors = @[(__bridge id)g0, (__bridge id)g1];
            CGColorRelease(g0);
            CGColorRelease(g1);
            last_shell_top_rgba_ = top_rgba;
            last_shell_bot_rgba_ = bot_rgba;
        }
        shell_layer_.frame = pill_fr;
        grad_layer_.frame = CGRectMake(0, 0, spw, sph);
        sheen_layer_.frame = CGRectMake(0, 0, spw, std::max(10.0, static_cast<double>(sph) * 0.46));
        int want_light = (sv.shell_top.r > 0.55f) ? 1 : 0;
        int want_mat = want_light ? 2 : (sv.mode == IslandMode::Idle ? 1 : 0);
        if (want_mat != last_glass_light_) {
            last_glass_light_ = want_mat;
            if (glass_view_) {
                glass_view_.appearance = [NSAppearance appearanceNamed:(want_light ? NSAppearanceNameVibrantLight : NSAppearanceNameVibrantDark)];
                glass_view_.material = want_light
                                           ? NSVisualEffectMaterialPopover
                                           : (want_mat == 1 ? NSVisualEffectMaterialFullScreenUI : NSVisualEffectMaterialHUDWindow);
            }
            CGColorRef s0 = make_cg_color(Color::rgba(255, 255, 255, want_light ? 0.24f : 0.10f));
            CGColorRef s1 = make_cg_color(Color::rgba(255, 255, 255, 0.0f));
            sheen_layer_.colors = @[(__bridge id)s0, (__bridge id)s1];
            CGColorRelease(s0);
            CGColorRelease(s1);
        }
        if (glass_view_) {
            glass_view_.frame = pill_fr;
        }
        Color rim_col = Color::lerp(sv.border_col, Color::rgba(255, 255, 255, want_light ? 0.85f : 0.56f), 0.38f);
        uint32_t border_rgba = pack_rgba32(rim_col);
        bool sym = (std::fabs(s_tl - s_br) < 0.5f);
        if (sym) {
            shell_layer_.mask = nil;
            shell_layer_.cornerRadius = s_br;
            if (@available(macOS 10.15, *)) {
                shell_layer_.cornerCurve = kCACornerCurveContinuous;
            }
            shell_layer_.maskedCorners =
                (kCALayerMinXMinYCorner | kCALayerMaxXMinYCorner |
                 kCALayerMinXMaxYCorner | kCALayerMaxXMaxYCorner);
            if (glass_view_) {
                glass_view_.layer.mask = nil;
                glass_view_.layer.cornerRadius = s_br;
                if (@available(macOS 10.15, *)) {
                    glass_view_.layer.cornerCurve = kCACornerCurveContinuous;
                }
                glass_view_.layer.maskedCorners = shell_layer_.maskedCorners;
            }
            if (border_rgba != last_border_rgba_ || border_shape_.hidden == NO) {
                CGColorRef bc = make_cg_color(rim_col);
                shell_layer_.borderColor = bc;
                CGColorRelease(bc);
                last_border_rgba_ = border_rgba;
            }
            shell_layer_.borderWidth = 1.15;
            border_shape_.hidden = YES;
        } else {
            CGPathRef mp = create_local_rounded_rect_path(
                CGRectMake(0, 0, spw, sph), s_tl, s_tr, s_br, s_bl);
            shell_mask_.frame = CGRectMake(0, 0, spw, sph);
            shell_mask_.path = mp;
            if (glass_view_) {
                CGMutablePathRef gmp = CGPathCreateMutable();
                add_flipped_rounded_rect(gmp, sph, 0, 0, spw, sph, s_tl, s_tr, s_br, s_bl);
                glass_mask_.frame = CGRectMake(0, 0, spw, sph);
                glass_mask_.path = gmp;
                CGPathRelease(gmp);
                glass_view_.layer.mask = glass_mask_;
                glass_view_.layer.cornerRadius = 0.0;
            }
            CGPathRelease(mp);
            shell_layer_.mask = shell_mask_;
            shell_layer_.cornerRadius = 0.0;
            shell_layer_.borderWidth = 0.0;

            CGRect ir = CGRectInset(CGRectMake(0, 0, spw, sph), 0.5, 0.5);
            CGPathRef bp = create_local_rounded_rect_path(
                ir,
                std::max(0.0f, s_tl - 0.5f),
                std::max(0.0f, s_tr - 0.5f),
                std::max(0.5f, s_br - 0.5f),
                std::max(0.5f, s_bl - 0.5f));
            border_shape_.frame = CGRectMake(0, 0, spw, sph);
            border_shape_.path = bp;
            CGPathRelease(bp);
            if (border_rgba != last_border_rgba_ || border_shape_.hidden == YES) {
                CGColorRef bc = make_cg_color(rim_col);
                border_shape_.strokeColor = bc;
                CGColorRelease(bc);
                last_border_rgba_ = border_rgba;
            }
            border_shape_.hidden = NO;
        }

        // Expanded sublayer
        float tw = sv.expanded_w;
        float th = sv.expanded_h;
        if (sv.mode == IslandMode::Expanded && win_w >= tw - 0.5f && win_h >= th - 0.5f) {
            bool exp_size_changed = (std::fabs(expanded_surf_.pt_w - tw) > 0.5f ||
                                     std::fabs(expanded_surf_.pt_h - th) > 0.5f);
            if (expanded_dirty_ || !content_layer_.contents || exp_size_changed) {
                float off_x = (win_w - tw) * 0.5f;
                float off_y = sv.shadow_pad * 0.25f;
                if (off_y + th > win_h - 2.0f) off_y = std::max(0.0f, win_h - th - 2.0f);
                CGImageRef img = render_surface(expanded_surf_, tw, th, scale, off_x, off_y, [&](Canvas& c) {
                    ctrl_->render_expanded_content(c, win_w, win_h);
                });
                if (img) {
                    content_layer_.contents = (__bridge_transfer id)img;
                    content_layer_.contentsScale = scale;
                }
                expanded_dirty_ = false;
            }
        }
        content_layer_.transform = CATransform3DIdentity;
        if (has_bubble_scale) {
            content_layer_.frame = CGRectMake((static_cast<float>(spw) - tw) * 0.5f,
                                              (static_cast<float>(sph) - th) * 0.5f, tw, th);
            content_layer_.transform = CATransform3DMakeScale(bx, by, 1.0);
        } else if (sv.slide_from_top) {
            content_layer_.frame = CGRectMake(snap_px((static_cast<float>(spw) - tw) * 0.5f),
                                              snap_px(static_cast<float>(sph) - th), tw, th);
        } else {
            float zoom = (sv.mode == IslandMode::Expanded && sv.content_fade < 0.999f)
                             ? (0.94f + 0.06f * sv.content_fade)
                             : 1.0f;
            CGFloat dw = snap_px(tw * zoom);
            CGFloat dh = snap_px(th * zoom);
            content_layer_.frame = CGRectMake(snap_px(static_cast<float>(spw - dw) * 0.5f), 0.0, dw, dh);
        }
        float c_op = (sv.mode == IslandMode::DropTarget || sv.mode == IslandMode::MailAlert ||
                      sv.mode == IslandMode::UpdateAlert || sv.mode == IslandMode::Spotlight)
                         ? 0.0f : sv.content_fade;
        content_layer_.opacity = c_op;
        content_layer_.hidden = (c_op <= 0.005f || !content_layer_.contents);

        // Idle eye / mini-timer sublayer
        float iw = sv.idle_w;
        float ih = sv.idle_h;
        if (sv.mode == IslandMode::Idle && win_w >= iw - 0.5f && win_h >= ih - 0.5f) {
            bool idle_size_changed = (std::fabs(idle_surf_.pt_w - iw) > 0.5f ||
                                      std::fabs(idle_surf_.pt_h - ih) > 0.5f);
            if (idle_dirty_ || !eye_layer_.contents || idle_size_changed) {
                float off_x = (win_w - iw) * 0.5f;
                float off_y = sv.shadow_pad * 0.25f;
                if (off_y + ih > win_h - 2.0f) off_y = std::max(0.0f, win_h - ih - 2.0f);
                CGImageRef img = render_surface(idle_surf_, iw, ih, scale, off_x, off_y, [&](Canvas& c) {
                    ctrl_->render_idle_content(c, win_w, win_h);
                });
                if (img) {
                    eye_layer_.contents = (__bridge_transfer id)img;
                    eye_layer_.contentsScale = scale;
                }
                idle_dirty_ = false;
            }
        }
        eye_layer_.transform = CATransform3DIdentity;
        if (has_bubble_scale) {
            eye_layer_.frame = CGRectMake((static_cast<float>(spw) - iw) * 0.5f,
                                          (static_cast<float>(sph) - ih) * 0.5f, iw, ih);
            eye_layer_.transform = CATransform3DMakeScale(bx, by, 1.0);
        } else {
            eye_layer_.frame = CGRectMake(snap_px((static_cast<float>(spw) - iw) * 0.5f), 0.0, iw, ih);
        }
        eye_layer_.opacity = sv.eye_fade;
        eye_layer_.hidden = (sv.eye_fade <= 0.005f || !eye_layer_.contents);

        // Drop target / mail alert / update alert / expanded spotlight sublayer
        float dw = sv.target_w;
        float dh = sv.target_h;
        bool is_transient = (sv.mode == IslandMode::DropTarget || sv.mode == IslandMode::MailAlert ||
                             sv.mode == IslandMode::UpdateAlert || sv.mode == IslandMode::Spotlight);
        if (is_transient && win_w >= dw - 0.5f && win_h >= dh - 0.5f) {
            bool drop_size_changed = (std::fabs(drop_surf_.pt_w - dw) > 0.5f ||
                                      std::fabs(drop_surf_.pt_h - dh) > 0.5f);
            if (drop_dirty_ || !drop_layer_.contents || drop_size_changed ||
                sv.mode == IslandMode::MailAlert || sv.mode == IslandMode::UpdateAlert) {
                float off_x = (win_w - dw) * 0.5f;
                float off_y = sv.shadow_pad * 0.25f;
                if (off_y + dh > win_h - 2.0f) off_y = std::max(0.0f, win_h - dh - 2.0f);
                CGImageRef img = render_surface(drop_surf_, dw, dh, scale, off_x, off_y, [&](Canvas& c) {
                    ctrl_->render_drop_content(c, win_w, win_h);
                });
                if (img) {
                    drop_layer_.contents = (__bridge_transfer id)img;
                    drop_layer_.contentsScale = scale;
                }
                drop_dirty_ = false;
            }
        }
        drop_layer_.transform = CATransform3DIdentity;
        if (has_bubble_scale) {
            drop_layer_.frame = CGRectMake((static_cast<float>(spw) - dw) * 0.5f,
                                           (static_cast<float>(sph) - dh) * 0.5f, dw, dh);
            drop_layer_.transform = CATransform3DMakeScale(bx, by, 1.0);
        } else {
            drop_layer_.frame = CGRectMake((static_cast<float>(spw) - dw) * 0.5f, 0.0, dw, dh);
        }
        float d_op = is_transient ? sv.content_fade : 0.0f;
        drop_layer_.opacity = d_op;
        drop_layer_.hidden = (d_op <= 0.005f || !drop_layer_.contents);

        [CATransaction commit];
    }
    static OSStatus hotkey_callback(EventHandlerCallRef, EventRef event, void* user_data) {
        MacPlatform* self = static_cast<MacPlatform*>(user_data);
        EventHotKeyID hkid {};
        if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                              sizeof(hkid), nullptr, &hkid) == noErr) {
            if (self && self->ctrl_ && !self->ctrl_->is_recording_hotkey()) {
                HotkeyId id = static_cast<HotkeyId>(hkid.id);
                dispatch_async(dispatch_get_main_queue(), ^{
                    self->ctrl_->on_hotkey(id);
                });
            }
        }
        return noErr;
    }

    void run_http(
        const std::string& method,
        const std::string& url_str,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(HttpResponse)> cb) {
        NSURL* url = [NSURL URLWithString:[NSString stringWithUTF8String:url_str.c_str()]];
        if (!url) {
            HttpResponse r;
            r.error = "Invalid URL";
            cb(std::move(r));
            return;
        }
        NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:url
                                                           cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                       timeoutInterval:45.0];
        req.HTTPMethod = [NSString stringWithUTF8String:method.c_str()];
        for (const auto& kv : headers) {
            [req setValue:[NSString stringWithUTF8String:kv.second.c_str()]
                forHTTPHeaderField:[NSString stringWithUTF8String:kv.first.c_str()]];
        }
        if (!body.empty()) {
            req.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];
        }
        NSURLSessionDataTask* task = [[NSURLSession sharedSession]
            dataTaskWithRequest:req
              completionHandler:^(NSData* data, NSURLResponse* resp, NSError* err) {
            HttpResponse out;
            if (err) {
                out.error = err.localizedDescription ? err.localizedDescription.UTF8String : "Network error";
            }
            if ([resp isKindOfClass:[NSHTTPURLResponse class]]) {
                out.status = static_cast<int>([(NSHTTPURLResponse*)resp statusCode]);
            }
            if (data && data.length > 0) {
                out.body.assign(static_cast<const char*>(data.bytes), data.length);
            }
            cb(std::move(out));
        }];
        [task resume];
    }

    AppController* ctrl_ = nullptr;
    PikoPanel* panel_ = nil;
    PikoView* view_ = nil;
    id display_link_ = nil;
    NSTimer* anim_timer_ = nil;
    CFTimeInterval last_tick_time_ = 0.0;
    CALayer* shadow_layer_ = nil;
    CALayer* glow_layer_ = nil;
    NSVisualEffectView* glass_view_ = nil;
    CAShapeLayer* glass_mask_ = nil;
    CALayer* shell_layer_ = nil;
    CAShapeLayer* shell_mask_ = nil;
    CAGradientLayer* grad_layer_ = nil;
    CAGradientLayer* sheen_layer_ = nil;
    CALayer* eye_layer_ = nil;
    CALayer* content_layer_ = nil;
    CALayer* drop_layer_ = nil;
    CAShapeLayer* border_shape_ = nil;
    CALayer* overlay_layer_ = nil;
    OffscreenSurface expanded_surf_;
    OffscreenSurface idle_surf_;
    OffscreenSurface drop_surf_;
    OffscreenSurface overlay_surf_;
    bool expanded_dirty_ = true;
    bool idle_dirty_ = true;
    bool drop_dirty_ = true;
    bool overlay_dirty_ = true;
    bool present_scheduled_ = false;
    bool present_needs_commit_ = false;
    bool in_display_link_ = false;
    uint32_t last_shell_top_rgba_ = 0;
    uint32_t last_shell_bot_rgba_ = 0;
    uint32_t last_border_rgba_ = 0;
    int last_glass_light_ = -1;
    float last_sh_w_ = 0.0f;
    float last_sh_h_ = 0.0f;
    float last_sh_tl_ = 0.0f;
    float last_sh_br_ = 0.0f;
    std::string cfg_dir_;
    std::string home_dir_;
    std::string exe_path_;
    std::mutex media_mu_;
    std::string last_player_;
    std::string last_bundle_id_;
    MediaInfo dnc_media_;
    std::string dnc_bid_;
    double dnc_ts_ = 0.0;
    double last_mr_elapsed_ = 0.0;
    double last_mr_duration_ = 0.0;
    std::atomic<bool> mr_working_{false};
    std::atomic<int> mr_fail_count_{0};
    std::atomic<double> mr_next_probe_ts_{0.0};
    dispatch_queue_t mr_queue_ = nil;
    EventHandlerRef event_handler_ref_ = nullptr;
    std::vector<EventHotKeyRef> hotkey_refs_;
    bool hotkey_ok_[kHotkeyCount + 1] = {};
    std::atomic<bool> media_query_inflight_{false};
    std::atomic<bool> picking_file_{false};
    std::atomic<bool> online_{true};
    nw_path_monitor_t path_monitor_ = nil;
    dispatch_queue_t net_queue_ = nil;
    uint64_t prev_cpu_total_ = 0;
    uint64_t prev_cpu_busy_ = 0;
    bool has_prev_cpu_ = false;
    int last_cpu_pct_ = 0;
    NSSound* active_sound_ = nil;
};

} // namespace piko

@implementation PikoView

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
    (void)event;
    return YES;
}

- (NSRect)effectiveHitRect {
    NSRect r = self.activePillRect;
    if (r.size.height <= 10.0) {
        return NSMakeRect(r.origin.x - 4.0, 0.0, r.size.width + 8.0, NSMaxY(r) + 4.0);
    }
    if (r.size.height <= 46.0) {
        return NSMakeRect(r.origin.x - 2.0, 0.0, r.size.width + 4.0, NSMaxY(r) + 1.0);
    }
    return NSInsetRect(r, -4.0, -4.0);
}

- (NSRect)effectiveExitRect {
    NSRect r = self.activePillRect;
    if (r.size.height <= 46.0 && self.targetPillRect.size.height <= 46.0) {
        return [self effectiveHitRect];
    }
    NSRect exitR = r;
    if (self.targetPillRect.size.height > 46.0) {
        exitR = NSUnionRect(exitR, self.targetPillRect);
    }
    exitR = NSInsetRect(exitR, -14.0, -14.0);
    if (exitR.origin.y < 0.0) {
        CGFloat dy = -exitR.origin.y;
        exitR.origin.y = 0.0;
        exitR.size.height = std::max<CGFloat>(1.0, exitR.size.height - dy);
    }
    return exitR;
}

- (NSPoint)liveLocalMousePoint {
    if (!self.window) return NSMakePoint(-10000.0, -10000.0);
    NSPoint sp = [NSEvent mouseLocation];
    NSRect pf = self.window.frame;
    return NSMakePoint(sp.x - pf.origin.x, pf.size.height - (sp.y - pf.origin.y));
}

- (NSView*)hitTest:(NSPoint)point {
    NSPoint local = [self convertPoint:point fromView:self.superview];
    if (NSPointInRect(local, [self effectiveHitRect])) {
        return self;
    }
    return nil;
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (self.tracking) {
        [self removeTrackingArea:self.tracking];
    }
    NSTrackingAreaOptions opts = NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                 NSTrackingActiveAlways | NSTrackingInVisibleRect;
    self.tracking = [[NSTrackingArea alloc] initWithRect:self.bounds options:opts owner:self userInfo:nil];
    [self addTrackingArea:self.tracking];
}

- (BOOL)wantsUpdateLayer {
    return YES;
}

- (void)updateLayer {
    if (self.platform) self.platform->present_if_needed();
}

- (void)onDisplayLink:(id)sender {
    (void)sender;
    if (self.platform) self.platform->on_display_link_tick();
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
}

- (piko::Point)localPointFromEvent:(NSEvent*)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    return piko::Point{static_cast<float>(p.x), static_cast<float>(p.y)};
}

- (void)mouseEntered:(NSEvent*)event {
    self.globalLeftNotified = NO;
    if (self.controller) self.controller->on_mouse_move([self localPointFromEvent:event]);
}

- (void)mouseMoved:(NSEvent*)event {
    if (!self.controller) return;
    piko::Point lp = [self localPointFromEvent:event];
    if (self.mouseDownInside) {
        self.globalLeftNotified = NO;
        self.controller->on_mouse_move(lp);
        return;
    }
    NSRect exitRect = [self effectiveExitRect];
    if (!NSPointInRect(NSMakePoint(lp.x, lp.y), exitRect)) {
        if (!self.globalLeftNotified) {
            self.globalLeftNotified = YES;
            self.controller->on_mouse_leave();
        }
        if (self.window && !self.mouseDownInside) {
            self.window.ignoresMouseEvents = YES;
        }
    } else {
        self.globalLeftNotified = NO;
        self.controller->on_mouse_move(lp);
    }
}

- (void)mouseDragged:(NSEvent*)event {
    if (self.controller) {
        self.globalLeftNotified = NO;
        self.controller->on_mouse_move([self localPointFromEvent:event]);
    }
}

- (void)mouseExited:(NSEvent*)event {
    (void)event;
    if (self.mouseDownInside) return;
    if (NSPointInRect([self liveLocalMousePoint], [self effectiveExitRect])) return;
    if (!self.globalLeftNotified) {
        self.globalLeftNotified = YES;
        if (self.controller) self.controller->on_mouse_leave();
    }
    if (!self.mouseDownInside && self.platform) {
        self.platform->update_mouse_passthrough(false);
    }
}

- (void)mouseDown:(NSEvent*)event {
    self.mouseDownInside = YES;
    if (self.controller) self.controller->on_mouse_down([self localPointFromEvent:event]);
}

- (void)mouseUp:(NSEvent*)event {
    self.mouseDownInside = NO;
    if (self.controller) {
        NSPoint sp = [NSEvent mouseLocation];
        self.controller->on_mouse_up([self localPointFromEvent:event],
                                     piko::Point{static_cast<float>(sp.x), static_cast<float>(sp.y)});
    }
    if (self.platform) self.platform->update_mouse_passthrough(false);
}

- (void)rightMouseDown:(NSEvent*)event {
    if (self.controller) self.controller->on_right_click([self localPointFromEvent:event]);
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    NSPasteboard* pb = [sender draggingPasteboard];
    NSArray<NSURL*>* urls = [pb readObjectsForClasses:@[[NSURL class]]
                                              options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
    if (urls && urls.count > 0) {
        if (self.controller) {
            self.controller->on_file_drag_enter(static_cast<int>(urls.count));
        }
        return NSDragOperationCopy;
    }
    return NSDragOperationNone;
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    (void)sender;
    return NSDragOperationCopy;
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    if (self.controller) self.controller->on_file_drag_leave();
}

- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    return YES;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    NSPasteboard* pb = [sender draggingPasteboard];
    NSArray<NSURL*>* urls = [pb readObjectsForClasses:@[[NSURL class]]
                                              options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
    if (!urls || urls.count == 0 || !self.controller) return NO;
    std::vector<std::string> paths;
    for (NSURL* u in urls) {
        if (u.fileURL && u.path) paths.push_back(u.path.UTF8String);
    }
    if (!paths.empty()) {
        self.controller->on_files_dropped(paths);
        return YES;
    }
    return NO;
}

- (void)draggingEnded:(id<NSDraggingInfo>)sender {
    (void)sender;
    if (self.controller) self.controller->on_file_drag_leave();
}

- (void)scrollWheel:(NSEvent*)event {
    if (!self.controller) return;
    double d = event.hasPreciseScrollingDeltas ? event.scrollingDeltaY : (event.scrollingDeltaY * 14.0);
    self.controller->on_scroll(static_cast<float>(d));
}

- (void)keyDown:(NSEvent*)event {
    if (!self.controller) return;
    unsigned short kc = event.keyCode;
    if (self.controller->is_recording_hotkey()) {
        if (kc == 53) { self.controller->on_key_special(3, false); return; }
        uint32_t mods = 0;
        if (event.modifierFlags & NSEventModifierFlagControl) mods |= piko::kModCtrl;
        if (event.modifierFlags & NSEventModifierFlagOption) mods |= piko::kModAlt;
        if (event.modifierFlags & NSEventModifierFlagShift) mods |= piko::kModShift;
        if (event.modifierFlags & NSEventModifierFlagCommand) mods |= piko::kModSuper;
        uint32_t key_code = 0;
        if (kc == 49) key_code = 0x20;
        else if (kc == 122) key_code = 0x70;
        else if (kc == 120) key_code = 0x71;
        else if (kc == 99) key_code = 0x72;
        else if (kc == 118) key_code = 0x73;
        else if (kc == 96) key_code = 0x74;
        else if (kc == 97) key_code = 0x75;
        else if (kc == 98) key_code = 0x76;
        else if (kc == 100) key_code = 0x77;
        else if (kc == 101) key_code = 0x78;
        else if (kc == 109) key_code = 0x79;
        else if (kc == 103) key_code = 0x7A;
        else if (kc == 111) key_code = 0x7B;
        else {
            NSString* raw = event.charactersIgnoringModifiers;
            if (raw && raw.length > 0) {
                unichar ch = [raw characterAtIndex:0];
                if (ch >= 'a' && ch <= 'z') key_code = static_cast<uint32_t>(ch - 'a' + 'A');
                else if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) key_code = static_cast<uint32_t>(ch);
            }
        }
        if (key_code != 0) {
            self.controller->on_hotkey_record_key(mods, key_code);
        }
        return;
    }
    BOOL cmd = (event.modifierFlags & NSEventModifierFlagCommand) != 0;
    BOOL ctrl = (event.modifierFlags & NSEventModifierFlagControl) != 0;
    if (kc == 51) { self.controller->on_key_special(1, cmd || ctrl); return; } // Backspace
    if (kc == 36 || kc == 76) { self.controller->on_key_special(2, cmd || ctrl); return; } // Enter
    if (kc == 53) { self.controller->on_key_special(3, cmd || ctrl); return; } // Escape
    if (kc == 48) { self.controller->on_key_special(4, cmd || ctrl); return; } // Tab
    if (kc == 126) { self.controller->on_key_special(7, cmd || ctrl); return; } // Up Arrow
    if (kc == 125) { self.controller->on_key_special(8, cmd || ctrl); return; } // Down Arrow
    if (kc == 116) { self.controller->on_key_special(9, cmd || ctrl); return; } // PageUp
    if (kc == 121) { self.controller->on_key_special(10, cmd || ctrl); return; } // PageDown
    NSString* chars = event.charactersIgnoringModifiers;
    if (cmd && chars && [chars.lowercaseString isEqualToString:@"v"]) {
        self.controller->on_key_special(5, true);
        return;
    }
    if (cmd && chars && [chars.lowercaseString isEqualToString:@"a"]) {
        self.controller->on_key_special(6, true);
        return;
    }
    if (!cmd && !ctrl && event.characters && event.characters.length > 0) {
        unichar ch = [event.characters characterAtIndex:0];
        if (ch >= 0x20 && ch != 0x7F) {
            self.controller->on_key_char(event.characters.UTF8String);
        }
    }
}

@end

@interface PikoAppDelegate : NSObject <NSApplicationDelegate, UNUserNotificationCenterDelegate>
@property(nonatomic, strong) NSStatusItem* statusItem;
@property(nonatomic, strong) PikoPanel* panel;
@property(nonatomic, strong) PikoView* view;
@property(nonatomic, strong) id globalClickMonitor;
@property(nonatomic, strong) id globalMoveMonitor;
@property(nonatomic, strong) id localMoveMonitor;
@property(nonatomic, strong) NSTimer* secondTimer;
@end

@implementation PikoAppDelegate {
    std::unique_ptr<piko::MacPlatform> _platform;
    std::unique_ptr<piko::AppController> _ctrl;
    std::unique_ptr<piko::IpcServer> _ipc;
    dispatch_source_t _sigtermSource;
    dispatch_source_t _sigintSource;
    CFTimeInterval _lastCursorTime;
    BOOL _cursorWasNear;
}

- (NSImage*)makeMenuBarIcon {
    NSImage* img = [NSImage imageWithSize:NSMakeSize(18, 18) flipped:NO drawingHandler:^BOOL(NSRect) {
        [[NSColor blackColor] setStroke];
        [[NSColor blackColor] setFill];
        NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(1.5, 4.0, 15.0, 10.0) xRadius:5.0 yRadius:5.0];
        pill.lineWidth = 1.6;
        [pill stroke];
        [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(5.8, 6.8, 2.2, 4.4) xRadius:1.1 yRadius:1.1] fill];
        [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(10.0, 6.8, 2.2, 4.4) xRadius:1.1 yRadius:1.1] fill];
        return YES;
    }];
    [img setTemplate:YES];
    return img;
}

- (void)setupStatusItem {
    self.statusItem = [[NSStatusBar systemStatusBar] statusItemWithLength:NSSquareStatusItemLength];
    self.statusItem.button.image = [self makeMenuBarIcon];
    self.statusItem.button.toolTip = @"Piko Island";

    NSMenu* menu = [[NSMenu alloc] init];
    [menu addItemWithTitle:@"Spotlight Search (Opt+Space)" action:@selector(onSpotlight:) keyEquivalent:@""];
    [menu addItemWithTitle:@"Toggle Island (Ctrl+Opt+Space)" action:@selector(onToggle:) keyEquivalent:@""];
    [menu addItemWithTitle:@"Settings..." action:@selector(onSettings:) keyEquivalent:@","];
    [menu addItemWithTitle:@"Hide / Show (Ctrl+Opt+I)" action:@selector(onHide:) keyEquivalent:@""];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItemWithTitle:@"Quit Piko Island" action:@selector(onQuit:) keyEquivalent:@"q"];
    for (NSMenuItem* item in menu.itemArray) {
        if (!item.isSeparatorItem) item.target = self;
    }
    self.statusItem.menu = menu;
}

- (void)setupMediaNotifications {
    NSDistributedNotificationCenter* dnc = [NSDistributedNotificationCenter defaultCenter];
    [dnc addObserverForName:@"com.spotify.client.PlaybackStateChanged"
                     object:nil
                      queue:[NSOperationQueue mainQueue]
                 usingBlock:^(NSNotification* note) {
        NSDictionary* u = note.userInfo;
        if (!u || !_ctrl || !_platform) return;
        piko::MediaInfo m;
        m.player = "Spotify";
        _platform->set_last_player("Spotify", "com.spotify.client");
        id st_obj = u[@"Player State"];
        NSString* state = [st_obj isKindOfClass:[NSString class]] ? (NSString*)st_obj : @"";
        m.playing = [state isEqualToString:@"Playing"];
        m.active = ![state isEqualToString:@"Stopped"] && state.length > 0;
        if ([u[@"Name"] isKindOfClass:[NSString class]]) m.title = [(NSString*)u[@"Name"] UTF8String];
        if ([u[@"Artist"] isKindOfClass:[NSString class]]) m.artist = [(NSString*)u[@"Artist"] UTF8String];
        if ([u[@"Artwork URL"] isKindOfClass:[NSString class]]) m.artwork_url = [(NSString*)u[@"Artwork URL"] UTF8String];
        if ([u[@"Duration"] isKindOfClass:[NSNumber class]]) {
            double raw_d = [(NSNumber*)u[@"Duration"] doubleValue];
            m.duration_sec = (raw_d > 600.0) ? (raw_d / 1000.0) : raw_d;
        }
        if ([u[@"Playback Position"] isKindOfClass:[NSNumber class]]) {
            m.elapsed_sec = std::max(0.0, [(NSNumber*)u[@"Playback Position"] doubleValue]);
        }
        _platform->record_dnc_media(m, "com.spotify.client");
        _ctrl->on_media_update(m);
    }];
    [dnc addObserverForName:@"com.apple.Music.playerInfo"
                     object:nil
                      queue:[NSOperationQueue mainQueue]
                 usingBlock:^(NSNotification* note) {
        NSDictionary* u = note.userInfo;
        if (!u || !_ctrl || !_platform) return;
        piko::MediaInfo m;
        m.player = "Music";
        _platform->set_last_player("Music", "com.apple.Music");
        id st_obj = u[@"Player State"];
        NSString* state = [st_obj isKindOfClass:[NSString class]] ? (NSString*)st_obj : @"";
        m.playing = [state isEqualToString:@"Playing"];
        m.active = ![state isEqualToString:@"Stopped"] && state.length > 0;
        if ([u[@"Name"] isKindOfClass:[NSString class]]) m.title = [(NSString*)u[@"Name"] UTF8String];
        if ([u[@"Artist"] isKindOfClass:[NSString class]]) m.artist = [(NSString*)u[@"Artist"] UTF8String];
        if ([u[@"Total Time"] isKindOfClass:[NSNumber class]]) {
            m.duration_sec = [(NSNumber*)u[@"Total Time"] doubleValue] / 1000.0;
        }
        if ([u[@"Playback Position"] isKindOfClass:[NSNumber class]]) {
            m.elapsed_sec = std::max(0.0, [(NSNumber*)u[@"Playback Position"] doubleValue]);
        }
        _platform->record_dnc_media(m, "com.apple.Music");
        _ctrl->on_media_update(m);
    }];
}

- (void)setupSignalHandlers {
    signal(SIGTERM, SIG_IGN);
    signal(SIGINT, SIG_IGN);
    _sigtermSource = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(_sigtermSource, ^{
        [NSApp terminate:nil];
    });
    dispatch_resume(_sigtermSource);

    _sigintSource = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGINT, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(_sigintSource, ^{
        [NSApp terminate:nil];
    });
    dispatch_resume(_sigintSource);
}

- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler {
    (void)center;
    (void)notification;
    completionHandler(UNNotificationPresentationOptionBanner |
                      UNNotificationPresentationOptionList |
                      UNNotificationPresentationOptionSound);
}

- (void)applicationDidFinishLaunching:(NSNotification*)note {
    (void)note;
    _platform = std::make_unique<piko::MacPlatform>();
    _ctrl = std::make_unique<piko::AppController>(_platform.get());
    if (NSBundle.mainBundle.bundleIdentifier.length > 0) {
        @try {
            UNUserNotificationCenter* nc = [UNUserNotificationCenter currentNotificationCenter];
            nc.delegate = self;
            [nc requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
                              completionHandler:^(BOOL, NSError* _Nullable) {}];
        } @catch (...) {
        }
    }

    self.panel = [[PikoPanel alloc] initWithContentRect:NSMakeRect(0, 0, 260, 80)
                                              styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    self.panel.opaque = NO;
    self.panel.backgroundColor = [NSColor clearColor];
    self.panel.hasShadow = NO;
    self.panel.level = NSMainMenuWindowLevel + 4;
    self.panel.collectionBehavior =
        NSWindowCollectionBehaviorCanJoinAllSpaces |
        NSWindowCollectionBehaviorFullScreenAuxiliary |
        NSWindowCollectionBehaviorStationary;
    self.panel.hidesOnDeactivate = NO;
    self.panel.ignoresMouseEvents = NO;

    self.view = [[PikoView alloc] initWithFrame:NSMakeRect(0, 0, 260, 80)];
    self.view.wantsLayer = YES;
    self.view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
    self.view.controller = _ctrl.get();
    self.view.platform = _platform.get();
    [self.view registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
    self.panel.contentView = self.view;

    _platform->attach_ui(_ctrl.get(), self.panel, self.view);
    _platform->register_hotkeys();
    _ctrl->init();

    [self setupStatusItem];
    [self setupMediaNotifications];
    [self setupSignalHandlers];

    std::string token = piko::generate_random_hex_token(16);
    int bound_port = 0;
    _ipc = std::make_unique<piko::IpcServer>();
    piko::AppController* ctrl_ptr = _ctrl.get();
    if (_ipc->start(
            token,
            47821,
            [ctrl_ptr]() {
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (ctrl_ptr) ctrl_ptr->toggle_expand();
                });
            },
            bound_port)) {
        piko::RuntimeInfo rt;
        rt.port = bound_port;
        rt.token = token;
        rt.pid = static_cast<int64_t>(getpid());
        piko::save_runtime_info(_platform->config_dir(), rt);
    }

    self.secondTimer = [NSTimer scheduledTimerWithTimeInterval:1.0
                                                       repeats:YES
                                                         block:^(NSTimer* _Nonnull) {
        if (_ctrl) _ctrl->on_second_tick();
        if (self.panel && self.panel.isVisible && self.view && (!_platform || !_platform->is_picking_file())) {
            if (_platform) _platform->update_mouse_passthrough(([NSEvent pressedMouseButtons] & 1) != 0);
            if (_ctrl && !self.view.mouseDownInside) {
                NSPoint sp = [NSEvent mouseLocation];
                NSRect pf = self.panel.frame;
                CGFloat lx = sp.x - pf.origin.x;
                CGFloat ly = pf.size.height - (sp.y - pf.origin.y);
                if (!NSPointInRect(NSMakePoint(lx, ly), [self.view effectiveExitRect])) {
                    _ctrl->on_mouse_leave();
                }
            }
        }
    }];
    [[NSRunLoop mainRunLoop] addTimer:self.secondTimer forMode:NSRunLoopCommonModes];

    self.globalClickMonitor = [NSEvent addGlobalMonitorForEventsMatchingMask:(NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown)
                                                                     handler:^(NSEvent* ev) {
        (void)ev;
        if (_platform && _platform->is_picking_file()) return;
        if (_ctrl) _ctrl->on_outside_click();
    }];

    self.localMoveMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged)
                                                                  handler:^NSEvent*(NSEvent* ev) {
        if (_platform) _platform->update_mouse_passthrough(ev.type == NSEventTypeLeftMouseDragged);
        return ev;
    }];

    self.globalMoveMonitor = [NSEvent addGlobalMonitorForEventsMatchingMask:(NSEventMaskMouseMoved | NSEventMaskLeftMouseDragged)
                                                                    handler:^(NSEvent* ev) {
        if (!_ctrl || !self.panel) return;
        bool is_drag = (ev.type == NSEventTypeLeftMouseDragged);
        if (_platform) _platform->update_mouse_passthrough(is_drag);

        NSPoint sp = [NSEvent mouseLocation];
        NSRect pf = self.panel.frame;
        if (self.panel.isVisible && self.view && !self.view.mouseDownInside) {
            CGFloat lx = sp.x - pf.origin.x;
            CGFloat ly = pf.size.height - (sp.y - pf.origin.y);
            NSPoint lp = NSMakePoint(lx, ly);
            if (!NSPointInRect(lp, [self.view effectiveExitRect])) {
                if (!self.view.globalLeftNotified) {
                    self.view.globalLeftNotified = YES;
                    _ctrl->on_mouse_leave();
                }
            } else if (NSPointInRect(lp, [self.view effectiveHitRect])) {
                if (self.view.globalLeftNotified) {
                    self.view.globalLeftNotified = NO;
                    _ctrl->on_mouse_move(piko::Point{static_cast<float>(lx), static_cast<float>(ly)});
                }
            }
        }

        CFTimeInterval now = CACurrentMediaTime();
        if (now - _lastCursorTime < 0.04) return;
        _lastCursorTime = now;
        CGFloat cx = NSMidX(pf);
        CGFloat cy = NSMidY(pf);
        CGFloat dx = sp.x - cx;
        CGFloat dy = cy - sp.y; // Cocoa bottom-left -> flipped downward
        CGFloat dist = std::hypot(dx, dy);
        if (dist <= 420.0) {
            _cursorWasNear = YES;
            _ctrl->on_global_cursor(piko::Point{
                static_cast<float>(std::max(-1.0, std::min(1.0, dx / 220.0))),
                static_cast<float>(std::max(-1.0, std::min(1.0, dy / 160.0)))
            });
        } else if (_cursorWasNear) {
            _cursorWasNear = NO;
            _ctrl->on_global_cursor(piko::Point{0.0f, 0.0f});
        }
    }];
}

- (void)applicationWillTerminate:(NSNotification*)note {
    (void)note;
    if (self.globalClickMonitor) {
        [NSEvent removeMonitor:self.globalClickMonitor];
        self.globalClickMonitor = nil;
    }
    if (self.globalMoveMonitor) {
        [NSEvent removeMonitor:self.globalMoveMonitor];
        self.globalMoveMonitor = nil;
    }
    if (self.localMoveMonitor) {
        [NSEvent removeMonitor:self.localMoveMonitor];
        self.localMoveMonitor = nil;
    }
    if (self.secondTimer) {
        [self.secondTimer invalidate];
        self.secondTimer = nil;
    }
    if (_ctrl) _ctrl->shutdown();
    if (_ipc) _ipc->stop();
    if (_platform) {
        _platform->set_animating(false);
        _platform->unregister_hotkeys();
        piko::remove_runtime_info(_platform->config_dir());
    }
}

- (void)onSpotlight:(id)sender { (void)sender; if (_ctrl) _ctrl->toggle_spotlight(); }
- (void)onToggle:(id)sender { (void)sender; if (_ctrl) _ctrl->toggle_expand(); }
- (void)onSettings:(id)sender { (void)sender; if (_ctrl) _ctrl->open_settings(); }
- (void)onHide:(id)sender { (void)sender; if (_ctrl) _ctrl->toggle_hidden(); }
- (void)onQuit:(id)sender { (void)sender; [NSApp terminate:nil]; }

@end

namespace piko {

int run_platform_app() {
    @autoreleasepool {
        NSApplication* app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        PikoAppDelegate* del = [[PikoAppDelegate alloc] init];
        app.delegate = del;
        [app run];
    }
    return 0;
}

} // namespace piko

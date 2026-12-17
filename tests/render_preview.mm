#import <Cocoa/Cocoa.h>
#include "../src/core/app.hpp"
#include "../src/core/ui_draw.hpp"
#include "../src/platform/macos/cg_canvas.hpp"

#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

static void render_app_icon_png(int size, const std::string& out_path) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(nullptr, size, size, 8, size * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);

    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 0, size);
    CGContextScaleCTM(ctx, 1.0f, -1.0f);

    NSGraphicsContext* ns_ctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ns_ctx];

    piko::CoreGraphicsCanvas canvas(ctx);
    float s = static_cast<float>(size);
    float m = s * 0.08f;
    piko::Rect r{m, m, s - m * 2.0f, s - m * 2.0f};
    float rad = r.w * 0.23f;

    canvas.fill_rounded_rect_linear_gradient(
        r, rad, rad, rad, rad,
        {r.x, r.y}, {r.x + r.w, r.y + r.h},
        piko::Color::rgba(14, 15, 22), piko::Color::rgba(6, 6, 10));
    canvas.fill_radial_glow(
        {s * 0.5f, s * 0.35f}, r.w * 0.48f,
        piko::Color::rgba(139, 92, 246, 0.25f), piko::Color::rgba(0, 0, 0, 0.0f));
    canvas.stroke_rounded_rect(r, rad, rad, rad, rad, piko::Color::rgba(255, 255, 255, 0.20f),
                               std::max(1.0f, s * 0.025f));

    // Inner Dynamic Island pill badge
    piko::Rect ipill{s * 0.19f, s * 0.34f, s * 0.62f, s * 0.32f};
    float irad = ipill.h * 0.5f;
    canvas.fill_rounded_rect(ipill, irad, irad, irad, irad, piko::Color::rgba(2, 2, 4));
    canvas.stroke_rounded_rect(ipill, irad, irad, irad, irad, piko::Color::rgba(56, 189, 248, 0.55f),
                               std::max(1.0f, s * 0.02f));
    piko::draw_eye_disc(canvas, {s * 0.5f, s * 0.5f}, s * 0.38f,
                        piko::MascotMood::Idle, false, {0.1f, -0.05f}, 0.0, false);

    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(ctx);

    CGImageRef img = CGBitmapContextCreateImage(ctx);
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:img];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[NSString stringWithUTF8String:out_path.c_str()] atomically:YES];
    CGImageRelease(img);
    CGContextRelease(ctx);
}

static std::shared_ptr<const std::vector<uint8_t>> make_sample_artwork_png() {
    const int sz = 256;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(nullptr, sz, sz, 8, sz * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);

    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 0, sz);
    CGContextScaleCTM(ctx, 1.0f, -1.0f);
    NSGraphicsContext* ns_ctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ns_ctx];

    piko::CoreGraphicsCanvas canvas(ctx);
    canvas.fill_rounded_rect_linear_gradient(
        {0, 0, 256, 256}, 0, 0, 0, 0, {0, 0}, {256, 256},
        piko::Color::rgba(30, 27, 75), piko::Color::rgba(236, 72, 153));
    canvas.fill_radial_glow({168, 92}, 130, piko::Color::rgba(251, 146, 60, 0.85f), piko::Color::rgba(251, 146, 60, 0.0f));
    canvas.fill_circle({128, 128}, 54, piko::Color::rgba(15, 23, 42, 0.65f));
    canvas.stroke_circle({128, 128}, 54, piko::Color::rgba(255, 255, 255, 0.45f), 2.5f);
    canvas.fill_circle({128, 128}, 16, piko::Color::rgba(248, 250, 252, 0.92f));

    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(ctx);

    CGImageRef img = CGBitmapContextCreateImage(ctx);
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:img];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    CGImageRelease(img);
    CGContextRelease(ctx);

    const uint8_t* ptr = static_cast<const uint8_t*>(png.bytes);
    return std::make_shared<std::vector<uint8_t>>(ptr, ptr + png.length);
}

static void render_raw_state_png(const piko::AppState& s, const std::string& out_path, bool light_bg = false) {
    float tw = 0, th = 0, tr = 0;
    piko::compute_target_geometry(s, tw, th, tr);
    const float w = std::max(tw, s.width_spring.value);
    const float h = std::max(th, s.height_spring.value);
    const float pad = piko::AppController::kShadowPad;
    const float logical_w = w + pad * 2.0f;
    const float logical_h = h + pad * 1.5f + 22.0f;
    const int scale = 2;
    const int px_w = static_cast<int>(logical_w) * scale;
    const int px_h = static_cast<int>(logical_h) * scale;

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(nullptr, px_w, px_h, 8, px_w * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);

    CGFloat dark_comps[8] = {0.09, 0.08, 0.22, 1.0,  0.04, 0.04, 0.09, 1.0};
    CGFloat light_comps[8] = {0.82, 0.80, 0.94, 1.0,  0.93, 0.92, 0.98, 1.0};
    CGFloat locs[2] = {0.0, 1.0};
    CGColorSpaceRef gcs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGGradientRef grad = CGGradientCreateWithColorComponents(gcs, light_bg ? light_comps : dark_comps, locs, 2);
    CGContextDrawLinearGradient(ctx, grad, CGPointMake(0, px_h), CGPointMake(px_w, 0), 0);
    CGGradientRelease(grad);
    CGColorSpaceRelease(gcs);

    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 0, px_h);
    CGContextScaleCTM(ctx, scale, -scale);

    NSGraphicsContext* ns_ctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ns_ctx];

    piko::CoreGraphicsCanvas canvas(ctx);
    std::vector<piko::HitRegion> hits;
    piko::draw_island(canvas, s, logical_w, logical_h, pad, &hits);

    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(ctx);

    CGImageRef img = CGBitmapContextCreateImage(ctx);
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:img];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[NSString stringWithUTF8String:out_path.c_str()] atomically:YES];
    CGImageRelease(img);
    CGContextRelease(ctx);
}

static void render_state_png(const piko::AppState& state, const std::string& out_path, bool light_bg = false) {
    float w = 0, h = 0, r = 0;
    piko::AppState s = state;
    piko::compute_target_geometry(s, w, h, r);
    s.width_spring.snap(w);
    s.height_spring.snap(h);
    s.radius_spring.snap(r);
    render_raw_state_png(s, out_path, light_bg);
}

static void bench_state_frames(const char* label, const piko::AppState& state, int frames = 300) {
    float w = 0, h = 0, r = 0;
    piko::AppState s = state;
    piko::compute_target_geometry(s, w, h, r);
    s.width_spring.snap(w);
    s.height_spring.snap(h);
    s.radius_spring.snap(r);

    const float pad = piko::AppController::kShadowPad;
    const float logical_w = w + pad * 2.0f;
    const float logical_h = h + pad * 1.5f;
    const int scale = 2;
    const int px_w = static_cast<int>(logical_w) * scale;
    const int px_h = static_cast<int>(logical_h) * scale;

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(nullptr, px_w, px_h, 8, px_w * 4, cs,
                                             kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
    CGColorSpaceRelease(cs);

    auto run_one = [&]() {
        CGContextClearRect(ctx, CGRectMake(0, 0, px_w, px_h));
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, 0, px_h);
        CGContextScaleCTM(ctx, scale, -scale);
        NSGraphicsContext* ns_ctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:YES];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:ns_ctx];
        piko::CoreGraphicsCanvas canvas(ctx);
        std::vector<piko::HitRegion> hits;
        piko::draw_island_expanded_content(canvas, s, piko::Rect{pad, pad * 0.25f, w, h}, &hits);
        [NSGraphicsContext restoreGraphicsState];
        CGContextRestoreGState(ctx);
    };

    for (int i = 0; i < 5; ++i) run_one();
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i) {
        run_one();
    }
    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << label << ": " << (ms / frames) << " ms/frame (" << frames << " frames in " << ms << " ms)\n";
    CGContextRelease(ctx);
}

int main(int argc, char* argv[]) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        if (argc >= 3 && std::string(argv[1]) == "--make-icons") {
            std::string out_dir = argv[2];
            NSFileManager* fm = [NSFileManager defaultManager];
            std::string iconset = out_dir + "/AppIcon.iconset";
            [fm createDirectoryAtPath:[NSString stringWithUTF8String:iconset.c_str()]
          withIntermediateDirectories:YES attributes:nil error:nil];
            struct Spec { const char* name; int px; };
            const Spec specs[] = {
                {"icon_16x16.png", 16},
                {"icon_16x16@2x.png", 32},
                {"icon_32x32.png", 32},
                {"icon_32x32@2x.png", 64},
                {"icon_128x128.png", 128},
                {"icon_128x128@2x.png", 256},
                {"icon_256x256.png", 256},
                {"icon_256x256@2x.png", 512},
                {"icon_512x512.png", 512},
                {"icon_512x512@2x.png", 1024},
            };
            for (const auto& sp : specs) {
                render_app_icon_png(sp.px, iconset + "/" + sp.name);
            }
            for (int px : {16, 32, 48, 256}) {
                render_app_icon_png(px, out_dir + "/ico_" + std::to_string(px) + ".png");
            }
            std::cout << "Generated iconset & ICO PNGs in " << out_dir << "\n";
            return 0;
        }

        std::string dir = (argc > 1) ? argv[1] : ".";

        piko::AppState base;
        base.clock_text = "09:41";
        base.date_text = "Per 17 Ara";
        base.current_day = 17;
        base.selected_day = 17;
        base.current_minute_of_day = 9 * 60 + 41;
        base.settings.language = piko::Language::TR;
        base.settings.language_chosen = true;
        base.settings.surface_theme = piko::SurfaceTheme::Black;
        base.settings.home_look = piko::HomeLook::Clock;
        base.settings.use_custom_accent = false;
        base.settings.idle_scale_x_mode = 0;
        base.settings.apps_max_count = 8;
        for (int i = 0; i < 11; ++i) base.settings.tab_order[i] = i;
        for (int i = 0; i < 12; ++i) base.settings.tab_scale_mode[i] = 1;
        base.apps = {
            {"/Applications/Safari.app", "Safari", 12, 5, 1000, true, false, false},
            {"/Applications/Google Chrome.app", "Google Chrome", 8, 9, 990, false, false, false},
            {"/System/Applications/Notes.app", "Notes", 4, 3, 980, false, false, false},
            {"/System/Applications/Utilities/Terminal.app", "Terminal", 6, 4, 970, false, false, false},
            {"/Applications/Visual Studio Code.app", "VS Code", 3, 2, 960, false, false, true},
        };
        base.media.active = true;
        base.media.playing = true;
        base.media.is_browser = true;
        base.media.player = "YouTube";
        base.media.output_device = "Google Chrome";
        base.media.title = "Midnight City";
        base.media.artist = "M83";
        base.media.artwork_bytes = make_sample_artwork_png();
        base.media.artwork_id = 42;
        base.media.duration_sec = 243.0;
        base.media.elapsed_sec = 83.0;
        base.is_online = true;
        base.weather.loaded = true;
        base.weather.city = "Istanbul";
        base.weather.country = "Türkiye";
        base.weather.current_temp = 19;
        base.weather.feels_like = 18;
        base.weather.humidity = 62;
        base.weather.wind_kmh = 14;
        base.weather.weather_code = 2;
        base.weather.summary = "19° Bulutlu";
        base.weather.updated_at = "09:41";
        base.weather.daily = {
            {"2026-12-17", "Today", "Bugün", 20, 12, 2, 20},
            {"2026-12-18", "Fri", "Cum", 22, 13, 0, 5},
            {"2026-12-19", "Sat", "Cmt", 16, 10, 61, 80},
            {"2026-12-20", "Sun", "Paz", 15, 8, 3, 25},
            {"2026-12-21", "Mon", "Pzt", 17, 9, 95, 70},
        };
        base.focus.total_sec = 25 * 60;
        base.focus.remaining_sec = 18 * 60 + 40;
        base.focus.done_at_text = "10:00";
        base.events = {
            {"e1", "Standup", 9 * 60 + 45, 10 * 60, "Zoom", "https://zoom.us", 17, 0},
            {"e2", "Tasarım", 11 * 60, 11 * 60 + 45, "Studio", "", 17, 1}
        };

        if (argc >= 2 && std::string(argv[1]) == "--bench") {
            piko::AppState sh = base;
            sh.mode = piko::IslandMode::Expanded;
            sh.active_tab = piko::ExpandedTab::Home;
            sh.settings.home_look = piko::HomeLook::Horizon;
            sh.settings.accent_theme = piko::AccentTheme::Ocean;
            bench_state_frames("Horizon (Ocean)", sh);

            piko::AppState sm = base;
            sm.mode = piko::IslandMode::Expanded;
            sm.active_tab = piko::ExpandedTab::Music;
            bench_state_frames("Music", sm);

            piko::AppState sp = base;
            sp.mode = piko::IslandMode::Expanded;
            sp.active_tab = piko::ExpandedTab::Piko;
            sp.chat.messages = {
                {true, "Hydrogen 4 neden hızlı yanıtlıyor ve kaydırma nasıl çalışıyor?", ""},
                {false, "1. Streaming (SSE) ile yanıt kelime kelime akar.\n2. CoreText CTLineRef önbelleği uzun metinlerde bile yüksek kare hızını korur.\n3. Yukarı/aşağı trackpad veya ok tuşlarıyla tüm yanıtı gezebilirsin.\n4. Geçici yoğunlukta yedek modele geçerken kayıtlı modelin korunur.", ""}
            };
            bench_state_frames("Piko (Long Chat)", sp);

            piko::AppState sa = base;
            sa.mode = piko::IslandMode::Expanded;
            sa.active_tab = piko::ExpandedTab::Apps;
            bench_state_frames("Apps", sa);
            return 0;
        }

        render_state_png(base, dir + "/v3_idle.png", false);

        {
            piko::AppState s = base;
            s.focus.running = true;
            s.elapsed_anim_sec = 1.4;
            render_state_png(s, dir + "/v3_idle_timer.png", false);
        }
        {
            piko::AppState s = base;
            s.stopwatch.running = true;
            s.clock_stopwatch_mode = true;
            s.stopwatch.elapsed_sec = 84.3;
            render_state_png(s, dir + "/v3_idle_stopwatch.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::DropTarget;
            s.file_drag_active = true;
            s.drag_item_count = 3;
            s.glow_spring.snap(0.95f);
            render_state_png(s, dir + "/v3_drop_target.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::QuickMenu;
            render_state_png(s, dir + "/v3_quickmenu.png", true);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Home;
            s.mood = piko::MascotMood::Happy;
            render_state_png(s, dir + "/v4_home_clock_dark.png", false);
            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::Theme;
            s.settings.home_look = piko::HomeLook::Bento;
            s.settings.accent_theme = piko::AccentTheme::Amethyst;
            render_state_png(s, dir + "/v4_home_looks_picker.png", false);

            s.active_tab = piko::ExpandedTab::Home;
            s.settings.home_look = piko::HomeLook::Zen;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            render_state_png(s, dir + "/v4_home_zen.png", false);

            s.settings.home_look = piko::HomeLook::Bento;
            s.settings.accent_theme = piko::AccentTheme::Emerald;
            render_state_png(s, dir + "/v4_home_bento.png", false);

            s.settings.home_look = piko::HomeLook::Analog;
            s.settings.accent_theme = piko::AccentTheme::Rose;
            s.current_second = 22;
            render_state_png(s, dir + "/v4_home_analog.png", false);

            s.settings.home_look = piko::HomeLook::Horizon;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            render_state_png(s, dir + "/v4_home_horizon.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Apps;
            render_state_png(s, dir + "/v4_apps.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Music;
            render_state_png(s, dir + "/v4_music_art.png", false);

            s.media.control_needs_accessibility = true;
            s.media.duration_sec = 0.0;
            render_state_png(s, dir + "/v4_music_perm.png", false);

            s.media = piko::MediaInfo{};
            s.media.needs_permission_app = "Google Chrome";
            render_state_png(s, dir + "/v4_music_empty.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Piko;
            s.mood = piko::MascotMood::Happy;
            render_state_png(s, dir + "/v4_piko_empty.png", true);

            s.chat.error = "This model models/gemini-2.5-flash is no longer available to new users. Please switch to gemini-3.5-flash-lite.";
            render_state_png(s, dir + "/v4_piko_error.png", false);

            s.chat.error.clear();
            s.chat.messages = {
                {true, "Bugünkü toplantılarım neler?", ""},
                {false, "09:45 Standup ve 11:00 Tasarım görüşmen var.", ""}
            };
            render_state_png(s, dir + "/v4_piko_chat.png", true);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Clock;
            s.focus.running = true;
            render_state_png(s, dir + "/v3_clock_timer.png", false);

            s.clock_stopwatch_mode = true;
            s.stopwatch.running = true;
            s.stopwatch.elapsed_sec = 42.7;
            s.stopwatch.laps = {18.4, 12.1};
            render_state_png(s, dir + "/v3_clock_stopwatch.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Clips;
            s.clips = {
                piko::classify_clip_text("Toplantı notları", 0),
                piko::classify_clip_text("$ npm run dev", 0),
                piko::classify_clip_text("#FF9F0A", 0),
                piko::classify_clip_text("https://aistudio.google.com", 0),
            };
            render_state_png(s, dir + "/v3_clips.png", true);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Tray;
            s.drop_flash_ttl = 0.6;
            s.tray_files = {
                {"/tmp/Proje", "Proje", "DIR", 0, true, 12},
                {"/tmp/sunum.pdf", "sunum.pdf", "PDF", 544768, false, -1},
            };
            render_state_png(s, dir + "/v3_tray_folder.png", true);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Calendar;
            render_state_png(s, dir + "/v3_calendar_day.png", false);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Mail;
            render_state_png(s, dir + "/v4_mail_disconnected.png", true);
        }
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::General;
            render_state_png(s, dir + "/v4_settings_general.png", false);

            s.settings_tab = piko::SettingsTab::PikoAI;
            s.settings.api_key = "AQ.Ab8RN6Example1234";
            s.settings.ai_model = "gemini-3.5-flash-lite";
            s.ai_test_ok = true;
            s.ai_test_status = "Bağlantı başarılı!";
            render_state_png(s, dir + "/v4_settings_ai.png", false);

            s.settings_tab = piko::SettingsTab::Gmail;
            s.settings.gmail_email = "kullanici@gmail.com";
            s.settings.gmail_app_password = "abcdefghijklmnop";
            s.mail.configured = true;
            s.mail.connected = true;
            s.mail.unread_count = 42;
            s.mail.today_unread = 3;
            s.mail.starred_count = 2;
            render_state_png(s, dir + "/v4_settings_gmail_apppass.png", false);
        }

        // v5 previews (700px shell, Horizon v2, Music error, Scrollable Piko chat, AI presets)
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Home;
            s.settings.home_look = piko::HomeLook::Horizon;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            s.mood = piko::MascotMood::Happy;
            render_state_png(s, dir + "/v5_home_horizon_ocean.png", false);

            s.settings.accent_theme = piko::AccentTheme::Amethyst;
            s.focus.running = true;
            render_state_png(s, dir + "/v5_home_horizon_amethyst.png", false);

            s.focus.running = false;
            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::Theme;
            render_state_png(s, dir + "/v5_home_looks_v5.png", false);

            s.active_tab = piko::ExpandedTab::Music;
            render_state_png(s, dir + "/v5_music_expanded.png", false);

            s.media.control_error = "Tuş İzni Ver'e tıklayın veya Chrome > Görünüm > Geliştirici > Apple Events JS açın.";
            render_state_png(s, dir + "/v5_music_err.png", false);

            s.media.control_error.clear();
            s.active_tab = piko::ExpandedTab::Piko;
            s.settings.ai_model = "gemini-4-hydrogen";
            s.chat.active_model_label = "3.5-lite";
            s.chat.messages = {
                {true, "Piko Island 2.2.0 güncellemesinde neler yenilendi, detaylıca açıklar mısın?", ""},
                {false, "1) Genişletilmiş Pencere ve Yeni Ufuk Arayüzü:\nArtık açılan panel 700 × 248 px boyutunda ve iki parçalı parlayan ufuk çizgisi, cam medya kartı ve 8 uygulamalı yüzen alt rıhtım (dock) ile geliyor.\n\n2) Hydrogen 4 ve Akışlı Yanıt (SSE):\nVarsayılan olarak gemini-4-hydrogen kullanılıyor; geçici yoğunlukta 3.5-lite yedek devreye giriyor ancak ayarlı modelin değişmiyor.\n\n3) Tam Kaydırılabilir Piko Sohbeti:\nUzun yanıtlar artık aşağıya doğru kesintisiz kaydırılabilir, sağ tarafta orantılı kaydırma çubuğu yer alır ve ok/trackpad ile rahatça okunur.", ""},
                {true, "Medya kontrolleri de güncellendi mi?", ""},
                {false, "Evet! Doğru macOS medya tuş kodları (16/19/20) ve YouTube Shorts desteği eklendi.", ""}
            };
            s.chat.auto_scroll_bottom = false;
            s.chat.scroll_y = 0.0f;
            render_state_png(s, dir + "/v5_piko_long_chat_top.png", false);

            s.chat.scroll_y = 9999.0f;
            render_state_png(s, dir + "/v5_piko_long_chat_scrolled.png", false);

            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::PikoAI;
            s.settings.api_key = "AIzaV5PreviewExample";
            s.settings.ai_model = "gemini-4-hydrogen";
            s.ai_test_ok = true;
            s.ai_test_status = "Bağlantı başarılı!";
            render_state_png(s, dir + "/v5_settings_ai_v5.png", false);

            s.settings_tab = piko::SettingsTab::General;
            render_state_png(s, dir + "/v5_settings_general_v5.png", false);

            s.settings_tab = piko::SettingsTab::Gmail;
            s.settings.gmail_email = "kullanici@gmail.com";
            s.settings.gmail_app_password = "abcdefghijklmnop";
            s.mail.configured = true;
            s.mail.account_email = "kullanici@gmail.com";
            s.mail.connected = true;
            s.mail.unread_count = 7000;
            s.mail.today_unread = 4;
            s.mail.starred_count = 2;
            s.mail.checked_at = "09:41";
            int64_t now_ep = static_cast<int64_t>(std::time(nullptr));
            s.mail.recent = {
                {"18f1234abcd56789", "<m1@ex.com>", "Selin Kaya", "selin@example.com", "Haftalık ürün incelemesi ve yeni Birincil arayüz geri bildirimleri", now_ep - 420, true, true},
                {"18f1234abcd56788", "<m2@ex.com>", "GitHub", "noreply@github.com", "[piko-island] Release v2.2.0 build passed", now_ep - 1800, true, false},
                {"18f1234abcd56787", "<m3@ex.com>", "Emre Demir", "emre@example.com", "Akşamki toplantı saati hakkında notlar", now_ep - 3600, true, false},
                {"18f1234abcd56786", "<m4@ex.com>", "Vercel", "no-reply@vercel.com", "Production deployment succeeded", now_ep - 7200, false, true},
                {"18f1234abcd56785", "<m5@ex.com>", "Deniz Arslan", "deniz@example.com", "Tasarım sprinti özet dokümanı", now_ep - 12000, false, false},
                {"18f1234abcd56784", "<m6@ex.com>", "Linear", "notifications@linear.app", "PIKO-142: Scrollbar ve passthrough iyileştirmesi", now_ep - 18000, false, false},
                {"18f1234abcd56783", "<m7@ex.com>", "Apple Developer", "dev@apple.com", "Xcode Cloud build completed", now_ep - 86400, false, false},
                {"18f1234abcd56782", "<m8@ex.com>", "Zeynep Koç", "zeynep@example.com", "Hafta sonu planı ve belgeler", now_ep - 130000, false, false},
                {"18f1234abcd56781", "<m9@ex.com>", "Stripe", "support@stripe.com", "Your payout is on the way", now_ep - 180000, false, false},
                {"18f1234abcd56780", "<m10@ex.com>", "Figma", "team@figma.com", "New comment on Piko Dynamic Island", now_ep - 240000, false, false},
            };
            render_state_png(s, dir + "/v5_settings_gmail.png", false);

            s.active_tab = piko::ExpandedTab::Mail;
            s.mail.scroll_y = 0.0f;
            render_state_png(s, dir + "/v5_mail_connected.png", false);

            s.mail.scroll_y = 116.0f;
            render_state_png(s, dir + "/v5_mail_scrolled.png", false);

            s.mail.scroll_y = 9999.0f;
            render_state_png(s, dir + "/v5_mail_scrolled_bottom.png", false);

            s.mail.scroll_y = 0.0f;
            s.mail.recent.clear();
            render_state_png(s, dir + "/v5_mail_empty.png", false);

            s.active_tab = piko::ExpandedTab::Home;
            s.settings.home_look = piko::HomeLook::Horizon;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            render_state_png(s, dir + "/v5_home_horizon_ocean.png", false);
        }

        // v6 (Piko Island 3.0.0) previews
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.active_tab = piko::ExpandedTab::Weather;
            render_state_png(s, dir + "/v6_weather_5day.png", false);

            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::Theme;
            s.settings.use_custom_accent = true;
            s.settings.custom_accent_hue = 0.55f;
            s.settings.custom_accent_rgb = 0x38BDF8u;
            render_state_png(s, dir + "/v6_home_looks_spectrum.png", false);

            s.active_tab = piko::ExpandedTab::Home;
            s.settings.home_look = piko::HomeLook::Pulse;
            render_state_png(s, dir + "/v6_home_pulse.png", false);

            s.settings.home_look = piko::HomeLook::Atmosphere;
            render_state_png(s, dir + "/v6_home_atmosphere.png", false);

            s.settings.home_look = piko::HomeLook::Terminal;
            render_state_png(s, dir + "/v6_home_terminal.png", false);

            s.settings.home_look = piko::HomeLook::SplitDeck;
            render_state_png(s, dir + "/v6_home_splitdeck.png", false);

            s.active_tab = piko::ExpandedTab::Music;
            render_state_png(s, dir + "/v6_music_v3.png", false);

            s.active_tab = piko::ExpandedTab::Modes;
            render_state_png(s, dir + "/v6_modes_3cards.png", false);

            s.active_tab = piko::ExpandedTab::Mail;
            s.settings.gmail_email = "kullanici@gmail.com";
            s.settings.gmail_app_password = "abcdefghijklmnop";
            s.mail.configured = true;
            s.mail.account_email = "kullanici@gmail.com";
            s.mail.connected = true;
            s.mail.unread_count = 42;
            s.mail.today_unread = 3;
            int64_t now_ep = static_cast<int64_t>(std::time(nullptr));
            s.mail.recent = {
                {"18f1234abcd56789", "<m1@ex.com>", "Selin Kaya", "selin@example.com", "Haftalık ürün incelemesi ve yeni Birincil posta kutusu tasarımı için son güncellemeler ve uzun başlık testi", now_ep - 420, true, true},
                {"18f1234abcd56788", "<m2@ex.com>", "GitHub", "noreply@github.com", "[piko-island] Release v3.0.0 build passed", now_ep - 1800, true, false},
                {"18f1234abcd56787", "<m3@ex.com>", "Emre Demir", "emre@example.com", "Akşamki toplantı saati hakkında notlar", now_ep - 3600, true, false},
            };
            render_state_png(s, dir + "/v6_mail_v3_redesign.png", false);

            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::General;
            render_state_png(s, dir + "/v6_settings_general_v3.png", false);

            s.settings_tab = piko::SettingsTab::Size;
            render_state_png(s, dir + "/v6_settings_size_v3.png", false);

            s.settings_tab = piko::SettingsTab::PikoAI;
            render_state_png(s, dir + "/v6_settings_ai_v3.png", false);

            s.settings_tab = piko::SettingsTab::Gmail;
            render_state_png(s, dir + "/v6_settings_gmail_v3.png", false);

            s.active_tab = piko::ExpandedTab::Weather;
            s.is_online = false;
            render_state_png(s, dir + "/v6_offline.png", false);

            s.is_online = true;
            s.active_tab = piko::ExpandedTab::Home;
            s.settings.top_offset_mode = 0;
            render_state_png(s, dir + "/v6_top_0px_flat.png", false);

            s.mode = piko::IslandMode::Idle;
            s.settings.idle_scale_x_mode = 2;
            s.settings.idle_scale_y_mode = 2;
            render_state_png(s, dir + "/v6_idle_2x.png", false);
        }

        // v7 (Piko Island 3.1.0) previews
        {
            piko::AppState s = base;
            s.mode = piko::IslandMode::Expanded;
            s.apps = {
                {"/Applications/Safari.app", "Safari", 12, 5, 1000, true, false, false},
                {"/Applications/Google Chrome.app", "Google Chrome", 8, 9, 990, true, false, false},
                {"/System/Applications/Notes.app", "Notes", 4, 3, 980, false, false, false},
                {"/System/Applications/Utilities/Terminal.app", "Terminal", 6, 4, 970, false, false, false},
                {"/Applications/Visual Studio Code.app", "VS Code", 3, 2, 960, false, false, true},
                {"/System/Applications/Calendar.app", "Takvim", 5, 1, 950, false, false, false},
                {"/System/Applications/Mail.app", "Mail", 7, 2, 940, false, false, false},
                {"/System/Applications/Messages.app", "Mesajlar", 9, 4, 930, false, false, false},
                {"/System/Applications/Music.app", "Müzik", 2, 1, 920, false, false, false},
                {"/System/Applications/Reminders.app", "Anımsatıcı", 4, 2, 910, false, false, false},
                {"/System/Applications/Preview.app", "Önizleme", 1, 0, 900, false, false, false},
                {"/System/Applications/Finder.app", "Finder", 11, 3, 890, false, false, false},
                {"/System/Applications/Photos.app", "Fotoğraflar", 3, 1, 880, false, false, false},
                {"/System/Applications/Podcasts.app", "Podcast", 2, 1, 870, false, false, false},
                {"/Applications/Spotify.app", "Spotify", 6, 3, 860, false, false, false},
                {"/System/Applications/System Settings.app", "Sistem", 2, 0, 850, false, false, false},
            };
            s.media.player = "Spotify";
            s.settings.gmail_email = "kullanici@gmail.com";
            s.settings.gmail_app_password = "abcdefghijklmnop";
            s.mail.configured = true;
            s.mail.account_email = "kullanici@gmail.com";
            s.mail.connected = true;
            s.mail.unread_count = 42;
            int64_t now_ep = static_cast<int64_t>(std::time(nullptr));
            s.mail.recent = {
                {"18f1234abcd56789", "<m1@ex.com>", "Selin Kaya", "selin@example.com", "Haftalık ürün incelemesi ve Birincil kutu tasarımı için son güncellemeler", now_ep - 420, true, true},
                {"18f1234abcd56788", "<m2@ex.com>", "GitHub", "noreply@github.com", "[piko-island] Release v3.1.0 build passed", now_ep - 1800, true, false},
                {"18f1234abcd56787", "<m3@ex.com>", "Emre Demir", "emre@example.com", "Akşamki toplantı saati hakkında notlar", now_ep - 3600, true, false},
                {"18f1234abcd56786", "<m4@ex.com>", "Apple", "no_reply@email.apple.com", "Faturanız hazır", now_ep - 7200, false, false},
                {"18f1234abcd56785", "<m5@ex.com>", "Deniz Arslan", "deniz@example.com", "Tasarım paleti önerileri", now_ep - 10800, true, false},
            };
            s.chat.messages = {
                {true, "Piko Island 3.1.0 temaları ve Neon görünümleri özetler misin?", ""},
                {false, "4 arka plan teması (Siyah, Koyu Gri, Krem Kum, Beyaz), 24 görünüm (12 Klasik + 12 Neon) ve her sekme için bağımsız boyut ayarı eklendi.", ""},
            };

            // 1-2: Settings > Theme (Black Classic & DarkGray Neon scrolled)
            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::Theme;
            s.settings.surface_theme = piko::SurfaceTheme::Black;
            s.settings.home_look = piko::HomeLook::Horizon;
            s.settings.home_look_neon = false;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            render_state_png(s, dir + "/v7_01_settings_theme_dark.png", false);

            s.settings.surface_theme = piko::SurfaceTheme::DarkGray;
            s.settings.home_look_neon = true;
            s.home_looks_scroll_y = 260.0f;
            render_state_png(s, dir + "/v7_02_settings_theme_neon_scrolled.png", false);
            s.home_looks_scroll_y = 0.0f;

            // 3: Settings > Size (12-tab independent 4-scale grid + compact Width/Height)
            s.settings.surface_theme = piko::SurfaceTheme::Black;
            s.settings_tab = piko::SettingsTab::Size;
            render_state_png(s, dir + "/v7_03_settings_size_12tabs.png", false);

            // 4-5: Settings > Apps (16 + custom tab_order) & Apps 16 grid
            s.settings_tab = piko::SettingsTab::Apps;
            s.settings.apps_max_count = 16;
            std::swap(s.settings.tab_order[0], s.settings.tab_order[1]);
            render_state_png(s, dir + "/v7_04_settings_apps_16.png", false);

            for (int i = 0; i < 11; ++i) s.settings.tab_order[i] = i;
            s.active_tab = piko::ExpandedTab::Apps;
            render_state_png(s, dir + "/v7_05_apps_16_grid.png", false);

            // 6: Minimalist Music (dark)
            s.active_tab = piko::ExpandedTab::Music;
            render_state_png(s, dir + "/v7_06_music_minimal_dark.png", false);

            // 7-10: Neon Home looks (Horizon, Dials, Terminal, SplitDeck)
            s.active_tab = piko::ExpandedTab::Home;
            s.settings.home_look_neon = true;
            s.settings.home_look = piko::HomeLook::Horizon;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            render_state_png(s, dir + "/v7_07_home_horizon_neon.png", false);

            s.settings.home_look = piko::HomeLook::Dials;
            s.settings.accent_theme = piko::AccentTheme::Amethyst;
            render_state_png(s, dir + "/v7_08_home_dials_neon.png", false);

            s.settings.home_look = piko::HomeLook::Terminal;
            s.settings.accent_theme = piko::AccentTheme::Emerald;
            render_state_png(s, dir + "/v7_09_home_terminal_neon.png", false);

            s.settings.home_look = piko::HomeLook::SplitDeck;
            s.settings.accent_theme = piko::AccentTheme::Rose;
            render_state_png(s, dir + "/v7_10_home_splitdeck_neon.png", false);

            // 11-13: WarmSand light surface
            s.settings.surface_theme = piko::SurfaceTheme::WarmSand;
            s.settings.home_look_neon = false;
            s.settings.home_look = piko::HomeLook::Horizon;
            s.settings.accent_theme = piko::AccentTheme::Ocean;
            render_state_png(s, dir + "/v7_11_warmsand_horizon.png", false);

            s.active_tab = piko::ExpandedTab::Music;
            render_state_png(s, dir + "/v7_12_warmsand_music.png", false);

            s.active_tab = piko::ExpandedTab::Settings;
            s.settings_tab = piko::SettingsTab::Theme;
            render_state_png(s, dir + "/v7_13_warmsand_settings_theme.png", false);

            // 14-16: White light surface (Horizon Neon, Mail, Piko AI)
            s.settings.surface_theme = piko::SurfaceTheme::White;
            s.active_tab = piko::ExpandedTab::Home;
            s.settings.home_look_neon = true;
            s.settings.home_look = piko::HomeLook::Horizon;
            render_state_png(s, dir + "/v7_14_white_horizon_neon.png", false);

            s.active_tab = piko::ExpandedTab::Mail;
            render_state_png(s, dir + "/v7_15_white_mail.png", false);

            s.active_tab = piko::ExpandedTab::Piko;
            render_state_png(s, dir + "/v7_16_white_piko_ai.png", false);
        }

        // v8 (Piko Island 4.0.0) previews
        {
            piko::AppState vs = base;
            vs.settings = piko::Settings{};
            vs.apps = {
                {"/Applications/Safari.app", "Safari", 12, 5, 1000, true, false, false},
                {"/Applications/Google Chrome.app", "Google Chrome", 8, 9, 990, true, false, false},
                {"/System/Applications/Notes.app", "Notes", 4, 3, 980, false, false, false},
                {"/System/Applications/Utilities/Terminal.app", "Terminal", 6, 4, 970, false, false, false},
                {"/Applications/Visual Studio Code.app", "VS Code", 3, 2, 960, false, false, true},
                {"/System/Applications/Calendar.app", "Calendar", 5, 1, 950, false, false, false},
                {"/System/Applications/Mail.app", "Mail", 7, 2, 940, false, false, false},
                {"/System/Applications/Messages.app", "Messages", 9, 4, 930, false, false, false},
                {"/System/Applications/Music.app", "Music", 2, 1, 920, false, false, false},
                {"/System/Applications/Reminders.app", "Reminders", 4, 2, 910, false, false, false},
                {"/System/Applications/Preview.app", "Preview", 1, 0, 900, false, false, false},
                {"/System/Applications/Finder.app", "Finder", 11, 3, 890, false, false, false},
            };
            vs.settings.gmail_email = "user@gmail.com";
            vs.settings.gmail_app_password = "abcdefghijklmnop";
            vs.mail.configured = true;
            vs.mail.account_email = "user@gmail.com";
            vs.mail.connected = true;
            vs.mail.unread_count = 42;
            int64_t now_ep = static_cast<int64_t>(std::time(nullptr));
            vs.mail.recent = {
                {"18f1234abcd56789", "<m1@ex.com>", "Selin Kaya", "selin@example.com", "Weekly product review & Primary inbox layout updates", now_ep - 420, true, true},
                {"18f1234abcd56788", "<m2@ex.com>", "GitHub", "noreply@github.com", "[piko-island] Release v4.0.0 build passed", now_ep - 1800, true, false},
                {"18f1234abcd56787", "<m3@ex.com>", "Emre Demir", "emre@example.com", "Meeting schedule notes for Thursday", now_ep - 3600, true, false},
                {"18f1234abcd56786", "<m4@ex.com>", "Apple", "no_reply@email.apple.com", "Your invoice is ready", now_ep - 7200, false, false},
                {"18f1234abcd56785", "<m5@ex.com>", "Deniz Arslan", "deniz@example.com", "Accent spectrum presets & spacing polish", now_ep - 10800, true, false},
            };
            vs.chat.messages = {
                {true, "Summarize Piko Island 4.0 features.", ""},
                {false, "1. 13 UI languages with first-run picker\n2. Clean now-playing layout without equalizer bars\n3. Smooth tab-to-tab resize transitions.", ""},
            };
            vs.weather.city = "Adana";
            vs.weather.country = "Türkiye";
            vs.weather.summary = "19° Partly cloudy";

            // 1: First-run onboarding (fresh defaults)
            vs.mode = piko::IslandMode::Expanded;
            vs.show_language_onboarding = true;
            render_state_png(vs, dir + "/v8_01_onboarding_lang.png", false);

            // 2: Settings > General (EN, 13-lang grid + Turkish flag)
            vs.show_language_onboarding = false;
            vs.settings.language_chosen = true;
            vs.active_tab = piko::ExpandedTab::Settings;
            vs.settings_tab = piko::SettingsTab::General;
            vs.settings.language = piko::Language::EN;
            vs.date_text = "Thu 17 Dec";
            render_state_png(vs, dir + "/v8_02_settings_general_en_13lang.png", false);

            // 3: Settings > General (TR with Turkish flag)
            vs.settings.language = piko::Language::TR;
            render_state_png(vs, dir + "/v8_03_settings_general_tr_flag.png", false);

            vs.settings.top_offset_mode = 4;
            render_state_png(vs, dir + "/v9_13_settings_general_top_offset_32.png", false);
            vs.settings.top_offset_mode = 1;

            // 4-6: Default Theme, Size, Apps matching the 5 user screenshots
            vs.settings.language = piko::Language::EN;
            vs.settings_tab = piko::SettingsTab::Theme;
            render_state_png(vs, dir + "/v8_04_settings_theme_default.png", false);

            vs.settings_tab = piko::SettingsTab::Size;
            render_state_png(vs, dir + "/v8_05_settings_size_default.png", false);

            vs.settings_tab = piko::SettingsTab::Apps;
            render_state_png(vs, dir + "/v8_06_settings_apps_default.png", false);

            // 7-8: Home Horizon & SplitDeck with active media (NO equalizer bars)
            vs.active_tab = piko::ExpandedTab::Home;
            vs.settings.home_look = piko::HomeLook::Horizon;
            render_state_png(vs, dir + "/v8_07_home_horizon_default_no_eq.png", false);

            vs.settings.home_look = piko::HomeLook::SplitDeck;
            render_state_png(vs, dir + "/v8_08_home_splitdeck_no_eq.png", false);
            vs.settings.home_look = piko::HomeLook::Horizon;

            // 9-14: CJK, Cyrillic, German UI coverage
            vs.settings.language = piko::Language::JA;
            vs.date_text = "12月17日 木";
            render_state_png(vs, dir + "/v8_09_lang_ja_home.png", false);

            vs.settings.language = piko::Language::KO;
            vs.active_tab = piko::ExpandedTab::Settings;
            vs.settings_tab = piko::SettingsTab::Size;
            render_state_png(vs, dir + "/v8_10_lang_ko_settings_size.png", false);

            vs.settings.language = piko::Language::ZH_CN;
            vs.active_tab = piko::ExpandedTab::Weather;
            render_state_png(vs, dir + "/v8_11_lang_zh_cn_weather.png", false);

            vs.settings.language = piko::Language::ZH_TW;
            vs.active_tab = piko::ExpandedTab::Piko;
            render_state_png(vs, dir + "/v8_12_lang_zh_tw_piko.png", false);

            vs.settings.language = piko::Language::RU;
            vs.active_tab = piko::ExpandedTab::Mail;
            render_state_png(vs, dir + "/v8_13_lang_ru_mail.png", false);

            vs.settings.language = piko::Language::DE;
            vs.active_tab = piko::ExpandedTab::Modes;
            render_state_png(vs, dir + "/v8_14_lang_de_modes.png", false);

            // 15: Mid-morph tab transition Piko 975x438 starting from 800x320 (DO NOT snap value = target)
            {
                piko::AppState ms = vs;
                ms.settings.language = piko::Language::EN;
                ms.active_tab = piko::ExpandedTab::Piko;
                ms.was_compact_transition = false;
                ms.tab_switch_fade = 0.5f;
                ms.width_spring.value = 800.0f;
                ms.width_spring.target = 975.0f;
                ms.height_spring.value = 320.0f;
                ms.height_spring.target = 438.0f;
                ms.radius_spring.snap(26.0f);
                render_raw_state_png(ms, dir + "/v8_15_tab_morph_mid_grow.png", false);
            }

            // 16: WarmSand light onboarding
            vs.settings.surface_theme = piko::SurfaceTheme::WarmSand;
            vs.settings.language_chosen = false;
            vs.settings.language = piko::Language::EN;
            vs.show_language_onboarding = true;
            render_state_png(vs, dir + "/v8_16_warmsand_onboarding.png", true);
        }

        // v9 (Piko Island 4.0.0 build 8) previews
        {
            piko::AppState v9 = base;
            v9.settings = piko::Settings{};
            v9.settings.language = piko::Language::EN;
            v9.settings.language_chosen = true;
            v9.show_language_onboarding = false;
            v9.mode = piko::IslandMode::Expanded;
            v9.focus.running = false;
            v9.stopwatch.running = false;
            v9.elapsed_anim_sec = 0.41;

            // 1-2: Empty Piko input with blinking caret ON / OFF + active camera green state
            v9.active_tab = piko::ExpandedTab::Piko;
            v9.focused_text_field = 4;
            v9.chat.messages.clear();
            v9.chat.input.clear();
            v9.chat_sessions = {piko::ChatSession{1, "", {}, "", "", "", 0.0f, 0.0f, true, false, false, 1}};
            v9.active_chat_index = 0;
            v9.caret_visible = true;
            v9.chat.has_screenshot = false;
            render_state_png(v9, dir + "/v9_01_piko_empty_caret_on.png", false);

            v9.caret_visible = false;
            v9.chat.has_screenshot = true;
            v9.chat.target_window = "Google Chrome";
            render_state_png(v9, dir + "/v9_02_piko_empty_caret_off_cam_green.png", false);

            // 3-4: Multi-chat tabs (messages + active empty tab)
            v9.chat.has_screenshot = false;
            v9.chat.target_window.clear();
            v9.caret_visible = true;
            std::vector<piko::ChatMessage> m1 = {
                {true, "Summarize Piko Island 4.0 updates.", ""},
                {false, "1. Blinking caret & multi-chat tabs\n2. Desktop reply notifications\n3. Compact Idle music capsule.", ""},
            };
            piko::ChatSession s1{1, "Piko Island 4.0...", m1, "", "", "Hydrogen 4", 0.0f, 0.0f, true, false, false, 1};
            piko::ChatSession s2{2, "Research notes", {{true, "Working...", ""}}, "", "", "", 0.0f, 0.0f, true, true, false, 2};
            piko::ChatSession s3{3, "Adana plan", {{true, "Hi", ""}, {false, "Ready!", ""}}, "", "", "Hydrogen 4", 0.0f, 0.0f, true, false, true, 3};
            piko::ChatSession s4{4, "", {}, "", "", "", 0.0f, 0.0f, true, false, false, 4};

            v9.chat_sessions = {s1, s2, s3};
            v9.active_chat_index = 0;
            v9.chat.messages = s1.messages;
            v9.chat.active_model_label = s1.active_model_label;
            render_state_png(v9, dir + "/v9_03_piko_multichat_tabs.png", false);

            v9.chat_sessions = {s1, s2, s4};
            v9.active_chat_index = 2;
            v9.chat.messages.clear();
            v9.chat.active_model_label.clear();
            render_state_png(v9, dir + "/v9_04_piko_multichat_empty_tab.png", false);

            // 5-6 & 10-12: Compact Idle music & timer capsules (1x vs 2x + baseline)
            {
                piko::AppState im = v9;
                im.mode = piko::IslandMode::Idle;
                im.has_notch = false;
                im.settings.idle_scale_x_mode = 0; // 1x: 86 -> 102pt
                im.settings.idle_scale_y_mode = 0;
                im.media.active = true;
                im.media.playing = true;
                im.media.title = "Not You Too";
                im.media.artist = "Drake";
                im.media.player = "YouTube";
                render_state_png(im, dir + "/v9_05_idle_music_art_and_eyes.png", false);

                im.settings.idle_scale_x_mode = 2; // 2x: 172 -> 188pt
                im.media.artwork_id = 0;
                im.media.artwork_bytes.reset();
                render_state_png(im, dir + "/v9_06_idle_music_2x_width.png", false);

                piko::AppState inorm = v9;
                inorm.mode = piko::IslandMode::Idle;
                inorm.has_notch = false;
                inorm.media = piko::MediaInfo{};
                inorm.settings.idle_scale_x_mode = 2; // 2x baseline: 172x26
                inorm.settings.idle_scale_y_mode = 0;
                render_state_png(inorm, dir + "/v9_10_idle_normal_2x.png", false);

                piko::AppState it1 = inorm;
                it1.settings.language = piko::Language::TR;
                it1.settings.idle_scale_x_mode = 0; // 1x: 102x28
                it1.stopwatch.running = true;
                it1.stopwatch.elapsed_sec = 754.5;
                render_state_png(it1, dir + "/v9_11_idle_timer_1x.png", false);

                piko::AppState it2 = inorm;
                it2.settings.language = piko::Language::TR;
                it2.settings.idle_scale_x_mode = 2; // 2x: 188x28 (dual dot + Sayaç)
                it2.focus.running = true;
                it2.focus.total_sec = 1500;
                it2.focus.remaining_sec = 1499;
                it2.stopwatch.running = true;
                it2.clock_stopwatch_mode = false;
                render_state_png(it2, dir + "/v9_12_idle_timer_2x.png", false);
            }

            // 7-8: Cleaned Home Horizon (standard & Neon)
            v9.active_tab = piko::ExpandedTab::Home;
            v9.settings.home_look = piko::HomeLook::Horizon;
            v9.settings.home_look_neon = false;
            v9.settings.language = piko::Language::TR;
            v9.mail.configured = true;
            v9.mail.today_unread = 7;
            v9.weather.summary = "6° Açık";
            render_state_png(v9, dir + "/v9_07_horizon_cleaned_no_screenai_no_bar.png", false);

            v9.settings.home_look_neon = true;
            render_state_png(v9, dir + "/v9_08_horizon_neon_cleaned.png", false);

            // 9: WarmSand light theme Piko multi-chat
            v9.settings.surface_theme = piko::SurfaceTheme::WarmSand;
            v9.settings.language = piko::Language::EN;
            v9.active_tab = piko::ExpandedTab::Piko;
            v9.chat_sessions = {s1, s2, s3};
            v9.active_chat_index = 0;
            v9.chat.messages = s1.messages;
            v9.chat.active_model_label = s1.active_model_label;
            render_state_png(v9, dir + "/v9_09_piko_multichat_warmsand.png", true);
        }
    }
    std::cout << "Rendered v9 previews.\n";
    return 0;
}

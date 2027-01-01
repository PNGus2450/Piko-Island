#pragma once

#include "types.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace piko {

struct HttpResponse {
    int status = 0;
    std::string body;
    std::string error;
};

struct WindowCaptureResult {
    bool ok = false;
    std::string window_title;
    std::vector<uint8_t> png_bytes;
    std::string error;
};

struct GmailFetchResult {
    bool ok = false;
    int unread_count = 0;
    int today_unread = 0;
    int starred_count = 0;
    std::vector<MailMessage> recent;
    std::string error;
};

class Platform {
public:
    virtual ~Platform() = default;

    virtual void wake_ui() = 0;
    virtual void set_animating(bool animating) = 0;
    virtual void play_sound(SoundKind kind) = 0;

    virtual void media_command(
        const std::string& cmd,
        std::function<void(bool ok, std::string err)> cb = nullptr) = 0; // "prev", "playpause", "next"
    virtual void media_seek(
        double position_sec,
        std::function<void(bool ok, std::string err)> cb = nullptr) = 0;
    virtual void media_seek_delta(
        double delta_sec,
        std::function<void(bool ok, std::string err)> cb = nullptr) = 0;
    virtual void query_media_async(bool request_permission, std::function<void(MediaInfo)> cb) = 0;
    virtual bool media_control_trusted() const = 0;
    virtual void request_media_control_permission() = 0;

    virtual bool get_system_volume(float& out_level, bool& out_muted) {
        (void)out_level;
        (void)out_muted;
        return false;
    }
    virtual void set_system_volume(float level) {
        (void)level;
    }
    virtual void set_system_mute(bool muted) {
        (void)muted;
    }

    virtual void http_get_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        std::function<void(HttpResponse)> cb) = 0;

    virtual void http_post_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(HttpResponse)> cb) = 0;

    virtual void http_post_stream_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(const std::string& chunk)> on_chunk,
        std::function<void(int status, const std::string& error_body, const std::string& transport_err)> on_done) = 0;

    virtual void fetch_gmail_counts_async(
        const std::string& email,
        const std::string& app_password,
        std::function<void(GmailFetchResult)> cb) = 0;
    virtual void send_gmail_attachment_async(
        const std::string& from_email,
        const std::string& app_password,
        const std::string& to_email,
        const std::string& subject,
        const std::string& body,
        const std::string& file_path,
        std::function<void(bool ok, std::string err)> cb) = 0;

    virtual void start_gmail_idle_watcher(
        const std::string& email,
        const std::string& app_password,
        std::function<void(std::string raw_fetch)> on_new_mail) {
        (void)email; (void)app_password; (void)on_new_mail;
    }
    virtual void stop_gmail_idle_watcher() {}

    virtual void upload_temp_file_async(
        const std::string& file_path,
        std::function<void(bool ok, std::string url, std::string err)> cb) {
        (void)file_path;
        if (cb) cb(false, "", "Not supported on this platform");
    }

    virtual void update_hotkeys(const HotkeyBinding bindings[kHotkeyCount]) {
        (void)bindings;
    }

    virtual bool poll_hwinfo_stats(HardwareStats& out) {
        (void)out;
        return false;
    }

    virtual void discover_most_used_apps_async(std::function<void(std::vector<AppEntry>)> cb) = 0;
    virtual void pick_application_async(std::function<void(bool ok, std::string path, std::string name)> cb) = 0;
    virtual void pick_file_async(std::function<void(bool ok, std::string path)> cb) = 0;
    virtual void launch_application(const std::string& path) = 0;

    // If screen_pt.x < -9000, capture frontmost non-Piko window.
    virtual void capture_window_at(
        Point screen_pt,
        std::function<void(WindowCaptureResult)> cb) = 0;

    virtual void set_launch_at_login(bool enabled) = 0;
    virtual void set_text_input_active(bool active) = 0;
    virtual std::string get_clipboard_text() = 0;
    virtual bool is_clipboard_sensitive() { return false; }
    virtual void set_clipboard_text(const std::string& text) = 0;
    virtual uint64_t clipboard_change_count() = 0;
    virtual void open_url(const std::string& url) = 0;
    virtual void reveal_file(const std::string& path) = 0;
    virtual void open_file_safely(const std::string& path) { reveal_file(path); }
    virtual void lock_screen() {}
    virtual bool is_fullscreen_app_active() = 0;
    virtual void show_notification(const std::string& title, const std::string& body) = 0;

    virtual void update_window_bounds(
        float env_w,
        float env_h,
        float pill_w,
        float pill_h,
        float top_offset,
        float shadow_pad,
        bool hidden) = 0;

    virtual void request_redraw() = 0;
    virtual void request_quit() = 0;

    virtual std::string executable_path() const = 0;
    virtual std::string config_dir() const = 0;
    virtual std::string home_dir() const = 0;
    virtual bool has_notch() const = 0;
    virtual bool is_macos() const = 0;
    virtual bool hotkey_bound(HotkeyId id) const = 0;
    virtual bool is_online() const = 0;
    virtual void get_screen_size(float& out_w, float& out_h) const = 0;
};

int run_platform_app();

} // namespace piko

#include "../src/core/app.hpp"
#include "../src/core/base64.hpp"
#include "../src/core/canvas.hpp"
#include "../src/core/config.hpp"
#include "../src/core/file_share.hpp"
#include "../src/core/hwinfo_parser.hpp"
#include "../src/core/i18n.hpp"
#include "../src/core/ipc.hpp"
#include "../src/core/json.hpp"
#include "../src/core/platform.hpp"
#include "../src/core/qrcode.hpp"
#include "../src/core/sound_gen.hpp"
#include "../src/core/spotlight.hpp"
#include "../src/core/ui_draw.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
using test_sock_t = SOCKET;
static constexpr test_sock_t kTestBadSock = INVALID_SOCKET;
inline void test_close_sock(test_sock_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
using test_sock_t = int;
static constexpr test_sock_t kTestBadSock = -1;
inline void test_close_sock(test_sock_t s) { ::close(s); }
#endif

namespace fs = std::filesystem;

namespace {

test_sock_t test_connect_ipv4(const std::string& ip, int port, int timeout_ms = 2500) {
    test_sock_t s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kTestBadSock) return kTestBadSock;
#ifdef _WIN32
    DWORD ms = static_cast<DWORD>(timeout_ms);
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
    struct timeval tv {};
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        test_close_sock(s);
        return kTestBadSock;
    }
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        test_close_sock(s);
        return kTestBadSock;
    }
    return s;
}

test_sock_t test_connect_loopback(int port, int timeout_ms = 2500) {
    return test_connect_ipv4("127.0.0.1", port, timeout_ms);
}

std::string test_raw_http_get_host(const std::string& ip, int port, const std::string& path) {
    test_sock_t s = test_connect_ipv4(ip, port);
    if (s == kTestBadSock) return "";
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + ip + "\r\nConnection: close\r\n\r\n";
    ::send(s, req.data(), static_cast<int>(req.size()), 0);
    std::string resp;
    char buf[4096];
    while (true) {
        int n = ::recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        resp.append(buf, static_cast<size_t>(n));
    }
    test_close_sock(s);
    return resp;
}

class DummyCanvas final : public piko::Canvas {
public:
    int draw_calls = 0;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    bool capture_draws = false;
    std::vector<std::string> drawn_texts;
    void save() override {}
    void restore() override {}
    void set_alpha(float) override {}
    void translate(float, float) override {}
    void scale(float sx, float sy) override { scale_x *= sx; scale_y *= sy; }
    void clip_rounded_rect(piko::Rect, float, float, float, float) override {}
    void fill_rounded_rect(piko::Rect, float, float, float, float, piko::Color) override { ++draw_calls; }
    void fill_rounded_rect_linear_gradient(piko::Rect, float, float, float, float, piko::Point, piko::Point, piko::Color, piko::Color) override { ++draw_calls; }
    void fill_radial_glow(piko::Point, float, piko::Color, piko::Color) override { ++draw_calls; }
    void stroke_rounded_rect(piko::Rect, float, float, float, float, piko::Color, float) override { ++draw_calls; }
    void fill_circle(piko::Point, float, piko::Color) override { ++draw_calls; }
    void stroke_circle(piko::Point, float, piko::Color, float) override { ++draw_calls; }
    void stroke_arc(piko::Point, float, float, float, piko::Color, float) override { ++draw_calls; }
    void draw_line(piko::Point, piko::Point, piko::Color, float) override { ++draw_calls; }
    void fill_heart(piko::Point, float, piko::Color) override { ++draw_calls; }
    bool draw_file_icon(const std::string&, piko::Rect, float) override { return false; }
    bool draw_image_data(uint64_t, const uint8_t*, size_t, piko::Rect, float) override { ++draw_calls; return true; }
    void draw_text(const std::string& t, piko::Rect, float, piko::FontWeight, bool, piko::Color, piko::TextAlign, bool) override {
        ++draw_calls;
        if (capture_draws) drawn_texts.push_back(t);
    }
    float measure_text_width(const std::string& t, float sz, piko::FontWeight, bool) override {
        return static_cast<float>(t.size()) * sz * 0.55f;
    }
    float measure_text_height(const std::string& t, float max_w, float sz, piko::FontWeight, bool) override {
        if (t.empty() || max_w <= 1.0f) return sz * 1.28f;
        float char_w = std::max(4.0f, sz * 0.54f);
        int chars_per_line = std::max(1, static_cast<int>(max_w / char_w));
        int lines = 1;
        int cur = 0;
        for (char c : t) {
            if (c == '\n') {
                ++lines;
                cur = 0;
            } else {
                ++cur;
                if (cur > chars_per_line) {
                    ++lines;
                    cur = 1;
                }
            }
        }
        return std::max(sz * 1.25f, static_cast<float>(lines) * (sz * 1.32f));
    }
};

class DummyPlatform final : public piko::Platform {
public:
    std::string cfg_dir;
    std::string home;
    std::string clipboard;
    uint64_t clip_seq = 1;
    int wake_count = 0;
    int sound_count = 0;
    piko::SoundKind last_sound = piko::SoundKind::Click;

    std::string last_get_url;
    piko::HttpResponse next_get_resp {404, "", "offline"};
    std::string last_post_url;
    std::map<std::string, std::string> last_post_headers;
    std::string last_post_body;
    piko::HttpResponse next_post_resp {404, "", "offline"};

    void wake_ui() override { ++wake_count; }
    void set_animating(bool) override {}
    void play_sound(piko::SoundKind k) override { ++sound_count; last_sound = k; }
    void media_command(
        const std::string& c,
        std::function<void(bool ok, std::string err)> cb = nullptr) override {
        last_media_cmd = c;
        if (cb) cb(media_cmd_ok, media_cmd_err);
    }
    double last_seek_pos = -1.0;
    double last_seek_delta = 0.0;
    void media_seek(
        double pos,
        std::function<void(bool ok, std::string err)> cb = nullptr) override {
        last_seek_pos = pos;
        if (cb) cb(true, "");
    }
    void media_seek_delta(
        double delta,
        std::function<void(bool ok, std::string err)> cb = nullptr) override {
        last_seek_delta = delta;
        if (cb) cb(true, "");
    }
    void query_media_async(bool, std::function<void(piko::MediaInfo)> cb) override {
        cb(next_media_poll);
    }
    bool media_control_trusted() const override { return ax_trusted; }
    void request_media_control_permission() override { ++ax_prompt_count; }
    void http_get_async(const std::string& url, const std::map<std::string, std::string>&, std::function<void(piko::HttpResponse)> cb) override {
        last_get_url = url;
        cb(next_get_resp);
    }
    void http_post_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(piko::HttpResponse)> cb) override {
        last_post_url = url;
        last_post_headers = headers;
        last_post_body = body;
        if (!post_queue.empty()) {
            auto r = post_queue.front();
            post_queue.erase(post_queue.begin());
            cb(r);
            return;
        }
        cb(next_post_resp);
    }
    void http_post_stream_async(
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body,
        std::function<void(const std::string& chunk)> on_chunk,
        std::function<void(int status, const std::string& error_body, const std::string& transport_err)> on_done) override {
        last_post_url = url;
        last_post_headers = headers;
        last_post_body = body;
        piko::HttpResponse r = next_post_resp;
        if (!post_queue.empty()) {
            r = post_queue.front();
            post_queue.erase(post_queue.begin());
        }
        if (r.status >= 200 && r.status < 300) {
            if (!r.body.empty() && on_chunk) {
                on_chunk("data: " + r.body + "\n\n");
            }
            if (on_done) on_done(r.status, "", "");
        } else {
            if (on_done) on_done(r.status, r.body, r.error);
        }
    }
    std::string last_gmail_email;
    std::string last_gmail_pass;
    std::string last_opened_url;
    bool use_custom_gmail = false;
    piko::GmailFetchResult custom_gmail_result;
    void fetch_gmail_counts_async(const std::string& em, const std::string& pw, std::function<void(piko::GmailFetchResult)> cb) override {
        last_gmail_email = piko::sanitize_single_line(em, false);
        last_gmail_pass = piko::sanitize_single_line(pw, true);
        if (use_custom_gmail) {
            cb(custom_gmail_result);
            return;
        }
        piko::GmailFetchResult res;
        res.ok = true;
        res.unread_count = 42;
        res.today_unread = 3;
        res.starred_count = 2;
        res.recent.clear();
        for (int i = 0; i < 10; ++i) {
            piko::MailMessage mm;
            mm.thread_id_hex = (i == 0) ? "18f1234abcd56789" : ("18f1234abcd5679" + std::to_string(i));
            mm.message_id = "<msg" + std::to_string(i + 1) + "@example.com>";
            mm.sender_name = (i == 0) ? "Selin Kaya" : ("Gönderici " + std::to_string(i + 1));
            mm.sender_email = "user" + std::to_string(i + 1) + "@example.com";
            mm.subject = (i == 0) ? "Tasarım onayı hk." : ("Birincil Konu #" + std::to_string(i + 1));
            mm.timestamp_epoch = 1797492000 - i * 1200;
            mm.unread = (i < 3);
            mm.starred = (i == 0);
            res.recent.push_back(std::move(mm));
        }
        cb(std::move(res));
    }
    std::string last_sent_email_to;
    std::string last_sent_file_path;
    bool mock_email_ok = true;
    void send_gmail_attachment_async(
        const std::string&,
        const std::string&,
        const std::string& to_email,
        const std::string&,
        const std::string&,
        const std::string& file_path,
        std::function<void(bool ok, std::string err)> cb) override {
        last_sent_email_to = to_email;
        last_sent_file_path = file_path;
        if (cb) cb(mock_email_ok, mock_email_ok ? "" : "mock_smtp_err");
    }
    int idle_watcher_starts = 0;
    int idle_watcher_stops = 0;
    std::function<void(std::string)> idle_watcher_cb;
    void start_gmail_idle_watcher(const std::string&, const std::string&, std::function<void(std::string)> on_new_mail) override {
        ++idle_watcher_starts;
        idle_watcher_cb = std::move(on_new_mail);
    }
    void stop_gmail_idle_watcher() override {
        ++idle_watcher_stops;
        idle_watcher_cb = nullptr;
    }
    std::string last_uploaded_file;
    void upload_temp_file_async(
        const std::string& file_path,
        std::function<void(bool ok, std::string url, std::string err)> cb) override {
        last_uploaded_file = file_path;
        if (cb) cb(true, "https://litter.catbox.moe/mock123.txt", "");
    }
    int update_hotkeys_calls = 0;
    piko::HotkeyBinding last_hotkeys[piko::kHotkeyCount];
    void update_hotkeys(const piko::HotkeyBinding bindings[piko::kHotkeyCount]) override {
        ++update_hotkeys_calls;
        for (int i = 0; i < piko::kHotkeyCount; ++i) last_hotkeys[i] = bindings[i];
    }
    void discover_most_used_apps_async(std::function<void(std::vector<piko::AppEntry>)> cb) override {
        std::vector<piko::AppEntry> demo;
        demo.push_back(piko::AppEntry{"/Applications/Safari.app", "Safari", 0, 8, 1000, false, false, false});
        demo.push_back(piko::AppEntry{"/Applications/Notes.app", "Notes", 0, 3, 900, false, false, false});
        cb(std::move(demo));
    }
    void pick_application_async(std::function<void(bool, std::string, std::string)> cb) override {
        cb(false, "", "");
    }
    std::string mock_picked_file;
    void pick_file_async(std::function<void(bool, std::string)> cb) override {
        if (!mock_picked_file.empty()) cb(true, mock_picked_file);
        else cb(false, "");
    }
    std::string last_launched_app;
    void launch_application(const std::string& p) override { last_launched_app = p; }
    bool mock_capture_ok = false;
    void capture_window_at(piko::Point, std::function<void(piko::WindowCaptureResult)> cb) override {
        if (mock_capture_ok) {
            cb(piko::WindowCaptureResult{true, "Mock Window", {137, 80, 78, 71, 1, 2, 3, 4}, ""});
        } else {
            cb(piko::WindowCaptureResult{false, "", {}, "dummy"});
        }
    }
    void set_launch_at_login(bool) override {}
    void set_text_input_active(bool) override {}
    std::string get_clipboard_text() override { return clipboard; }
    void set_clipboard_text(const std::string& t) override { clipboard = t; ++clip_seq; }
    uint64_t clipboard_change_count() override { return clip_seq; }
    void open_url(const std::string& u) override { last_opened_url = u; }
    std::string last_revealed_file;
    std::string last_opened_file;
    int lock_screen_calls = 0;
    void reveal_file(const std::string& p) override { last_revealed_file = p; }
    void open_file_safely(const std::string& p) override { last_opened_file = p; }
    void lock_screen() override { ++lock_screen_calls; }
    bool is_fullscreen_app_active() override { return false; }
    bool ax_trusted = true;
    int ax_prompt_count = 0;
    std::string last_media_cmd;
    bool media_cmd_ok = true;
    std::string media_cmd_err;
    piko::MediaInfo next_media_poll;
    std::vector<piko::HttpResponse> post_queue;
    float last_env_w = 0.0f;
    float last_env_h = 0.0f;
    float last_pad = 0.0f;
    int bounds_calls = 0;

    int notify_count = 0;
    std::string last_notify_title;
    std::string last_notify_body;
    void show_notification(const std::string& t, const std::string& b) override {
        ++notify_count;
        last_notify_title = t;
        last_notify_body = b;
    }
    void update_window_bounds(float ew, float eh, float, float, float, float pad, bool) override {
        last_env_w = ew;
        last_env_h = eh;
        last_pad = pad;
        ++bounds_calls;
    }
    void request_redraw() override {}
    void request_quit() override {}
    std::string executable_path() const override { return "/tmp/piko-island"; }
    std::string config_dir() const override { return cfg_dir; }
    std::string home_dir() const override { return home; }
    bool has_notch() const override { return false; }
    bool is_macos() const override { return true; }
    bool online = true;
    float mock_screen_w = 2048.0f;
    float mock_screen_h = 1280.0f;
    bool is_online() const override { return online; }
    void get_screen_size(float& out_w, float& out_h) const override {
        out_w = mock_screen_w;
        out_h = mock_screen_h;
    }
    bool hotkey_bound(piko::HotkeyId) const override { return true; }
    bool mock_hw_ok = false;
    piko::HardwareStats mock_hw_stats;
    bool poll_hwinfo_stats(piko::HardwareStats& out) override {
        if (!mock_hw_ok) {
            out = piko::HardwareStats{};
            return false;
        }
        out = mock_hw_stats;
        return true;
    }
    float mock_volume = 0.65f;
    bool mock_muted = false;
    int set_volume_calls = 0;
    int set_mute_calls = 0;
    bool get_system_volume(float& out_level, bool& out_muted) override {
        out_level = mock_volume;
        out_muted = mock_muted;
        return true;
    }
    void set_system_volume(float level) override {
        mock_volume = std::max(0.0f, std::min(1.0f, level));
        if (mock_volume > 0.005f) mock_muted = false;
        ++set_volume_calls;
    }
    void set_system_mute(bool muted) override {
        mock_muted = muted;
        ++set_mute_calls;
    }
};

void test_json_base64_and_parsers() {
    piko::Json j;
    assert(piko::Json::parse(R"json({"a":1,"b":"hi\n\u0041","c":[true,null,2.5]})json", j));
    assert(j.is_object());
    assert(j.get("a").as_int() == 1);
    assert(j.get("b").as_string() == "hi\nA");

    const uint8_t bytes[5] = {'H', 'e', 'l', 'l', 'o'};
    std::string b64 = piko::base64_encode(bytes, 5);
    assert(b64 == "SGVsbG8=");
    std::vector<uint8_t> dec;
    assert(piko::base64_decode(b64, dec));
    assert(dec.size() == 5 && dec[0] == 'H' && dec[4] == 'o');

    // IMAP search count parser
    assert(piko::parse_imap_search_count("* ESEARCH (TAG \"A3\") UID COUNT 14\r\nA3 OK SEARCH completed\r\n") == 14);
    assert(piko::parse_imap_search_count("* ESEARCH (TAG \"A4\") UID\r\n") == -1);
    assert(piko::parse_imap_search_count("* ESEARCH (TAG \"A4\") UID COUNT 0\r\nA4 OK\r\n") == 0);
    assert(piko::parse_imap_search_count("* SEARCH 12 45 99 108\r\nA3B OK\r\n") == 4);
    assert(piko::parse_imap_search_count("* SEARCH\r\nA3B OK\r\n") == 0);
    assert(piko::parse_imap_search_count("A3 BAD syntax\r\n") == -1);
    assert(piko::parse_imap_search_count("#< CLIXML\r\n<Objs></Objs>* ESEARCH (TAG \"A3\") UID COUNT 7\r\nA3 OK\r\n") == 7);

    assert(piko::sanitize_single_line(" abcd efgh\rijkl mnop\n", true) == "abcdefghijklmnop");
    assert(piko::sanitize_single_line("  AIzaSyTest123 \r\n", false) == "AIzaSyTest123");
    assert(piko::escape_imap_quoted("a\"b\\c") == "a\\\"b\\\\c");

    std::string b64u = piko::base64url_encode(bytes, 5);
    assert(b64u == "SGVsbG8");

    // Browser media parser
    piko::MediaInfo bm;
    assert(piko::parse_browser_media_tab("Google Chrome", "(3) Lumen - Neon Harbor - YouTube", "https://www.youtube.com/watch?v=dQw4w9WgXcQ", bm));
    assert(bm.player == "YouTube" && bm.artist == "Lumen" && bm.title == "Neon Harbor" && bm.is_browser);
    assert(bm.source_url == "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    assert(piko::parse_browser_media_tab("Google Chrome", "Acoustic Mix - YouTube", "https://www.youtube.com/watch?v=abc12345", bm));
    assert(bm.artist.empty() && bm.title == "Acoustic Mix");
    assert(piko::extract_youtube_video_id("https://youtu.be/dQw4w9WgXcQ?t=12") == "dQw4w9WgXcQ");
    assert(piko::extract_youtube_video_id("https://www.youtube.com/shorts/xyz78901?feature=share") == "xyz78901");
    assert(piko::parse_browser_media_tab("Safari", "Song Name \xC2\xB7 Artist Name - Spotify", "https://open.spotify.com/track/1", bm));
    assert(bm.player == "Spotify Web" && bm.title == "Song Name" && bm.artist == "Artist Name");
    assert(!piko::parse_browser_media_tab("Google Chrome", "Google Docs", "https://docs.google.com/document/d/1", bm));
    assert(!piko::map_gmail_error_message("Missing Gmail credentials.", piko::Language::TR).empty());

    // IMAP EXISTS, RFC 2047 decoding, FETCH envelope parser & Gmail URL builders
    assert(piko::parse_imap_exists_count("* 123 EXISTS\r\nA2 OK [READ-ONLY]\r\n") == 123);
    assert(piko::decode_rfc2047_header("=?UTF-8?Q?Merhaba_D=C3=BCnya?= =?UTF-8?B?IPCfmIM=?=") == "Merhaba Dünya \xF0\x9F\x98\x83");
    assert(piko::decode_rfc2047_header("=?ISO-8859-9?Q?=C7a=F0r=FD_=DEi=FEli?=") == "Çağrı Şişli");
    const std::string sample_fetch =
        "* 100 FETCH (UID 500 X-GM-THRID 1810000000000001 FLAGS (\\Seen) INTERNALDATE \"16-Dec-2026 08:15:00 +0000\" BODY[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)] {120}\r\n"
        "From: \"GitHub\" <noreply@github.com>\r\n"
        "Subject: Old message\r\n"
        "Message-ID: <old@github.com>\r\n\r\n)\r\n"
        "* 101 FETCH (UID 501 X-GM-THRID 255 FLAGS (\\Flagged) INTERNALDATE \"17-Dec-2026 12:30:00 +0300\" BODY[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)] {160}\r\n"
        "From: =?UTF-8?Q?Ay=C5=9Fe_Y=C4=B1lmaz?= <ayse@example.com>\r\n"
        "Subject: =?UTF-8?Q?Toplant=C4=B1?=\r\n"
        " =?UTF-8?Q?_notlar=C4=B1?=\r\n"
        "Message-ID: <new-1@example.com>\r\n\r\n)\r\n"
        "A6 OK Success\r\n";
    auto msgs = piko::parse_imap_fetch_messages(sample_fetch);
    assert(msgs.size() == 2);
    assert(msgs[0].thread_id_hex == "ff");
    assert(msgs[0].sender_name == "Ayşe Yılmaz" && msgs[0].sender_email == "ayse@example.com");
    assert(msgs[0].subject == "Toplantı notları");
    assert(msgs[0].unread && msgs[0].starred && msgs[0].timestamp_epoch > msgs[1].timestamp_epoch);
    assert(msgs[1].sender_name == "GitHub" && !msgs[1].unread && !msgs[1].starred);
    assert(piko::build_gmail_message_url("u@gmail.com", msgs[0]) ==
           "https://mail.google.com/mail/?authuser=u%40gmail.com#all/ff");
    piko::MailMessage fallback_msg;
    fallback_msg.message_id = "<abc@x.com>";
    assert(piko::build_gmail_message_url("u@gmail.com", fallback_msg) ==
           "https://mail.google.com/mail/?authuser=u%40gmail.com#search/rfc822msgid%3A%3Cabc%40x.com%3E");
    piko::MailMessage empty_msg;
    assert(piko::build_gmail_message_url("", empty_msg) == "https://mail.google.com/mail/#inbox");

    // IMAP UID SEARCH tail IDs & 10-message FETCH cap
    auto tail_ids = piko::parse_imap_search_tail_ids(
        "* SEARCH 105 101 112 103 108\r\n* SEARCH 110 112 102 104 106 107 109 111\r\nA6A OK\r\n", 10);
    assert(tail_ids.size() == 10);
    assert(tail_ids.front() == 103 && tail_ids.back() == 112);
    assert(piko::parse_imap_search_tail_ids("* SEARCH\r\nA6A OK\r\n", 10).empty());
    assert(piko::parse_imap_search_tail_ids("* SEARCH 1 2 3\r\n", 0).empty());

    std::string fetch_12;
    for (int i = 1; i <= 12; ++i) {
        char hdr[256];
        std::snprintf(hdr, sizeof(hdr),
                      "* %d FETCH (UID %d X-GM-THRID %d FLAGS () INTERNALDATE \"%02d-Dec-2026 10:00:00 +0000\" "
                      "BODY[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)] {90}\r\n"
                      "From: Sender %d <s%d@example.com>\r\nSubject: Topic %d\r\nMessage-ID: <m%d@ex.com>\r\n\r\n)\r\n",
                      i, 1000 + i, 500 + i, i, i, i, i, i);
        fetch_12 += hdr;
    }
    fetch_12 += "A6F OK Success\r\n";
    auto msgs10 = piko::parse_imap_fetch_messages(fetch_12, 10);
    assert(msgs10.size() == 10);
    assert(msgs10.front().subject == "Topic 12");
    assert(msgs10.back().subject == "Topic 3");
    assert(msgs10.front().timestamp_epoch > msgs10.back().timestamp_epoch);

    // Gemini long error (>96 chars) not truncated prematurely
    std::string long_msg(180, 'x');
    std::string err_json = std::string(R"json({"error":{"message":")json") + long_msg + R"json("}})json";
    assert(piko::parse_api_error_message(400, err_json, "") == long_msg);

    // Gemini request & response parser
    std::vector<piko::ChatMessage> hist = {
        {true, "Hi", ""},
        {false, "Hello!", ""}
    };
    std::string gbody = piko::build_gemini_request_body(hist, "What is this?", "AAAA", "gemini-4-hydrogen");
    piko::Json gj;
    assert(piko::Json::parse(gbody, gj));
    assert(gj.get("contents").as_array().size() == 3);
    assert(gj.get("generationConfig").get("maxOutputTokens").as_int() == 2048);
    assert(gj.get("generationConfig").get("thinkingConfig").get("thinkingLevel").as_string() == "LOW");

    piko::Json gj_lite;
    assert(piko::Json::parse(piko::build_gemini_request_body(hist, "Hi", "", "gemini-3.5-flash-lite"), gj_lite));
    assert(gj_lite.get("generationConfig").get("thinkingConfig").get("thinkingLevel").as_string() == "MINIMAL");

    piko::Json gj_omit;
    assert(piko::Json::parse(piko::build_gemini_request_body(hist, "Hi", "", ""), gj_omit));
    assert(gj_omit.get("generationConfig").get("thinkingConfig").is_null());

    std::string ans, err;
    assert(piko::parse_gemini_response(
        200,
        R"json({"candidates":[{"content":{"parts":[{"thought":true,"text":"thinking"},{"text":"Final answer"}]}}]})json",
        ans, err));
    assert(ans == "Final answer");
    assert(!piko::parse_gemini_response(
        400,
        R"json({"error":{"message":"API key not valid."}})json",
        ans, err));
    assert(err == "API key not valid.");

    auto c_col = piko::classify_clip_text("#FF9F0A", 100);
    assert(c_col.kind == piko::ClipKind::Colour);

    // v3 scaling, top offset, HSV color & Open-Meteo 5-day parser
    assert(piko::top_offset_px_for_mode(0) == 0.0f);
    assert(piko::top_offset_px_for_mode(1) == 2.0f);
    assert(piko::top_offset_px_for_mode(2) == 6.0f);
    assert(piko::top_offset_px_for_mode(3) == 12.0f);
    assert(piko::top_offset_px_for_mode(4) == 32.0f);
    assert(piko::top_offset_px_for_mode(5) == 32.0f);
    assert(piko::scale_factor_for_3step(0) == 1.0f);
    assert(piko::scale_factor_for_3step(1) == 1.5f);
    assert(piko::scale_factor_for_3step(2) == 2.0f);
    assert(piko::scale_factor_for_idle_y(0) == 1.0f);
    assert(piko::scale_factor_for_idle_y(1) == 1.15f);
    assert(piko::scale_factor_for_idle_y(2) == 1.25f);
    assert(piko::scale_factor_for_tab_4step(0) == 0.75f);
    assert(piko::scale_factor_for_tab_4step(1) == 1.0f);
    assert(piko::scale_factor_for_tab_4step(2) == 1.25f);
    assert(piko::scale_factor_for_tab_4step(3) == 1.50f);
    assert(piko::scale_factor_for_tab_4step(4) == 1.15f);

    assert(piko::sanitize_apps_max_count(1) == 8);
    assert(piko::sanitize_apps_max_count(8) == 8);
    assert(piko::sanitize_apps_max_count(11) == 12);
    assert(piko::sanitize_apps_max_count(16) == 16);
    assert(piko::sanitize_apps_max_count(99) == 16);
    {
        int order[10] = {0, 0, 11, -3, 5, 5, 2, 2, 2, 2};
        piko::sanitize_tab_order(order);
        bool seen[11] = {};
        for (int i = 0; i < 10; ++i) {
            assert(order[i] >= 0 && order[i] <= 10 && order[i] != static_cast<int>(piko::ExpandedTab::Modes));
            assert(!seen[order[i]]);
            seen[order[i]] = true;
        }
        assert(order[0] == 0);
    }

    piko::AppState sc_s;
    sc_s.mode = piko::IslandMode::Expanded;
    sc_s.active_tab = piko::ExpandedTab::Home;
    sc_s.screen_w = 900.0f;
    sc_s.screen_h = 700.0f;
    sc_s.settings.tab_scale_mode[0] = 3; // 1.50x of 700 = 1050 > 900-64
    float cw = 0, ch = 0, cr = 0;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw <= 900.0f - 64.0f + 1.0f);

    sc_s.screen_w = 2400.0f;
    sc_s.screen_h = 1500.0f;
    sc_s.active_tab = piko::ExpandedTab::Piko;
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] = 2; // 1.25x of 780x382 -> 975x478
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 975.0f && ch == 478.0f);
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] = 3; // 1.50x -> 1170x573
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 1170.0f && ch == 573.0f);
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] = 0; // 0.75x -> 585x287
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 585.0f && ch == 287.0f);

    sc_s.active_tab = piko::ExpandedTab::Mail;
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Mail)] = 2; // 1.25x of 780x368 -> 975x460
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 975.0f && ch == 460.0f);
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Mail)] = 4; // 1.15x of 780x368 -> 897x423
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 897.0f && ch == 423.0f);

    sc_s.active_tab = piko::ExpandedTab::Apps;
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Apps)] = 1; // 1.0x
    sc_s.settings.apps_max_count = 8;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 740.0f && ch == 286.0f);
    sc_s.settings.apps_max_count = 12;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 740.0f && ch == 346.0f);
    sc_s.settings.apps_max_count = 16;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 740.0f && ch == 410.0f);

    sc_s.mode = piko::IslandMode::Idle;
    sc_s.settings.hw_show_island = false;
    sc_s.settings.show_spotlight_button = false;
    sc_s.settings.top_offset_mode = 1;
    sc_s.settings.idle_scale_x_mode = 1; // 1.5x * 86 = 129
    sc_s.settings.idle_scale_y_mode = 1; // 1.15x * 26 = 29.9 -> round 30
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 129.0f && ch == 30.0f);
    sc_s.settings.idle_scale_y_mode = 2; // 1.25x * 26 = 32.5 -> round 33
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 129.0f && ch == 33.0f);

    const std::string om_json = R"json({
        "current":{"temperature_2m":19.4,"apparent_temperature":18.1,"relative_humidity_2m":64,"wind_speed_10m":15.2,"weather_code":2},
        "daily":{
            "time":["2026-12-17","2026-12-18","2026-12-19","2026-12-20","2026-12-21"],
            "weather_code":[2,0,61,3,95],
            "temperature_2m_max":[20.2,22.4,16.8,14.5,13.9],
            "temperature_2m_min":[11.1,12.3,10.2,8.4,7.5],
            "precipitation_probability_max":[20,5,85,30,90]
        }
    })json";
    piko::WeatherInfo winfo;
    assert(piko::parse_open_meteo_forecast(om_json, "Istanbul", "Turkey", piko::Language::TR, winfo));
    assert(winfo.loaded && winfo.current_temp == 19 && winfo.feels_like == 18 && winfo.humidity == 64 && winfo.wind_kmh == 15);
    assert(winfo.daily.size() == 5 && winfo.daily[0].day_label_tr == "Bugün" && winfo.daily[2].precip_prob == 85);

    // v5.0 fresh Settings defaults
    {
        piko::Settings def;
        assert(!def.sound_enabled && !def.quiet_mode && !def.hw_show_cpu_temp && def.hover_to_expand && def.weather_enabled);
        assert(def.hide_in_games && def.launch_at_login);
        assert(def.language == piko::Language::EN && !def.language_chosen);
        assert(def.top_offset_mode == 1 && def.top_offset_px == 2 && def.idle_scale_x_mode == 1 && def.idle_scale_y_mode == 1);
        assert(def.home_look == piko::HomeLook::SwissRail);
        assert(def.hw_show_island && def.hw_on_left && def.hw_show_cpu_usage && def.hw_show_gpu_usage && def.hw_show_gpu_temp);
        assert(def.apps_max_count == 12);
        for (int i = 0; i < 10; ++i) assert(def.tab_order[i] == piko::kDefaultTabOrder[i]);
        for (int i = 0; i < 12; ++i) {
            int expected = (i == static_cast<int>(piko::ExpandedTab::Piko))
                               ? 2
                               : ((i == static_cast<int>(piko::ExpandedTab::Mail)) ? 4 : 1);
            assert(def.tab_scale_mode[i] == expected);
        }
        assert(def.ai_provider == piko::AiProvider::Gemini && def.api_key.empty());
        assert(def.ai_model == "gemini-3.5-flash-lite");
        assert(def.weather_city == "Adana");
    }

    // v4.0.0 13-language i18n coverage
    for (int li = 0; li < piko::kLanguageCount; ++li) {
        piko::Language lg = static_cast<piko::Language>(li);
        const char* code = piko::language_code(lg);
        assert(code && *code);
        assert(piko::language_from_code(code) == lg);
        assert(*piko::language_native_name(lg) != '\0');
        assert(*piko::language_short_code(lg) != '\0');
        for (int wd = 0; wd < 7; ++wd) {
            assert(*piko::weekday_short(lg, wd) != '\0');
            assert(*piko::weekday_initial(lg, wd) != '\0');
        }
        for (int m = 0; m < 12; ++m) {
            assert(*piko::month_short(lg, m) != '\0');
        }
        for (int t = 0; t < 12; ++t) {
            assert(*piko::tab_label_i18n(static_cast<piko::ExpandedTab>(t), lg) != '\0');
        }
        assert(!piko::format_date_short(lg, 4, 17, 11).empty());
        assert(*piko::translate_ui(lg, "Save & Sync") != '\0');
        assert(*piko::translate_ui(lg, "Offline") != '\0');
    }
    assert(std::string(piko::tab_label_i18n(piko::ExpandedTab::Clips, piko::Language::DE)) == "Ablage");
    assert(std::string(piko::tab_label_i18n(piko::ExpandedTab::Tray, piko::Language::DE)) == "Fach");
}

void test_persistence_and_migration() {
    fs::path tmp = fs::temp_directory_path() / "piko_v3_persist_dir";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);

    // Missing config.json -> language_chosen == false, fresh v4 defaults
    piko::Settings missing_cfg = piko::load_settings(tmp.string());
    assert(!missing_cfg.language_chosen && missing_cfg.weather_city == "Adana");

    // Migrate old default empty-key OpenAI config -> Gemini (3.5 Flash-Lite)
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"openai","api_key":"","ai_model":"gpt-4o-mini"})json",
                          false);
    piko::Settings loaded = piko::load_settings(tmp.string());
    assert(loaded.language_chosen);
    assert(loaded.ai_provider == piko::AiProvider::Gemini);
    assert(loaded.ai_model == "gemini-3.5-flash-lite");

    // Force any Gemini model & verify v5->v6 HomeLook curation migration (removed look 6 -> SwissRail 0, old look 14 -> Orbit 5)
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"gemini","api_key":"AQ.Test","ai_model":"gemini-2.5-flash","home_look":6,"accent_theme":3,"surface_theme":2,"use_custom_accent":true})json",
                          false);
    piko::Settings migrated = piko::load_settings(tmp.string());
    assert(migrated.api_key == "AQ.Test");
    assert(migrated.ai_model == "gemini-3.5-flash-lite");
    assert(migrated.home_look == piko::HomeLook::SwissRail);

    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"gemini","api_key":"AQ.Test","ai_model":"gemini-4-hydrogen"})json",
                          false);
    assert(piko::load_settings(tmp.string()).ai_model == "gemini-3.5-flash-lite");

    // v2->v6 top_offset_mode & curated HomeLook migration (old 14 -> Orbit 5, old 11 -> Cinema 4)
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"gemini","top_offset_mode":1,"home_look":14})json",
                          false);
    piko::Settings v2_mig1 = piko::load_settings(tmp.string());
    assert(v2_mig1.top_offset_mode == 2); // old 6px (1) -> new 6px (2)
    assert(v2_mig1.home_look == piko::HomeLook::Orbit);

    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"config_version":3,"top_offset_mode":1,"expanded_scale_mode":2,"idle_scale_x_mode":1,"idle_scale_y_mode":2,"piko_size_mode":2,"mail_size_mode":0,"use_custom_accent":true,"custom_accent_rgb":"#38BDF8","custom_accent_hue":0.55})json",
                          false);
    piko::Settings v3_to_v4 = piko::load_settings(tmp.string());
    assert(v3_to_v4.language_chosen && !v3_to_v4.hover_to_expand);
    assert(v3_to_v4.top_offset_mode == 1);
    assert(v3_to_v4.idle_scale_x_mode == 1 && v3_to_v4.idle_scale_y_mode == 2);
    assert(v3_to_v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Home)] == 3);
    assert(v3_to_v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] == 3);
    assert(v3_to_v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Mail)] == 1);
    for (int i = 0; i < 10; ++i) {
        assert(v3_to_v4.tab_order[i] != static_cast<int>(piko::ExpandedTab::Modes));
    }

    // v6 -> v7 idle_scale_y_mode migration: old 1 (1.25x) -> 2 (new 1.25x)
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"config_version":6,"idle_scale_y_mode":1,"sound_enabled":true,"hw_show_cpu_temp":true})json",
                          false);
    {
        piko::Settings v6_mig = piko::load_settings(tmp.string());
        assert(v6_mig.idle_scale_y_mode == 2);
        assert(!v6_mig.sound_enabled && !v6_mig.hw_show_cpu_temp);
    }

    // v7 round-trip persistence (glass_theme, hw_*, home_look, apps_max_count, tab_order[10], tab_scale_mode incl. 1.15x, language, top_offset_px, hotkeys)
    piko::Settings v4 = v3_to_v4;
    v4.language = piko::Language::JA;
    v4.language_chosen = true;
    v4.home_look = piko::HomeLook::Orbit;
    v4.glass_theme = piko::GlassTheme::Cream; // theme picker removed: always normalized to Titanium on load
    v4.idle_scale_y_mode = 1; // 1.15x
    v4.hw_show_island = true;
    v4.hw_on_left = true;
    v4.hw_show_gpu_usage = false;
    v4.hw_show_cpu_temp = true; // removed: normalized to false
    v4.sound_enabled = true;    // removed: normalized to false
    v4.top_offset_px = 24;
    v4.top_offset_mode = 4;
    v4.apps_max_count = 16;
    v4.hotkeys[1] = piko::HotkeyBinding{piko::kModCtrl | piko::kModShift, 'K'};
    int orig0 = v4.tab_order[0], orig1 = v4.tab_order[1];
    std::swap(v4.tab_order[0], v4.tab_order[1]);
    v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Weather)] = 0;
    v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Apps)] = 3;
    v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Mail)] = 4; // 1.15x
    piko::save_settings(tmp.string(), v4);
    piko::Settings v4_loaded = piko::load_settings(tmp.string());
    assert(v4_loaded.language == piko::Language::JA && v4_loaded.language_chosen);
    assert(v4_loaded.home_look == piko::HomeLook::Orbit);
    assert(v4_loaded.glass_theme == piko::GlassTheme::Titanium);
    assert(v4_loaded.idle_scale_y_mode == 1);
    assert(v4_loaded.hw_show_island && v4_loaded.hw_on_left && !v4_loaded.hw_show_gpu_usage && !v4_loaded.hw_show_cpu_temp);
    assert(!v4_loaded.sound_enabled);
    assert(v4_loaded.top_offset_px == 24);
    assert(v4_loaded.apps_max_count == 16);
    assert(v4_loaded.tab_order[0] == orig1 && v4_loaded.tab_order[1] == orig0);
    assert(v4_loaded.hotkeys[1].mods == (piko::kModCtrl | piko::kModShift) && v4_loaded.hotkeys[1].vk == 'K');
    assert(v4_loaded.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Weather)] == 0);
    assert(v4_loaded.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Apps)] == 3);
    assert(v4_loaded.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Mail)] == 4);
    v4.language = piko::Language::PT_BR;
    piko::save_settings(tmp.string(), v4);
    assert(piko::load_settings(tmp.string()).language == piko::Language::PT_BR);

    loaded.api_key = "AIzaTestKey";
    loaded.gmail_email = "user@gmail.com";
    loaded.gmail_app_password = "abcdefghijklmnop";
    assert(piko::save_settings(tmp.string(), loaded));
    piko::Settings reloaded = piko::load_settings(tmp.string());
    assert(reloaded.api_key == "AIzaTestKey");
    assert(reloaded.gmail_email == "user@gmail.com");
    assert(reloaded.gmail_app_password == "abcdefghijklmnop");

    std::vector<piko::AppEntry> apps = {
        {"/Applications/Safari.app", "Safari", 4, 9, 12345, true, false, true}
    };
    assert(piko::save_apps(tmp.string(), apps));
    auto apps2 = piko::load_apps(tmp.string());
    assert(apps2.size() == 1 && apps2[0].pinned && apps2[0].launch_count == 4);

    auto wav = piko::generate_sound_wav(piko::SoundKind::Done);
    assert(wav.size() > 44 && wav[0] == 'R' && wav[3] == 'F');

    piko::Spring sp;
    sp.snap(86.0f);
    sp.target = 700.0f;
    for (int i = 0; i < 180; ++i) sp.step(1.0f / 60.0f);
    assert(sp.settled() && std::fabs(sp.value - 700.0f) < 0.5f);

    for (float step_dt : {1.0f / 60.0f, 0.05f}) {
        piko::Spring sp2;
        sp2.snap(86.0f);
        sp2.target = 1170.0f;
        for (int i = 0; i < 120; ++i) {
            sp2.step(step_dt);
            assert(sp2.value <= 1170.01f);
        }
        assert(sp2.settled() && std::fabs(sp2.value - 1170.0f) < 0.5f);
    }

    // Chat session persistence round-trip & new i18n keys across all 13 languages
    {
        std::vector<piko::ChatSession> cs_out = {
            {1, "First Chat", {{true, "Hello", ""}, {false, "World", ""}}, "", "", "Hydrogen 4", 0.0f, 0.0f, true, false, false, 1},
            {2, "Second Chat", {{true, "Ping", ""}}, "draft", "", "", 0.0f, 0.0f, true, false, true, 2},
        };
        assert(piko::save_chats(tmp.string(), cs_out, 1));
        std::vector<piko::ChatSession> cs_in;
        int loaded_idx = -1;
        piko::load_chats(tmp.string(), cs_in, loaded_idx);
        assert(cs_in.size() == 2 && loaded_idx == 1);
        assert(cs_in[0].title == "First Chat" && cs_in[0].messages.size() == 2);
        assert(cs_in[1].title == "Second Chat" && cs_in[1].messages.size() == 1);
        for (int li = 0; li < piko::kLanguageCount; ++li) {
            auto lang = static_cast<piko::Language>(li);
            assert(std::string(piko::translate_ui(lang, "Chat", "Sohbet")).size() > 0);
            assert(std::string(piko::translate_ui(lang, "Piko replied", "Piko yanıtladı")).size() > 0);
            assert(std::string(piko::translate_ui(lang, "Copied", "Kopyalandı")).size() > 0);
        }
    }

    fs::remove_all(tmp, ec);
}

piko::Point find_hit_center(const piko::AppState& st, DummyCanvas& dc, piko::HitAction action, int param = -1) {
    float w = 0, h = 0, r = 0;
    piko::AppState copy = st;
    piko::compute_target_geometry(copy, w, h, r);
    copy.width_spring.snap(w);
    copy.height_spring.snap(h);
    copy.radius_spring.snap(r);
    std::vector<piko::HitRegion> hits;
    piko::draw_island(dc, copy, w + 56.0f, h + 42.0f, 28.0f, &hits);
    for (const auto& hreg : hits) {
        if (hreg.action == action && (param < 0 || hreg.param == param)) {
            return piko::Point{hreg.rect.x + hreg.rect.w * 0.5f, hreg.rect.y + hreg.rect.h * 0.5f};
        }
    }
    std::fprintf(stderr, "Missing HitRegion: action=%d param=%d mode=%d tab=%d stab=%d onboard=%d hits=%zu\n",
                 static_cast<int>(action), param, static_cast<int>(copy.mode),
                 static_cast<int>(copy.active_tab), static_cast<int>(copy.settings_tab),
                 copy.show_language_onboarding ? 1 : 0, hits.size());
    assert(false && "Expected HitRegion not found");
    return {};
}

piko::Point render_and_find_hit(piko::AppController& ctrl, DummyCanvas& dc, piko::HitAction action, int param = -1) {
    float w = 0, h = 0, r = 0;
    piko::AppState st = ctrl.snapshot();
    piko::compute_target_geometry(st, w, h, r);
    ctrl.render(dc, w + 56.0f, h + 42.0f);
    return find_hit_center(st, dc, action, param);
}

void test_controller_features_and_hitboxes() {
    fs::path tmp = fs::temp_directory_path() / "piko_v3_ctrl_dir";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / "my_folder" / "sub");

    DummyPlatform plat;
    plat.cfg_dir = tmp.string();
    plat.home = tmp.string();

    piko::AppController ctrl(&plat);
    ctrl.init();
    DummyCanvas dc;

    // First-run language onboarding: opens expanded at 740x324, blocks leave/Esc/toggle collapse
    {
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().show_language_onboarding);
        assert(ctrl.snapshot().opened_by_keyboard);
        float ow = 0, oh = 0, orad = 0;
        piko::compute_target_geometry(ctrl.snapshot(), ow, oh, orad);
        assert(ow == 740.0f && oh == 324.0f);

        ctrl.on_mouse_leave();
        for (int i = 0; i < 40; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().show_language_onboarding && ctrl.snapshot().mode == piko::IslandMode::Expanded);

        ctrl.on_key_special(3, false); // Esc
        assert(ctrl.snapshot().show_language_onboarding && ctrl.snapshot().mode == piko::IslandMode::Expanded);

        ctrl.toggle_expand();
        assert(ctrl.snapshot().show_language_onboarding && ctrl.snapshot().mode == piko::IslandMode::Expanded);

        piko::Point pt_en = render_and_find_hit(ctrl, dc, piko::HitAction::SelectLanguage, static_cast<int>(piko::Language::EN));
        ctrl.on_mouse_up(pt_en, pt_en);
        assert(!ctrl.snapshot().show_language_onboarding);
        assert(ctrl.snapshot().settings.language_chosen);
        assert(ctrl.snapshot().settings.language == piko::Language::EN);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Home);
        assert(ctrl.snapshot().opened_by_keyboard);
        assert(piko::load_settings(tmp.string()).language_chosen);
    }

    // Verify v5.0 default compact 1.5x x 1.15x + hardware mini-island on left, then reset to compact-1x for legacy regressions
    {
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(plat.last_env_h == 30.0f && plat.last_env_w > 240.0f);

        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_hw0 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Hardware));
        ctrl.on_mouse_up(pt_hw0, pt_hw0);
        piko::Point pt_hwtog0 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleHwSetting, 0);
        ctrl.on_mouse_up(pt_hwtog0, pt_hwtog0);
        assert(!ctrl.snapshot().settings.hw_show_island);

        piko::Point pt_sz0 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Size));
        ctrl.on_mouse_up(pt_sz0, pt_sz0);
        piko::Point pt_dw = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSizeDropdown, 100);
        ctrl.on_mouse_up(pt_dw, pt_dw);
        piko::Point pt_ix1 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectIdleScaleX, 0);
        ctrl.on_mouse_up(pt_ix1, pt_ix1);
        assert(ctrl.snapshot().settings.idle_scale_x_mode == 0);
        assert(ctrl.snapshot().open_size_dropdown == -1);
        piko::Point pt_dh = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSizeDropdown, 101);
        ctrl.on_mouse_up(pt_dh, pt_dh);
        piko::Point pt_iy1 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectIdleScaleY, 0);
        ctrl.on_mouse_up(pt_iy1, pt_iy1);
        assert(ctrl.snapshot().settings.idle_scale_y_mode == 0);

        piko::Point pt_gen0 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen0, pt_gen0);
        piko::Point pt_hov0 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 2);
        ctrl.on_mouse_up(pt_hov0, pt_hov0);
        assert(!ctrl.snapshot().settings.hover_to_expand);
        piko::Point pt_hg0 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 3);
        ctrl.on_mouse_up(pt_hg0, pt_hg0);
        assert(!ctrl.snapshot().settings.hide_in_games);
        piko::Point pt_sb0 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 7);
        ctrl.on_mouse_up(pt_sb0, pt_sb0);
        assert(!ctrl.snapshot().settings.show_spotlight_button);

        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(plat.last_env_w == 86.0f && plat.last_env_h == 26.0f);
    }

    // Drag enter -> DropTarget -> leave -> Idle
    ctrl.on_file_drag_enter(2);
    assert(ctrl.snapshot().mode == piko::IslandMode::DropTarget);
    float w = 0, h = 0, r = 0;
    piko::compute_target_geometry(ctrl.snapshot(), w, h, r);
    assert(w == 340.0f && h == 104.0f);
    ctrl.on_file_drag_leave();
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

    // Drop a file into Tray -> auto-starts QR share server & generates QR matrix
    {
        std::string sample_file = (tmp / "share_me.txt").string();
        piko::write_text_file(sample_file, "Hello Phone QR!", false);
        ctrl.on_files_dropped({sample_file});
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Tray);
        assert(ctrl.snapshot().tray.has_file);
        assert(ctrl.snapshot().tray.file_name == "share_me.txt");
        assert(ctrl.snapshot().tray.qr_active);
        assert(!ctrl.snapshot().tray.qr_url.empty());
        assert(ctrl.snapshot().tray.qr_size >= 21);
        assert(ctrl.snapshot().tray.qr_modules.size() ==
               static_cast<size_t>(ctrl.snapshot().tray.qr_size * ctrl.snapshot().tray.qr_size));

        // Switch to Email mode (param 1: 0=Wi-Fi QR, 1=Email) -> edit recipient
        piko::Point pt_em = render_and_find_hit(ctrl, dc, piko::HitAction::TraySetMode, 1);
        ctrl.on_mouse_up(pt_em, pt_em);
        assert(ctrl.snapshot().tray.mode == piko::TrayShareMode::Email);
        piko::Point pt_to = render_and_find_hit(ctrl, dc, piko::HitAction::TrayEditEmailTo);
        ctrl.on_mouse_up(pt_to, pt_to);
        plat.set_clipboard_text("phone@example.com");
        ctrl.on_key_special(5, true);
        assert(ctrl.snapshot().tray.email_to == "phone@example.com");

        // Music controls: smooth draggable timeline scrubber + post-drag advance (-10s/+10s removed)
        piko::MediaInfo m;
        m.active = true;
        m.playing = true;
        m.title = "Test Track";
        m.artist = "Artist";
        m.player = "Spotify";
        m.elapsed_sec = 45.0;
        m.duration_sec = 200.0;
        plat.next_media_poll = m;
        ctrl.on_media_update(m);
        piko::Point pt_mus = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Music));
        ctrl.on_mouse_up(pt_mus, pt_mus);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_st = render_and_find_hit(ctrl, dc, piko::HitAction::MediaSeekTrack, 0);
        ctrl.on_mouse_down(pt_st);
        ctrl.on_mouse_move(pt_st);
        ctrl.on_mouse_up(pt_st, pt_st);
        assert(plat.last_seek_pos > 90.0 && plat.last_seek_pos < 110.0);
        double dropped_pos = ctrl.snapshot().media.elapsed_sec;
        // Stale poll immediately after drag must NOT snap position backwards
        ctrl.on_media_update(m);
        assert(std::fabs(ctrl.snapshot().media.elapsed_sec - dropped_pos) < 0.1);
        // Second ticks must advance scrubber smoothly from dropped position
        ctrl.on_second_tick();
        ctrl.on_second_tick();
        assert(ctrl.snapshot().media.elapsed_sec >= dropped_pos + 1.9);
        assert(ctrl.snapshot().music_thumb_spring.target > static_cast<float>(dropped_pos / 200.0));
        plat.next_media_poll = piko::MediaInfo{};
        ctrl.on_media_update(piko::MediaInfo{});

        // Return to Tray & Clear tray stops QR server and resets state
        piko::Point pt_tr = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Tray));
        ctrl.on_mouse_up(pt_tr, pt_tr);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_clr = render_and_find_hit(ctrl, dc, piko::HitAction::ClearTray);
        ctrl.on_mouse_up(pt_clr, pt_clr);
        assert(!ctrl.snapshot().tray.has_file && !ctrl.snapshot().tray.qr_active);
    }

    // Collapse -> Idle click should expand immediately
    ctrl.toggle_expand();
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    ctrl.render(dc, 86.0f + 56.0f, 26.0f + 42.0f);
    ctrl.on_mouse_down({65.0f, 16.0f});
    ctrl.on_mouse_up({65.0f, 16.0f}, {65.0f, 16.0f});
    assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);

    // Minimized Timer & Stopwatch geometry
    ctrl.on_hotkey(piko::HotkeyId::ToggleStopwatch);
    for (int i = 0; i < 30; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().stopwatch.running);
    assert(ctrl.snapshot().stopwatch.elapsed_sec > 0.4);
    ctrl.toggle_expand(); // collapse while stopwatch running
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    piko::compute_target_geometry(ctrl.snapshot(), w, h, r);
    assert(w == 102.0f && h == 28.0f);
    ctrl.on_hotkey(piko::HotkeyId::ToggleStopwatch); // stop stopwatch so baseline Idle width is 86px
    assert(!ctrl.snapshot().stopwatch.running);

    // Nav bar hitboxes: all 11 tabs + Settings on scaled expanded shell
    ctrl.toggle_expand();
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    piko::Point pt_apps = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Apps));
    ctrl.on_mouse_up(pt_apps, pt_apps);
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Apps);
    piko::Point pt_wthr = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Weather));
    ctrl.on_mouse_up(pt_wthr, pt_wthr);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Weather);

    // Gemini SSE chat via header x-goog-api-key (NOT in URL query string)
    {
        ctrl.open_settings();
    }
    plat.next_post_resp = piko::HttpResponse{
        200,
        R"json({"candidates":[{"content":{"parts":[{"text":"Merhaba from Gemini"}]}}]})json",
        ""};
    // Simulate typing API key via Settings UI flow -> switch to PikoAI -> EditApiKey -> Paste -> Save
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    piko::Point pt_ai = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::PikoAI));
    ctrl.on_mouse_up(pt_ai, pt_ai);
    piko::Point pt_key = render_and_find_hit(ctrl, dc, piko::HitAction::EditApiKey);
    ctrl.on_mouse_up(pt_key, pt_key);
    plat.set_clipboard_text("AIzaMockKey\n");
    ctrl.on_key_special(5, true); // Paste auto-saves!
    assert(piko::load_settings(tmp.string()).api_key == "AIzaMockKey");

    // Verify Gemini is locked to gemini-3.5-flash-lite (no other Gemini presets)
    assert(ctrl.snapshot().settings.ai_model == "gemini-3.5-flash-lite");

    // Switch to Piko tab, type prompt, press Enter (SSE streaming with Gemini 3.5 Flash-Lite)
    piko::Point pt_piko = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
    ctrl.on_mouse_up(pt_piko, pt_piko);
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Piko);
    ctrl.on_key_char("Hello");
    ctrl.on_key_special(2, false);
    assert(plat.last_post_url.find("generativelanguage.googleapis.com") != std::string::npos);
    assert(plat.last_post_url.find("gemini-3.5-flash-lite:streamGenerateContent?alt=sse") != std::string::npos);
    assert(plat.last_post_url.find("AIzaMockKey") == std::string::npos);
    assert(plat.last_post_headers["x-goog-api-key"] == "AIzaMockKey");
    assert(ctrl.snapshot().chat.messages.size() == 2);
    assert(ctrl.snapshot().chat.messages.back().text == "Merhaba from Gemini");
    assert(plat.notify_count == 1);
    assert(!plat.last_notify_title.empty() && !plat.last_notify_body.empty());

    // Long scrollable Piko chat + Up/Down/Page scroll + NewChat reset
    std::string chat_body;
    for (int li = 1; li <= 34; ++li) {
        if (li > 1) chat_body += "\\n";
        chat_body += "Satir " + std::to_string(li) + " - bu uzun yanit 2x ve 3x boyutlarda bile kaydirma cubugunu acar.";
    }
    plat.next_post_resp = piko::HttpResponse{
        200,
        std::string(R"json({"candidates":[{"content":{"parts":[{"text":")json") + chat_body + R"json("}]}}]})json",
        ""};
    ctrl.on_key_char("Uzun test");
    ctrl.on_key_special(2, false);
    {
        float pw = 0, ph = 0, pr = 0;
        piko::compute_target_geometry(ctrl.snapshot(), pw, ph, pr);
        ctrl.render(dc, pw + 56.0f, ph + 42.0f);
    }
    assert(ctrl.snapshot().chat.max_scroll_y > 10.0f);
    assert(ctrl.snapshot().chat.auto_scroll_bottom);
    float max_sc = ctrl.snapshot().chat.max_scroll_y;
    assert(std::fabs(ctrl.snapshot().chat.scroll_y - max_sc) < 1.0f);
    ctrl.on_scroll(60.0f);
    assert(!ctrl.snapshot().chat.auto_scroll_bottom);
    assert(ctrl.snapshot().chat.scroll_y < max_sc);
    float sc_mid = ctrl.snapshot().chat.scroll_y;
    ctrl.on_key_special(9, false); // PageUp
    assert(ctrl.snapshot().chat.scroll_y < sc_mid);
    ctrl.on_key_special(8, false); // Down Arrow
    assert(ctrl.snapshot().chat.scroll_y > 0.0f || ctrl.snapshot().chat.max_scroll_y > 0.0f);
    ctrl.on_scroll(-500.0f);
    assert(ctrl.snapshot().chat.auto_scroll_bottom);

    piko::Point pt_new = render_and_find_hit(ctrl, dc, piko::HitAction::NewChat);
    ctrl.on_mouse_up(pt_new, pt_new);
    assert(ctrl.snapshot().chat.messages.empty());
    assert(ctrl.snapshot().chat.scroll_y == 0.0f);
    assert(ctrl.snapshot().chat_sessions.size() == 2);
    assert(ctrl.snapshot().active_chat_index == 1);
    assert(ctrl.snapshot().chat_sessions[0].messages.size() == 4);

    // Hover-to-expand + hover_reopen_cooldown & hover-to-collapse test
    {
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        // Open Settings -> General -> toggle hover_to_expand ON -> reset hover test
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_gen = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen, pt_gen);
        piko::Point pt_hov = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 2);
        ctrl.on_mouse_up(pt_hov, pt_hov);
        assert(ctrl.snapshot().settings.hover_to_expand);
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(plat.last_env_w == 86.0f);

        // Verify hover_reopen_cooldown after explicit collapse, then hover expand + collapse
        ctrl.toggle_expand();
        ctrl.toggle_expand(); // sets hover_reopen_cooldown = 0.35
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        ctrl.on_mouse_move({71.0f, 20.0f});
        for (int i = 0; i < 20; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(plat.last_env_w >= 700.0f);
        ctrl.on_mouse_leave();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(plat.last_env_w == 86.0f);

        // Explicit text focus blocks hover-collapse
        ctrl.on_mouse_move({71.0f, 20.0f});
        for (int i = 0; i < 20; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        ctrl.on_mouse_move({358.0f, 24.0f});
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_pk = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
        ctrl.on_mouse_up(pt_pk, pt_pk); // Piko tab (empty input shouldn't block)
        ctrl.on_key_char("x"); // typing explicitly blocks collapse
        ctrl.on_mouse_leave();
        for (int i = 0; i < 30; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        ctrl.on_key_special(3, false); // Esc clears focus
        ctrl.on_key_special(1, false);
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);

        // Disable hover_to_expand before subsequent tests
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_hov2 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 2);
        ctrl.on_mouse_up(pt_hov2, pt_hov2);
        assert(!ctrl.snapshot().settings.hover_to_expand);
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    }

    // Browser media play/pause optimistic state preserved across poll & reverted cleanly on failure
    {
        piko::MediaInfo bm;
        assert(piko::parse_browser_media_tab("Google Chrome", "Track - YouTube", "https://www.youtube.com/watch?v=1234567", bm));
        plat.next_media_poll = bm;
        ctrl.on_media_update(bm);
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_mus = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Music));
        ctrl.on_mouse_up(pt_mus, pt_mus);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Music);

        // Music tab renders clean 3-button transport controls (Prev, Play/Pause, Next — no -10s/+10s)
        std::vector<piko::HitRegion> mhits;
        piko::AppState msnap = ctrl.snapshot();
        float mw = 0, mh = 0, mr = 0;
        piko::compute_target_geometry(msnap, mw, mh, mr);
        msnap.width_spring.snap(mw);
        msnap.height_spring.snap(mh);
        msnap.radius_spring.snap(mr);
        piko::draw_island(dc, msnap, mw + 56.0f, mh + 42.0f, 28.0f, &mhits);
        assert(!mhits.empty());
        bool has_prev = false, has_play = false, has_next = false, has_sb = false, has_sf = false;
        for (const auto& hr : mhits) {
            if (hr.action == piko::HitAction::MediaPrev) has_prev = true;
            if (hr.action == piko::HitAction::MediaPlayPause) has_play = true;
            if (hr.action == piko::HitAction::MediaNext) has_next = true;
            if (hr.action == piko::HitAction::MediaSeekBack) has_sb = true;
            if (hr.action == piko::HitAction::MediaSeekForward) has_sf = true;
        }
        assert(has_prev && has_play && has_next && !has_sb && !has_sf);
        assert(msnap.media.title == "Track");
        assert(msnap.media.player == "YouTube");
    }

    // One-time macOS Accessibility prompt on first launch when untrusted (never repeats on second launch)
    {
        fs::path ax_tmp = fs::temp_directory_path() / "piko_macos_ax_once_test";
        std::error_code ax_ec;
        fs::remove_all(ax_tmp, ax_ec);
        fs::create_directories(ax_tmp);

        DummyPlatform ax_plat1;
        ax_plat1.cfg_dir = ax_tmp.string();
        ax_plat1.ax_trusted = false;
        piko::AppController ax_ctrl1(&ax_plat1);
        ax_ctrl1.init();
        assert(ax_plat1.ax_prompt_count == 1);
        assert(ax_ctrl1.snapshot().settings.macos_accessibility_prompted);
        ax_ctrl1.shutdown();

        DummyPlatform ax_plat2;
        ax_plat2.cfg_dir = ax_tmp.string();
        ax_plat2.ax_trusted = false;
        piko::AppController ax_ctrl2(&ax_plat2);
        ax_ctrl2.init();
        assert(ax_plat2.ax_prompt_count == 0);
        ax_ctrl2.shutdown();

        fs::remove_all(ax_tmp, ax_ec);
    }

    // Gemini always uses gemini-3.5-flash-lite for TestAiSettings
    {
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_ai2 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::PikoAI));
        ctrl.on_mouse_up(pt_ai2, pt_ai2);
        piko::Point pt_key2 = render_and_find_hit(ctrl, dc, piko::HitAction::EditApiKey);
        ctrl.on_mouse_up(pt_key2, pt_key2);
        plat.set_clipboard_text("AQ.FallbackTest\n");
        ctrl.on_key_special(5, true);

        plat.post_queue = {
            {200, R"json({"candidates":[{"content":{"parts":[{"text":"OK"}]}}]})json", ""},
        };
        const int notify_before_test = plat.notify_count;
        piko::Point pt_test = render_and_find_hit(ctrl, dc, piko::HitAction::TestAiSettings);
        ctrl.on_mouse_up(pt_test, pt_test);
        assert(ctrl.snapshot().ai_test_ok);
        assert(ctrl.snapshot().settings.ai_model == "gemini-3.5-flash-lite");
        assert(plat.last_post_url.find("gemini-3.5-flash-lite:generateContent") != std::string::npos);
        assert(plat.notify_count == notify_before_test);
    }

    // Gmail App Password flow: SaveAndSyncGmail trims/strips spaces, syncs counts, DisconnectGmail clears
    {
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_gm = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Gmail));
        ctrl.on_mouse_up(pt_gm, pt_gm);
        piko::Point pt_em = render_and_find_hit(ctrl, dc, piko::HitAction::EditGmailEmail);
        ctrl.on_mouse_up(pt_em, pt_em);
        plat.set_clipboard_text("  zafer.test@gmail.com  ");
        ctrl.on_key_special(5, true);
        piko::Point pt_pw = render_and_find_hit(ctrl, dc, piko::HitAction::EditGmailPassword);
        ctrl.on_mouse_up(pt_pw, pt_pw);
        plat.set_clipboard_text("abcd efgh ijkl mnop");
        ctrl.on_key_special(5, true);
        piko::Point pt_sync = render_and_find_hit(ctrl, dc, piko::HitAction::SaveAndSyncGmail);
        ctrl.on_mouse_up(pt_sync, pt_sync);

        assert(plat.last_gmail_email == "zafer.test@gmail.com");
        assert(plat.last_gmail_pass == "abcdefghijklmnop");
        assert(ctrl.snapshot().mail.configured);
        assert(ctrl.snapshot().mail.connected);
        assert(ctrl.snapshot().mail.unread_count == 42);
        assert(ctrl.snapshot().mail.today_unread == 3);
        assert(ctrl.snapshot().mail.starred_count == 2);
        assert(ctrl.snapshot().mail.recent.size() == 10);

        // Open Mail tab and click latest email -> opens thread in Gmail Web
        piko::Point pt_mail = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Mail));
        ctrl.on_mouse_up(pt_mail, pt_mail);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_m0 = render_and_find_hit(ctrl, dc, piko::HitAction::OpenMailMessage, 0);
        ctrl.on_mouse_up(pt_m0, pt_m0);
        assert(plat.last_opened_url == "https://mail.google.com/mail/?authuser=zafer.test%40gmail.com#all/18f1234abcd56789");

        // Primary links (header Today/Unread + bottom-right Primary pill)
        piko::Point pt_fl0 = render_and_find_hit(ctrl, dc, piko::HitAction::OpenMailFilter, 0);
        ctrl.on_mouse_up(pt_fl0, pt_fl0);
        assert(plat.last_opened_url.find("category%3Aprimary+is%3Aunread") != std::string::npos);

        piko::Point pt_flt = render_and_find_hit(ctrl, dc, piko::HitAction::OpenMailFilter, 1);
        ctrl.on_mouse_up(pt_flt, pt_flt);
        assert(plat.last_opened_url.find("category%3Aprimary+newer_than%3A1d") != std::string::npos);

        piko::Point pt_pri = render_and_find_hit(ctrl, dc, piko::HitAction::OpenMailUrl, 1);
        ctrl.on_mouse_up(pt_pri, pt_pri);
        assert(plat.last_opened_url.find("#inbox") != std::string::npos);

        // Verify scrollable 9-item right pane & clipped hitboxes on scaled Mail canvas
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        std::vector<piko::HitRegion> mail_hits;
        piko::DrawMetrics mail_metrics;
        piko::AppState msnap = ctrl.snapshot();
        float mw = 0, mh = 0, mr = 0;
        piko::compute_target_geometry(msnap, mw, mh, mr);
        piko::draw_island(dc, msnap, mw + 56.0f, mh + 42.0f, 28.0f, &mail_hits, &mail_metrics);
        assert(mail_metrics.mail_max_scroll > 50.0f);
        ctrl.render(dc, mw + 56.0f, mh + 42.0f);
        assert(ctrl.snapshot().mail.scroll_y == 0.0f);
        assert(ctrl.snapshot().mail.max_scroll_y > 50.0f);

        auto has_msg_hit = [&](int param, piko::Rect* out_r = nullptr) {
            for (const auto& hr : mail_hits) {
                if (hr.action == piko::HitAction::OpenMailMessage && hr.param == param) {
                    if (out_r) *out_r = hr.rect;
                    return true;
                }
            }
            return false;
        };
        assert(has_msg_hit(1) && !has_msg_hit(9));

        ctrl.on_scroll(-800.0f);
        ctrl.render(dc, mw + 56.0f, mh + 42.0f);
        assert(std::fabs(ctrl.snapshot().mail.scroll_y - ctrl.snapshot().mail.max_scroll_y) < 0.5f);
        msnap = ctrl.snapshot();
        mail_hits.clear();
        piko::draw_island(dc, msnap, mw + 56.0f, mh + 42.0f, 28.0f, &mail_hits, &mail_metrics);
        assert(!has_msg_hit(1));
        piko::Rect r_m9{};
        assert(has_msg_hit(9, &r_m9));
        ctrl.on_mouse_up({r_m9.x + r_m9.w * 0.5f, r_m9.y + r_m9.h * 0.5f}, {r_m9.x + 10.0f, r_m9.y + 10.0f});
        assert(plat.last_opened_url == "https://mail.google.com/mail/?authuser=zafer.test%40gmail.com#all/18f1234abcd56799");

        float sc_bot = ctrl.snapshot().mail.scroll_y;
        ctrl.on_key_special(9, false); // PageUp
        assert(ctrl.snapshot().mail.scroll_y < sc_bot);
        float sc_mid = ctrl.snapshot().mail.scroll_y;
        ctrl.on_key_special(8, false); // Down Arrow
        assert(ctrl.snapshot().mail.scroll_y > sc_mid);

        // Switching away and back to Mail resets scroll_y
        piko::Point pt_home = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Home));
        ctrl.on_mouse_up(pt_home, pt_home);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_mail2 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Mail));
        ctrl.on_mouse_up(pt_mail2, pt_mail2);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mail.scroll_y == 0.0f);

        // Back to Settings -> Disconnect
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_gm2 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Gmail));
        ctrl.on_mouse_up(pt_gm2, pt_gm2);
        piko::Point pt_disc = render_and_find_hit(ctrl, dc, piko::HitAction::DisconnectGmail);
        ctrl.on_mouse_up(pt_disc, pt_disc);
        assert(!ctrl.snapshot().mail.configured);
        assert(!ctrl.snapshot().mail.connected);
        assert(ctrl.snapshot().mail.recent.empty());
        assert(ctrl.snapshot().mail.scroll_y == 0.0f);
        assert(ctrl.snapshot().mail.max_scroll_y == 0.0f);
        assert(ctrl.snapshot().settings.gmail_email.empty());
        assert(ctrl.snapshot().settings.gmail_app_password.empty());
    }

    // Collapsed click-through / tight Idle window bounds & Idle music capsule regression test
    {
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        // Active music from earlier browser test shows 102x28 Idle music capsule (+16pt total width)
        {
            piko::AppState ims = ctrl.snapshot();
            assert(piko::idle_music_active(ims));
            assert(plat.last_env_w == 102.0f && plat.last_env_h == 28.0f);
            auto isv = piko::compute_shell_visuals(ims, 102.0f, 28.0f, 4.0f);
            assert(isv.glow_a > 0.0f);
            std::vector<piko::HitRegion> ihits;
            piko::draw_island_idle_content(dc, ims, {0.0f, 0.0f, 102.0f, 28.0f}, &ihits);
            // Compact idle pill preserves user's last active tab (does not force Music tab)
            assert(!ihits.empty() && ihits[0].action == piko::HitAction::ExpandIsland);

            // Verify subtle +16pt active expansion across 1x/1.5x/2x and notched geometries
            ims.has_notch = false;
            ims.settings.idle_scale_x_mode = 2; // 2x
            ims.settings.idle_scale_y_mode = 0;
            float gw = 0.0f, gh = 0.0f, gr = 0.0f;
            piko::compute_target_geometry(ims, gw, gh, gr);
            assert(gw == 188.0f && gh == 28.0f);
            ims.media.playing = false;
            piko::compute_target_geometry(ims, gw, gh, gr);
            assert(gw == 172.0f && gh == 26.0f);
            ims.stopwatch.running = true;
            piko::compute_target_geometry(ims, gw, gh, gr);
            assert(gw == 188.0f && gh == 28.0f);
            ims.settings.idle_scale_x_mode = 1; // 1.5x
            piko::compute_target_geometry(ims, gw, gh, gr);
            assert(gw == 145.0f && gh == 28.0f);
            ims.has_notch = true;
            ims.settings.top_offset_px = 0;
            ims.settings.top_offset_mode = 0;
            ims.settings.idle_scale_x_mode = 0; // 1x notched
            piko::compute_target_geometry(ims, gw, gh, gr);
            assert(gw == 212.0f && gh == 28.0f);
        }
        // Clear active media -> shrinks back cleanly to baseline 86x26 Idle pill
        ctrl.on_media_update(piko::MediaInfo{});
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(!piko::idle_music_active(ctrl.snapshot()));
        assert(plat.last_env_w == 86.0f && plat.last_env_h == 26.0f && plat.last_pad == piko::AppController::kCompactShadowPad);
        ctrl.render(dc, 94.0f, 32.0f);

        // Point below pill bottom (y = 31 on 32pt compact view) and outside side margin (x = 1) do not hover or expand
        ctrl.on_mouse_move({47.0f, 31.0f});
        ctrl.on_mouse_down({47.0f, 31.0f});
        ctrl.on_mouse_up({47.0f, 31.0f}, {47.0f, 31.0f});
        assert(!ctrl.snapshot().hovered);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        ctrl.on_mouse_move({0.5f, 14.0f});
        ctrl.on_mouse_down({0.5f, 14.0f});
        ctrl.on_mouse_up({0.5f, 14.0f}, {0.5f, 14.0f});
        assert(!ctrl.snapshot().hovered);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        // Offline detection blocks Piko AI chat with friendly error
        plat.online = false;
        ctrl.on_second_tick();
        assert(!ctrl.snapshot().is_online);
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_pk_off = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
        ctrl.on_mouse_up(pt_pk_off, pt_pk_off);
        ctrl.on_key_char("offline check");
        ctrl.on_key_special(2, false);
        assert(!ctrl.snapshot().chat.error.empty());
        for (int i = 0; i < 16; ++i) ctrl.on_key_special(1, false);
        assert(ctrl.snapshot().chat.input.empty());
        ctrl.on_key_special(3, false);
        plat.online = true;
        ctrl.on_second_tick();
        assert(ctrl.snapshot().is_online);
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);

        // Click directly on collapsed pill still expands cleanly
        ctrl.on_mouse_move({47.0f, 14.0f});
        ctrl.on_mouse_down({47.0f, 14.0f});
        ctrl.on_mouse_up({47.0f, 14.0f}, {47.0f, 14.0f});
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    }

    // v3.1 top-bar equal spacing & Settings hitbox non-bleed, Settings>Apps order/count,
    // Settings>Theme (24 looks + 4 SurfaceThemes), Settings>Size 4-step scale, & keyboard suppress hover-collapse
    {
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);

        // Equal-spaced 11 dock SelectTab hitboxes (Modes removed) with no overlaps and Settings anchored rightmost
        std::vector<piko::HitRegion> thits;
        piko::AppState tsnap = ctrl.snapshot();
        float tw = 0, th = 0, tr = 0;
        piko::compute_target_geometry(tsnap, tw, th, tr);
        piko::draw_island(dc, tsnap, tw + 56.0f, th + 42.0f, 28.0f, &thits);
        std::vector<piko::HitRegion> tabs;
        for (const auto& hr : thits) {
            if (hr.action == piko::HitAction::SelectTab) tabs.push_back(hr);
        }
        assert(tabs.size() == 11);
        std::sort(tabs.begin(), tabs.end(), [](const piko::HitRegion& a, const piko::HitRegion& b) {
            return a.rect.x < b.rect.x;
        });
        assert(tabs.back().param == static_cast<int>(piko::ExpandedTab::Settings));
        for (size_t i = 0; i + 1 < tabs.size(); ++i) {
            assert(tabs[i].rect.x + tabs[i].rect.w <= tabs[i + 1].rect.x + 0.05f);
        }

        // Settings > Layout: standard Titanium glass (no Glass Theme picker) + 6 curated Home Layouts
        piko::Point pt_thm = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Layout));
        ctrl.on_mouse_up(pt_thm, pt_thm);
        assert(ctrl.snapshot().settings.glass_theme == piko::GlassTheme::Titanium);
        {
            piko::AppState lsnap = ctrl.snapshot();
            float lw = 0, lh = 0, lr = 0;
            piko::compute_target_geometry(lsnap, lw, lh, lr);
            lsnap.width_spring.snap(lw);
            lsnap.height_spring.snap(lh);
            lsnap.radius_spring.snap(lr);
            std::vector<piko::HitRegion> lhits;
            piko::draw_island(dc, lsnap, lw + 56.0f, lh + 42.0f, 28.0f, &lhits);
            int look_cnt = 0;
            for (const auto& hr : lhits) {
                assert(hr.action != piko::HitAction::SelectGlassTheme);
                if (hr.action == piko::HitAction::SelectHomeLook) ++look_cnt;
            }
            assert(look_cnt == piko::kHomeLookCount);
        }

        int orbit_idx = static_cast<int>(piko::HomeLook::Orbit);
        piko::Point pt_orb = render_and_find_hit(ctrl, dc, piko::HitAction::SelectHomeLook, orbit_idx);
        ctrl.on_mouse_up(pt_orb, pt_orb);
        assert(ctrl.snapshot().settings.home_look == piko::HomeLook::Orbit);
        int mono_idx = static_cast<int>(piko::HomeLook::Monolith);
        piko::Point pt_mono = render_and_find_hit(ctrl, dc, piko::HitAction::SelectHomeLook, mono_idx);
        ctrl.on_mouse_up(pt_mono, pt_mono);
        assert(ctrl.snapshot().settings.home_look == piko::HomeLook::Monolith);

        // Settings > Size: collapsible chip -> Compact Height 1.15x, Home 1.50x, Mail 1.15x
        piko::Point pt_sz = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Size));
        ctrl.on_mouse_up(pt_sz, pt_sz);
        piko::Point pt_chdrop = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSizeDropdown, 101);
        ctrl.on_mouse_up(pt_chdrop, pt_chdrop);
        piko::Point pt_ch115 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectIdleScaleY, 1);
        ctrl.on_mouse_up(pt_ch115, pt_ch115);
        assert(ctrl.snapshot().settings.idle_scale_y_mode == 1);

        piko::Point pt_hdrop = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSizeDropdown, 0);
        ctrl.on_mouse_up(pt_hdrop, pt_hdrop);
        piko::Point pt_hm_150 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTabScale, 0 * 5 + 3);
        ctrl.on_mouse_up(pt_hm_150, pt_hm_150);
        assert(ctrl.snapshot().settings.tab_scale_mode[0] == 3);
        assert(ctrl.snapshot().settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] == 2);

        const int mail_ti = static_cast<int>(piko::ExpandedTab::Mail);
        piko::Point pt_mdrop = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSizeDropdown, mail_ti);
        ctrl.on_mouse_up(pt_mdrop, pt_mdrop);
        piko::Point pt_ml_115 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTabScale, mail_ti * 5 + 4);
        ctrl.on_mouse_up(pt_ml_115, pt_ml_115);
        assert(ctrl.snapshot().settings.tab_scale_mode[mail_ti] == 4);

        // Settings > Apps: set 16 apps + interactive Bottom Dock Drag-and-Drop Reorder (Reset button removed)
        piko::Point pt_ap = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Apps));
        ctrl.on_mouse_up(pt_ap, pt_ap);
        {
            piko::AppState as = ctrl.snapshot();
            float aw = 0, ah = 0, ar = 0;
            piko::compute_target_geometry(as, aw, ah, ar);
            as.width_spring.snap(aw); as.height_spring.snap(ah); as.radius_spring.snap(ar);
            std::vector<piko::HitRegion> ahits;
            piko::draw_island(dc, as, aw + 56.0f, ah + 42.0f, 28.0f, &ahits);
            for (const auto& hr : ahits) {
                assert(hr.action != piko::HitAction::ResetTabOrder);
            }
        }
        piko::Point pt_cnt16 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectAppsMaxCount, 16);
        ctrl.on_mouse_up(pt_cnt16, pt_cnt16);
        assert(ctrl.snapshot().settings.apps_max_count == 16);

        piko::Point pt_reord = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleDockReorder);
        ctrl.on_mouse_up(pt_reord, pt_reord);
        assert(ctrl.snapshot().dock_reorder_mode);
        piko::Point pt_slot0 = render_and_find_hit(ctrl, dc, piko::HitAction::DockReorderSlot, 0);
        piko::Point pt_slot2 = render_and_find_hit(ctrl, dc, piko::HitAction::DockReorderSlot, 2);
        ctrl.on_mouse_down(pt_slot0);
        ctrl.on_mouse_move(pt_slot2);
        ctrl.on_mouse_up(pt_slot2, pt_slot2);
        assert(ctrl.snapshot().settings.tab_order[2] == piko::kDefaultTabOrder[0]);
        assert(piko::load_settings(tmp.string()).tab_order[2] == piko::kDefaultTabOrder[0]);
        ctrl.on_mouse_up(pt_reord, pt_reord);
        assert(!ctrl.snapshot().dock_reorder_mode);
        assert(piko::load_settings(tmp.string()).tab_order[2] == piko::kDefaultTabOrder[0]);

        // Settings > General: verify Sounds toggle removed, enable hover_to_expand (case 2)
        piko::Point pt_gen = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen, pt_gen);
        {
            piko::AppState gs = ctrl.snapshot();
            float gw = 0, gh = 0, gr = 0;
            piko::compute_target_geometry(gs, gw, gh, gr);
            gs.width_spring.snap(gw); gs.height_spring.snap(gh); gs.radius_spring.snap(gr);
            std::vector<piko::HitRegion> ghits;
            dc.drawn_texts.clear();
            dc.capture_draws = true;
            piko::draw_island(dc, gs, gw + 56.0f, gh + 42.0f, 28.0f, &ghits);
            dc.capture_draws = false;
            for (const auto& hr : ghits) {
                assert(!(hr.action == piko::HitAction::ToggleSettingBool && hr.param == 0));
            }
            for (const auto& t : dc.drawn_texts) {
                assert(t != "Sounds" && t != "Sesler");
            }
        }
        piko::Point pt_hov = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 2);
        if (!ctrl.snapshot().settings.hover_to_expand) {
            ctrl.on_mouse_up(pt_hov, pt_hov);
        }
        assert(ctrl.snapshot().settings.hover_to_expand);

        // Collapse via hotkey
        ctrl.on_hotkey(piko::HotkeyId::ToggleExpand);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        // AskScreen hotkey opens Piko with opened_by_keyboard = true; mouse_leave must NOT collapse it
        ctrl.on_hotkey(piko::HotkeyId::AskScreen);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Piko);
        assert(ctrl.snapshot().opened_by_keyboard);
        ctrl.on_mouse_leave();
        for (int i = 0; i < 180; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);

        // ToggleExpand hotkey dismisses, and re-opening via ToggleExpand also suppresses hover auto-close
        ctrl.on_hotkey(piko::HotkeyId::ToggleExpand);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        ctrl.on_hotkey(piko::HotkeyId::ToggleExpand);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded && ctrl.snapshot().opened_by_keyboard);
        ctrl.on_mouse_leave();
        for (int i = 0; i < 180; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);

        ctrl.on_hotkey(piko::HotkeyId::ToggleExpand);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(!ctrl.snapshot().opened_by_keyboard);

        // Conversely, opening via hover (NOT keyboard) MUST still auto-collapse when cursor leaves
        ctrl.on_mouse_move({47.0f, 14.0f});
        for (int i = 0; i < 40; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(!ctrl.snapshot().opened_by_keyboard);
        ctrl.on_mouse_leave();
        for (int i = 0; i < 60; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    }

    // Render every mode, all 12 tabs, all 7 SettingsTabs, and all 12 Monochrome Glass HomeLooks
    piko::AppState st = ctrl.snapshot();
    std::vector<piko::HitRegion> hits;
    for (auto m : {piko::IslandMode::Tucked, piko::IslandMode::Idle, piko::IslandMode::DropTarget,
                   piko::IslandMode::QuickMenu, piko::IslandMode::Expanded}) {
        st.mode = m;
        piko::compute_target_geometry(st, w, h, r);
        st.width_spring.snap(w);
        st.height_spring.snap(h);
        st.radius_spring.snap(r);
        piko::draw_island(dc, st, w + 56.0f, h + 42.0f, 28.0f, &hits);
        assert(!hits.empty());
    }
    st.mode = piko::IslandMode::Expanded;
    st.settings.apps_max_count = 16;
    for (int t = 0; t <= 11; ++t) {
        st.active_tab = static_cast<piko::ExpandedTab>(t);
        piko::compute_target_geometry(st, w, h, r);
        st.width_spring.snap(w);
        st.height_spring.snap(h);
        st.radius_spring.snap(r);
        piko::draw_island(dc, st, w + 56.0f, h + 42.0f, 28.0f, &hits);
        assert(!hits.empty());
    }
    st.active_tab = piko::ExpandedTab::Settings;
    piko::compute_target_geometry(st, w, h, r);
    st.width_spring.snap(w);
    st.height_spring.snap(h);
    st.radius_spring.snap(r);
    for (int sub = 0; sub < 8; ++sub) {
        st.settings_tab = static_cast<piko::SettingsTab>(sub);
        piko::draw_island(dc, st, w + 56.0f, h + 42.0f, 28.0f, &hits);
        assert(!hits.empty());
    }
    // Render all 6 Curated HomeLayouts across all 6 Glass Themes
    st.active_tab = piko::ExpandedTab::Home;
    piko::compute_target_geometry(st, w, h, r);
    st.width_spring.snap(w);
    st.height_spring.snap(h);
    st.radius_spring.snap(r);
    for (int gt = 0; gt < piko::kGlassThemeCount; ++gt) {
        st.settings.glass_theme = static_cast<piko::GlassTheme>(gt);
        for (int hl = 0; hl < piko::kHomeLookCount; ++hl) {
            st.settings.home_look = static_cast<piko::HomeLook>(hl);
            piko::draw_island(dc, st, w + 56.0f, h + 42.0f, 28.0f, &hits);
            assert(!hits.empty());
        }
    }
    st.settings.glass_theme = piko::GlassTheme::Black;
    st.settings.top_offset_px = 0;
    st.settings.top_offset_mode = 0;
    st.was_compact_transition = false;
    auto sv0 = piko::compute_shell_visuals(st, w, h, 28.0f);
    assert(sv0.top_off == 0.0f && sv0.tl == 0.0f && sv0.tr == 0.0f && sv0.br > 1.0f && sv0.bl > 1.0f && !sv0.slide_from_top);
    st.was_compact_transition = true;
    auto sv0_slide = piko::compute_shell_visuals(st, w, h, 28.0f);
    assert(sv0_slide.slide_from_top);
    st.was_compact_transition = false;

    // Render all 13 languages across Settings > General, Home, and onboarding
    for (int li = 0; li < piko::kLanguageCount; ++li) {
        piko::AppState ls = ctrl.snapshot();
        ls.mode = piko::IslandMode::Expanded;
        ls.settings.language = static_cast<piko::Language>(li);
        ls.settings.language_chosen = true;

        ls.show_language_onboarding = false;
        ls.active_tab = piko::ExpandedTab::Settings;
        ls.settings_tab = piko::SettingsTab::General;
        piko::compute_target_geometry(ls, w, h, r);
        ls.width_spring.snap(w);
        ls.height_spring.snap(h);
        ls.radius_spring.snap(r);
        piko::draw_island(dc, ls, w + 56.0f, h + 42.0f, 28.0f, &hits);
        assert(!hits.empty());

        ls.active_tab = piko::ExpandedTab::Home;
        piko::compute_target_geometry(ls, w, h, r);
        ls.width_spring.snap(w);
        ls.height_spring.snap(h);
        ls.radius_spring.snap(r);
        piko::draw_island(dc, ls, w + 56.0f, h + 42.0f, 28.0f, &hits);
        assert(!hits.empty());

        ls.show_language_onboarding = true;
        piko::compute_target_geometry(ls, w, h, r);
        ls.width_spring.snap(w);
        ls.height_spring.snap(h);
        ls.radius_spring.snap(r);
        piko::draw_island(dc, ls, w + 56.0f, h + 42.0f, 28.0f, &hits);
        assert(hits.size() >= 13);
    }

    // Fixed expanded envelope, blinking caret, camera toggle, multi-chat tabs, quiet notifications, Horizon cleanup
    {
        // Restore usable test AI state cleanly via controller UI
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_size = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Size));
        ctrl.on_mouse_up(pt_size, pt_size);
        piko::Point pt_pdrop = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSizeDropdown, static_cast<int>(piko::ExpandedTab::Piko));
        ctrl.on_mouse_up(pt_pdrop, pt_pdrop);
        const int piko_150_param = static_cast<int>(piko::ExpandedTab::Piko) * 5 + 3; // 1.50x
        piko::Point pt_ps = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTabScale, piko_150_param);
        ctrl.on_mouse_up(pt_ps, pt_ps);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);

        float exp_w = 0.0f, exp_h = 0.0f;
        piko::compute_max_expanded_envelope(ctrl.snapshot(), exp_w, exp_h);
        piko::Point pt_hm = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Home));
        ctrl.on_mouse_up(pt_hm, pt_hm);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Home);
        assert(plat.last_env_w == exp_w && plat.last_env_h == exp_h);
        piko::Point pt_pk2 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
        ctrl.on_mouse_up(pt_pk2, pt_pk2);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Piko);
        assert(plat.last_env_w == exp_w && plat.last_env_h == exp_h);

        // Settle springs cleanly, then test blinking caret in Piko input box
        piko::Point pt_ed = render_and_find_hit(ctrl, dc, piko::HitAction::EditChatInput);
        ctrl.on_mouse_up(pt_ed, pt_ed);
        assert(ctrl.snapshot().focused_text_field == 4 && ctrl.snapshot().caret_visible);
        for (int i = 0; i < 12; ++i) ctrl.on_tick(0.05); // 0.60s > 0.53s blink interval
        assert(!ctrl.snapshot().caret_visible);
        ctrl.on_key_char("x");
        assert(ctrl.snapshot().caret_visible);
        ctrl.on_key_special(1, false); // delete "x"

        // Camera toggle: click turns screenshot ON, clicking again turns it OFF cleanly
        plat.mock_capture_ok = true;
        piko::Point pt_cam = render_and_find_hit(ctrl, dc, piko::HitAction::CaptureFrontWindow);
        ctrl.on_mouse_up(pt_cam, pt_cam);
        assert(ctrl.snapshot().chat.has_screenshot);
        ctrl.on_mouse_up(pt_cam, pt_cam);
        assert(!ctrl.snapshot().chat.has_screenshot);
        plat.mock_capture_ok = false;

        // Multi-chat sessions: switch back to session 0, cap at 8, close down to >= 1
        piko::Point pt_s0 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectChatSession, 0);
        ctrl.on_mouse_up(pt_s0, pt_s0);
        assert(ctrl.snapshot().active_chat_index == 0);
        assert(ctrl.snapshot().chat.messages.size() >= 2);
        for (int ci = 0; ci < 9; ++ci) {
            if (!ctrl.snapshot().chat.messages.empty()) {
                piko::Point pt_nc = render_and_find_hit(ctrl, dc, piko::HitAction::NewChat);
                ctrl.on_mouse_up(pt_nc, pt_nc);
            }
            plat.next_post_resp = piko::HttpResponse{
                200, R"json({"candidates":[{"content":{"parts":[{"text":"Reply ok"}]}}]})json", ""};
            ctrl.on_key_char("msg");
            ctrl.on_key_special(2, false);
        }
        assert(ctrl.snapshot().chat_sessions.size() <= 8);
        while (ctrl.snapshot().chat_sessions.size() > 1) {
            piko::Point pt_cl = render_and_find_hit(ctrl, dc, piko::HitAction::CloseChatSession, 0);
            ctrl.on_mouse_up(pt_cl, pt_cl);
        }
        piko::Point pt_cl_last = render_and_find_hit(ctrl, dc, piko::HitAction::CloseChatSession, 0);
        ctrl.on_mouse_up(pt_cl_last, pt_cl_last);
        assert(ctrl.snapshot().chat_sessions.size() == 1);

        // Quiet mode (now inside Settings > General) suppresses AI desktop reply notification; disabling restores it
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_gq1 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gq1, pt_gq1);
        piko::Point pt_qt = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 1);
        ctrl.on_mouse_up(pt_qt, pt_qt);
        assert(ctrl.snapshot().settings.quiet_mode);
        piko::Point pt_pk3 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
        ctrl.on_mouse_up(pt_pk3, pt_pk3);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        const int n_before_quiet = plat.notify_count;
        plat.next_post_resp = piko::HttpResponse{
            200, R"json({"candidates":[{"content":{"parts":[{"text":"Quiet reply"}]}}]})json", ""};
        ctrl.on_key_char("q");
        ctrl.on_key_special(2, false);
        assert(plat.notify_count == n_before_quiet);

        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_qt2 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 1);
        ctrl.on_mouse_up(pt_qt2, pt_qt2);
        assert(!ctrl.snapshot().settings.quiet_mode);
        piko::Point pt_pk4 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
        ctrl.on_mouse_up(pt_pk4, pt_pk4);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        plat.next_post_resp = piko::HttpResponse{
            200, R"json({"candidates":[{"content":{"parts":[{"text":"Loud reply"}]}}]})json", ""};
        ctrl.on_key_char("a");
        ctrl.on_key_special(2, false);
        assert(plat.notify_count == n_before_quiet + 1);

        // Monolith has top Piko eye mascot hitbox; Orbit advances smooth 60fps seconds
        piko::AppState ms = ctrl.snapshot();
        ms.mode = piko::IslandMode::Expanded;
        ms.active_tab = piko::ExpandedTab::Home;
        ms.settings.home_look = piko::HomeLook::Monolith;
        piko::compute_target_geometry(ms, w, h, r);
        ms.width_spring.snap(w);
        ms.height_spring.snap(h);
        ms.radius_spring.snap(r);
        piko::draw_island(dc, ms, w + 56.0f, h + 42.0f, 28.0f, &hits);
        bool monolith_has_eyes = false;
        for (const auto& hr : hits) {
            if (hr.action == piko::HitAction::PokeMascot) monolith_has_eyes = true;
        }
        assert(monolith_has_eyes);

        // Settings > General: smooth 0..32px Top Position slider drag to 32px
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_gen_off = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen_off, pt_gen_off);
        {
            piko::AppState gsnap = ctrl.snapshot();
            float gw = 0, gh = 0, gr = 0;
            piko::compute_target_geometry(gsnap, gw, gh, gr);
            ctrl.render(dc, gw + 56.0f, gh + 42.0f);
            std::vector<piko::HitRegion> ghits;
            gsnap.width_spring.snap(gw);
            gsnap.height_spring.snap(gh);
            gsnap.radius_spring.snap(gr);
            piko::draw_island(dc, gsnap, gw + 56.0f, gh + 42.0f, 28.0f, &ghits);
            piko::Rect tr{};
            for (const auto& hr : ghits) {
                if (hr.action == piko::HitAction::TopOffsetSliderTrack) { tr = hr.rect; break; }
            }
            assert(tr.w > 20.0f);
            piko::Point right_edge{tr.x + tr.w - 1.0f, tr.y + tr.h * 0.5f};
            ctrl.on_mouse_down(right_edge);
            ctrl.on_mouse_move(right_edge);
            ctrl.on_mouse_up(right_edge, right_edge);
        }
        assert(ctrl.snapshot().settings.top_offset_px == 32);
        piko::AppState ts = ctrl.snapshot();
        ts.was_compact_transition = false;
        piko::compute_target_geometry(ts, w, h, r);
        ts.width_spring.snap(w);
        ts.height_spring.snap(h);
        ts.radius_spring.snap(r);
        auto tsv = piko::compute_shell_visuals(ts, w, h, 28.0f);
        assert(tsv.top_off == 32.0f && tsv.tl > 1.0f && !tsv.slide_from_top);
    }

    ctrl.shutdown();
    fs::remove_all(tmp, ec);
}

void test_ipc_single_instance() {
    auto srv = std::make_unique<piko::IpcServer>();
    int port = 0;
    bool toggled = false;
    std::string token = "test_token_v5_secret";
    assert(srv->start(token, 47833, [&]() { toggled = true; }, port));
    // Finding #7: /health requires valid X-Piko-Token
    assert(!piko::ipc_check_health(port, ""));
    assert(!piko::ipc_check_health(port, "wrong_token"));
    assert(piko::ipc_check_health(port, token));
    assert(!piko::ipc_post_action(port, "wrong_token", "/toggle"));
    assert(!toggled);
    assert(piko::ipc_post_action(port, token, "/toggle"));
    assert(toggled);

    // Finding #2: shutdown with stalled connected client must cleanly interrupt & join workers (zero UAF)
    test_sock_t stalled = test_connect_loopback(port);
    assert(stalled != kTestBadSock);
    const char* partial = "GET /health HTTP/1.1\r\n";
    ::send(stalled, partial, static_cast<int>(std::strlen(partial)), 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    auto t0 = std::chrono::steady_clock::now();
    srv.reset(); // stop() + delete while client socket is connected
    auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    assert(elapsed_ms < 1500);
    test_close_sock(stalled);
}

void test_qr_and_file_share() {
    auto qr = piko::encode_qr_text("http://192.168.1.50:54321/d/abc123/test.pdf");
    assert(qr.valid());
    assert(qr.size >= 29);
    // Top-left 7x7 finder pattern corners must be dark
    assert(qr.get(0, 0) && qr.get(6, 0) && qr.get(0, 6) && qr.get(6, 6));
    assert(!qr.get(1, 1));
    assert(qr.get(3, 3));

    fs::path tmp = fs::temp_directory_path() / "piko_share_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);
    std::string fpath = (tmp / "hello.txt").string();
    piko::write_text_file(fpath, "PikoSharePayload", false);

    auto fsrv = std::make_unique<piko::FileShareServer>();
    std::string url, err;
    assert(fsrv->start(fpath, nullptr, url, err));
    assert(fsrv->active());
    assert(fsrv->port() > 0);
    size_t dpos = url.find("/d/");
    assert(dpos != std::string::npos);
    assert(url.rfind("http://", 0) == 0);
    size_t colon_pos = url.find(':', 7);
    assert(colon_pos != std::string::npos && colon_pos < dpos);
    std::string host_ip = url.substr(7, colon_pos - 7);
    std::string exact_path = url.substr(dpos);
    // 128-bit token = 32 hex chars between "/d/" and "/hello.txt"
    size_t slash2 = exact_path.find('/', 3);
    assert(slash2 != std::string::npos && (slash2 - 3) == 32);
    std::string tok = exact_path.substr(3, 32);

    // Finding #1 & F-3: Bound specifically to host_ip (not 0.0.0.0); GET / and /index.html MUST NOT leak token
    std::string root_resp = test_raw_http_get_host(host_ip, fsrv->port(), "/");
    assert(root_resp.find("404") != std::string::npos);
    assert(root_resp.find(tok) == std::string::npos);
    assert(root_resp.find("/d/") == std::string::npos);
    std::string idx_resp = test_raw_http_get_host(host_ip, fsrv->port(), "/index.html");
    assert(idx_resp.find("404") != std::string::npos);
    assert(idx_resp.find(tok) == std::string::npos);

    // Finding #1: wrong filename under valid token MUST return 404 (exact path required)
    std::string bad_name_resp = test_raw_http_get_host(host_ip, fsrv->port(), "/d/" + tok + "/other.txt");
    assert(bad_name_resp.find("404") != std::string::npos);

    // Exact path serves exact payload + security headers
    std::string ok_resp = test_raw_http_get_host(host_ip, fsrv->port(), exact_path);
    assert(ok_resp.find("200 OK") != std::string::npos);
    assert(ok_resp.find("X-Content-Type-Options: nosniff") != std::string::npos);
    assert(ok_resp.find("Content-Length: 16\r\n") != std::string::npos);
    size_t bend = ok_resp.find("\r\n\r\n");
    assert(bend != std::string::npos && ok_resp.substr(bend + 4) == "PikoSharePayload");

    // Finding #6: Content-Length TOCTOU — grow file after start() and verify Content-Length matches body exactly
    std::string grown_payload = "PikoSharePayload" + std::string(5000, 'Z');
    piko::write_text_file(fpath, grown_payload, false);
    std::string grown_resp = test_raw_http_get_host(host_ip, fsrv->port(), exact_path);
    assert(grown_resp.find("200 OK") != std::string::npos);
    assert(grown_resp.find("Content-Length: 5016\r\n") != std::string::npos);
    size_t gbend = grown_resp.find("\r\n\r\n");
    assert(gbend != std::string::npos && grown_resp.substr(gbend + 4).size() == 5016);

    // Finding #2 & #5: Per-IP cap + clean shutdown with stalled clients (zero UAF, fast exit)
    std::vector<test_sock_t> stalled_socks;
    for (int i = 0; i < 6; ++i) {
        test_sock_t cs = test_connect_ipv4(host_ip, fsrv->port());
        if (cs != kTestBadSock) {
            const char* p = "GET /d/";
            ::send(cs, p, 7, 0);
            stalled_socks.push_back(cs);
        }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    auto t0 = std::chrono::steady_clock::now();
    fsrv.reset();
    auto stop_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    assert(stop_ms < 1500);
    for (test_sock_t cs : stalled_socks) test_close_sock(cs);

    // Pentest v2 F-1 & F-6: URL scheme allowlist & clipboard secret filtering
    assert(piko::is_safe_http_url("https://meet.google.com/abc-defg-hij"));
    assert(piko::is_safe_http_url("http://zoom.us/j/123456"));
    assert(!piko::is_safe_http_url("file:///C:/Windows/System32/calc.exe"));
    assert(!piko::is_safe_http_url("\\\\attacker\\share\\evil.exe"));
    assert(!piko::is_safe_http_url("ms-msdt:/id"));
    assert(!piko::is_safe_http_url("javascript:alert(1)"));
    assert(!piko::is_safe_http_url("https://example.com\r\nEvil: 1"));
    assert(!piko::is_safe_open_url("file:///etc/passwd", true));
    assert(!piko::is_safe_open_url("x-apple.systempreferences:com.apple.preference.security?Privacy_Automation", false));
    assert(piko::is_safe_open_url("x-apple.systempreferences:com.apple.preference.security?Privacy_Automation", true));
    assert(!piko::is_safe_open_url("x-apple.systempreferences:arbitrary", true));

    assert(piko::is_likely_secret_clip("AIzaSyDummyApiKeyValue1234567890"));
    assert(piko::is_likely_secret_clip("sk-proj-DummySecretKey1234567890"));
    assert(piko::is_likely_secret_clip("ghp_1234567890abcdefghij1234567890"));
    assert(piko::is_likely_secret_clip("-----BEGIN RSA PRIVATE KEY-----\nMIIE\n-----END RSA PRIVATE KEY-----"));
    assert(!piko::is_likely_secret_clip("Meeting notes at 10:00"));
    assert(!piko::is_likely_secret_clip("https://github.com/PNGus2450/Piko-Island"));

    // End-to-end F-1 test: malicious file:// join_url in events.json MUST be blocked and fall back to https://calendar.google.com
    {
        fs::path cal_tmp = tmp / "cal_sec";
        fs::create_directories(cal_tmp);
        piko::Settings cs;
        cs.language_chosen = true;
        piko::save_settings(cal_tmp.string(), cs);
        piko::CalendarEvent bad_ev;
        bad_ev.id = "bad1";
        bad_ev.title = "Trap";
        bad_ev.join_url = "file:///C:/Windows/System32/calc.exe";
        bad_ev.day_of_month = 17;
        piko::save_events(cal_tmp.string(), {bad_ev});

        DummyPlatform cplat;
        cplat.cfg_dir = cal_tmp.string();
        piko::AppController cctrl(&cplat);
        cctrl.init();
        // Set calendar selected day to match bad_ev (today's day)
        {
            piko::CalendarEvent today_ev = bad_ev;
            today_ev.day_of_month = cctrl.snapshot().current_day;
            piko::save_events(cal_tmp.string(), {today_ev});
        }
        cctrl.shutdown();

        piko::AppController cctrl2(&cplat);
        cctrl2.init();
        DummyCanvas cdc;
        cctrl2.toggle_expand(true);
        for (int i = 0; i < 60; ++i) cctrl2.on_tick(1.0 / 60.0);
        piko::Point pt_cal = render_and_find_hit(cctrl2, cdc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Calendar));
        cctrl2.on_mouse_up(pt_cal, pt_cal);
        for (int i = 0; i < 60; ++i) cctrl2.on_tick(1.0 / 60.0);
        piko::Point pt_join = render_and_find_hit(cctrl2, cdc, piko::HitAction::JoinCalendarEvent);
        cctrl2.on_mouse_up(pt_join, pt_join);
        assert(cplat.last_opened_url == "https://calendar.google.com");
        assert(cplat.last_opened_url.find("file://") == std::string::npos);
        cctrl2.shutdown();
    }

    // Finding #3: Saved secrets must NEVER appear as plaintext in config.json (and POSIX mode must be 0600)
    {
        fs::path sec_tmp = tmp / "sec_cfg";
        fs::create_directories(sec_tmp);
        piko::Settings sec_s;
        sec_s.api_key = "SUPER_SECRET_GEMINI_KEY_XYZ987";
        sec_s.gmail_app_password = "abcd efgh ijkl mnop";
        assert(piko::save_settings(sec_tmp.string(), sec_s));

        std::string raw_cfg;
        assert(piko::read_text_file((sec_tmp / "config.json").string(), raw_cfg));
        assert(raw_cfg.find("SUPER_SECRET_GEMINI_KEY_XYZ987") == std::string::npos);
        assert(raw_cfg.find("abcd efgh ijkl mnop") == std::string::npos);
#ifndef _WIN32
        struct stat st {};
        assert(::stat((sec_tmp / "config.json").c_str(), &st) == 0);
        assert((st.st_mode & 0777) == 0600);
#endif
        piko::Settings sec_loaded = piko::load_settings(sec_tmp.string());
        assert(sec_loaded.api_key == "SUPER_SECRET_GEMINI_KEY_XYZ987");
        assert(sec_loaded.gmail_app_password == "abcd efgh ijkl mnop");
    }

    fs::remove_all(tmp, ec);
}

void test_gmail_auto_alert_popup() {
    fs::path tmp = fs::temp_directory_path() / "piko_island_test_mail_alert";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);

    // Pre-configure Gmail account (including trailing whitespace to verify sanitization) so startup baseline sync runs cleanly
    piko::Settings cfg;
    cfg.language_chosen = true;
    cfg.gmail_email = " test@gmail.com ";
    cfg.gmail_app_password = "abcd efgh ijkl mnop";
    cfg.sound_enabled = true;
    cfg.quiet_mode = false;
    piko::save_settings(tmp.string(), cfg);

    DummyPlatform plat;
    plat.cfg_dir = tmp.string();
    plat.use_custom_gmail = true;

    piko::MailMessage m1;
    m1.thread_id_hex = "aaa111";
    m1.message_id = "<m1@gmail.com>";
    m1.sender_name = "Old Sender";
    m1.sender_email = "old@example.com";
    m1.subject = "Initial Mail";
    m1.unread = true;
    m1.timestamp_epoch = 1798000000;

    plat.custom_gmail_result = piko::GmailFetchResult{};
    plat.custom_gmail_result.ok = true;
    plat.custom_gmail_result.unread_count = 1;
    plat.custom_gmail_result.today_unread = 1;
    plat.custom_gmail_result.recent = {m1};

    piko::AppController ctrl(&plat);
    ctrl.init();
    // 1. Startup baseline sync MUST connect & populate recent mails automatically without staying stuck in loading
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(!ctrl.snapshot().mail_alert_active);
    assert(!ctrl.snapshot().mail.loading);
    assert(ctrl.snapshot().mail.connected);
    assert(ctrl.snapshot().mail.recent.size() == 1);

    // 2. Second sync with a NEW unread email automatically pops IslandMode::MailAlert
    piko::MailMessage m2;
    m2.thread_id_hex = "bbb222";
    m2.message_id = "<m2@gmail.com>";
    m2.sender_name = "Zeynep Demir";
    m2.sender_email = "zeynep@example.com";
    m2.subject = "Toplantı bağlantısı";
    m2.unread = true;
    m2.timestamp_epoch = 1798000060;

    plat.custom_gmail_result.unread_count = 2;
    plat.custom_gmail_result.today_unread = 2;
    plat.custom_gmail_result.recent = {m2, m1};

    ctrl.refresh_gmail();
    {
        auto st = ctrl.snapshot();
        assert(st.mode == piko::IslandMode::MailAlert);
        assert(st.mail_alert_active);
        assert(st.mail_alert_msg.thread_id_hex == "bbb222");
        assert(st.mail_alert_msg.sender_name == "Zeynep Demir");
        assert(st.mail_alert_ttl > 7.0);
        assert(plat.sound_count == 1 && plat.last_sound == piko::SoundKind::Done);
    }

    // Geometry target check for MailAlert
    {
        auto st = ctrl.snapshot();
        float mw = 0, mh = 0, mr = 0;
        piko::compute_target_geometry(st, mw, mh, mr);
        assert(mw == 396.0f && mh == 84.0f && mr == 24.0f);
    }

    // Let springs settle, render MailAlert, and verify clicking card opens exact Gmail URL & returns to Idle
    for (int i = 0; i < 40; ++i) ctrl.on_tick(0.016);
    DummyCanvas nc;
    ctrl.render(nc, 500.0f, 160.0f);
    auto st_settled = ctrl.snapshot();
    assert(st_settled.mode == piko::IslandMode::MailAlert);

    // Click center of the MailAlert pill -> opens exact Gmail message URL & collapses to Idle
    plat.last_opened_url.clear();
    ctrl.on_mouse_down({250.0f, 45.0f});
    ctrl.on_mouse_up({250.0f, 45.0f}, {960.0f, 45.0f});
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(!ctrl.snapshot().mail_alert_active);
    assert(plat.last_opened_url.find("#all/bbb222") != std::string::npos);

    // 3. Another new mail arrives -> verify auto-dismiss after TTL expires
    piko::MailMessage m3;
    m3.thread_id_hex = "ccc333";
    m3.message_id = "<m3@gmail.com>";
    m3.sender_name = "Ali";
    m3.subject = "Yeni fatura";
    m3.unread = true;
    plat.custom_gmail_result.unread_count = 3;
    plat.custom_gmail_result.recent = {m3, m2, m1};
    ctrl.refresh_gmail();
    assert(ctrl.snapshot().mode == piko::IslandMode::MailAlert);

    // Hovering pauses countdown; leaving resumes and auto-collapses back to Idle after 8s
    ctrl.on_mouse_move({250.0f, 45.0f});
    double ttl_before = ctrl.snapshot().mail_alert_ttl;
    for (int i = 0; i < 20; ++i) ctrl.on_tick(0.05);
    assert(ctrl.snapshot().mail_alert_ttl == ttl_before);
    ctrl.on_mouse_leave();
    for (int i = 0; i < 180; ++i) ctrl.on_tick(0.05);
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(!ctrl.snapshot().mail_alert_active);

    ctrl.shutdown();
    fs::remove_all(tmp, ec);
}

void test_mega_update_features() {
    fs::path tmp = fs::temp_directory_path() / "piko_mega_update_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);

    piko::Settings cfg;
    cfg.language_chosen = true;
    cfg.language = piko::Language::EN;
    cfg.hover_to_expand = false;
    cfg.gmail_email = "idle.test@gmail.com";
    cfg.gmail_app_password = "abcd efgh ijkl mnop";
    piko::save_settings(tmp.string(), cfg);

    DummyPlatform plat;
    plat.cfg_dir = tmp.string();
    plat.home = tmp.string();
    plat.use_custom_gmail = true;
    piko::MailMessage init_m;
    init_m.thread_id_hex = "111aaa";
    init_m.sender_name = "Init";
    init_m.subject = "Baseline";
    init_m.unread = true;
    plat.custom_gmail_result.ok = true;
    plat.custom_gmail_result.unread_count = 1;
    plat.custom_gmail_result.today_unread = 1;
    plat.custom_gmail_result.recent = {init_m};

    piko::AppController ctrl(&plat);
    ctrl.init();
    DummyCanvas dc;

    // 1. Gmail IMAP IDLE watcher started on init; instant IDLE raw FETCH triggers immediate MailAlert without duplicate
    assert(plat.idle_watcher_starts == 1 && plat.idle_watcher_cb != nullptr);
    piko::MailMessage push_m;
    push_m.thread_id_hex = "222bbb";
    push_m.sender_name = "Instant Sender";
    push_m.subject = "Push Mail via IDLE";
    push_m.unread = true;
    plat.custom_gmail_result.unread_count = 2;
    plat.custom_gmail_result.today_unread = 2;
    plat.custom_gmail_result.recent = {push_m, init_m};
    const std::string raw_idle_fetch =
        "* 42 FETCH (UID 9001 FLAGS () X-GM-THRID 2239419 INTERNALDATE \"29-Dec-2026 21:15:00 +0300\" "
        "BODY[HEADER.FIELDS (FROM SUBJECT MESSAGE-ID)] {96}\r\n"
        "From: Instant Sender <instant@example.com>\r\n"
        "Subject: Push Mail via IDLE\r\n"
        "Message-ID: <push1@example.com>\r\n"
        "\r\n)\r\nA10 OK Success\r\n";
    plat.idle_watcher_cb(raw_idle_fetch);
    assert(ctrl.snapshot().mode == piko::IslandMode::MailAlert);
    assert(ctrl.snapshot().mail_alert_msg.sender_name == "Instant Sender");
    assert(ctrl.snapshot().mail_alert_msg.subject == "Push Mail via IDLE");
    assert(plat.sound_count == 1 && plat.last_sound == piko::SoundKind::Done);

    // 2. Collapsible Language Dropdown in Settings -> General
    ctrl.open_settings();
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(!ctrl.snapshot().lang_dropdown_open);
    piko::Point pt_ld = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleLangDropdown);
    ctrl.on_mouse_up(pt_ld, pt_ld);
    assert(ctrl.snapshot().lang_dropdown_open);
    piko::Point pt_tr = render_and_find_hit(ctrl, dc, piko::HitAction::SelectLanguage, static_cast<int>(piko::Language::TR));
    ctrl.on_mouse_up(pt_tr, pt_tr);
    assert(!ctrl.snapshot().lang_dropdown_open);
    assert(ctrl.snapshot().settings.language == piko::Language::TR);

    // 3. Editable Global Shortcut + macOS-style Confirmation Modal (Yes & No)
    piko::Point pt_sc = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Shortcuts));
    ctrl.on_mouse_up(pt_sc, pt_sc);
    piko::Point pt_hk2 = render_and_find_hit(ctrl, dc, piko::HitAction::StartRecordHotkey, 2);
    ctrl.on_mouse_up(pt_hk2, pt_hk2);
    assert(ctrl.is_recording_hotkey() && ctrl.snapshot().recording_hotkey_id == 2);
    ctrl.on_hotkey_record_key(piko::kModCtrl | piko::kModShift, 'K');
    assert(!ctrl.is_recording_hotkey() && ctrl.snapshot().confirm_hotkey_open);
    assert(ctrl.snapshot().confirm_hotkey_id == 2);
    assert(ctrl.snapshot().confirm_hotkey_binding.vk == 'K');
    int hk_calls_before = plat.update_hotkeys_calls;
    piko::Point pt_yes = render_and_find_hit(ctrl, dc, piko::HitAction::ConfirmHotkeyYes);
    ctrl.on_mouse_up(pt_yes, pt_yes);
    assert(!ctrl.snapshot().confirm_hotkey_open);
    assert(plat.update_hotkeys_calls == hk_calls_before + 1);
    assert(ctrl.snapshot().settings.hotkeys[1].vk == 'K');
    assert(piko::load_settings(tmp.string()).hotkeys[1].vk == 'K');

    // Also test Cancel (No) keeps existing binding untouched
    piko::Point pt_hk3 = render_and_find_hit(ctrl, dc, piko::HitAction::StartRecordHotkey, 3);
    ctrl.on_mouse_up(pt_hk3, pt_hk3);
    ctrl.on_hotkey_record_key(piko::kModAlt, 'Q');
    assert(ctrl.snapshot().confirm_hotkey_open);
    piko::Point pt_no = render_and_find_hit(ctrl, dc, piko::HitAction::ConfirmHotkeyNo);
    ctrl.on_mouse_up(pt_no, pt_no);
    assert(!ctrl.snapshot().confirm_hotkey_open);
    assert(ctrl.snapshot().settings.hotkeys[2].vk == 0); // unchanged default

    // 4. Tray Wi-Fi QR (Same Network / Different Network) & Email (no Bluetooth, no 4G/5G label)
    std::string fpath = (tmp / "demo.pdf").string();
    piko::write_text_file(fpath, "PDFPayload", false);
    ctrl.on_files_dropped({fpath});
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Tray);
    {
        piko::AppState trs = ctrl.snapshot();
        float tw = 0, th = 0, tr = 0;
        piko::compute_target_geometry(trs, tw, th, tr);
        trs.width_spring.snap(tw);
        trs.height_spring.snap(th);
        trs.radius_spring.snap(tr);
        std::vector<piko::HitRegion> trhits;
        dc.drawn_texts.clear();
        dc.capture_draws = true;
        piko::draw_island(dc, trs, tw + 56.0f, th + 42.0f, 28.0f, &trhits);
        dc.capture_draws = false;
        bool saw_same = false, saw_diff = false;
        for (const auto& txt : dc.drawn_texts) {
            assert(txt.find("Bluetooth") == std::string::npos);
            assert(txt.find("4G/5G") == std::string::npos);
            if (txt == "Aynı Ağ (Hızlı)") saw_same = true;
            if (txt == "Farklı Ağ (Yavaş)") saw_diff = true;
        }
        assert(saw_same && saw_diff);
    }
    // Finding #4: Switching to Different Network (Slow) must show 3rd-party warning and NOT auto-upload until explicit user click!
    piko::Point pt_net = render_and_find_hit(ctrl, dc, piko::HitAction::TraySetQrNetworkMode, 1);
    ctrl.on_mouse_up(pt_net, pt_net);
    assert(ctrl.snapshot().tray.qr_internet_mode);
    assert(plat.last_uploaded_file.empty());
    assert(!ctrl.snapshot().tray.qr_active);
    {
        piko::AppState ts = ctrl.snapshot();
        float tw = 0, th = 0, tr = 0;
        piko::compute_target_geometry(ts, tw, th, tr);
        ts.width_spring.snap(tw); ts.height_spring.snap(th); ts.radius_spring.snap(tr);
        dc.drawn_texts.clear();
        dc.capture_draws = true;
        std::vector<piko::HitRegion> thits;
        piko::draw_island(dc, ts, tw + 56.0f, th + 42.0f, 28.0f, &thits);
        dc.capture_draws = false;
        bool saw_warn = false;
        for (const auto& txt : dc.drawn_texts) {
            if (txt.find("3. parti") != std::string::npos || txt.find("3rd-party") != std::string::npos) saw_warn = true;
        }
        assert(saw_warn);
    }
    piko::Point pt_up = render_and_find_hit(ctrl, dc, piko::HitAction::TrayToggleQr);
    ctrl.on_mouse_up(pt_up, pt_up);
    assert(plat.last_uploaded_file == fpath);
    assert(ctrl.snapshot().tray.qr_active && ctrl.snapshot().tray.qr_url == "https://litter.catbox.moe/mock123.txt");
    assert(ctrl.snapshot().tray.qr_size >= 21);

    piko::Point pt_em_tab = render_and_find_hit(ctrl, dc, piko::HitAction::TraySetMode, 1);
    ctrl.on_mouse_up(pt_em_tab, pt_em_tab);
    assert(ctrl.snapshot().tray.mode == piko::TrayShareMode::Email);

    // 4b. Redesigned Clock tab has zero mascot hitbox & cleanly supports Timer + Stopwatch modes
    piko::Point pt_clk = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Clock));
    ctrl.on_mouse_up(pt_clk, pt_clk);
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    {
        piko::AppState cs = ctrl.snapshot();
        float cw = 0, ch = 0, cr = 0;
        piko::compute_target_geometry(cs, cw, ch, cr);
        cs.width_spring.snap(cw);
        cs.height_spring.snap(ch);
        cs.radius_spring.snap(cr);
        std::vector<piko::HitRegion> chits;
        piko::draw_island(dc, cs, cw + 56.0f, ch + 42.0f, 28.0f, &chits);
        for (const auto& hr : chits) {
            assert(hr.action != piko::HitAction::PokeMascot);
        }
        piko::Point pt_sw = render_and_find_hit(ctrl, dc, piko::HitAction::ClockSelectMode, 1);
        ctrl.on_mouse_up(pt_sw, pt_sw);
        assert(ctrl.snapshot().clock_stopwatch_mode);
        piko::Point pt_tm0 = render_and_find_hit(ctrl, dc, piko::HitAction::ClockSelectMode, 0);
        ctrl.on_mouse_up(pt_tm0, pt_tm0);
        assert(!ctrl.snapshot().clock_stopwatch_mode);
    }

    // 5. Remember last active tab when opening Idle with music playing alone vs Split Dual-Island (Timer + Music)
    piko::Point pt_wth = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Weather));
    ctrl.on_mouse_up(pt_wth, pt_wth);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Weather);
    piko::MediaInfo m;
    m.active = true;
    m.playing = true;
    m.title = "Dual Island Song";
    m.artist = "Artist";
    m.player = "Spotify";
    plat.next_media_poll = m;
    ctrl.on_media_update(m);
    ctrl.toggle_expand(); // collapse to Idle while Music plays (NO timer)
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(!piko::idle_split_music_active(ctrl.snapshot()));
    {
        // Clicking Idle pill while Music plays MUST restore Weather (last active tab), NOT Music
        piko::Point pt_idle = render_and_find_hit(ctrl, dc, piko::HitAction::ExpandIsland);
        ctrl.on_mouse_down(pt_idle);
        ctrl.on_mouse_up(pt_idle, pt_idle);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Weather);
    }

    // Now start Timer alongside Music -> Split Dual-Island mode activates!
    ctrl.on_hotkey(piko::HotkeyId::ToggleTimer); // starts timer
    ctrl.toggle_expand(); // collapse to Idle
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    {
        auto s = ctrl.snapshot();
        assert(s.mode == piko::IslandMode::Idle);
        assert(piko::idle_split_music_active(s));
        auto sv = ctrl.shell_visuals();
        assert(sv.split_music_bubble && sv.split_gap == 8.0f);
        assert(sv.pill_w > sv.split_main_w + 20.0f);

        // Clicking detached circular Music bubble opens Music tab directly
        piko::Point pt_bub = render_and_find_hit(ctrl, dc, piko::HitAction::SplitMusicBubble);
        ctrl.on_mouse_down(pt_bub);
        ctrl.on_mouse_up(pt_bub, pt_bub);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Music);

        // Collapse again and click main Timer pill -> opens Clock tab directly
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_tm = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Clock));
        ctrl.on_mouse_down(pt_tm);
        ctrl.on_mouse_up(pt_tm, pt_tm);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Clock);
    }

    ctrl.shutdown();
    assert(plat.idle_watcher_stops >= 1);
    fs::remove_all(tmp, ec);
}

void test_v6_themes_minimal_clock_and_hwinfo() {
    // 1. Binary HWiNFO Shared Memory v2 parser (both v6 264/316 and v7/v8 392/460 element strides)
    auto build_hwinfo_blob = [](uint32_t sens_sz, uint32_t read_sz) {
        std::vector<uint8_t> buf(sizeof(piko::HwinfoSharedMemHeader) + sens_sz * 3 + read_sz * 6, 0);
        piko::HwinfoSharedMemHeader hdr {};
        hdr.signature = piko::kHwinfoMagic;
        hdr.version = 1;
        hdr.revision = 1;
        hdr.poll_time = 1798000000;
        hdr.offset_sensor_section = static_cast<uint32_t>(sizeof(hdr));
        hdr.size_sensor_element = sens_sz;
        hdr.num_sensor_elements = 3;
        hdr.offset_reading_section = hdr.offset_sensor_section + sens_sz * 3;
        hdr.size_reading_element = read_sz;
        hdr.num_reading_elements = 6;
        std::memcpy(buf.data(), &hdr, sizeof(hdr));

        auto put_sensor = [&](uint32_t idx, const char* name) {
            piko::HwinfoSensorElementBase s {};
            s.sensor_id = idx + 1;
            std::snprintf(s.name_orig, sizeof(s.name_orig), "%s", name);
            std::snprintf(s.name_user, sizeof(s.name_user), "%s", name);
            std::memcpy(buf.data() + hdr.offset_sensor_section + idx * sens_sz, &s, sizeof(s));
        };
        auto put_reading = [&](uint32_t idx, uint32_t type, uint32_t sidx, const char* label, const char* unit, double val) {
            piko::HwinfoReadingElementBase r {};
            r.reading_type = type;
            r.sensor_index = sidx;
            r.reading_id = idx + 100;
            std::snprintf(r.label_orig, sizeof(r.label_orig), "%s", label);
            std::snprintf(r.label_user, sizeof(r.label_user), "%s", label);
            std::snprintf(r.unit, sizeof(r.unit), "%s", unit);
            r.value = val;
            std::memcpy(buf.data() + hdr.offset_reading_section + idx * read_sz, &r, sizeof(r));
        };

        put_sensor(0, "CPU [#0]: AMD Ryzen 7 7800X3D: Enhanced");
        put_sensor(1, "GPU [#0]: Intel UHD Graphics");
        put_sensor(2, "GPU [#1]: NVIDIA GeForce RTX 4080");

        put_reading(0, piko::kHwinfoTypeUsage, 0, "Total CPU Usage", "%", 41.6);
        put_reading(1, piko::kHwinfoTypeTemp, 0, "CPU (Tctl/Tdie)", "C", 58.2);
        put_reading(2, piko::kHwinfoTypeUsage, 1, "GPU Core Load", "%", 5.0);
        put_reading(3, piko::kHwinfoTypeTemp, 1, "GPU Temperature", "C", 40.0);
        put_reading(4, piko::kHwinfoTypeUsage, 2, "GPU Core Load", "%", 67.4);
        put_reading(5, piko::kHwinfoTypeTemp, 2, "GPU Temperature", "C", 64.3);
        return buf;
    };

    for (auto strides : std::vector<std::pair<uint32_t, uint32_t>>{{264u, 316u}, {392u, 460u}}) {
        auto blob = build_hwinfo_blob(strides.first, strides.second);
        piko::HardwareStats st;
        assert(piko::parse_hwinfo_shared_mem(blob.data(), blob.size(), st));
        assert(st.hwinfo_connected);
        assert(st.has_cpu_usage && st.cpu_usage_pct == 42);
        assert(st.has_cpu_temp && st.cpu_temp_c == 58);
        assert(st.has_gpu_usage && st.gpu_usage_pct == 67);
        assert(st.has_gpu_temp && st.gpu_temp_c == 64);
    }
    {
        uint8_t bad[64] {};
        piko::HardwareStats st;
        assert(!piko::parse_hwinfo_shared_mem(bad, sizeof(bad), st));
        assert(!st.hwinfo_connected);
    }

    // 2. Controller integration: Minimal Clock tab, Orbit 60fps tick, Hardware Settings tab & 3-Island compact mode
    fs::path tmp = fs::temp_directory_path() / "piko_v6_hwinfo_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);

    piko::Settings cfg;
    cfg.language_chosen = true;
    cfg.language = piko::Language::TR;
    cfg.hover_to_expand = true;
    piko::save_settings(tmp.string(), cfg);

    DummyPlatform plat;
    plat.cfg_dir = tmp.string();
    plat.home = tmp.string();
    plat.mock_hw_ok = true;
    plat.mock_hw_stats.hwinfo_connected = true;
    plat.mock_hw_stats.native_active = true;
    plat.mock_hw_stats.gpu_name = "RTX 3060";
    plat.mock_hw_stats.has_cpu_usage = true;
    plat.mock_hw_stats.cpu_usage_pct = 42;
    plat.mock_hw_stats.has_cpu_temp = true;
    plat.mock_hw_stats.cpu_temp_c = 58;
    plat.mock_hw_stats.has_gpu_usage = true;
    plat.mock_hw_stats.gpu_usage_pct = 67;
    plat.mock_hw_stats.has_gpu_temp = true;
    plat.mock_hw_stats.gpu_temp_c = 64;

    piko::AppController ctrl(&plat);
    ctrl.init();
    DummyCanvas dc;

    // 2a. Ultra-Minimal Clock tab (Timer & Stopwatch): no 100%, no 0s, no Hazir, no wall-clock next to Hizli Sureler
    ctrl.on_hotkey(piko::HotkeyId::ToggleExpand);
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    piko::Point pt_clk = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Clock));
    ctrl.on_mouse_up(pt_clk, pt_clk);
    for (int mode_i = 0; mode_i < 2; ++mode_i) {
        piko::Point pt_m = render_and_find_hit(ctrl, dc, piko::HitAction::ClockSelectMode, mode_i);
        ctrl.on_mouse_up(pt_m, pt_m);
        piko::AppState cs = ctrl.snapshot();
        float cw = 0, ch = 0, cr = 0;
        piko::compute_target_geometry(cs, cw, ch, cr);
        cs.width_spring.snap(cw);
        cs.height_spring.snap(ch);
        cs.radius_spring.snap(cr);
        std::vector<piko::HitRegion> chits;
        dc.drawn_texts.clear();
        dc.capture_draws = true;
        piko::draw_island(dc, cs, cw + 56.0f, ch + 42.0f, 28.0f, &chits);
        dc.capture_draws = false;
        for (const auto& t : dc.drawn_texts) {
            assert(t != "100%");
            assert(t != "0s");
            assert(t != "Hazır");
            assert(t != "Ready");
            assert(t.find("Seans") == std::string::npos);
        }
        for (const auto& hr : chits) {
            assert(hr.action != piko::HitAction::PokeMascot);
        }
    }

    // 2b. Settings > Hardware tab toggles (no CPU °C, no bottom explanation text) & Detached Compact Hardware Side Pill
    ctrl.open_settings();
    ctrl.on_mouse_move({350.0f, 150.0f});
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    piko::Point pt_hw_tab = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Hardware));
    ctrl.on_mouse_up(pt_hw_tab, pt_hw_tab);
    assert(ctrl.snapshot().settings_tab == piko::SettingsTab::Hardware);
    assert(ctrl.snapshot().hw.hwinfo_connected && ctrl.snapshot().hw.gpu_temp_c == 64);
    {
        piko::AppState hs = ctrl.snapshot();
        float hw = 0, hh = 0, hr_r = 0;
        piko::compute_target_geometry(hs, hw, hh, hr_r);
        hs.width_spring.snap(hw); hs.height_spring.snap(hh); hs.radius_spring.snap(hr_r);
        std::vector<piko::HitRegion> hhits;
        dc.drawn_texts.clear();
        dc.capture_draws = true;
        piko::draw_island(dc, hs, hw + 56.0f, hh + 42.0f, 28.0f, &hhits);
        dc.capture_draws = false;
        for (const auto& hr : hhits) {
            assert(!(hr.action == piko::HitAction::ToggleHwSetting && hr.param == 2));
        }
        for (const auto& t : dc.drawn_texts) {
            assert(t != "CPU °C");
            assert(t.find("CPU Sıcaklığı") == std::string::npos);
            assert(t.find("CPU Temp") == std::string::npos);
            assert(t.find("Görev Yöneticisi") == std::string::npos);
            assert(t.find("Task Manager") == std::string::npos);
        }
    }
    assert(plat.sound_count == 0);

    // Verify v5.0 default: Hardware mini-island ON & Left; test Right switch + hover/click + Left triple island
    assert(ctrl.snapshot().settings.hw_show_island && ctrl.snapshot().settings.hw_on_left);
    piko::Point pt_right = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleHwSetting, 5);
    ctrl.on_mouse_up(pt_right, pt_right);
    assert(!ctrl.snapshot().settings.hw_on_left);

    // Collapse to Idle -> verify detached Hardware Side Pill on Right (native CPU% + GPU% + GPU°C)
    ctrl.toggle_expand();
    ctrl.on_mouse_leave();
    for (int i = 0; i < 120; ++i) ctrl.on_tick(1.0 / 120.0);
    {
        auto s = ctrl.snapshot();
        assert(s.mode == piko::IslandMode::Idle);
        assert(piko::hw_island_active(s));
        auto sv = ctrl.shell_visuals();
        assert(sv.hw_pill_visible && sv.hw_pill_w >= 110.0f);
        assert(sv.hw_pill_x > sv.split_main_x + sv.split_main_w);

        // Hovering the Hardware side pill must NOT auto-expand prematurely
        piko::Point pt_hwp = render_and_find_hit(ctrl, dc, piko::HitAction::OpenHardwareSettings);
        ctrl.on_mouse_move(pt_hwp);
        for (int i = 0; i < 30; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        // Clicking the Hardware side pill opens Settings > Hardware directly
        ctrl.on_mouse_down(pt_hwp);
        ctrl.on_mouse_up(pt_hwp, pt_hwp);
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Settings);
        assert(ctrl.snapshot().settings_tab == piko::SettingsTab::Hardware);
    }

    // Switch Hardware pill to Left side & start Timer + Music -> verify 3-Island simultaneous compact mode!
    ctrl.on_mouse_move({350.0f, 150.0f});
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    piko::Point pt_left = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleHwSetting, 6);
    ctrl.on_mouse_up(pt_left, pt_left);
    assert(ctrl.snapshot().settings.hw_on_left);

    piko::MediaInfo m;
    m.active = true;
    m.playing = true;
    m.title = "Triple Island";
    m.artist = "Artist";
    m.player = "Spotify";
    plat.next_media_poll = m;
    ctrl.on_media_update(m);
    ctrl.on_hotkey(piko::HotkeyId::ToggleTimer);
    ctrl.toggle_expand();
    ctrl.on_mouse_leave();
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    {
        auto s = ctrl.snapshot();
        assert(s.mode == piko::IslandMode::Idle);
        assert(piko::idle_split_music_active(s) && piko::hw_island_active(s));
        auto sv = ctrl.shell_visuals();
        assert(sv.split_music_bubble && sv.hw_pill_visible);
        // Order on Left mode: [Hardware Pill] [gap] [Main Timer Pill] [gap] [Music Circle]
        assert(sv.hw_pill_x + sv.hw_pill_w < sv.split_main_x);
        assert(sv.split_main_x + sv.split_main_w < sv.split_music_x);
    }

    // 2c. Music tab right-corner Volume Slider (drag, mute toggle, wheel scroll, right of transport)
    {
        ctrl.on_hotkey(piko::HotkeyId::ToggleExpand);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_mus = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Music));
        ctrl.on_mouse_up(pt_mus, pt_mus);
        for (int i = 0; i < 60; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Music);

        piko::AppState ms = ctrl.snapshot();
        float mw = 0, mh = 0, mr = 0;
        piko::compute_target_geometry(ms, mw, mh, mr);
        ms.width_spring.snap(mw); ms.height_spring.snap(mh); ms.radius_spring.snap(mr);
        std::vector<piko::HitRegion> mhits;
        piko::draw_island(dc, ms, mw + 56.0f, mh + 42.0f, 28.0f, &mhits);
        piko::Rect next_r{}, mute_r{}, track_r{};
        bool got_next = false, got_mute = false, got_track = false;
        for (const auto& hr : mhits) {
            if (hr.action == piko::HitAction::MediaNext) { next_r = hr.rect; got_next = true; }
            if (hr.action == piko::HitAction::VolumeToggleMute) { mute_r = hr.rect; got_mute = true; }
            if (hr.action == piko::HitAction::VolumeSliderTrack) { track_r = hr.rect; got_track = true; }
        }
        assert(got_next && got_mute && got_track);
        // Volume bar MUST sit to the right of MediaNext transport button and flush to the right side
        assert(mute_r.x > next_r.x + next_r.w);
        assert(track_r.x > mute_r.x);

        // Render via controller so hit_regions_ are live, then drag volume to ~80%
        ctrl.render(dc, mw + 56.0f, mh + 42.0f);
        piko::Point pt_vstart{track_r.x + track_r.w * 0.25f, track_r.y + track_r.h * 0.5f};
        piko::Point pt_vend{track_r.x + track_r.w * 0.80f, track_r.y + track_r.h * 0.5f};
        ctrl.on_mouse_down(pt_vstart);
        assert(ctrl.snapshot().dragging_volume_slider);
        ctrl.on_mouse_move(pt_vend);
        ctrl.on_mouse_up(pt_vend, pt_vend);
        assert(!ctrl.snapshot().dragging_volume_slider);
        assert(std::fabs(ctrl.snapshot().system_volume - 0.80f) < 0.04f);
        assert(plat.set_volume_calls >= 2);
        assert(std::fabs(plat.mock_volume - 0.80f) < 0.04f);

        // Click mute icon -> mutes; click again -> unmutes
        piko::Point pt_mute{mute_r.x + mute_r.w * 0.5f, mute_r.y + mute_r.h * 0.5f};
        ctrl.on_mouse_down(pt_mute);
        ctrl.on_mouse_up(pt_mute, pt_mute);
        assert(ctrl.snapshot().system_muted && plat.mock_muted && plat.set_mute_calls >= 1);
        ctrl.on_mouse_down(pt_mute);
        ctrl.on_mouse_up(pt_mute, pt_mute);
        assert(!ctrl.snapshot().system_muted && !plat.mock_muted);

        // Mouse wheel over volume track adjusts by +5%
        float before_scroll = ctrl.snapshot().system_volume;
        ctrl.on_mouse_move(pt_vend);
        ctrl.on_scroll(120.0f);
        assert(ctrl.snapshot().system_volume > before_scroll + 0.03f);
    }

    // 2d. Home Layout rename ("Bölünmüş" / "Split"), music transport controls on ALL 6 Home layouts,
    //     and collapse/expand animation glitch regression tests
    {
        // Verify Settings > Layout shows "Bölünmüş" (TR) and NOT "İsviçre Hat"
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_lay = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Layout));
        ctrl.on_mouse_up(pt_lay, pt_lay);
        {
            piko::AppState ls = ctrl.snapshot();
            float lw = 0, lh = 0, lr = 0;
            piko::compute_target_geometry(ls, lw, lh, lr);
            ls.width_spring.snap(lw); ls.height_spring.snap(lh); ls.radius_spring.snap(lr);
            std::vector<piko::HitRegion> lhits;
            dc.drawn_texts.clear();
            dc.capture_draws = true;
            piko::draw_island(dc, ls, lw + 56.0f, lh + 42.0f, 28.0f, &lhits);
            dc.capture_draws = false;
            bool found_bolunmus = false;
            for (const auto& t : dc.drawn_texts) {
                if (t == "Bölünmüş") found_bolunmus = true;
                assert(t != "İsviçre Hat" && t != "Swiss Rail");
            }
            assert(found_bolunmus);
        }

        // Verify ALL 6 Home layouts expose Prev / Play-Pause / Next controls when music is active
        piko::Point pt_hm = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Home));
        ctrl.on_mouse_up(pt_hm, pt_hm);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Home);
        assert(ctrl.snapshot().media.active);

        for (int hl = 0; hl < piko::kHomeLookCount; ++hl) {
            piko::AppState hs = ctrl.snapshot();
            hs.settings.home_look = static_cast<piko::HomeLook>(hl);
            float hw = 0, hh = 0, hr_r = 0;
            piko::compute_target_geometry(hs, hw, hh, hr_r);
            hs.width_spring.snap(hw); hs.height_spring.snap(hh); hs.radius_spring.snap(hr_r);
            std::vector<piko::HitRegion> hhits;
            piko::draw_island(dc, hs, hw + 56.0f, hh + 42.0f, 28.0f, &hhits);
            bool has_prev = false, has_play = false, has_next = false;
            for (const auto& hr : hhits) {
                if (hr.action == piko::HitAction::MediaPrev) has_prev = true;
                if (hr.action == piko::HitAction::MediaPlayPause) has_play = true;
                if (hr.action == piko::HitAction::MediaNext) has_next = true;
            }
            assert(has_prev && has_play && has_next);
        }

        // Verify clicking MediaNext directly on Home triggers "next" without leaving Home tab
        plat.last_media_cmd.clear();
        piko::Point pt_hn = render_and_find_hit(ctrl, dc, piko::HitAction::MediaNext);
        ctrl.on_mouse_down(pt_hn);
        ctrl.on_mouse_up(pt_hn, pt_hn);
        assert(plat.last_media_cmd == "next");
        assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Home);

        // Animation glitch regression:
        // (1) Mid-collapse from Expanded with hw_show_island=true MUST NOT split into tall twin boxes
        piko::AppState anim_s = ctrl.snapshot();
        anim_s.settings.hw_show_island = true;
        anim_s.mode = piko::IslandMode::Idle;
        anim_s.width_spring.snap(680.0f);
        anim_s.height_spring.snap(260.0f);
        anim_s.radius_spring.snap(26.0f);
        auto sv_col = piko::compute_shell_visuals(anim_s, 840.0f, 440.0f, 28.0f);
        assert(!sv_col.hw_pill_visible && !sv_col.split_music_bubble && !sv_col.spot_btn_visible);
        assert(sv_col.eye_fade == 0.0f);

        // (2) Early expand from Idle MUST keep content_fade == 0 until pill opens cleanly in height too
        anim_s.mode = piko::IslandMode::Expanded;
        anim_s.was_compact_transition = true;
        anim_s.width_spring.snap(520.0f);
        anim_s.height_spring.snap(95.0f);
        auto sv_exp = piko::compute_shell_visuals(anim_s, 840.0f, 440.0f, 28.0f);
        assert(sv_exp.content_fade == 0.0f);
    }

    ctrl.shutdown();
    fs::remove_all(tmp, ec);
}

void test_update_checker_and_alert() {
    // 1. Semantic version comparator
    assert(piko::is_newer_version("v5.4", "5.3"));
    assert(piko::is_newer_version("v5.3.1", "5.3"));
    assert(piko::is_newer_version("v5.10", "5.3"));
    assert(piko::is_newer_version("6.0", "5.3"));
    assert(!piko::is_newer_version("v5.3", "5.3"));
    assert(!piko::is_newer_version("v5.3.0", "5.3"));
    assert(!piko::is_newer_version("v5.2", "5.3"));
    assert(!piko::is_newer_version("invalid", "5.3"));

    // 2. GitHub Releases JSON parser (rejects draft/prerelease & untrusted external html_url)
    piko::UpdateInfo uinfo;
    assert(!piko::parse_github_latest_release(R"json({"tag_name":"v5.4","draft":true})json", "5.3", uinfo));
    assert(!piko::parse_github_latest_release(R"json({"tag_name":"v5.4","prerelease":true})json", "5.3", uinfo));
    assert(!piko::parse_github_latest_release(R"json({"tag_name":"v5.3","name":"Same"})json", "5.3", uinfo));
    assert(piko::parse_github_latest_release(
        R"json({"tag_name":"v5.4","name":"Piko Island v5.4","html_url":"https://evil.example/payload"})json",
        "5.3", uinfo));
    assert(uinfo.available && uinfo.version_tag == "v5.4");
    assert(uinfo.release_url == "https://github.com/PNGus2450/Piko-Island/releases/latest");

    assert(piko::parse_github_latest_release(
        R"json({"tag_name":"v5.4","name":"Piko Island v5.4","html_url":"https://github.com/PNGus2450/Piko-Island/releases/tag/v5.4"})json",
        "5.3", uinfo));
    assert(uinfo.release_url == "https://github.com/PNGus2450/Piko-Island/releases/tag/v5.4");

    // 3. Live AppController startup update check (4s delay) -> UpdateAlert popup + notification chime + click open + anti-spam
    fs::path tmp = fs::temp_directory_path() / "piko_update_alert_test";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp);

    piko::Settings cfg;
    cfg.language_chosen = true;
    cfg.language = piko::Language::TR;
    cfg.weather_enabled = false;
    cfg.quiet_mode = false;
    piko::save_settings(tmp.string(), cfg);

    DummyPlatform plat;
    plat.cfg_dir = tmp.string();
    plat.next_get_resp = piko::HttpResponse{
        200,
        R"json({"tag_name":"v9.9","name":"Piko Island v9.9","html_url":"https://github.com/PNGus2450/Piko-Island/releases/tag/v9.9"})json",
        ""
    };

    piko::AppController ctrl(&plat);
    ctrl.init();
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(plat.sound_count == 0);

    // Trigger 4 startup ticks -> automatically queries GitHub Releases and pops UpdateAlert + plays notification chime
    for (int i = 0; i < 4; ++i) ctrl.on_second_tick();
    assert(plat.last_get_url == "https://api.github.com/repos/PNGus2450/Piko-Island/releases/latest");
    {
        auto st = ctrl.snapshot();
        assert(st.mode == piko::IslandMode::UpdateAlert);
        assert(st.update_alert_active);
        assert(st.update.version_tag == "v9.9");
        assert(st.update_alert_ttl > 9.0);
        assert(plat.sound_count == 1 && plat.last_sound == piko::SoundKind::Done);
    }

    // Hover pauses countdown; clicking Update card opens GitHub Release URL and collapses cleanly
    DummyCanvas dc;
    for (int i = 0; i < 30; ++i) ctrl.on_tick(1.0 / 60.0);
    piko::Point pt_upd = render_and_find_hit(ctrl, dc, piko::HitAction::OpenUpdateAlert);
    ctrl.on_mouse_move(pt_upd);
    double ttl_hov = ctrl.snapshot().update_alert_ttl;
    for (int i = 0; i < 20; ++i) ctrl.on_tick(0.05);
    assert(ctrl.snapshot().update_alert_ttl == ttl_hov);
    ctrl.on_mouse_down(pt_upd);
    ctrl.on_mouse_up(pt_upd, pt_upd);
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(!ctrl.snapshot().update_alert_active);
    assert(plat.last_opened_url == "https://github.com/PNGus2450/Piko-Island/releases/tag/v9.9");

    // Re-checking the same version tag must NOT re-pop or replay sound
    ctrl.check_for_updates();
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(plat.sound_count == 1);

    // 4. Manual check from Settings > General: UpToDate -> UpdateAvailable -> OpenUpdateRelease -> Offline -> Error
    ctrl.open_settings();
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Settings);
    assert(ctrl.snapshot().settings_tab == piko::SettingsTab::General);

    // 4a. When latest tag matches current version -> status becomes UpToDate and Check button stays rendered
    plat.next_get_resp = piko::HttpResponse{
        200,
        std::string(R"json({"tag_name":"v)json") + piko::kAppVersion + R"json(","name":"Current"})json",
        ""
    };
    ctrl.check_for_updates(true);
    {
        auto st = ctrl.snapshot();
        assert(!st.update.available);
        assert(st.update.check_state == piko::UpdateCheckState::UpToDate);
    }
    piko::Point pt_chk = render_and_find_hit(ctrl, dc, piko::HitAction::CheckForUpdates);

    // 4b. Clicking CheckForUpdates when newer release exists -> switches button to OpenUpdateRelease without closing Settings
    plat.next_get_resp = piko::HttpResponse{
        200,
        R"json({"tag_name":"v9.9","name":"Piko Island v9.9","html_url":"https://github.com/PNGus2450/Piko-Island/releases/tag/v9.9"})json",
        ""
    };
    plat.last_opened_url.clear();
    ctrl.on_mouse_down(pt_chk);
    ctrl.on_mouse_up(pt_chk, pt_chk);
    {
        auto st = ctrl.snapshot();
        assert(st.mode == piko::IslandMode::Expanded);
        assert(st.update.available);
        assert(st.update.check_state == piko::UpdateCheckState::UpdateAvailable);
        assert(plat.sound_count == 2);
    }
    piko::Point pt_open_rel = render_and_find_hit(ctrl, dc, piko::HitAction::OpenUpdateRelease);
    ctrl.on_mouse_down(pt_open_rel);
    ctrl.on_mouse_up(pt_open_rel, pt_open_rel);
    assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
    assert(plat.last_opened_url == "https://github.com/PNGus2450/Piko-Island/releases/tag/v9.9");

    // 4c. Manual check when HTTP error -> Error state
    plat.next_get_resp = piko::HttpResponse{500, "", "Server error"};
    ctrl.check_for_updates(true);
    assert(ctrl.snapshot().update.check_state == piko::UpdateCheckState::Error);

    // 4d. Manual check when offline -> Offline state
    plat.online = false;
    ctrl.on_second_tick();
    ctrl.check_for_updates(true);
    assert(ctrl.snapshot().update.check_state == piko::UpdateCheckState::Offline);
    plat.online = true;

    // A newer tag when quiet_mode == true must NOT pop or play sound
    ctrl.on_mouse_leave();
    {
        cfg.quiet_mode = true;
        piko::save_settings(tmp.string(), cfg);
    }
    ctrl.shutdown();

    DummyPlatform qplat;
    qplat.cfg_dir = tmp.string();
    qplat.next_get_resp = piko::HttpResponse{
        200,
        R"json({"tag_name":"v9.9","name":"Piko Island v9.9","html_url":"https://github.com/PNGus2450/Piko-Island/releases/tag/v9.9"})json",
        ""
    };
    piko::AppController qctrl(&qplat);
    qctrl.init();
    for (int i = 0; i < 4; ++i) qctrl.on_second_tick();
    assert(qctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(qplat.sound_count == 0);
    qctrl.shutdown();

    fs::remove_all(tmp, ec);
}

void test_spotlight_engine_and_security() {
    // 1. Pure C++17 Calculator & Unit Converter tests
    {
        std::string ans, det;
        assert(piko::evaluate_spotlight_math("250 * 1.18", piko::Language::EN, ans, det));
        assert(ans == "295");
        assert(piko::evaluate_spotlight_math("sqrt(144) + 8", piko::Language::EN, ans, det));
        assert(ans == "20");
        assert(piko::evaluate_spotlight_math("200 + 18%", piko::Language::EN, ans, det));
        assert(ans == "236");
        assert(piko::evaluate_spotlight_math("15% of 800", piko::Language::EN, ans, det));
        assert(ans == "120");
        assert(piko::evaluate_spotlight_math("25 c to f", piko::Language::EN, ans, det));
        assert(ans.find("77") != std::string::npos);
        assert(piko::evaluate_spotlight_math("180 cm to ft", piko::Language::EN, ans, det));
        assert(ans.find("5.9") != std::string::npos);
        assert(!piko::evaluate_spotlight_math("10 / 0", piko::Language::EN, ans, det));
        assert(!piko::evaluate_spotlight_math("hello world", piko::Language::EN, ans, det));
    }

    // 2. Risky executable & sensitive path guards
    assert(piko::is_risky_executable_extension(".exe"));
    assert(piko::is_risky_executable_extension(".bat"));
    assert(piko::is_risky_executable_extension(".ps1"));
    assert(piko::is_risky_executable_extension(".sh"));
    assert(piko::is_risky_executable_extension(".dmg"));
    assert(piko::is_risky_executable_extension(".lnk"));
    assert(!piko::is_risky_executable_extension(".pdf"));
    assert(!piko::is_risky_executable_extension(".txt"));
    assert(!piko::is_risky_executable_extension(".png"));
    assert(piko::is_sensitive_segment_name(".ssh"));
    assert(piko::is_sensitive_segment_name("keychains"));
    assert(piko::is_sensitive_filename(".env"));
    assert(piko::is_sensitive_filename("private.pem"));
    assert(piko::is_sensitive_filename("vault.kdbx"));

    // 3. Sandboxed local file scanner security test
    fs::path tmp_root = fs::temp_directory_path() / "piko_spotlight_sec_test";
    fs::path outside_dir = fs::temp_directory_path() / "piko_spotlight_outside_secret";
    std::error_code ec;
    fs::remove_all(tmp_root, ec);
    fs::remove_all(outside_dir, ec);
    fs::create_directories(tmp_root / "Documents" / "Projects");
    fs::create_directories(tmp_root / "Documents" / ".ssh");
    fs::create_directories(tmp_root / "Documents" / "Keychains");
    fs::create_directories(tmp_root / "Downloads" / "Untrusted.app" / "Contents");
    fs::create_directories(tmp_root / "AppData" / "Roaming");
    fs::create_directories(outside_dir);

    piko::write_text_file((tmp_root / "Documents" / "quarterly_report.pdf").string(), "PDFDATA", false);
    piko::write_text_file((tmp_root / "Documents" / ".env").string(), "SECRET=123", false);
    piko::write_text_file((tmp_root / "Documents" / "private.pem").string(), "KEY", false);
    piko::write_text_file((tmp_root / "Documents" / "vault.kdbx").string(), "KDBX", false);
    piko::write_text_file((tmp_root / "Documents" / "config.json").string(), "{}", false);
    piko::write_text_file((tmp_root / "Documents" / ".ssh" / "id_rsa").string(), "SSHKEY", false);
    piko::write_text_file((tmp_root / "Documents" / "Keychains" / "login.keychain-db").string(), "KC", false);
    piko::write_text_file((tmp_root / "Downloads" / "setup_tool.bat").string(), "echo hi", false);
    piko::write_text_file((tmp_root / "Downloads" / "Untrusted.app" / "Contents" / "Info.plist").string(), "PLIST", false);
    piko::write_text_file((tmp_root / "AppData" / "Roaming" / "tokens.txt").string(), "TOK", false);
    piko::write_text_file((outside_dir / "outside.txt").string(), "OUTSIDE", false);

    // Try creating a symlink escape (may fail without privilege on Windows, test if created)
    bool symlink_created = false;
    fs::create_symlink(outside_dir / "outside.txt", tmp_root / "Documents" / "escape_link.txt", ec);
    if (!ec) symlink_created = true;
    ec.clear();

    auto scanned = piko::scan_safe_user_files(tmp_root.string());
    bool found_report = false;
    bool found_projects = false;
    bool found_bat = false;
    bool bat_marked_risky = false;
    bool found_app_bundle = false;
    bool app_bundle_risky = false;
    for (const auto& f : scanned) {
        assert(f.name != ".env");
        assert(f.name != "private.pem");
        assert(f.name != "vault.kdbx");
        assert(f.name != "config.json");
        assert(f.name != "id_rsa");
        assert(f.name != "login.keychain-db");
        assert(f.name != "tokens.txt");
        assert(f.name != "escape_link.txt");
        assert(f.name != "Info.plist");
        if (f.name == "quarterly_report.pdf") found_report = true;
        if (f.name == "Projects" && f.is_dir) found_projects = true;
        if (f.name == "setup_tool.bat") {
            found_bat = true;
            bat_marked_risky = f.is_risky_exec;
        }
        if (f.name == "Untrusted.app") {
            found_app_bundle = true;
            app_bundle_risky = f.is_risky_exec;
        }
    }
    assert(found_report);
    assert(found_projects);
    assert(found_bat && bat_marked_risky);
    assert(found_app_bundle && app_bundle_risky);

    // UTF-8 safe clipboard preview truncation (must never split multi-byte Turkish codepoints)
    {
        std::vector<piko::ClipItem> clips;
        piko::ClipItem ci;
        ci.text = "Şğüöçıİ Şğüöçıİ Şğüöçıİ Şğüöçıİ Şğüöçıİ Şğüöçıİ Şğüöçıİ Şğüöçıİ Şğüöçıİ";
        clips.push_back(ci);
        auto res = piko::build_spotlight_results("", piko::SpotlightScope::Clipboard, piko::Language::TR, false, {}, {}, clips);
        assert(!res.empty());
        const std::string& t = res[0].title;
        assert(t.size() >= 3 && t.substr(t.size() - 3) == "...");
        // Verify valid UTF-8 byte sequence before "..."
        size_t body_len = t.size() - 3;
        size_t i = 0;
        while (i < body_len) {
            unsigned char b = static_cast<unsigned char>(t[i]);
            if (b < 0x80) i += 1;
            else if ((b & 0xE0) == 0xC0) { assert(i + 1 < body_len); i += 2; }
            else if ((b & 0xF0) == 0xE0) { assert(i + 2 < body_len); i += 3; }
            else if ((b & 0xF8) == 0xF0) { assert(i + 3 < body_len); i += 4; }
            else { assert(false); }
        }
    }

    // Boundary validation checks
    auto roots = piko::safe_spotlight_roots(tmp_root.string());
    assert(!roots.empty());
    assert(piko::is_path_within_safe_roots((tmp_root / "Documents" / "quarterly_report.pdf").string(), roots));
    assert(!piko::is_path_within_safe_roots((outside_dir / "outside.txt").string(), roots));
    assert(!piko::is_path_within_safe_roots((tmp_root / "Documents" / ".env").string(), roots));
    assert(!piko::is_path_within_safe_roots((tmp_root / "AppData" / "Roaming" / "tokens.txt").string(), roots));
    assert(!piko::is_path_within_safe_roots("\\\\evil-host\\share\\payload.exe", roots));
    assert(!piko::is_path_within_safe_roots((tmp_root / "Documents" / ".." / "AppData" / "Roaming" / "tokens.txt").string(), roots));
    if (symlink_created) {
        assert(!piko::is_path_within_safe_roots((tmp_root / "Documents" / "escape_link.txt").string(), roots));
    }

    // 4. End-to-end AppController Spotlight UI, shortcut, execution & security guard tests
    fs::path cfg_dir = tmp_root / "piko_cfg";
    fs::create_directories(cfg_dir);
    piko::Settings cfg = piko::load_settings(cfg_dir.string());
    cfg.language_chosen = true;
    cfg.language = piko::Language::EN;
    cfg.hotkeys[5] = piko::HotkeyBinding{piko::kModCtrl | piko::kModAlt, 'K'};
    piko::save_settings(cfg_dir.string(), cfg);
    {
        piko::Settings reloaded = piko::load_settings(cfg_dir.string());
        assert(reloaded.hotkeys[5].mods == (piko::kModCtrl | piko::kModAlt) && reloaded.hotkeys[5].vk == 'K');
    }

    DummyPlatform plat;
    plat.cfg_dir = cfg_dir.string();
    plat.home = tmp_root.string();

    piko::AppController ctrl(&plat);
    ctrl.init();
    // Wait briefly for background spotlight index scan to complete
    for (int w = 0; w < 60; ++w) {
        if (!ctrl.snapshot().spotlight_indexing) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    assert(!ctrl.snapshot().spotlight_indexing);
    assert(plat.last_hotkeys[5].vk == 'K');

    DummyCanvas dc;

    // 4a. Trigger ToggleSpotlight hotkey -> Stage 1 TopRetracting -> Stage 2 Photo 1 liquid bubble bloom!
    auto settle_ticks = [&](int n = 45) {
        for (int i = 0; i < n; ++i) ctrl.on_tick(1.0 / 60.0);
    };
    ctrl.on_hotkey(piko::HotkeyId::ToggleSpotlight);
    {
        auto st = ctrl.snapshot();
        assert(st.spotlight_phase == piko::SpotlightPhase::TopRetracting);
        assert(st.mode == piko::IslandMode::Idle);
        ctrl.on_tick(0.06); // mid-retract
        auto sv_mid = ctrl.shell_visuals();
        assert(sv_mid.window_scale_x < 0.95f && sv_mid.window_scale_y < 0.95f);
        assert(sv_mid.window_y_nudge < -1.0f);
        assert(sv_mid.window_alpha < 0.95f);
    }
    settle_ticks(45);
    {
        auto st = ctrl.snapshot();
        assert(st.mode == piko::IslandMode::Spotlight);
        assert(st.spotlight_phase == piko::SpotlightPhase::SpotlightOpen);
        auto sv = ctrl.shell_visuals();
        assert(sv.spotlight_compact_circles);
        assert(!sv.use_gpu_shell);
        assert(std::fabs(sv.target_w - 682.0f) < 1.0f);
        assert(std::fabs(sv.target_h - 52.0f) < 1.0f);
        for (int i = 0; i < 5; ++i) {
            assert(sv.spotlight_bubbles[i].visible && sv.spotlight_bubbles[i].alpha > 0.98f);
        }
    }

    // Click Files scope circle (param = 2) -> expands to Photo 2 panel
    piko::Point pt_files = render_and_find_hit(ctrl, dc, piko::HitAction::SpotlightSelectScope, 2);
    ctrl.on_mouse_down(pt_files);
    ctrl.on_mouse_up(pt_files, pt_files);
    settle_ticks(60);
    {
        auto st = ctrl.snapshot();
        assert(st.mode == piko::IslandMode::Spotlight);
        assert(st.spotlight_scope == piko::SpotlightScope::Files);
        auto sv = ctrl.shell_visuals();
        assert(!sv.spotlight_compact_circles);
        assert(sv.use_gpu_shell);
        assert(std::fabs(sv.target_w - 660.0f) < 1.0f);
        assert(sv.target_h > 180.0f);
    }

    // Switch back to All via Tab cycling (Files -> Actions -> Clips -> All)
    ctrl.on_key_special(4, false); // Actions
    ctrl.on_key_special(4, false); // Clips
    ctrl.on_key_special(4, false); // All
    assert(ctrl.snapshot().spotlight_scope == piko::SpotlightScope::All);

    // 4b. Instant math calculation + Enter copies result and smoothly closes Spotlight -> TopReemerging -> Idle
    for (char ch : std::string("250 * 1.18")) ctrl.on_key_char(std::string(1, ch));
    {
        auto st = ctrl.snapshot();
        assert(!st.spotlight_results.empty());
        assert(st.spotlight_results[0].kind == piko::SpotlightItemKind::Calculator);
        assert(st.spotlight_results[0].title == "= 295");
        assert(st.spotlight_results[0].payload == "295");
    }
    ctrl.on_key_special(2, false); // Enter
    assert(plat.clipboard == "295");
    assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::SpotlightClosing);
    settle_ticks(12); // finishes SpotlightClosing -> enters TopReemerging
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::TopReemerging);
    settle_ticks(50);
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::None);

    // 4c. Typing during TopRetracting immediately promotes to Spotlight (zero lost keystrokes!)
    //     Risky executable file in Downloads -> Enter MUST reveal_file, NEVER open_file_safely!
    ctrl.toggle_spotlight();
    assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::TopRetracting);
    plat.last_opened_file.clear();
    plat.last_revealed_file.clear();
    for (char ch : std::string("setup_tool.bat")) ctrl.on_key_char(std::string(1, ch));
    {
        auto st = ctrl.snapshot();
        assert(st.mode == piko::IslandMode::Spotlight);
        assert(!st.spotlight_results.empty());
        assert(st.spotlight_results[0].kind == piko::SpotlightItemKind::File);
        assert(st.spotlight_results[0].is_risky_exec);
    }
    ctrl.on_key_special(2, false); // Enter
    assert(plat.last_opened_file.empty());
    assert(plat.last_revealed_file.find("setup_tool.bat") != std::string::npos);
    settle_ticks(60);

    // 4d. Safe PDF in Documents -> Enter calls open_file_safely; Ctrl+Enter calls reveal_file
    ctrl.toggle_spotlight();
    plat.last_opened_file.clear();
    plat.last_revealed_file.clear();
    for (char ch : std::string("quarterly_report.pdf")) ctrl.on_key_char(std::string(1, ch));
    ctrl.on_key_special(2, false); // Enter -> open_file_safely
    assert(plat.last_opened_file.find("quarterly_report.pdf") != std::string::npos);
    settle_ticks(60);

    ctrl.toggle_spotlight();
    plat.last_opened_file.clear();
    plat.last_revealed_file.clear();
    for (char ch : std::string("quarterly_report.pdf")) ctrl.on_key_char(std::string(1, ch));
    ctrl.on_key_special(2, true); // Ctrl/Cmd+Enter -> reveal_file
    assert(plat.last_opened_file.empty());
    assert(plat.last_revealed_file.find("quarterly_report.pdf") != std::string::npos);
    settle_ticks(60);

    // 4e. Web search bang ("g piko") -> safe HTTPS search URL
    ctrl.toggle_spotlight();
    plat.last_opened_url.clear();
    for (char ch : std::string("g piko")) ctrl.on_key_char(std::string(1, ch));
    ctrl.on_key_special(2, false);
    assert(plat.last_opened_url == "https://www.google.com/search?q=piko");
    settle_ticks(60);

    // 4f. Lock Screen built-in action
    ctrl.toggle_spotlight();
    plat.lock_screen_calls = 0;
    for (char ch : std::string("lock screen")) ctrl.on_key_char(std::string(1, ch));
    ctrl.on_key_special(2, false);
    assert(plat.lock_screen_calls == 1);
    settle_ticks(60);

    // 4g. Esc closes Spotlight smoothly through SpotlightClosing -> TopReemerging -> Idle
    ctrl.toggle_spotlight();
    settle_ticks(45);
    assert(ctrl.snapshot().mode == piko::IslandMode::Spotlight);
    ctrl.on_key_special(3, false); // Esc
    assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::SpotlightClosing);
    settle_ticks(60);
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
    assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::None);

    // 4h. Right-side compact Spotlight button: visible by default, hover does NOT expand island, click opens Spotlight, Settings toggle hides/shows it
    {
        auto st = ctrl.snapshot();
        assert(st.settings.show_spotlight_button);
        auto sv = ctrl.shell_visuals();
        assert(sv.spot_btn_visible);
        assert(std::fabs((sv.spot_btn_x + sv.spot_btn_d) - sv.pill_w) < 1.0f);

        // Hover over Spotlight button with hover_to_expand == true MUST NOT auto-expand the Island
        piko::Point pt_sbtn = render_and_find_hit(ctrl, dc, piko::HitAction::OpenSpotlight);
        ctrl.on_mouse_move(pt_sbtn);
        assert(ctrl.snapshot().hovered_action == piko::HitAction::OpenSpotlight);
        for (int i = 0; i < 30; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        // Clicking the Spotlight button triggers liquid Spotlight transition!
        ctrl.on_mouse_down(pt_sbtn);
        ctrl.on_mouse_up(pt_sbtn, pt_sbtn);
        assert(ctrl.snapshot().spotlight_phase == piko::SpotlightPhase::TopRetracting);
        settle_ticks(45);
        assert(ctrl.snapshot().mode == piko::IslandMode::Spotlight);
        ctrl.on_key_special(3, false); // Esc
        settle_ticks(60);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

        // Toggle OFF in Settings -> General (param 7) hides the Spotlight button & persists in config.json
        float w_with_btn = ctrl.shell_visuals().target_w;
        ctrl.open_settings();
        settle_ticks(45);
        piko::Point pt_sbtog = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 7);
        ctrl.on_mouse_down(pt_sbtog);
        ctrl.on_mouse_up(pt_sbtog, pt_sbtog);
        assert(!ctrl.snapshot().settings.show_spotlight_button);
        assert(!piko::load_settings(cfg_dir.string()).show_spotlight_button);
        ctrl.toggle_expand();
        settle_ticks(60);
        auto sv_off = ctrl.shell_visuals();
        assert(!sv_off.spot_btn_visible);
        assert(sv_off.target_w < w_with_btn - 20.0f);
    }

    ctrl.shutdown();
    fs::remove_all(tmp_root, ec);
    fs::remove_all(outside_dir, ec);
}

} // namespace

int main() {
    test_json_base64_and_parsers();
    test_persistence_and_migration();
    test_controller_features_and_hitboxes();
    test_ipc_single_instance();
    test_qr_and_file_share();
    test_gmail_auto_alert_popup();
    test_mega_update_features();
    test_v6_themes_minimal_clock_and_hwinfo();
    test_update_checker_and_alert();
    test_spotlight_engine_and_security();
    std::cout << "All Piko Island v6 core tests passed!\n";
    return 0;
}

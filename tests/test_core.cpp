#include "../src/core/app.hpp"
#include "../src/core/base64.hpp"
#include "../src/core/canvas.hpp"
#include "../src/core/config.hpp"
#include "../src/core/i18n.hpp"
#include "../src/core/ipc.hpp"
#include "../src/core/json.hpp"
#include "../src/core/platform.hpp"
#include "../src/core/sound_gen.hpp"
#include "../src/core/ui_draw.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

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
    void query_media_async(bool, std::function<void(piko::MediaInfo)> cb) override {
        cb(next_media_poll);
    }
    bool media_control_trusted() const override { return ax_trusted; }
    void request_media_control_permission() override { ++ax_prompt_count; }
    void http_get_async(const std::string&, const std::map<std::string, std::string>&, std::function<void(piko::HttpResponse)> cb) override {
        cb(piko::HttpResponse{404, "", "offline"});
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
    void fetch_gmail_counts_async(const std::string& em, const std::string& pw, std::function<void(piko::GmailFetchResult)> cb) override {
        last_gmail_email = piko::sanitize_single_line(em, false);
        last_gmail_pass = piko::sanitize_single_line(pw, true);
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
    void discover_most_used_apps_async(std::function<void(std::vector<piko::AppEntry>)> cb) override {
        std::vector<piko::AppEntry> demo;
        demo.push_back(piko::AppEntry{"/Applications/Safari.app", "Safari", 0, 8, 1000, false, false, false});
        demo.push_back(piko::AppEntry{"/Applications/Notes.app", "Notes", 0, 3, 900, false, false, false});
        cb(std::move(demo));
    }
    void pick_application_async(std::function<void(bool, std::string, std::string)> cb) override {
        cb(false, "", "");
    }
    void launch_application(const std::string&) override {}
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
    void reveal_file(const std::string&) override {}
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
    assert(piko::scale_factor_for_tab_4step(0) == 0.75f);
    assert(piko::scale_factor_for_tab_4step(1) == 1.0f);
    assert(piko::scale_factor_for_tab_4step(2) == 1.25f);
    assert(piko::scale_factor_for_tab_4step(3) == 1.50f);
    assert(piko::color_to_rgb24(piko::hsv_to_rgb_color(0.0f, 1.0f, 1.0f)) == 0xFF0000u);

    assert(piko::sanitize_apps_max_count(1) == 8);
    assert(piko::sanitize_apps_max_count(8) == 8);
    assert(piko::sanitize_apps_max_count(11) == 12);
    assert(piko::sanitize_apps_max_count(16) == 16);
    assert(piko::sanitize_apps_max_count(99) == 16);
    {
        int order[11] = {0, 0, 11, -3, 5, 5, 2, 2, 2, 2, 2};
        piko::sanitize_tab_order(order);
        bool seen[11] = {};
        for (int i = 0; i < 11; ++i) {
            assert(order[i] >= 0 && order[i] <= 10);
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
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] = 2; // 1.25x of 780x350 -> 975x438
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 975.0f && ch == 438.0f);
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] = 3; // 1.50x -> 1170x525
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 1170.0f && ch == 525.0f);
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] = 0; // 0.75x -> 585x263
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 585.0f && ch == 263.0f);

    sc_s.active_tab = piko::ExpandedTab::Mail;
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Mail)] = 2; // 1.25x of 780x340 -> 975x425
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 975.0f && ch == 425.0f);

    sc_s.active_tab = piko::ExpandedTab::Apps;
    sc_s.settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Apps)] = 1; // 1.0x
    sc_s.settings.apps_max_count = 8;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 700.0f && ch == 252.0f);
    sc_s.settings.apps_max_count = 12;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 700.0f && ch == 318.0f);
    sc_s.settings.apps_max_count = 16;
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 700.0f && ch == 382.0f);

    sc_s.mode = piko::IslandMode::Idle;
    sc_s.settings.top_offset_mode = 1;
    sc_s.settings.idle_scale_x_mode = 1; // 1.5x * 86 = 129
    sc_s.settings.idle_scale_y_mode = 2; // 2x * 26 = 52
    piko::compute_target_geometry(sc_s, cw, ch, cr);
    assert(cw == 129.0f && ch == 52.0f);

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

    // v4.0.0 fresh Settings defaults matching user reference screenshots
    {
        piko::Settings def;
        assert(def.sound_enabled && def.hover_to_expand && def.weather_enabled);
        assert(!def.hide_in_games && !def.launch_at_login);
        assert(def.language == piko::Language::EN && !def.language_chosen);
        assert(def.top_offset_mode == 1 && def.idle_scale_x_mode == 2 && def.idle_scale_y_mode == 0);
        assert(def.surface_theme == piko::SurfaceTheme::DarkGray);
        assert(def.home_look == piko::HomeLook::Horizon && !def.home_look_neon);
        assert(def.apps_max_count == 12);
        for (int i = 0; i < 11; ++i) assert(def.tab_order[i] == piko::kDefaultTabOrder[i]);
        for (int i = 0; i < 12; ++i) {
            int expected = (i == static_cast<int>(piko::ExpandedTab::Piko) ||
                            i == static_cast<int>(piko::ExpandedTab::Mail)) ? 2 : 1;
            assert(def.tab_scale_mode[i] == expected);
        }
        assert(def.use_custom_accent);
        assert(std::fabs(def.custom_accent_hue - 0.674f) < 1e-4f);
        assert(def.custom_accent_rgb == 0x2F25FAu);
        assert(def.ai_provider == piko::AiProvider::Gemini && def.api_key.empty());
        assert(def.ai_model == "gemini-4-hydrogen");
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

    // Migrate old default empty-key OpenAI config -> Gemini (Hydrogen 4)
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"openai","api_key":"","ai_model":"gpt-4o-mini"})json",
                          false);
    piko::Settings loaded = piko::load_settings(tmp.string());
    assert(loaded.language_chosen);
    assert(loaded.ai_provider == piko::AiProvider::Gemini);
    assert(loaded.ai_model == "gemini-4-hydrogen");

    // Migrate deprecated gemini-2.5-flash and gemini-4-argon -> gemini-4-hydrogen
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"gemini","api_key":"AQ.Test","ai_model":"gemini-2.5-flash","home_look":6,"accent_theme":3})json",
                          false);
    piko::Settings migrated = piko::load_settings(tmp.string());
    assert(migrated.api_key == "AQ.Test");
    assert(migrated.ai_model == "gemini-4-hydrogen");
    assert(static_cast<int>(migrated.home_look) == 6);
    assert(static_cast<int>(migrated.accent_theme) == 3);

    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"gemini","api_key":"AQ.Test","ai_model":"gemini-4-argon"})json",
                          false);
    assert(piko::load_settings(tmp.string()).ai_model == "gemini-4-hydrogen");

    // v2->v3 top_offset_mode migration & custom accent persistence
    piko::write_text_file((tmp / "config.json").string(),
                          R"json({"ai_provider":"gemini","top_offset_mode":1,"home_look":10})json",
                          false);
    piko::Settings v2_mig1 = piko::load_settings(tmp.string());
    assert(v2_mig1.top_offset_mode == 2); // old 6px (1) -> new 6px (2)
    assert(static_cast<int>(v2_mig1.home_look) == 10);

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
    for (int i = 0; i < 11; ++i) assert(v3_to_v4.tab_order[i] == i);
    assert(v3_to_v4.use_custom_accent && v3_to_v4.custom_accent_rgb == 0x38BDF8u);

    // v4/v5 round-trip persistence (surface_theme, home_look_neon, apps_max_count, tab_order, tab_scale_mode, language)
    piko::Settings v4 = v3_to_v4;
    v4.language = piko::Language::JA;
    v4.language_chosen = true;
    v4.surface_theme = piko::SurfaceTheme::WarmSand;
    v4.home_look = piko::HomeLook::Horizon;
    v4.home_look_neon = true;
    v4.top_offset_mode = 4;
    v4.apps_max_count = 16;
    std::swap(v4.tab_order[0], v4.tab_order[1]);
    v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Weather)] = 0;
    v4.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Apps)] = 3;
    piko::save_settings(tmp.string(), v4);
    piko::Settings v4_loaded = piko::load_settings(tmp.string());
    assert(v4_loaded.language == piko::Language::JA && v4_loaded.language_chosen);
    assert(v4_loaded.surface_theme == piko::SurfaceTheme::WarmSand);
    assert(v4_loaded.home_look == piko::HomeLook::Horizon);
    assert(v4_loaded.home_look_neon);
    assert(v4_loaded.top_offset_mode == 4);
    assert(v4_loaded.apps_max_count == 16);
    assert(v4_loaded.tab_order[0] == 1 && v4_loaded.tab_order[1] == 0);
    assert(v4_loaded.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Weather)] == 0);
    assert(v4_loaded.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Apps)] == 3);
    v4.language = piko::Language::PT_BR;
    piko::save_settings(tmp.string(), v4);
    assert(piko::load_settings(tmp.string()).language == piko::Language::PT_BR);

    loaded.api_key = "AIzaTestKey";
    loaded.gmail_email = "user@gmail.com";
    loaded.gmail_app_password = "abcdefghijklmnop";
    loaded.use_custom_accent = true;
    loaded.custom_accent_rgb = 0xFB7185u;
    loaded.custom_accent_hue = 0.96f;
    assert(piko::save_settings(tmp.string(), loaded));
    piko::Settings reloaded = piko::load_settings(tmp.string());
    assert(reloaded.api_key == "AIzaTestKey");
    assert(reloaded.gmail_email == "user@gmail.com");
    assert(reloaded.gmail_app_password == "abcdefghijklmnop");
    assert(reloaded.use_custom_accent && reloaded.custom_accent_rgb == 0xFB7185u);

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

    // First-run language onboarding: opens expanded at 700x300, blocks leave/Esc/toggle collapse
    {
        assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
        assert(ctrl.snapshot().show_language_onboarding);
        assert(ctrl.snapshot().opened_by_keyboard);
        float ow = 0, oh = 0, orad = 0;
        piko::compute_target_geometry(ctrl.snapshot(), ow, oh, orad);
        assert(ow == 700.0f && oh == 300.0f);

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

    // Verify default 2x compact width (172px), then set compact width to 1x & hover_to_expand=false for legacy compact-1x regressions
    {
        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(plat.last_env_w == 172.0f && plat.last_env_h == 26.0f);

        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_sz0 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Size));
        ctrl.on_mouse_up(pt_sz0, pt_sz0);
        piko::Point pt_ix1 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectIdleScaleX, 0);
        ctrl.on_mouse_up(pt_ix1, pt_ix1);
        assert(ctrl.snapshot().settings.idle_scale_x_mode == 0);

        piko::Point pt_gen0 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen0, pt_gen0);
        piko::Point pt_hov0 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleSettingBool, 2);
        ctrl.on_mouse_up(pt_hov0, pt_hov0);
        assert(!ctrl.snapshot().settings.hover_to_expand);

        ctrl.toggle_expand();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        assert(ctrl.snapshot().mode == piko::IslandMode::Idle);
        assert(plat.last_env_w == 86.0f);
    }

    // Drag enter -> DropTarget -> leave -> Idle
    ctrl.on_file_drag_enter(2);
    assert(ctrl.snapshot().mode == piko::IslandMode::DropTarget);
    float w = 0, h = 0, r = 0;
    piko::compute_target_geometry(ctrl.snapshot(), w, h, r);
    assert(w == 340.0f && h == 104.0f);
    ctrl.on_file_drag_leave();
    assert(ctrl.snapshot().mode == piko::IslandMode::Idle);

    // Drop a directory into Tray
    ctrl.on_files_dropped({(tmp / "my_folder").string()});
    assert(ctrl.snapshot().mode == piko::IslandMode::Expanded);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Tray);
    assert(ctrl.snapshot().tray_files.size() == 1);
    assert(ctrl.snapshot().tray_files[0].is_directory);
    assert(ctrl.snapshot().tray_files[0].ext == "DIR");
    assert(ctrl.snapshot().tray_files[0].item_count == 1);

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

    // Verify all 4 AI model presets
    static constexpr const char* kExpectedPresets[4] = {
        "gemini-4-hydrogen", "gemini-4-carbon", "gemini-3.5-flash-lite", "gemini-3.1-flash-lite"
    };
    for (int pi = 1; pi < 4; ++pi) {
        piko::Point pt_pr = render_and_find_hit(ctrl, dc, piko::HitAction::SelectAiModelPreset, pi);
        ctrl.on_mouse_up(pt_pr, pt_pr);
        assert(ctrl.snapshot().settings.ai_model == kExpectedPresets[pi]);
    }
    {
        piko::Point pt_pr0 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectAiModelPreset, 0);
        ctrl.on_mouse_up(pt_pr0, pt_pr0);
        assert(ctrl.snapshot().settings.ai_model == "gemini-4-hydrogen");
    }

    // Switch to Piko tab, type prompt, press Enter (SSE streaming with Hydrogen 4)
    piko::Point pt_piko = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Piko));
    ctrl.on_mouse_up(pt_piko, pt_piko);
    for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
    assert(ctrl.snapshot().active_tab == piko::ExpandedTab::Piko);
    ctrl.on_key_char("Hello");
    ctrl.on_key_special(2, false);
    assert(plat.last_post_url.find("generativelanguage.googleapis.com") != std::string::npos);
    assert(plat.last_post_url.find("gemini-4-hydrogen:streamGenerateContent?alt=sse") != std::string::npos);
    assert(plat.last_post_url.find("AIzaMockKey") == std::string::npos);
    assert(plat.last_post_headers["x-goog-api-key"] == "AIzaMockKey");
    assert(ctrl.snapshot().chat.messages.size() == 2);
    assert(ctrl.snapshot().chat.messages.back().text == "Merhaba from Gemini");
    assert(plat.notify_count == 1);
    assert(!plat.last_notify_title.empty() && !plat.last_notify_body.empty());

    // Transient 503 fallback -> gemini-3.5-flash-lite answers and keeps saved ai_model == gemini-4-hydrogen
    plat.post_queue = {
        {503, R"json({"error":{"message":"Service temporarily overloaded"}})json", ""},
        {200, R"json({"candidates":[{"content":{"parts":[{"text":"Yedek modelden net yanit"}]}}]})json", ""},
    };
    ctrl.on_key_char("Merhaba");
    ctrl.on_key_special(2, false);
    assert(ctrl.snapshot().settings.ai_model == "gemini-4-hydrogen");
    assert(ctrl.snapshot().chat.active_model_label == "3.5-lite");
    assert(ctrl.snapshot().chat.messages.back().text == "Yedek modelden net yanit");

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
    assert(ctrl.snapshot().chat_sessions[0].messages.size() == 6);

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

        // v3.1 minimalist Music tab: no broken prev/playpause/next/accessibility controls rendered
        std::vector<piko::HitRegion> mhits;
        piko::AppState msnap = ctrl.snapshot();
        float mw = 0, mh = 0, mr = 0;
        piko::compute_target_geometry(msnap, mw, mh, mr);
        msnap.width_spring.snap(mw);
        msnap.height_spring.snap(mh);
        msnap.radius_spring.snap(mr);
        piko::draw_island(dc, msnap, mw + 56.0f, mh + 42.0f, 28.0f, &mhits);
        assert(!mhits.empty());
        for (const auto& hr : mhits) {
            assert(hr.action != piko::HitAction::MediaPrev);
            assert(hr.action != piko::HitAction::MediaPlayPause);
            assert(hr.action != piko::HitAction::MediaNext);
            assert(hr.action != piko::HitAction::MediaRequestAccessibility);
        }
        assert(msnap.media.title == "Track");
        assert(msnap.media.player == "YouTube");
    }

    // Gemini deprecated model auto-fallback -> retry 200 -> saves migrated model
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
            {400, R"json({"error":{"message":"This model models/gemini-3.8-flash is no longer available to new users."}})json", ""},
            {200, R"json({"candidates":[{"content":{"parts":[{"text":"Fallback OK"}]}}]})json", ""},
        };
        ctrl.on_key_special(4, false); // Tab to Model
        ctrl.on_key_special(6, true);  // Cmd+A
        ctrl.on_key_special(1, false); // clear
        ctrl.on_key_char("gemini-old-model");
        const int notify_before_test = plat.notify_count;
        piko::Point pt_test = render_and_find_hit(ctrl, dc, piko::HitAction::TestAiSettings);
        ctrl.on_mouse_up(pt_test, pt_test);
        assert(ctrl.snapshot().ai_test_ok);
        assert(ctrl.snapshot().settings.ai_model == "gemini-3.5-flash-lite");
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
            assert(!ihits.empty() && ihits[0].action == piko::HitAction::SelectTab &&
                   ihits[0].param == static_cast<int>(piko::ExpandedTab::Music));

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

        // Equal-spaced 12 top-bar SelectTab hitboxes with no overlaps and Settings anchored rightmost
        std::vector<piko::HitRegion> thits;
        piko::AppState tsnap = ctrl.snapshot();
        float tw = 0, th = 0, tr = 0;
        piko::compute_target_geometry(tsnap, tw, th, tr);
        piko::draw_island(dc, tsnap, tw + 56.0f, th + 42.0f, 28.0f, &thits);
        std::vector<piko::HitRegion> tabs;
        for (const auto& hr : thits) {
            if (hr.action == piko::HitAction::SelectTab) tabs.push_back(hr);
        }
        assert(tabs.size() == 12);
        std::sort(tabs.begin(), tabs.end(), [](const piko::HitRegion& a, const piko::HitRegion& b) {
            return a.rect.x < b.rect.x;
        });
        assert(tabs.back().param == static_cast<int>(piko::ExpandedTab::Settings));
        for (size_t i = 0; i + 1 < tabs.size(); ++i) {
            assert(tabs[i].rect.x + tabs[i].rect.w <= tabs[i + 1].rect.x + 0.05f);
        }

        // Settings > Theme: select WarmSand surface + scroll down to Horizon Neon look
        piko::Point pt_thm = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Theme));
        ctrl.on_mouse_up(pt_thm, pt_thm);
        piko::Point pt_ws = render_and_find_hit(ctrl, dc, piko::HitAction::SelectSurfaceTheme, static_cast<int>(piko::SurfaceTheme::WarmSand));
        ctrl.on_mouse_up(pt_ws, pt_ws);
        render_and_find_hit(ctrl, dc, piko::HitAction::SelectHomeLook, 0);
        ctrl.on_scroll(-800.0f);
        int horizon_neon_idx = 12 + static_cast<int>(piko::HomeLook::Horizon);
        piko::Point pt_hl = render_and_find_hit(ctrl, dc, piko::HitAction::SelectHomeLook, horizon_neon_idx);
        ctrl.on_mouse_up(pt_hl, pt_hl);
        assert(ctrl.snapshot().settings.surface_theme == piko::SurfaceTheme::WarmSand);
        assert(ctrl.snapshot().settings.home_look == piko::HomeLook::Horizon);
        assert(ctrl.snapshot().settings.home_look_neon);

        // Settings > Size: set Home to 1.50x (mode 3) independently of Apps/Piko/Mail
        piko::Point pt_sz = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Size));
        ctrl.on_mouse_up(pt_sz, pt_sz);
        piko::Point pt_hm_150 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTabScale, 0 * 4 + 3);
        ctrl.on_mouse_up(pt_hm_150, pt_hm_150);
        assert(ctrl.snapshot().settings.tab_scale_mode[0] == 3);
        assert(ctrl.snapshot().settings.tab_scale_mode[static_cast<int>(piko::ExpandedTab::Piko)] == 2);

        // Settings > Apps: set 16 apps, reorder slot 1 left, then Reset -> kDefaultTabOrder
        piko::Point pt_ap = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Apps));
        ctrl.on_mouse_up(pt_ap, pt_ap);
        piko::Point pt_cnt16 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectAppsMaxCount, 16);
        ctrl.on_mouse_up(pt_cnt16, pt_cnt16);
        assert(ctrl.snapshot().settings.apps_max_count == 16);
        piko::Point pt_mv = render_and_find_hit(ctrl, dc, piko::HitAction::MoveTabOrder, 1 * 2 + 0);
        ctrl.on_mouse_up(pt_mv, pt_mv);
        assert(ctrl.snapshot().settings.tab_order[0] == piko::kDefaultTabOrder[1] &&
               ctrl.snapshot().settings.tab_order[1] == piko::kDefaultTabOrder[0]);
        piko::Point pt_rst = render_and_find_hit(ctrl, dc, piko::HitAction::ResetTabOrder);
        ctrl.on_mouse_up(pt_rst, pt_rst);
        for (int i = 0; i < 11; ++i) {
            assert(ctrl.snapshot().settings.tab_order[i] == piko::kDefaultTabOrder[i]);
        }

        // Restore Home Black / enable hover_to_expand (case 2), verify keyboard-opened stays open on cursor leave
        piko::Point pt_thm2 = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::Theme));
        ctrl.on_mouse_up(pt_thm2, pt_thm2);
        piko::Point pt_blk = render_and_find_hit(ctrl, dc, piko::HitAction::SelectSurfaceTheme, static_cast<int>(piko::SurfaceTheme::Black));
        ctrl.on_mouse_up(pt_blk, pt_blk);
        piko::Point pt_gen = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen, pt_gen);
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

    // Render every mode, all 4 SurfaceThemes x all 12 tabs, all 7 SettingsTabs, and all 24 HomeLooks (Classic + Neon)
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
    for (int surf = 0; surf < 4; ++surf) {
        st.settings.surface_theme = static_cast<piko::SurfaceTheme>(surf);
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
        for (int sub = 0; sub < 7; ++sub) {
            st.settings_tab = static_cast<piko::SettingsTab>(sub);
            piko::draw_island(dc, st, w + 56.0f, h + 42.0f, 28.0f, &hits);
            assert(!hits.empty());
        }
    }
    st.active_tab = piko::ExpandedTab::Home;
    piko::compute_target_geometry(st, w, h, r);
    st.width_spring.snap(w);
    st.height_spring.snap(h);
    st.radius_spring.snap(r);
    for (int neon = 0; neon <= 1; ++neon) {
        st.settings.home_look_neon = (neon == 1);
        for (int hl = 0; hl < 12; ++hl) {
            st.settings.home_look = static_cast<piko::HomeLook>(hl);
            st.settings.accent_theme = static_cast<piko::AccentTheme>(hl % 5);
            piko::draw_island(dc, st, w + 56.0f, h + 42.0f, 28.0f, &hits);
            assert(!hits.empty());
        }
    }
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
        const int piko_150_param = static_cast<int>(piko::ExpandedTab::Piko) * 4 + 3; // 1.50x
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

        // Quiet mode suppresses AI desktop reply notification; disabling restores it
        piko::Point pt_modes = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Modes));
        ctrl.on_mouse_up(pt_modes, pt_modes);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_qt = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleQuiet);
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

        piko::Point pt_modes2 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTab, static_cast<int>(piko::ExpandedTab::Modes));
        ctrl.on_mouse_up(pt_modes2, pt_modes2);
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_qt2 = render_and_find_hit(ctrl, dc, piko::HitAction::ToggleQuiet);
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

        // Cleaned Horizon verification: no Screen AI / Ekran AI hint rendered
        piko::AppState hs = ctrl.snapshot();
        hs.mode = piko::IslandMode::Expanded;
        hs.active_tab = piko::ExpandedTab::Home;
        hs.settings.home_look = piko::HomeLook::Horizon;
        hs.media.active = true;
        hs.media.title = "Horizon Song";
        piko::compute_target_geometry(hs, w, h, r);
        hs.width_spring.snap(w);
        hs.height_spring.snap(h);
        hs.radius_spring.snap(r);
        dc.drawn_texts.clear();
        dc.capture_draws = true;
        piko::draw_island(dc, hs, w + 56.0f, h + 42.0f, 28.0f, &hits);
        dc.capture_draws = false;
        for (const auto& txt : dc.drawn_texts) {
            assert(txt.find("Screen AI") == std::string::npos);
            assert(txt.find("Ekran AI") == std::string::npos);
        }

        // Settings > General: 32px (macOS Notch) top offset pill & oval geometry
        ctrl.open_settings();
        for (int i = 0; i < 90; ++i) ctrl.on_tick(1.0 / 60.0);
        piko::Point pt_gen_off = render_and_find_hit(ctrl, dc, piko::HitAction::SettingsTabSelect, static_cast<int>(piko::SettingsTab::General));
        ctrl.on_mouse_up(pt_gen_off, pt_gen_off);
        piko::Point pt_top32 = render_and_find_hit(ctrl, dc, piko::HitAction::SelectTopOffset, 4);
        ctrl.on_mouse_up(pt_top32, pt_top32);
        assert(ctrl.snapshot().settings.top_offset_mode == 4);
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
    piko::IpcServer srv;
    int port = 0;
    bool toggled = false;
    std::string token = "test_token_v3";
    assert(srv.start(token, 47833, [&]() { toggled = true; }, port));
    assert(piko::ipc_check_health(port));
    assert(piko::ipc_post_action(port, token, "/toggle"));
    assert(toggled);
    srv.stop();
}

} // namespace

int main() {
    test_json_base64_and_parsers();
    test_persistence_and_migration();
    test_controller_features_and_hitboxes();
    test_ipc_single_instance();
    std::cout << "All Piko Island v5 core tests passed!\n";
    return 0;
}

#pragma once

#include "canvas.hpp"
#include "file_share.hpp"
#include "platform.hpp"
#include "types.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace piko {

struct ShellVisuals;

struct AppState {
    IslandMode mode = IslandMode::Idle;
    IslandMode pre_game_hide_mode = IslandMode::Idle;
    IslandMode pre_drag_mode = IslandMode::Idle;
    bool hidden_by_game = false;

    ExpandedTab active_tab = ExpandedTab::Home;
    bool show_language_onboarding = false;
    bool opened_by_keyboard = false;
    bool was_compact_transition = false;
    float tab_switch_fade = 1.0f;
    bool clock_stopwatch_mode = false;

    MascotMood mood = MascotMood::Idle;
    SettingsTab settings_tab = SettingsTab::General;
    Settings settings;

    bool has_notch = false;
    bool is_macos = true;
    bool is_online = true;
    float screen_w = 2048.0f;
    float screen_h = 1280.0f;
    bool hovered = false;
    bool dragging_mascot = false;
    bool file_drag_active = false;
    int drag_item_count = 0;
    double drop_flash_ttl = 0.0;
    Point drag_start {};
    Point drag_current {};
    HitAction hovered_action = HitAction::None;
    int hovered_param = 0;

    int focused_text_field = 0;
    // 0=none, 1=api_key, 2=ai_model, 3=weather_city, 4=piko_chat_input,
    // 6=event_title, 7=event_time, 8=gmail_email, 9=gmail_app_password
    bool text_input_explicit = false;
    bool text_select_all = false;

    MediaInfo media;
    WeatherInfo weather;
    HardwareStats hw;
    FocusTimer focus;
    Stopwatch stopwatch;
    PikoChatContext chat;
    std::vector<ChatSession> chat_sessions;
    int active_chat_index = 0;
    double caret_blink_sec = 0.0;
    bool caret_visible = true;
    MailSummary mail;
    bool mail_alert_active = false;
    double mail_alert_ttl = 0.0;
    double mail_alert_duration = 8.0;
    MailMessage mail_alert_msg{};
    IslandMode pre_mail_alert_mode = IslandMode::Idle;
    int mail_alert_extra_count = 0;

    UpdateInfo update;
    bool update_alert_active = false;
    double update_alert_ttl = 0.0;
    double update_alert_duration = 10.0;
    IslandMode pre_update_alert_mode = IslandMode::Idle;

    bool ai_testing = false;
    bool ai_test_ok = false;
    std::string ai_test_status;

    std::vector<AppEntry> apps;
    bool apps_loading = false;

    std::vector<ClipItem> clips;
    int clips_scroll = 0;
    TrayShareState tray;

    std::vector<CalendarEvent> events;
    int current_day = 17;
    int current_month = 12;
    int current_year = 2026;
    int current_minute_of_day = 14 * 60 + 36;
    int current_second = 0;
    double current_second_smooth = 0.0;
    int selected_day = 17;
    int week_offset_days = 0;
    bool calendar_month_view = false;
    bool calendar_adding_event = false;
    std::string new_event_title;
    std::string new_event_time = "15:00";

    std::string clock_text = "14:36";
    std::string date_text = "Thu 17 Dec";
    std::string status_banner;
    double banner_ttl = 0.0;
    double transient_ttl = 0.0;
    double dizzy_ttl = 0.0;
    double wink_ttl = 0.0;
    double hover_expand_delay = 0.0;
    double hover_collapse_delay = 0.0;
    double hover_reopen_cooldown = 0.0;
    float home_looks_scroll_y = 0.0f;
    float home_looks_max_scroll_y = 0.0f;

    // Interactive UI state (dropdowns, sliders, dock drag-reorder, shortcut recorder & modal)
    bool lang_dropdown_open = false;
    int open_size_dropdown = -1; // -1: none, 100: compact width, 101: compact height, 0..11: tab index
    bool dock_reorder_mode = false;
    bool dragging_dock_tab = false;
    int drag_dock_slot = -1;
    float drag_dock_x = 0.0f;
    bool dragging_music_slider = false;
    float music_drag_frac = 0.0f;
    bool dragging_volume_slider = false;
    float system_volume = 0.5f;
    bool system_muted = false;
    bool system_volume_valid = false;
    bool dragging_top_offset_slider = false;
    ExpandedTab hover_target_tab = ExpandedTab::Home;
    bool hovering_split_music = false;

    int recording_hotkey_id = 0; // 0 = idle, 1..6 = recording HotkeyId
    bool confirm_hotkey_open = false;
    int confirm_hotkey_id = 0;
    HotkeyBinding confirm_hotkey_binding{};

    // Spotlight / Piko Run state (in-memory only, zero telemetry)
    std::string spotlight_query;
    SpotlightScope spotlight_scope = SpotlightScope::All;
    std::vector<SpotlightResult> spotlight_results;
    int spotlight_selected_idx = 0;
    float spotlight_scroll_y = 0.0f;
    float spotlight_visual_scroll_y = 0.0f;
    float spotlight_max_scroll_y = 0.0f;
    bool spotlight_indexing = false;
    IslandMode pre_spotlight_mode = IslandMode::Idle;
    SpotlightPhase spotlight_phase = SpotlightPhase::None;
    float spotlight_phase_t = 0.0f;
    float spotlight_panel_fade = 1.0f;
    Spring spotlight_bubble_spring;
    Spring spotlight_circle_springs[4];
    Spring top_bubble_spring;

    // Animation state
    Spring width_spring;
    Spring height_spring;
    Spring radius_spring;
    Spring hover_spring;
    Spring glow_spring;
    Spring eye_x_spring;
    Spring eye_y_spring;
    Spring music_thumb_spring;
    Spring volume_spring;
    Spring top_offset_spring;
    Spring dock_pill_x_spring;
    Spring dock_pill_w_spring;
    bool dock_pill_initialized = false;
    Spring settings_pill_y_spring;
    float spinner_angle = 0.0f;
    double elapsed_anim_sec = 0.0;
    double blink_timer = 2.8;
    bool eyes_closed = false;
    float glow_green_mix = 0.0f; // 0 = accent, 1 = emerald green

    // Hotkey registration status (indexed by HotkeyId 1..6)
    bool hotkey_bound[kHotkeyCount + 1] = {false, true, true, true, true, true, true};
};

class AppController {
public:
    static constexpr float kShadowPad = 28.0f;
    static constexpr float kCompactShadowPad = 4.0f;

    explicit AppController(Platform* platform);
    ~AppController();

    void init();
    void shutdown();

    bool on_tick(double dt);
    void on_second_tick();
    void render(Canvas& canvas, float view_w, float view_h);
    ShellVisuals shell_visuals();
    void render_expanded_content(Canvas& canvas, float view_w, float view_h);
    void render_idle_content(Canvas& canvas, float view_w, float view_h);
    void render_drop_content(Canvas& canvas, float view_w, float view_h);

    void on_mouse_move(Point local_pt);
    void on_mouse_leave();
    void on_mouse_down(Point local_pt);
    void on_mouse_up(Point local_pt, Point screen_pt);
    void on_right_click(Point local_pt);
    void on_outside_click();
    void on_scroll(float delta_y);
    void on_global_cursor(Point norm_dir);

    void on_file_drag_enter(int count);
    void on_file_drag_leave();
    void on_files_dropped(const std::vector<std::string>& paths);

    void on_key_char(const std::string& utf8_char);
    void on_key_special(int key_code, bool cmd_or_ctrl);
    void on_hotkey(HotkeyId id);
    bool is_recording_hotkey() const;
    void on_hotkey_record_key(uint32_t mods, uint32_t vk);
    void on_gmail_idle_signal(const std::string& raw_fetch = "");

    void on_media_update(const MediaInfo& info);

    void toggle_expand(bool from_keyboard = false);
    void toggle_spotlight();
    void toggle_hidden();
    void open_settings();
    void refresh_weather();
    void refresh_gmail();
    void refresh_apps();
    void refresh_media(bool request_permission);
    void refresh_spotlight_index(bool force = false);
    void check_for_updates(bool manual = false);

    AppState snapshot();

private:
    Platform* platform_ = nullptr;
    mutable std::mutex mu_;
    AppState state_;
    std::vector<HitRegion> hit_regions_;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);

    uint64_t last_clip_seq_ = 0;
    std::vector<double> poke_times_;
    double elapsed_sec_ = 0.0;
    double idle_pulse_acc_ = 0.0;
    double media_cmd_refresh_ttl_ = 0.0;
    double media_seek_lock_ttl_ = 0.0;
    int weather_tick_acc_ = 0;
    int media_tick_acc_ = 0;
    int gmail_tick_acc_ = 0;
    int apps_tick_acc_ = 0;
    int update_tick_acc_ = 0;
    int update_startup_delay_sec_ = 4;
    bool update_check_inflight_ = false;
    std::string last_alerted_update_tag_;
    int64_t last_gmail_fetch_epoch_ = 0;
    bool gmail_baseline_ready_ = false;
    bool gmail_pending_refresh_ = false;
    std::string last_seen_mail_key_;
    std::unordered_set<std::string> seen_mail_keys_;
    int last_seen_unread_count_ = -1;
    std::string last_seen_mail_account_;
    float drag_dock_centers_[10] = {};
    bool drag_dock_centers_valid_ = false;
    double weather_city_debounce_ = 0.0;
    std::string last_weather_city_fetched_;
    bool settings_dirty_ = false;
    bool shutting_down_ = false;
    float env_w_ = 0.0f;
    float env_h_ = 0.0f;
    float active_shadow_pad_ = kShadowPad;
    float last_view_w_ = 0.0f;
    float last_view_h_ = 0.0f;
    float last_expanded_w_ = 740.0f;
    float last_expanded_h_ = 286.0f;
    float clips_scroll_accum_ = 0.0f;
    uint64_t next_chat_id_ = 2;
    uint64_t capture_req_gen_ = 0;
    uint64_t gmail_req_gen_ = 0;
    bool was_geom_settled_ = true;
    uint64_t next_artwork_id_ = 1;
    std::string last_enrich_key_;
    FileShareServer file_share_;
    std::vector<SpotlightFileEntry> spotlight_files_;
    std::vector<std::string> spotlight_roots_;
    int64_t last_spotlight_scan_epoch_ = 0;
    bool spotlight_scan_inflight_ = false;
    void rebuild_spotlight_results_locked();
    void execute_spotlight_index(int index, bool force_reveal);
    void recalc_targets_locked();
    void load_tray_file_locked(const std::string& path);
    bool start_tray_qr_server_locked();
    void stop_tray_qr_server_locked();
    void ensure_chat_session_locked();
    void sync_active_chat_to_session_locked();
    void load_active_chat_from_session_locked();
    ChatSession* find_chat_session_locked(uint64_t id);
    void reset_caret_locked();
    void update_clock_locked();
    void update_focus_done_at_locked();
    void sync_window_bounds(const AppState& snap);
    void trigger_banner_locked(const std::string& msg, double ttl = 3.0);
    void set_mode_locked(IslandMode m);
    void enter_spotlight_mode_locked();
    void begin_spotlight_close_locked();
    void push_clip_locked(const std::string& text);
    void handle_hit_action(const HitRegion& hit);
    void flush_settings_if_dirty();
    void merge_discovered_apps_locked(const std::vector<AppEntry>& discovered);

    void start_media_enrich_fetch(const MediaInfo& m);
    void download_artwork_async(const std::string& track_key, const std::string& art_url);
    void start_weather_fetch(const std::string& city);
    void start_screen_qa_capture(Point screen_pt, bool from_keyboard = false);
    void send_chat_request();
    void test_ai_settings();
    void send_gemini_with_fallback(
        const std::string& api_key,
        std::vector<ChatMessage> history,
        std::string prompt,
        std::string screenshot_b64,
        bool is_test,
        bool use_stream,
        size_t attempt,
        std::vector<std::string> candidates,
        bool omit_thinking = false,
        bool prev_was_perm = false,
        uint64_t session_id = 0,
        uint64_t req_gen = 0);
    void start_tray_internet_upload(const std::string& file_path);
    void sync_gmail_idle_watcher();
    void refresh_hotkey_status_locked();
};

void compute_base_expanded_size(const AppState& s, float& out_w, float& out_h);
float compute_expanded_scale(const AppState& s);
void compute_max_expanded_envelope(const AppState& s, float& out_w, float& out_h);
float top_offset_px_for_mode(int mode);
float top_offset_px_for_settings(const Settings& s);
float scale_factor_for_3step(int mode);
float scale_factor_for_idle_y(int mode);
float scale_factor_for_tab_4step(int mode);
void compute_target_geometry(const AppState& s, float& out_w, float& out_h, float& out_r);
bool idle_music_active(const AppState& s);
bool idle_split_music_active(const AppState& s);
bool hw_island_active(const AppState& s);
bool spotlight_btn_active(const AppState& s);
float compute_hw_pill_width(const AppState& s);
HotkeyBinding effective_hotkey_binding(const Settings& s, int hotkey_id_1based, bool is_macos);
std::string format_hotkey_binding(const HotkeyBinding& hk, int hotkey_id_1based, bool is_macos);
inline constexpr float kIdleActiveExtraW = 16.0f;
std::string url_encode(const std::string& s);
bool parse_open_meteo_forecast(
    const std::string& body,
    const std::string& city,
    const std::string& country,
    Language lang,
    WeatherInfo& out);
ClipItem classify_clip_text(const std::string& text, int64_t epoch);

std::string default_model_for_provider(AiProvider p);
std::string sanitize_single_line(const std::string& s, bool strip_all_spaces = false);
std::string escape_imap_quoted(const std::string& s);
int parse_imap_search_count(const std::string& response);
std::vector<uint64_t> parse_imap_search_tail_ids(const std::string& response, size_t max_count);
int parse_imap_exists_count(const std::string& response);
std::string decode_rfc2047_header(const std::string& raw);
std::vector<MailMessage> parse_imap_fetch_messages(const std::string& fetch_resp, size_t max_count = 10);
std::string build_gmail_web_url(const std::string& account_email, const std::string& fragment);
std::string build_gmail_message_url(const std::string& account_email, const MailMessage& msg);
bool is_safe_http_url(const std::string& url);
bool is_safe_open_url(const std::string& url, bool is_macos);
bool is_likely_secret_clip(const std::string& text);
bool is_newer_version(const std::string& remote_tag, const std::string& current_ver);
bool parse_github_latest_release(const std::string& body, const std::string& current_ver, UpdateInfo& out);
bool parse_browser_media_tab(const std::string& browser, const std::string& title, const std::string& url, MediaInfo& out);
std::string extract_youtube_video_id(const std::string& url);
std::string map_gmail_error_message(const std::string& raw, Language lang);
std::string build_gemini_request_body(
    const std::vector<ChatMessage>& history,
    const std::string& prompt,
    const std::string& screenshot_b64,
    const std::string& model = "");
bool parse_gemini_response(int status, const std::string& body, std::string& out_text, std::string& out_error);
std::string parse_api_error_message(int status, const std::string& body, const std::string& transport_err);

} // namespace piko

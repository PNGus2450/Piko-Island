#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace piko {

inline constexpr const char* kAppVersion = "6.0";

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    static constexpr Color rgba(uint8_t r_, uint8_t g_, uint8_t b_, float a_ = 1.0f) {
        return Color{r_ / 255.0f, g_ / 255.0f, b_ / 255.0f, a_};
    }

    constexpr Color with_alpha(float alpha) const {
        return Color{r, g, b, a * alpha};
    }

    static Color lerp(const Color& c0, const Color& c1, float t) {
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        return Color{
            c0.r + (c1.r - c0.r) * t,
            c0.g + (c1.g - c0.g) * t,
            c0.b + (c1.b - c0.b) * t,
            c0.a + (c1.a - c0.a) * t,
        };
    }
};

struct Point {
    float x = 0.0f;
    float y = 0.0f;
};

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(Point p) const {
        return p.x >= x && p.x <= (x + w) && p.y >= y && p.y <= (y + h);
    }

    Rect inset(float dx, float dy) const {
        return Rect{x + dx, y + dy, std::max(0.0f, w - 2.0f * dx), std::max(0.0f, h - 2.0f * dy)};
    }
};

enum class IslandMode {
    Hidden,
    Tucked,
    Idle,
    DropTarget,
    MailAlert,
    UpdateAlert,
    Spotlight,
    QuickMenu,
    Expanded
};

enum class ExpandedTab {
    Home = 0,
    Apps = 1,
    Music = 2,
    Piko = 3,
    Clock = 4,
    Modes = 5,
    Clips = 6,
    Tray = 7,
    Calendar = 8,
    Mail = 9,
    Weather = 10,
    Settings = 11
};

enum class HomeLook {
    SwissRail = 0,
    Monolith = 1,
    Studio = 2,
    Ribbon = 3,
    Cinema = 4,
    Orbit = 5
};
inline constexpr int kHomeLookCount = 6;

enum class GlassTheme {
    Black = 0,
    White = 1,
    Cream = 2,
    Titanium = 3,
    Midnight = 4,
    Sage = 5
};
inline constexpr int kGlassThemeCount = 6;

enum class MascotMood {
    Idle,
    Thinking,
    Happy,
    Curious,
    Wink,
    Surprised,
    Laugh,
    Focused,
    Sleepy,
    Dizzy,
    InLove,
    Sad
};

enum class SettingsTab {
    General = 0,
    Layout = 1,
    Size = 2,
    Apps = 3,
    PikoAI = 4,
    Gmail = 5,
    Shortcuts = 6,
    Hardware = 7
};

enum class SoundKind {
    Done,
    Permission,
    TimerDone,
    Click,
    Dizzy
};

enum class AiProvider {
    Gemini = 0,
    OpenAI = 1,
    Anthropic = 2
};

enum class Language {
    EN = 0,
    TR = 1,
    FR = 2,
    IT = 3,
    DE = 4,
    ES = 5,
    PT_BR = 6,
    PL = 7,
    RU = 8,
    JA = 9,
    KO = 10,
    ZH_CN = 11,
    ZH_TW = 12
};

inline constexpr int kHotkeyCount = 6;

enum class HotkeyId {
    ToggleExpand = 1,
    ToggleTimer = 2,
    ToggleStopwatch = 3,
    AskScreen = 4,
    ToggleHide = 5,
    ToggleSpotlight = 6
};

inline constexpr uint32_t kModCtrl  = 1u << 0;
inline constexpr uint32_t kModAlt   = 1u << 1; // Option on macOS
inline constexpr uint32_t kModShift = 1u << 2;
inline constexpr uint32_t kModSuper = 1u << 3; // Win / Cmd

struct HotkeyBinding {
    uint32_t mods = 0; // 0 = platform default
    uint32_t vk = 0;   // Win32 VK code ('A'..'Z', '0'..'9', 0x20=Space, 0x70..0x7B=F1..F12)
    bool is_default() const { return mods == 0 && vk == 0; }
};

struct Spring {
    float value = 0.0f;
    float target = 0.0f;
    float velocity = 0.0f;
    float stiffness = 1024.0f;
    float damping = 64.0f;

    void snap(float v) {
        value = v;
        target = v;
        velocity = 0.0f;
    }

    bool settled(float pos_eps = 0.25f, float vel_eps = 0.5f) const {
        return std::fabs(value - target) < pos_eps && std::fabs(velocity) < vel_eps;
    }

    void step(float dt, float pos_eps = 0.25f, float vel_eps = 0.5f) {
        if (dt <= 0.0f) return;
        if (dt > 0.05f) dt = 0.05f;
        float omega = std::sqrt(std::max(1.0f, stiffness));
        if (std::fabs(damping - 2.0f * omega) < 0.05f) {
            float x0 = value - target;
            float v0 = velocity;
            float e = std::exp(-omega * dt);
            float c2 = v0 + omega * x0;
            value = target + (x0 + c2 * dt) * e;
            velocity = (c2 - omega * (x0 + c2 * dt)) * e;
        } else {
            int steps = std::max(1, static_cast<int>(std::ceil(dt / 0.004f)));
            float h = dt / static_cast<float>(steps);
            for (int i = 0; i < steps; ++i) {
                float force = -stiffness * (value - target) - damping * velocity;
                velocity += force * h;
                value += velocity * h;
            }
        }
        if (settled(pos_eps, vel_eps)) {
            value = target;
            velocity = 0.0f;
        }
    }
};

struct AppEntry {
    std::string path;
    std::string name;
    int launch_count = 0;
    int use_count = 0;
    int64_t last_used_epoch = 0;
    bool pinned = false;
    bool hidden = false;
    bool custom = false;
};

struct MediaInfo {
    bool active = false;
    bool playing = false;
    std::string player;
    std::string output_device;
    std::string title;
    std::string artist;
    std::string up_next;
    double duration_sec = 0.0;
    double elapsed_sec = 0.0;
    std::string needs_permission_app;
    bool permission_denied = false;
    std::string source_url;
    std::string artwork_url;
    std::shared_ptr<const std::vector<uint8_t>> artwork_bytes;
    uint64_t artwork_id = 0;
    bool is_browser = false;
    bool control_needs_accessibility = false;
    std::string control_error;
};

struct WeatherDay {
    std::string date_iso;
    std::string day_label_en;
    std::string day_label_tr;
    int temp_max = 0;
    int temp_min = 0;
    int weather_code = 0;
    int precip_prob = -1;
};

struct WeatherInfo {
    bool loaded = false;
    bool loading = false;
    bool not_found = false;
    std::string city;
    std::string country;
    std::string summary;
    int current_temp = 0;
    int feels_like = 0;
    int humidity = 0;
    int wind_kmh = 0;
    int weather_code = 0;
    std::vector<WeatherDay> daily;
    std::string updated_at;
    std::string error;
};

struct FocusTimer {
    int preset_index = 2; // 0->5m, 1->15m, 2->25m, 3->45m, 4->60m
    int total_sec = 25 * 60;
    int remaining_sec = 25 * 60;
    bool running = false;
    bool completed = false;
    std::string done_at_text = "10:06";
};

struct Stopwatch {
    bool running = false;
    double elapsed_sec = 0.0;
    std::vector<double> laps;
};

enum class ClipKind {
    Text,
    Code,
    Colour,
    Link
};

struct ClipItem {
    std::string text;
    ClipKind kind = ClipKind::Text;
    Color swatch_color {};
    int64_t created_epoch = 0;
};

enum class TrayShareMode {
    QrPhone = 0,
    Email = 1
};

struct TrayShareState {
    bool has_file = false;
    std::string file_path;
    std::string file_name;
    std::string ext;
    uint64_t size_bytes = 0;
    TrayShareMode mode = TrayShareMode::QrPhone;

    bool qr_internet_mode = false;
    bool qr_uploading = false;
    bool qr_active = false;
    std::string qr_url;
    std::string qr_internet_url;
    int qr_size = 0;
    std::vector<uint8_t> qr_modules;
    int qr_downloads = 0;
    std::string qr_error;

    std::string email_to;
    bool email_sending = false;
    bool email_sent_ok = false;
    std::string email_status;
};

struct CalendarEvent {
    std::string id;
    std::string title;
    int start_min = 9 * 60 + 45;
    int end_min = 10 * 60;
    std::string location;
    std::string join_url;
    int day_of_month = 17;
    int color_index = 0;
};

struct ChatMessage {
    bool is_user = true;
    std::string text;
    std::string attachment_label;
};

struct PikoChatContext {
    bool capturing = false;
    bool loading = false;
    bool has_screenshot = false;
    std::string target_window;
    std::string image_base64;
    std::string input;
    std::string error;
    std::vector<ChatMessage> messages;
    float scroll_y = 0.0f;
    float visual_scroll_y = 0.0f;
    float max_scroll_y = 0.0f;
    bool auto_scroll_bottom = true;
    std::string active_model_label;
};

struct ChatSession {
    uint64_t id = 1;
    std::string title;
    std::vector<ChatMessage> messages;
    std::string input;
    std::string error;
    std::string active_model_label;
    float scroll_y = 0.0f;
    float max_scroll_y = 0.0f;
    bool auto_scroll_bottom = true;
    bool loading = false;
    bool unread_reply = false;
    uint64_t req_gen = 0;
};

struct MailMessage {
    std::string thread_id_hex;
    std::string message_id;
    std::string sender_name;
    std::string sender_email;
    std::string subject;
    int64_t timestamp_epoch = 0;
    bool unread = false;
    bool starred = false;
};

struct MailSummary {
    bool configured = false;
    bool connected = false;
    bool loading = false;
    std::string account_email;
    int unread_count = 0;
    int today_unread = 0;
    int starred_count = 0;
    std::vector<MailMessage> recent;
    std::string checked_at;
    std::string error;
    float scroll_y = 0.0f;
    float visual_scroll_y = 0.0f;
    float max_scroll_y = 0.0f;
};

enum class SpotlightScope {
    All = 0,
    Apps = 1,
    Files = 2,
    Actions = 3,
    Clipboard = 4
};

enum class SpotlightPhase {
    None = 0,
    TopRetracting = 1,
    SpotlightOpen = 2,
    SpotlightClosing = 3,
    TopReemerging = 4
};

enum class SpotlightItemKind {
    App = 0,
    Folder = 1,
    File = 2,
    Calculator = 3,
    Action = 4,
    Clipboard = 5,
    WebSearch = 6,
    AskPikoAi = 7
};

struct SpotlightFileEntry {
    std::string name;
    std::string path;
    std::string parent_name;
    std::string ext_upper;
    bool is_dir = false;
    bool is_risky_exec = false;
    uint64_t size_bytes = 0;
    int64_t modified_epoch = 0;
};

struct SpotlightResult {
    SpotlightItemKind kind = SpotlightItemKind::File;
    std::string title;
    std::string subtitle;
    std::string action_hint;
    std::string payload;
    std::string parent_name;
    std::string ext_upper;
    bool is_risky_exec = false;
    int score = 0;
};

enum class UpdateCheckState {
    Idle = 0,
    Checking = 1,
    UpToDate = 2,
    UpdateAvailable = 3,
    Offline = 4,
    Error = 5
};

struct UpdateInfo {
    bool available = false;
    UpdateCheckState check_state = UpdateCheckState::Idle;
    std::string version_tag;
    std::string release_title;
    std::string release_url;
};

inline constexpr int kDockReorderableCount = 10;
inline constexpr int kDefaultTabOrder[10] = {2, 4, 1, 3, 9, 0, 10, 6, 7, 8};

struct HardwareStats {
    bool hwinfo_connected = false;
    bool native_active = false;
    bool hwinfo_active = false;
    bool has_cpu_usage = false;
    bool has_cpu_temp = false;
    bool has_gpu_usage = false;
    bool has_gpu_temp = false;
    int cpu_usage_pct = 0;
    int cpu_temp_c = 0;
    int gpu_usage_pct = 0;
    int gpu_temp_c = 0;
    std::string cpu_sensor_name;
    std::string gpu_sensor_name;
    std::string gpu_name;
};

struct Settings {
    bool sound_enabled = false;
    bool quiet_mode = false;
    bool hide_in_games = true;
    bool hover_to_expand = true;
    bool weather_enabled = true;
    bool launch_at_login = true;
    bool macos_accessibility_prompted = false;
    Language language = Language::EN;
    bool language_chosen = false;
    int top_offset_mode = 1;     // legacy compatibility (derived from top_offset_px)
    int top_offset_px = 2;       // 0..32 px smooth slider
    int idle_scale_x_mode = 1;   // 0: 1x, 1: 1.5x, 2: 2x
    int idle_scale_y_mode = 1;   // 0: 1x, 1: 1.15x, 2: 1.25x
    HomeLook home_look = HomeLook::SwissRail;
    GlassTheme glass_theme = GlassTheme::Titanium;
    bool hw_show_island = true;
    bool hw_show_cpu_usage = true;
    bool hw_show_cpu_temp = false;
    bool hw_show_gpu_usage = true;
    bool hw_show_gpu_temp = true;
    bool hw_on_left = true;
    bool show_spotlight_button = true;
    int apps_max_count = 12; // 8, 12, or 16
    int tab_order[10] = {2, 4, 1, 3, 9, 0, 10, 6, 7, 8};
    int tab_scale_mode[12] = {1, 1, 1, 2, 1, 1, 1, 1, 1, 4, 1, 1}; // 0: 0.75x, 1: 1x, 2: 1.25x, 3: 1.50x, 4: 1.15x
    HotkeyBinding hotkeys[kHotkeyCount] = {}; // indices 0..5 => HotkeyId 1..6
    AiProvider ai_provider = AiProvider::Gemini;
    std::string api_key;
    std::string ai_model = "gemini-3.5-flash-lite";
    std::string gmail_email;
    std::string gmail_app_password;
    std::string weather_city = "Adana";
};

struct RuntimeInfo {
    int port = 47821;
    std::string token;
    int64_t pid = 0;
};

enum class HitAction {
    None,
    ExpandIsland,
    CollapseIsland,
    UntuckIsland,
    TuckIsland,
    HideIsland,
    QuitApp,
    SelectTab,
    SelectHomeLook,
    SelectGlassTheme,
    ToggleHwSetting,
    OpenHardwareSettings,
    PokeMascot,
    LaunchApp,
    TogglePinApp,
    HideApp,
    AddAppPicker,
    ToggleSound,
    ToggleQuiet,
    ToggleHideInGames,
    ToggleHoverExpand,
    MediaPrev,
    MediaPlayPause,
    MediaNext,
    MediaSeekBack,
    MediaSeekForward,
    MediaSeekTo,
    MediaRequestPermission,
    MediaRequestAccessibility,
    OpenAutomationSettings,
    ClockSelectMode,
    FocusToggle,
    FocusStop,
    FocusAdd5Min,
    FocusSelectPreset,
    StopwatchToggle,
    StopwatchReset,
    StopwatchLap,
    EditChatInput,
    SendChat,
    CaptureFrontWindow,
    NewChat,
    QuickPromptChip,
    CopyLastReply,
    OpenAiSettings,
    CopyClip,
    ClearClips,
    ScrollClipsLeft,
    ScrollClipsRight,
    TrayPickFile,
    TraySetMode,
    TrayToggleQr,
    TraySetQrNetworkMode,
    TrayCopyQrUrl,
    TrayEditEmailTo,
    TraySendEmail,
    ClearTray,
    SelectCalendarDay,
    ShiftCalendarWeek,
    ToggleCalendarView,
    ToggleAddEvent,
    EditEventTitle,
    EditEventTime,
    SubmitAddEvent,
    JoinCalendarEvent,
    OpenMailUrl,
    OpenMailMessage,
    OpenMailFilter,
    OpenMailAlert,
    DismissMailAlert,
    OpenUpdateAlert,
    DismissUpdateAlert,
    CheckForUpdates,
    OpenUpdateRelease,
    NewMailUrl,
    OpenGmailSettings,
    OpenAppPasswordUrl,
    EditGmailEmail,
    EditGmailPassword,
    ClearGmailPassword,
    SaveAndSyncGmail,
    DisconnectGmail,
    SettingsTabSelect,
    ToggleSettingBool,
    SelectTopOffset,
    TopOffsetSliderTrack,
    ToggleLangDropdown,
    ToggleSizeDropdown,
    ToggleDockReorder,
    StartRecordHotkey,
    ConfirmHotkeyYes,
    ConfirmHotkeyNo,
    SelectTabScale,
    SelectIdleScaleX,
    SelectIdleScaleY,
    SelectAppsMaxCount,
    MoveTabOrder,
    ResetTabOrder,
    OpenWeatherSettings,
    SelectLanguage,
    SelectAiProvider,
    EditApiKey,
    ClearApiKey,
    SaveAiSettings,
    TestAiSettings,
    OpenAiKeyUrl,
    EditAiModel,
    EditWeatherCity,
    SelectChatSession,
    CloseChatSession,
    MediaSeekTrack,
    VolumeSliderTrack,
    VolumeToggleMute,
    SplitMusicBubble,
    DockReorderSlot,
    SpotlightSelectScope,
    SpotlightSelectItem,
    SpotlightRevealItem,
    SpotlightClearQuery,
    OpenSpotlight
};

struct HitRegion {
    Rect rect;
    HitAction action = HitAction::None;
    int param = 0;
    bool is_mascot = false;
};

} // namespace piko

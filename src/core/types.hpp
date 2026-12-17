#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace piko {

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
    Clock = 0,
    CompactApps = 1,
    Dials = 2,
    AllApps = 3,
    Zen = 4,
    Bento = 5,
    Analog = 6,
    Horizon = 7,
    Pulse = 8,
    Atmosphere = 9,
    Terminal = 10,
    SplitDeck = 11
};

enum class AccentTheme {
    Midnight = 0,
    Ocean = 1,
    Amethyst = 2,
    Emerald = 3,
    Rose = 4
};

enum class SurfaceTheme {
    Black = 0,
    DarkGray = 1,
    WarmSand = 2,
    White = 3
};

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
    Theme = 1,
    Size = 2,
    Apps = 3,
    PikoAI = 4,
    Gmail = 5,
    Shortcuts = 6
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

enum class HotkeyId {
    ToggleExpand = 1,
    ToggleTimer = 2,
    ToggleStopwatch = 3,
    AskScreen = 4,
    ToggleHide = 5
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

struct TrayFileItem {
    std::string path;
    std::string name;
    std::string ext;
    uint64_t size_bytes = 0;
    bool is_directory = false;
    int item_count = -1;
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
    float max_scroll_y = 0.0f;
};

inline constexpr int kDefaultTabOrder[11] = {5, 2, 4, 1, 3, 0, 9, 10, 6, 7, 8};

struct Settings {
    bool sound_enabled = true;
    bool quiet_mode = false;
    bool hide_in_games = false;
    bool hover_to_expand = true;
    bool weather_enabled = true;
    bool launch_at_login = false;
    Language language = Language::EN;
    bool language_chosen = false;
    int top_offset_mode = 1;     // 0: 0px flat-top, 1: 2px macOS oval, 2: 6px oval, 3: 12px oval, 4: 32px macOS Notch oval
    int idle_scale_x_mode = 2;   // 0: 1x, 1: 1.5x, 2: 2x
    int idle_scale_y_mode = 0;   // 0: 1x, 1: 1.5x, 2: 2x
    SurfaceTheme surface_theme = SurfaceTheme::DarkGray;
    HomeLook home_look = HomeLook::Horizon;
    bool home_look_neon = false;
    int apps_max_count = 12; // 8, 12, or 16
    int tab_order[11] = {5, 2, 4, 1, 3, 0, 9, 10, 6, 7, 8};
    int tab_scale_mode[12] = {1, 1, 1, 2, 1, 1, 1, 1, 1, 2, 1, 1}; // 0: 0.75x, 1: 1x, 2: 1.25x, 3: 1.50x
    AccentTheme accent_theme = AccentTheme::Midnight;
    bool use_custom_accent = true;
    uint32_t custom_accent_rgb = 0x2F25FA;
    float custom_accent_hue = 0.674f;
    AiProvider ai_provider = AiProvider::Gemini;
    std::string api_key;
    std::string ai_model = "gemini-4-hydrogen";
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
    SelectSurfaceTheme,
    SelectAccentTheme,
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
    RevealTrayFile,
    RemoveTrayFile,
    ClearTray,
    CopyTrayPaths,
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
    SelectTabScale,
    SelectIdleScaleX,
    SelectIdleScaleY,
    SelectAppsMaxCount,
    MoveTabOrder,
    ResetTabOrder,
    PickAccentSpectrum,
    OpenWeatherSettings,
    SelectLanguage,
    SelectAiProvider,
    EditApiKey,
    ClearApiKey,
    SaveAiSettings,
    TestAiSettings,
    OpenAiKeyUrl,
    EditAiModel,
    SelectAiModelPreset,
    EditWeatherCity,
    SelectChatSession,
    CloseChatSession
};

struct HitRegion {
    Rect rect;
    HitAction action = HitAction::None;
    int param = 0;
    bool is_mascot = false;
};

} // namespace piko

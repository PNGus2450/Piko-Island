#include "config.hpp"
#include "base64.hpp"
#include "i18n.hpp"
#include "json.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#else
#include <cerrno>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace piko {

namespace {

std::string protect_secret(const std::string& plain) {
    if (plain.empty()) return "";
#ifdef _WIN32
    DATA_BLOB in_blob {};
    in_blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
    in_blob.cbData = static_cast<DWORD>(plain.size());
    DATA_BLOB out_blob {};
    if (CryptProtectData(&in_blob, L"PikoIsland", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out_blob)) {
        std::string b64 = base64_encode(out_blob.pbData, out_blob.cbData);
        LocalFree(out_blob.pbData);
        return "dpapi:" + b64;
    }
#endif
    return plain;
}

std::string unprotect_secret(const std::string& stored) {
    if (stored.empty()) return "";
#ifdef _WIN32
    static constexpr const char kPrefix[] = "dpapi:";
    if (stored.rfind(kPrefix, 0) == 0) {
        std::vector<uint8_t> raw;
        if (!base64_decode(stored.substr(sizeof(kPrefix) - 1), raw) || raw.empty()) {
            return "";
        }
        DATA_BLOB in_blob {};
        in_blob.pbData = raw.data();
        in_blob.cbData = static_cast<DWORD>(raw.size());
        DATA_BLOB out_blob {};
        if (CryptUnprotectData(&in_blob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out_blob)) {
            std::string plain(reinterpret_cast<const char*>(out_blob.pbData), out_blob.cbData);
            LocalFree(out_blob.pbData);
            return plain;
        }
        return "";
    }
#endif
    return stored;
}

std::string default_model_name(AiProvider p) {
    switch (p) {
        case AiProvider::Gemini: return "gemini-4-hydrogen";
        case AiProvider::OpenAI: return "gpt-4o-mini";
        case AiProvider::Anthropic: return "claude-sonnet-4-20250514";
    }
    return "gemini-4-hydrogen";
}

bool is_deprecated_gemini_model(const std::string& m) {
    return m.empty() ||
           m == "gemini-2.5-flash" ||
           m == "gemini-2.0-flash" ||
           m == "gemini-2.0-flash-lite" ||
           m == "gemini-1.5-flash" ||
           m == "gemini-1.5-pro" ||
           m == "gemini-4-argon";
}

} // namespace

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    char last = a.back();
#ifdef _WIN32
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
#else
    if (last == '/') return a + b;
    return a + "/" + b;
#endif
}

std::string default_home_dir() {
#ifdef _WIN32
    const char* profile = std::getenv("USERPROFILE");
    if (profile && *profile) return profile;
    const char* drive = std::getenv("HOMEDRIVE");
    const char* path = std::getenv("HOMEPATH");
    if (drive && path) return std::string(drive) + path;
    return ".";
#else
    const char* home = std::getenv("HOME");
    return (home && *home) ? std::string(home) : ".";
#endif
}

std::string default_config_dir() {
#ifdef _WIN32
    const char* appdata = std::getenv("APPDATA");
    if (appdata && *appdata) return path_join(appdata, "PikoIsland");
    return path_join(default_home_dir(), ".piko-island");
#elif defined(__APPLE__)
    return path_join(path_join(path_join(default_home_dir(), "Library"), "Application Support"), "PikoIsland");
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return path_join(xdg, "piko-island");
    return path_join(path_join(default_home_dir(), ".config"), "piko-island");
#endif
}

bool ensure_dir_exists(const std::string& path) {
    if (path.empty()) return false;
#ifdef _WIN32
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        char c = path[i];
        cur.push_back(c);
        if (c == '\\' || c == '/' || i + 1 == path.size()) {
            if (cur.size() <= 3 && cur.find(':') != std::string::npos) continue;
            CreateDirectoryA(cur.c_str(), nullptr);
        }
    }
    DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    std::string cur;
    if (path[0] == '/') cur.push_back('/');
    for (size_t i = (path[0] == '/' ? 1 : 0); i < path.size(); ++i) {
        char c = path[i];
        cur.push_back(c);
        if (c == '/' || i + 1 == path.size()) {
            if (cur == "/") continue;
            if (::mkdir(cur.c_str(), 0700) != 0 && errno != EEXIST) {
                return false;
            }
        }
    }
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

bool read_text_file(const std::string& path, std::string& out) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    out = oss.str();
    return true;
}

bool write_text_file(const std::string& path, const std::string& content, bool restrict_perms) {
    size_t sep = path.find_last_of("/\\");
    if (sep != std::string::npos) {
        ensure_dir_exists(path.substr(0, sep));
    }
    std::string tmp = path + ".tmp";
    {
        std::ofstream ofs(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) return false;
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!ofs.good()) return false;
    }
#ifdef _WIN32
    (void)restrict_perms;
    if (!MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::remove(tmp.c_str());
        return false;
    }
#else
    if (restrict_perms) {
        ::chmod(tmp.c_str(), 0600);
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
#endif
    return true;
}

bool remove_file_if_exists(const std::string& path) {
    return std::remove(path.c_str()) == 0;
}

std::string generate_random_hex_token(size_t bytes) {
    std::vector<uint8_t> buf(bytes, 0);
#ifdef _WIN32
    BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(buf.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
#elif defined(__APPLE__)
    arc4random_buf(buf.data(), buf.size());
#else
    std::ifstream urand("/dev/urandom", std::ios::binary);
    if (urand.is_open()) {
        urand.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    }
#endif
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (uint8_t b : buf) {
        out.push_back(kHex[(b >> 4) & 0x0F]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

void sanitize_tab_order(int order[11]) {
    bool seen[11] = {};
    int valid[11] = {};
    int count = 0;
    for (int i = 0; i < 11; ++i) {
        int v = order[i];
        if (v >= 0 && v < 11 && !seen[v]) {
            seen[v] = true;
            valid[count++] = v;
        }
    }
    for (int v = 0; v < 11 && count < 11; ++v) {
        if (!seen[v]) {
            seen[v] = true;
            valid[count++] = v;
        }
    }
    for (int i = 0; i < 11; ++i) {
        order[i] = valid[i];
    }
}

int sanitize_apps_max_count(int n) {
    if (n >= 15) return 16;
    if (n >= 10) return 12;
    return 8;
}

Settings load_settings(const std::string& config_dir) {
    Settings s;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "config.json"), raw)) {
        return s;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_object()) {
        return s;
    }
    s.sound_enabled = j.get("sound_enabled").as_bool(s.sound_enabled);
    s.quiet_mode = j.get("quiet_mode").as_bool(s.quiet_mode);
    s.hide_in_games = j.get("hide_in_games").as_bool(s.hide_in_games);
    s.hover_to_expand = j.get("hover_to_expand").as_bool(s.hover_to_expand);
    s.weather_enabled = j.get("weather_enabled").as_bool(s.weather_enabled);
    s.launch_at_login = j.get("launch_at_login").as_bool(s.launch_at_login);

    std::string lang = j.get("language").as_string_or("en");
    s.language = language_from_code(lang);
    s.language_chosen = j.get("language_chosen").as_bool(true);

    int cfg_ver = j.get("config_version").as_int(1);
    if (cfg_ver < 5 && j.get("hover_to_expand").is_null()) s.hover_to_expand = false;
    bool has_top = !j.get("top_offset_mode").is_null();
    int raw_top = j.get("top_offset_mode").as_int(s.top_offset_mode);
    if (has_top && cfg_ver < 3) {
        if (raw_top == 1) raw_top = 2;
        else if (raw_top == 2) raw_top = 3;
    }
    s.top_offset_mode = std::max(0, std::min(4, raw_top));

    if (cfg_ver < 5 && j.get("idle_scale_x_mode").is_null()) s.idle_scale_x_mode = 0;
    s.idle_scale_x_mode = std::max(0, std::min(2, j.get("idle_scale_x_mode").as_int(s.idle_scale_x_mode)));
    s.idle_scale_y_mode = std::max(0, std::min(2, j.get("idle_scale_y_mode").as_int(s.idle_scale_y_mode)));
    s.surface_theme = static_cast<SurfaceTheme>(std::max(0, std::min(3, j.get("surface_theme").as_int(cfg_ver < 5 ? 0 : static_cast<int>(s.surface_theme)))));
    s.home_look = static_cast<HomeLook>(std::max(0, std::min(11, j.get("home_look").as_int(cfg_ver < 5 ? 0 : static_cast<int>(s.home_look)))));
    s.home_look_neon = j.get("home_look_neon").as_bool(false);
    s.apps_max_count = sanitize_apps_max_count(j.get("apps_max_count").as_int(cfg_ver < 5 ? 8 : s.apps_max_count));

    const Json& to_v = j.get("tab_order");
    if (to_v.is_array()) {
        const auto& arr = to_v.as_array();
        for (size_t i = 0; i < 11 && i < arr.size(); ++i) {
            s.tab_order[i] = arr[i].as_int(static_cast<int>(i));
        }
    } else if (cfg_ver < 5) {
        for (int i = 0; i < 11; ++i) s.tab_order[i] = i;
    }
    sanitize_tab_order(s.tab_order);

    auto map_legacy_expanded = [](int old_m) -> int {
        if (old_m <= 0) return 1;
        if (old_m == 1) return 2;
        return 3;
    };
    auto map_legacy_piko_mail = [](int old_m) -> int {
        if (old_m <= 0) return 1;
        if (old_m == 1) return 2;
        return 3;
    };
    const Json& ts_v = j.get("tab_scale_mode");
    if (cfg_ver < 4 && !ts_v.is_array()) {
        if (!j.get("expanded_scale_mode").is_null()) {
            int mapped = map_legacy_expanded(j.get("expanded_scale_mode").as_int(1));
            for (int i = 0; i < 12; ++i) {
                s.tab_scale_mode[i] = mapped;
            }
        }
        if (!j.get("piko_size_mode").is_null()) {
            s.tab_scale_mode[static_cast<int>(ExpandedTab::Piko)] =
                map_legacy_piko_mail(j.get("piko_size_mode").as_int(1));
        }
        if (!j.get("mail_size_mode").is_null()) {
            s.tab_scale_mode[static_cast<int>(ExpandedTab::Mail)] =
                map_legacy_piko_mail(j.get("mail_size_mode").as_int(1));
        }
    } else if (ts_v.is_array()) {
        const auto& arr = ts_v.as_array();
        for (size_t i = 0; i < 12 && i < arr.size(); ++i) {
            s.tab_scale_mode[i] = std::max(0, std::min(3, arr[i].as_int(s.tab_scale_mode[i])));
        }
    }

    s.accent_theme = static_cast<AccentTheme>(std::max(0, std::min(4, j.get("accent_theme").as_int(0))));
    s.use_custom_accent = j.get("use_custom_accent").as_bool(cfg_ver < 5 ? false : s.use_custom_accent);
    const Json& rgb_v = j.get("custom_accent_rgb");
    if (rgb_v.is_string()) {
        std::string hx = rgb_v.as_string_or("");
        if (!hx.empty() && hx[0] == '#') hx.erase(0, 1);
        if (hx.size() == 6) {
            unsigned long val = std::strtoul(hx.c_str(), nullptr, 16);
            s.custom_accent_rgb = static_cast<uint32_t>(val & 0xFFFFFFul);
        }
    } else if (!rgb_v.is_null()) {
        s.custom_accent_rgb = static_cast<uint32_t>(rgb_v.as_int64(s.custom_accent_rgb)) & 0xFFFFFFu;
    }
    s.custom_accent_hue = std::max(0.0f, std::min(1.0f, static_cast<float>(j.get("custom_accent_hue").as_number(s.custom_accent_hue))));

    std::string prov = j.get("ai_provider").as_string_or("gemini");
    if (prov == "openai") s.ai_provider = AiProvider::OpenAI;
    else if (prov == "anthropic") s.ai_provider = AiProvider::Anthropic;
    else s.ai_provider = AiProvider::Gemini;

    s.api_key = unprotect_secret(j.get("api_key").as_string_or(""));
    s.ai_model = j.get("ai_model").as_string_or(default_model_name(s.ai_provider));
    if (s.ai_provider == AiProvider::OpenAI && s.api_key.empty() && s.ai_model == "gpt-4o-mini") {
        s.ai_provider = AiProvider::Gemini;
        s.ai_model = default_model_name(AiProvider::Gemini);
    }
    if (s.ai_provider == AiProvider::Gemini && is_deprecated_gemini_model(s.ai_model)) {
        s.ai_model = default_model_name(AiProvider::Gemini);
    }

    s.gmail_email = j.get("gmail_email").as_string_or("");
    s.gmail_app_password = unprotect_secret(j.get("gmail_app_password").as_string_or(""));
    s.weather_city = j.get("weather_city").as_string_or(cfg_ver < 5 ? "Istanbul" : s.weather_city);
    return s;
}

bool save_settings(const std::string& config_dir, const Settings& s) {
    Json j = Json::object();
    j["config_version"] = 5;
    j["sound_enabled"] = s.sound_enabled;
    j["quiet_mode"] = s.quiet_mode;
    j["hide_in_games"] = s.hide_in_games;
    j["hover_to_expand"] = s.hover_to_expand;
    j["weather_enabled"] = s.weather_enabled;
    j["launch_at_login"] = s.launch_at_login;
    j["language"] = language_code(s.language);
    j["language_chosen"] = s.language_chosen;
    j["top_offset_mode"] = s.top_offset_mode;
    j["idle_scale_x_mode"] = s.idle_scale_x_mode;
    j["idle_scale_y_mode"] = s.idle_scale_y_mode;
    j["surface_theme"] = static_cast<int>(s.surface_theme);
    j["home_look"] = static_cast<int>(s.home_look);
    j["home_look_neon"] = s.home_look_neon;
    j["apps_max_count"] = sanitize_apps_max_count(s.apps_max_count);
    {
        Json ord = Json::array();
        int copy_ord[11];
        for (int i = 0; i < 11; ++i) copy_ord[i] = s.tab_order[i];
        sanitize_tab_order(copy_ord);
        for (int i = 0; i < 11; ++i) ord.push_back(copy_ord[i]);
        j["tab_order"] = std::move(ord);
    }
    {
        Json ts = Json::array();
        for (int i = 0; i < 12; ++i) ts.push_back(std::max(0, std::min(3, s.tab_scale_mode[i])));
        j["tab_scale_mode"] = std::move(ts);
    }
    j["accent_theme"] = static_cast<int>(s.accent_theme);
    j["use_custom_accent"] = s.use_custom_accent;
    char hex_buf[16];
    std::snprintf(hex_buf, sizeof(hex_buf), "#%06X", static_cast<unsigned int>(s.custom_accent_rgb & 0xFFFFFFu));
    j["custom_accent_rgb"] = std::string(hex_buf);
    j["custom_accent_hue"] = static_cast<double>(s.custom_accent_hue);

    const char* prov_str = "gemini";
    if (s.ai_provider == AiProvider::OpenAI) prov_str = "openai";
    else if (s.ai_provider == AiProvider::Anthropic) prov_str = "anthropic";
    j["ai_provider"] = prov_str;
    j["api_key"] = protect_secret(s.api_key);
    j["ai_model"] = s.ai_model.empty() ? default_model_name(s.ai_provider) : s.ai_model;
    j["gmail_email"] = s.gmail_email;
    j["gmail_app_password"] = protect_secret(s.gmail_app_password);
    j["weather_city"] = s.weather_city;
    return write_text_file(path_join(config_dir, "config.json"), j.dump(2) + "\n", true);
}

std::vector<CalendarEvent> load_events(const std::string& config_dir) {
    std::vector<CalendarEvent> out;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "events.json"), raw)) {
        return out;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_array()) {
        return out;
    }
    for (const auto& item : j.as_array()) {
        if (!item.is_object()) continue;
        CalendarEvent ev;
        ev.id = item.get("id").as_string_or("ev");
        ev.title = item.get("title").as_string_or("Event");
        ev.start_min = item.get("start_min").as_int(9 * 60);
        ev.end_min = item.get("end_min").as_int(ev.start_min + 30);
        ev.location = item.get("location").as_string_or("");
        ev.join_url = item.get("join_url").as_string_or("");
        ev.day_of_month = item.get("day_of_month").as_int(17);
        ev.color_index = item.get("color_index").as_int(0);
        out.push_back(std::move(ev));
    }
    return out;
}

bool save_events(const std::string& config_dir, const std::vector<CalendarEvent>& events) {
    Json arr = Json::array();
    for (const auto& ev : events) {
        Json item = Json::object();
        item["id"] = ev.id;
        item["title"] = ev.title;
        item["start_min"] = ev.start_min;
        item["end_min"] = ev.end_min;
        item["location"] = ev.location;
        item["join_url"] = ev.join_url;
        item["day_of_month"] = ev.day_of_month;
        item["color_index"] = ev.color_index;
        arr.push_back(std::move(item));
    }
    return write_text_file(path_join(config_dir, "events.json"), arr.dump(2) + "\n", true);
}

std::vector<AppEntry> load_apps(const std::string& config_dir) {
    std::vector<AppEntry> out;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "apps.json"), raw)) {
        return out;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_array()) {
        return out;
    }
    for (const auto& item : j.as_array()) {
        if (!item.is_object()) continue;
        AppEntry a;
        a.path = item.get("path").as_string_or("");
        a.name = item.get("name").as_string_or("");
        if (a.path.empty() || a.name.empty()) continue;
        a.launch_count = item.get("launch_count").as_int(0);
        a.use_count = item.get("use_count").as_int(0);
        a.last_used_epoch = item.get("last_used_epoch").as_int64(0);
        a.pinned = item.get("pinned").as_bool(false);
        a.hidden = item.get("hidden").as_bool(false);
        a.custom = item.get("custom").as_bool(false);
        out.push_back(std::move(a));
    }
    return out;
}

bool save_apps(const std::string& config_dir, const std::vector<AppEntry>& apps) {
    Json arr = Json::array();
    for (const auto& a : apps) {
        if (a.path.empty() || a.name.empty()) continue;
        Json item = Json::object();
        item["path"] = a.path;
        item["name"] = a.name;
        item["launch_count"] = a.launch_count;
        item["use_count"] = a.use_count;
        item["last_used_epoch"] = a.last_used_epoch;
        item["pinned"] = a.pinned;
        item["hidden"] = a.hidden;
        item["custom"] = a.custom;
        arr.push_back(std::move(item));
    }
    return write_text_file(path_join(config_dir, "apps.json"), arr.dump(2) + "\n", true);
}

void load_chats(const std::string& config_dir, std::vector<ChatSession>& out_sessions, int& out_active_idx) {
    out_sessions.clear();
    out_active_idx = 0;
    std::string raw;
    if (!read_text_file(path_join(config_dir, "chats.json"), raw)) {
        return;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_object()) {
        return;
    }
    const Json& arr = j.get("sessions");
    if (arr.is_array()) {
        uint64_t next_id = 1;
        for (const auto& item : arr.as_array()) {
            if (!item.is_object()) continue;
            if (out_sessions.size() >= 8) break;
            ChatSession cs;
            uint64_t raw_id = static_cast<uint64_t>(std::max<int64_t>(0, item.get("id").as_int64(0)));
            bool dup = (raw_id == 0);
            for (const auto& ex : out_sessions) {
                if (ex.id == raw_id) {
                    dup = true;
                    break;
                }
            }
            if (dup) {
                while (true) {
                    bool used = false;
                    for (const auto& ex : out_sessions) {
                        if (ex.id == next_id) { used = true; break; }
                    }
                    if (!used) break;
                    ++next_id;
                }
                cs.id = next_id++;
            } else {
                cs.id = raw_id;
                if (raw_id >= next_id) next_id = raw_id + 1;
            }
            cs.title = item.get("title").as_string_or("");
            cs.input = item.get("input").as_string_or("");
            const Json& msgs = item.get("messages");
            if (msgs.is_array()) {
                for (const auto& mv : msgs.as_array()) {
                    if (!mv.is_object()) continue;
                    ChatMessage cm;
                    cm.is_user = mv.get("is_user").as_bool(true);
                    cm.text = mv.get("text").as_string_or("");
                    cm.attachment_label = mv.get("attachment").as_string_or("");
                    if (cm.text.empty() && cm.attachment_label.empty()) continue;
                    cs.messages.push_back(std::move(cm));
                    if (cs.messages.size() > 20) {
                        cs.messages.erase(cs.messages.begin());
                    }
                }
            }
            out_sessions.push_back(std::move(cs));
        }
    }
    if (!out_sessions.empty()) {
        int act = j.get("active").as_int(0);
        out_active_idx = std::max(0, std::min(static_cast<int>(out_sessions.size()) - 1, act));
    }
}

bool save_chats(const std::string& config_dir, const std::vector<ChatSession>& sessions, int active_idx) {
    Json root = Json::object();
    root["active"] = std::max(0, active_idx);
    Json arr = Json::array();
    size_t count = std::min<size_t>(8, sessions.size());
    for (size_t i = 0; i < count; ++i) {
        const auto& cs = sessions[i];
        Json item = Json::object();
        item["id"] = static_cast<int64_t>(cs.id);
        item["title"] = cs.title;
        item["input"] = cs.input;
        Json msgs = Json::array();
        size_t start = (cs.messages.size() > 20) ? (cs.messages.size() - 20) : 0;
        for (size_t m = start; m < cs.messages.size(); ++m) {
            Json mv = Json::object();
            mv["is_user"] = cs.messages[m].is_user;
            mv["text"] = cs.messages[m].text;
            if (!cs.messages[m].attachment_label.empty()) {
                mv["attachment"] = cs.messages[m].attachment_label;
            }
            msgs.push_back(std::move(mv));
        }
        item["messages"] = std::move(msgs);
        arr.push_back(std::move(item));
    }
    root["sessions"] = std::move(arr);
    return write_text_file(path_join(config_dir, "chats.json"), root.dump(2) + "\n", true);
}

bool load_runtime_info(const std::string& config_dir, RuntimeInfo& out) {
    std::string raw;
    if (!read_text_file(path_join(config_dir, "runtime.json"), raw)) {
        return false;
    }
    Json j;
    if (!Json::parse(raw, j) || !j.is_object()) {
        return false;
    }
    out.port = j.get("port").as_int(0);
    out.token = j.get("token").as_string_or("");
    out.pid = j.get("pid").as_int64(0);
    return out.port > 0 && !out.token.empty();
}

bool save_runtime_info(const std::string& config_dir, const RuntimeInfo& info) {
    Json j = Json::object();
    j["port"] = info.port;
    j["token"] = info.token;
    j["pid"] = info.pid;
    return write_text_file(path_join(config_dir, "runtime.json"), j.dump(2) + "\n", true);
}

void remove_runtime_info(const std::string& config_dir) {
    remove_file_if_exists(path_join(config_dir, "runtime.json"));
}

} // namespace piko

#include "app.hpp"
#include "base64.hpp"
#include "config.hpp"
#include "i18n.hpp"
#include "json.hpp"
#include "qrcode.hpp"
#include "spotlight.hpp"
#include "ui_draw.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace piko {

namespace {

int64_t now_epoch() {
    return static_cast<int64_t>(std::time(nullptr));
}

std::string path_basename(const std::string& p) {
    if (p.empty()) return "";
    std::string s = p;
    while (!s.empty() && (s.back() == '/' || s.back() == '\\')) s.pop_back();
    size_t pos = s.find_last_of("/\\");
    return (pos == std::string::npos) ? s : s.substr(pos + 1);
}

std::string file_ext_upper(const std::string& p) {
    std::string name = path_basename(p);
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return "FILE";
    std::string ext = name.substr(dot + 1);
    for (char& c : ext) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (ext.size() > 4) ext.resize(4);
    return ext;
}

std::string to_lower_copy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string one_line_trim(std::string s, size_t max_len = 80) {
    for (char& c : s) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    size_t a = 0;
    while (a < s.size() && s[a] == ' ') ++a;
    size_t b = s.size();
    while (b > a && s[b - 1] == ' ') --b;
    s = s.substr(a, b - a);
    if (s.size() > max_len) {
        s = s.substr(0, max_len - 3) + "...";
    }
    return s;
}

std::string truncate_utf8_chars(const std::string& s, size_t max_chars) {
    if (s.empty() || max_chars == 0) return "";
    size_t chars = 0;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t adv = 1;
        if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) adv = 2;
        else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) adv = 3;
        else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) adv = 4;
        if (chars >= max_chars) {
            return s.substr(0, i) + "\xE2\x80\xA6";
        }
        ++chars;
        i += adv;
    }
    return s;
}

std::string make_reply_notification_preview(const std::string& reply) {
    std::string clean;
    clean.reserve(std::min<size_t>(reply.size(), 512));
    bool prev_sp = true;
    for (char ch : reply) {
        if (ch == '\r' || ch == '\n' || ch == '\t' || ch == ' ') {
            if (!prev_sp) {
                clean.push_back(' ');
                prev_sp = true;
            }
        } else {
            clean.push_back(ch);
            prev_sp = false;
        }
        if (clean.size() >= 512) break;
    }
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    return truncate_utf8_chars(clean, 120);
}

std::string weather_code_label(int code, Language lang) {
    if (code == 0) return translate_ui(lang, "Clear", "Açık");
    if (code <= 3) return translate_ui(lang, "Cloudy", "Bulutlu");
    if (code == 45 || code == 48) return translate_ui(lang, "Foggy", "Sisli");
    if (code >= 51 && code <= 67) return translate_ui(lang, "Rain", "Yağmurlu");
    if (code >= 71 && code <= 77) return translate_ui(lang, "Snow", "Karlı");
    if (code >= 80 && code <= 82) return translate_ui(lang, "Showers", "Sağanak");
    if (code >= 95) return translate_ui(lang, "Storm", "Fırtına");
    return translate_ui(lang, "Fair", "Açık");
}

constexpr int kFocusPresetsSec[5] = {5 * 60, 15 * 60, 25 * 60, 45 * 60, 60 * 60};

bool is_settings_field(int field_id) {
    return field_id == 1 || field_id == 2 || field_id == 3 ||
           field_id == 8 || field_id == 9;
}

std::string* active_text_target(AppState& s) {
    if (s.mode == IslandMode::Spotlight) {
        return &s.spotlight_query;
    }
    if (s.mode != IslandMode::Expanded) return nullptr;
    if (s.active_tab == ExpandedTab::Piko && s.focused_text_field == 4) {
        return &s.chat.input;
    }
    if (s.active_tab == ExpandedTab::Tray && s.tray.mode == TrayShareMode::Email && s.focused_text_field == 10) {
        return &s.tray.email_to;
    }
    if (s.active_tab == ExpandedTab::Calendar && s.calendar_adding_event) {
        if (s.focused_text_field == 6) return &s.new_event_title;
        if (s.focused_text_field == 7) return &s.new_event_time;
    }
    if (s.active_tab == ExpandedTab::Settings) {
        if (s.settings_tab == SettingsTab::General && s.focused_text_field == 3) return &s.settings.weather_city;
        if (s.settings_tab == SettingsTab::PikoAI) {
            if (s.focused_text_field == 1) return &s.settings.api_key;
            if (s.focused_text_field == 2) return &s.settings.ai_model;
        }
        if (s.settings_tab == SettingsTab::Gmail) {
            if (s.focused_text_field == 8) return &s.settings.gmail_email;
            if (s.focused_text_field == 9) return &s.settings.gmail_app_password;
        }
    }
    return nullptr;
}

std::string make_media_track_key(const MediaInfo& m) {
    if (!m.active || m.title.empty()) return "";
    if (m.is_browser && !m.source_url.empty()) {
        return m.source_url + "|" + m.title;
    }
    return m.title + "|" + m.artist;
}

bool is_model_permanently_unavailable(int status, const std::string& err) {
    if (status == 404) return true;
    std::string low = to_lower_copy(err);
    return low.find("no longer available") != std::string::npos ||
           low.find("deprecated") != std::string::npos ||
           low.find("not found") != std::string::npos ||
           low.find("not supported for generatecontent") != std::string::npos ||
           low.find("unknown model") != std::string::npos;
}

bool is_model_transiently_unavailable(int status, const std::string& err) {
    if (status == 503 || status == 502 || status == 504 || status == 429 || status == 0) return true;
    std::string low = to_lower_copy(err);
    return low.find("unavailable") != std::string::npos ||
           low.find("high demand") != std::string::npos ||
           low.find("overloaded") != std::string::npos ||
           low.find("timed out") != std::string::npos ||
           low.find("timeout") != std::string::npos ||
           low.find("quota") != std::string::npos;
}

bool is_thinking_config_error(int status, const std::string& err) {
    if (status != 400) return false;
    return to_lower_copy(err).find("thinking") != std::string::npos;
}

std::string clean_youtube_author(std::string author) {
    if (author.size() > 8 && author.compare(author.size() - 8, 8, " - Topic") == 0) {
        author.resize(author.size() - 8);
    }
    return sanitize_single_line(author, false);
}

std::string url_replace_substr(std::string s, const std::string& from, const std::string& to) {
    size_t pos = s.find(from);
    if (pos != std::string::npos) {
        s.replace(pos, from.size(), to);
    }
    return s;
}

void pop_utf8_char(std::string& s) {
    if (s.empty()) return;
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) {
        s.pop_back();
    }
    if (!s.empty()) s.pop_back();
}

int parse_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool parse_hex_color(const std::string& raw, Color& out) {
    std::string s = one_line_trim(raw, 16);
    if (s.empty() || s[0] != '#') return false;
    if (s.size() == 7) {
        int vals[6];
        for (int i = 0; i < 6; ++i) {
            vals[i] = parse_hex_nibble(s[i + 1]);
            if (vals[i] < 0) return false;
        }
        uint8_t r = static_cast<uint8_t>(vals[0] * 16 + vals[1]);
        uint8_t g = static_cast<uint8_t>(vals[2] * 16 + vals[3]);
        uint8_t b = static_cast<uint8_t>(vals[4] * 16 + vals[5]);
        out = Color::rgba(r, g, b, 1.0f);
        return true;
    }
    if (s.size() == 4) {
        int vals[3];
        for (int i = 0; i < 3; ++i) {
            vals[i] = parse_hex_nibble(s[i + 1]);
            if (vals[i] < 0) return false;
        }
        uint8_t r = static_cast<uint8_t>(vals[0] * 17);
        uint8_t g = static_cast<uint8_t>(vals[1] * 17);
        uint8_t b = static_cast<uint8_t>(vals[2] * 17);
        out = Color::rgba(r, g, b, 1.0f);
        return true;
    }
    return false;
}

int parse_hhmm_minutes(const std::string& hhmm, int fallback_min) {
    int hh = 0, mm = 0;
    if (std::sscanf(hhmm.c_str(), "%d:%d", &hh, &mm) == 2 &&
        hh >= 0 && hh < 24 && mm >= 0 && mm < 60) {
        return hh * 60 + mm;
    }
    return fallback_min;
}

int app_score(const AppEntry& a) {
    return a.launch_count * 5 + a.use_count;
}

void sort_apps_vector(std::vector<AppEntry>& apps) {
    std::sort(apps.begin(), apps.end(), [](const AppEntry& a, const AppEntry& b) {
        if (a.pinned != b.pinned) return a.pinned > b.pinned;
        if (a.custom != b.custom) return a.custom > b.custom;
        int sa = app_score(a);
        int sb = app_score(b);
        if (sa != sb) return sa > sb;
        if (a.last_used_epoch != b.last_used_epoch) return a.last_used_epoch > b.last_used_epoch;
        return a.name < b.name;
    });
}

void strip_suffix(std::string& s, const std::string& suffix) {
    if (s.size() > suffix.size() &&
        s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0) {
        s.resize(s.size() - suffix.size());
    }
}

bool mascot_visible_on_state(const AppState& s) {
    if (s.mode == IslandMode::QuickMenu) return true;
    if (s.mode == IslandMode::Idle) return !(s.focus.running || s.stopwatch.running);
    if (s.mode == IslandMode::Expanded) {
        if (s.active_tab == ExpandedTab::Home) {
            return s.settings.home_look == HomeLook::Monolith;
        }
        if (s.active_tab == ExpandedTab::Piko) return s.is_online;
        if (s.active_tab == ExpandedTab::Mail) return s.is_online && !s.mail.configured;
    }
    return false;
}

std::string short_gemini_badge(const std::string& m) {
    (void)m;
    return "3.5 Flash-Lite";
}

std::string map_media_control_error(const std::string& raw, Language lang) {
    if (raw == "NO_ACCESSIBILITY" || raw == "AX_DENIED") {
        return translate_ui(lang,
                            "Accessibility required: remove old entry with '-' and re-add with '+'.",
                            "Erişilebilirlik izni gerekli: Eski kaydı '-' ile silip '+' ile ekleyin.");
    }
    if (raw == "NO_PERMISSION_BROWSER") {
        return translate_ui(lang,
                            "Re-add Accessibility (-/+) or enable Apple Events JS in browser.",
                            "Erişilebilirlik iznini (-/+) yenileyin veya tarayıcıda Apple Events JS açın.");
    }
    if (raw == "AE_DENIED") {
        return translate_ui(lang,
                            "Automation permission denied (System Settings > Privacy > Automation).",
                            "Otomasyon izni kapalı (Sistem Ayarları > Gizlilik > Otomasyon).");
    }
    return one_line_trim(raw, 140);
}

} // namespace

std::string default_model_for_provider(AiProvider p) {
    switch (p) {
        case AiProvider::Gemini: return "gemini-3.5-flash-lite";
        case AiProvider::OpenAI: return "gpt-4o-mini";
        case AiProvider::Anthropic: return "claude-sonnet-4-20250514";
    }
    return "gemini-3.5-flash-lite";
}

std::string sanitize_single_line(const std::string& s, bool strip_all_spaces) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c == '\r' || c == '\n' || c == '\t') continue;
        if (strip_all_spaces && c == ' ') continue;
        out.push_back(static_cast<char>(c));
    }
    if (!strip_all_spaces) {
        size_t a = 0;
        while (a < out.size() && out[a] == ' ') ++a;
        size_t b = out.size();
        while (b > a && out[b - 1] == ' ') --b;
        out = out.substr(a, b - a);
    }
    return out;
}

std::string escape_imap_quoted(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        if (c == '\r' || c == '\n') continue;
        if (c == '\\' || c == '"') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

int parse_imap_search_count(const std::string& response) {
    std::istringstream iss(response);
    std::string line;
    int esearch_count = -1;
    int search_count = -1;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string low = to_lower_copy(line);
        size_t epos = low.find("* esearch");
        size_t spos = low.find("* search");
        if (epos != std::string::npos) {
            size_t pos = low.find("count ", epos);
            if (pos != std::string::npos) {
                const char* p = line.c_str() + pos + 6;
                while (*p == ' ') ++p;
                if (std::isdigit(static_cast<unsigned char>(*p))) {
                    esearch_count = std::atoi(p);
                }
            }
        } else if (spos != std::string::npos) {
            int cnt = 0;
            std::istringstream lss(line.substr(spos + 8));
            std::string tok;
            while (lss >> tok) {
                bool all_digits = !tok.empty();
                for (char c : tok) {
                    if (!std::isdigit(static_cast<unsigned char>(c))) {
                        all_digits = false;
                        break;
                    }
                }
                if (all_digits) ++cnt;
            }
            search_count = cnt;
        }
    }
    if (esearch_count >= 0) return esearch_count;
    return search_count;
}

std::vector<uint64_t> parse_imap_search_tail_ids(const std::string& response, size_t max_count) {
    std::vector<uint64_t> ids;
    if (max_count == 0) return ids;
    std::istringstream iss(response);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string low = to_lower_copy(line);
        if (low.rfind("* search", 0) == 0 && (line.size() == 8 || line[8] == ' ')) {
            std::istringstream lss(line.substr(8));
            std::string tok;
            while (lss >> tok) {
                bool all_digits = !tok.empty();
                for (char c : tok) {
                    if (!std::isdigit(static_cast<unsigned char>(c))) {
                        all_digits = false;
                        break;
                    }
                }
                if (all_digits) {
                    uint64_t id = std::strtoull(tok.c_str(), nullptr, 10);
                    if (id > 0) ids.push_back(id);
                }
            }
        }
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    if (ids.size() > max_count) {
        ids.erase(ids.begin(), ids.end() - static_cast<std::ptrdiff_t>(max_count));
    }
    return ids;
}

namespace {

void append_codepoint_utf8(uint32_t cp, std::string& out) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

uint32_t win125x_cp(unsigned char b, bool tr_map) {
    if (b < 0x80) return b;
    switch (b) {
        case 0x80: return 0x20AC;
        case 0x85: return 0x2026;
        case 0x91: return 0x2018;
        case 0x92: return 0x2019;
        case 0x93: return 0x201C;
        case 0x94: return 0x201D;
        case 0x96: return 0x2013;
        case 0x97: return 0x2014;
        default: break;
    }
    if (tr_map) {
        switch (b) {
            case 0xD0: return 0x011E;
            case 0xDD: return 0x0130;
            case 0xDE: return 0x015E;
            case 0xF0: return 0x011F;
            case 0xFD: return 0x0131;
            case 0xFE: return 0x015F;
            default: break;
        }
    }
    return static_cast<uint32_t>(b);
}

int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int parse_month_abbrev(const std::string& m) {
    static constexpr const char* kMonths[12] = {
        "jan", "feb", "mar", "apr", "may", "jun",
        "jul", "aug", "sep", "oct", "nov", "dec"
    };
    std::string ml = to_lower_copy(m);
    for (int i = 0; i < 12; ++i) {
        if (ml == kMonths[i]) return i;
    }
    return -1;
}

int64_t parse_imap_internaldate(const std::string& meta) {
    std::string low = to_lower_copy(meta);
    size_t pos = low.find("internaldate \"");
    if (pos == std::string::npos) return 0;
    size_t q1 = pos + 14;
    size_t q2 = meta.find('"', q1);
    if (q2 == std::string::npos || q2 <= q1) return 0;
    std::string dts = meta.substr(q1, q2 - q1);

    int day = 0, year = 0, hh = 0, mm = 0, ss = 0, tzh = 0, tzm = 0;
    char mon_buf[8] {};
    char sign_ch = '+';
    if (std::sscanf(dts.c_str(), "%d-%3s-%d %d:%d:%d %c%2d%2d",
                    &day, mon_buf, &year, &hh, &mm, &ss, &sign_ch, &tzh, &tzm) < 6) {
        return 0;
    }
    int mon = parse_month_abbrev(mon_buf);
    if (mon < 0 || year < 1970) return 0;

    std::tm tmv {};
    tmv.tm_year = year - 1900;
    tmv.tm_mon = mon;
    tmv.tm_mday = day;
    tmv.tm_hour = hh;
    tmv.tm_min = mm;
    tmv.tm_sec = ss;
#ifdef _WIN32
    time_t utc = _mkgmtime(&tmv);
#else
    time_t utc = timegm(&tmv);
#endif
    if (utc == static_cast<time_t>(-1)) return 0;
    int tz_sec = (tzh * 3600 + tzm * 60) * ((sign_ch == '-') ? -1 : 1);
    return static_cast<int64_t>(utc) - static_cast<int64_t>(tz_sec);
}

std::string trim_spaces_and_quotes(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '"')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '"')) --b;
    return s.substr(a, b - a);
}

} // namespace

int parse_imap_exists_count(const std::string& response) {
    std::istringstream iss(response);
    std::string line;
    int exists = 0;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string low = to_lower_copy(line);
        if (low.rfind("* ", 0) == 0) {
            size_t pos = low.find(" exists");
            if (pos != std::string::npos && (pos + 7 == low.size() || low[pos + 7] == ' ')) {
                std::string num_s = sanitize_single_line(low.substr(2, pos - 2), true);
                if (!num_s.empty() && std::isdigit(static_cast<unsigned char>(num_s[0]))) {
                    exists = std::max(0, std::atoi(num_s.c_str()));
                }
            }
        }
    }
    return exists;
}

std::string decode_rfc2047_header(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    size_t i = 0;
    while (i < raw.size()) {
        if (i + 1 < raw.size() && raw[i] == '=' && raw[i + 1] == '?') {
            size_t q1 = raw.find('?', i + 2);
            if (q1 != std::string::npos && q1 + 2 < raw.size() && raw[q1 + 2] == '?') {
                char enc = static_cast<char>(std::toupper(static_cast<unsigned char>(raw[q1 + 1])));
                size_t end = raw.find("?=", q1 + 3);
                if ((enc == 'B' || enc == 'Q') && end != std::string::npos) {
                    std::string charset = to_lower_copy(raw.substr(i + 2, q1 - (i + 2)));
                    size_t star = charset.find('*');
                    if (star != std::string::npos) charset.resize(star);

                    std::string payload = raw.substr(q1 + 3, end - (q1 + 3));
                    std::vector<uint8_t> bytes;
                    if (enc == 'B') {
                        base64_decode(payload, bytes);
                    } else {
                        bytes.reserve(payload.size());
                        for (size_t k = 0; k < payload.size(); ++k) {
                            if (payload[k] == '_') {
                                bytes.push_back(' ');
                            } else if (payload[k] == '=' && k + 2 < payload.size()) {
                                int h1 = hex_nibble(payload[k + 1]);
                                int h2 = hex_nibble(payload[k + 2]);
                                if (h1 >= 0 && h2 >= 0) {
                                    bytes.push_back(static_cast<uint8_t>((h1 << 4) | h2));
                                    k += 2;
                                } else {
                                    bytes.push_back('=');
                                }
                            } else {
                                bytes.push_back(static_cast<uint8_t>(payload[k]));
                            }
                        }
                    }

                    bool is_tr = (charset == "iso-8859-9" || charset == "windows-1254" || charset == "latin5");
                    bool is_l1 = (charset == "iso-8859-1" || charset == "windows-1252" || charset == "latin1");
                    if (is_tr || is_l1) {
                        for (uint8_t b : bytes) {
                            append_codepoint_utf8(win125x_cp(b, is_tr), out);
                        }
                    } else {
                        out.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                    }

                    i = end + 2;
                    size_t ws = i;
                    while (ws < raw.size() && (raw[ws] == ' ' || raw[ws] == '\t' || raw[ws] == '\r' || raw[ws] == '\n')) {
                        ++ws;
                    }
                    if (ws + 1 < raw.size() && raw[ws] == '=' && raw[ws + 1] == '?') {
                        i = ws;
                    }
                    continue;
                }
            }
        }
        out.push_back(raw[i++]);
    }
    return sanitize_single_line(out, false);
}

std::vector<MailMessage> parse_imap_fetch_messages(const std::string& fetch_resp, size_t max_count) {
    struct Block {
        int seq = 0;
        std::string meta;
        std::string hdr_from;
        std::string hdr_subj;
        std::string hdr_mid;
    };
    std::vector<Block> blocks;
    std::istringstream iss(fetch_resp);
    std::string line;
    int active_hdr = 0; // 0=none, 1=From, 2=Subject, 3=Message-ID
    bool in_headers = false;

    auto is_fetch_start = [](const std::string& l, int& out_seq) -> bool {
        if (l.size() < 10 || l[0] != '*' || l[1] != ' ') return false;
        size_t i = 2;
        if (i >= l.size() || !std::isdigit(static_cast<unsigned char>(l[i]))) return false;
        while (i < l.size() && std::isdigit(static_cast<unsigned char>(l[i]))) ++i;
        std::string rest = to_lower_copy(l.substr(i));
        if (rest.rfind(" fetch (", 0) != 0) return false;
        out_seq = std::atoi(l.c_str() + 2);
        return true;
    };

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        int seq = 0;
        if (is_fetch_start(line, seq)) {
            Block b;
            b.seq = seq;
            b.meta = line;
            blocks.push_back(std::move(b));
            active_hdr = 0;
            in_headers = true;
            continue;
        }
        if (blocks.empty() || !in_headers) continue;
        std::string low = to_lower_copy(line);
        if (line == ")") {
            in_headers = false;
            active_hdr = 0;
            continue;
        }
        if (active_hdr == 0 && !line.empty() && line.back() == ')') {
            std::string trimmed_low = sanitize_single_line(low, false);
            bool looks_meta = (line[0] == ' ' || line[0] == '\t') ||
                              low.find("flags (") != std::string::npos ||
                              low.find("x-gm-thrid ") != std::string::npos ||
                              low.find("internaldate ") != std::string::npos ||
                              low.find("uid ") != std::string::npos;
            size_t col = trimmed_low.find(':');
            size_t sp = trimmed_low.find(' ');
            bool hdr_prefix = (col != std::string::npos && (sp == std::string::npos || col < sp));
            if (looks_meta && !hdr_prefix) {
                blocks.back().meta += " " + line;
                in_headers = false;
                active_hdr = 0;
                continue;
            }
        }
        if (low.rfind("a", 0) == 0 && (low.find(" ok ") != std::string::npos ||
                                        low.find(" no ") != std::string::npos ||
                                        low.find(" bad ") != std::string::npos)) {
            in_headers = false;
            active_hdr = 0;
            continue;
        }
        Block& cur = blocks.back();
        if (!line.empty() && (line[0] == ' ' || line[0] == '\t')) {
            std::string cont = sanitize_single_line(line, false);
            if (!cont.empty()) {
                if (active_hdr == 1) cur.hdr_from += (cur.hdr_from.empty() ? "" : " ") + cont;
                else if (active_hdr == 2) cur.hdr_subj += (cur.hdr_subj.empty() ? "" : " ") + cont;
                else if (active_hdr == 3) cur.hdr_mid += cont;
            }
            continue;
        }
        if (line.empty()) {
            active_hdr = 0;
            continue;
        }
        if (low.rfind("from:", 0) == 0) {
            cur.hdr_from = sanitize_single_line(line.substr(5), false);
            active_hdr = 1;
        } else if (low.rfind("subject:", 0) == 0) {
            cur.hdr_subj = sanitize_single_line(line.substr(8), false);
            active_hdr = 2;
        } else if (low.rfind("message-id:", 0) == 0) {
            cur.hdr_mid = sanitize_single_line(line.substr(11), true);
            active_hdr = 3;
        } else {
            active_hdr = 0;
        }
    }

    std::vector<MailMessage> out;
    out.reserve(blocks.size());
    for (const auto& b : blocks) {
        MailMessage m;
        std::string mlow = to_lower_copy(b.meta);
        size_t tp = mlow.find("x-gm-thrid ");
        if (tp != std::string::npos) {
            const char* p = b.meta.c_str() + tp + 11;
            while (*p == ' ') ++p;
            unsigned long long thr = std::strtoull(p, nullptr, 10);
            if (thr > 0) {
                char hexbuf[24];
                std::snprintf(hexbuf, sizeof(hexbuf), "%llx", thr);
                m.thread_id_hex = hexbuf;
            }
        }
        size_t fp = mlow.find("flags (");
        if (fp != std::string::npos) {
            size_t fc = mlow.find(')', fp + 7);
            if (fc != std::string::npos) {
                std::string fl = mlow.substr(fp + 7, fc - (fp + 7));
                m.unread = (fl.find("\\seen") == std::string::npos);
                m.starred = (fl.find("\\flagged") != std::string::npos);
            }
        }
        m.timestamp_epoch = parse_imap_internaldate(b.meta);
        m.message_id = sanitize_single_line(b.hdr_mid, true);
        m.subject = decode_rfc2047_header(b.hdr_subj);

        std::string raw_from = b.hdr_from;
        size_t lt = raw_from.find('<');
        size_t gt = (lt == std::string::npos) ? std::string::npos : raw_from.find('>', lt);
        std::string raw_name;
        if (lt != std::string::npos && gt != std::string::npos && gt > lt + 1) {
            m.sender_email = sanitize_single_line(raw_from.substr(lt + 1, gt - lt - 1), true);
            raw_name = raw_from.substr(0, lt) + " " + raw_from.substr(gt + 1);
        } else if (raw_from.find('@') != std::string::npos) {
            m.sender_email = sanitize_single_line(raw_from, true);
        } else {
            raw_name = raw_from;
        }
        m.sender_name = trim_spaces_and_quotes(decode_rfc2047_header(raw_name));
        if (m.sender_name.empty() && !m.sender_email.empty()) {
            size_t at = m.sender_email.find('@');
            m.sender_name = (at != std::string::npos && at > 0) ? m.sender_email.substr(0, at) : m.sender_email;
        }
        out.push_back(std::move(m));
    }

    std::reverse(out.begin(), out.end());
    std::stable_sort(out.begin(), out.end(), [](const MailMessage& a, const MailMessage& b) {
        if (a.timestamp_epoch > 0 && b.timestamp_epoch > 0 && a.timestamp_epoch != b.timestamp_epoch) {
            return a.timestamp_epoch > b.timestamp_epoch;
        }
        return false;
    });
    if (max_count > 0 && out.size() > max_count) out.resize(max_count);
    return out;
}

std::string build_gmail_web_url(const std::string& account_email, const std::string& fragment) {
    std::string url = "https://mail.google.com/mail/";
    if (!account_email.empty()) {
        url += "?authuser=" + url_encode(account_email);
    }
    url += fragment;
    return url;
}

std::string build_gmail_message_url(const std::string& account_email, const MailMessage& msg) {
    if (!msg.thread_id_hex.empty()) {
        return build_gmail_web_url(account_email, "#all/" + msg.thread_id_hex);
    }
    if (!msg.message_id.empty()) {
        return build_gmail_web_url(account_email, "#search/rfc822msgid%3A" + url_encode(msg.message_id));
    }
    return build_gmail_web_url(account_email, "#inbox");
}

bool is_safe_http_url(const std::string& url) {
    if (url.empty() || url.size() > 4096) return false;
    for (unsigned char ch : url) {
        if (ch <= 0x20 || ch == 0x7F) return false;
    }
    size_t scheme_len = 0;
    if (url.size() >= 8) {
        std::string p8 = to_lower_copy(url.substr(0, 8));
        if (p8 == "https://") scheme_len = 8;
    }
    if (scheme_len == 0 && url.size() >= 7) {
        std::string p7 = to_lower_copy(url.substr(0, 7));
        if (p7 == "http://") scheme_len = 7;
    }
    if (scheme_len == 0 || url.size() <= scheme_len) return false;
    char host0 = url[scheme_len];
    if (host0 == '/' || host0 == '\\' || host0 == '?' || host0 == '#') return false;
    return true;
}

bool is_safe_open_url(const std::string& url, bool is_macos) {
    if (is_safe_http_url(url)) return true;
    if (is_macos && url == "x-apple.systempreferences:com.apple.preference.security?Privacy_Automation") {
        return true;
    }
    return false;
}

bool is_likely_secret_clip(const std::string& text) {
    if (text.empty()) return false;
    if (text.find("-----BEGIN ") != std::string::npos && text.find("PRIVATE KEY-----") != std::string::npos) {
        return true;
    }
    size_t a = 0;
    while (a < text.size() && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    size_t b = text.size();
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    if (b <= a) return false;
    std::string tok = text.substr(a, b - a);
    bool has_ws = false;
    for (unsigned char ch : tok) {
        if (std::isspace(ch)) { has_ws = true; break; }
    }
    if (!has_ws && tok.size() >= 20) {
        if (tok.rfind("sk-", 0) == 0 ||
            tok.rfind("AIza", 0) == 0 ||
            tok.rfind("ghp_", 0) == 0 ||
            tok.rfind("gho_", 0) == 0 ||
            tok.rfind("ghu_", 0) == 0 ||
            tok.rfind("github_pat_", 0) == 0 ||
            tok.rfind("xoxb-", 0) == 0 ||
            tok.rfind("xoxp-", 0) == 0) {
            return true;
        }
        if (tok.size() == 20 && tok.rfind("AKIA", 0) == 0) {
            bool all_up = true;
            for (size_t i = 4; i < 20; ++i) {
                unsigned char ch = static_cast<unsigned char>(tok[i]);
                if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))) {
                    all_up = false;
                    break;
                }
            }
            if (all_up) return true;
        }
    }
    return false;
}

bool is_newer_version(const std::string& remote_tag, const std::string& current_ver) {
    auto parse_ver = [](const std::string& raw, int out[3]) -> bool {
        out[0] = out[1] = out[2] = 0;
        size_t i = 0;
        while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
        if (i < raw.size() && (raw[i] == 'v' || raw[i] == 'V')) ++i;
        if (i >= raw.size() || !std::isdigit(static_cast<unsigned char>(raw[i]))) return false;
        int part = 0;
        while (i < raw.size() && part < 3) {
            if (!std::isdigit(static_cast<unsigned char>(raw[i]))) break;
            int val = 0;
            while (i < raw.size() && std::isdigit(static_cast<unsigned char>(raw[i]))) {
                val = val * 10 + (raw[i] - '0');
                if (val > 99999) val = 99999;
                ++i;
            }
            out[part++] = val;
            if (i < raw.size() && raw[i] == '.') {
                ++i;
            } else {
                break;
            }
        }
        return part > 0;
    };
    int rv[3], cv[3];
    if (!parse_ver(remote_tag, rv) || !parse_ver(current_ver, cv)) return false;
    for (int k = 0; k < 3; ++k) {
        if (rv[k] != cv[k]) return rv[k] > cv[k];
    }
    return false;
}

bool parse_github_latest_release(const std::string& body, const std::string& current_ver, UpdateInfo& out) {
    out = UpdateInfo{};
    Json j;
    if (!Json::parse(body, j) || !j.is_object()) return false;
    if (j.get("draft").as_bool(false) || j.get("prerelease").as_bool(false)) return false;
    std::string tag = sanitize_single_line(j.get("tag_name").as_string_or(""), false);
    if (tag.empty() || !is_newer_version(tag, current_ver)) return false;

    std::string title = sanitize_single_line(j.get("name").as_string_or(""), false);
    if (title.empty()) title = "Piko Island " + tag;
    std::string url = sanitize_single_line(j.get("html_url").as_string_or(""), true);
    static constexpr const char kRepoReleasesPrefix[] = "https://github.com/PNGus2450/Piko-Island/";
    if (!is_safe_http_url(url) || url.rfind(kRepoReleasesPrefix, 0) != 0) {
        url = "https://github.com/PNGus2450/Piko-Island/releases/latest";
    }
    out.available = true;
    out.version_tag = std::move(tag);
    out.release_title = std::move(title);
    out.release_url = std::move(url);
    return true;
}

bool parse_browser_media_tab(
    const std::string& browser,
    const std::string& title,
    const std::string& url,
    MediaInfo& out) {
    std::string low_url = to_lower_copy(url);
    std::string clean_title = sanitize_single_line(title, false);
    if (clean_title.empty()) return false;

    // Strip leading notification count like "(3) "
    if (clean_title.size() > 3 && clean_title[0] == '(') {
        size_t close = clean_title.find(')');
        if (close != std::string::npos && close > 1 && close < 8) {
            bool all_dig = true;
            for (size_t i = 1; i < close; ++i) {
                if (!std::isdigit(static_cast<unsigned char>(clean_title[i]))) {
                    all_dig = false;
                    break;
                }
            }
            if (all_dig) {
                clean_title = sanitize_single_line(clean_title.substr(close + 1), false);
            }
        }
    }
    // Strip leading play symbol "▶ " or "• "
    if (clean_title.rfind("\xE2\x96\xB6", 0) == 0) {
        clean_title = sanitize_single_line(clean_title.substr(3), false);
    }

    bool is_yt_music = (low_url.find("music.youtube.com") != std::string::npos);
    bool is_yt = !is_yt_music && (low_url.find("youtube.com/watch") != std::string::npos ||
                                  low_url.find("youtube.com/shorts") != std::string::npos ||
                                  low_url.find("youtu.be/") != std::string::npos);
    bool is_spotify_web = (low_url.find("open.spotify.com") != std::string::npos);
    bool is_soundcloud = (low_url.find("soundcloud.com/") != std::string::npos);
    bool is_apple_web = (low_url.find("music.apple.com/") != std::string::npos);

    if (!is_yt_music && !is_yt && !is_spotify_web && !is_soundcloud && !is_apple_web) {
        return false;
    }

    std::string player_label = browser;
    if (is_yt_music) {
        strip_suffix(clean_title, " - YouTube Music");
        player_label = "YouTube Music";
    } else if (is_yt) {
        strip_suffix(clean_title, " - YouTube");
        player_label = "YouTube";
    } else if (is_spotify_web) {
        strip_suffix(clean_title, " - Spotify");
        player_label = "Spotify Web";
    } else if (is_soundcloud) {
        strip_suffix(clean_title, " | Listen online for free on SoundCloud");
        player_label = "SoundCloud";
    } else if (is_apple_web) {
        strip_suffix(clean_title, " - Apple Music");
        player_label = "Apple Music Web";
    }

    std::string song = clean_title;
    std::string artist;
    size_t dash = clean_title.find(" - ");
    size_t bullet = clean_title.find(" \xC2\xB7 ");
    if (is_spotify_web && bullet != std::string::npos) {
        song = clean_title.substr(0, bullet);
        artist = clean_title.substr(bullet + 4);
    } else if (dash != std::string::npos && dash > 0 && dash + 3 < clean_title.size()) {
        artist = clean_title.substr(0, dash);
        song = clean_title.substr(dash + 3);
    }

    out = MediaInfo{};
    out.active = true;
    out.playing = true;
    out.is_browser = true;
    out.player = player_label;
    out.output_device = browser;
    out.source_url = sanitize_single_line(url, false);
    out.title = sanitize_single_line(song, false);
    out.artist = sanitize_single_line(artist, false);
    return !out.title.empty();
}

std::string extract_youtube_video_id(const std::string& url) {
    if (url.empty()) return "";
    size_t pos = std::string::npos;
    size_t qv = url.find("?v=");
    if (qv != std::string::npos) pos = qv + 3;
    if (pos == std::string::npos) {
        size_t av = url.find("&v=");
        if (av != std::string::npos) pos = av + 3;
    }
    if (pos == std::string::npos) {
        size_t yb = url.find("youtu.be/");
        if (yb != std::string::npos) pos = yb + 9;
    }
    if (pos == std::string::npos) {
        size_t sh = url.find("/shorts/");
        if (sh != std::string::npos) pos = sh + 8;
    }
    if (pos == std::string::npos) {
        size_t em = url.find("/embed/");
        if (em != std::string::npos) pos = em + 7;
    }
    if (pos == std::string::npos || pos >= url.size()) return "";
    size_t end = url.find_first_of("&?/#", pos);
    std::string id = (end == std::string::npos) ? url.substr(pos) : url.substr(pos, end - pos);
    if (id.size() < 6 || id.size() > 32) return "";
    return id;
}

std::string map_gmail_error_message(const std::string& raw, Language lang) {
    std::string low = to_lower_copy(raw);
    if (low.empty()) {
        return translate_ui(lang, "Gmail connection failed.", "Gmail bağlantısı başarısız oldu.");
    }
    if (low.find("missing gmail credentials") != std::string::npos) {
        return translate_ui(lang,
                            "Email and 16-char App Password are required.",
                            "E-posta ve 16 haneli Uygulama Şifresi eksik.");
    }
    if (low.find("application-specific") != std::string::npos) {
        return translate_ui(lang,
                            "Use a 16-character Google App Password (not your normal password).",
                            "Normal şifre değil, 16 haneli Google Uygulama Şifresi gerekir.");
    }
    if (low.find("authenticationfailed") != std::string::npos || low.find("invalid credentials") != std::string::npos) {
        return translate_ui(lang,
                            "Invalid email or 16-char App Password. Ensure 2-Step Verification is enabled.",
                            "E-posta veya 16 haneli Uygulama Şifresi hatalı. 2 Adımlı Doğrulama açık olmalı.");
    }
    if (low.find("webloginrequired") != std::string::npos) {
        return translate_ui(lang,
                            "Google requires extra verification; generate a new App Password in Google Account.",
                            "Google ek doğrulama istedi; Google Hesabı > Uygulama Şifreleri bölümünden yeni şifre oluşturun.");
    }
    if (low.find("timed out") != std::string::npos || low.find("timeout") != std::string::npos) {
        return translate_ui(lang, "Connection timed out.", "Bağlantı zaman aşımına uğradı.");
    }
    return one_line_trim(raw, 160);
}

std::string build_gemini_request_body(
    const std::vector<ChatMessage>& history,
    const std::string& prompt,
    const std::string& screenshot_b64,
    const std::string& model) {
    Json contents = Json::array();
    size_t start = history.size() > 12 ? (history.size() - 12) : 0;
    for (size_t i = start; i < history.size(); ++i) {
        if (history[i].text.empty()) continue;
        Json part = Json::object();
        part["text"] = history[i].text;
        Json parts = Json::array();
        parts.push_back(std::move(part));

        Json turn = Json::object();
        turn["role"] = history[i].is_user ? "user" : "model";
        turn["parts"] = std::move(parts);
        contents.push_back(std::move(turn));
    }

    Json cur_parts = Json::array();
    if (!screenshot_b64.empty()) {
        Json inl = Json::object();
        inl["mime_type"] = "image/png";
        inl["data"] = screenshot_b64;
        Json img = Json::object();
        img["inline_data"] = std::move(inl);
        cur_parts.push_back(std::move(img));
    }
    Json txt = Json::object();
    txt["text"] = prompt;
    cur_parts.push_back(std::move(txt));

    Json cur = Json::object();
    cur["role"] = "user";
    cur["parts"] = std::move(cur_parts);
    contents.push_back(std::move(cur));

    Json gen = Json::object();
    gen["maxOutputTokens"] = 2048;
    if (!model.empty()) {
        std::string ml = to_lower_copy(model);
        if (ml.find("flash-lite") != std::string::npos) {
            Json tc = Json::object();
            tc["thinkingLevel"] = "MINIMAL";
            gen["thinkingConfig"] = std::move(tc);
        } else if (ml.rfind("gemini-4", 0) == 0 || ml.rfind("gemini-3", 0) == 0 ||
                   ml.find("flash-latest") != std::string::npos || ml.find("pro-latest") != std::string::npos) {
            Json tc = Json::object();
            tc["thinkingLevel"] = "LOW";
            gen["thinkingConfig"] = std::move(tc);
        }
    }

    Json body = Json::object();
    body["contents"] = std::move(contents);
    body["generationConfig"] = std::move(gen);
    return body.dump();
}

std::string parse_api_error_message(int status, const std::string& body, const std::string& transport_err) {
    if (!body.empty()) {
        Json j;
        if (Json::parse(body, j) && j.is_object()) {
            const Json& err = j.get("error");
            if (err.is_object()) {
                std::string msg = err.get("message").as_string_or("");
                if (!msg.empty()) return one_line_trim(msg, 240);
            }
            std::string top_msg = j.get("message").as_string_or("");
            if (!top_msg.empty()) return one_line_trim(top_msg, 240);
        }
    }
    if (!transport_err.empty()) return one_line_trim(transport_err, 240);
    return "HTTP " + std::to_string(status);
}

bool parse_gemini_response(int status, const std::string& body, std::string& out_text, std::string& out_error) {
    out_text.clear();
    out_error.clear();
    if (status < 200 || status >= 300) {
        out_error = parse_api_error_message(status, body, "");
        return false;
    }
    Json j;
    if (!Json::parse(body, j) || !j.is_object()) {
        out_error = "Invalid Gemini JSON response.";
        return false;
    }
    const Json& cands = j.get("candidates");
    if (cands.is_array() && !cands.as_array().empty()) {
        const Json& first = cands.as_array().front();
        const Json& parts = first.get("content").get("parts");
        if (parts.is_array()) {
            for (const auto& part : parts.as_array()) {
                if (!part.is_object()) continue;
                if (part.get("thought").as_bool(false)) continue;
                std::string t = part.get("text").as_string_or("");
                if (!t.empty()) {
                    if (!out_text.empty()) out_text += "\n";
                    out_text += t;
                }
            }
        }
        if (!out_text.empty()) return true;
        std::string reason = first.get("finishReason").as_string_or("");
        if (!reason.empty()) {
            out_error = "Gemini stopped (" + reason + ").";
            return false;
        }
    }
    std::string block = j.get("promptFeedback").get("blockReason").as_string_or("");
    if (!block.empty()) {
        out_error = "Blocked by Gemini (" + block + ").";
        return false;
    }
    out_error = "Empty Gemini response.";
    return false;
}

std::string url_encode(const std::string& s) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out += "%20";
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0F]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

float top_offset_px_for_mode(int mode) {
    static constexpr float kOffsets[5] = {0.0f, 2.0f, 6.0f, 12.0f, 32.0f};
    return kOffsets[std::max(0, std::min(4, mode))];
}

float top_offset_px_for_settings(const Settings& s) {
    return static_cast<float>(std::max(0, std::min(32, s.top_offset_px)));
}

HotkeyBinding effective_hotkey_binding(const Settings& s, int hotkey_id_1based, bool is_macos) {
    int idx = std::max(0, std::min(kHotkeyCount - 1, hotkey_id_1based - 1));
    if (!s.hotkeys[idx].is_default()) {
        return s.hotkeys[idx];
    }
    if (idx == 5) {
        // Spotlight / Piko Run: Alt+Space on Windows (PowerToys Run), Option+Space on macOS
        return HotkeyBinding{kModAlt, 0x20u};
    }
    static constexpr uint32_t kDefVk[5] = {0x20u, 'T', 'S', 'A', 'I'};
    HotkeyBinding def;
    def.mods = is_macos ? (kModCtrl | kModAlt) : (kModAlt | kModShift);
    def.vk = kDefVk[idx];
    return def;
}

std::string format_hotkey_binding(const HotkeyBinding& hk, int hotkey_id_1based, bool is_macos) {
    HotkeyBinding b = hk;
    if (b.is_default()) {
        Settings tmp;
        b = effective_hotkey_binding(tmp, hotkey_id_1based, is_macos);
    }
    std::string out;
    auto add = [&](const char* part) {
        if (!out.empty()) out.push_back('+');
        out += part;
    };
    if (b.mods & kModCtrl) add("Ctrl");
    if (b.mods & kModAlt) add(is_macos ? "Opt" : "Alt");
    if (b.mods & kModShift) add("Shift");
    if (b.mods & kModSuper) add(is_macos ? "Cmd" : "Win");
    if (b.vk == 0x20u) add("Space");
    else if (b.vk >= 'A' && b.vk <= 'Z') { char ch[2] = {static_cast<char>(b.vk), 0}; add(ch); }
    else if (b.vk >= '0' && b.vk <= '9') { char ch[2] = {static_cast<char>(b.vk), 0}; add(ch); }
    else if (b.vk >= 0x70u && b.vk <= 0x7Bu) {
        std::string fn = "F" + std::to_string(b.vk - 0x70u + 1);
        add(fn.c_str());
    } else if (b.vk == 0x09u) add("Tab");
    else if (b.vk == 0x0Du) add("Enter");
    else if (b.vk == 0xC0u) add("`");
    else if (b.vk != 0) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "Key%u", b.vk);
        add(buf);
    }
    return out;
}

float scale_factor_for_3step(int mode) {
    static constexpr float kScales[3] = {1.0f, 1.5f, 2.0f};
    return kScales[std::max(0, std::min(2, mode))];
}

float scale_factor_for_idle_y(int mode) {
    static constexpr float kScales[3] = {1.0f, 1.15f, 1.25f};
    return kScales[std::max(0, std::min(2, mode))];
}

float scale_factor_for_tab_4step(int mode) {
    static constexpr float kScales[5] = {0.75f, 1.0f, 1.25f, 1.50f, 1.15f};
    return kScales[std::max(0, std::min(4, mode))];
}

void compute_base_expanded_size(const AppState& s, float& out_w, float& out_h) {
    out_w = 740.0f;
    out_h = 286.0f;
    if (s.show_language_onboarding) {
        out_w = 740.0f;
        out_h = 324.0f;
        return;
    }
    if (s.active_tab == ExpandedTab::Settings) {
        out_w = 780.0f;
        out_h = 384.0f;
    } else if (s.active_tab == ExpandedTab::Piko) {
        out_w = 780.0f;
        out_h = 382.0f;
    } else if (s.active_tab == ExpandedTab::Mail) {
        out_w = 780.0f;
        out_h = 368.0f;
    } else if (s.active_tab == ExpandedTab::Apps) {
        int cnt = sanitize_apps_max_count(s.settings.apps_max_count);
        out_w = 740.0f;
        out_h = (cnt == 16) ? 410.0f : ((cnt == 12) ? 346.0f : 286.0f);
    }
}

float compute_expanded_scale(const AppState& s) {
    float bw = 740.0f, bh = 286.0f;
    compute_base_expanded_size(s, bw, bh);
    int ti = std::max(0, std::min(11, static_cast<int>(s.active_tab)));
    float raw_scale = s.show_language_onboarding ? 1.0f : scale_factor_for_tab_4step(s.settings.tab_scale_mode[ti]);
    float sw = (s.screen_w > 320.0f) ? s.screen_w : 2048.0f;
    float sh = (s.screen_h > 240.0f) ? s.screen_h : 1280.0f;
    float max_w = std::max(520.0f, sw - 64.0f);
    float max_h = std::max(260.0f, sh - 96.0f);
    float clamped = std::min(raw_scale, std::min(max_w / std::max(1.0f, bw), max_h / std::max(1.0f, bh)));
    return std::max(0.60f, clamped);
}

bool parse_open_meteo_forecast(
    const std::string& body,
    const std::string& city,
    const std::string& country,
    Language lang,
    WeatherInfo& out) {
    Json wj;
    if (!Json::parse(body, wj) || !wj.is_object() || !wj.get("current").is_object()) {
        return false;
    }
    const Json& cur = wj.get("current");
    out = WeatherInfo{};
    out.loaded = true;
    out.loading = false;
    out.not_found = false;
    out.city = city;
    out.country = country;
    out.current_temp = static_cast<int>(std::lround(cur.get("temperature_2m").as_number(0.0)));
    out.feels_like = static_cast<int>(std::lround(cur.get("apparent_temperature").as_number(out.current_temp)));
    out.humidity = static_cast<int>(std::lround(cur.get("relative_humidity_2m").as_number(0.0)));
    out.wind_kmh = static_cast<int>(std::lround(cur.get("wind_speed_10m").as_number(0.0)));
    out.weather_code = cur.get("weather_code").as_int(0);
    out.summary = std::to_string(out.current_temp) + "° " + weather_code_label(out.weather_code, lang);

    if (wj.get("daily").is_object()) {
        const Json& d = wj.get("daily");
        if (d.get("time").is_array()) {
            const auto& times = d.get("time").as_array();
            const auto* codes = d.get("weather_code").is_array() ? &d.get("weather_code").as_array() : nullptr;
            const auto* tmaxs = d.get("temperature_2m_max").is_array() ? &d.get("temperature_2m_max").as_array() : nullptr;
            const auto* tmins = d.get("temperature_2m_min").is_array() ? &d.get("temperature_2m_min").as_array() : nullptr;
            const auto* precs = d.get("precipitation_probability_max").is_array() ? &d.get("precipitation_probability_max").as_array() : nullptr;

            static constexpr const char* kDaysEn[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
            static constexpr const char* kDaysTr[7] = {"Paz", "Pzt", "Sal", "Çar", "Per", "Cum", "Cmt"};
            size_t n = std::min<size_t>(5, times.size());
            out.daily.reserve(n);
            for (size_t i = 0; i < n; ++i) {
                WeatherDay day;
                day.date_iso = times[i].as_string_or("");
                day.weather_code = (codes && i < codes->size()) ? (*codes)[i].as_int(0) : out.weather_code;
                day.temp_max = (tmaxs && i < tmaxs->size())
                                   ? static_cast<int>(std::lround((*tmaxs)[i].as_number(out.current_temp)))
                                   : out.current_temp;
                day.temp_min = (tmins && i < tmins->size())
                                   ? static_cast<int>(std::lround((*tmins)[i].as_number(out.current_temp)))
                                   : out.current_temp;
                if (precs && i < precs->size() && !(*precs)[i].is_null()) {
                    day.precip_prob = static_cast<int>(std::lround((*precs)[i].as_number(0.0)));
                }
                if (i == 0) {
                    day.day_label_en = "Today";
                    day.day_label_tr = "Bugün";
                } else {
                    int y = 0, m = 0, dd = 0;
                    int wday = -1;
                    if (std::sscanf(day.date_iso.c_str(), "%d-%d-%d", &y, &m, &dd) == 3) {
                        std::tm tm_d {};
                        tm_d.tm_year = y - 1900;
                        tm_d.tm_mon = m - 1;
                        tm_d.tm_mday = dd;
                        tm_d.tm_hour = 12;
                        if (std::mktime(&tm_d) != static_cast<std::time_t>(-1)) {
                            wday = std::max(0, std::min(6, tm_d.tm_wday));
                        }
                    }
                    if (wday >= 0) {
                        day.day_label_en = kDaysEn[wday];
                        day.day_label_tr = kDaysTr[wday];
                    } else {
                        day.day_label_en = day.date_iso;
                        day.day_label_tr = day.date_iso;
                    }
                }
                out.daily.push_back(std::move(day));
            }
        }
    }
    return true;
}

ClipItem classify_clip_text(const std::string& text, int64_t epoch) {
    ClipItem item;
    item.text = text.size() > 4096 ? text.substr(0, 4096) : text;
    item.created_epoch = epoch;

    Color col {};
    if (parse_hex_color(item.text, col)) {
        item.kind = ClipKind::Colour;
        item.swatch_color = col;
        item.text = one_line_trim(item.text, 16);
        return item;
    }

    std::string trimmed = one_line_trim(item.text, 200);
    if (trimmed.rfind("http://", 0) == 0 || trimmed.rfind("https://", 0) == 0) {
        item.kind = ClipKind::Link;
        return item;
    }

    if (trimmed.rfind("$ ", 0) == 0 || trimmed.rfind("npm ", 0) == 0 ||
        trimmed.rfind("git ", 0) == 0 || item.text.find("=>") != std::string::npos ||
        item.text.find("const ") != std::string::npos || item.text.find("def ") != std::string::npos ||
        item.text.find("function ") != std::string::npos || item.text.find('{') != std::string::npos) {
        item.kind = ClipKind::Code;
        return item;
    }

    item.kind = ClipKind::Text;
    return item;
}

void compute_target_geometry(const AppState& s, float& out_w, float& out_h, float& out_r) {
    switch (s.mode) {
        case IslandMode::Hidden:
            out_w = 86.0f;
            out_h = 26.0f;
            out_r = 13.0f;
            break;
        case IslandMode::Tucked:
            out_w = 88.0f;
            out_h = 8.0f;
            out_r = 4.0f;
            break;
        case IslandMode::Idle: {
            const bool notched = (s.has_notch && top_offset_px_for_settings(s.settings) <= 0.5f);
            const bool timer_active = (s.focus.running || s.stopwatch.running);
            const bool split_music = idle_split_music_active(s);
            const bool idle_active = (timer_active || idle_music_active(s));
            const bool hw_active = hw_island_active(s);
            const bool spot_btn = spotlight_btn_active(s);
            const float sx = scale_factor_for_3step(s.settings.idle_scale_x_mode);
            const float sy = scale_factor_for_idle_y(s.settings.idle_scale_y_mode);
            const float base_w = notched ? 196.0f : 86.0f;
            const float base_h = (notched || idle_active) ? 28.0f : 26.0f;
            const float main_w = std::round(base_w * sx) + (idle_active ? kIdleActiveExtraW : 0.0f);
            out_h = std::round(base_h * sy);
            float total_w = main_w;
            if (split_music) total_w += 8.0f + out_h;
            if (hw_active) total_w += 8.0f + compute_hw_pill_width(s);
            if (spot_btn) total_w += 8.0f + out_h;
            out_w = total_w;
            out_r = std::min(main_w, out_h) * 0.5f;
            break;
        }
        case IslandMode::DropTarget:
            out_w = 340.0f;
            out_h = 104.0f;
            out_r = 24.0f;
            break;
        case IslandMode::MailAlert:
        case IslandMode::UpdateAlert:
            out_w = 396.0f;
            out_h = 84.0f;
            out_r = 24.0f;
            break;
        case IslandMode::Spotlight: {
            bool compact_bar = (s.spotlight_query.empty() && s.spotlight_scope == SpotlightScope::All);
            if (compact_bar) {
                out_w = 682.0f; // 440 search pill + 10 gap + 4x52 circles + 3x8 gaps
                out_h = 52.0f;
                out_r = 26.0f;
            } else {
                out_w = 660.0f;
                int visible_rows = std::max(1, std::min(6, static_cast<int>(s.spotlight_results.size())));
                float raw_h = 104.0f + static_cast<float>(visible_rows) * 54.0f + 22.0f;
                float sh = (s.screen_h > 320.0f) ? s.screen_h : 1280.0f;
                out_h = std::min(raw_h, std::max(240.0f, std::round(sh * 0.62f)));
                out_r = 24.0f;
            }
            break;
        }
        case IslandMode::QuickMenu:
            out_w = 248.0f;
            out_h = 268.0f;
            out_r = 20.0f;
            break;
        case IslandMode::Expanded: {
            float bw = 740.0f, bh = 286.0f;
            compute_base_expanded_size(s, bw, bh);
            float sc = compute_expanded_scale(s);
            out_w = std::round(bw * sc);
            out_h = std::round(bh * sc);
            out_r = std::min(30.0f * std::min(sc, 1.35f), out_h * 0.45f);
            break;
        }
    }
}

bool idle_music_active(const AppState& s) {
    return !(s.focus.running || s.stopwatch.running) &&
           s.media.active && s.media.playing && !s.media.title.empty();
}

bool idle_split_music_active(const AppState& s) {
    return (s.focus.running || s.stopwatch.running) &&
           s.media.active && s.media.playing && !s.media.title.empty();
}

bool hw_island_active(const AppState& s) {
    if (!s.settings.hw_show_island) return false;
    return s.settings.hw_show_cpu_usage ||
           s.settings.hw_show_gpu_usage || s.settings.hw_show_gpu_temp;
}

bool spotlight_btn_active(const AppState& s) {
    return s.settings.show_spotlight_button;
}

float compute_hw_pill_width(const AppState& s) {
    bool cu = s.settings.hw_show_cpu_usage;
    bool gu = s.settings.hw_show_gpu_usage;
    bool gt = s.settings.hw_show_gpu_temp;
    bool has_cpu = cu;
    bool has_gpu = gu || gt;
    if (!has_cpu && !has_gpu) return 0.0f;
    auto grp_w = [](bool u, bool t) -> float {
        float w = 27.0f; // "CPU" / "GPU" micro label + spacing
        if (u) w += 34.0f;
        if (t) w += 32.0f;
        if (u && t) w += 6.0f;
        return w;
    };
    float w = 22.0f;
    if (has_cpu) w += grp_w(cu, false);
    if (has_gpu) w += grp_w(gu, gt);
    if (has_cpu && has_gpu) w += 14.0f;
    float sy = scale_factor_for_idle_y(s.settings.idle_scale_y_mode);
    return std::round(w * (0.90f + 0.10f * sy));
}

void compute_max_expanded_envelope(const AppState& s, float& out_w, float& out_h) {
    float max_w = 740.0f;
    float max_h = 324.0f;
    AppState probe = s;
    probe.mode = IslandMode::Expanded;
    probe.show_language_onboarding = false;
    for (int t = 0; t < 12; ++t) {
        probe.active_tab = static_cast<ExpandedTab>(t);
        float bw = 740.0f, bh = 286.0f;
        compute_base_expanded_size(probe, bw, bh);
        float sc = compute_expanded_scale(probe);
        max_w = std::max(max_w, std::round(bw * sc));
        max_h = std::max(max_h, std::round(bh * sc));
    }
    if (s.show_language_onboarding) {
        probe.show_language_onboarding = true;
        float bw = 740.0f, bh = 324.0f;
        compute_base_expanded_size(probe, bw, bh);
        float sc = compute_expanded_scale(probe);
        max_w = std::max(max_w, std::round(bw * sc));
        max_h = std::max(max_h, std::round(bh * sc));
    }
    out_w = std::ceil(max_w * 0.5f) * 2.0f;
    out_h = std::ceil(max_h * 0.5f) * 2.0f;
}

AppController::AppController(Platform* platform) : platform_(platform) {
    // 120fps ProMotion-grade liquid spring tuning (critically damped, zero overshoot/jitter)
    state_.width_spring.stiffness = 340.0f;
    state_.width_spring.damping = 36.0f;
    state_.height_spring.stiffness = 340.0f;
    state_.height_spring.damping = 36.0f;
    state_.radius_spring.stiffness = 340.0f;
    state_.radius_spring.damping = 36.0f;
    state_.hover_spring.stiffness = 260.0f;
    state_.hover_spring.damping = 26.0f;
    state_.glow_spring.stiffness = 220.0f;
    state_.glow_spring.damping = 24.0f;
    state_.eye_x_spring.stiffness = 260.0f;
    state_.eye_x_spring.damping = 26.0f;
    state_.eye_y_spring.stiffness = 260.0f;
    state_.eye_y_spring.damping = 26.0f;
    state_.music_thumb_spring.stiffness = 440.0f;
    state_.music_thumb_spring.damping = 38.0f;
    state_.volume_spring.stiffness = 440.0f;
    state_.volume_spring.damping = 38.0f;
    state_.top_offset_spring.stiffness = 440.0f;
    state_.top_offset_spring.damping = 38.0f;
    state_.dock_pill_x_spring.stiffness = 520.0f;
    state_.dock_pill_x_spring.damping = 42.0f;
    state_.dock_pill_w_spring.stiffness = 520.0f;
    state_.dock_pill_w_spring.damping = 42.0f;
    state_.settings_pill_y_spring.stiffness = 520.0f;
    state_.settings_pill_y_spring.damping = 42.0f;
}

AppController::~AppController() {
    if (alive_) alive_->store(false);
}

void AppController::init() {
    std::string cfg_dir = platform_ ? platform_->config_dir() : default_config_dir();
    bool has_notch = platform_ ? platform_->has_notch() : false;
    bool is_macos = platform_ ? platform_->is_macos() : true;

    std::string raw_cfg;
    Json cfg_j;
    bool had_cfg = read_text_file(path_join(cfg_dir, "config.json"), raw_cfg) &&
                   Json::parse(raw_cfg, cfg_j) && cfg_j.is_object();
    Settings loaded = load_settings(cfg_dir);
    if (had_cfg && cfg_j.get("ai_model").as_string_or("") != loaded.ai_model) {
        save_settings(cfg_dir, loaded);
    }
    std::vector<CalendarEvent> events = load_events(cfg_dir);
    std::vector<AppEntry> loaded_apps = load_apps(cfg_dir);
    sort_apps_vector(loaded_apps);
    std::vector<ChatSession> loaded_chats;
    int loaded_chat_active = 0;
    load_chats(cfg_dir, loaded_chats, loaded_chat_active);
    uint64_t clip_seq = platform_ ? platform_->clipboard_change_count() : 0;

    AppState snap;
    bool start_weather = false;
    bool start_gmail = false;
    bool save_ax_prompt_flag = false;
    bool prompt_macos_ax = false;
    bool online_now = platform_ ? platform_->is_online() : true;
    float sw = 2048.0f, sh = 1280.0f;
    if (platform_) platform_->get_screen_size(sw, sh);
    float init_vol = 0.5f;
    bool init_muted = false;
    bool init_vol_ok = platform_ ? platform_->get_system_volume(init_vol, init_muted) : false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.settings = loaded;
        state_.events = std::move(events);
        state_.apps = std::move(loaded_apps);
        state_.chat_sessions = std::move(loaded_chats);
        state_.active_chat_index = loaded_chat_active;
        ensure_chat_session_locked();
        uint64_t max_cid = 1;
        for (const auto& cs : state_.chat_sessions) {
            if (cs.id > max_cid) max_cid = cs.id;
        }
        next_chat_id_ = max_cid + 1;
        load_active_chat_from_session_locked();
        state_.has_notch = has_notch;
        state_.is_macos = is_macos;
        state_.is_online = online_now;
        state_.screen_w = sw;
        state_.screen_h = sh;
        state_.mode = loaded.language_chosen ? IslandMode::Idle : IslandMode::Expanded;
        state_.show_language_onboarding = !loaded.language_chosen;
        state_.opened_by_keyboard = !loaded.language_chosen;
        state_.was_compact_transition = false;
        state_.tab_switch_fade = 1.0f;
        state_.active_tab = ExpandedTab::Home;
        state_.mail.configured = (!loaded.gmail_email.empty() && !loaded.gmail_app_password.empty());
        state_.mail.account_email = loaded.gmail_email;
        last_weather_city_fetched_ = sanitize_single_line(loaded.weather_city, false);
        last_clip_seq_ = clip_seq;

        update_clock_locked();
        state_.selected_day = state_.current_day;
        update_focus_done_at_locked();
        refresh_hotkey_status_locked();

        float w = 0, h = 0, r = 0;
        compute_target_geometry(state_, w, h, r);
        AppState exp_s = state_;
        exp_s.mode = IslandMode::Expanded;
        float ew0 = 700.0f, eh0 = 252.0f, er0 = 30.0f;
        compute_target_geometry(exp_s, ew0, eh0, er0);
        last_expanded_w_ = ew0;
        last_expanded_h_ = eh0;
        env_w_ = w;
        env_h_ = h;
        active_shadow_pad_ = (state_.mode == IslandMode::Expanded) ? kShadowPad : kCompactShadowPad;
        was_geom_settled_ = true;
        state_.width_spring.snap(w);
        state_.height_spring.snap(h);
        state_.radius_spring.snap(r);
        state_.hover_spring.snap(0.0f);
        state_.glow_spring.snap(0.0f);
        state_.eye_x_spring.snap(0.0f);
        state_.eye_y_spring.snap(0.0f);
        state_.music_thumb_spring.snap(0.0f);
        state_.system_volume = init_vol_ok ? std::max(0.0f, std::min(1.0f, init_vol)) : 0.5f;
        state_.system_muted = init_vol_ok ? init_muted : false;
        state_.system_volume_valid = init_vol_ok;
        state_.volume_spring.snap(state_.system_muted ? 0.0f : state_.system_volume);
        state_.top_offset_spring.snap(static_cast<float>(std::max(0, std::min(32, loaded.top_offset_px))));
        state_.dock_pill_initialized = false;
        state_.settings_pill_y_spring.snap(static_cast<float>(state_.settings_tab));
        state_.spotlight_bubble_spring.stiffness = 380.0f;
        state_.spotlight_bubble_spring.damping = 27.0f;
        state_.spotlight_bubble_spring.snap(1.0f);
        for (int i = 0; i < 4; ++i) {
            state_.spotlight_circle_springs[i].stiffness = 420.0f;
            state_.spotlight_circle_springs[i].damping = 26.5f;
            state_.spotlight_circle_springs[i].snap(1.0f);
        }
        state_.top_bubble_spring.stiffness = 360.0f;
        state_.top_bubble_spring.damping = 25.5f;
        state_.top_bubble_spring.snap(1.0f);
        if (is_macos && platform_ && !state_.settings.macos_accessibility_prompted) {
            state_.settings.macos_accessibility_prompted = true;
            save_ax_prompt_flag = true;
            if (!platform_->media_control_trusted()) {
                prompt_macos_ax = true;
            }
        }
        snap = state_;
        start_weather = snap.is_online && snap.settings.weather_enabled;
        start_gmail = snap.is_online && snap.mail.configured;
    }

    if (save_ax_prompt_flag && platform_) {
        save_settings(cfg_dir, snap.settings);
    }
    if (prompt_macos_ax && platform_) {
        platform_->request_media_control_permission();
    }

    if (platform_) {
        platform_->update_hotkeys(snap.settings.hotkeys);
        if (!had_cfg && snap.settings.launch_at_login) {
            platform_->set_launch_at_login(true);
        }
        std::lock_guard<std::mutex> lock(mu_);
        refresh_hotkey_status_locked();
    }
    sync_window_bounds(snap);
    refresh_apps();
    refresh_media(false);
    refresh_spotlight_index(true);
    if (start_weather) {
        start_weather_fetch(snap.settings.weather_city);
    }
    if (start_gmail) {
        refresh_gmail();
        sync_gmail_idle_watcher();
    }
    if (platform_ && snap.settings.hw_show_island) {
        HardwareStats hw;
        if (platform_->poll_hwinfo_stats(hw)) {
            std::lock_guard<std::mutex> lock(mu_);
            state_.hw = std::move(hw);
        }
        platform_->request_redraw();
    }
}

void AppController::shutdown() {
    if (alive_) alive_->store(false);
    if (platform_) platform_->stop_gmail_idle_watcher();
    file_share_.stop();
    flush_settings_if_dirty();
    std::vector<ChatSession> chats_copy;
    int chat_active = 0;
    {
        std::lock_guard<std::mutex> lock(mu_);
        shutting_down_ = true;
        sync_active_chat_to_session_locked();
        chats_copy = state_.chat_sessions;
        chat_active = state_.active_chat_index;
    }
    if (platform_) {
        save_chats(platform_->config_dir(), chats_copy, chat_active);
    }
}

void AppController::flush_settings_if_dirty() {
    if (!platform_) return;
    Settings copy;
    bool dirty = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (settings_dirty_) {
            settings_dirty_ = false;
            copy = state_.settings;
            dirty = true;
        }
    }
    if (dirty) {
        save_settings(platform_->config_dir(), copy);
    }
}

void AppController::refresh_hotkey_status_locked() {
    if (!platform_) return;
    for (int i = 1; i <= kHotkeyCount; ++i) {
        state_.hotkey_bound[i] = platform_->hotkey_bound(static_cast<HotkeyId>(i));
    }
}

void AppController::update_clock_locked() {
    auto now_tp = std::chrono::system_clock::now();
    auto ms_epoch = std::chrono::duration_cast<std::chrono::milliseconds>(now_tp.time_since_epoch()).count();
    int ms_frac = static_cast<int>(ms_epoch % 1000);
    if (ms_frac < 0) ms_frac += 1000;
    std::time_t now = static_cast<std::time_t>(ms_epoch / 1000);
    std::tm tm_now {};
#ifdef _WIN32
    localtime_s(&tm_now, &now);
#else
    localtime_r(&now, &tm_now);
#endif
    char tbuf[16];
    std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
    state_.clock_text = tbuf;
    state_.current_day = tm_now.tm_mday;
    state_.current_month = tm_now.tm_mon + 1;
    state_.current_year = tm_now.tm_year + 1900;
    state_.current_minute_of_day = tm_now.tm_hour * 60 + tm_now.tm_min;
    state_.current_second = tm_now.tm_sec;
    state_.current_second_smooth = static_cast<double>(tm_now.tm_sec) + static_cast<double>(ms_frac) / 1000.0;

    int wday = std::max(0, std::min(6, tm_now.tm_wday));
    int mon = std::max(0, std::min(11, tm_now.tm_mon));
    state_.date_text = format_date_short(state_.settings.language, wday, tm_now.tm_mday, mon);
}

void AppController::update_focus_done_at_locked() {
    std::time_t done_t = std::time(nullptr) + state_.focus.remaining_sec;
    std::tm tm_done {};
#ifdef _WIN32
    localtime_s(&tm_done, &done_t);
#else
    localtime_r(&done_t, &tm_done);
#endif
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", tm_done.tm_hour, tm_done.tm_min);
    state_.focus.done_at_text = buf;
}

void AppController::recalc_targets_locked() {
    float w = 0, h = 0, r = 0;
    compute_target_geometry(state_, w, h, r);
    if (state_.mode == IslandMode::Expanded) {
        last_expanded_w_ = w;
        last_expanded_h_ = h;
    }
    state_.width_spring.target = w;
    state_.height_spring.target = h;
    state_.radius_spring.target = r;
}

void AppController::stop_tray_qr_server_locked() {
    file_share_.stop();
    state_.tray.qr_active = false;
    state_.tray.qr_url.clear();
    state_.tray.qr_size = 0;
    state_.tray.qr_modules.clear();
    state_.tray.qr_downloads = 0;
}

bool AppController::start_tray_qr_server_locked() {
    if (!state_.tray.has_file || state_.tray.file_path.empty()) return false;
    state_.tray.qr_error.clear();
    std::string url, err;
    auto alive = alive_;
    bool ok = file_share_.start(
        state_.tray.file_path,
        [this, alive]() {
            if (!alive->load()) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.tray.qr_downloads = file_share_.download_count();
            }
            if (platform_) platform_->wake_ui();
        },
        url,
        err);
    if (!ok) {
        state_.tray.qr_active = false;
        state_.tray.qr_error = err;
        return false;
    }
    QrMatrix qr = encode_qr_text(url);
    state_.tray.qr_active = true;
    state_.tray.qr_url = url;
    state_.tray.qr_downloads = 0;
    if (qr.valid()) {
        state_.tray.qr_size = qr.size;
        state_.tray.qr_modules = std::move(qr.modules);
    } else {
        state_.tray.qr_size = 0;
        state_.tray.qr_modules.clear();
        state_.tray.qr_error = "URL too long for QR code.";
    }
    return true;
}

void AppController::load_tray_file_locked(const std::string& path) {
    stop_tray_qr_server_locked();
    state_.tray.has_file = true;
    state_.tray.file_path = path;
    state_.tray.file_name = path_basename(path);
    state_.tray.ext = file_ext_upper(path);
    std::error_code ec;
#ifdef _WIN32
    uint64_t fsz = fs::file_size(fs::u8path(path), ec);
#else
    uint64_t fsz = fs::file_size(path, ec);
#endif
    state_.tray.size_bytes = ec ? 0 : fsz;
    state_.tray.qr_error.clear();
    state_.tray.qr_uploading = false;
    state_.tray.qr_internet_url.clear();
    state_.tray.email_sending = false;
    state_.tray.email_sent_ok = false;
    state_.tray.email_status.clear();
    if (state_.tray.email_to.empty() && !state_.settings.gmail_email.empty()) {
        state_.tray.email_to = state_.settings.gmail_email;
    }
}

void AppController::sync_window_bounds(const AppState& snap) {
    if (!platform_) return;
    float top_off = 0.0f;
    if (snap.mode == IslandMode::Tucked) {
        top_off = 0.0f;
    } else if (snap.mode == IslandMode::Spotlight) {
        float sh = (snap.screen_h > 320.0f) ? snap.screen_h : 1280.0f;
        top_off = std::max(60.0f, std::round(sh * 0.21f));
    } else {
        top_off = top_offset_px_for_settings(snap.settings);
    }
    bool settled = snap.width_spring.settled() && snap.height_spring.settled();
    bool compact_settled = settled && (snap.mode == IslandMode::Idle || snap.mode == IslandMode::Tucked);
    float pad = compact_settled ? kCompactShadowPad : kShadowPad;
    float want_w = std::max(snap.width_spring.value, snap.width_spring.target);
    float want_h = std::max(snap.height_spring.value, snap.height_spring.target);
    float max_exp_w = 0.0f;
    float max_exp_h = 0.0f;
    if (snap.mode == IslandMode::Expanded) {
        compute_max_expanded_envelope(snap, max_exp_w, max_exp_h);
    }
    float ew = 0.0f;
    float eh = 0.0f;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (snap.mode == IslandMode::Expanded) {
            env_w_ = std::max(max_exp_w, std::ceil(want_w * 0.5f) * 2.0f);
            env_h_ = std::max(max_exp_h, std::ceil(want_h * 0.5f) * 2.0f);
        } else if (snap.mode == IslandMode::Spotlight) {
            env_w_ = std::max(684.0f, std::ceil(want_w * 0.5f) * 2.0f);
            env_h_ = std::max(456.0f, std::ceil(want_h * 0.5f) * 2.0f);
        } else if (!settled) {
            env_w_ = std::max(env_w_, want_w);
            env_h_ = std::max(env_h_, want_h);
        } else {
            env_w_ = snap.width_spring.target;
            env_h_ = snap.height_spring.target;
        }
        ew = env_w_;
        eh = env_h_;
        active_shadow_pad_ = pad;
        last_view_w_ = ew + pad * 2.0f;
        last_view_h_ = eh + pad * 1.5f;
    }
    platform_->update_window_bounds(
        ew, eh,
        snap.width_spring.value, snap.height_spring.value,
        top_off, pad, snap.mode == IslandMode::Hidden);
}

void AppController::trigger_banner_locked(const std::string& msg, double ttl) {
    state_.status_banner = msg;
    state_.banner_ttl = ttl;
}

void AppController::set_mode_locked(IslandMode m) {
    IslandMode prev = state_.mode;
    state_.mode = m;
    state_.hover_expand_delay = 0.0;
    state_.hover_collapse_delay = 0.0;
    if (m != prev) {
        hit_regions_.clear();
        state_.hovered_action = HitAction::None;
        state_.hovered_param = 0;
        state_.dragging_music_slider = false;
        state_.dragging_volume_slider = false;
        state_.dragging_top_offset_slider = false;
        state_.dragging_dock_tab = false;
        state_.drag_dock_slot = -1;
        state_.lang_dropdown_open = false;
        state_.open_size_dropdown = -1;
        if (m != IslandMode::Expanded) {
            state_.dock_reorder_mode = false;
            state_.recording_hotkey_id = 0;
            state_.confirm_hotkey_open = false;
        }
    }
    if (m == IslandMode::Expanded) {
        if (prev == IslandMode::Expanded) {
            state_.was_compact_transition = false;
            state_.tab_switch_fade = 0.0f;
        } else {
            state_.was_compact_transition = true;
            state_.tab_switch_fade = 1.0f;
        }
    } else {
        state_.opened_by_keyboard = false;
        state_.focused_text_field = 0;
        state_.text_input_explicit = false;
        state_.text_select_all = false;
    }
    recalc_targets_locked();
}

void AppController::reset_caret_locked() {
    state_.caret_blink_sec = 0.0;
    state_.caret_visible = true;
}

void AppController::ensure_chat_session_locked() {
    if (state_.chat_sessions.empty()) {
        ChatSession cs;
        cs.id = next_chat_id_++;
        state_.chat_sessions.push_back(std::move(cs));
        state_.active_chat_index = 0;
        return;
    }
    if (state_.active_chat_index < 0) state_.active_chat_index = 0;
    if (state_.active_chat_index >= static_cast<int>(state_.chat_sessions.size())) {
        state_.active_chat_index = static_cast<int>(state_.chat_sessions.size()) - 1;
    }
}

void AppController::sync_active_chat_to_session_locked() {
    ensure_chat_session_locked();
    ChatSession& cs = state_.chat_sessions[state_.active_chat_index];
    cs.messages = state_.chat.messages;
    cs.input = state_.chat.input;
    cs.error = state_.chat.error;
    cs.active_model_label = state_.chat.active_model_label;
    cs.scroll_y = state_.chat.scroll_y;
    cs.max_scroll_y = state_.chat.max_scroll_y;
    cs.auto_scroll_bottom = state_.chat.auto_scroll_bottom;
    cs.loading = state_.chat.loading;
}

void AppController::load_active_chat_from_session_locked() {
    ensure_chat_session_locked();
    const ChatSession& cs = state_.chat_sessions[state_.active_chat_index];
    state_.chat.messages = cs.messages;
    state_.chat.input = cs.input;
    state_.chat.error = cs.error;
    state_.chat.active_model_label = cs.active_model_label;
    state_.chat.scroll_y = cs.scroll_y;
    state_.chat.visual_scroll_y = cs.scroll_y;
    state_.chat.max_scroll_y = cs.max_scroll_y;
    state_.chat.auto_scroll_bottom = cs.auto_scroll_bottom;
    state_.chat.loading = cs.loading;
}

ChatSession* AppController::find_chat_session_locked(uint64_t id) {
    for (auto& cs : state_.chat_sessions) {
        if (cs.id == id) return &cs;
    }
    return nullptr;
}

void AppController::push_clip_locked(const std::string& text) {
    if (text.empty() || is_likely_secret_clip(text)) return;
    ClipItem item = classify_clip_text(text, now_epoch());
    for (auto it = state_.clips.begin(); it != state_.clips.end(); ++it) {
        if (it->text == item.text) {
            state_.clips.erase(it);
            break;
        }
    }
    state_.clips.insert(state_.clips.begin(), std::move(item));
    if (state_.clips.size() > 12) state_.clips.resize(12);
    state_.clips_scroll = 0;
}

void AppController::merge_discovered_apps_locked(const std::vector<AppEntry>& discovered) {
    std::vector<AppEntry> merged;
    merged.reserve(discovered.size() + state_.apps.size());

    // Keep saved custom/pinned/hidden/launch_count entries
    for (const auto& existing : state_.apps) {
        bool found = false;
        AppEntry updated = existing;
        for (const auto& d : discovered) {
            if (d.path == existing.path) {
                found = true;
                updated.name = d.name;
                updated.use_count = std::max(updated.use_count, d.use_count);
                updated.last_used_epoch = std::max(updated.last_used_epoch, d.last_used_epoch);
                break;
            }
        }
        std::error_code ec;
        if (found || existing.custom || fs::exists(existing.path, ec)) {
            merged.push_back(std::move(updated));
        }
    }

    // Add newly discovered apps not yet in saved list
    for (const auto& d : discovered) {
        bool dup = false;
        for (const auto& m : merged) {
            if (m.path == d.path) {
                dup = true;
                break;
            }
        }
        if (!dup) merged.push_back(d);
    }

    sort_apps_vector(merged);
    if (merged.size() > 36) merged.resize(36);
    state_.apps = std::move(merged);
}

bool AppController::on_tick(double dt) {
    if (dt <= 0.0) return false;
    if (dt > 0.05) dt = 0.05;

    bool keep_anim = false;
    bool need_sync_bounds = false;
    bool need_redraw = false;
    bool need_text_off = false;
    bool need_media_refresh = false;
    AppState snap;

    {
        std::lock_guard<std::mutex> lock(mu_);
        elapsed_sec_ += dt;
        state_.elapsed_anim_sec += dt;

        // Blinking when idle or focused
        bool mascot_vis = mascot_visible_on_state(state_);
        if (state_.mood == MascotMood::Idle || state_.mood == MascotMood::Focused) {
            state_.blink_timer -= dt;
            if (state_.blink_timer <= 0.0) {
                if (!state_.eyes_closed) {
                    state_.eyes_closed = true;
                    state_.blink_timer = 0.11;
                    if (mascot_vis) need_redraw = true;
                } else {
                    state_.eyes_closed = false;
                    state_.blink_timer = 3.1 + static_cast<double>((static_cast<int>(elapsed_sec_ * 19) % 22)) * 0.1;
                    if (mascot_vis) need_redraw = true;
                }
            }
        } else {
            state_.eyes_closed = false;
        }

        if (state_.stopwatch.running) {
            state_.stopwatch.elapsed_sec += dt;
            keep_anim = true;
            need_redraw = true;
        }

        if (state_.mode == IslandMode::Expanded &&
            !state_.show_language_onboarding &&
            state_.active_tab == ExpandedTab::Home &&
            state_.settings.home_look == HomeLook::Orbit) {
            auto now_tp = std::chrono::system_clock::now();
            auto ms_epoch = std::chrono::duration_cast<std::chrono::milliseconds>(now_tp.time_since_epoch()).count();
            int ms_frac = static_cast<int>(ms_epoch % 1000);
            if (ms_frac < 0) ms_frac += 1000;
            std::time_t sec_now = static_cast<std::time_t>(ms_epoch / 1000);
            std::tm tm_now {};
#ifdef _WIN32
            localtime_s(&tm_now, &sec_now);
#else
            localtime_r(&sec_now, &tm_now);
#endif
            state_.current_second = tm_now.tm_sec;
            state_.current_second_smooth = static_cast<double>(tm_now.tm_sec) + static_cast<double>(ms_frac) / 1000.0;
            keep_anim = true;
            need_redraw = true;
        }

        if (media_seek_lock_ttl_ > 0.0) {
            media_seek_lock_ttl_ = std::max(0.0, media_seek_lock_ttl_ - dt);
        }

        if (media_cmd_refresh_ttl_ > 0.0) {
            media_cmd_refresh_ttl_ -= dt;
            if (media_cmd_refresh_ttl_ <= 0.0) {
                media_cmd_refresh_ttl_ = 0.0;
                need_media_refresh = true;
            }
            keep_anim = true;
        }

        if (state_.drop_flash_ttl > 0.0) {
            state_.drop_flash_ttl -= dt;
            if (state_.drop_flash_ttl <= 0.0) {
                state_.drop_flash_ttl = 0.0;
                if (!state_.file_drag_active) {
                    state_.glow_spring.target = 0.0f;
                    need_sync_bounds = true;
                    need_redraw = true;
                }
            }
            keep_anim = true;
        }

        bool spinner_anim = (state_.mode == IslandMode::DropTarget || state_.file_drag_active ||
                             (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Piko && state_.chat.loading));
        if (spinner_anim || state_.ai_testing || state_.mail.loading) {
            state_.spinner_angle += static_cast<float>(dt * 260.0);
            if (state_.spinner_angle >= 360.0f) state_.spinner_angle -= 360.0f;
            keep_anim = true;
            if (spinner_anim) need_redraw = true;
        }

        if (state_.mode == IslandMode::Idle && state_.focus.running && !state_.stopwatch.running) {
            keep_anim = true;
            idle_pulse_acc_ += dt;
            if (idle_pulse_acc_ >= 0.08) {
                idle_pulse_acc_ = 0.0;
                need_redraw = true;
                need_sync_bounds = true;
            }
        } else if (state_.mode == IslandMode::Idle && idle_music_active(state_)) {
            keep_anim = true;
            idle_pulse_acc_ += dt;
            if (idle_pulse_acc_ >= 0.08) {
                idle_pulse_acc_ = 0.0;
                need_sync_bounds = true;
                if (!state_.is_macos) need_redraw = true;
            }
        }

        if (state_.mode == IslandMode::MailAlert) {
            if (state_.mail_alert_ttl > 0.0) {
                if (!state_.hovered) {
                    state_.mail_alert_ttl -= dt;
                }
                if (state_.mail_alert_ttl <= 0.0) {
                    state_.mail_alert_ttl = 0.0;
                    state_.mail_alert_active = false;
                    state_.glow_spring.target = 0.0f;
                    IslandMode back = (state_.pre_mail_alert_mode == IslandMode::Tucked)
                                          ? IslandMode::Tucked
                                          : IslandMode::Idle;
                    set_mode_locked(back);
                    need_sync_bounds = true;
                    need_redraw = true;
                } else {
                    keep_anim = true;
                    idle_pulse_acc_ += dt;
                    if (idle_pulse_acc_ >= 0.05) {
                        idle_pulse_acc_ = 0.0;
                        need_redraw = true;
                    }
                }
            }
        }

        if (state_.mode == IslandMode::UpdateAlert) {
            if (state_.update_alert_ttl > 0.0) {
                if (!state_.hovered) {
                    state_.update_alert_ttl -= dt;
                }
                if (state_.update_alert_ttl <= 0.0) {
                    state_.update_alert_ttl = 0.0;
                    state_.update_alert_active = false;
                    state_.glow_spring.target = 0.0f;
                    IslandMode back = (state_.pre_update_alert_mode == IslandMode::Tucked)
                                          ? IslandMode::Tucked
                                          : IslandMode::Idle;
                    set_mode_locked(back);
                    need_sync_bounds = true;
                    need_redraw = true;
                } else {
                    keep_anim = true;
                    idle_pulse_acc_ += dt;
                    if (idle_pulse_acc_ >= 0.05) {
                        idle_pulse_acc_ = 0.0;
                        need_redraw = true;
                    }
                }
            }
        }

        if (state_.banner_ttl > 0.0) {
            state_.banner_ttl -= dt;
            if (state_.banner_ttl <= 0.0) {
                state_.banner_ttl = 0.0;
                state_.status_banner.clear();
                need_redraw = true;
            }
            keep_anim = true;
        }

        if (state_.wink_ttl > 0.0) {
            state_.wink_ttl -= dt;
            if (state_.wink_ttl <= 0.0) {
                state_.wink_ttl = 0.0;
                if (state_.mood == MascotMood::Wink || state_.mood == MascotMood::InLove ||
                    state_.mood == MascotMood::Laugh || state_.mood == MascotMood::Surprised) {
                    state_.mood = MascotMood::Idle;
                    if (mascot_vis) need_redraw = true;
                }
            }
            keep_anim = true;
        }

        if (state_.dizzy_ttl > 0.0) {
            state_.dizzy_ttl -= dt;
            if (state_.dizzy_ttl <= 0.0) {
                state_.dizzy_ttl = 0.0;
                if (state_.mood == MascotMood::Dizzy) {
                    state_.mood = MascotMood::Idle;
                    if (mascot_vis) need_redraw = true;
                }
            }
            keep_anim = true;
        }

        if (state_.transient_ttl > 0.0) {
            state_.transient_ttl -= dt;
            if (state_.transient_ttl <= 0.0) {
                state_.transient_ttl = 0.0;
                if (!state_.file_drag_active) {
                    state_.mood = MascotMood::Idle;
                    state_.glow_spring.target = 0.0f;
                    need_sync_bounds = true;
                    need_redraw = true;
                }
            }
            keep_anim = true;
        }

        if (state_.hover_reopen_cooldown > 0.0) {
            state_.hover_reopen_cooldown = std::max(0.0, state_.hover_reopen_cooldown - dt);
            if (state_.hover_reopen_cooldown > 0.0) keep_anim = true;
        }

        if (state_.hovered && state_.settings.hover_to_expand && !state_.file_drag_active &&
            state_.hover_reopen_cooldown <= 0.0 &&
            state_.hovered_action != HitAction::OpenHardwareSettings &&
            state_.hovered_action != HitAction::OpenSpotlight &&
            (state_.mode == IslandMode::Idle || state_.mode == IslandMode::Tucked)) {
            state_.hover_expand_delay += dt;
            if (state_.hover_expand_delay >= 0.20) {
                state_.hover_expand_delay = 0.0;
                state_.hover_collapse_delay = 0.0;
                if (state_.mode == IslandMode::Tucked) {
                    set_mode_locked(IslandMode::Idle);
                } else {
                    if (idle_split_music_active(state_)) {
                        state_.active_tab = state_.hovering_split_music ? ExpandedTab::Music : ExpandedTab::Clock;
                    }
                    set_mode_locked(IslandMode::Expanded);
                }
                need_sync_bounds = true;
                need_redraw = true;
            }
            keep_anim = true;
        } else {
            state_.hover_expand_delay = 0.0;
        }

        bool typing_block = (state_.text_input_explicit && state_.focused_text_field != 0) ||
                            !state_.chat.input.empty() ||
                            state_.calendar_adding_event ||
                            state_.dock_reorder_mode ||
                            state_.dragging_music_slider ||
                            state_.dragging_volume_slider ||
                            state_.dragging_top_offset_slider ||
                            state_.lang_dropdown_open ||
                            state_.open_size_dropdown >= 0 ||
                            state_.recording_hotkey_id > 0 ||
                            state_.confirm_hotkey_open;
        if (!state_.hovered && state_.settings.hover_to_expand &&
            state_.mode == IslandMode::Expanded && !state_.opened_by_keyboard && !state_.show_language_onboarding &&
            !state_.file_drag_active && !state_.dragging_mascot && !typing_block) {
            state_.hover_collapse_delay += dt;
            if (state_.hover_collapse_delay >= 0.42) {
                state_.hover_collapse_delay = 0.0;
                set_mode_locked(IslandMode::Idle);
                need_sync_bounds = true;
                need_text_off = true;
                need_redraw = true;
            }
            keep_anim = true;
        } else {
            state_.hover_collapse_delay = 0.0;
        }

        float prev_w = state_.width_spring.value;
        float prev_h = state_.height_spring.value;
        float prev_r = state_.radius_spring.value;
        float prev_gl = state_.glow_spring.value;
        float prev_ex = state_.eye_x_spring.value;
        float prev_ey = state_.eye_y_spring.value;

        float prev_mt = state_.music_thumb_spring.value;
        float prev_vol = state_.volume_spring.value;
        float prev_to = state_.top_offset_spring.value;
        float prev_dx = state_.dock_pill_x_spring.value;
        float prev_dw = state_.dock_pill_w_spring.value;
        float prev_sy = state_.settings_pill_y_spring.value;
        if (!state_.dragging_music_slider) {
            float mf = (state_.media.duration_sec > 1.0)
                           ? std::max(0.0f, std::min(1.0f, static_cast<float>(state_.media.elapsed_sec / state_.media.duration_sec)))
                           : 0.0f;
            state_.music_thumb_spring.target = mf;
        }
        if (!state_.dragging_volume_slider) {
            state_.volume_spring.target = state_.system_muted ? 0.0f : state_.system_volume;
        }
        state_.top_offset_spring.target = static_cast<float>(std::max(0, std::min(32, state_.settings.top_offset_px)));
        state_.settings_pill_y_spring.target = static_cast<float>(state_.settings_tab);

        state_.width_spring.step(static_cast<float>(dt));
        state_.height_spring.step(static_cast<float>(dt));
        state_.radius_spring.step(static_cast<float>(dt));
        state_.hover_spring.step(static_cast<float>(dt), 0.01f, 0.02f);
        state_.glow_spring.step(static_cast<float>(dt), 0.01f, 0.02f);
        state_.eye_x_spring.step(static_cast<float>(dt), 0.015f, 0.04f);
        state_.eye_y_spring.step(static_cast<float>(dt), 0.015f, 0.04f);
        state_.music_thumb_spring.step(static_cast<float>(dt), 0.0005f, 0.001f);
        state_.volume_spring.step(static_cast<float>(dt), 0.0008f, 0.002f);
        state_.top_offset_spring.step(static_cast<float>(dt), 0.05f, 0.1f);
        if (state_.dock_pill_initialized) {
            state_.dock_pill_x_spring.step(static_cast<float>(dt), 0.15f, 0.4f);
            state_.dock_pill_w_spring.step(static_cast<float>(dt), 0.15f, 0.4f);
        }
        state_.settings_pill_y_spring.step(static_cast<float>(dt), 0.004f, 0.01f);

        // Smooth 120fps scroll inertia for Piko Chat & Mail list
        float scroll_lerp = 1.0f - std::exp(-22.0f * static_cast<float>(dt));
        if (std::fabs(state_.chat.visual_scroll_y - state_.chat.scroll_y) > 0.25f) {
            state_.chat.visual_scroll_y += (state_.chat.scroll_y - state_.chat.visual_scroll_y) * scroll_lerp;
            if (std::fabs(state_.chat.visual_scroll_y - state_.chat.scroll_y) <= 0.25f) {
                state_.chat.visual_scroll_y = state_.chat.scroll_y;
            }
            keep_anim = true;
            need_redraw = true;
        }
        if (std::fabs(state_.mail.visual_scroll_y - state_.mail.scroll_y) > 0.25f) {
            state_.mail.visual_scroll_y += (state_.mail.scroll_y - state_.mail.visual_scroll_y) * scroll_lerp;
            if (std::fabs(state_.mail.visual_scroll_y - state_.mail.scroll_y) <= 0.25f) {
                state_.mail.visual_scroll_y = state_.mail.scroll_y;
            }
            keep_anim = true;
            need_redraw = true;
        }
        if (std::fabs(state_.spotlight_visual_scroll_y - state_.spotlight_scroll_y) > 0.25f) {
            state_.spotlight_visual_scroll_y += (state_.spotlight_scroll_y - state_.spotlight_visual_scroll_y) * scroll_lerp;
            if (std::fabs(state_.spotlight_visual_scroll_y - state_.spotlight_scroll_y) <= 0.25f) {
                state_.spotlight_visual_scroll_y = state_.spotlight_scroll_y;
            }
            keep_anim = true;
            need_redraw = true;
        }

        // Liquid bubble transition choreography between Top Island and floating Spotlight
        if (state_.spotlight_phase == SpotlightPhase::TopRetracting) {
            state_.spotlight_phase_t += static_cast<float>(dt);
            keep_anim = true;
            need_sync_bounds = true;
            need_redraw = true;
            if (state_.spotlight_phase_t >= 0.13f) {
                enter_spotlight_mode_locked();
            }
        } else if (state_.spotlight_phase == SpotlightPhase::SpotlightOpen) {
            state_.spotlight_phase_t += static_cast<float>(dt);
            float prev_sb = state_.spotlight_bubble_spring.value;
            state_.spotlight_bubble_spring.step(static_cast<float>(dt), 0.002f, 0.008f);
            bool bub_moving = !state_.spotlight_bubble_spring.settled(0.002f, 0.008f) ||
                              std::fabs(state_.spotlight_bubble_spring.value - prev_sb) > 0.0005f;
            for (int i = 0; i < 4; ++i) {
                float delay = 0.020f + static_cast<float>(i) * 0.024f;
                if (state_.spotlight_phase_t >= delay) {
                    state_.spotlight_circle_springs[i].target = 1.0f;
                } else {
                    bub_moving = true;
                }
                float prev_cs = state_.spotlight_circle_springs[i].value;
                state_.spotlight_circle_springs[i].step(static_cast<float>(dt), 0.002f, 0.008f);
                if (!state_.spotlight_circle_springs[i].settled(0.002f, 0.008f) ||
                    std::fabs(state_.spotlight_circle_springs[i].value - prev_cs) > 0.0005f) {
                    bub_moving = true;
                }
            }
            bool spot_expanded = (!state_.spotlight_query.empty() || state_.spotlight_scope != SpotlightScope::All);
            if (spot_expanded && state_.spotlight_panel_fade < 1.0f) {
                state_.spotlight_panel_fade = std::min(1.0f, state_.spotlight_panel_fade + static_cast<float>(dt) / 0.16f);
                bub_moving = true;
            }
            if (bub_moving) {
                keep_anim = true;
                need_sync_bounds = true;
                need_redraw = true;
            }
        } else if (state_.spotlight_phase == SpotlightPhase::SpotlightClosing) {
            state_.spotlight_phase_t += static_cast<float>(dt);
            keep_anim = true;
            need_sync_bounds = true;
            need_redraw = true;
            if (state_.spotlight_phase_t >= 0.13f) {
                IslandMode back = (state_.pre_spotlight_mode == IslandMode::Tucked)
                                      ? IslandMode::Tucked
                                      : IslandMode::Idle;
                set_mode_locked(back);
                float tw = 86.0f, th = 26.0f, tr = 13.0f;
                compute_target_geometry(state_, tw, th, tr);
                state_.width_spring.snap(tw);
                state_.height_spring.snap(th);
                state_.radius_spring.snap(tr);
                state_.spotlight_phase = SpotlightPhase::TopReemerging;
                state_.spotlight_phase_t = 0.0f;
                state_.top_bubble_spring.stiffness = 360.0f;
                state_.top_bubble_spring.damping = 25.5f;
                state_.top_bubble_spring.snap(0.0f);
                state_.top_bubble_spring.target = 1.0f;
            }
        } else if (state_.spotlight_phase == SpotlightPhase::TopReemerging) {
            state_.spotlight_phase_t += static_cast<float>(dt);
            state_.top_bubble_spring.step(static_cast<float>(dt), 0.002f, 0.008f);
            keep_anim = true;
            need_sync_bounds = true;
            need_redraw = true;
            if (state_.top_bubble_spring.settled(0.002f, 0.008f)) {
                state_.top_bubble_spring.snap(1.0f);
                state_.spotlight_phase = SpotlightPhase::None;
                state_.spotlight_phase_t = 0.0f;
            }
        }

        if (state_.tab_switch_fade < 1.0f) {
            state_.tab_switch_fade = std::min(1.0f, state_.tab_switch_fade + static_cast<float>(dt) / 0.20f);
            need_sync_bounds = true;
            if (!state_.is_macos) need_redraw = true;
            keep_anim = true;
        }
        if (state_.dock_reorder_mode || state_.recording_hotkey_id > 0) {
            keep_anim = true;
            need_redraw = true;
        }
        if (std::fabs(state_.music_thumb_spring.value - prev_mt) > 0.0002f ||
            std::fabs(state_.volume_spring.value - prev_vol) > 0.0004f ||
            std::fabs(state_.top_offset_spring.value - prev_to) > 0.015f ||
            (state_.dock_pill_initialized &&
             (std::fabs(state_.dock_pill_x_spring.value - prev_dx) > 0.08f ||
              std::fabs(state_.dock_pill_w_spring.value - prev_dw) > 0.08f)) ||
            std::fabs(state_.settings_pill_y_spring.value - prev_sy) > 0.002f) {
            keep_anim = true;
            need_redraw = true;
        }
        bool geom_settled = state_.width_spring.settled() && state_.height_spring.settled() && state_.radius_spring.settled();
        if (geom_settled) {
            state_.was_compact_transition = false;
        }
        if (!geom_settled ||
            !state_.hover_spring.settled(0.01f, 0.02f) ||
            !state_.glow_spring.settled(0.01f, 0.02f) ||
            !state_.eye_x_spring.settled(0.015f, 0.04f) ||
            !state_.eye_y_spring.settled(0.015f, 0.04f)) {
            keep_anim = true;
        }
        if (mascot_vis &&
            ((state_.mode != IslandMode::Expanded || geom_settled) &&
             (std::fabs(state_.eye_x_spring.value - prev_ex) > 0.018f ||
              std::fabs(state_.eye_y_spring.value - prev_ey) > 0.018f))) {
            need_redraw = true;
        }
        if (geom_settled && !was_geom_settled_ && mascot_vis) {
            need_redraw = true;
        }
        if (std::fabs(state_.glow_spring.value - prev_gl) > 0.02f &&
            (state_.mode == IslandMode::Idle || state_.mode == IslandMode::DropTarget ||
             state_.mode == IslandMode::MailAlert || state_.mode == IslandMode::UpdateAlert)) {
            need_sync_bounds = true;
        }
        if (geom_settled != was_geom_settled_ || !geom_settled ||
            std::fabs(state_.width_spring.value - prev_w) > 0.1f ||
            std::fabs(state_.height_spring.value - prev_h) > 0.1f ||
            std::fabs(state_.radius_spring.value - prev_r) > 0.1f) {
            need_sync_bounds = true;
        }
        was_geom_settled_ = geom_settled;

        if (state_.mode != IslandMode::Expanded && state_.mode != IslandMode::Spotlight &&
            state_.spotlight_phase != SpotlightPhase::TopRetracting &&
            state_.focused_text_field != 0) {
            state_.focused_text_field = 0;
            state_.text_input_explicit = false;
            state_.text_select_all = false;
            need_text_off = true;
        }
        if (((state_.mode == IslandMode::Expanded &&
              state_.active_tab == ExpandedTab::Piko &&
              state_.focused_text_field == 4) ||
             state_.mode == IslandMode::Spotlight) &&
            !state_.show_language_onboarding) {
            keep_anim = true;
            if (geom_settled) {
                state_.caret_blink_sec += dt;
                if (state_.caret_blink_sec >= 0.53) {
                    state_.caret_blink_sec = std::fmod(state_.caret_blink_sec, 0.53);
                    state_.caret_visible = !state_.caret_visible;
                    need_redraw = true;
                }
            } else {
                state_.caret_blink_sec = 0.0;
                state_.caret_visible = true;
            }
        }
        snap = state_;
    }

    if (need_sync_bounds) sync_window_bounds(snap);
    if (need_text_off && platform_) platform_->set_text_input_active(false);
    if (need_media_refresh) refresh_media(false);
    if (platform_) {
        if (need_redraw) platform_->request_redraw();
        platform_->set_animating(keep_anim);
    }
    return keep_anim;
}

void AppController::on_second_tick() {
    flush_settings_if_dirty();

    bool need_notify = false;
    bool play_timer_chime = false;
    std::string notify_title;
    std::string notify_body;
    bool need_weather = false;
    std::string weather_city;
    bool need_media_poll = false;
    bool need_gmail_poll = false;
    bool need_apps_poll = false;
    bool need_update_check = false;
    bool need_redraw = false;
    bool need_anim = false;
    bool need_sync = false;
    AppState snap;

    bool online_now = platform_ ? platform_->is_online() : true;
    float cur_sw = 2048.0f, cur_sh = 1280.0f;
    if (platform_) platform_->get_screen_size(cur_sw, cur_sh);

    uint64_t clip_seq = platform_ ? platform_->clipboard_change_count() : 0;
    std::string new_clip;
    if (platform_ && clip_seq != 0 && clip_seq != last_clip_seq_) {
        last_clip_seq_ = clip_seq;
        if (!platform_->is_clipboard_sensitive()) {
            new_clip = platform_->get_clipboard_text();
        }
    }

    bool fullscreen_active = false;
    bool poll_hw = false;
    bool poll_vol = false;
    if (platform_) {
        bool check_fs = false;
        {
            std::lock_guard<std::mutex> lock(mu_);
            check_fs = state_.settings.hide_in_games;
            poll_hw = state_.settings.hw_show_island ||
                      (state_.mode == IslandMode::Expanded &&
                       state_.active_tab == ExpandedTab::Settings &&
                       state_.settings_tab == SettingsTab::Hardware);
            poll_vol = (state_.mode == IslandMode::Expanded &&
                        state_.active_tab == ExpandedTab::Music &&
                        !state_.dragging_volume_slider);
        }
        if (check_fs) fullscreen_active = platform_->is_fullscreen_app_active();
    }
    HardwareStats fresh_hw;
    bool got_hw = false;
    if (platform_ && poll_hw) {
        got_hw = platform_->poll_hwinfo_stats(fresh_hw);
    }
    float fresh_vol = 0.5f;
    bool fresh_muted = false;
    bool got_vol = false;
    if (platform_ && poll_vol) {
        got_vol = platform_->get_system_volume(fresh_vol, fresh_muted);
    }

    {
        std::lock_guard<std::mutex> lock(mu_);
        if (got_vol && !state_.dragging_volume_slider) {
            float cv = std::max(0.0f, std::min(1.0f, fresh_vol));
            bool vol_changed = (!state_.system_volume_valid ||
                                std::fabs(state_.system_volume - cv) > 0.005f ||
                                state_.system_muted != fresh_muted);
            state_.system_volume = cv;
            state_.system_muted = fresh_muted;
            state_.system_volume_valid = true;
            if (vol_changed) {
                state_.volume_spring.target = fresh_muted ? 0.0f : cv;
                need_anim = true;
                need_redraw = true;
            }
        }
        if (poll_hw) {
            bool hw_changed = (state_.hw.hwinfo_connected != fresh_hw.hwinfo_connected ||
                               state_.hw.has_cpu_usage != fresh_hw.has_cpu_usage ||
                               state_.hw.has_gpu_usage != fresh_hw.has_gpu_usage ||
                               state_.hw.has_gpu_temp != fresh_hw.has_gpu_temp ||
                               state_.hw.cpu_usage_pct != fresh_hw.cpu_usage_pct ||
                               state_.hw.gpu_usage_pct != fresh_hw.gpu_usage_pct ||
                               state_.hw.gpu_temp_c != fresh_hw.gpu_temp_c);
            state_.hw = got_hw ? std::move(fresh_hw) : HardwareStats{};
            if (hw_changed) need_redraw = true;
        }
        bool prev_online = state_.is_online;
        state_.is_online = online_now;
        if (online_now != prev_online) {
            need_redraw = true;
            if (!prev_online && online_now) {
                if (state_.settings.weather_enabled && !state_.weather.loading) {
                    need_weather = true;
                    weather_city = state_.settings.weather_city;
                    weather_tick_acc_ = 0;
                }
                if (state_.mail.configured && !state_.mail.loading) {
                    need_gmail_poll = true;
                    gmail_tick_acc_ = 0;
                }
            }
        }
        if (std::fabs(cur_sw - state_.screen_w) > 1.0f || std::fabs(cur_sh - state_.screen_h) > 1.0f) {
            state_.screen_w = cur_sw;
            state_.screen_h = cur_sh;
            if (state_.mode == IslandMode::Expanded) {
                recalc_targets_locked();
                need_sync = true;
                need_anim = true;
                need_redraw = true;
            }
        }

        std::string prev_clock = state_.clock_text;
        update_clock_locked();
        if (state_.clock_text != prev_clock) {
            need_redraw = true;
        }
        if (state_.media.active && state_.is_macos && platform_) {
            bool need_ax = !platform_->media_control_trusted();
            if (need_ax != state_.media.control_needs_accessibility) {
                state_.media.control_needs_accessibility = need_ax;
                need_redraw = true;
            }
        }

        if (!new_clip.empty()) {
            push_clip_locked(new_clip);
            need_redraw = true;
        }

        if (state_.media.active && state_.media.playing && !state_.dragging_music_slider) {
            state_.media.elapsed_sec += 1.0;
            if (state_.media.duration_sec > 0.0 && state_.media.elapsed_sec > state_.media.duration_sec) {
                state_.media.elapsed_sec = state_.media.duration_sec;
            }
            if (state_.media.duration_sec > 1.0) {
                float mf = std::max(0.0f, std::min(1.0f, static_cast<float>(state_.media.elapsed_sec / state_.media.duration_sec)));
                state_.music_thumb_spring.target = mf;
            }
            if (state_.mode == IslandMode::Expanded &&
                (state_.active_tab == ExpandedTab::Music || state_.active_tab == ExpandedTab::Home)) {
                need_anim = true;
                need_redraw = true;
            }
        }

        // Auto-refresh polling (no manual refresh buttons needed)
        ++media_tick_acc_;
        bool viewing_media = (state_.mode == IslandMode::Expanded &&
                              (state_.active_tab == ExpandedTab::Music || state_.active_tab == ExpandedTab::Home));
        if (viewing_media && media_tick_acc_ >= 3) {
            media_tick_acc_ = 0;
            need_media_poll = true;
        } else if (state_.media.active && media_tick_acc_ >= 6) {
            media_tick_acc_ = 0;
            need_media_poll = true;
        } else if (!state_.media.active && media_tick_acc_ >= 10) {
            media_tick_acc_ = 0;
            need_media_poll = true;
        }

        if (state_.is_online && state_.mail.configured) {
            if (state_.mail.loading) {
                // Watchdog: recover automatically if a background IMAP sync ever stalls > 35s (e.g. sleep/wake)
                if ((now_epoch() - last_gmail_fetch_epoch_) >= 35) {
                    state_.mail.loading = false;
                    gmail_tick_acc_ = 0;
                    need_gmail_poll = true;
                }
            } else {
                // Fallback reconciliation poll (real-time new-mail alerts arrive immediately via IMAP IDLE)
                constexpr int mail_period = 25;
                ++gmail_tick_acc_;
                if (gmail_tick_acc_ >= mail_period) {
                    gmail_tick_acc_ = 0;
                    need_gmail_poll = true;
                }
            }
        }

        if (!state_.apps_loading) {
            bool viewing_apps = (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Apps);
            int apps_period = viewing_apps ? 120 : 600;
            ++apps_tick_acc_;
            if (apps_tick_acc_ >= apps_period) {
                apps_tick_acc_ = 0;
                need_apps_poll = true;
            }
        }

        if (state_.settings.hide_in_games) {
            if (fullscreen_active && !state_.hidden_by_game && state_.mode != IslandMode::Hidden) {
                state_.pre_game_hide_mode = state_.mode;
                state_.hidden_by_game = true;
                set_mode_locked(IslandMode::Hidden);
                need_sync = true;
                need_redraw = true;
            } else if (!fullscreen_active && state_.hidden_by_game) {
                state_.hidden_by_game = false;
                set_mode_locked(state_.pre_game_hide_mode == IslandMode::Hidden ? IslandMode::Idle : state_.pre_game_hide_mode);
                need_sync = true;
                need_anim = true;
                need_redraw = true;
            }
        } else if (state_.hidden_by_game) {
            state_.hidden_by_game = false;
        }

        if (state_.focus.running) {
            if (state_.focus.remaining_sec > 0) {
                --state_.focus.remaining_sec;
                update_focus_done_at_locked();
                need_redraw = true;
            }
            if (state_.focus.remaining_sec <= 0) {
                state_.focus.running = false;
                state_.focus.completed = true;
                state_.mood = MascotMood::Happy;
                state_.glow_green_mix = 1.0f;
                state_.glow_spring.target = 0.9f;
                state_.transient_ttl = 5.0;
                recalc_targets_locked();
                need_sync = true;
                need_anim = true;
                need_redraw = true;
                need_notify = true;
                play_timer_chime = !state_.settings.quiet_mode;
                notify_title = translate_ui(state_.settings.language, "Timer Finished", "Sayaç Tamamlandı");
                notify_body = translate_ui(state_.settings.language, "Nice work. Time for a quick break.", "Kısa bir mola zamanı.");
            }
        } else {
            update_focus_done_at_locked();
        }

        if (weather_city_debounce_ > 0.0) {
            weather_city_debounce_ -= 1.0;
            if (weather_city_debounce_ <= 0.0) {
                weather_city_debounce_ = 0.0;
                std::string trimmed = sanitize_single_line(state_.settings.weather_city, false);
                if (state_.settings.weather_enabled && state_.is_online &&
                    !trimmed.empty() && trimmed != last_weather_city_fetched_) {
                    need_weather = true;
                    weather_city = trimmed;
                    weather_tick_acc_ = 0;
                }
            }
        }

        if (state_.settings.weather_enabled && state_.is_online) {
            ++weather_tick_acc_;
            if (weather_tick_acc_ >= 900) {
                weather_tick_acc_ = 0;
                need_weather = true;
                weather_city = state_.settings.weather_city;
            }
        }

        if (state_.is_online && !state_.show_language_onboarding && !update_check_inflight_) {
            if (update_startup_delay_sec_ > 0) {
                --update_startup_delay_sec_;
                if (update_startup_delay_sec_ == 0) {
                    need_update_check = true;
                    update_tick_acc_ = 0;
                }
            } else {
                ++update_tick_acc_;
                if (update_tick_acc_ >= 7200) { // Check every 2 hours
                    update_tick_acc_ = 0;
                    need_update_check = true;
                }
            }
        }

        snap = state_;
    }

    if (need_sync) sync_window_bounds(snap);
    if (play_timer_chime && platform_) platform_->play_sound(SoundKind::TimerDone);
    if (need_notify && platform_) platform_->show_notification(notify_title, notify_body);
    if (need_weather) start_weather_fetch(weather_city);
    if (need_media_poll) refresh_media(false);
    if (need_gmail_poll) refresh_gmail();
    if (need_apps_poll) refresh_apps();
    if (need_update_check) check_for_updates();
    if (need_anim && platform_) platform_->set_animating(true);
    if (need_redraw && platform_) platform_->request_redraw();
}

void AppController::render(Canvas& canvas, float view_w, float view_h) {
    AppState snap;
    float pad = kShadowPad;
    {
        std::lock_guard<std::mutex> lock(mu_);
        last_view_w_ = view_w;
        last_view_h_ = view_h;
        pad = active_shadow_pad_;
        snap = state_;
    }
    std::vector<HitRegion> hits;
    DrawMetrics metrics;
    draw_island(canvas, snap, view_w, view_h, pad, &hits, &metrics);
    {
        std::lock_guard<std::mutex> lock(mu_);
        hit_regions_ = std::move(hits);
        if (snap.mode == IslandMode::Expanded && metrics.has_dock_pill) {
            if (!state_.dock_pill_initialized) {
                state_.dock_pill_x_spring.snap(metrics.dock_pill_x);
                state_.dock_pill_w_spring.snap(metrics.dock_pill_w);
                state_.dock_pill_initialized = true;
            } else {
                state_.dock_pill_x_spring.target = metrics.dock_pill_x;
                state_.dock_pill_w_spring.target = metrics.dock_pill_w;
            }
        } else if (snap.mode != IslandMode::Expanded) {
            state_.dock_pill_initialized = false;
        }
        if (snap.mode == IslandMode::Expanded && snap.active_tab == ExpandedTab::Piko) {
            state_.chat.max_scroll_y = metrics.chat_max_scroll;
            if (state_.chat.auto_scroll_bottom) {
                state_.chat.scroll_y = state_.chat.max_scroll_y;
                state_.chat.visual_scroll_y = state_.chat.max_scroll_y;
            } else {
                state_.chat.scroll_y = std::max(0.0f, std::min(state_.chat.scroll_y, state_.chat.max_scroll_y));
                state_.chat.visual_scroll_y = std::max(0.0f, std::min(state_.chat.visual_scroll_y, state_.chat.max_scroll_y));
            }
        } else if (snap.mode == IslandMode::Expanded && snap.active_tab == ExpandedTab::Mail) {
            state_.mail.max_scroll_y = metrics.mail_max_scroll;
            state_.mail.scroll_y = std::max(0.0f, std::min(state_.mail.scroll_y, state_.mail.max_scroll_y));
            state_.mail.visual_scroll_y = std::max(0.0f, std::min(state_.mail.visual_scroll_y, state_.mail.max_scroll_y));
        } else if (snap.mode == IslandMode::Expanded && snap.active_tab == ExpandedTab::Settings &&
                   snap.settings_tab == SettingsTab::Layout) {
            state_.home_looks_max_scroll_y = metrics.home_looks_max_scroll;
            state_.home_looks_scroll_y = std::max(0.0f, std::min(state_.home_looks_scroll_y, state_.home_looks_max_scroll_y));
        } else if (snap.mode == IslandMode::Spotlight) {
            state_.spotlight_max_scroll_y = metrics.spotlight_max_scroll;
            state_.spotlight_scroll_y = std::max(0.0f, std::min(state_.spotlight_scroll_y, state_.spotlight_max_scroll_y));
            state_.spotlight_visual_scroll_y = std::max(0.0f, std::min(state_.spotlight_visual_scroll_y, state_.spotlight_max_scroll_y));
        }
    }
}

ShellVisuals AppController::shell_visuals() {
    std::lock_guard<std::mutex> lock(mu_);
    return compute_shell_visuals(state_, env_w_, env_h_, active_shadow_pad_, last_expanded_w_, last_expanded_h_);
}

void AppController::render_expanded_content(Canvas& canvas, float view_w, float view_h) {
    AppState snap;
    float ew = 740.0f, eh = 286.0f, pad = kShadowPad;
    {
        std::lock_guard<std::mutex> lock(mu_);
        last_view_w_ = view_w;
        last_view_h_ = view_h;
        pad = active_shadow_pad_;
        snap = state_;
        ew = last_expanded_w_;
        eh = last_expanded_h_;
    }
    float tw = ew, th = eh, tr = 30.0f;
    if (snap.mode == IslandMode::Expanded) {
        compute_target_geometry(snap, tw, th, tr);
    }
    float px = (view_w - tw) * 0.5f;
    float py = pad * 0.25f;
    if (py + th > view_h - 2.0f) py = std::max(0.0f, view_h - th - 2.0f);
    std::vector<HitRegion> hits;
    DrawMetrics metrics;
    draw_island_expanded_content(canvas, snap, Rect{px, py, tw, th}, &hits, &metrics);
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.mode == IslandMode::Expanded) {
            hit_regions_ = std::move(hits);
            if (metrics.has_dock_pill) {
                if (!state_.dock_pill_initialized) {
                    state_.dock_pill_x_spring.snap(metrics.dock_pill_x);
                    state_.dock_pill_w_spring.snap(metrics.dock_pill_w);
                    state_.dock_pill_initialized = true;
                } else {
                    state_.dock_pill_x_spring.target = metrics.dock_pill_x;
                    state_.dock_pill_w_spring.target = metrics.dock_pill_w;
                }
            }
            if (snap.active_tab == ExpandedTab::Piko) {
                state_.chat.max_scroll_y = metrics.chat_max_scroll;
                if (state_.chat.auto_scroll_bottom) {
                    state_.chat.scroll_y = state_.chat.max_scroll_y;
                    state_.chat.visual_scroll_y = state_.chat.max_scroll_y;
                } else {
                    state_.chat.scroll_y = std::max(0.0f, std::min(state_.chat.scroll_y, state_.chat.max_scroll_y));
                    state_.chat.visual_scroll_y = std::max(0.0f, std::min(state_.chat.visual_scroll_y, state_.chat.max_scroll_y));
                }
            } else if (snap.active_tab == ExpandedTab::Mail) {
                state_.mail.max_scroll_y = metrics.mail_max_scroll;
                state_.mail.scroll_y = std::max(0.0f, std::min(state_.mail.scroll_y, state_.mail.max_scroll_y));
                state_.mail.visual_scroll_y = std::max(0.0f, std::min(state_.mail.visual_scroll_y, state_.mail.max_scroll_y));
            } else if (snap.active_tab == ExpandedTab::Settings && snap.settings_tab == SettingsTab::Layout) {
                state_.home_looks_max_scroll_y = metrics.home_looks_max_scroll;
                state_.home_looks_scroll_y = std::max(0.0f, std::min(state_.home_looks_scroll_y, state_.home_looks_max_scroll_y));
            }
        }
    }
}

void AppController::render_idle_content(Canvas& canvas, float view_w, float view_h) {
    AppState snap;
    float pad = kShadowPad;
    {
        std::lock_guard<std::mutex> lock(mu_);
        last_view_w_ = view_w;
        last_view_h_ = view_h;
        pad = active_shadow_pad_;
        snap = state_;
    }
    AppState idle_s = snap;
    idle_s.mode = IslandMode::Idle;
    float iw = 86.0f, ih = 26.0f, ir = 13.0f;
    compute_target_geometry(idle_s, iw, ih, ir);
    float px = (view_w - iw) * 0.5f;
    float py = pad * 0.25f;
    if (py + ih > view_h - 2.0f) py = std::max(0.0f, view_h - ih - 2.0f);
    std::vector<HitRegion> hits;
    draw_island_idle_content(canvas, snap, Rect{px, py, iw, ih}, &hits);
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.mode == IslandMode::Idle) {
            hit_regions_ = std::move(hits);
        }
    }
}

void AppController::render_drop_content(Canvas& canvas, float view_w, float view_h) {
    AppState snap;
    float pad = kShadowPad;
    {
        std::lock_guard<std::mutex> lock(mu_);
        last_view_w_ = view_w;
        last_view_h_ = view_h;
        pad = active_shadow_pad_;
        snap = state_;
    }
    AppState drop_s = snap;
    bool is_mail_alert = (snap.mode == IslandMode::MailAlert);
    bool is_update_alert = (snap.mode == IslandMode::UpdateAlert);
    bool is_spotlight = (snap.mode == IslandMode::Spotlight);
    bool is_alert = is_mail_alert || is_update_alert;
    drop_s.mode = is_spotlight ? IslandMode::Spotlight
                               : (is_update_alert ? IslandMode::UpdateAlert
                                                  : (is_mail_alert ? IslandMode::MailAlert : IslandMode::DropTarget));
    float dw = is_spotlight ? 660.0f : (is_alert ? 396.0f : 340.0f);
    float dh = is_spotlight ? 340.0f : (is_alert ? 84.0f : 104.0f);
    float dr = 24.0f;
    compute_target_geometry(drop_s, dw, dh, dr);
    float px = (view_w - dw) * 0.5f;
    float py = pad * 0.25f;
    if (py + dh > view_h - 2.0f) py = std::max(0.0f, view_h - dh - 2.0f);
    std::vector<HitRegion> hits;
    DrawMetrics metrics;
    if (is_spotlight) {
        draw_island_spotlight_content(canvas, snap, Rect{px, py, dw, dh}, &hits, &metrics);
    } else if (is_update_alert) {
        draw_island_update_alert_content(canvas, snap, Rect{px, py, dw, dh}, &hits);
    } else if (is_mail_alert) {
        draw_island_mail_alert_content(canvas, snap, Rect{px, py, dw, dh}, &hits);
    } else {
        draw_island_drop_content(canvas, snap, Rect{px, py, dw, dh}, &hits);
    }
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.mode == IslandMode::DropTarget ||
            state_.mode == IslandMode::MailAlert ||
            state_.mode == IslandMode::UpdateAlert ||
            state_.mode == IslandMode::Spotlight) {
            hit_regions_ = std::move(hits);
            if (state_.mode == IslandMode::Spotlight) {
                state_.spotlight_max_scroll_y = metrics.spotlight_max_scroll;
                state_.spotlight_scroll_y = std::max(0.0f, std::min(state_.spotlight_scroll_y, state_.spotlight_max_scroll_y));
                state_.spotlight_visual_scroll_y = std::max(0.0f, std::min(state_.spotlight_visual_scroll_y, state_.spotlight_max_scroll_y));
            }
        }
    }
}

void AppController::on_mouse_move(Point local_pt) {
    bool wake_anim = false;
    bool need_redraw = false;
    bool need_sync = false;
    bool call_leave = false;
    bool apply_vol = false;
    float apply_vol_val = 0.0f;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.dragging_mascot) {
            state_.drag_current = local_pt;
            return;
        }
        if (state_.dragging_music_slider && state_.media.duration_sec > 1.0) {
            for (const auto& hr : hit_regions_) {
                if (hr.action == HitAction::MediaSeekTrack && hr.rect.w > 1.0f) {
                    float f = std::max(0.0f, std::min(1.0f, (local_pt.x - hr.rect.x) / hr.rect.w));
                    state_.music_drag_frac = f;
                    state_.music_thumb_spring.target = f;
                    state_.media.elapsed_sec = static_cast<double>(f) * state_.media.duration_sec;
                    wake_anim = true;
                    need_redraw = true;
                    break;
                }
            }
            snap = state_;
        } else if (state_.dragging_volume_slider) {
            for (const auto& hr : hit_regions_) {
                if (hr.action == HitAction::VolumeSliderTrack && hr.rect.w > 1.0f) {
                    float f = std::max(0.0f, std::min(1.0f, (local_pt.x - hr.rect.x) / hr.rect.w));
                    bool prev_muted = state_.system_muted;
                    float prev_v = state_.system_volume;
                    state_.system_volume = f;
                    if (f > 0.005f) state_.system_muted = false;
                    state_.system_volume_valid = true;
                    state_.volume_spring.target = f;
                    if (std::fabs(f - prev_v) > 0.002f || prev_muted != state_.system_muted) {
                        apply_vol = true;
                        apply_vol_val = f;
                    }
                    wake_anim = true;
                    need_redraw = true;
                    break;
                }
            }
            snap = state_;
        } else if (state_.dragging_top_offset_slider) {
            for (const auto& hr : hit_regions_) {
                if (hr.action == HitAction::TopOffsetSliderTrack && hr.rect.w > 1.0f) {
                    float f = std::max(0.0f, std::min(1.0f, (local_pt.x - hr.rect.x) / hr.rect.w));
                    int px_val = std::max(0, std::min(32, static_cast<int>(std::round(f * 32.0f))));
                    if (px_val != state_.settings.top_offset_px) {
                        state_.settings.top_offset_px = px_val;
                        state_.settings.top_offset_mode = (px_val == 0) ? 0 : (px_val <= 3 ? 1 : (px_val <= 8 ? 2 : (px_val <= 18 ? 3 : 4)));
                        state_.top_offset_spring.target = static_cast<float>(px_val);
                        recalc_targets_locked();
                        need_sync = true;
                    }
                    wake_anim = true;
                    need_redraw = true;
                    break;
                }
            }
            snap = state_;
        } else if (state_.dragging_dock_tab && state_.drag_dock_slot >= 0 && state_.drag_dock_slot < 10) {
            state_.drag_dock_x = local_pt.x;
            // Find which of the 10 fixed dock slots the cursor is closest to horizontally
            int best_slot = state_.drag_dock_slot;
            float best_dist = 1e9f;
            if (drag_dock_centers_valid_) {
                for (int slot = 0; slot < 10; ++slot) {
                    float d = std::fabs(local_pt.x - drag_dock_centers_[slot]);
                    if (d < best_dist) {
                        best_dist = d;
                        best_slot = slot;
                    }
                }
            } else {
                for (const auto& hr : hit_regions_) {
                    if (hr.action == HitAction::DockReorderSlot && hr.param >= 0 && hr.param < 10) {
                        float cx_slot = hr.rect.x + hr.rect.w * 0.5f;
                        float d = std::fabs(local_pt.x - cx_slot);
                        if (d < best_dist) {
                            best_dist = d;
                            best_slot = hr.param;
                        }
                    }
                }
            }
            if (best_slot != state_.drag_dock_slot) {
                int moved = state_.settings.tab_order[state_.drag_dock_slot];
                if (best_slot > state_.drag_dock_slot) {
                    for (int k = state_.drag_dock_slot; k < best_slot; ++k) {
                        state_.settings.tab_order[k] = state_.settings.tab_order[k + 1];
                    }
                } else {
                    for (int k = state_.drag_dock_slot; k > best_slot; --k) {
                        state_.settings.tab_order[k] = state_.settings.tab_order[k - 1];
                    }
                }
                state_.settings.tab_order[best_slot] = moved;
                state_.drag_dock_slot = best_slot;
                settings_dirty_ = true;
            }
            wake_anim = true;
            need_redraw = true;
            snap = state_;
        } else {
            bool compact = (state_.mode == IslandMode::Idle || state_.mode == IslandMode::Tucked);
            float w_val = std::max(60.0f, state_.width_spring.value);
            float h_val = std::max(6.0f, state_.height_spring.value);
            float w_eff = compact ? w_val : std::max(w_val, state_.width_spring.target);
            float h_eff = compact ? h_val : std::max(h_val, state_.height_spring.target);
            float vw = (last_view_w_ > 1.0f) ? last_view_w_ : (env_w_ + active_shadow_pad_ * 2.0f);
            float px = (vw - w_eff) * 0.5f;
            float py = (state_.mode == IslandMode::Tucked) ? 2.0f : (active_shadow_pad_ * 0.25f);
            float pad_x = compact ? 3.0f : 10.0f;
            float pad_top = compact ? py : std::max(8.0f, py);
            float pad_bot = compact ? ((state_.mode == IslandMode::Tucked) ? 4.0f : 3.0f) : 10.0f;
            Rect active_bounds{px - pad_x, std::max(0.0f, py - pad_top), w_eff + pad_x * 2.0f, h_eff + pad_top + pad_bot};
            if (!active_bounds.contains(local_pt)) {
                call_leave = true;
            } else {
                float cx = vw * 0.5f;
                float cy = py + h_val * 0.5f;
                if (mascot_visible_on_state(state_)) {
                    float nx = std::max(-1.0f, std::min(1.0f, (local_pt.x - cx) / 160.0f));
                    float ny = std::max(-1.0f, std::min(1.0f, (local_pt.y - cy) / 110.0f));
                    if (std::fabs(nx - state_.eye_x_spring.target) > 0.02f ||
                        std::fabs(ny - state_.eye_y_spring.target) > 0.02f) {
                        state_.eye_x_spring.target = nx;
                        state_.eye_y_spring.target = ny;
                        wake_anim = true;
                    }
                }
                state_.hover_collapse_delay = 0.0;

                HitAction ha = HitAction::None;
                int hp = 0;
                for (auto it = hit_regions_.rbegin(); it != hit_regions_.rend(); ++it) {
                    if (it->rect.contains(local_pt)) {
                        ha = it->action;
                        hp = it->param;
                        break;
                    }
                }
                if (ha != state_.hovered_action || hp != state_.hovered_param) {
                    state_.hovered_action = ha;
                    state_.hovered_param = hp;
                    need_redraw = true;
                }
                bool split_hov = (ha == HitAction::SplitMusicBubble);
                if (split_hov != state_.hovering_split_music) {
                    state_.hovering_split_music = split_hov;
                    need_redraw = true;
                }

                if (state_.mode == IslandMode::Spotlight &&
                    (state_.hovered_action == HitAction::SpotlightSelectItem ||
                     state_.hovered_action == HitAction::SpotlightRevealItem) &&
                    state_.hovered_param >= 0 &&
                    state_.hovered_param < static_cast<int>(state_.spotlight_results.size()) &&
                    state_.spotlight_selected_idx != state_.hovered_param) {
                    state_.spotlight_selected_idx = state_.hovered_param;
                    need_redraw = true;
                }

                if (!state_.hovered) {
                    state_.hovered = true;
                    state_.hover_spring.target = 1.0f;
                    state_.hover_expand_delay = 0.0;
                    if (state_.mode == IslandMode::Tucked) {
                        set_mode_locked(IslandMode::Idle);
                        need_sync = true;
                    }
                    if ((state_.settings.hover_to_expand &&
                         (state_.mode == IslandMode::Idle || state_.mode == IslandMode::Tucked)) ||
                        state_.hover_reopen_cooldown > 0.0) {
                        wake_anim = true;
                    }
                    need_redraw = true;
                }
            }
            snap = state_;
        }
    }
    if (call_leave) {
        on_mouse_leave();
        return;
    }
    if (apply_vol && platform_) platform_->set_system_volume(apply_vol_val);
    if (need_sync) sync_window_bounds(snap);
    if (platform_) {
        if (wake_anim) platform_->set_animating(true);
        if (need_redraw) platform_->request_redraw();
    }
}

void AppController::on_mouse_leave() {
    bool wake_anim = false;
    bool need_redraw = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.dragging_mascot) return;
        if (state_.hovered_action != HitAction::None) {
            state_.hovered_action = HitAction::None;
            state_.hovered_param = 0;
            need_redraw = true;
        }
        if (state_.hovered) {
            state_.hovered = false;
            state_.hover_spring.target = 0.0f;
            state_.hover_expand_delay = 0.0;
            state_.hover_collapse_delay = 0.0;
            if (mascot_visible_on_state(state_)) {
                state_.eye_x_spring.target = 0.0f;
                state_.eye_y_spring.target = 0.0f;
                wake_anim = true;
            } else if (state_.mode == IslandMode::MailAlert || state_.mode == IslandMode::UpdateAlert) {
                wake_anim = true;
            } else if (state_.settings.hover_to_expand && state_.mode == IslandMode::Expanded && !state_.opened_by_keyboard) {
                wake_anim = true;
            }
            need_redraw = true;
        } else if (state_.settings.hover_to_expand && state_.mode == IslandMode::Expanded && !state_.opened_by_keyboard) {
            bool typing_block = (state_.text_input_explicit && state_.focused_text_field != 0) ||
                                !state_.chat.input.empty() ||
                                state_.calendar_adding_event;
            if (!typing_block && !state_.file_drag_active && !state_.dragging_mascot) {
                wake_anim = true;
            }
        }
    }
    if (platform_) {
        if (wake_anim) platform_->set_animating(true);
        if (need_redraw) platform_->request_redraw();
    }
}

void AppController::on_global_cursor(Point norm_dir) {
    bool wake_anim = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!mascot_visible_on_state(state_)) return;
        float nx = std::max(-1.0f, std::min(1.0f, norm_dir.x));
        float ny = std::max(-1.0f, std::min(1.0f, norm_dir.y));
        if (std::fabs(nx - state_.eye_x_spring.target) > 0.03f ||
            std::fabs(ny - state_.eye_y_spring.target) > 0.03f) {
            state_.eye_x_spring.target = nx;
            state_.eye_y_spring.target = ny;
            wake_anim = true;
        }
    }
    if (wake_anim && platform_) {
        platform_->set_animating(true);
    }
}

void AppController::on_mouse_down(Point local_pt) {
    bool wake_anim = false;
    bool need_redraw = false;
    bool need_sync = false;
    bool apply_vol = false;
    float apply_vol_val = 0.0f;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.spotlight_phase == SpotlightPhase::TopReemerging) {
            state_.spotlight_phase = SpotlightPhase::None;
            state_.top_bubble_spring.snap(1.0f);
        }
        if (state_.confirm_hotkey_open) return;

        for (auto it = hit_regions_.rbegin(); it != hit_regions_.rend(); ++it) {
            if (!it->rect.contains(local_pt)) continue;
            if (it->action == HitAction::MediaSeekTrack && state_.media.duration_sec > 1.0 && it->rect.w > 1.0f) {
                float f = std::max(0.0f, std::min(1.0f, (local_pt.x - it->rect.x) / it->rect.w));
                state_.dragging_music_slider = true;
                state_.music_drag_frac = f;
                state_.music_thumb_spring.target = f;
                state_.media.elapsed_sec = static_cast<double>(f) * state_.media.duration_sec;
                wake_anim = true;
                need_redraw = true;
                snap = state_;
                break;
            }
            if (it->action == HitAction::VolumeSliderTrack && it->rect.w > 1.0f) {
                float f = std::max(0.0f, std::min(1.0f, (local_pt.x - it->rect.x) / it->rect.w));
                state_.dragging_volume_slider = true;
                state_.system_volume = f;
                if (f > 0.005f) state_.system_muted = false;
                state_.system_volume_valid = true;
                state_.volume_spring.target = f;
                apply_vol = true;
                apply_vol_val = f;
                wake_anim = true;
                need_redraw = true;
                snap = state_;
                break;
            }
            if (it->action == HitAction::TopOffsetSliderTrack && it->rect.w > 1.0f) {
                float f = std::max(0.0f, std::min(1.0f, (local_pt.x - it->rect.x) / it->rect.w));
                int px_val = std::max(0, std::min(32, static_cast<int>(std::round(f * 32.0f))));
                state_.dragging_top_offset_slider = true;
                state_.settings.top_offset_px = px_val;
                state_.settings.top_offset_mode = (px_val == 0) ? 0 : (px_val <= 3 ? 1 : (px_val <= 8 ? 2 : (px_val <= 18 ? 3 : 4)));
                state_.top_offset_spring.target = static_cast<float>(px_val);
                recalc_targets_locked();
                need_sync = true;
                wake_anim = true;
                need_redraw = true;
                snap = state_;
                break;
            }
            if (state_.dock_reorder_mode && it->action == HitAction::DockReorderSlot &&
                it->param >= 0 && it->param < 10) {
                int found_cnt = 0;
                for (const auto& hr : hit_regions_) {
                    if (hr.action == HitAction::DockReorderSlot && hr.param >= 0 && hr.param < 10) {
                        drag_dock_centers_[hr.param] = hr.rect.x + hr.rect.w * 0.5f;
                        ++found_cnt;
                    }
                }
                drag_dock_centers_valid_ = (found_cnt == 10);
                state_.dragging_dock_tab = true;
                state_.drag_dock_slot = it->param;
                state_.drag_dock_x = local_pt.x;
                wake_anim = true;
                need_redraw = true;
                snap = state_;
                break;
            }
            if (it->is_mascot) {
                state_.dragging_mascot = true;
                state_.drag_start = local_pt;
                state_.drag_current = local_pt;
                return;
            }
            break;
        }
    }
    if (apply_vol && platform_) platform_->set_system_volume(apply_vol_val);
    if (need_sync) sync_window_bounds(snap);
    if (platform_) {
        if (wake_anim) platform_->set_animating(true);
        if (need_redraw) platform_->request_redraw();
    }
}

void AppController::on_mouse_up(Point local_pt, Point screen_pt) {
    bool was_drag_outside = false;
    bool finish_music_drag = false;
    double music_seek_sec = 0.0;
    bool finish_volume_drag = false;
    float final_volume = 0.0f;
    bool finish_top_drag = false;
    bool finish_dock_drag = false;
    AppState snap;
    HitRegion matched {};
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.dragging_music_slider) {
            state_.dragging_music_slider = false;
            if (state_.media.duration_sec > 1.0) {
                finish_music_drag = true;
                music_seek_sec = static_cast<double>(state_.music_drag_frac) * state_.media.duration_sec;
                state_.media.elapsed_sec = music_seek_sec;
                state_.music_thumb_spring.target = state_.music_drag_frac;
                media_seek_lock_ttl_ = 2.0;
                media_cmd_refresh_ttl_ = 2.2;
            }
            snap = state_;
        } else if (state_.dragging_volume_slider) {
            state_.dragging_volume_slider = false;
            finish_volume_drag = true;
            final_volume = state_.system_volume;
            state_.volume_spring.target = state_.system_muted ? 0.0f : final_volume;
            snap = state_;
        } else if (state_.dragging_top_offset_slider) {
            state_.dragging_top_offset_slider = false;
            finish_top_drag = true;
            snap = state_;
        } else if (state_.dragging_dock_tab) {
            state_.dragging_dock_tab = false;
            state_.drag_dock_slot = -1;
            drag_dock_centers_valid_ = false;
            settings_dirty_ = false;
            finish_dock_drag = true;
            snap = state_;
        } else {
            if (state_.dragging_mascot) {
                state_.dragging_mascot = false;
                float dx = local_pt.x - state_.drag_start.x;
                float dy = local_pt.y - state_.drag_start.y;
                if ((dx * dx + dy * dy) > 22.0f * 22.0f) {
                    was_drag_outside = true;
                }
            }
            if (!was_drag_outside) {
                for (auto it = hit_regions_.rbegin(); it != hit_regions_.rend(); ++it) {
                    if (it->rect.contains(local_pt)) {
                        matched = *it;
                        break;
                    }
                }
                if (matched.action == HitAction::None && state_.mode == IslandMode::Idle && hit_regions_.empty()) {
                    if (idle_split_music_active(state_)) {
                        matched.action = HitAction::SelectTab;
                        matched.param = static_cast<int>(ExpandedTab::Clock);
                    } else {
                        matched.action = HitAction::ExpandIsland;
                    }
                }
            }
        }
    }

    if (finish_music_drag && platform_) {
        auto alive = alive_;
        platform_->media_seek(music_seek_sec, [this, alive](bool ok, std::string err) {
            if (!alive->load() || ok) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.media.control_error = map_media_control_error(err, state_.settings.language);
            }
            if (platform_) platform_->wake_ui();
        });
        platform_->set_animating(true);
        platform_->request_redraw();
        return;
    }
    if (finish_volume_drag && platform_) {
        platform_->set_system_volume(final_volume);
        platform_->set_animating(true);
        platform_->request_redraw();
        return;
    }
    if (finish_top_drag && platform_) {
        save_settings(platform_->config_dir(), snap.settings);
        sync_window_bounds(snap);
        platform_->request_redraw();
        return;
    }
    if (finish_dock_drag && platform_) {
        save_settings(platform_->config_dir(), snap.settings);
        platform_->request_redraw();
        return;
    }

    if (was_drag_outside) {
        start_screen_qa_capture(screen_pt);
        return;
    }

    if (matched.action != HitAction::None) {
        handle_hit_action(matched);
    }
}

void AppController::on_right_click(Point local_pt) {
    (void)local_pt;
    AppState snap;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.mode == IslandMode::Idle) {
            set_mode_locked(IslandMode::QuickMenu);
            changed = true;
        } else if (state_.mode == IslandMode::QuickMenu) {
            set_mode_locked(IslandMode::Idle);
            changed = true;
        }
        snap = state_;
    }
    if (changed) {
        sync_window_bounds(snap);
        if (platform_) {
            platform_->set_animating(true);
            platform_->request_redraw();
        }
    }
}

void AppController::on_outside_click() {
    flush_settings_if_dirty();
    bool changed = false;
    bool need_sync = false;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.spotlight_phase == SpotlightPhase::TopRetracting) {
            float cur_p = std::clamp(1.0f - state_.spotlight_phase_t / 0.13f, 0.15f, 0.95f);
            state_.spotlight_phase = SpotlightPhase::TopReemerging;
            state_.spotlight_phase_t = 0.0f;
            state_.top_bubble_spring.snap(cur_p);
            state_.top_bubble_spring.target = 1.0f;
            state_.focused_text_field = 0;
            state_.text_input_explicit = false;
            changed = true;
            snap = state_;
        } else if (state_.mode == IslandMode::Spotlight) {
            if (state_.spotlight_phase != SpotlightPhase::SpotlightClosing) {
                begin_spotlight_close_locked();
                changed = true;
                snap = state_;
            }
        } else if ((state_.mode == IslandMode::Expanded && !state_.show_language_onboarding) ||
                   state_.mode == IslandMode::QuickMenu) {
            state_.calendar_adding_event = false;
            state_.hover_reopen_cooldown = 0.35;
            set_mode_locked(IslandMode::Idle);
            changed = true;
            need_sync = true;
            snap = state_;
        }
    }
    if (changed) {
        if (platform_) {
            platform_->set_text_input_active(false);
            platform_->set_animating(true);
            platform_->request_redraw();
        }
        if (need_sync) sync_window_bounds(snap);
    }
}

void AppController::on_scroll(float delta_y) {
    bool changed = false;
    bool wake_anim = false;
    bool apply_vol = false;
    float apply_vol_val = 0.0f;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.hover_collapse_delay = 0.0;
        float sc = std::max(0.5f, compute_expanded_scale(state_));
        float sdelta = delta_y / sc;
        bool jump = (std::fabs(delta_y) > 200.0f);
        if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Music &&
            (state_.hovered_action == HitAction::VolumeSliderTrack ||
             state_.hovered_action == HitAction::VolumeToggleMute)) {
            float step = (delta_y > 0.0f) ? 0.05f : -0.05f;
            float base_v = state_.system_muted ? 0.0f : state_.system_volume;
            float next_v = std::max(0.0f, std::min(1.0f, base_v + step));
            state_.system_volume = next_v;
            state_.system_muted = (next_v <= 0.001f);
            state_.system_volume_valid = true;
            state_.volume_spring.target = state_.system_muted ? 0.0f : next_v;
            apply_vol = true;
            apply_vol_val = next_v;
            wake_anim = true;
            changed = true;
        } else if (state_.mode == IslandMode::Spotlight && !state_.spotlight_results.empty()) {
            float max_sc = std::max(0.0f, state_.spotlight_max_scroll_y);
            float prev = state_.spotlight_scroll_y;
            float next = std::max(0.0f, std::min(max_sc, prev - delta_y));
            if (std::fabs(next - prev) > 0.25f) {
                state_.spotlight_scroll_y = next;
                if (jump) state_.spotlight_visual_scroll_y = next;
                else wake_anim = true;
                changed = true;
            }
        } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Settings &&
            state_.settings_tab == SettingsTab::Layout) {
            float max_sc = std::max(0.0f, state_.home_looks_max_scroll_y);
            float prev = state_.home_looks_scroll_y;
            float next = std::max(0.0f, std::min(max_sc, prev - sdelta));
            if (std::fabs(next - prev) > 0.25f) {
                state_.home_looks_scroll_y = next;
                changed = true;
            }
        } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Piko &&
                   !state_.chat.messages.empty()) {
            float max_sc = std::max(0.0f, state_.chat.max_scroll_y);
            float prev = state_.chat.scroll_y;
            float next = std::max(0.0f, std::min(max_sc, prev - sdelta));
            if (sdelta > 0.5f && max_sc > 0.5f && next < max_sc - 4.0f) {
                state_.chat.auto_scroll_bottom = false;
            }
            if (std::fabs(next - prev) > 0.25f) {
                state_.chat.scroll_y = next;
                if (jump) state_.chat.visual_scroll_y = next;
                else wake_anim = true;
                state_.chat.auto_scroll_bottom = (next >= max_sc - 4.0f);
                changed = true;
            } else if (sdelta > 0.5f && prev < max_sc - 4.0f && state_.chat.auto_scroll_bottom) {
                state_.chat.auto_scroll_bottom = false;
                changed = true;
            }
        } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Mail &&
                   state_.mail.recent.size() > 1) {
            float max_sc = std::max(0.0f, state_.mail.max_scroll_y);
            float prev = state_.mail.scroll_y;
            float next = std::max(0.0f, std::min(max_sc, prev - sdelta));
            if (std::fabs(next - prev) > 0.25f) {
                state_.mail.scroll_y = next;
                if (jump) state_.mail.visual_scroll_y = next;
                else wake_anim = true;
                if (state_.hovered_action == HitAction::OpenMailMessage && state_.hovered_param > 0) {
                    state_.hovered_action = HitAction::None;
                    state_.hovered_param = 0;
                }
                changed = true;
            }
        } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Clips) {
            int max_scroll = std::max(0, static_cast<int>(state_.clips.size()) - 4);
            if (std::fabs(delta_y) <= 2.5f) {
                // Legacy step callers (e.g., unit step +/-1)
                if (delta_y < 0 && state_.clips_scroll < max_scroll) {
                    ++state_.clips_scroll;
                    changed = true;
                } else if (delta_y > 0 && state_.clips_scroll > 0) {
                    --state_.clips_scroll;
                    changed = true;
                }
            } else {
                clips_scroll_accum_ += delta_y;
                if (clips_scroll_accum_ <= -20.0f) {
                    clips_scroll_accum_ = 0.0f;
                    if (state_.clips_scroll < max_scroll) {
                        ++state_.clips_scroll;
                        changed = true;
                    }
                } else if (clips_scroll_accum_ >= 20.0f) {
                    clips_scroll_accum_ = 0.0f;
                    if (state_.clips_scroll > 0) {
                        --state_.clips_scroll;
                        changed = true;
                    }
                }
            }
        }
    }
    if (apply_vol && platform_) platform_->set_system_volume(apply_vol_val);
    if (platform_) {
        if (wake_anim) platform_->set_animating(true);
        if (changed) platform_->request_redraw();
    }
}

void AppController::on_file_drag_enter(int count) {
    AppState snap;
    bool need_sync = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.file_drag_active = true;
        state_.drag_item_count = std::max(1, count);
        if (state_.mode == IslandMode::Idle || state_.mode == IslandMode::Tucked || state_.mode == IslandMode::QuickMenu) {
            state_.pre_drag_mode = (state_.mode == IslandMode::QuickMenu) ? IslandMode::Idle : state_.mode;
            set_mode_locked(IslandMode::DropTarget);
            state_.glow_green_mix = 1.0f;
            state_.glow_spring.target = 1.0f;
            need_sync = true;
        } else if (state_.mode == IslandMode::Expanded && !state_.show_language_onboarding) {
            state_.active_tab = ExpandedTab::Tray;
            state_.glow_green_mix = 1.0f;
            state_.glow_spring.target = 0.85f;
        }
        snap = state_;
    }
    if (need_sync) sync_window_bounds(snap);
    if (platform_) {
        platform_->set_animating(true);
        platform_->request_redraw();
    }
}

void AppController::on_file_drag_leave() {
    AppState snap;
    bool need_sync = false;
    bool was_active = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        was_active = state_.file_drag_active;
        state_.file_drag_active = false;
        state_.drag_item_count = 0;
        if (state_.mode == IslandMode::DropTarget) {
            IslandMode back = (state_.pre_drag_mode == IslandMode::Tucked) ? IslandMode::Tucked : IslandMode::Idle;
            set_mode_locked(back);
            state_.glow_spring.target = 0.0f;
            need_sync = true;
        } else if (was_active) {
            state_.glow_spring.target = 0.0f;
        }
        snap = state_;
    }
    if (need_sync) sync_window_bounds(snap);
    if (was_active && platform_) {
        platform_->set_animating(true);
        platform_->request_redraw();
    }
}

void AppController::on_files_dropped(const std::vector<std::string>& paths) {
    if (paths.empty()) return;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.file_drag_active = false;
        state_.drag_item_count = 0;
        state_.drop_flash_ttl = 1.0;
        state_.glow_green_mix = 1.0f;
        state_.glow_spring.target = 0.9f;

        std::string chosen_file;
        bool saw_dir = false;
        for (const auto& p : paths) {
            if (p.empty()) continue;
            std::error_code ec;
#ifdef _WIN32
            fs::path fp = fs::u8path(p);
#else
            fs::path fp(p);
#endif
            if (fs::is_regular_file(fp, ec)) {
                chosen_file = p;
                break;
            }
            if (fs::is_directory(fp, ec)) {
                saw_dir = true;
            }
        }

        bool is_tr = (state_.settings.language == Language::TR);
        if (!chosen_file.empty()) {
            load_tray_file_locked(chosen_file);
            if (state_.tray.mode == TrayShareMode::QrPhone) {
                start_tray_qr_server_locked();
            }
        } else if (saw_dir) {
            state_.tray.qr_error = is_tr
                ? "QR veya E-posta için klasör değil tek bir dosya bırakın."
                : "Drop a file (not a folder) to send via QR or Email.";
        }

        state_.active_tab = ExpandedTab::Tray;
        set_mode_locked(IslandMode::Expanded);
        snap = state_;
    }
    sync_window_bounds(snap);
    if (platform_) {
        platform_->set_animating(true);
        platform_->request_redraw();
    }
}

void AppController::on_key_char(const std::string& utf8_char) {
    bool changed = false;
    bool spot_sync = false;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.recording_hotkey_id > 0 || state_.confirm_hotkey_open) return;
        if (state_.spotlight_phase == SpotlightPhase::TopRetracting) {
            enter_spotlight_mode_locked();
            spot_sync = true;
        }
        if (state_.mode == IslandMode::Spotlight && state_.spotlight_phase == SpotlightPhase::SpotlightClosing) {
            return;
        }
        bool was_spot_compact = (state_.mode == IslandMode::Spotlight &&
                                 state_.spotlight_query.empty() &&
                                 state_.spotlight_scope == SpotlightScope::All);
        if (std::string* target = active_text_target(state_)) {
            state_.text_input_explicit = true;
            state_.hover_collapse_delay = 0.0;
            if (state_.text_select_all) {
                target->clear();
                state_.text_select_all = false;
            }
            if (target->size() < 256) {
                *target += utf8_char;
                changed = true;
                if (state_.mode == IslandMode::Spotlight) {
                    if (was_spot_compact) state_.spotlight_panel_fade = 0.0f;
                    reset_caret_locked();
                    rebuild_spotlight_results_locked();
                    recalc_targets_locked();
                    spot_sync = true;
                    snap = state_;
                } else {
                    if (state_.focused_text_field == 4) reset_caret_locked();
                    if (is_settings_field(state_.focused_text_field)) {
                        settings_dirty_ = true;
                    }
                    if (state_.focused_text_field == 3) {
                        weather_city_debounce_ = 1.5;
                    }
                }
            }
        }
    }
    if (spot_sync) {
        sync_window_bounds(snap);
        if (platform_) {
            platform_->set_animating(true);
            platform_->request_redraw();
        }
        return;
    }
    if (changed && platform_) platform_->request_redraw();
}

void AppController::on_key_special(int key_code, bool cmd_or_ctrl) {
    bool send_chat = false;
    bool submit_event = false;
    bool submit_gmail = false;
    bool submit_tray_email = false;
    bool submit_weather = false;
    bool collapse = false;
    bool save_cfg = false;
    bool changed = false;
    bool spot_sync = false;
    bool exec_spotlight = false;
    int exec_spotlight_idx = -1;
    bool exec_spotlight_reveal = false;
    bool text_still_active = false;
    AppState snap;

    if (key_code == 6 && cmd_or_ctrl) { // Select All (Cmd+A / Ctrl+A)
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (active_text_target(state_) != nullptr) {
                state_.text_select_all = true;
                if (state_.focused_text_field == 4) reset_caret_locked();
                changed = true;
            }
        }
        if (changed && platform_) platform_->request_redraw();
        return;
    }

    if (key_code == 5 && cmd_or_ctrl && platform_) { // Paste (Cmd+V / Ctrl+V)
        std::string clip = platform_->get_clipboard_text();
        if (!clip.empty()) {
            {
                std::lock_guard<std::mutex> lock(mu_);
                if (std::string* target = active_text_target(state_)) {
                    int fid = state_.focused_text_field;
                    state_.text_input_explicit = true;
                    state_.hover_collapse_delay = 0.0;
                    if (state_.text_select_all) {
                        target->clear();
                        state_.text_select_all = false;
                    }
                    std::string add = clip;
                    if (fid == 1 || fid == 2 || fid == 8) {
                        add = sanitize_single_line(clip, false);
                    } else if (fid == 9 || fid == 10) {
                        add = sanitize_single_line(clip, true);
                    }
                    size_t max_len = (fid == 4) ? 512 : 256;
                    if (target->size() < max_len) {
                        size_t avail = max_len - target->size();
                        if (add.size() > avail) add.resize(avail);
                        *target += add;
                        changed = true;
                        if (state_.mode == IslandMode::Spotlight) {
                            reset_caret_locked();
                            rebuild_spotlight_results_locked();
                            recalc_targets_locked();
                            snap = state_;
                        } else {
                            if (fid == 4) reset_caret_locked();
                            if (fid == 3) {
                                weather_city_debounce_ = 1.5;
                            }
                            if (is_settings_field(fid)) {
                                save_cfg = true;
                                settings_dirty_ = false;
                                snap = state_;
                            }
                        }
                    }
                }
            }
            if (save_cfg) save_settings(platform_->config_dir(), snap.settings);
            if (snap.mode == IslandMode::Spotlight && changed) {
                sync_window_bounds(snap);
                platform_->set_animating(true);
            }
            if (changed) platform_->request_redraw();
        }
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mu_);
        if (key_code == 3) { // Escape
            if (state_.confirm_hotkey_open) {
                state_.confirm_hotkey_open = false;
                state_.confirm_hotkey_id = 0;
                changed = true;
            } else if (state_.recording_hotkey_id > 0) {
                state_.recording_hotkey_id = 0;
                changed = true;
            } else if (state_.lang_dropdown_open) {
                state_.lang_dropdown_open = false;
                changed = true;
            } else if (state_.open_size_dropdown >= 0) {
                state_.open_size_dropdown = -1;
                changed = true;
            } else if (state_.dock_reorder_mode) {
                state_.dock_reorder_mode = false;
                state_.dragging_dock_tab = false;
                state_.drag_dock_slot = -1;
                drag_dock_centers_valid_ = false;
                save_cfg = true;
                settings_dirty_ = false;
                changed = true;
            } else if (state_.spotlight_phase == SpotlightPhase::TopRetracting) {
                float cur_p = std::clamp(1.0f - state_.spotlight_phase_t / 0.13f, 0.15f, 0.95f);
                state_.spotlight_phase = SpotlightPhase::TopReemerging;
                state_.spotlight_phase_t = 0.0f;
                state_.top_bubble_spring.snap(cur_p);
                state_.top_bubble_spring.target = 1.0f;
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                collapse = true;
                snap = state_;
            } else if (state_.mode == IslandMode::Spotlight) {
                begin_spotlight_close_locked();
                collapse = true;
                snap = state_;
            } else if (state_.focused_text_field != 0) {
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                state_.text_select_all = false;
                if (settings_dirty_) {
                    save_cfg = true;
                    settings_dirty_ = false;
                }
                changed = true;
                snap = state_;
            } else if ((state_.mode == IslandMode::Expanded && !state_.show_language_onboarding) ||
                       state_.mode == IslandMode::QuickMenu) {
                state_.calendar_adding_event = false;
                state_.hover_reopen_cooldown = 0.35;
                if (settings_dirty_) {
                    save_cfg = true;
                    settings_dirty_ = false;
                }
                set_mode_locked(IslandMode::Idle);
                collapse = true;
                snap = state_;
            }
        } else if (key_code == 1) { // Backspace
            if (std::string* target = active_text_target(state_)) {
                state_.text_input_explicit = true;
                if (state_.text_select_all) {
                    target->clear();
                    state_.text_select_all = false;
                } else {
                    pop_utf8_char(*target);
                }
                changed = true;
                if (state_.mode == IslandMode::Spotlight) {
                    reset_caret_locked();
                    rebuild_spotlight_results_locked();
                    recalc_targets_locked();
                    spot_sync = true;
                    snap = state_;
                } else {
                    if (state_.focused_text_field == 4) reset_caret_locked();
                    if (state_.focused_text_field == 3) {
                        weather_city_debounce_ = 1.5;
                    }
                    if (is_settings_field(state_.focused_text_field)) {
                        save_cfg = true;
                        settings_dirty_ = false;
                    }
                }
            }
        } else if (key_code == 2) { // Enter
            state_.text_select_all = false;
            if (state_.mode == IslandMode::Spotlight) {
                if (!state_.spotlight_results.empty()) {
                    exec_spotlight = true;
                    exec_spotlight_idx = std::max(
                        0, std::min(static_cast<int>(state_.spotlight_results.size()) - 1,
                                    state_.spotlight_selected_idx));
                    exec_spotlight_reveal = cmd_or_ctrl;
                }
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Piko) {
                send_chat = true;
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Tray &&
                       state_.tray.mode == TrayShareMode::Email && state_.focused_text_field == 10) {
                submit_tray_email = true;
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Calendar &&
                       state_.calendar_adding_event) {
                submit_event = true;
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Settings) {
                if (state_.settings_tab == SettingsTab::Gmail) {
                    submit_gmail = true;
                } else {
                    if (state_.focused_text_field == 3) {
                        submit_weather = true;
                        weather_city_debounce_ = 0.0;
                    }
                    state_.focused_text_field = 0;
                    state_.text_input_explicit = false;
                    save_cfg = true;
                    settings_dirty_ = false;
                    changed = true;
                }
            }
        } else if (key_code == 4) { // Tab
            state_.text_select_all = false;
            state_.text_input_explicit = true;
            if (state_.mode == IslandMode::Spotlight) {
                int next_sc = (static_cast<int>(state_.spotlight_scope) + 1) % 5;
                state_.spotlight_scope = static_cast<SpotlightScope>(next_sc);
                rebuild_spotlight_results_locked();
                recalc_targets_locked();
                spot_sync = true;
                changed = true;
                snap = state_;
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Settings) {
                if (state_.settings_tab == SettingsTab::PikoAI) {
                    if (state_.settings.ai_provider == AiProvider::Gemini) {
                        state_.focused_text_field = 1;
                    } else {
                        state_.focused_text_field = (state_.focused_text_field == 1) ? 2 : 1;
                    }
                    changed = true;
                } else if (state_.settings_tab == SettingsTab::Gmail) {
                    state_.focused_text_field = (state_.focused_text_field == 8) ? 9 : 8;
                    changed = true;
                } else if (state_.settings_tab == SettingsTab::General) {
                    state_.focused_text_field = 3;
                    changed = true;
                }
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Calendar &&
                       state_.calendar_adding_event) {
                state_.focused_text_field = (state_.focused_text_field == 6) ? 7 : 6;
                changed = true;
            }
        } else if (key_code >= 7 && key_code <= 10) { // Up=7, Down=8, PageUp=9, PageDown=10
            if (state_.mode == IslandMode::Spotlight && !state_.spotlight_results.empty()) {
                int n = static_cast<int>(state_.spotlight_results.size());
                int cur = state_.spotlight_selected_idx;
                if (key_code == 7) cur = (cur > 0) ? (cur - 1) : (n - 1);
                else if (key_code == 8) cur = (cur + 1 < n) ? (cur + 1) : 0;
                else if (key_code == 9) cur = std::max(0, cur - 5);
                else if (key_code == 10) cur = std::min(n - 1, cur + 5);
                state_.spotlight_selected_idx = cur;
                // Keep selected row visible in scroll viewport (row height = 54px, 6 rows visible)
                float row_top = static_cast<float>(cur) * 54.0f;
                float row_bot = row_top + 54.0f;
                float vis_h = 6.0f * 54.0f;
                if (row_top < state_.spotlight_scroll_y) {
                    state_.spotlight_scroll_y = row_top;
                } else if (row_bot > state_.spotlight_scroll_y + vis_h) {
                    state_.spotlight_scroll_y = row_bot - vis_h;
                }
                state_.spotlight_scroll_y = std::max(0.0f, std::min(state_.spotlight_scroll_y, state_.spotlight_max_scroll_y));
                state_.spotlight_visual_scroll_y = state_.spotlight_scroll_y;
                changed = true;
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Piko &&
                !state_.chat.messages.empty()) {
                float delta = (key_code == 7) ? 36.0f : ((key_code == 8) ? -36.0f : ((key_code == 9) ? 140.0f : -140.0f));
                float max_sc = std::max(0.0f, state_.chat.max_scroll_y);
                float next = std::max(0.0f, std::min(max_sc, state_.chat.scroll_y - delta));
                if (std::fabs(next - state_.chat.scroll_y) > 0.25f) {
                    state_.chat.scroll_y = next;
                    state_.chat.visual_scroll_y = next;
                    state_.chat.auto_scroll_bottom = (next >= max_sc - 4.0f);
                    changed = true;
                }
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Mail &&
                       state_.mail.recent.size() > 1 && state_.focused_text_field == 0) {
                float delta = (key_code == 7) ? 40.0f : ((key_code == 8) ? -40.0f : ((key_code == 9) ? 120.0f : -120.0f));
                float max_sc = std::max(0.0f, state_.mail.max_scroll_y);
                float next = std::max(0.0f, std::min(max_sc, state_.mail.scroll_y - delta));
                if (std::fabs(next - state_.mail.scroll_y) > 0.25f) {
                    state_.mail.scroll_y = next;
                    state_.mail.visual_scroll_y = next;
                    if (state_.hovered_action == HitAction::OpenMailMessage && state_.hovered_param > 0) {
                        state_.hovered_action = HitAction::None;
                        state_.hovered_param = 0;
                    }
                    changed = true;
                }
            } else if (state_.mode == IslandMode::Expanded && state_.active_tab == ExpandedTab::Settings &&
                       state_.settings_tab == SettingsTab::Layout && state_.focused_text_field == 0) {
                float delta = (key_code == 7) ? 36.0f : ((key_code == 8) ? -36.0f : ((key_code == 9) ? 100.0f : -100.0f));
                float max_sc = std::max(0.0f, state_.home_looks_max_scroll_y);
                float next = std::max(0.0f, std::min(max_sc, state_.home_looks_scroll_y - delta));
                if (std::fabs(next - state_.home_looks_scroll_y) > 0.25f) {
                    state_.home_looks_scroll_y = next;
                    changed = true;
                }
            }
        }
        if (save_cfg) snap = state_;
        text_still_active = (active_text_target(state_) != nullptr);
    }

    if (save_cfg && platform_) {
        save_settings(platform_->config_dir(), snap.settings);
    }
    if (submit_weather) {
        refresh_weather();
    }
    if (submit_gmail) {
        HitRegion h{};
        h.action = HitAction::SaveAndSyncGmail;
        handle_hit_action(h);
        return;
    }
    if (submit_tray_email) {
        HitRegion h{};
        h.action = HitAction::TraySendEmail;
        handle_hit_action(h);
        return;
    }
    if (exec_spotlight) {
        execute_spotlight_index(exec_spotlight_idx, exec_spotlight_reveal);
        return;
    }
    if (spot_sync) {
        sync_window_bounds(snap);
        if (platform_) {
            platform_->set_animating(true);
            platform_->request_redraw();
        }
        return;
    }
    if (collapse) {
        if (platform_) {
            platform_->set_text_input_active(false);
            platform_->set_animating(true);
            platform_->request_redraw();
        }
        sync_window_bounds(snap);
        return;
    }
    if (changed && platform_) {
        platform_->set_text_input_active(text_still_active);
        platform_->request_redraw();
    }
    if (send_chat) { send_chat_request(); return; }
    if (submit_event) {
        HitRegion h{};
        h.action = HitAction::SubmitAddEvent;
        handle_hit_action(h);
        return;
    }
}

void AppController::on_hotkey(HotkeyId id) {
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.recording_hotkey_id > 0 || state_.confirm_hotkey_open) return;
    }
    switch (id) {
        case HotkeyId::ToggleExpand:
            toggle_expand(true);
            break;
        case HotkeyId::ToggleTimer: {
            AppState snap;
            {
                std::lock_guard<std::mutex> lock(mu_);
                if (state_.focus.remaining_sec <= 0) {
                    state_.focus.remaining_sec = state_.focus.total_sec;
                }
                state_.focus.running = !state_.focus.running;
                state_.focus.completed = false;
                if (state_.focus.running) state_.clock_stopwatch_mode = false;
                update_focus_done_at_locked();
                recalc_targets_locked();
                snap = state_;
            }
            sync_window_bounds(snap);
            if (platform_) {
                platform_->set_animating(true);
                platform_->request_redraw();
            }
            break;
        }
        case HotkeyId::ToggleStopwatch: {
            AppState snap;
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.stopwatch.running = !state_.stopwatch.running;
                if (state_.stopwatch.running) state_.clock_stopwatch_mode = true;
                recalc_targets_locked();
                snap = state_;
            }
            sync_window_bounds(snap);
            if (platform_) {
                platform_->set_animating(true);
                platform_->request_redraw();
            }
            break;
        }
        case HotkeyId::AskScreen:
            start_screen_qa_capture(Point{-10000.0f, -10000.0f}, true);
            break;
        case HotkeyId::ToggleHide:
            toggle_hidden();
            break;
        case HotkeyId::ToggleSpotlight:
            toggle_spotlight();
            break;
    }
}

void AppController::on_media_update(const MediaInfo& info) {
    bool fetch_enrich = false;
    bool visual_changed = false;
    bool need_sync = false;
    MediaInfo enrich_copy;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        bool prev_idle_music = idle_music_active(state_);
        bool prev_active = state_.media.active;
        bool prev_playing_chk = state_.media.playing;
        std::string prev_title = state_.media.title;
        std::string prev_artist_chk = state_.media.artist;
        std::string prev_player = state_.media.player;
        std::string prev_perm_app = state_.media.needs_permission_app;
        bool prev_perm_den = state_.media.permission_denied;
        bool prev_need_ax = state_.media.control_needs_accessibility;
        std::string prev_ctrl_err = state_.media.control_error;
        double prev_dur = state_.media.duration_sec;
        double prev_el_chk = state_.media.elapsed_sec;

        if (!info.active || info.title.empty()) {
            state_.media = MediaInfo{};
            state_.media.needs_permission_app = info.needs_permission_app;
            state_.media.permission_denied = info.permission_denied;
            last_enrich_key_.clear();
            visual_changed = (prev_active ||
                              prev_perm_app != state_.media.needs_permission_app ||
                              prev_perm_den != state_.media.permission_denied);
        } else {
            std::string old_key = make_media_track_key(state_.media);
            std::string new_key = make_media_track_key(info);
            bool track_changed = (old_key != new_key);

            double prev_elapsed = state_.media.elapsed_sec;
            bool prev_playing = state_.media.playing;
            std::string prev_artist = std::move(state_.media.artist);
            std::string prev_art_url = std::move(state_.media.artwork_url);
            auto prev_art_bytes = state_.media.artwork_bytes;
            uint64_t prev_art_id = state_.media.artwork_id;

            state_.media = info;
            state_.media.control_needs_accessibility =
                (state_.is_macos && platform_ && !platform_->media_control_trusted());

            if (!track_changed) {
                if (media_seek_lock_ttl_ > 0.0 || state_.dragging_music_slider) {
                    state_.media.elapsed_sec = prev_elapsed;
                } else if (info.elapsed_sec <= 0.0 && prev_elapsed > 0.0) {
                    state_.media.elapsed_sec = prev_elapsed;
                }
                if (state_.media.duration_sec > 1.0 && !state_.dragging_music_slider) {
                    float mf = std::max(0.0f, std::min(1.0f, static_cast<float>(state_.media.elapsed_sec / state_.media.duration_sec)));
                    state_.music_thumb_spring.target = mf;
                }
                if (info.artist.empty() && !prev_artist.empty()) {
                    state_.media.artist = std::move(prev_artist);
                }
                if (info.artwork_url.empty() && !prev_art_url.empty()) {
                    state_.media.artwork_url = std::move(prev_art_url);
                }
                if (prev_art_id != 0) {
                    state_.media.artwork_bytes = prev_art_bytes;
                    state_.media.artwork_id = prev_art_id;
                } else if (info.artwork_bytes && !info.artwork_bytes->empty()) {
                    state_.media.artwork_bytes = info.artwork_bytes;
                    state_.media.artwork_id = ++next_artwork_id_;
                    visual_changed = true;
                }
                if (state_.is_macos && info.is_browser && info.duration_sec <= 0.0) {
                    state_.media.playing = prev_playing;
                }
                if (state_.media.control_needs_accessibility == prev_need_ax) {
                    state_.media.control_error = prev_ctrl_err;
                }
                if (last_enrich_key_ != new_key) {
                    last_enrich_key_ = new_key;
                    fetch_enrich = true;
                    enrich_copy = state_.media;
                }
            } else {
                media_seek_lock_ttl_ = 0.0;
                if (state_.media.duration_sec > 1.0 && !state_.dragging_music_slider) {
                    float mf = std::max(0.0f, std::min(1.0f, static_cast<float>(state_.media.elapsed_sec / state_.media.duration_sec)));
                    state_.music_thumb_spring.snap(mf);
                } else {
                    state_.music_thumb_spring.snap(0.0f);
                }
                if (info.artwork_bytes && !info.artwork_bytes->empty()) {
                    state_.media.artwork_bytes = info.artwork_bytes;
                    state_.media.artwork_id = ++next_artwork_id_;
                } else {
                    state_.media.artwork_bytes.reset();
                    state_.media.artwork_id = 0;
                }
                last_enrich_key_ = new_key;
                fetch_enrich = true;
                enrich_copy = state_.media;
            }

            visual_changed = (!prev_active || track_changed ||
                              prev_playing_chk != state_.media.playing ||
                              prev_title != state_.media.title ||
                              prev_artist_chk != state_.media.artist ||
                              prev_player != state_.media.player ||
                              prev_perm_app != state_.media.needs_permission_app ||
                              prev_perm_den != state_.media.permission_denied ||
                              prev_need_ax != state_.media.control_needs_accessibility ||
                              prev_ctrl_err != state_.media.control_error ||
                                ((!state_.is_macos || !info.is_browser || info.duration_sec > 0.0) &&
                                 (static_cast<int>(prev_dur) != static_cast<int>(state_.media.duration_sec) ||
                                  std::abs(static_cast<int>(prev_el_chk) - static_cast<int>(state_.media.elapsed_sec)) >= 2)));
        }
        bool new_idle_music = idle_music_active(state_);
        if (prev_idle_music != new_idle_music) {
            recalc_targets_locked();
            need_sync = true;
            snap = state_;
            visual_changed = true;
        }
    }
    if (fetch_enrich) {
        start_media_enrich_fetch(enrich_copy);
    }
    if (need_sync) {
        sync_window_bounds(snap);
        if (platform_) platform_->set_animating(true);
    }
    if (visual_changed && platform_) platform_->request_redraw();
}

void AppController::toggle_expand(bool from_keyboard) {
    flush_settings_if_dirty();
    AppState snap;
    bool should_poll_media = false;
    bool should_poll_gmail = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.spotlight_phase = SpotlightPhase::None;
        state_.top_bubble_spring.snap(1.0f);
        if (state_.mode == IslandMode::Expanded) {
            if (state_.show_language_onboarding) return;
            state_.calendar_adding_event = false;
            state_.hovered = false;
            state_.hover_spring.target = 0.0f;
            state_.hover_reopen_cooldown = 0.35;
            set_mode_locked(IslandMode::Idle);
        } else {
            set_mode_locked(IslandMode::Expanded);
            state_.opened_by_keyboard = from_keyboard;
            should_poll_media = (state_.active_tab == ExpandedTab::Home || state_.active_tab == ExpandedTab::Music);
            should_poll_gmail = (state_.active_tab == ExpandedTab::Mail && state_.is_online &&
                                 state_.mail.configured && !state_.mail.loading &&
                                 (!state_.mail.connected || (now_epoch() - last_gmail_fetch_epoch_) >= 30));
        }
        snap = state_;
    }
    if (platform_) {
        platform_->set_text_input_active(false);
        sync_window_bounds(snap);
        platform_->set_animating(true);
        platform_->request_redraw();
    }
    if (should_poll_media) refresh_media(false);
    if (should_poll_gmail) refresh_gmail();
}

void AppController::toggle_hidden() {
    flush_settings_if_dirty();
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.mode == IslandMode::Hidden || state_.mode == IslandMode::Tucked) {
            set_mode_locked(IslandMode::Idle);
        } else {
            set_mode_locked(IslandMode::Hidden);
        }
        snap = state_;
    }
    if (platform_) {
        platform_->set_text_input_active(false);
        sync_window_bounds(snap);
        platform_->set_animating(true);
        platform_->request_redraw();
    }
}

void AppController::rebuild_spotlight_results_locked() {
    state_.spotlight_results = build_spotlight_results(
        state_.spotlight_query,
        state_.spotlight_scope,
        state_.settings.language,
        state_.is_macos,
        state_.apps,
        spotlight_files_,
        state_.clips,
        28);
    if (state_.spotlight_results.empty()) {
        state_.spotlight_selected_idx = 0;
    } else {
        state_.spotlight_selected_idx = std::max(
            0, std::min(state_.spotlight_selected_idx,
                        static_cast<int>(state_.spotlight_results.size()) - 1));
    }
    state_.spotlight_scroll_y = 0.0f;
    state_.spotlight_visual_scroll_y = 0.0f;
}

void AppController::refresh_spotlight_index(bool force) {
    if (!platform_) return;
    std::string home = platform_->home_dir();
    if (home.empty()) return;
    int64_t now_e = now_epoch();
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (spotlight_scan_inflight_) return;
        if (!force && !spotlight_files_.empty() && (now_e - last_spotlight_scan_epoch_) < 60) {
            return;
        }
        spotlight_scan_inflight_ = true;
        state_.spotlight_indexing = true;
    }
    auto alive = alive_;
    std::thread([this, alive, home]() {
        std::vector<std::string> roots = safe_spotlight_roots(home);
        std::vector<SpotlightFileEntry> entries = scan_safe_user_files(home, 3500, 4);
        if (!alive->load()) return;
        bool redraw = false;
        bool sync_b = false;
        AppState snap;
        {
            std::lock_guard<std::mutex> lock(mu_);
            spotlight_scan_inflight_ = false;
            state_.spotlight_indexing = false;
            spotlight_roots_ = std::move(roots);
            spotlight_files_ = std::move(entries);
            last_spotlight_scan_epoch_ = now_epoch();
            if (state_.mode == IslandMode::Spotlight &&
                (!state_.spotlight_query.empty() || state_.spotlight_scope != SpotlightScope::All)) {
                rebuild_spotlight_results_locked();
                recalc_targets_locked();
                redraw = true;
                sync_b = true;
                snap = state_;
            }
        }
        if (sync_b) sync_window_bounds(snap);
        if (redraw && platform_) platform_->wake_ui();
    }).detach();
}

void AppController::enter_spotlight_mode_locked() {
    set_mode_locked(IslandMode::Spotlight);
    state_.focused_text_field = 11;
    state_.text_input_explicit = true;
    state_.text_select_all = false;
    reset_caret_locked();
    float tw = 682.0f, th = 52.0f, tr = 26.0f;
    compute_target_geometry(state_, tw, th, tr);
    state_.width_spring.snap(tw);
    state_.height_spring.snap(th);
    state_.radius_spring.snap(tr);
    state_.spotlight_phase = SpotlightPhase::SpotlightOpen;
    state_.spotlight_phase_t = 0.0f;
    state_.spotlight_panel_fade = (state_.spotlight_query.empty() && state_.spotlight_scope == SpotlightScope::All) ? 0.0f : 1.0f;
    state_.spotlight_bubble_spring.stiffness = 380.0f;
    state_.spotlight_bubble_spring.damping = 27.0f;
    state_.spotlight_bubble_spring.snap(0.0f);
    state_.spotlight_bubble_spring.target = 1.0f;
    for (int i = 0; i < 4; ++i) {
        state_.spotlight_circle_springs[i].stiffness = 420.0f;
        state_.spotlight_circle_springs[i].damping = 26.5f;
        state_.spotlight_circle_springs[i].snap(0.0f);
        state_.spotlight_circle_springs[i].target = 0.0f;
    }
}

void AppController::begin_spotlight_close_locked() {
    if (state_.mode != IslandMode::Spotlight) return;
    state_.focused_text_field = 0;
    state_.text_input_explicit = false;
    state_.text_select_all = false;
    state_.spotlight_phase = SpotlightPhase::SpotlightClosing;
    state_.spotlight_phase_t = 0.0f;
    state_.hovered = false;
    state_.hovered_action = HitAction::None;
    state_.hovered_param = 0;
}

void AppController::toggle_spotlight() {
    flush_settings_if_dirty();
    AppState snap;
    bool opened = false;
    bool need_sync = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.show_language_onboarding) return;
        if (state_.mode == IslandMode::Spotlight) {
            if (state_.spotlight_phase == SpotlightPhase::SpotlightClosing) {
                // Reverse mid-close seamlessly back into open liquid bloom
                state_.spotlight_phase = SpotlightPhase::SpotlightOpen;
                state_.spotlight_phase_t = 0.15f;
                state_.spotlight_bubble_spring.target = 1.0f;
                for (int i = 0; i < 4; ++i) state_.spotlight_circle_springs[i].target = 1.0f;
                state_.focused_text_field = 11;
                state_.text_input_explicit = true;
                reset_caret_locked();
                opened = true;
            } else {
                begin_spotlight_close_locked();
                opened = false;
            }
            snap = state_;
        } else if (state_.spotlight_phase == SpotlightPhase::TopRetracting) {
            // Cancel opening mid-retract -> bubble top pill back down cleanly
            float cur_p = std::clamp(1.0f - state_.spotlight_phase_t / 0.13f, 0.15f, 0.95f);
            state_.spotlight_phase = SpotlightPhase::TopReemerging;
            state_.spotlight_phase_t = 0.0f;
            state_.top_bubble_spring.snap(cur_p);
            state_.top_bubble_spring.target = 1.0f;
            state_.focused_text_field = 0;
            state_.text_input_explicit = false;
            opened = false;
            snap = state_;
        } else {
            state_.pre_spotlight_mode = (state_.mode == IslandMode::Tucked)
                                            ? IslandMode::Tucked
                                            : IslandMode::Idle;
            state_.spotlight_query.clear();
            state_.spotlight_scope = SpotlightScope::All;
            state_.spotlight_results.clear();
            state_.spotlight_selected_idx = 0;
            state_.spotlight_scroll_y = 0.0f;
            state_.spotlight_visual_scroll_y = 0.0f;
            state_.spotlight_max_scroll_y = 0.0f;
            if (state_.mode == IslandMode::Hidden || state_.mode == IslandMode::Tucked) {
                enter_spotlight_mode_locked();
                need_sync = true;
            } else {
                // Stage 1: Top Island retracts cleanly upward into top bezel, then Stage 2 blooms Spotlight!
                state_.spotlight_phase = SpotlightPhase::TopRetracting;
                state_.spotlight_phase_t = 0.0f;
                state_.hovered = false;
                state_.hover_spring.target = 0.0f;
                state_.hovered_action = HitAction::None;
                state_.hovered_param = 0;
                state_.focused_text_field = 11;
                state_.text_input_explicit = true;
            }
            opened = true;
            snap = state_;
        }
    }
    if (platform_) {
        if (need_sync) sync_window_bounds(snap);
        platform_->set_text_input_active(opened);
        platform_->set_animating(true);
        platform_->request_redraw();
    }
    if (opened) {
        refresh_spotlight_index(false);
    }
}

void AppController::execute_spotlight_index(int index, bool force_reveal) {
    SpotlightResult chosen;
    bool has_item = false;
    std::vector<std::string> roots;
    AppState snap;
    bool do_send_ai = false;
    bool do_capture = false;
    bool do_check_upd = false;
    bool do_mute_toggle = false;
    bool next_muted = false;
    bool do_lock = false;
    bool do_launch_app = false;
    bool do_open_file = false;
    bool do_reveal_file = false;
    bool do_open_url = false;
    bool do_copy_text = false;
    bool do_save_apps = false;
    bool stay_expanded = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (index < 0 || index >= static_cast<int>(state_.spotlight_results.size())) return;
        chosen = state_.spotlight_results[static_cast<size_t>(index)];
        has_item = true;
        roots = spotlight_roots_;
        if (roots.empty() && platform_) {
            roots = safe_spotlight_roots(platform_->home_dir());
            spotlight_roots_ = roots;
        }

        auto close_to_idle = [&]() {
            begin_spotlight_close_locked();
        };

        switch (chosen.kind) {
            case SpotlightItemKind::App:
                for (auto& a : state_.apps) {
                    if (a.path == chosen.payload) {
                        ++a.launch_count;
                        a.last_used_epoch = now_epoch();
                        do_save_apps = true;
                        break;
                    }
                }
                if (do_save_apps) sort_apps_vector(state_.apps);
                do_launch_app = true;
                close_to_idle();
                break;
            case SpotlightItemKind::Folder:
            case SpotlightItemKind::File:
                // Defense-in-depth: re-verify canonical path strictly stays inside safe user roots
                if (is_path_within_safe_roots(chosen.payload, roots)) {
                    if (force_reveal || chosen.is_risky_exec) {
                        do_reveal_file = true;
                    } else {
                        do_open_file = true;
                    }
                }
                close_to_idle();
                break;
            case SpotlightItemKind::Calculator:
            case SpotlightItemKind::Clipboard:
                do_copy_text = true;
                close_to_idle();
                break;
            case SpotlightItemKind::WebSearch:
                if (is_safe_http_url(chosen.payload)) {
                    do_open_url = true;
                }
                close_to_idle();
                break;
            case SpotlightItemKind::AskPikoAi:
                state_.spotlight_phase = SpotlightPhase::None;
                state_.top_bubble_spring.snap(1.0f);
                state_.active_tab = ExpandedTab::Piko;
                state_.chat.input = chosen.payload;
                set_mode_locked(IslandMode::Expanded);
                state_.opened_by_keyboard = true;
                stay_expanded = true;
                do_send_ai = true;
                break;
            case SpotlightItemKind::Action:
                if (chosen.payload.rfind("timer:", 0) == 0) {
                    int mins = std::max(1, std::min(180, std::atoi(chosen.payload.c_str() + 6)));
                    state_.focus.total_sec = mins * 60;
                    state_.focus.remaining_sec = mins * 60;
                    state_.focus.running = true;
                    state_.focus.completed = false;
                    state_.clock_stopwatch_mode = false;
                    update_focus_done_at_locked();
                    close_to_idle();
                } else if (chosen.payload == "stopwatch") {
                    state_.stopwatch.running = !state_.stopwatch.running;
                    if (state_.stopwatch.running) state_.clock_stopwatch_mode = true;
                    close_to_idle();
                } else if (chosen.payload == "mute") {
                    state_.system_muted = !state_.system_muted;
                    state_.volume_spring.target = state_.system_muted ? 0.0f : state_.system_volume;
                    next_muted = state_.system_muted;
                    do_mute_toggle = true;
                    close_to_idle();
                } else if (chosen.payload == "lock") {
                    do_lock = true;
                    close_to_idle();
                } else if (chosen.payload == "check_updates") {
                    state_.spotlight_phase = SpotlightPhase::None;
                    state_.top_bubble_spring.snap(1.0f);
                    state_.active_tab = ExpandedTab::Settings;
                    state_.settings_tab = SettingsTab::General;
                    set_mode_locked(IslandMode::Expanded);
                    state_.opened_by_keyboard = true;
                    stay_expanded = true;
                    do_check_upd = true;
                } else if (chosen.payload == "capture_screen") {
                    state_.spotlight_phase = SpotlightPhase::None;
                    state_.top_bubble_spring.snap(1.0f);
                    set_mode_locked(IslandMode::Idle);
                    do_capture = true;
                } else if (chosen.payload.rfind("tab:", 0) == 0) {
                    state_.spotlight_phase = SpotlightPhase::None;
                    state_.top_bubble_spring.snap(1.0f);
                    std::string tn = chosen.payload.substr(4);
                    if (tn == "mail") state_.active_tab = ExpandedTab::Mail;
                    else if (tn == "music") state_.active_tab = ExpandedTab::Music;
                    else if (tn == "weather") state_.active_tab = ExpandedTab::Weather;
                    else if (tn == "calendar") state_.active_tab = ExpandedTab::Calendar;
                    else if (tn == "tray") state_.active_tab = ExpandedTab::Tray;
                    else if (tn == "settings") state_.active_tab = ExpandedTab::Settings;
                    set_mode_locked(IslandMode::Expanded);
                    state_.opened_by_keyboard = true;
                    stay_expanded = true;
                } else {
                    close_to_idle();
                }
                break;
        }
        snap = state_;
    }

    if (!has_item || !platform_) return;
    if (do_save_apps) save_apps(platform_->config_dir(), snap.apps);
    platform_->set_text_input_active(stay_expanded && do_send_ai);
    if (stay_expanded || do_capture) sync_window_bounds(snap);
    platform_->set_animating(true);
    platform_->request_redraw();

    if (do_launch_app) platform_->launch_application(chosen.payload);
    else if (do_open_file) platform_->open_file_safely(chosen.payload);
    else if (do_reveal_file) platform_->reveal_file(chosen.payload);
    else if (do_copy_text) platform_->set_clipboard_text(chosen.payload);
    else if (do_open_url) platform_->open_url(chosen.payload);
    else if (do_mute_toggle) platform_->set_system_mute(next_muted);
    else if (do_lock) platform_->lock_screen();
    else if (do_send_ai) send_chat_request();
    else if (do_check_upd) check_for_updates(true);
    else if (do_capture) start_screen_qa_capture(Point{-10000.0f, -10000.0f}, true);
}

void AppController::open_settings() {
    flush_settings_if_dirty();
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.spotlight_phase = SpotlightPhase::None;
        state_.top_bubble_spring.snap(1.0f);
        refresh_hotkey_status_locked();
        state_.active_tab = ExpandedTab::Settings;
        set_mode_locked(IslandMode::Expanded);
        state_.opened_by_keyboard = true;
        snap = state_;
    }
    sync_window_bounds(snap);
    if (platform_) {
        platform_->set_animating(true);
        platform_->request_redraw();
    }
}

void AppController::refresh_weather() {
    std::string city;
    {
        std::lock_guard<std::mutex> lock(mu_);
        city = state_.settings.weather_city;
    }
    start_weather_fetch(city);
}

void AppController::refresh_media(bool request_permission) {
    if (!platform_) return;
    float vol = 0.5f;
    bool muted = false;
    if (platform_->get_system_volume(vol, muted)) {
        std::lock_guard<std::mutex> lock(mu_);
        if (!state_.dragging_volume_slider) {
            float cv = std::max(0.0f, std::min(1.0f, vol));
            state_.system_volume = cv;
            state_.system_muted = muted;
            state_.system_volume_valid = true;
            state_.volume_spring.target = muted ? 0.0f : cv;
        }
    }
    auto alive = alive_;
    platform_->query_media_async(request_permission, [this, alive](MediaInfo m) {
        if (!alive->load()) return;
        on_media_update(m);
        if (platform_) platform_->wake_ui();
    });
}

void AppController::refresh_apps() {
    if (!platform_) return;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.apps_loading = true;
    }
    auto alive = alive_;
    std::string cfg_dir = platform_->config_dir();
    platform_->discover_most_used_apps_async([this, alive, cfg_dir](std::vector<AppEntry> discovered) {
        if (!alive->load()) return;
        std::vector<AppEntry> to_save;
        {
            std::lock_guard<std::mutex> lock(mu_);
            state_.apps_loading = false;
            merge_discovered_apps_locked(discovered);
            to_save = state_.apps;
        }
        save_apps(cfg_dir, to_save);
        if (platform_) platform_->wake_ui();
    });
}

void AppController::refresh_gmail() {
    if (!platform_) return;
    std::string email;
    std::string pass;
    Language lang = Language::EN;
    bool offline = false;
    uint64_t req_gen = 0;
    {
        std::lock_guard<std::mutex> lock(mu_);
        lang = state_.settings.language;
        email = sanitize_single_line(state_.settings.gmail_email, false);
        pass = sanitize_single_line(state_.settings.gmail_app_password, true);
        if (email.empty() || pass.empty()) {
            state_.mail.configured = false;
            state_.mail.connected = false;
            state_.mail.loading = false;
            return;
        }
        state_.mail.configured = true;
        state_.mail.account_email = email;
        if (!state_.is_online) {
            state_.mail.loading = false;
            offline = true;
        } else {
            req_gen = ++gmail_req_gen_;
            state_.mail.loading = true;
            state_.mail.error.clear();
            last_gmail_fetch_epoch_ = now_epoch();
        }
    }
    if (offline) {
        platform_->request_redraw();
        return;
    }
    if (platform_) platform_->set_animating(true);

    auto alive = alive_;
    platform_->fetch_gmail_counts_async(email, pass, [this, alive, email, lang, req_gen](GmailFetchResult res) {
        if (!alive->load()) return;
        bool pop_alert = false;
        bool trigger_queued_refresh = false;
        AppState snap;
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (req_gen != gmail_req_gen_) {
                return;
            }
            std::string cur_email = sanitize_single_line(state_.settings.gmail_email, false);
            if (cur_email != email && !cur_email.empty()) {
                state_.mail.loading = false;
                gmail_pending_refresh_ = false;
                return;
            }
            state_.mail.loading = false;
            if (gmail_pending_refresh_ && state_.is_online && state_.mail.configured) {
                gmail_pending_refresh_ = false;
                trigger_queued_refresh = true;
            }
            if (res.ok) {
                auto make_mail_key = [](const MailMessage& m) -> std::string {
                    if (!m.thread_id_hex.empty()) return "t:" + m.thread_id_hex;
                    if (!m.message_id.empty()) return "m:" + m.message_id;
                    return "s:" + m.sender_email + "|" + m.subject + "|" + std::to_string(m.timestamp_epoch);
                };

                std::string prev_top = state_.mail.recent.empty()
                                           ? ""
                                           : (state_.mail.recent[0].thread_id_hex + "|" + state_.mail.recent[0].message_id);
                state_.mail.connected = true;
                state_.mail.unread_count = std::max(0, res.unread_count);
                state_.mail.today_unread = std::max(0, res.today_unread);
                state_.mail.starred_count = std::max(0, res.starred_count);
                state_.mail.recent = std::move(res.recent);
                std::string new_top = state_.mail.recent.empty()
                                          ? ""
                                          : (state_.mail.recent[0].thread_id_hex + "|" + state_.mail.recent[0].message_id);
                if (new_top != prev_top) {
                    state_.mail.scroll_y = 0.0f;
                    state_.mail.visual_scroll_y = 0.0f;
                }
                state_.mail.checked_at = state_.clock_text;
                state_.mail.error.clear();

                if (last_seen_mail_account_ != email) {
                    gmail_baseline_ready_ = false;
                    seen_mail_keys_.clear();
                    last_seen_mail_account_ = email;
                }

                std::string top_key = state_.mail.recent.empty() ? "" : make_mail_key(state_.mail.recent[0]);
                if (!gmail_baseline_ready_) {
                    gmail_baseline_ready_ = true;
                    last_seen_mail_key_ = top_key;
                    last_seen_unread_count_ = state_.mail.unread_count;
                    for (const auto& m : state_.mail.recent) {
                        std::string k = make_mail_key(m);
                        if (!k.empty()) seen_mail_keys_.insert(std::move(k));
                    }
                } else {
                    int delta_unread = state_.mail.unread_count - std::max(0, last_seen_unread_count_);
                    bool top_unseen = (!top_key.empty() && top_key != last_seen_mail_key_ &&
                                       seen_mail_keys_.find(top_key) == seen_mail_keys_.end());
                    bool top_is_unread = (!state_.mail.recent.empty() && state_.mail.recent[0].unread);
                    bool has_new_mail = (top_unseen && (top_is_unread || delta_unread > 0)) || (delta_unread > 0);

                    last_seen_mail_key_ = top_key;
                    last_seen_unread_count_ = state_.mail.unread_count;
                    for (const auto& m : state_.mail.recent) {
                        std::string k = make_mail_key(m);
                        if (!k.empty()) seen_mail_keys_.insert(std::move(k));
                    }
                    if (seen_mail_keys_.size() > 256) {
                        seen_mail_keys_.clear();
                        for (const auto& m : state_.mail.recent) {
                            std::string k = make_mail_key(m);
                            if (!k.empty()) seen_mail_keys_.insert(std::move(k));
                        }
                    }

                    if (has_new_mail && !state_.settings.quiet_mode && !state_.hidden_by_game &&
                        (state_.mode == IslandMode::Idle ||
                         state_.mode == IslandMode::Tucked ||
                         state_.mode == IslandMode::MailAlert)) {
                        MailMessage alert_msg;
                        bool found_msg = false;
                        for (const auto& m : state_.mail.recent) {
                            if (m.unread) {
                                alert_msg = m;
                                found_msg = true;
                                break;
                            }
                        }
                        if (!found_msg && !state_.mail.recent.empty()) {
                            alert_msg = state_.mail.recent[0];
                            found_msg = true;
                        }
                        if (!found_msg) {
                            alert_msg.sender_name = "Gmail";
                            alert_msg.subject = (lang == Language::TR)
                                                    ? (std::to_string(std::max(1, delta_unread)) + " yeni okunmamış e-posta")
                                                    : (std::to_string(std::max(1, delta_unread)) + " new unread email");
                            alert_msg.unread = true;
                        }
                        if (state_.mode != IslandMode::MailAlert) {
                            state_.pre_mail_alert_mode = (state_.mode == IslandMode::Tucked)
                                                             ? IslandMode::Tucked
                                                             : IslandMode::Idle;
                        }
                        state_.mail_alert_msg = std::move(alert_msg);
                        state_.mail_alert_active = true;
                        state_.mail_alert_duration = 8.0;
                        state_.mail_alert_ttl = 8.0;
                        state_.mail_alert_extra_count = std::max(0, delta_unread - 1);
                        state_.glow_green_mix = 0.0f;
                        state_.glow_spring.target = 0.85f;
                        set_mode_locked(IslandMode::MailAlert);
                        pop_alert = true;
                        snap = state_;
                    }
                }
            } else {
                state_.mail.connected = false;
                state_.mail.error = map_gmail_error_message(res.error, lang);
            }
        }
        if (pop_alert) {
            sync_window_bounds(snap);
            if (platform_) {
                if (!snap.settings.quiet_mode) platform_->play_sound(SoundKind::Done);
                platform_->set_animating(true);
                platform_->request_redraw();
            }
        } else if (platform_) {
            platform_->wake_ui();
        }
        if (trigger_queued_refresh) {
            refresh_gmail();
        }
    });
}

void AppController::check_for_updates(bool manual) {
    if (!platform_) return;
    bool offline_bail = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (update_check_inflight_) return;
        if (!state_.is_online) {
            if (manual) {
                state_.update.check_state = UpdateCheckState::Offline;
                offline_bail = true;
            } else {
                return;
            }
        } else {
            update_check_inflight_ = true;
            if (manual) {
                state_.update.check_state = UpdateCheckState::Checking;
            }
        }
    }
    if (offline_bail) {
        platform_->request_redraw();
        return;
    }
    if (manual) {
        platform_->request_redraw();
    }
    auto alive = alive_;
    std::map<std::string, std::string> headers = {
        {"Accept", "application/vnd.github+json"},
        {"User-Agent", std::string("Piko-Island/") + kAppVersion}
    };
    platform_->http_get_async(
        "https://api.github.com/repos/PNGus2450/Piko-Island/releases/latest",
        headers,
        [this, alive, manual](HttpResponse resp) {
            if (!alive->load()) return;
            bool pop_alert = false;
            bool play_manual_chime = false;
            AppState snap;
            {
                std::lock_guard<std::mutex> lock(mu_);
                update_check_inflight_ = false;
                if (resp.status == 200 && !resp.body.empty()) {
                    UpdateInfo info;
                    if (parse_github_latest_release(resp.body, kAppVersion, info)) {
                        info.check_state = UpdateCheckState::UpdateAvailable;
                        state_.update = info;
                        bool already_alerted = (last_alerted_update_tag_ == info.version_tag);
                        if (!manual &&
                            !already_alerted &&
                            !state_.settings.quiet_mode &&
                            !state_.hidden_by_game &&
                            !state_.show_language_onboarding &&
                            (state_.mode == IslandMode::Idle || state_.mode == IslandMode::Tucked)) {
                            last_alerted_update_tag_ = info.version_tag;
                            state_.pre_update_alert_mode = (state_.mode == IslandMode::Tucked)
                                                               ? IslandMode::Tucked
                                                               : IslandMode::Idle;
                            state_.update_alert_active = true;
                            state_.update_alert_duration = 10.0;
                            state_.update_alert_ttl = 10.0;
                            state_.glow_green_mix = 0.0f;
                            state_.glow_spring.target = 0.85f;
                            set_mode_locked(IslandMode::UpdateAlert);
                            pop_alert = true;
                            snap = state_;
                        } else if (manual && !state_.settings.quiet_mode) {
                            play_manual_chime = true;
                        }
                    } else {
                        Json j;
                        if (Json::parse(resp.body, j) && j.is_object()) {
                            state_.update.available = false;
                            state_.update.version_tag.clear();
                            state_.update.release_title.clear();
                            state_.update.release_url.clear();
                            state_.update.check_state = UpdateCheckState::UpToDate;
                        } else if (manual) {
                            state_.update.check_state = UpdateCheckState::Error;
                        }
                    }
                } else if (manual) {
                    state_.update.check_state = state_.is_online ? UpdateCheckState::Error : UpdateCheckState::Offline;
                }
            }
            if (pop_alert) {
                sync_window_bounds(snap);
                if (platform_) {
                    if (!snap.settings.quiet_mode) platform_->play_sound(SoundKind::Done);
                    platform_->set_animating(true);
                    platform_->request_redraw();
                }
            } else if (platform_) {
                if (play_manual_chime) platform_->play_sound(SoundKind::Done);
                platform_->wake_ui();
            }
        });
}

bool AppController::is_recording_hotkey() const {
    std::lock_guard<std::mutex> lock(mu_);
    return state_.recording_hotkey_id > 0;
}

void AppController::on_hotkey_record_key(uint32_t mods, uint32_t vk) {
    bool changed = false;
    bool need_text_off = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (state_.recording_hotkey_id <= 0) return;
        if (vk == 0x1Bu) { // Escape cancels recording
            state_.recording_hotkey_id = 0;
            need_text_off = true;
            changed = true;
        } else {
            // Ignore standalone modifier keys (Shift, Ctrl, Alt, Win/Cmd)
            if (vk == 0x10u || vk == 0x11u || vk == 0x12u || vk == 0x5Bu || vk == 0x5Cu ||
                vk == 0xA0u || vk == 0xA1u || vk == 0xA2u || vk == 0xA3u || vk == 0xA4u || vk == 0xA5u) {
                return;
            }
            if (mods == 0) return; // Require at least one modifier for global hotkey safety
            bool valid_vk = (vk == 0x20u) || (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') ||
                            (vk >= 0x70u && vk <= 0x7Bu) || (vk == 0x09u) || (vk == 0xC0u);
            if (!valid_vk) return;
            state_.confirm_hotkey_id = state_.recording_hotkey_id;
            state_.confirm_hotkey_binding = HotkeyBinding{mods, vk};
            state_.recording_hotkey_id = 0;
            state_.confirm_hotkey_open = true;
            need_text_off = true;
            changed = true;
        }
    }
    if (need_text_off && platform_) platform_->set_text_input_active(false);
    if (changed && platform_) platform_->request_redraw();
}

void AppController::on_gmail_idle_signal(const std::string& raw_fetch) {
    bool should_poll = false;
    bool pop_alert = false;
    AppState snap;

    std::vector<MailMessage> instant_msgs;
    if (!raw_fetch.empty()) {
        instant_msgs = parse_imap_fetch_messages(raw_fetch, 1);
    }

    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!state_.is_online || !state_.mail.configured) return;

        auto make_mail_key = [](const MailMessage& m) -> std::string {
            if (!m.thread_id_hex.empty()) return "t:" + m.thread_id_hex;
            if (!m.message_id.empty()) return "m:" + m.message_id;
            return "s:" + m.sender_email + "|" + m.subject + "|" + std::to_string(m.timestamp_epoch);
        };

        if (!instant_msgs.empty()) {
            const MailMessage& msg = instant_msgs.front();
            std::string key = make_mail_key(msg);
            bool already_seen = (!key.empty() && (key == last_seen_mail_key_ ||
                                                  seen_mail_keys_.find(key) != seen_mail_keys_.end()));
            if (!already_seen) {
                for (const auto& existing : state_.mail.recent) {
                    if (make_mail_key(existing) == key) {
                        already_seen = true;
                        break;
                    }
                }
            }
            if (!already_seen && msg.unread) {
                gmail_baseline_ready_ = true;
                last_seen_mail_key_ = key;
                if (!key.empty()) seen_mail_keys_.insert(key);
                state_.mail.connected = true;
                state_.mail.unread_count = std::max(0, state_.mail.unread_count) + 1;
                state_.mail.today_unread = std::max(0, state_.mail.today_unread) + 1;
                last_seen_unread_count_ = state_.mail.unread_count;
                state_.mail.recent.insert(state_.mail.recent.begin(), msg);
                if (state_.mail.recent.size() > 10) state_.mail.recent.resize(10);
                state_.mail.scroll_y = 0.0f;
                state_.mail.visual_scroll_y = 0.0f;
                state_.mail.checked_at = state_.clock_text;
                state_.mail.error.clear();

                if (!state_.settings.quiet_mode && !state_.hidden_by_game &&
                    (state_.mode == IslandMode::Idle ||
                     state_.mode == IslandMode::Tucked ||
                     state_.mode == IslandMode::MailAlert)) {
                    if (state_.mode != IslandMode::MailAlert) {
                        state_.pre_mail_alert_mode = (state_.mode == IslandMode::Tucked)
                                                         ? IslandMode::Tucked
                                                         : IslandMode::Idle;
                        state_.mail_alert_extra_count = 0;
                    } else {
                        state_.mail_alert_extra_count += 1;
                    }
                    state_.mail_alert_msg = msg;
                    state_.mail_alert_active = true;
                    state_.mail_alert_duration = 8.0;
                    state_.mail_alert_ttl = 8.0;
                    state_.glow_green_mix = 0.0f;
                    state_.glow_spring.target = 0.85f;
                    set_mode_locked(IslandMode::MailAlert);
                    pop_alert = true;
                    snap = state_;
                }
            }
        }

        gmail_tick_acc_ = 0;
        if (!state_.mail.loading) {
            should_poll = true;
        } else {
            gmail_pending_refresh_ = true;
        }
    }

    if (pop_alert) {
        sync_window_bounds(snap);
        if (platform_) {
            if (!snap.settings.quiet_mode) platform_->play_sound(SoundKind::Done);
            platform_->set_animating(true);
            platform_->request_redraw();
        }
    }
    if (should_poll) {
        refresh_gmail();
    }
}

void AppController::sync_gmail_idle_watcher() {
    if (!platform_) return;
    std::string em, pw;
    bool active = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        em = sanitize_single_line(state_.settings.gmail_email, false);
        pw = sanitize_single_line(state_.settings.gmail_app_password, true);
        active = (!em.empty() && !pw.empty());
    }
    if (!active) {
        platform_->stop_gmail_idle_watcher();
        return;
    }
    auto alive = alive_;
    platform_->start_gmail_idle_watcher(em, pw, [this, alive](std::string raw_fetch) {
        if (!alive->load()) return;
        on_gmail_idle_signal(raw_fetch);
    });
}

void AppController::start_tray_internet_upload(const std::string& file_path) {
    if (!platform_ || file_path.empty()) return;
    Language lang = Language::EN;
    {
        std::lock_guard<std::mutex> lock(mu_);
        lang = state_.settings.language;
        stop_tray_qr_server_locked();
        state_.tray.qr_internet_mode = true;
        state_.tray.qr_uploading = true;
        state_.tray.qr_error.clear();
        state_.tray.qr_internet_url.clear();
    }
    platform_->set_animating(true);
    platform_->request_redraw();
    auto alive = alive_;
    platform_->upload_temp_file_async(file_path, [this, alive, file_path, lang](bool ok, std::string url, std::string err) {
        if (!alive->load()) return;
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (state_.tray.file_path != file_path) return;
            state_.tray.qr_uploading = false;
            if (ok && !url.empty()) {
                QrMatrix qr = encode_qr_text(url);
                state_.tray.qr_internet_url = url;
                state_.tray.qr_url = url;
                state_.tray.qr_active = true;
                state_.tray.qr_error.clear();
                if (qr.valid()) {
                    state_.tray.qr_size = qr.size;
                    state_.tray.qr_modules = std::move(qr.modules);
                } else {
                    state_.tray.qr_size = 0;
                    state_.tray.qr_modules.clear();
                    state_.tray.qr_error = (lang == Language::TR) ? "Link QR için çok uzun." : "URL too long for QR.";
                }
            } else {
                state_.tray.qr_active = false;
                state_.tray.qr_error = err.empty()
                                           ? ((lang == Language::TR) ? "Farklı ağ yüklemesi başarısız." : "Upload failed.")
                                           : err;
            }
        }
        if (platform_) platform_->wake_ui();
    });
}

AppState AppController::snapshot() {
    std::lock_guard<std::mutex> lock(mu_);
    return state_;
}

void AppController::handle_hit_action(const HitRegion& hit) {
    bool need_sync = false;
    bool need_anim = false;
    bool need_redraw = false;
    bool need_save = false;
    bool need_save_events = false;
    bool need_save_apps = false;
    bool need_save_chats = false;
    std::vector<ChatSession> save_chats_copy;
    int save_chat_active = 0;
    bool need_text = false;
    bool need_text_val = false;

    std::string cmd_media;
    bool has_seek_abs = false;
    double seek_abs_sec = 0.0;
    bool has_seek_delta = false;
    double seek_delta_sec = 0.0;
    bool do_set_mute = false;
    bool set_mute_val = false;
    bool do_set_vol = false;
    float set_vol_val = 0.0f;
    std::string copy_clip_text;
    std::string open_url_str;
    std::string reveal_path_str;
    std::string launch_app_path;
    bool do_weather = false;
    std::string weather_city;
    bool do_capture = false;
    bool do_send_chat = false;
    bool do_test_ai = false;
    bool do_check_updates = false;
    bool do_open_spotlight = false;
    bool do_exec_spotlight = false;
    int exec_spotlight_idx = -1;
    bool exec_spotlight_reveal = false;
    bool do_refresh_gmail = false;
    bool do_refresh_apps = false;
    bool do_pick_app = false;
    bool do_pick_tray_file = false;
    bool do_send_tray_email = false;
    bool do_upload_tray_internet = false;
    bool do_update_hotkeys = false;
    bool do_sync_gmail_idle = false;
    std::string tray_from_email;
    std::string tray_app_pass;
    std::string tray_to_email;
    std::string tray_file_path;
    std::string tray_file_name;
    bool do_refresh_media = false;
    bool media_req_perm = false;
    bool media_prev_playing = false;
    bool media_was_browser = false;
    bool do_req_ax = false;
    bool do_poll_hw = false;
    bool do_quit = false;
    bool set_login = false;
    bool login_val = false;
    AppState snap;

    {
        std::lock_guard<std::mutex> lock(mu_);
        bool is_tr = (state_.settings.language == Language::TR);
        state_.text_select_all = false;

        switch (hit.action) {
            case HitAction::None:
                break;
            case HitAction::ExpandIsland:
                set_mode_locked(IslandMode::Expanded);
                if (state_.active_tab == ExpandedTab::Music || state_.active_tab == ExpandedTab::Home) {
                    do_refresh_media = true;
                } else if (state_.active_tab == ExpandedTab::Mail && state_.is_online && state_.mail.configured &&
                           !state_.mail.loading && (!state_.mail.connected || (now_epoch() - last_gmail_fetch_epoch_) >= 30)) {
                    do_refresh_gmail = true;
                }
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::CollapseIsland:
                state_.calendar_adding_event = false;
                state_.hovered = false;
                state_.hover_spring.target = 0.0f;
                state_.hover_reopen_cooldown = 0.35;
                if (settings_dirty_) { need_save = true; settings_dirty_ = false; }
                set_mode_locked(IslandMode::Idle);
                need_sync = true; need_anim = true; need_redraw = true;
                need_text = true; need_text_val = false;
                break;
            case HitAction::UntuckIsland:
                set_mode_locked(IslandMode::Idle);
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::TuckIsland:
                if (settings_dirty_) { need_save = true; settings_dirty_ = false; }
                set_mode_locked(IslandMode::Tucked);
                need_sync = true; need_anim = true; need_redraw = true;
                need_text = true; need_text_val = false;
                break;
            case HitAction::HideIsland:
                if (settings_dirty_) { need_save = true; settings_dirty_ = false; }
                set_mode_locked(IslandMode::Hidden);
                need_sync = true; need_anim = true; need_redraw = true;
                need_text = true; need_text_val = false;
                break;
            case HitAction::QuitApp:
                do_quit = true;
                break;
            case HitAction::SelectTab: {
                ExpandedTab target_tab = static_cast<ExpandedTab>(std::max(0, std::min(11, hit.param)));
                if (target_tab == ExpandedTab::Modes) {
                    target_tab = ExpandedTab::Settings;
                    state_.settings_tab = SettingsTab::General;
                }
                if (state_.dock_reorder_mode && target_tab != ExpandedTab::Settings) {
                    break;
                }
                if (settings_dirty_) { need_save = true; settings_dirty_ = false; }
                state_.lang_dropdown_open = false;
                state_.open_size_dropdown = -1;
                state_.recording_hotkey_id = 0;
                state_.confirm_hotkey_open = false;
                bool prev_expanded = (state_.mode == IslandMode::Expanded);
                bool tab_changed = (state_.active_tab != target_tab);
                bool entering_mail = (target_tab == ExpandedTab::Mail) &&
                                     (state_.active_tab != ExpandedTab::Mail || !prev_expanded);
                state_.active_tab = target_tab;
                if (entering_mail) {
                    state_.mail.scroll_y = 0.0f;
                    state_.mail.visual_scroll_y = 0.0f;
                }
                if (target_tab == ExpandedTab::Settings) {
                    refresh_hotkey_status_locked();
                } else if (target_tab == ExpandedTab::Music || target_tab == ExpandedTab::Home) {
                    do_refresh_media = true;
                } else if (target_tab == ExpandedTab::Apps && state_.apps.empty() && !state_.apps_loading) {
                    do_refresh_apps = true;
                } else if (target_tab == ExpandedTab::Mail && state_.is_online && state_.mail.configured && !state_.mail.loading &&
                           (!state_.mail.connected || (now_epoch() - last_gmail_fetch_epoch_) >= 30)) {
                    do_refresh_gmail = true;
                } else if (target_tab == ExpandedTab::Weather && state_.is_online && state_.settings.weather_enabled &&
                           !state_.weather.loading && (!state_.weather.loaded || state_.weather.daily.empty())) {
                    do_weather = true;
                    weather_city = state_.settings.weather_city;
                }
                state_.focused_text_field = (target_tab == ExpandedTab::Piko) ? 4 : 0;
                state_.text_input_explicit = false;
                if (target_tab == ExpandedTab::Piko) {
                    reset_caret_locked();
                    ensure_chat_session_locked();
                    if (state_.chat_sessions[state_.active_chat_index].unread_reply) {
                        state_.chat_sessions[state_.active_chat_index].unread_reply = false;
                    }
                }
                need_text = true;
                need_text_val = (state_.focused_text_field != 0);
                set_mode_locked(IslandMode::Expanded);
                if (prev_expanded && !tab_changed) {
                    state_.tab_switch_fade = 1.0f;
                }
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::SplitMusicBubble:
                state_.active_tab = ExpandedTab::Music;
                state_.hovering_split_music = false;
                do_refresh_media = true;
                set_mode_locked(IslandMode::Expanded);
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::SelectHomeLook: {
                int idx = std::max(0, std::min(kHomeLookCount - 1, hit.param));
                state_.settings.home_look = static_cast<HomeLook>(idx);
                need_save = true;
                if (state_.settings.home_look == HomeLook::Orbit) need_anim = true;
                need_redraw = true;
                break;
            }
            case HitAction::SelectGlassTheme: {
                int idx = std::max(0, std::min(kGlassThemeCount - 1, hit.param));
                state_.settings.glass_theme = static_cast<GlassTheme>(idx);
                need_save = true; need_sync = true; need_redraw = true;
                break;
            }
            case HitAction::ToggleHwSetting: {
                switch (hit.param) {
                    case 0: state_.settings.hw_show_island = !state_.settings.hw_show_island; break;
                    case 1: state_.settings.hw_show_cpu_usage = !state_.settings.hw_show_cpu_usage; break;
                    case 2: state_.settings.hw_show_cpu_temp = false; break;
                    case 3: state_.settings.hw_show_gpu_usage = !state_.settings.hw_show_gpu_usage; break;
                    case 4: state_.settings.hw_show_gpu_temp = !state_.settings.hw_show_gpu_temp; break;
                    case 5: state_.settings.hw_on_left = false; break;
                    case 6: state_.settings.hw_on_left = true; break;
                    default: break;
                }
                do_poll_hw = true;
                recalc_targets_locked();
                need_save = true; need_sync = true; need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::OpenHardwareSettings:
                state_.active_tab = ExpandedTab::Settings;
                state_.settings_tab = SettingsTab::Hardware;
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                do_poll_hw = true;
                set_mode_locked(IslandMode::Expanded);
                need_text = true; need_text_val = false;
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::PokeMascot: {
                double now_s = elapsed_sec_;
                poke_times_.push_back(now_s);
                while (!poke_times_.empty() && (now_s - poke_times_.front()) > 2.5) {
                    poke_times_.erase(poke_times_.begin());
                }
                if (poke_times_.size() >= 4) {
                    poke_times_.clear();
                    state_.mood = MascotMood::Dizzy;
                    state_.dizzy_ttl = 3.5;
                    state_.wink_ttl = 0.0;
                } else {
                    static constexpr MascotMood kCycle[4] = {
                        MascotMood::Wink, MascotMood::Surprised, MascotMood::Laugh, MascotMood::InLove
                    };
                    state_.mood = kCycle[(poke_times_.size() - 1) % 4];
                    state_.wink_ttl = 1.3;
                }
                need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::LaunchApp: {
                int idx = 0;
                for (auto& app : state_.apps) {
                    if (app.hidden) continue;
                    if (idx == hit.param) {
                        launch_app_path = app.path;
                        ++app.launch_count;
                        app.last_used_epoch = now_epoch();
                        sort_apps_vector(state_.apps);
                        need_save_apps = true;
                        state_.hover_reopen_cooldown = 0.35;
                        set_mode_locked(IslandMode::Idle);
                        need_sync = true; need_anim = true; need_redraw = true;
                        break;
                    }
                    ++idx;
                }
                break;
            }
            case HitAction::TogglePinApp: {
                int idx = 0;
                for (auto& app : state_.apps) {
                    if (app.hidden) continue;
                    if (idx == hit.param) {
                        app.pinned = !app.pinned;
                        sort_apps_vector(state_.apps);
                        need_save_apps = true; need_redraw = true;
                        break;
                    }
                    ++idx;
                }
                break;
            }
            case HitAction::HideApp: {
                int idx = 0;
                for (auto& app : state_.apps) {
                    if (app.hidden) continue;
                    if (idx == hit.param) {
                        app.hidden = true;
                        app.pinned = false;
                        need_save_apps = true; need_redraw = true;
                        break;
                    }
                    ++idx;
                }
                break;
            }
            case HitAction::AddAppPicker:
                do_pick_app = true;
                break;
            case HitAction::ToggleSound:
                state_.settings.sound_enabled = false;
                need_save = true; need_redraw = true;
                break;
            case HitAction::ToggleQuiet:
                state_.settings.quiet_mode = !state_.settings.quiet_mode;
                need_save = true; need_redraw = true;
                break;
            case HitAction::ToggleHideInGames:
                state_.settings.hide_in_games = !state_.settings.hide_in_games;
                need_save = true; need_redraw = true;
                break;
            case HitAction::ToggleHoverExpand:
                state_.settings.hover_to_expand = !state_.settings.hover_to_expand;
                need_save = true; need_redraw = true;
                break;
            case HitAction::MediaPrev:
                if (state_.media.active) {
                    cmd_media = "prev";
                    media_prev_playing = state_.media.playing;
                    media_was_browser = state_.media.is_browser;
                    state_.media.control_error.clear();
                    media_cmd_refresh_ttl_ = 0.55;
                    need_anim = true;
                    if (state_.is_macos && platform_) {
                        state_.media.control_needs_accessibility = !platform_->media_control_trusted();
                    }
                }
                break;
            case HitAction::MediaPlayPause:
                if (state_.media.active) {
                    cmd_media = "playpause";
                    media_prev_playing = state_.media.playing;
                    media_was_browser = state_.media.is_browser;
                    state_.media.control_error.clear();
                    if (state_.media.is_browser) {
                        state_.media.playing = !state_.media.playing;
                        need_redraw = true;
                    }
                    if (state_.is_macos && platform_) {
                        state_.media.control_needs_accessibility = !platform_->media_control_trusted();
                    }
                    media_cmd_refresh_ttl_ = 0.55;
                    need_anim = true;
                } else {
                    do_refresh_media = true;
                }
                break;
            case HitAction::MediaNext:
                if (state_.media.active) {
                    cmd_media = "next";
                    media_prev_playing = state_.media.playing;
                    media_was_browser = state_.media.is_browser;
                    state_.media.control_error.clear();
                    media_cmd_refresh_ttl_ = 0.55;
                    need_anim = true;
                    if (state_.is_macos && platform_) {
                        state_.media.control_needs_accessibility = !platform_->media_control_trusted();
                    }
                }
                break;
            case HitAction::MediaSeekBack:
            case HitAction::MediaSeekForward:
                break;
            case HitAction::MediaSeekTo:
                if (state_.media.active && state_.media.duration_sec > 1.0) {
                    float frac = std::max(0.0f, std::min(1.0f, hit.param / 1000.0f));
                    double target = static_cast<double>(frac) * state_.media.duration_sec;
                    has_seek_abs = true;
                    seek_abs_sec = target;
                    state_.media.elapsed_sec = target;
                    state_.music_thumb_spring.target = frac;
                    state_.media.control_error.clear();
                    media_seek_lock_ttl_ = 1.6;
                    media_cmd_refresh_ttl_ = 1.8;
                    need_anim = true;
                    need_redraw = true;
                }
                break;
            case HitAction::MediaRequestPermission:
                do_refresh_media = true;
                media_req_perm = true;
                break;
            case HitAction::MediaRequestAccessibility:
                do_req_ax = true;
                break;
            case HitAction::OpenAutomationSettings:
                if (state_.is_macos) {
                    open_url_str = "x-apple.systempreferences:com.apple.preference.security?Privacy_Automation";
                }
                break;
            case HitAction::ClockSelectMode:
                state_.clock_stopwatch_mode = (hit.param == 1);
                need_redraw = true;
                break;
            case HitAction::FocusToggle:
                if (state_.focus.remaining_sec <= 0) {
                    state_.focus.remaining_sec = state_.focus.total_sec;
                }
                state_.focus.running = !state_.focus.running;
                state_.focus.completed = false;
                update_focus_done_at_locked();
                recalc_targets_locked();
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::FocusStop:
                state_.focus.running = false;
                state_.focus.completed = false;
                state_.focus.remaining_sec = state_.focus.total_sec;
                update_focus_done_at_locked();
                recalc_targets_locked();
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::FocusAdd5Min:
                state_.focus.total_sec += 5 * 60;
                state_.focus.remaining_sec += 5 * 60;
                update_focus_done_at_locked();
                need_redraw = true;
                break;
            case HitAction::FocusSelectPreset: {
                int idx = std::max(0, std::min(4, hit.param));
                state_.focus.preset_index = idx;
                state_.focus.total_sec = kFocusPresetsSec[idx];
                state_.focus.remaining_sec = state_.focus.total_sec;
                state_.focus.running = false;
                state_.focus.completed = false;
                update_focus_done_at_locked();
                recalc_targets_locked();
                need_sync = true; need_redraw = true;
                break;
            }
            case HitAction::StopwatchToggle:
                state_.stopwatch.running = !state_.stopwatch.running;
                recalc_targets_locked();
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::StopwatchReset:
                state_.stopwatch.running = false;
                state_.stopwatch.elapsed_sec = 0.0;
                state_.stopwatch.laps.clear();
                recalc_targets_locked();
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::StopwatchLap:
                if (state_.stopwatch.elapsed_sec > 0.0) {
                    state_.stopwatch.laps.insert(state_.stopwatch.laps.begin(), state_.stopwatch.elapsed_sec);
                    if (state_.stopwatch.laps.size() > 8) state_.stopwatch.laps.resize(8);
                    need_redraw = true;
                }
                break;
            case HitAction::EditChatInput:
                state_.focused_text_field = 4;
                state_.text_input_explicit = true;
                reset_caret_locked();
                need_text = true; need_text_val = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::SendChat:
                do_send_chat = true;
                break;
            case HitAction::CaptureFrontWindow:
                if (state_.chat.has_screenshot || state_.chat.capturing) {
                    ++capture_req_gen_;
                    state_.chat.capturing = false;
                    state_.chat.has_screenshot = false;
                    state_.chat.image_base64.clear();
                    state_.chat.target_window.clear();
                    state_.chat.error.clear();
                    need_redraw = true;
                } else {
                    do_capture = true;
                }
                break;
            case HitAction::NewChat: {
                ++capture_req_gen_;
                sync_active_chat_to_session_locked();
                if (!state_.chat.messages.empty()) {
                    if (state_.chat_sessions.size() >= 8) {
                        int drop_idx = -1;
                        for (int i = 0; i < static_cast<int>(state_.chat_sessions.size()); ++i) {
                            if (i != state_.active_chat_index && !state_.chat_sessions[i].loading) {
                                drop_idx = i;
                                break;
                            }
                        }
                        if (drop_idx < 0) {
                            drop_idx = (state_.active_chat_index == 0 && state_.chat_sessions.size() > 1) ? 1 : 0;
                        }
                        state_.chat_sessions.erase(state_.chat_sessions.begin() + drop_idx);
                        if (drop_idx < state_.active_chat_index) {
                            --state_.active_chat_index;
                        } else if (state_.active_chat_index >= static_cast<int>(state_.chat_sessions.size())) {
                            state_.active_chat_index = static_cast<int>(state_.chat_sessions.size()) - 1;
                        }
                    }
                    ChatSession ncs;
                    ncs.id = next_chat_id_++;
                    state_.chat_sessions.push_back(std::move(ncs));
                    state_.active_chat_index = static_cast<int>(state_.chat_sessions.size()) - 1;
                    load_active_chat_from_session_locked();
                    need_save_chats = true;
                } else {
                    state_.chat.error.clear();
                    state_.chat.active_model_label.clear();
                }
                state_.chat.capturing = false;
                state_.chat.has_screenshot = false;
                state_.chat.image_base64.clear();
                state_.chat.target_window.clear();
                state_.mood = MascotMood::Idle;
                state_.focused_text_field = 4;
                state_.text_input_explicit = true;
                reset_caret_locked();
                recalc_targets_locked();
                need_text = true; need_text_val = true;
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::SelectChatSession: {
                ensure_chat_session_locked();
                int idx = hit.param;
                if (idx >= 0 && idx < static_cast<int>(state_.chat_sessions.size())) {
                    if (idx != state_.active_chat_index) {
                        sync_active_chat_to_session_locked();
                        state_.active_chat_index = idx;
                        state_.chat_sessions[idx].unread_reply = false;
                        load_active_chat_from_session_locked();
                        ++capture_req_gen_;
                        state_.chat.capturing = false;
                        state_.chat.has_screenshot = false;
                        state_.chat.image_base64.clear();
                        state_.chat.target_window.clear();
                        state_.mood = state_.chat.loading ? MascotMood::Thinking : MascotMood::Idle;
                        need_save_chats = true;
                    } else if (state_.chat_sessions[idx].unread_reply) {
                        state_.chat_sessions[idx].unread_reply = false;
                    }
                    state_.focused_text_field = 4;
                    state_.text_input_explicit = true;
                    reset_caret_locked();
                    need_text = true; need_text_val = true; need_anim = true; need_redraw = true;
                }
                break;
            }
            case HitAction::CloseChatSession: {
                ensure_chat_session_locked();
                int idx = hit.param;
                if (idx >= 0 && idx < static_cast<int>(state_.chat_sessions.size())) {
                    sync_active_chat_to_session_locked();
                    ++capture_req_gen_;
                    state_.chat.capturing = false;
                    state_.chat.has_screenshot = false;
                    state_.chat.image_base64.clear();
                    state_.chat.target_window.clear();
                    if (state_.chat_sessions.size() > 1) {
                        int act = state_.active_chat_index;
                        state_.chat_sessions.erase(state_.chat_sessions.begin() + idx);
                        if (idx < act) {
                            state_.active_chat_index = act - 1;
                        } else if (act >= static_cast<int>(state_.chat_sessions.size())) {
                            state_.active_chat_index = static_cast<int>(state_.chat_sessions.size()) - 1;
                        }
                    } else {
                        ChatSession& only = state_.chat_sessions[0];
                        ++only.req_gen;
                        only.title.clear();
                        only.messages.clear();
                        only.input.clear();
                        only.error.clear();
                        only.active_model_label.clear();
                        only.scroll_y = 0.0f;
                        only.max_scroll_y = 0.0f;
                        only.auto_scroll_bottom = true;
                        only.loading = false;
                        only.unread_reply = false;
                        state_.active_chat_index = 0;
                    }
                    load_active_chat_from_session_locked();
                    state_.mood = state_.chat.loading ? MascotMood::Thinking : MascotMood::Idle;
                    state_.focused_text_field = 4;
                    state_.text_input_explicit = true;
                    reset_caret_locked();
                    need_save_chats = true;
                    need_text = true; need_text_val = true; need_anim = true; need_redraw = true;
                }
                break;
            }
            case HitAction::QuickPromptChip: {
                static constexpr const char* kChipsEn[4] = {
                    "Explain this clearly:",
                    "Check spelling and grammar:",
                    "Translate to English:",
                    "Summarize briefly:"
                };
                static constexpr const char* kChipsTr[4] = {
                    "Bunu açıkça açıkla:",
                    "Yazım ve dilbilgisi kontrolü yap:",
                    "Türkçeye çevir:",
                    "Kısaca özetle:"
                };
                int ci = std::max(0, std::min(3, hit.param));
                std::string prefix = is_tr ? kChipsTr[ci] : kChipsEn[ci];
                std::string clip = (!state_.clips.empty()) ? (" " + one_line_trim(state_.clips.front().text, 120)) : "";
                state_.chat.input = prefix + clip;
                state_.focused_text_field = 4;
                state_.text_input_explicit = true;
                reset_caret_locked();
                need_text = true; need_text_val = true; need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::CopyLastReply:
                for (auto it = state_.chat.messages.rbegin(); it != state_.chat.messages.rend(); ++it) {
                    if (!it->is_user) {
                        copy_clip_text = it->text;
                        trigger_banner_locked(translate_ui(state_.settings.language, "Copied", "Kopyalandı"));
                        need_anim = true; need_redraw = true;
                        break;
                    }
                }
                break;
            case HitAction::OpenAiSettings:
                state_.active_tab = ExpandedTab::Settings;
                state_.settings_tab = SettingsTab::PikoAI;
                state_.focused_text_field = 1;
                state_.text_input_explicit = true;
                recalc_targets_locked();
                need_text = true; need_text_val = true;
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::CopyClip:
                if (hit.param >= 0 && hit.param < static_cast<int>(state_.clips.size())) {
                    copy_clip_text = state_.clips[hit.param].text;
                    trigger_banner_locked(translate_ui(state_.settings.language, "Copied", "Kopyalandı"));
                    need_anim = true; need_redraw = true;
                }
                break;
            case HitAction::ClearClips:
                state_.clips.clear();
                state_.clips_scroll = 0;
                need_redraw = true;
                break;
            case HitAction::ScrollClipsLeft:
                state_.clips_scroll = std::max(0, state_.clips_scroll - 1);
                need_redraw = true;
                break;
            case HitAction::ScrollClipsRight: {
                int max_sc = std::max(0, static_cast<int>(state_.clips.size()) - 4);
                state_.clips_scroll = std::min(max_sc, state_.clips_scroll + 1);
                need_redraw = true;
                break;
            }
            case HitAction::TrayPickFile:
                do_pick_tray_file = true;
                break;
            case HitAction::TraySetMode: {
                TrayShareMode next_m = (hit.param == 1) ? TrayShareMode::Email : TrayShareMode::QrPhone;
                state_.tray.mode = next_m;
                if (next_m == TrayShareMode::QrPhone) {
                    if (state_.focused_text_field == 10) {
                        state_.focused_text_field = 0;
                        state_.text_input_explicit = false;
                        need_text = true; need_text_val = false;
                    }
                    if (state_.tray.has_file && !state_.tray.qr_active && !state_.tray.qr_uploading) {
                        if (!state_.tray.qr_internet_mode) {
                            start_tray_qr_server_locked();
                        }
                    }
                } else {
                    if (state_.tray.email_to.empty() && !state_.settings.gmail_email.empty()) {
                        state_.tray.email_to = state_.settings.gmail_email;
                    }
                    state_.focused_text_field = 10;
                    state_.text_input_explicit = true;
                    need_text = true; need_text_val = true;
                }
                need_redraw = true;
                break;
            }
            case HitAction::TraySetQrNetworkMode: {
                bool want_internet = (hit.param == 1);
                if (state_.tray.qr_internet_mode != want_internet || (!state_.tray.qr_active && !state_.tray.qr_uploading)) {
                    state_.tray.qr_internet_mode = want_internet;
                    state_.tray.qr_error.clear();
                    if (state_.tray.has_file) {
                        if (want_internet) {
                            stop_tray_qr_server_locked();
                            if (!state_.is_online) {
                                state_.tray.qr_error = is_tr ? "Farklı ağ QR için çevrimiçi olun." : "Go online for different-network QR.";
                            } else if (!state_.tray.qr_internet_url.empty()) {
                                QrMatrix qr = encode_qr_text(state_.tray.qr_internet_url);
                                state_.tray.qr_url = state_.tray.qr_internet_url;
                                state_.tray.qr_active = true;
                                if (qr.valid()) {
                                    state_.tray.qr_size = qr.size;
                                    state_.tray.qr_modules = std::move(qr.modules);
                                }
                            }
                            // Require explicit user click on Upload QR before sending any file to a public 3rd-party host.
                        } else {
                            state_.tray.qr_uploading = false;
                            start_tray_qr_server_locked();
                        }
                    }
                    need_redraw = true;
                }
                break;
            }
            case HitAction::TrayToggleQr:
                if (state_.tray.has_file) {
                    if (state_.tray.qr_internet_mode) {
                        if (!state_.is_online) {
                            state_.tray.qr_error = is_tr ? "Farklı ağ QR için çevrimiçi olun." : "Go online for different-network QR.";
                        } else if (!state_.tray.qr_uploading) {
                            state_.tray.qr_internet_url.clear();
                            do_upload_tray_internet = true;
                            tray_file_path = state_.tray.file_path;
                        }
                    } else if (state_.tray.qr_active) {
                        stop_tray_qr_server_locked();
                    } else {
                        start_tray_qr_server_locked();
                    }
                    need_redraw = true;
                }
                break;
            case HitAction::TrayCopyQrUrl:
                if (!state_.tray.qr_url.empty()) {
                    copy_clip_text = state_.tray.qr_url;
                    trigger_banner_locked(is_tr ? "Bağlantı kopyalandı" : "Link copied");
                    need_anim = true; need_redraw = true;
                }
                break;
            case HitAction::TrayEditEmailTo:
                state_.focused_text_field = 10;
                state_.text_input_explicit = true;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::TraySendEmail:
                if (!state_.tray.has_file || state_.tray.email_sending) break;
                state_.tray.email_to = sanitize_single_line(state_.tray.email_to, true);
                state_.tray.email_sent_ok = false;
                if (!state_.is_online) {
                    state_.tray.email_status = is_tr ? "İnternete bağlanın." : "Connect to the internet.";
                    need_redraw = true;
                } else if (state_.settings.gmail_email.empty() || state_.settings.gmail_app_password.empty()) {
                    state_.tray.email_status = is_tr
                        ? "Önce Ayarlar > Gmail üzerinden hesabınızı bağlayın."
                        : "Configure Gmail first in Settings > Gmail.";
                    need_redraw = true;
                } else if (state_.tray.email_to.find('@') == std::string::npos ||
                           state_.tray.email_to.find('.') == std::string::npos) {
                    state_.tray.email_status = is_tr ? "Geçerli alıcı e-posta adresi girin." : "Enter a valid recipient email.";
                    state_.focused_text_field = 10;
                    state_.text_input_explicit = true;
                    need_text = true; need_text_val = true;
                    need_redraw = true;
                } else {
                    state_.tray.email_sending = true;
                    state_.tray.email_status = is_tr ? "Gönderiliyor..." : "Sending email...";
                    state_.focused_text_field = 0;
                    state_.text_input_explicit = false;
                    need_text = true; need_text_val = false;
                    do_send_tray_email = true;
                    tray_from_email = state_.settings.gmail_email;
                    tray_app_pass = state_.settings.gmail_app_password;
                    tray_to_email = state_.tray.email_to;
                    tray_file_path = state_.tray.file_path;
                    tray_file_name = state_.tray.file_name;
                    need_anim = true; need_redraw = true;
                }
                break;
            case HitAction::ClearTray:
                stop_tray_qr_server_locked();
                state_.tray = TrayShareState{};
                if (state_.focused_text_field == 10) {
                    state_.focused_text_field = 0;
                    state_.text_input_explicit = false;
                    need_text = true; need_text_val = false;
                }
                need_redraw = true;
                break;
            case HitAction::SelectCalendarDay:
                state_.selected_day = std::max(1, std::min(31, hit.param));
                need_redraw = true;
                break;
            case HitAction::ShiftCalendarWeek:
                state_.week_offset_days += hit.param;
                need_redraw = true;
                break;
            case HitAction::ToggleCalendarView:
                state_.calendar_month_view = (hit.param == 1);
                need_redraw = true;
                break;
            case HitAction::ToggleAddEvent:
                state_.calendar_adding_event = !state_.calendar_adding_event;
                state_.focused_text_field = state_.calendar_adding_event ? 6 : 0;
                need_text = true; need_text_val = state_.calendar_adding_event; need_redraw = true;
                break;
            case HitAction::EditEventTitle:
                state_.focused_text_field = 6;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::EditEventTime:
                state_.focused_text_field = 7;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::SubmitAddEvent: {
                CalendarEvent ev;
                ev.id = "ev-" + std::to_string(now_epoch()) + "-" + std::to_string(state_.events.size());
                ev.title = state_.new_event_title.empty() ? (is_tr ? "Toplantı" : "Meeting") : state_.new_event_title;
                ev.start_min = parse_hhmm_minutes(state_.new_event_time, state_.current_minute_of_day + 30);
                ev.end_min = ev.start_min + 30;
                ev.day_of_month = state_.selected_day;
                ev.color_index = static_cast<int>(state_.events.size() % 3);
                state_.events.push_back(std::move(ev));
                state_.new_event_title.clear();
                state_.calendar_adding_event = false;
                state_.focused_text_field = 0;
                need_save_events = true;
                need_text = true; need_text_val = false;
                need_redraw = true;
                break;
            }
            case HitAction::JoinCalendarEvent:
                for (const auto& ev : state_.events) {
                    if (ev.day_of_month == state_.selected_day && is_safe_http_url(ev.join_url)) {
                        open_url_str = ev.join_url;
                        break;
                    }
                }
                if (open_url_str.empty()) open_url_str = "https://calendar.google.com";
                break;
            case HitAction::OpenMailUrl:
                open_url_str = build_gmail_web_url(state_.mail.account_email, "#inbox");
                break;
            case HitAction::OpenMailMessage:
                if (hit.param >= 0 && hit.param < static_cast<int>(state_.mail.recent.size())) {
                    open_url_str = build_gmail_message_url(
                        state_.mail.account_email,
                        state_.mail.recent[static_cast<size_t>(hit.param)]);
                } else {
                    open_url_str = build_gmail_web_url(state_.mail.account_email, "#inbox");
                }
                break;
            case HitAction::OpenMailFilter:
                if (hit.param == 0) {
                    open_url_str = build_gmail_web_url(state_.mail.account_email, "#search/in%3Ainbox+category%3Aprimary+is%3Aunread");
                } else if (hit.param == 1) {
                    open_url_str = build_gmail_web_url(state_.mail.account_email, "#search/in%3Ainbox+category%3Aprimary+newer_than%3A1d");
                } else {
                    open_url_str = build_gmail_web_url(state_.mail.account_email, "#starred");
                }
                break;
            case HitAction::OpenMailAlert:
                open_url_str = build_gmail_message_url(state_.mail.account_email, state_.mail_alert_msg);
                state_.mail_alert_active = false;
                state_.mail_alert_ttl = 0.0;
                state_.glow_spring.target = 0.0f;
                set_mode_locked(IslandMode::Idle);
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::DismissMailAlert:
                state_.mail_alert_active = false;
                state_.mail_alert_ttl = 0.0;
                state_.glow_spring.target = 0.0f;
                set_mode_locked(state_.pre_mail_alert_mode == IslandMode::Tucked ? IslandMode::Tucked : IslandMode::Idle);
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::OpenUpdateAlert:
                open_url_str = is_safe_http_url(state_.update.release_url)
                                   ? state_.update.release_url
                                   : "https://github.com/PNGus2450/Piko-Island/releases/latest";
                state_.update_alert_active = false;
                state_.update_alert_ttl = 0.0;
                state_.glow_spring.target = 0.0f;
                set_mode_locked(state_.pre_update_alert_mode == IslandMode::Tucked ? IslandMode::Tucked : IslandMode::Idle);
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::DismissUpdateAlert:
                state_.update_alert_active = false;
                state_.update_alert_ttl = 0.0;
                state_.glow_spring.target = 0.0f;
                set_mode_locked(state_.pre_update_alert_mode == IslandMode::Tucked ? IslandMode::Tucked : IslandMode::Idle);
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::CheckForUpdates:
                do_check_updates = true;
                break;
            case HitAction::OpenUpdateRelease:
                open_url_str = is_safe_http_url(state_.update.release_url)
                                   ? state_.update.release_url
                                   : "https://github.com/PNGus2450/Piko-Island/releases/latest";
                break;
            case HitAction::NewMailUrl:
                open_url_str = "https://mail.google.com/mail/?view=cm&fs=1";
                if (!state_.mail.account_email.empty()) {
                    open_url_str += "&authuser=" + url_encode(state_.mail.account_email);
                }
                break;
            case HitAction::OpenGmailSettings:
                state_.active_tab = ExpandedTab::Settings;
                state_.settings_tab = SettingsTab::Gmail;
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                recalc_targets_locked();
                need_text = true; need_text_val = false;
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::OpenAppPasswordUrl:
                open_url_str = "https://myaccount.google.com/apppasswords";
                break;
            case HitAction::EditGmailEmail:
                state_.focused_text_field = 8;
                state_.text_input_explicit = true;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::EditGmailPassword:
                state_.focused_text_field = 9;
                state_.text_input_explicit = true;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::ClearGmailPassword:
                state_.settings.gmail_app_password.clear();
                state_.focused_text_field = 9;
                state_.text_input_explicit = true;
                settings_dirty_ = false;
                need_save = true; need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::SaveAndSyncGmail:
                state_.settings.gmail_email = sanitize_single_line(state_.settings.gmail_email, false);
                state_.settings.gmail_app_password = sanitize_single_line(state_.settings.gmail_app_password, true);
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                settings_dirty_ = false;
                need_save = true;
                need_text = true; need_text_val = false;
                if (state_.settings.gmail_email.empty() || state_.settings.gmail_app_password.empty()) {
                    state_.mail.error = is_tr ? "E-posta ve Uygulama Şifresi girin." : "Enter both email and App Password.";
                    need_redraw = true;
                } else {
                    do_refresh_gmail = true;
                    do_sync_gmail_idle = true;
                    need_redraw = true;
                }
                break;
            case HitAction::DisconnectGmail:
                state_.settings.gmail_email.clear();
                state_.settings.gmail_app_password.clear();
                state_.mail = MailSummary{};
                state_.mail_alert_active = false;
                state_.mail_alert_ttl = 0.0;
                gmail_baseline_ready_ = false;
                gmail_pending_refresh_ = false;
                last_seen_mail_key_.clear();
                seen_mail_keys_.clear();
                last_seen_unread_count_ = -1;
                last_seen_mail_account_.clear();
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                settings_dirty_ = false;
                do_sync_gmail_idle = true;
                need_save = true; need_text = true; need_text_val = false; need_redraw = true;
                break;
            case HitAction::SettingsTabSelect:
                if (settings_dirty_) { need_save = true; settings_dirty_ = false; }
                state_.settings_tab = static_cast<SettingsTab>(std::max(0, std::min(7, hit.param)));
                state_.settings_pill_y_spring.target = static_cast<float>(state_.settings_tab);
                if (state_.settings_tab == SettingsTab::Hardware) {
                    do_poll_hw = true;
                }
                state_.lang_dropdown_open = false;
                state_.open_size_dropdown = -1;
                state_.recording_hotkey_id = 0;
                state_.confirm_hotkey_open = false;
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                need_text = true; need_text_val = false;
                need_anim = true;
                need_redraw = true;
                break;
            case HitAction::ToggleSettingBool:
                switch (hit.param) {
                    case 0: state_.settings.sound_enabled = false; break;
                    case 1: state_.settings.quiet_mode = !state_.settings.quiet_mode; break;
                    case 2: state_.settings.hover_to_expand = !state_.settings.hover_to_expand; break;
                    case 3: state_.settings.hide_in_games = !state_.settings.hide_in_games; break;
                    case 5:
                        state_.settings.weather_enabled = !state_.settings.weather_enabled;
                        if (state_.settings.weather_enabled) {
                            do_weather = true;
                            weather_city = state_.settings.weather_city;
                        }
                        break;
                    case 6:
                        state_.settings.launch_at_login = !state_.settings.launch_at_login;
                        set_login = true;
                        login_val = state_.settings.launch_at_login;
                        break;
                    case 7:
                        state_.settings.show_spotlight_button = !state_.settings.show_spotlight_button;
                        recalc_targets_locked();
                        need_sync = true;
                        need_anim = true;
                        break;
                    default: break;
                }
                need_save = true; need_redraw = true;
                break;
            case HitAction::SelectTopOffset: {
                int m = std::max(0, std::min(4, hit.param));
                state_.settings.top_offset_mode = m;
                state_.settings.top_offset_px = static_cast<int>(top_offset_px_for_mode(m));
                state_.top_offset_spring.target = static_cast<float>(state_.settings.top_offset_px);
                recalc_targets_locked();
                need_save = true; need_sync = true; need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::TopOffsetSliderTrack:
            case HitAction::MediaSeekTrack:
            case HitAction::VolumeSliderTrack:
            case HitAction::DockReorderSlot:
                break;
            case HitAction::VolumeToggleMute: {
                state_.system_muted = !state_.system_muted;
                if (!state_.system_muted && state_.system_volume <= 0.005f) {
                    state_.system_volume = 0.25f;
                    do_set_vol = true;
                    set_vol_val = state_.system_volume;
                }
                state_.system_volume_valid = true;
                state_.volume_spring.target = state_.system_muted ? 0.0f : state_.system_volume;
                do_set_mute = true;
                set_mute_val = state_.system_muted;
                need_anim = true;
                need_redraw = true;
                break;
            }
            case HitAction::ToggleLangDropdown:
                state_.lang_dropdown_open = !state_.lang_dropdown_open;
                need_redraw = true;
                break;
            case HitAction::ToggleSizeDropdown:
                state_.open_size_dropdown = (state_.open_size_dropdown == hit.param) ? -1 : hit.param;
                need_redraw = true;
                break;
            case HitAction::ToggleDockReorder:
                state_.dock_reorder_mode = !state_.dock_reorder_mode;
                state_.dragging_dock_tab = false;
                state_.drag_dock_slot = -1;
                drag_dock_centers_valid_ = false;
                if (!state_.dock_reorder_mode) {
                    need_save = true;
                    settings_dirty_ = false;
                }
                need_anim = true;
                need_redraw = true;
                break;
            case HitAction::StartRecordHotkey:
                if (hit.param >= 1 && hit.param <= kHotkeyCount) {
                    state_.confirm_hotkey_open = false;
                    state_.recording_hotkey_id = (state_.recording_hotkey_id == hit.param) ? 0 : hit.param;
                    need_text = true;
                    need_text_val = (state_.recording_hotkey_id > 0);
                    need_anim = true;
                    need_redraw = true;
                }
                break;
            case HitAction::ConfirmHotkeyYes:
                if (state_.confirm_hotkey_open && state_.confirm_hotkey_id >= 1 && state_.confirm_hotkey_id <= kHotkeyCount) {
                    state_.settings.hotkeys[state_.confirm_hotkey_id - 1] = state_.confirm_hotkey_binding;
                    state_.confirm_hotkey_open = false;
                    state_.confirm_hotkey_id = 0;
                    do_update_hotkeys = true;
                    need_save = true;
                    trigger_banner_locked(is_tr ? "Kısayol güncellendi" : "Shortcut updated");
                    need_anim = true;
                    need_redraw = true;
                }
                break;
            case HitAction::ConfirmHotkeyNo:
                state_.confirm_hotkey_open = false;
                state_.confirm_hotkey_id = 0;
                state_.recording_hotkey_id = 0;
                need_redraw = true;
                break;
            case HitAction::SelectTabScale: {
                int ti = hit.param / 5;
                int sm = hit.param % 5;
                if (ti >= 0 && ti < 12 && sm >= 0 && sm < 5) {
                    state_.settings.tab_scale_mode[ti] = sm;
                    state_.open_size_dropdown = -1;
                    recalc_targets_locked();
                    need_sync = true;
                    if (ti == static_cast<int>(state_.active_tab)) {
                        need_anim = true;
                    }
                    need_save = true;
                    need_redraw = true;
                }
                break;
            }
            case HitAction::SelectIdleScaleX:
                state_.settings.idle_scale_x_mode = std::max(0, std::min(2, hit.param));
                state_.open_size_dropdown = -1;
                need_save = true; need_redraw = true;
                break;
            case HitAction::SelectIdleScaleY:
                state_.settings.idle_scale_y_mode = std::max(0, std::min(2, hit.param));
                state_.open_size_dropdown = -1;
                need_save = true; need_redraw = true;
                break;
            case HitAction::SelectAppsMaxCount:
                state_.settings.apps_max_count = sanitize_apps_max_count(hit.param);
                recalc_targets_locked();
                need_sync = true; need_save = true; need_redraw = true;
                break;
            case HitAction::MoveTabOrder: {
                int slot = hit.param / 2;
                int dir = hit.param % 2;
                int dst = (dir == 0) ? (slot - 1) : (slot + 1);
                if (slot >= 0 && slot < 10 && dst >= 0 && dst < 10) {
                    std::swap(state_.settings.tab_order[slot], state_.settings.tab_order[dst]);
                    need_save = true;
                    need_redraw = true;
                }
                break;
            }
            case HitAction::ResetTabOrder:
                for (int i = 0; i < 10; ++i) state_.settings.tab_order[i] = kDefaultTabOrder[i];
                need_save = true; need_redraw = true;
                break;
            case HitAction::OpenWeatherSettings:
                state_.active_tab = ExpandedTab::Settings;
                state_.settings_tab = SettingsTab::General;
                state_.focused_text_field = 3;
                state_.text_input_explicit = true;
                recalc_targets_locked();
                need_text = true; need_text_val = true;
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::SelectLanguage: {
                int li = std::max(0, std::min(kLanguageCount - 1, hit.param));
                state_.settings.language = static_cast<Language>(li);
                state_.settings.language_chosen = true;
                state_.lang_dropdown_open = false;
                bool was_onboard = state_.show_language_onboarding;
                state_.show_language_onboarding = false;
                update_clock_locked();
                if (state_.settings.weather_enabled && state_.is_online) {
                    do_weather = true;
                    weather_city = state_.settings.weather_city;
                }
                if (was_onboard) {
                    state_.active_tab = ExpandedTab::Home;
                    set_mode_locked(IslandMode::Expanded);
                    state_.opened_by_keyboard = true;
                    need_sync = true;
                    need_anim = true;
                }
                need_save = true;
                need_redraw = true;
                break;
            }
            case HitAction::SelectAiProvider: {
                AiProvider next_p = AiProvider::Gemini;
                if (hit.param == 1) next_p = AiProvider::OpenAI;
                else if (hit.param == 2) next_p = AiProvider::Anthropic;

                std::string cur_def = default_model_for_provider(state_.settings.ai_provider);
                state_.settings.ai_provider = next_p;
                if (next_p == AiProvider::Gemini) {
                    state_.settings.ai_model = "gemini-3.5-flash-lite";
                    if (state_.focused_text_field == 2) {
                        state_.focused_text_field = 0;
                        state_.text_input_explicit = false;
                        need_text = true; need_text_val = false;
                    }
                } else if (state_.settings.ai_model.empty() || state_.settings.ai_model == cur_def ||
                           state_.settings.ai_model == "gemini-3.5-flash-lite" ||
                           state_.settings.ai_model == "gpt-4o-mini" ||
                           state_.settings.ai_model == "claude-sonnet-4-20250514") {
                    state_.settings.ai_model = default_model_for_provider(next_p);
                }
                state_.ai_test_status.clear();
                settings_dirty_ = false;
                need_save = true; need_redraw = true;
                break;
            }
            case HitAction::EditApiKey:
                state_.focused_text_field = 1;
                state_.text_input_explicit = true;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::ClearApiKey:
                state_.settings.api_key.clear();
                state_.ai_test_status.clear();
                state_.focused_text_field = 1;
                state_.text_input_explicit = true;
                settings_dirty_ = false;
                need_save = true; need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::SaveAiSettings:
                state_.settings.api_key = sanitize_single_line(state_.settings.api_key, false);
                if (state_.settings.ai_provider == AiProvider::Gemini) {
                    state_.settings.ai_model = "gemini-3.5-flash-lite";
                } else {
                    state_.settings.ai_model = sanitize_single_line(state_.settings.ai_model, false);
                    if (state_.settings.ai_model.empty()) {
                        state_.settings.ai_model = default_model_for_provider(state_.settings.ai_provider);
                    }
                }
                state_.focused_text_field = 0;
                state_.text_input_explicit = false;
                settings_dirty_ = false;
                trigger_banner_locked(is_tr ? "Kaydedildi" : "Saved");
                need_save = true; need_text = true; need_text_val = false; need_anim = true; need_redraw = true;
                break;
            case HitAction::TestAiSettings:
                do_test_ai = true;
                break;
            case HitAction::OpenAiKeyUrl:
                if (state_.settings.ai_provider == AiProvider::Gemini) open_url_str = "https://aistudio.google.com/apikey";
                else if (state_.settings.ai_provider == AiProvider::OpenAI) open_url_str = "https://platform.openai.com/api-keys";
                else open_url_str = "https://console.anthropic.com/settings/keys";
                break;
            case HitAction::EditAiModel:
                if (state_.settings.ai_provider != AiProvider::Gemini) {
                    state_.focused_text_field = 2;
                    state_.text_input_explicit = true;
                    need_text = true; need_text_val = true; need_redraw = true;
                }
                break;
            case HitAction::EditWeatherCity:
                state_.focused_text_field = 3;
                state_.text_input_explicit = true;
                need_text = true; need_text_val = true; need_redraw = true;
                break;
            case HitAction::OpenSpotlight:
                do_open_spotlight = true;
                break;
            case HitAction::SpotlightSelectScope: {
                bool was_compact = (state_.spotlight_query.empty() && state_.spotlight_scope == SpotlightScope::All);
                int sc_i = std::max(0, std::min(4, hit.param));
                SpotlightScope target_sc = static_cast<SpotlightScope>(sc_i);
                if (state_.spotlight_query.empty() && state_.spotlight_scope == target_sc &&
                    target_sc != SpotlightScope::All) {
                    state_.spotlight_scope = SpotlightScope::All;
                } else {
                    state_.spotlight_scope = target_sc;
                }
                if (was_compact && state_.spotlight_scope != SpotlightScope::All) {
                    state_.spotlight_panel_fade = 0.0f;
                }
                state_.spotlight_selected_idx = 0;
                rebuild_spotlight_results_locked();
                recalc_targets_locked();
                reset_caret_locked();
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            }
            case HitAction::SpotlightClearQuery:
                state_.spotlight_query.clear();
                state_.spotlight_selected_idx = 0;
                rebuild_spotlight_results_locked();
                recalc_targets_locked();
                reset_caret_locked();
                need_sync = true; need_anim = true; need_redraw = true;
                break;
            case HitAction::SpotlightSelectItem:
                do_exec_spotlight = true;
                exec_spotlight_idx = hit.param;
                exec_spotlight_reveal = false;
                break;
            case HitAction::SpotlightRevealItem:
                do_exec_spotlight = true;
                exec_spotlight_idx = hit.param;
                exec_spotlight_reveal = true;
                break;
        }
        snap = state_;
        if (need_save_chats) {
            sync_active_chat_to_session_locked();
            save_chats_copy = state_.chat_sessions;
            save_chat_active = state_.active_chat_index;
        }
    }

    if (do_quit && platform_) { platform_->request_quit(); return; }
    if (do_open_spotlight) { toggle_spotlight(); return; }
    if (do_exec_spotlight) { execute_spotlight_index(exec_spotlight_idx, exec_spotlight_reveal); return; }
    if (do_capture) { start_screen_qa_capture(Point{-10000.0f, -10000.0f}); return; }
    if (do_send_chat) { send_chat_request(); return; }
    if (do_test_ai) { test_ai_settings(); return; }
    if (do_check_updates) { check_for_updates(true); return; }

    if (need_save && platform_) save_settings(platform_->config_dir(), snap.settings);
    if (need_save_events && platform_) save_events(platform_->config_dir(), snap.events);
    if (need_save_apps && platform_) save_apps(platform_->config_dir(), snap.apps);
    if (need_save_chats && platform_) save_chats(platform_->config_dir(), save_chats_copy, save_chat_active);
    if (set_login && platform_) platform_->set_launch_at_login(login_val);
    if (need_text && platform_) platform_->set_text_input_active(need_text_val);
    if (!copy_clip_text.empty() && platform_) platform_->set_clipboard_text(copy_clip_text);
    if (!open_url_str.empty() && platform_ && is_safe_open_url(open_url_str, snap.is_macos)) {
        platform_->open_url(open_url_str);
    }
    if (!reveal_path_str.empty() && platform_) platform_->reveal_file(reveal_path_str);
    if (!launch_app_path.empty() && platform_) platform_->launch_application(launch_app_path);
    if (!cmd_media.empty() && platform_) {
        auto alive = alive_;
        platform_->media_command(cmd_media, [this, alive, cmd_media, media_prev_playing, media_was_browser](bool ok, std::string err) {
            if (!alive->load()) return;
            bool redraw = false;
            {
                std::lock_guard<std::mutex> lock(mu_);
                if (!ok) {
                    if (cmd_media == "playpause" && media_was_browser) {
                        state_.media.playing = media_prev_playing;
                    }
                    state_.media.control_error = map_media_control_error(err, state_.settings.language);
                    if (state_.is_macos && platform_) {
                        state_.media.control_needs_accessibility = !platform_->media_control_trusted();
                    }
                    redraw = true;
                } else {
                    if (!state_.media.control_error.empty()) {
                        state_.media.control_error.clear();
                        redraw = true;
                    }
                    if (err == "PLAYING") {
                        state_.media.playing = true;
                        redraw = true;
                    } else if (err == "PAUSED") {
                        state_.media.playing = false;
                        redraw = true;
                    }
                }
            }
            if (redraw && platform_) platform_->wake_ui();
        });
    }
    if (has_seek_delta && platform_) {
        auto alive = alive_;
        platform_->media_seek_delta(seek_delta_sec, [this, alive](bool ok, std::string err) {
            if (!alive->load() || ok) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.media.control_error = map_media_control_error(err, state_.settings.language);
            }
            if (platform_) platform_->wake_ui();
        });
    }
    if (has_seek_abs && platform_) {
        auto alive = alive_;
        platform_->media_seek(seek_abs_sec, [this, alive](bool ok, std::string err) {
            if (!alive->load() || ok) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.media.control_error = map_media_control_error(err, state_.settings.language);
            }
            if (platform_) platform_->wake_ui();
        });
    }
    if (do_req_ax && platform_) platform_->request_media_control_permission();
    if (do_poll_hw && platform_) {
        HardwareStats hw;
        bool ok_hw = platform_->poll_hwinfo_stats(hw);
        std::lock_guard<std::mutex> lock(mu_);
        state_.hw = ok_hw ? std::move(hw) : HardwareStats{};
    }
    if (do_refresh_media) refresh_media(media_req_perm);
    if (do_refresh_gmail) refresh_gmail();
    if (do_sync_gmail_idle) sync_gmail_idle_watcher();
    if (do_update_hotkeys && platform_) {
        platform_->update_hotkeys(snap.settings.hotkeys);
        {
            std::lock_guard<std::mutex> lock(mu_);
            refresh_hotkey_status_locked();
        }
        platform_->request_redraw();
    }
    if (do_upload_tray_internet) start_tray_internet_upload(tray_file_path);
    if (do_refresh_apps) refresh_apps();
    if (do_pick_tray_file && platform_) {
        auto alive = alive_;
        platform_->pick_file_async([this, alive](bool ok, std::string path) {
            if (!alive->load() || !ok || path.empty()) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                load_tray_file_locked(path);
                if (state_.tray.mode == TrayShareMode::QrPhone && !state_.tray.qr_internet_mode) {
                    start_tray_qr_server_locked();
                }
            }
            if (platform_) {
                platform_->wake_ui();
            }
        });
    }
    if (do_send_tray_email && platform_) {
        auto alive = alive_;
        Language elang = snap.settings.language;
        std::string subj = "Piko Island: " + tray_file_name;
        std::string body = (elang == Language::TR) ? "Piko Island ile gönderildi." : "Sent via Piko Island.";
        platform_->send_gmail_attachment_async(
            tray_from_email, tray_app_pass, tray_to_email, subj, body, tray_file_path,
            [this, alive, elang](bool ok, std::string err) {
                if (!alive->load()) return;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    state_.tray.email_sending = false;
                    state_.tray.email_sent_ok = ok;
                    if (ok) {
                        state_.tray.email_status = (elang == Language::TR)
                            ? "E-posta başarıyla gönderildi!"
                            : "Email sent successfully!";
                    } else {
                        state_.tray.email_status = err.empty()
                            ? ((elang == Language::TR) ? "E-posta gönderilemedi." : "Failed to send email.")
                            : one_line_trim(err, 120);
                    }
                }
                if (platform_) platform_->wake_ui();
            });
    }
    if (do_pick_app && platform_) {
        auto alive = alive_;
        std::string cfg_dir = platform_->config_dir();
        platform_->pick_application_async([this, alive, cfg_dir](bool ok, std::string path, std::string name) {
            if (!alive->load() || !ok || path.empty()) return;
            std::vector<AppEntry> to_save;
            {
                std::lock_guard<std::mutex> lock(mu_);
                bool found = false;
                for (auto& a : state_.apps) {
                    if (a.path == path) {
                        a.name = name.empty() ? path_basename(path) : name;
                        a.hidden = false;
                        a.pinned = true;
                        a.custom = true;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    AppEntry e;
                    e.path = path;
                    e.name = name.empty() ? path_basename(path) : name;
                    e.pinned = true;
                    e.custom = true;
                    e.last_used_epoch = now_epoch();
                    state_.apps.push_back(std::move(e));
                }
                sort_apps_vector(state_.apps);
                to_save = state_.apps;
            }
            save_apps(cfg_dir, to_save);
            if (platform_) platform_->wake_ui();
        });
    }
    if (do_set_vol && platform_) platform_->set_system_volume(set_vol_val);
    if (do_set_mute && platform_) platform_->set_system_mute(set_mute_val);
    if (do_weather) start_weather_fetch(weather_city);
    if (need_sync) sync_window_bounds(snap);
    if (need_anim && platform_) platform_->set_animating(true);
    if (need_redraw && platform_) platform_->request_redraw();
}

void AppController::download_artwork_async(const std::string& track_key, const std::string& art_url) {
    if (!platform_ || art_url.empty() || track_key.empty()) return;
    auto alive = alive_;
    platform_->http_get_async(art_url, {{"User-Agent", "PikoIsland/4.0"}}, [this, alive, track_key](HttpResponse resp) {
        if (!alive->load()) return;
        if (resp.status != 200 || resp.body.size() < 64 || resp.body.size() > 2 * 1024 * 1024) return;
        auto bytes = std::make_shared<std::vector<uint8_t>>(
            reinterpret_cast<const uint8_t*>(resp.body.data()),
            reinterpret_cast<const uint8_t*>(resp.body.data()) + resp.body.size());
        bool updated = false;
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (make_media_track_key(state_.media) == track_key) {
                state_.media.artwork_bytes = bytes;
                state_.media.artwork_id = next_artwork_id_++;
                updated = true;
            }
        }
        if (updated && platform_) platform_->wake_ui();
    });
}

void AppController::start_media_enrich_fetch(const MediaInfo& m) {
    if (!platform_ || !m.active || m.title.empty()) return;
    std::string track_key = make_media_track_key(m);
    if (track_key.empty()) return;
    auto alive = alive_;

    if (!m.artwork_url.empty()) {
        download_artwork_async(track_key, m.artwork_url);
        if (!m.artist.empty()) return;
    }

    auto fetch_itunes = [this, alive, track_key, title = m.title, artist = m.artist, need_art = m.artwork_url.empty()]() {
        if (!alive->load() || !platform_) return;
        std::string term = artist.empty() ? title : (title + " " + artist);
        std::string url = "https://itunes.apple.com/search?term=" + url_encode(term) + "&entity=song&limit=1";
        platform_->http_get_async(url, {}, [this, alive, track_key, need_art](HttpResponse resp) {
            if (!alive->load() || resp.status != 200) return;
            Json j;
            if (!Json::parse(resp.body, j) || !j.get("results").is_array() || j.get("results").as_array().empty()) return;
            const Json& first = j.get("results").as_array().front();
            std::string found_artist = sanitize_single_line(first.get("artistName").as_string_or(""), false);
            std::string art_url = url_replace_substr(first.get("artworkUrl100").as_string_or(""), "100x100bb", "300x300bb");

            bool need_wake = false;
            {
                std::lock_guard<std::mutex> lock(mu_);
                if (make_media_track_key(state_.media) != track_key) return;
                if (state_.media.artist.empty() && !found_artist.empty()) {
                    state_.media.artist = found_artist;
                    need_wake = true;
                }
            }
            if (need_wake && platform_) platform_->wake_ui();
            if (need_art && !art_url.empty()) {
                download_artwork_async(track_key, art_url);
            }
        });
    };

    if (m.is_browser && !m.source_url.empty()) {
        std::string low_url = to_lower_copy(m.source_url);
        if (low_url.find("youtube.com") != std::string::npos ||
            low_url.find("youtu.be/") != std::string::npos) {
            std::string oembed_url = "https://www.youtube.com/oembed?url=" + url_encode(m.source_url) + "&format=json";
            std::string vid = extract_youtube_video_id(m.source_url);
            platform_->http_get_async(oembed_url, {}, [this, alive, track_key, vid, fetch_itunes](HttpResponse resp) {
                if (!alive->load()) return;
                std::string author;
                std::string thumb;
                if (resp.status == 200) {
                    Json j;
                    if (Json::parse(resp.body, j) && j.is_object()) {
                        author = clean_youtube_author(j.get("author_name").as_string_or(""));
                        thumb = sanitize_single_line(j.get("thumbnail_url").as_string_or(""), false);
                    }
                }
                if (thumb.empty() && !vid.empty()) {
                    thumb = "https://i.ytimg.com/vi/" + vid + "/hqdefault.jpg";
                }
                bool need_wake = false;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    if (make_media_track_key(state_.media) != track_key) return;
                    if (state_.media.artist.empty() && !author.empty()) {
                        state_.media.artist = author;
                        need_wake = true;
                    }
                }
                if (need_wake && platform_) platform_->wake_ui();
                if (!thumb.empty()) {
                    download_artwork_async(track_key, thumb);
                } else {
                    fetch_itunes();
                }
            });
            return;
        }
        if (low_url.find("open.spotify.com") != std::string::npos) {
            std::string oe = "https://open.spotify.com/oembed?url=" + url_encode(m.source_url);
            platform_->http_get_async(oe, {}, [this, alive, track_key, fetch_itunes, need_artist = m.artist.empty()](HttpResponse resp) {
                if (!alive->load()) return;
                std::string thumb;
                if (resp.status == 200) {
                    Json j;
                    if (Json::parse(resp.body, j) && j.is_object()) {
                        thumb = sanitize_single_line(j.get("thumbnail_url").as_string_or(""), false);
                    }
                }
                if (!thumb.empty()) download_artwork_async(track_key, thumb);
                if (thumb.empty() || need_artist) fetch_itunes();
            });
            return;
        }
        if (low_url.find("soundcloud.com/") != std::string::npos) {
            std::string oe = "https://soundcloud.com/oembed?format=json&url=" + url_encode(m.source_url);
            platform_->http_get_async(oe, {}, [this, alive, track_key, fetch_itunes](HttpResponse resp) {
                if (!alive->load()) return;
                std::string author, thumb;
                if (resp.status == 200) {
                    Json j;
                    if (Json::parse(resp.body, j) && j.is_object()) {
                        author = sanitize_single_line(j.get("author_name").as_string_or(""), false);
                        thumb = sanitize_single_line(j.get("thumbnail_url").as_string_or(""), false);
                    }
                }
                if (!author.empty()) {
                    std::lock_guard<std::mutex> lock(mu_);
                    if (make_media_track_key(state_.media) == track_key && state_.media.artist.empty()) {
                        state_.media.artist = author;
                    }
                }
                if (platform_) platform_->wake_ui();
                if (!thumb.empty()) download_artwork_async(track_key, thumb);
                else fetch_itunes();
            });
            return;
        }
    }

    if (m.artwork_url.empty()) {
        fetch_itunes();
    }
}

void AppController::start_weather_fetch(const std::string& city) {
    if (!platform_) return;
    std::string clean_city = sanitize_single_line(city, false);
    if (clean_city.empty()) clean_city = "Adana";
    bool offline = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.weather.city = clean_city;
        last_weather_city_fetched_ = clean_city;
        if (!state_.is_online) {
            state_.weather.loading = false;
            offline = true;
        } else {
            state_.weather.loading = true;
            state_.weather.not_found = false;
            state_.weather.error.clear();
        }
    }
    if (offline) {
        platform_->request_redraw();
        return;
    }
    auto alive = alive_;
    std::string geo_url = "https://geocoding-api.open-meteo.com/v1/search?name=" +
                          url_encode(clean_city) + "&count=1&language=en&format=json";
    platform_->http_get_async(geo_url, {}, [this, alive, clean_city](HttpResponse resp) {
        if (!alive->load()) return;
        if (resp.status != 200) {
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.weather.loading = false;
                state_.weather.error = translate_ui(state_.settings.language, "Weather unavailable", "Hava durumu alınamadı");
            }
            if (platform_) platform_->wake_ui();
            return;
        }
        Json j;
        if (!Json::parse(resp.body, j) || !j.get("results").is_array() || j.get("results").as_array().empty()) {
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.weather.loading = false;
                state_.weather.loaded = false;
                state_.weather.not_found = true;
                state_.weather.daily.clear();
                state_.weather.summary = translate_ui(state_.settings.language, "City not found", "Şehir bulunamadı");
            }
            if (platform_) platform_->wake_ui();
            return;
        }
        const Json& first = j.get("results").as_array().front();
        double lat = first.get("latitude").as_number(0.0);
        double lon = first.get("longitude").as_number(0.0);
        std::string resolved_name = first.get("name").as_string_or(clean_city);
        std::string country = first.get("country").as_string_or("");

        std::ostringstream wurl;
        wurl << "https://api.open-meteo.com/v1/forecast?latitude=" << lat
             << "&longitude=" << lon
             << "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code"
             << "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
             << "&forecast_days=5&timezone=auto";

        platform_->http_get_async(wurl.str(), {}, [this, alive, resolved_name, country](HttpResponse wresp) {
            if (!alive->load()) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                state_.weather.loading = false;
                if (wresp.status == 200) {
                    WeatherInfo parsed;
                    if (parse_open_meteo_forecast(wresp.body, resolved_name, country, state_.settings.language, parsed)) {
                        parsed.updated_at = state_.clock_text;
                        state_.weather = std::move(parsed);
                    } else {
                        state_.weather.error = translate_ui(state_.settings.language, "Invalid weather data", "Hava verisi geçersiz");
                    }
                } else {
                    state_.weather.error = translate_ui(state_.settings.language, "Connection error", "Bağlantı hatası");
                }
            }
            if (platform_) platform_->wake_ui();
        });
    });
}

void AppController::start_screen_qa_capture(Point screen_pt, bool from_keyboard) {
    AppState snap;
    uint64_t cap_gen = 0;
    {
        std::lock_guard<std::mutex> lock(mu_);
        cap_gen = ++capture_req_gen_;
        state_.chat.capturing = true;
        state_.chat.error.clear();
        state_.chat.has_screenshot = false;
        state_.chat.image_base64.clear();
        state_.focused_text_field = 4;
        reset_caret_locked();
        state_.active_tab = ExpandedTab::Piko;
        set_mode_locked(IslandMode::Expanded);
        if (from_keyboard) state_.opened_by_keyboard = true;
        snap = state_;
    }
    sync_window_bounds(snap);
    if (platform_) {
        platform_->set_text_input_active(true);
        platform_->set_animating(true);
        platform_->request_redraw();
        auto alive = alive_;
        platform_->capture_window_at(screen_pt, [this, alive, cap_gen](WindowCaptureResult res) {
            if (!alive->load()) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                if (capture_req_gen_ != cap_gen) return;
                state_.chat.capturing = false;
                if (res.ok && !res.png_bytes.empty()) {
                    state_.chat.has_screenshot = true;
                    state_.chat.target_window = res.window_title.empty() ? "Captured Window" : res.window_title;
                    state_.chat.image_base64 = base64_encode(res.png_bytes.data(), res.png_bytes.size());
                    state_.chat.error.clear();
                } else {
                    state_.chat.has_screenshot = false;
                    state_.chat.target_window = res.window_title;
                    state_.chat.error = res.error.empty() ? "Screen capture unavailable." : res.error;
                }
            }
            if (platform_) platform_->wake_ui();
        });
    }
}

void AppController::send_gemini_with_fallback(
    const std::string& api_key,
    std::vector<ChatMessage> history,
    std::string prompt,
    std::string screenshot_b64,
    bool is_test,
    bool use_stream,
    size_t attempt,
    std::vector<std::string> candidates,
    bool omit_thinking,
    bool prev_was_perm,
    uint64_t session_id,
    uint64_t req_gen) {
    if (!platform_ || attempt >= candidates.size()) return;
    std::string cur_model = candidates[attempt];
    std::string initial_model = candidates.front();
    std::string req_body = build_gemini_request_body(
        history, prompt, screenshot_b64, omit_thinking ? std::string("") : cur_model);
    std::map<std::string, std::string> hdrs = {
        {"Content-Type", "application/json"},
        {"x-goog-api-key", api_key},
    };
    auto alive = alive_;
    if (!is_test && session_id == 0) {
        std::lock_guard<std::mutex> lock(mu_);
        ensure_chat_session_locked();
        session_id = state_.chat_sessions[state_.active_chat_index].id;
        req_gen = state_.chat_sessions[state_.active_chat_index].req_gen;
    }

    if (use_stream && !is_test) {
        std::string url = "https://generativelanguage.googleapis.com/v1beta/models/" + url_encode(cur_model) + ":streamGenerateContent?alt=sse";
        auto sse_buf = std::make_shared<std::string>();
        auto got_text = std::make_shared<bool>(false);
        auto appended_msg = std::make_shared<bool>(false);

        auto process_line = [this, alive, session_id, req_gen, got_text, appended_msg](const std::string& raw_line) {
            std::string line = raw_line;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("data:", 0) != 0) return;
            std::string payload = line.substr(5);
            size_t fs = payload.find_first_not_of(" \t");
            if (fs == std::string::npos) return;
            payload = payload.substr(fs);
            if (payload == "[DONE]") return;

            Json j;
            if (!Json::parse(payload, j) || !j.is_object()) return;
            const Json& cands = j.get("candidates");
            if (!cands.is_array() || cands.as_array().empty()) return;
            const Json& parts = cands.as_array().front().get("content").get("parts");
            if (!parts.is_array()) return;

            std::string delta;
            for (const auto& part : parts.as_array()) {
                if (!part.is_object()) continue;
                if (part.get("thought").as_bool(false)) continue;
                std::string t = part.get("text").as_string_or("");
                if (!t.empty()) delta += t;
            }
            if (delta.empty()) return;
            *got_text = true;

            if (!alive->load()) return;
            {
                std::lock_guard<std::mutex> lock(mu_);
                ChatSession* sess = find_chat_session_locked(session_id);
                if (!sess || sess->req_gen != req_gen) return;
                bool is_active = (!state_.chat_sessions.empty() &&
                                  state_.chat_sessions[state_.active_chat_index].id == session_id);
                sess->loading = false;
                if (!*appended_msg) {
                    *appended_msg = true;
                    sess->messages.push_back(ChatMessage{false, delta, ""});
                    if (sess->messages.size() > 20) sess->messages.erase(sess->messages.begin());
                    if (is_active) {
                        state_.chat.messages.push_back(ChatMessage{false, delta, ""});
                        if (state_.chat.messages.size() > 20) state_.chat.messages.erase(state_.chat.messages.begin());
                    }
                } else {
                    if (!sess->messages.empty() && !sess->messages.back().is_user) {
                        sess->messages.back().text += delta;
                    }
                    if (is_active && !state_.chat.messages.empty() && !state_.chat.messages.back().is_user) {
                        state_.chat.messages.back().text += delta;
                    }
                }
                if (is_active) {
                    state_.chat.loading = false;
                    state_.mood = MascotMood::Idle;
                }
            }
            if (platform_) platform_->wake_ui();
        };

        platform_->http_post_stream_async(
            url, hdrs, req_body,
            [sse_buf, process_line](const std::string& chunk) {
                *sse_buf += chunk;
                size_t pos = 0;
                while (true) {
                    size_t nl = sse_buf->find('\n', pos);
                    if (nl == std::string::npos) break;
                    process_line(sse_buf->substr(pos, nl - pos));
                    pos = nl + 1;
                }
                if (pos > 0) sse_buf->erase(0, pos);
            },
            [this, alive, session_id, req_gen, sse_buf, got_text, appended_msg, process_line,
             api_key, history = std::move(history), prompt = std::move(prompt),
             screenshot_b64 = std::move(screenshot_b64), initial_model, cur_model,
             attempt, candidates = std::move(candidates), omit_thinking, prev_was_perm](
                int status, const std::string& err_body, const std::string& transport_err) mutable {
                if (!sse_buf->empty()) {
                    process_line(*sse_buf);
                    sse_buf->clear();
                }
                if (!alive->load()) return;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    ChatSession* sess = find_chat_session_locked(session_id);
                    if (!sess || sess->req_gen != req_gen) return;
                }

                if (*got_text || (status >= 200 && status < 300 && *appended_msg)) {
                    Settings to_save;
                    bool do_save = false;
                    std::vector<ChatSession> chats_copy;
                    int chat_active = 0;
                    bool do_notify = false;
                    std::string notify_title;
                    std::string notify_body;
                    {
                        std::lock_guard<std::mutex> lock(mu_);
                        ChatSession* sess = find_chat_session_locked(session_id);
                        if (!sess || sess->req_gen != req_gen) return;
                        bool is_active = (!state_.chat_sessions.empty() &&
                                          state_.chat_sessions[state_.active_chat_index].id == session_id);
                        sess->loading = false;
                        if (!is_active) sess->unread_reply = true;
                        std::string badge;
                        if (attempt > 0 && state_.settings.ai_provider == AiProvider::Gemini) {
                            if (prev_was_perm) {
                                state_.settings.ai_model = cur_model;
                                to_save = state_.settings;
                                do_save = true;
                            } else {
                                badge = short_gemini_badge(cur_model);
                                if (is_active) {
                                    trigger_banner_locked(
                                        short_gemini_badge(initial_model) + " " +
                                            translate_ui(state_.settings.language, "busy, answered via", "yoğun, yanıtlayan:") +
                                            " " + badge,
                                        4.5);
                                }
                            }
                        }
                        sess->active_model_label = badge;
                        if (is_active) {
                            state_.chat.loading = false;
                            state_.mood = MascotMood::Idle;
                            state_.chat.active_model_label = badge;
                        }
                        std::string reply_txt;
                        for (auto it = sess->messages.rbegin(); it != sess->messages.rend(); ++it) {
                            if (!it->is_user && !it->text.empty()) {
                                reply_txt = it->text;
                                break;
                            }
                        }
                        if (!state_.settings.quiet_mode && !reply_txt.empty()) {
                            do_notify = true;
                            notify_title = translate_ui(state_.settings.language, "Piko replied", "Piko yanıtladı");
                            notify_body = make_reply_notification_preview(reply_txt);
                        }
                        sync_active_chat_to_session_locked();
                        chats_copy = state_.chat_sessions;
                        chat_active = state_.active_chat_index;
                    }
                    if (platform_) {
                        save_chats(platform_->config_dir(), chats_copy, chat_active);
                        if (do_save) save_settings(platform_->config_dir(), to_save);
                        if (do_notify) platform_->show_notification(notify_title, notify_body);
                        platform_->wake_ui();
                    }
                    return;
                }

                std::string final_err = (!transport_err.empty() && status == 0)
                                            ? one_line_trim(transport_err, 240)
                                            : parse_api_error_message(status, err_body, transport_err);
                if (!omit_thinking && is_thinking_config_error(status, final_err)) {
                    send_gemini_with_fallback(
                        api_key, std::move(history), std::move(prompt), std::move(screenshot_b64),
                        false, true, attempt, std::move(candidates), true, prev_was_perm, session_id, req_gen);
                    return;
                }
                bool perm = is_model_permanently_unavailable(status, final_err);
                bool trans = is_model_transiently_unavailable(status, final_err);
                if ((perm || trans) && attempt + 1 < candidates.size()) {
                    send_gemini_with_fallback(
                        api_key, std::move(history), std::move(prompt), std::move(screenshot_b64),
                        false, true, attempt + 1, std::move(candidates), false, prev_was_perm || perm, session_id, req_gen);
                    return;
                }

                {
                    std::lock_guard<std::mutex> lock(mu_);
                    ChatSession* sess = find_chat_session_locked(session_id);
                    if (!sess || sess->req_gen != req_gen) return;
                    bool is_active = (!state_.chat_sessions.empty() &&
                                      state_.chat_sessions[state_.active_chat_index].id == session_id);
                    sess->loading = false;
                    sess->error = final_err;
                    if (is_active) {
                        state_.chat.loading = false;
                        state_.mood = MascotMood::Idle;
                        state_.chat.error = final_err;
                    }
                }
                if (platform_) platform_->wake_ui();
            });
        return;
    }

    std::string url = "https://generativelanguage.googleapis.com/v1beta/models/" + url_encode(cur_model) + ":generateContent";
    platform_->http_post_async(url, hdrs, req_body,
        [this, alive, session_id, req_gen, api_key, history = std::move(history), prompt = std::move(prompt),
         screenshot_b64 = std::move(screenshot_b64), initial_model, is_test, use_stream,
         attempt, candidates = std::move(candidates), cur_model, omit_thinking, prev_was_perm](HttpResponse resp) mutable {
            if (!alive->load()) return;
            if (!is_test) {
                std::lock_guard<std::mutex> lock(mu_);
                ChatSession* sess = find_chat_session_locked(session_id);
                if (!sess || sess->req_gen != req_gen) return;
            }
            std::string ans, err;
            if (parse_gemini_response(resp.status, resp.body, ans, err)) {
                Settings to_save;
                bool do_save = false;
                bool do_save_chats = false;
                std::vector<ChatSession> chats_copy;
                int chat_active = 0;
                bool do_notify = false;
                std::string notify_title;
                std::string notify_body;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    if (is_test) {
                        state_.ai_testing = false;
                        state_.ai_test_ok = true;
                        if (attempt > 0 && !prev_was_perm) {
                            state_.ai_test_status = short_gemini_badge(initial_model) + " (" + short_gemini_badge(cur_model) + ") " +
                                                    translate_ui(state_.settings.language, "busy, fallback OK!", "yoğun, yedek OK!");
                        } else {
                            state_.ai_test_status = translate_ui(state_.settings.language, "Connected!", "Bağlantı başarılı!");
                        }
                    } else {
                        ChatSession* sess = find_chat_session_locked(session_id);
                        if (!sess || sess->req_gen != req_gen) return;
                        bool is_active = (!state_.chat_sessions.empty() &&
                                          state_.chat_sessions[state_.active_chat_index].id == session_id);
                        sess->loading = false;
                        sess->messages.push_back(ChatMessage{false, ans, ""});
                        if (sess->messages.size() > 20) sess->messages.erase(sess->messages.begin());
                        if (!is_active) sess->unread_reply = true;
                        if (attempt > 0 && !prev_was_perm && state_.settings.ai_provider == AiProvider::Gemini) {
                            sess->active_model_label = short_gemini_badge(cur_model);
                        } else {
                            sess->active_model_label.clear();
                        }
                        if (is_active) {
                            state_.chat.loading = false;
                            state_.mood = MascotMood::Idle;
                            state_.chat.messages.push_back(ChatMessage{false, ans, ""});
                            if (state_.chat.messages.size() > 20) state_.chat.messages.erase(state_.chat.messages.begin());
                            state_.chat.active_model_label = sess->active_model_label;
                        }
                        if (!state_.settings.quiet_mode && !ans.empty()) {
                            do_notify = true;
                            notify_title = translate_ui(state_.settings.language, "Piko replied", "Piko yanıtladı");
                            notify_body = make_reply_notification_preview(ans);
                        }
                        sync_active_chat_to_session_locked();
                        chats_copy = state_.chat_sessions;
                        chat_active = state_.active_chat_index;
                        do_save_chats = true;
                    }
                    if (attempt > 0 && prev_was_perm && state_.settings.ai_provider == AiProvider::Gemini) {
                        state_.settings.ai_model = cur_model;
                        to_save = state_.settings;
                        do_save = true;
                    }
                }
                if (platform_) {
                    if (do_save_chats) save_chats(platform_->config_dir(), chats_copy, chat_active);
                    if (do_save) save_settings(platform_->config_dir(), to_save);
                    if (do_notify) platform_->show_notification(notify_title, notify_body);
                    platform_->wake_ui();
                }
                return;
            }

            std::string final_err = (!resp.error.empty() && resp.status == 0)
                                        ? one_line_trim(resp.error, 240)
                                        : (err.empty() ? parse_api_error_message(resp.status, resp.body, resp.error)
                                                       : one_line_trim(err, 240));
            if (!omit_thinking && is_thinking_config_error(resp.status, final_err)) {
                send_gemini_with_fallback(
                    api_key, std::move(history), std::move(prompt), std::move(screenshot_b64),
                    is_test, use_stream, attempt, std::move(candidates), true, prev_was_perm, session_id, req_gen);
                return;
            }
            bool perm = is_model_permanently_unavailable(resp.status, final_err);
            bool trans = is_model_transiently_unavailable(resp.status, final_err);
            if ((perm || trans) && attempt + 1 < candidates.size()) {
                send_gemini_with_fallback(
                    api_key, std::move(history), std::move(prompt), std::move(screenshot_b64),
                    is_test, use_stream, attempt + 1, std::move(candidates), false, prev_was_perm || perm, session_id, req_gen);
                return;
            }

            {
                std::lock_guard<std::mutex> lock(mu_);
                if (is_test) {
                    state_.ai_testing = false;
                    state_.ai_test_ok = false;
                    state_.ai_test_status = one_line_trim(final_err, 160);
                } else {
                    ChatSession* sess = find_chat_session_locked(session_id);
                    if (!sess || sess->req_gen != req_gen) return;
                    bool is_active = (!state_.chat_sessions.empty() &&
                                      state_.chat_sessions[state_.active_chat_index].id == session_id);
                    sess->loading = false;
                    sess->error = final_err;
                    if (is_active) {
                        state_.chat.loading = false;
                        state_.mood = MascotMood::Idle;
                        state_.chat.error = final_err;
                    }
                }
            }
            if (platform_) platform_->wake_ui();
        });
}

void AppController::send_chat_request() {
    if (!platform_) return;
    flush_settings_if_dirty();

    Settings cfg;
    std::string prompt;
    std::string b64;
    std::vector<ChatMessage> history;
    bool has_shot = false;
    bool missing_key = false;
    bool expanded_grew = false;
    uint64_t sess_id = 0;
    uint64_t req_gen = 0;
    std::vector<ChatSession> chats_copy;
    int chat_active = 0;
    AppState snap;
    {
        std::lock_guard<std::mutex> lock(mu_);
        ensure_chat_session_locked();
        cfg = state_.settings;
        cfg.api_key = sanitize_single_line(cfg.api_key, false);
        cfg.ai_model = sanitize_single_line(cfg.ai_model, false);
        prompt = sanitize_single_line(state_.chat.input, false);
        if (prompt.empty()) {
            if (!state_.chat.has_screenshot) return;
            prompt = translate_ui(cfg.language,
                                  "What is happening in this window? Summarize briefly.",
                                  "Bu ekranda ne oluyor? Kısaca açıkla.");
        }
        if (!state_.is_online) {
            state_.chat.error = translate_ui(cfg.language, "Connect to the internet.", "İnternete bağlanın.");
            missing_key = true;
        } else if (cfg.api_key.empty()) {
            state_.chat.error = translate_ui(cfg.language,
                                               "Add your API key in Settings (•••) -> Piko AI.",
                                               "Ayarlar (•••) -> Piko AI içinden API anahtarı ekleyin.");
            missing_key = true;
        } else {
            b64 = state_.chat.image_base64;
            has_shot = state_.chat.has_screenshot && !b64.empty();
            history = state_.chat.messages;
            bool was_empty = state_.chat.messages.empty();
            ChatSession& cs = state_.chat_sessions[state_.active_chat_index];
            sess_id = cs.id;
            req_gen = ++cs.req_gen;
            if (cs.title.empty()) {
                cs.title = truncate_utf8_chars(prompt, 22);
            }
            ChatMessage um{true, prompt, has_shot ? state_.chat.target_window : ""};
            state_.chat.messages.push_back(um);
            if (state_.chat.messages.size() > 20) {
                state_.chat.messages.erase(state_.chat.messages.begin());
            }
            state_.chat.input.clear();
            state_.chat.loading = true;
            state_.chat.error.clear();
            state_.chat.active_model_label.clear();
            state_.chat.auto_scroll_bottom = true;
            state_.chat.has_screenshot = false;
            state_.chat.image_base64.clear();
            state_.chat.target_window.clear();
            cs.unread_reply = false;
            reset_caret_locked();
            sync_active_chat_to_session_locked();
            chats_copy = state_.chat_sessions;
            chat_active = state_.active_chat_index;
            state_.mood = MascotMood::Thinking;
            if (was_empty) {
                recalc_targets_locked();
                expanded_grew = true;
                snap = state_;
            }
        }
    }
    if (missing_key) {
        platform_->request_redraw();
        return;
    }
    save_chats(platform_->config_dir(), chats_copy, chat_active);
    if (expanded_grew) sync_window_bounds(snap);
    platform_->set_animating(true);
    platform_->request_redraw();

    auto alive = alive_;
    if (cfg.ai_provider == AiProvider::Gemini) {
        std::vector<std::string> candidates = {"gemini-3.5-flash-lite"};
        send_gemini_with_fallback(
            cfg.api_key, std::move(history), std::move(prompt), has_shot ? std::move(b64) : std::string(""),
            false, true, 0, std::move(candidates), false, false, sess_id, req_gen);
    } else if (cfg.ai_provider == AiProvider::Anthropic) {
        Json msgs = Json::array();
        size_t start = history.size() > 6 ? (history.size() - 6) : 0;
        for (size_t i = start; i < history.size(); ++i) {
            if (history[i].text.empty()) continue;
            Json pm = Json::object();
            pm["role"] = history[i].is_user ? "user" : "assistant";
            pm["content"] = history[i].text;
            msgs.push_back(std::move(pm));
        }

        Json content = Json::array();
        if (has_shot) {
            Json src = Json::object();
            src["type"] = "base64";
            src["media_type"] = "image/png";
            src["data"] = b64;
            Json img = Json::object();
            img["type"] = "image";
            img["source"] = std::move(src);
            content.push_back(std::move(img));
        }
        Json txt = Json::object();
        txt["type"] = "text";
        txt["text"] = prompt;
        content.push_back(std::move(txt));

        Json msg = Json::object();
        msg["role"] = "user";
        msg["content"] = std::move(content);
        msgs.push_back(std::move(msg));

        Json body = Json::object();
        body["model"] = cfg.ai_model.empty() ? default_model_for_provider(AiProvider::Anthropic) : cfg.ai_model;
        body["max_tokens"] = 1024;
        body["messages"] = std::move(msgs);

        std::map<std::string, std::string> hdrs = {
            {"Content-Type", "application/json"},
            {"x-api-key", cfg.api_key},
            {"anthropic-version", "2023-06-01"},
        };
        platform_->http_post_async("https://api.anthropic.com/v1/messages", hdrs, body.dump(),
            [this, alive, sess_id, req_gen](HttpResponse resp) {
                if (!alive->load()) return;
                bool do_save = false;
                std::vector<ChatSession> scopy;
                int sactive = 0;
                bool do_notify = false;
                std::string ntitle, nbody;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    ChatSession* sess = find_chat_session_locked(sess_id);
                    if (!sess || sess->req_gen != req_gen) return;
                    bool is_active = (!state_.chat_sessions.empty() &&
                                      state_.chat_sessions[state_.active_chat_index].id == sess_id);
                    sess->loading = false;
                    if (is_active) {
                        state_.chat.loading = false;
                        state_.mood = MascotMood::Idle;
                    }
                    if (resp.status >= 200 && resp.status < 300) {
                        Json j;
                        if (Json::parse(resp.body, j) && j.get("content").is_array() && !j.get("content").as_array().empty()) {
                            std::string ans = j.get("content").as_array().front().get("text").as_string_or("");
                            sess->messages.push_back(ChatMessage{false, ans, ""});
                            if (sess->messages.size() > 20) sess->messages.erase(sess->messages.begin());
                            if (!is_active) sess->unread_reply = true;
                            if (is_active) {
                                state_.chat.messages.push_back(ChatMessage{false, ans, ""});
                                if (state_.chat.messages.size() > 20) state_.chat.messages.erase(state_.chat.messages.begin());
                            }
                            if (!state_.settings.quiet_mode && !ans.empty()) {
                                do_notify = true;
                                ntitle = translate_ui(state_.settings.language, "Piko replied", "Piko yanıtladı");
                                nbody = make_reply_notification_preview(ans);
                            }
                            sync_active_chat_to_session_locked();
                            scopy = state_.chat_sessions;
                            sactive = state_.active_chat_index;
                            do_save = true;
                        } else {
                            sess->error = "Empty Anthropic response.";
                            if (is_active) state_.chat.error = sess->error;
                        }
                    } else {
                        sess->error = parse_api_error_message(resp.status, resp.body, resp.error);
                        if (is_active) state_.chat.error = sess->error;
                    }
                }
                if (platform_) {
                    if (do_save) save_chats(platform_->config_dir(), scopy, sactive);
                    if (do_notify) platform_->show_notification(ntitle, nbody);
                    platform_->wake_ui();
                }
            });
    } else {
        Json msgs = Json::array();
        size_t start = history.size() > 6 ? (history.size() - 6) : 0;
        for (size_t i = start; i < history.size(); ++i) {
            if (history[i].text.empty()) continue;
            Json pm = Json::object();
            pm["role"] = history[i].is_user ? "user" : "assistant";
            pm["content"] = history[i].text;
            msgs.push_back(std::move(pm));
        }

        Json content = Json::array();
        Json txt = Json::object();
        txt["type"] = "text";
        txt["text"] = prompt;
        content.push_back(std::move(txt));
        if (has_shot) {
            Json url_obj = Json::object();
            url_obj["url"] = "data:image/png;base64," + b64;
            Json img = Json::object();
            img["type"] = "image_url";
            img["image_url"] = std::move(url_obj);
            content.push_back(std::move(img));
        }
        Json msg = Json::object();
        msg["role"] = "user";
        msg["content"] = std::move(content);
        msgs.push_back(std::move(msg));

        Json body = Json::object();
        body["model"] = cfg.ai_model.empty() ? default_model_for_provider(AiProvider::OpenAI) : cfg.ai_model;
        body["max_tokens"] = 1024;
        body["messages"] = std::move(msgs);

        std::map<std::string, std::string> hdrs = {
            {"Content-Type", "application/json"},
            {"Authorization", "Bearer " + cfg.api_key},
        };
        platform_->http_post_async("https://api.openai.com/v1/chat/completions", hdrs, body.dump(),
            [this, alive, sess_id, req_gen](HttpResponse resp) {
                if (!alive->load()) return;
                bool do_save = false;
                std::vector<ChatSession> scopy;
                int sactive = 0;
                bool do_notify = false;
                std::string ntitle, nbody;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    ChatSession* sess = find_chat_session_locked(sess_id);
                    if (!sess || sess->req_gen != req_gen) return;
                    bool is_active = (!state_.chat_sessions.empty() &&
                                      state_.chat_sessions[state_.active_chat_index].id == sess_id);
                    sess->loading = false;
                    if (is_active) {
                        state_.chat.loading = false;
                        state_.mood = MascotMood::Idle;
                    }
                    if (resp.status >= 200 && resp.status < 300) {
                        Json j;
                        if (Json::parse(resp.body, j) && j.get("choices").is_array() && !j.get("choices").as_array().empty()) {
                            std::string ans =
                                j.get("choices").as_array().front().get("message").get("content").as_string_or("");
                            sess->messages.push_back(ChatMessage{false, ans, ""});
                            if (sess->messages.size() > 20) sess->messages.erase(sess->messages.begin());
                            if (!is_active) sess->unread_reply = true;
                            if (is_active) {
                                state_.chat.messages.push_back(ChatMessage{false, ans, ""});
                                if (state_.chat.messages.size() > 20) state_.chat.messages.erase(state_.chat.messages.begin());
                            }
                            if (!state_.settings.quiet_mode && !ans.empty()) {
                                do_notify = true;
                                ntitle = translate_ui(state_.settings.language, "Piko replied", "Piko yanıtladı");
                                nbody = make_reply_notification_preview(ans);
                            }
                            sync_active_chat_to_session_locked();
                            scopy = state_.chat_sessions;
                            sactive = state_.active_chat_index;
                            do_save = true;
                        } else {
                            sess->error = "Empty OpenAI response.";
                            if (is_active) state_.chat.error = sess->error;
                        }
                    } else {
                        sess->error = parse_api_error_message(resp.status, resp.body, resp.error);
                        if (is_active) state_.chat.error = sess->error;
                    }
                }
                if (platform_) {
                    if (do_save) save_chats(platform_->config_dir(), scopy, sactive);
                    if (do_notify) platform_->show_notification(ntitle, nbody);
                    platform_->wake_ui();
                }
            });
    }
}

void AppController::test_ai_settings() {
    if (!platform_) return;
    Settings cfg;
    bool empty_key = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        state_.settings.api_key = sanitize_single_line(state_.settings.api_key, false);
        state_.settings.ai_model = sanitize_single_line(state_.settings.ai_model, false);
        if (state_.settings.ai_model.empty()) {
            state_.settings.ai_model = default_model_for_provider(state_.settings.ai_provider);
        }
        settings_dirty_ = false;
        cfg = state_.settings;
        if (!state_.is_online) {
            empty_key = true;
            state_.ai_testing = false;
            state_.ai_test_ok = false;
            state_.ai_test_status = translate_ui(cfg.language, "Connect to the internet.", "İnternete bağlanın.");
        } else if (cfg.api_key.empty()) {
            empty_key = true;
            state_.ai_testing = false;
            state_.ai_test_ok = false;
            state_.ai_test_status = translate_ui(cfg.language, "API key is empty.", "API anahtarı boş.");
        } else {
            state_.ai_testing = true;
            state_.ai_test_ok = false;
            state_.ai_test_status = translate_ui(cfg.language, "Testing...", "Test ediliyor...");
        }
    }
    save_settings(platform_->config_dir(), cfg);
    if (empty_key) {
        platform_->request_redraw();
        return;
    }
    platform_->set_animating(true);
    platform_->request_redraw();

    auto alive = alive_;
    Language test_lang = cfg.language;
    if (cfg.ai_provider == AiProvider::Gemini) {
        std::vector<std::string> candidates = {"gemini-3.5-flash-lite"};
        send_gemini_with_fallback(
            cfg.api_key, {}, "Reply with only OK.", "",
            true, false, 0, std::move(candidates));
    } else if (cfg.ai_provider == AiProvider::Anthropic) {
        Json msg = Json::object();
        msg["role"] = "user";
        msg["content"] = "Reply with only OK.";
        Json msgs = Json::array();
        msgs.push_back(std::move(msg));
        Json body = Json::object();
        body["model"] = cfg.ai_model;
        body["max_tokens"] = 16;
        body["messages"] = std::move(msgs);
        std::map<std::string, std::string> hdrs = {
            {"Content-Type", "application/json"},
            {"x-api-key", cfg.api_key},
            {"anthropic-version", "2023-06-01"},
        };
        platform_->http_post_async("https://api.anthropic.com/v1/messages", hdrs, body.dump(),
            [this, alive, test_lang](HttpResponse resp) {
                if (!alive->load()) return;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    state_.ai_testing = false;
                    if (resp.status >= 200 && resp.status < 300) {
                        state_.ai_test_ok = true;
                        state_.ai_test_status = translate_ui(test_lang, "Connected!", "Bağlantı başarılı!");
                    } else {
                        state_.ai_test_ok = false;
                        state_.ai_test_status = parse_api_error_message(resp.status, resp.body, resp.error);
                    }
                }
                if (platform_) platform_->wake_ui();
            });
    } else {
        Json msg = Json::object();
        msg["role"] = "user";
        msg["content"] = "Reply with only OK.";
        Json msgs = Json::array();
        msgs.push_back(std::move(msg));
        Json body = Json::object();
        body["model"] = cfg.ai_model;
        body["max_tokens"] = 16;
        body["messages"] = std::move(msgs);
        std::map<std::string, std::string> hdrs = {
            {"Content-Type", "application/json"},
            {"Authorization", "Bearer " + cfg.api_key},
        };
        platform_->http_post_async("https://api.openai.com/v1/chat/completions", hdrs, body.dump(),
            [this, alive, test_lang](HttpResponse resp) {
                if (!alive->load()) return;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    state_.ai_testing = false;
                    if (resp.status >= 200 && resp.status < 300) {
                        state_.ai_test_ok = true;
                        state_.ai_test_status = translate_ui(test_lang, "Connected!", "Bağlantı başarılı!");
                    } else {
                        state_.ai_test_ok = false;
                        state_.ai_test_status = parse_api_error_message(resp.status, resp.body, resp.error);
                    }
                }
                if (platform_) platform_->wake_ui();
            });
    }
}

} // namespace piko

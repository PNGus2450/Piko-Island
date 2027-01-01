#include "spotlight.hpp"
#include "app.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace piko {

namespace fs = std::filesystem;

namespace {

std::string to_ascii_folded_lower(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(std::tolower(c)));
            ++i;
            continue;
        }
        // Fold common Turkish & Western European UTF-8 2-byte sequences cleanly
        if (i + 1 < s.size()) {
            unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
            if (c == 0xC3) {
                if (c1 == 0x87 || c1 == 0xA7) { out.push_back('c'); i += 2; continue; } // Ç ç
                if (c1 == 0x96 || c1 == 0xB6) { out.push_back('o'); i += 2; continue; } // Ö ö
                if (c1 == 0x9C || c1 == 0xBC) { out.push_back('u'); i += 2; continue; } // Ü ü
                if (c1 == 0x80 || c1 == 0x81 || c1 == 0x82 || c1 == 0x84 ||
                    c1 == 0xA0 || c1 == 0xA1 || c1 == 0xA2 || c1 == 0xA4) { out.push_back('a'); i += 2; continue; }
                if (c1 == 0x88 || c1 == 0x89 || c1 == 0x8A || c1 == 0xA8 || c1 == 0xA9 || c1 == 0xAA) { out.push_back('e'); i += 2; continue; }
            } else if (c == 0xC4) {
                if (c1 == 0x9E || c1 == 0x9F) { out.push_back('g'); i += 2; continue; } // Ğ ğ
                if (c1 == 0xB0 || c1 == 0xB1) { out.push_back('i'); i += 2; continue; } // İ ı
            } else if (c == 0xC5) {
                if (c1 == 0x9E || c1 == 0x9F) { out.push_back('s'); i += 2; continue; } // Ş ş
            }
        }
        out.push_back(static_cast<char>(c));
        ++i;
    }
    return out;
}

std::string trim_copy(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string to_upper_ascii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string to_lower_ascii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

fs::path path_from_utf8(const std::string& u8) {
#ifdef _WIN32
    return fs::u8path(u8);
#else
    return fs::path(u8);
#endif
}

std::string path_to_utf8(const fs::path& p) {
#ifdef _WIN32
    return p.u8string();
#else
    return p.string();
#endif
}

bool has_control_or_null(const std::string& s) {
    for (unsigned char c : s) {
        if (c < 0x20 || c == 0x7F) return true;
    }
    return false;
}

bool is_unc_or_device_path(const std::string& s) {
    if (s.size() >= 2 && s[0] == '\\' && s[1] == '\\') return true;
    if (s.size() >= 2 && s[0] == '/' && s[1] == '/') return true;
    return false;
}

std::string normalize_cmp_path(const std::string& raw) {
    std::string out = raw;
    for (char& ch : out) {
        if (ch == '\\') ch = '/';
    }
    while (out.size() > 1 && out.back() == '/') {
#ifdef _WIN32
        if (out.size() == 3 && out[1] == ':') break;
#endif
        out.pop_back();
    }
#ifdef _WIN32
    out = to_lower_ascii(out);
#endif
    return out;
}

std::string format_bytes_tr_en(uint64_t bytes, Language lang) {
    char buf[48];
    if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%llu KB", static_cast<unsigned long long>(bytes / 1024ULL));
    } else {
        std::snprintf(buf, sizeof(buf), "%llu %s",
                      static_cast<unsigned long long>(bytes),
                      lang == Language::TR ? "bayt" : "B");
    }
    return buf;
}

std::string format_short_mtime(int64_t epoch) {
    if (epoch <= 0) return "";
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm tm_v {};
#ifdef _WIN32
    if (localtime_s(&tm_v, &tt) != 0) return "";
#else
    if (!localtime_r(&tt, &tm_v)) return "";
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d.%02d.%04d %02d:%02d",
                  tm_v.tm_mday, tm_v.tm_mon + 1, tm_v.tm_year + 1900, tm_v.tm_hour, tm_v.tm_min);
    return buf;
}

std::string file_kind_label(const SpotlightFileEntry& fe, Language lang) {
    if (fe.is_dir) return translate_ui(lang, "Folder", "Klasör");
    const std::string& e = fe.ext_upper;
    if (e == "PDF") return "PDF";
    if (e == "PNG" || e == "JPG" || e == "JPEG" || e == "WEBP" || e == "HEIC" || e == "GIF" || e == "SVG" || e == "ICO") {
        return translate_ui(lang, "Image", "Görsel");
    }
    if (e == "MP4" || e == "MOV" || e == "MKV" || e == "WEBM" || e == "AVI") {
        return translate_ui(lang, "Video", "Video");
    }
    if (e == "MP3" || e == "WAV" || e == "FLAC" || e == "M4A" || e == "OGG") {
        return translate_ui(lang, "Audio", "Ses");
    }
    if (e == "ZIP" || e == "RAR" || e == "7Z" || e == "TAR" || e == "GZ" || e == "DMG") {
        return translate_ui(lang, "Archive", "Arşiv");
    }
    if (e == "DOC" || e == "DOCX" || e == "TXT" || e == "MD" || e == "RTF" || e == "XLSX" || e == "CSV" || e == "PPTX") {
        return translate_ui(lang, "Document", "Belge");
    }
    if (e == "CPP" || e == "HPP" || e == "H" || e == "C" || e == "PY" || e == "TS" || e == "JSON" || e == "HTML" || e == "CSS") {
        return translate_ui(lang, "Source", "Kod");
    }
    if (fe.is_risky_exec) {
        return translate_ui(lang, "Executable", "Uygulama / Betik");
    }
    return translate_ui(lang, "Document", "Belge");
}

int fuzzy_match_score(const std::string& haystack_folded, const std::string& needle_folded) {
    if (needle_folded.empty()) return 1;
    if (haystack_folded.empty()) return 0;
    if (haystack_folded == needle_folded) return 1000;
    if (haystack_folded.rfind(needle_folded, 0) == 0) {
        int len_pen = static_cast<int>(std::min<size_t>(120, haystack_folded.size() - needle_folded.size()));
        return 780 - len_pen;
    }
    size_t pos = haystack_folded.find(needle_folded);
    if (pos != std::string::npos) {
        bool word_start = (pos == 0 ||
                           haystack_folded[pos - 1] == ' ' ||
                           haystack_folded[pos - 1] == '-' ||
                           haystack_folded[pos - 1] == '_' ||
                           haystack_folded[pos - 1] == '.' ||
                           haystack_folded[pos - 1] == '/');
        int base = word_start ? 560 : 410;
        int pen = static_cast<int>(std::min<size_t>(120, pos * 2 + (haystack_folded.size() - needle_folded.size())));
        return std::max(220, base - pen);
    }

    // Subsequence fuzzy match (e.g. "pisl" -> "piko island")
    size_t qi = 0;
    size_t first_hit = std::string::npos;
    size_t last_hit = 0;
    int consec = 0;
    int bonus = 0;
    for (size_t hi = 0; hi < haystack_folded.size() && qi < needle_folded.size(); ++hi) {
        if (haystack_folded[hi] == needle_folded[qi]) {
            if (first_hit == std::string::npos) first_hit = hi;
            if (hi == 0 || haystack_folded[hi - 1] == ' ' || haystack_folded[hi - 1] == '-' ||
                haystack_folded[hi - 1] == '_' || haystack_folded[hi - 1] == '.') {
                bonus += 18;
            }
            if (qi > 0 && hi == last_hit + 1) {
                ++consec;
                bonus += consec * 10;
            } else {
                consec = 0;
            }
            last_hit = hi;
            ++qi;
        }
    }
    if (qi == needle_folded.size() && first_hit != std::string::npos) {
        int span = static_cast<int>(last_hit - first_hit + 1);
        int compact = std::max(0, 120 - (span - static_cast<int>(needle_folded.size())) * 6);
        return std::max(80, 150 + compact + bonus);
    }
    return 0;
}

std::string format_clean_number(double v) {
    if (!std::isfinite(v)) return "";
    if (std::fabs(v) < 1e-12) return "0";
    double rounded = std::round(v);
    if (std::fabs(v - rounded) < 1e-9 && std::fabs(v) < 1e15) {
        long long iv = static_cast<long long>(rounded);
        return std::to_string(iv);
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.6f", v);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

// Pure recursive-descent math parser (bounded depth, zero eval/shell)
struct MathParser {
    const std::string& src;
    size_t pos = 0;
    int depth = 0;
    bool has_op_or_func = false;
    bool err = false;

    void skip_ws() {
        while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos]))) ++pos;
    }

    double parse_expr() {
        if (++depth > 32) { err = true; return 0.0; }
        double left = parse_term();
        while (!err) {
            skip_ws();
            if (pos < src.size() && (src[pos] == '+' || src[pos] == '-')) {
                char op = src[pos++];
                has_op_or_func = true;
                double right = parse_term();
                // Support "200 + 18%" or "500 - 25%"
                skip_ws();
                if (pos < src.size() && src[pos] == '%') {
                    ++pos;
                    right = left * (right / 100.0);
                }
                left = (op == '+') ? (left + right) : (left - right);
            } else {
                break;
            }
        }
        --depth;
        return left;
    }

    double parse_term() {
        double left = parse_power();
        while (!err) {
            skip_ws();
            if (pos < src.size() && (src[pos] == '*' || src[pos] == '/' || src[pos] == 'x' || src[pos] == 'X')) {
                char op = src[pos++];
                has_op_or_func = true;
                double right = parse_power();
                if (op == '/') {
                    if (std::fabs(right) < 1e-15) { err = true; return 0.0; }
                    left /= right;
                } else {
                    left *= right;
                }
            } else {
                break;
            }
        }
        return left;
    }

    double parse_power() {
        double base = parse_unary();
        skip_ws();
        if (!err && pos < src.size() && src[pos] == '^') {
            ++pos;
            has_op_or_func = true;
            double exp_v = parse_power();
            double r = std::pow(base, exp_v);
            if (!std::isfinite(r)) { err = true; return 0.0; }
            return r;
        }
        return base;
    }

    double parse_unary() {
        skip_ws();
        if (pos < src.size() && src[pos] == '+') {
            ++pos;
            return parse_unary();
        }
        if (pos < src.size() && src[pos] == '-') {
            ++pos;
            return -parse_unary();
        }
        return parse_primary();
    }

    double parse_primary() {
        skip_ws();
        if (pos >= src.size()) { err = true; return 0.0; }
        if (src[pos] == '(') {
            ++pos;
            double v = parse_expr();
            skip_ws();
            if (pos >= src.size() || src[pos] != ')') { err = true; return 0.0; }
            ++pos;
            return v;
        }
        if (std::isalpha(static_cast<unsigned char>(src[pos]))) {
            size_t start = pos;
            while (pos < src.size() && std::isalpha(static_cast<unsigned char>(src[pos]))) ++pos;
            std::string ident = to_lower_ascii(src.substr(start, pos - start));
            if (ident == "pi") { has_op_or_func = true; return 3.14159265358979323846; }
            skip_ws();
            if (pos < src.size() && src[pos] == '(') {
                ++pos;
                has_op_or_func = true;
                double arg = parse_expr();
                skip_ws();
                if (pos >= src.size() || src[pos] != ')') { err = true; return 0.0; }
                ++pos;
                if (ident == "sqrt") {
                    if (arg < 0.0) { err = true; return 0.0; }
                    return std::sqrt(arg);
                }
                if (ident == "abs") return std::fabs(arg);
                if (ident == "sin") return std::sin(arg);
                if (ident == "cos") return std::cos(arg);
                if (ident == "tan") return std::tan(arg);
                if (ident == "log") {
                    if (arg <= 0.0) { err = true; return 0.0; }
                    return std::log10(arg);
                }
                if (ident == "ln") {
                    if (arg <= 0.0) { err = true; return 0.0; }
                    return std::log(arg);
                }
            }
            err = true;
            return 0.0;
        }
        if (std::isdigit(static_cast<unsigned char>(src[pos])) || src[pos] == '.') {
            size_t start = pos;
            bool has_dot = false;
            while (pos < src.size()) {
                char c = src[pos];
                if (std::isdigit(static_cast<unsigned char>(c))) {
                    ++pos;
                } else if ((c == '.' || c == ',') && !has_dot) {
                    has_dot = true;
                    ++pos;
                } else {
                    break;
                }
            }
            std::string num_s = src.substr(start, pos - start);
            for (char& c : num_s) {
                if (c == ',') c = '.';
            }
            char* ep = nullptr;
            double v = std::strtod(num_s.c_str(), &ep);
            if (ep == num_s.c_str() || !std::isfinite(v)) { err = true; return 0.0; }
            return v;
        }
        err = true;
        return 0.0;
    }
};

bool try_unit_conversion(
    const std::string& raw,
    Language lang,
    std::string& out_answer,
    std::string& out_detail) {
    // Format: "<num> <unit_a> to <unit_b>" or "<num> <unit_a> -> <unit_b>" or "<num> <unit_a> in <unit_b>"
    std::string s = trim_copy(raw);
    std::vector<std::string> toks;
    std::istringstream iss(s);
    std::string tok;
    while (iss >> tok) {
        toks.push_back(to_lower_ascii(tok));
    }
    if (toks.size() != 4) return false;
    if (toks[2] != "to" && toks[2] != "in" && toks[2] != "->" && toks[2] != "=") return false;

    std::string num_s = toks[0];
    for (char& c : num_s) if (c == ',') c = '.';
    char* ep = nullptr;
    double val = std::strtod(num_s.c_str(), &ep);
    if (ep != num_s.c_str() + num_s.size() || !std::isfinite(val)) return false;

    const std::string& u1 = toks[1];
    const std::string& u2 = toks[3];
    if (u1 == u2) return false;

    auto length_to_m = [](const std::string& u, double& f) -> bool {
        if (u == "mm") { f = 0.001; return true; }
        if (u == "cm") { f = 0.01; return true; }
        if (u == "m") { f = 1.0; return true; }
        if (u == "km") { f = 1000.0; return true; }
        if (u == "in" || u == "inch") { f = 0.0254; return true; }
        if (u == "ft" || u == "feet") { f = 0.3048; return true; }
        if (u == "yd") { f = 0.9144; return true; }
        if (u == "mi" || u == "mile") { f = 1609.344; return true; }
        return false;
    };
    auto weight_to_kg = [](const std::string& u, double& f) -> bool {
        if (u == "mg") { f = 1e-6; return true; }
        if (u == "g") { f = 0.001; return true; }
        if (u == "kg") { f = 1.0; return true; }
        if (u == "oz") { f = 0.028349523125; return true; }
        if (u == "lb" || u == "lbs") { f = 0.45359237; return true; }
        return false;
    };
    auto data_to_bytes = [](const std::string& u, double& f) -> bool {
        if (u == "b" || u == "byte") { f = 1.0; return true; }
        if (u == "kb") { f = 1024.0; return true; }
        if (u == "mb") { f = 1024.0 * 1024.0; return true; }
        if (u == "gb") { f = 1024.0 * 1024.0 * 1024.0; return true; }
        if (u == "tb") { f = 1024.0 * 1024.0 * 1024.0 * 1024.0; return true; }
        return false;
    };
    auto time_to_sec = [](const std::string& u, double& f) -> bool {
        if (u == "s" || u == "sec" || u == "sn") { f = 1.0; return true; }
        if (u == "min" || u == "dk") { f = 60.0; return true; }
        if (u == "h" || u == "hr" || u == "saat") { f = 3600.0; return true; }
        if (u == "d" || u == "day" || u == "gun") { f = 86400.0; return true; }
        return false;
    };

    double f1 = 0.0, f2 = 0.0;
    double res = 0.0;
    bool ok = false;
    std::string suffix = u2;
    if (length_to_m(u1, f1) && length_to_m(u2, f2)) {
        res = val * f1 / f2;
        ok = true;
    } else if (weight_to_kg(u1, f1) && weight_to_kg(u2, f2)) {
        res = val * f1 / f2;
        ok = true;
    } else if (data_to_bytes(u1, f1) && data_to_bytes(u2, f2)) {
        res = val * f1 / f2;
        suffix = to_upper_ascii(u2);
        ok = true;
    } else if (time_to_sec(u1, f1) && time_to_sec(u2, f2)) {
        res = val * f1 / f2;
        ok = true;
    } else if ((u1 == "c" || u1 == "f" || u1 == "k") && (u2 == "c" || u2 == "f" || u2 == "k")) {
        double c = val;
        if (u1 == "f") c = (val - 32.0) * 5.0 / 9.0;
        else if (u1 == "k") c = val - 273.15;
        if (u2 == "c") { res = c; suffix = "°C"; }
        else if (u2 == "f") { res = c * 9.0 / 5.0 + 32.0; suffix = "°F"; }
        else { res = c + 273.15; suffix = "K"; }
        ok = true;
    }

    if (!ok || !std::isfinite(res)) return false;
    out_answer = format_clean_number(res) + " " + suffix;
    out_detail = translate_ui(lang, "Unit Converter · Press Enter to copy", "Birim Çevirici · Kopyalamak için Enter");
    return true;
}

} // namespace

bool is_sensitive_segment_name(const std::string& name_lower) {
    if (name_lower.empty()) return true;
    if (name_lower[0] == '.') return true; // All hidden dotfiles & dotdirs (.ssh, .gnupg, .aws, .git, .env, .gemini...)
    static const std::unordered_set<std::string> kBlocked = {
        "appdata", "library", "keychains", "credentials", "credential",
        "passwords", "password", "vault", "1password", "bitwarden", "keepass",
        "cookies", "login data", "wallet", "wallets", "keystore", "gnupg",
        "node_modules", "__pycache__", "venv", "target", "windows", "system32",
        "programdata", "recovery", "$recycle.bin", "system volume information",
        "private", "etc", "var", "usr", "bin", "sbin", "proc", "sys", "dev"
    };
    return kBlocked.count(name_lower) > 0;
}

bool is_sensitive_filename(const std::string& name_lower) {
    if (name_lower.empty()) return true;
    if (name_lower[0] == '.') return true;
    static const std::unordered_set<std::string> kBlockedNames = {
        "id_rsa", "id_ed25519", "id_ecdsa", "id_dsa", "known_hosts", "authorized_keys",
        "credentials", "credentials.json", "secrets", "secrets.json", "config.json",
        "shadow", "passwd", "sam", "ntds.dit", "wallet.dat", "master.key",
        "login data", "cookies", "web data", "local state"
    };
    if (kBlockedNames.count(name_lower) > 0) return true;
    size_t dot = name_lower.rfind('.');
    if (dot != std::string::npos) {
        std::string ext = name_lower.substr(dot);
        static const std::unordered_set<std::string> kBlockedExts = {
            ".pem", ".key", ".p12", ".pfx", ".kdbx", ".ovpn", ".jks",
            ".keystore", ".ppk", ".asc", ".gpg", ".env", ".secret"
        };
        if (kBlockedExts.count(ext) > 0) return true;
    }
    return false;
}

bool is_risky_executable_extension(const std::string& ext_lower) {
    if (ext_lower.empty()) return false;
    static const std::unordered_set<std::string> kRisky = {
        ".exe", ".bat", ".cmd", ".ps1", ".psm1", ".vbs", ".vbe",
        ".js", ".jse", ".wsf", ".wsh", ".hta", ".scr", ".msi", ".msp",
        ".com", ".pif", ".reg", ".sh", ".bash", ".zsh", ".command",
        ".pkg", ".dmg", ".appimage", ".run", ".jar", ".lnk", ".url",
        ".inf", ".dll", ".cpl", ".msc", ".app"
    };
    return kRisky.count(ext_lower) > 0;
}

std::vector<std::string> safe_spotlight_roots(const std::string& home_dir) {
    std::vector<std::string> roots;
    if (home_dir.empty() || has_control_or_null(home_dir) || is_unc_or_device_path(home_dir)) {
        return roots;
    }
    static constexpr const char* kSafeSubs[] = {
        "Desktop", "Documents", "Downloads", "Pictures", "Music", "Videos", "Movies"
    };
    fs::path base = path_from_utf8(home_dir);
    std::unordered_set<std::string> seen;
    for (const char* sub : kSafeSubs) {
        std::error_code ec;
        fs::path p = base / sub;
        fs::file_status sst = fs::symlink_status(p, ec);
        if (ec || fs::is_symlink(sst) || !fs::is_directory(sst)) continue;
        fs::path canon = fs::canonical(p, ec);
        if (ec) continue;
        std::string u8 = path_to_utf8(canon);
        std::string norm = normalize_cmp_path(u8);
        if (seen.insert(norm).second) {
            roots.push_back(u8);
        }
    }
    return roots;
}

bool is_path_within_safe_roots(
    const std::string& raw_path,
    const std::vector<std::string>& canonical_roots) {
    if (raw_path.empty() || canonical_roots.empty()) return false;
    if (has_control_or_null(raw_path) || is_unc_or_device_path(raw_path)) return false;

    std::error_code ec;
    fs::path p = path_from_utf8(raw_path);
    fs::file_status sst = fs::symlink_status(p, ec);
    if (ec || !fs::exists(sst) || fs::is_symlink(sst)) return false;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesW(p.wstring().c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return false;
    }
#endif

    fs::path canon = fs::canonical(p, ec);
    if (ec) return false;
    std::string norm_target = normalize_cmp_path(path_to_utf8(canon));

    bool under_root = false;
    std::string matched_root;
    for (const auto& r : canonical_roots) {
        std::string nr = normalize_cmp_path(r);
        if (nr.empty()) continue;
        if (norm_target == nr ||
            (norm_target.size() > nr.size() &&
             norm_target.compare(0, nr.size(), nr) == 0 &&
             norm_target[nr.size()] == '/')) {
            under_root = true;
            matched_root = nr;
            break;
        }
    }
    if (!under_root) return false;

    // Validate every path segment strictly inside the matched root against sensitive names/files
    std::string rel = (norm_target.size() > matched_root.size())
                          ? norm_target.substr(matched_root.size() + 1)
                          : "";
    size_t pos = 0;
    while (pos < rel.size()) {
        size_t slash = rel.find('/', pos);
        std::string seg = (slash == std::string::npos) ? rel.substr(pos) : rel.substr(pos, slash - pos);
        std::string seg_low = to_lower_ascii(seg);
        if (slash != std::string::npos) {
            if (is_sensitive_segment_name(seg_low)) return false;
            pos = slash + 1;
        } else {
            if (is_sensitive_segment_name(seg_low)) return false;
            if (!fs::is_directory(sst) && is_sensitive_filename(seg_low)) return false;
            break;
        }
    }
    return true;
}

std::vector<SpotlightFileEntry> scan_safe_user_files(
    const std::string& home_dir,
    size_t max_entries,
    int max_depth) {
    std::vector<SpotlightFileEntry> out;
    std::vector<std::string> roots = safe_spotlight_roots(home_dir);
    if (roots.empty() || max_entries == 0) return out;

    out.reserve(std::min<size_t>(max_entries, 1024));
    for (const auto& root_str : roots) {
        if (out.size() >= max_entries) break;
        fs::path root_p = path_from_utf8(root_str);
        std::error_code ec;
        for (fs::recursive_directory_iterator it(
                 root_p, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::recursive_directory_iterator();
             it.increment(ec)) {
            if (out.size() >= max_entries) break;
            int depth = it.depth();
            fs::path cur_p = it->path();
            std::string fname = path_to_utf8(cur_p.filename());
            std::string low_name = to_lower_ascii(fname);

            std::error_code sec;
            fs::file_status sst = fs::symlink_status(cur_p, sec);
            if (sec || fs::is_symlink(sst)) {
                it.disable_recursion_pending();
                continue;
            }
#ifdef _WIN32
            DWORD attrs = GetFileAttributesW(cur_p.wstring().c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES &&
                (attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN))) {
                it.disable_recursion_pending();
                continue;
            }
#endif
            bool is_dir = fs::is_directory(sst);
            std::string dir_ext_low;
            if (is_dir) {
                dir_ext_low = to_lower_ascii(path_to_utf8(cur_p.extension()));
                bool opaque_bundle = (dir_ext_low == ".app" || dir_ext_low == ".pkg" ||
                                      dir_ext_low == ".bundle" || dir_ext_low == ".framework" ||
                                      dir_ext_low == ".xcodeproj" || dir_ext_low == ".photoslibrary" ||
                                      dir_ext_low == ".appex");
                if (is_sensitive_segment_name(low_name) || opaque_bundle || depth >= max_depth) {
                    it.disable_recursion_pending();
                }
                if (is_sensitive_segment_name(low_name)) continue;
            } else {
                if (!fs::is_regular_file(sst)) continue;
                if (is_sensitive_filename(low_name)) continue;
            }

            SpotlightFileEntry fe;
            fe.name = fname;
            fe.path = path_to_utf8(cur_p);
            fe.parent_name = path_to_utf8(cur_p.parent_path().filename());
            fe.is_dir = is_dir;
            if (is_dir) {
                if (!dir_ext_low.empty()) {
                    fe.is_risky_exec = is_risky_executable_extension(dir_ext_low);
                }
            } else {
                std::string ext = path_to_utf8(cur_p.extension());
                std::string ext_low = to_lower_ascii(ext);
                fe.is_risky_exec = is_risky_executable_extension(ext_low);
                if (ext.size() > 1 && ext[0] == '.') {
                    fe.ext_upper = to_upper_ascii(ext.substr(1));
                }
                std::error_code fsec;
                uint64_t fsz = fs::file_size(cur_p, fsec);
                fe.size_bytes = fsec ? 0 : fsz;
            }
            std::error_code tec;
            auto ftime = fs::last_write_time(cur_p, tec);
            if (!tec) {
                auto sys_now = std::chrono::system_clock::now();
                auto file_now = fs::file_time_type::clock::now();
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - file_now + sys_now);
                fe.modified_epoch = std::chrono::duration_cast<std::chrono::seconds>(
                                        sctp.time_since_epoch())
                                        .count();
            }
            out.push_back(std::move(fe));
        }
    }
    return out;
}

bool evaluate_spotlight_math(
    const std::string& query,
    Language lang,
    std::string& out_answer,
    std::string& out_detail) {
    out_answer.clear();
    out_detail.clear();
    std::string q = trim_copy(query);
    if (q.size() < 2 || q.size() > 128) return false;
    if (q[0] == '=') q = trim_copy(q.substr(1));
    if (q.empty()) return false;

    if (try_unit_conversion(q, lang, out_answer, out_detail)) {
        return true;
    }

    // Handle "<p>% of <n>"
    {
        std::string low = to_lower_ascii(q);
        size_t of_pos = low.find("% of ");
        if (of_pos != std::string::npos) {
            std::string ps = trim_copy(q.substr(0, of_pos));
            std::string ns = trim_copy(q.substr(of_pos + 5));
            for (char& c : ps) if (c == ',') c = '.';
            for (char& c : ns) if (c == ',') c = '.';
            char* e1 = nullptr;
            char* e2 = nullptr;
            double pv = std::strtod(ps.c_str(), &e1);
            double nv = std::strtod(ns.c_str(), &e2);
            if (e1 == ps.c_str() + ps.size() && e2 == ns.c_str() + ns.size() &&
                std::isfinite(pv) && std::isfinite(nv)) {
                double ans = (pv / 100.0) * nv;
                out_answer = format_clean_number(ans);
                out_detail = translate_ui(lang, "Calculator · Press Enter to copy", "Hesap Makinesi · Kopyalamak için Enter");
                return !out_answer.empty();
            }
        }
    }

    MathParser mp{q};
    double val = mp.parse_expr();
    mp.skip_ws();
    if (mp.err || mp.pos != q.size() || !mp.has_op_or_func || !std::isfinite(val)) {
        return false;
    }
    out_answer = format_clean_number(val);
    if (out_answer.empty()) return false;
    out_detail = translate_ui(lang, "Calculator · Press Enter to copy", "Hesap Makinesi · Kopyalamak için Enter");
    return true;
}

std::vector<SpotlightResult> build_spotlight_results(
    const std::string& raw_query,
    SpotlightScope scope,
    Language lang,
    bool is_macos,
    const std::vector<AppEntry>& apps,
    const std::vector<SpotlightFileEntry>& files,
    const std::vector<ClipItem>& clips,
    size_t max_results) {
    (void)is_macos;
    std::vector<SpotlightResult> results;
    std::string q = trim_copy(raw_query);
    std::string q_fold = to_ascii_folded_lower(q);

    // 1. Instant Calculator / Unit Converter (highest priority when query evaluates)
    if (!q.empty() && (scope == SpotlightScope::All || scope == SpotlightScope::Actions)) {
        std::string ans, det;
        if (evaluate_spotlight_math(q, lang, ans, det)) {
            SpotlightResult r;
            r.kind = SpotlightItemKind::Calculator;
            r.title = "= " + ans;
            r.subtitle = det;
            r.action_hint = translate_ui(lang, "Copy", "Kopyala");
            r.payload = ans;
            r.score = 2000;
            results.push_back(std::move(r));
        }
    }

    // 2. Smart Direct Prefixes (timer N, g ..., yt ..., gh ..., ? ..., ai ..., https://...)
    if (!q.empty() && (scope == SpotlightScope::All || scope == SpotlightScope::Actions)) {
        // Direct URL
        std::string q_low = to_lower_ascii(q);
        if (q_low.rfind("https://", 0) == 0 || q_low.rfind("http://", 0) == 0) {
            if (is_safe_http_url(q)) {
                SpotlightResult r;
                r.kind = SpotlightItemKind::WebSearch;
                r.title = q;
                r.subtitle = translate_ui(lang, "Open URL in browser", "Bağlantıyı tarayıcıda aç");
                r.action_hint = translate_ui(lang, "Open", "Aç");
                r.payload = q;
                r.score = 1600;
                results.push_back(std::move(r));
            }
        }
        // Quick Focus Timer: "timer 25" or "sayac 15"
        if (q_fold.rfind("timer ", 0) == 0 || q_fold.rfind("sayac ", 0) == 0) {
            std::string num_part = trim_copy(q.substr(q.find(' ') + 1));
            int mins = std::atoi(num_part.c_str());
            if (mins >= 1 && mins <= 180) {
                SpotlightResult r;
                r.kind = SpotlightItemKind::Action;
                r.title = std::string(translate_ui(lang, "Start Focus Timer: ", "Odak Sayacını Başlat: ")) +
                          std::to_string(mins) + (lang == Language::TR ? " dk" : " min");
                r.subtitle = translate_ui(lang, "Piko Clock · Starts immediately", "Piko Saat · Hemen başlar");
                r.action_hint = translate_ui(lang, "Start", "Başlat");
                r.payload = "timer:" + std::to_string(mins);
                r.score = 1800;
                results.push_back(std::move(r));
            }
        }
        // Quick Web Search bangs: "g ...", "yt ...", "gh ..."
        auto add_bang = [&](const char* prefix, const char* name_en, const char* name_tr, const char* url_base) {
            size_t plen = std::char_traits<char>::length(prefix);
            if (q_low.rfind(prefix, 0) == 0 && q.size() > plen) {
                std::string term = trim_copy(q.substr(plen));
                if (!term.empty()) {
                    SpotlightResult r;
                    r.kind = SpotlightItemKind::WebSearch;
                    r.title = std::string(translate_ui(lang, name_en, name_tr)) + ": " + term;
                    r.subtitle = translate_ui(lang, "Open web search in browser", "Tarayıcıda web araması aç");
                    r.action_hint = translate_ui(lang, "Search", "Ara");
                    r.payload = std::string(url_base) + url_encode(term);
                    r.score = 1850;
                    results.push_back(std::move(r));
                }
            }
        };
        add_bang("g ", "Google", "Google", "https://www.google.com/search?q=");
        add_bang("yt ", "YouTube", "YouTube", "https://www.youtube.com/results?search_query=");
        add_bang("gh ", "GitHub", "GitHub", "https://github.com/search?q=");

        // Quick Piko AI ask: "? ..." or "ai ..."
        std::string ai_prompt;
        if (q_low.rfind("? ", 0) == 0 && q.size() > 2) ai_prompt = trim_copy(q.substr(2));
        else if (q_low.rfind("ai ", 0) == 0 && q.size() > 3) ai_prompt = trim_copy(q.substr(3));
        if (!ai_prompt.empty()) {
            SpotlightResult r;
            r.kind = SpotlightItemKind::AskPikoAi;
            r.title = std::string(translate_ui(lang, "Ask Piko AI: ", "Piko AI'ya Sor: ")) + ai_prompt;
            r.subtitle = "Gemini 3.5 Flash-Lite";
            r.action_hint = translate_ui(lang, "Ask", "Sor");
            r.payload = ai_prompt;
            r.score = 1900;
            results.push_back(std::move(r));
        }
    }

    // 3. Installed Applications
    if (scope == SpotlightScope::All || scope == SpotlightScope::Apps) {
        int app_order = 0;
        for (const auto& a : apps) {
            if (a.hidden || a.name.empty() || a.path.empty()) continue;
            int sc = 0;
            if (q_fold.empty()) {
                if (scope == SpotlightScope::Apps) {
                    sc = 500 - app_order;
                } else {
                    continue;
                }
            } else {
                sc = fuzzy_match_score(to_ascii_folded_lower(a.name), q_fold);
                if (sc <= 0) continue;
                sc += 180; // Prefer installed apps slightly over similarly named files
                if (a.pinned) sc += 35;
                sc += std::min(40, a.launch_count * 4);
            }
            SpotlightResult r;
            r.kind = SpotlightItemKind::App;
            r.title = a.name;
            r.subtitle = translate_ui(lang, "Applications", "Uygulamalar");
            r.action_hint = translate_ui(lang, "Open", "Aç");
            r.payload = a.path;
            r.score = sc;
            results.push_back(std::move(r));
            ++app_order;
            if (q_fold.empty() && app_order >= 16) break;
        }
    }

    // 4. Safe Local User Folders & Files
    if (scope == SpotlightScope::All || scope == SpotlightScope::Files) {
        if (q_fold.empty()) {
            if (scope == SpotlightScope::Files) {
                // Show most recently modified safe folders/files
                std::vector<size_t> idxs(files.size());
                for (size_t i = 0; i < files.size(); ++i) idxs[i] = i;
                size_t k = std::min<size_t>(18, idxs.size());
                std::partial_sort(idxs.begin(), idxs.begin() + static_cast<std::ptrdiff_t>(k), idxs.end(),
                                  [&](size_t a, size_t b) {
                                      return files[a].modified_epoch > files[b].modified_epoch;
                                  });
                for (size_t i = 0; i < k; ++i) {
                    const auto& fe = files[idxs[i]];
                    SpotlightResult r;
                    r.kind = fe.is_dir ? SpotlightItemKind::Folder : SpotlightItemKind::File;
                    r.title = fe.name;
                    std::string sub = file_kind_label(fe, lang);
                    if (!fe.is_dir && fe.size_bytes > 0) sub += " · " + format_bytes_tr_en(fe.size_bytes, lang);
                    std::string mt = format_short_mtime(fe.modified_epoch);
                    if (!mt.empty()) sub += " · " + mt;
                    if (!fe.parent_name.empty()) sub += " · " + fe.parent_name;
                    r.subtitle = std::move(sub);
                    r.action_hint = fe.is_risky_exec
                                        ? translate_ui(lang, "Reveal", "Klasörde Göster")
                                        : translate_ui(lang, "Open", "Aç");
                    r.payload = fe.path;
                    r.parent_name = fe.parent_name;
                    r.ext_upper = fe.ext_upper;
                    r.is_risky_exec = fe.is_risky_exec;
                    r.score = 450 - static_cast<int>(i);
                    results.push_back(std::move(r));
                }
            }
        } else {
            struct ScoredFile { size_t idx; int score; };
            std::vector<ScoredFile> matched;
            matched.reserve(64);
            for (size_t i = 0; i < files.size(); ++i) {
                int sc = fuzzy_match_score(to_ascii_folded_lower(files[i].name), q_fold);
                if (sc <= 0) continue;
                if (files[i].is_dir) sc += 45; // Folders slightly boosted
                matched.push_back({i, sc});
            }
            size_t take = std::min<size_t>(18, matched.size());
            std::partial_sort(matched.begin(), matched.begin() + static_cast<std::ptrdiff_t>(take), matched.end(),
                              [&](const ScoredFile& a, const ScoredFile& b) {
                                  if (a.score != b.score) return a.score > b.score;
                                  return files[a.idx].modified_epoch > files[b.idx].modified_epoch;
                              });
            for (size_t i = 0; i < take; ++i) {
                const auto& fe = files[matched[i].idx];
                SpotlightResult r;
                r.kind = fe.is_dir ? SpotlightItemKind::Folder : SpotlightItemKind::File;
                r.title = fe.name;
                std::string sub = file_kind_label(fe, lang);
                if (!fe.is_dir && fe.size_bytes > 0) sub += " · " + format_bytes_tr_en(fe.size_bytes, lang);
                std::string mt = format_short_mtime(fe.modified_epoch);
                if (!mt.empty()) sub += " · " + mt;
                if (!fe.parent_name.empty()) sub += " · " + fe.parent_name;
                r.subtitle = std::move(sub);
                r.action_hint = fe.is_risky_exec
                                    ? translate_ui(lang, "Reveal", "Klasörde Göster")
                                    : translate_ui(lang, "Open", "Aç");
                r.payload = fe.path;
                r.parent_name = fe.parent_name;
                r.ext_upper = fe.ext_upper;
                r.is_risky_exec = fe.is_risky_exec;
                r.score = matched[i].score;
                results.push_back(std::move(r));
            }
        }
    }

    // 5. Built-in Safe Actions & Piko Commands (zero shell, explicit safe whitelist!)
    if (scope == SpotlightScope::All || scope == SpotlightScope::Actions) {
        struct QuickActionSpec {
            const char* id;
            const char* title_en;
            const char* title_tr;
            const char* sub_en;
            const char* sub_tr;
            const char* kw;
        };
        static constexpr QuickActionSpec kActions[] = {
            {"timer:25", "Start 25-Min Focus Timer", "25 Dk Odak Sayacını Başlat",
             "Piko Clock · Focus session", "Piko Saat · Odak oturumu", "timer sayac focus odak pomodoro"},
            {"stopwatch", "Start / Stop Stopwatch", "Kronometreyi Başlat / Durdur",
             "Piko Clock · Stopwatch", "Piko Saat · Kronometre", "stopwatch kronometre saat"},
            {"mute", "Toggle System Mute", "Sistem Sesini Kapat / Aç",
             "System Audio", "Sistem Sesi", "mute sessiz ses audio volume"},
            {"lock", "Lock Screen", "Ekranı Kilitle",
             "System Security", "Sistem Güvenliği", "lock kilitle ekran kilit sleep"},
            {"tab:mail", "Open Gmail Inbox", "Gmail Gelen Kutusunu Aç",
             "Piko Mail", "Piko Posta", "mail gmail posta inbox eposta"},
            {"tab:music", "Open Music Controls", "Müzik Kontrollerini Aç",
             "Piko Music", "Piko Müzik", "music muzik spotify sarki"},
            {"tab:weather", "Open 5-Day Weather", "5 Günlük Hava Durumunu Aç",
             "Piko Weather", "Piko Hava", "weather hava durumu sicaklik"},
            {"tab:calendar", "Open Calendar", "Takvimi Aç",
             "Piko Calendar", "Piko Takvim", "calendar takvim etkinlik"},
            {"tab:tray", "Open File Share Tray", "Dosya Paylaşım Tepsisini Aç",
             "Piko Tray · Wi-Fi QR & Email", "Piko Tepsi · Wi-Fi QR & E-posta", "tray tepsi qr dosya paylas"},
            {"tab:settings", "Open Piko Settings", "Piko Ayarlarını Aç",
             "Piko Settings", "Piko Ayarlar", "settings ayarlar tercihler"},
            {"check_updates", "Check for Updates", "Güncellemeleri Kontrol Et",
             "GitHub Releases", "GitHub Sürümleri", "update guncelleme surum"},
            {"capture_screen", "Ask Piko About Screen", "Ekranı Piko AI'ya Sor",
             "Screenshot Q&A", "Ekran görüntüsü ile soru sor", "screen ekran piko ai screenshot"}
        };
        int aord = 0;
        for (const auto& ac : kActions) {
            int sc = 0;
            if (q_fold.empty()) {
                if (scope == SpotlightScope::Actions) {
                    sc = 500 - aord;
                } else {
                    continue;
                }
            } else {
                std::string t_en = to_ascii_folded_lower(ac.title_en);
                std::string t_tr = to_ascii_folded_lower(ac.title_tr);
                std::string kw = to_ascii_folded_lower(ac.kw);
                sc = std::max({fuzzy_match_score(t_en, q_fold),
                               fuzzy_match_score(t_tr, q_fold),
                               fuzzy_match_score(kw, q_fold)});
                if (sc <= 0) continue;
                sc += 60;
            }
            SpotlightResult r;
            r.kind = SpotlightItemKind::Action;
            r.title = translate_ui(lang, ac.title_en, ac.title_tr);
            r.subtitle = translate_ui(lang, ac.sub_en, ac.sub_tr);
            r.action_hint = translate_ui(lang, "Run", "Çalıştır");
            r.payload = ac.id;
            r.score = sc;
            results.push_back(std::move(r));
            ++aord;
        }
    }

    // 6. Clipboard History (safe in-memory only; already filtered for password managers)
    if (scope == SpotlightScope::All || scope == SpotlightScope::Clipboard) {
        int cord = 0;
        for (const auto& cl : clips) {
            if (cl.text.empty()) continue;
            std::string preview = sanitize_single_line(cl.text, false);
            if (preview.size() > 84) {
                size_t cut = 81;
                while (cut > 0 && (static_cast<unsigned char>(preview[cut]) & 0xC0) == 0x80) --cut;
                preview = preview.substr(0, cut) + "...";
            }
            int sc = 0;
            if (q_fold.empty()) {
                if (scope == SpotlightScope::Clipboard) {
                    sc = 500 - cord;
                } else {
                    continue;
                }
            } else {
                sc = fuzzy_match_score(to_ascii_folded_lower(preview), q_fold);
                if (sc <= 0) continue;
                sc = std::max(80, sc - 40);
            }
            SpotlightResult r;
            r.kind = SpotlightItemKind::Clipboard;
            r.title = preview;
            r.subtitle = translate_ui(lang, "Clipboard History · Press Enter to copy",
                                      "Pano Geçmişi · Kopyalamak için Enter");
            r.action_hint = translate_ui(lang, "Copy", "Kopyala");
            r.payload = cl.text;
            r.score = sc;
            results.push_back(std::move(r));
            ++cord;
            if (q_fold.empty() && cord >= 14) break;
        }
    }

    // 7. Helpful fallback rows when user typed text (Google Search + Ask Piko AI)
    if (!q.empty() && scope == SpotlightScope::All) {
        bool already_web = false;
        bool already_ai = false;
        for (const auto& r : results) {
            if (r.kind == SpotlightItemKind::WebSearch) already_web = true;
            if (r.kind == SpotlightItemKind::AskPikoAi) already_ai = true;
        }
        if (!already_web) {
            SpotlightResult web;
            web.kind = SpotlightItemKind::WebSearch;
            web.title = std::string(translate_ui(lang, "Search Web: ", "Web'de Ara: ")) + q;
            web.subtitle = "Google";
            web.action_hint = translate_ui(lang, "Search", "Ara");
            web.payload = "https://www.google.com/search?q=" + url_encode(q);
            web.score = 40;
            results.push_back(std::move(web));
        }
        if (!already_ai) {
            SpotlightResult ai;
            ai.kind = SpotlightItemKind::AskPikoAi;
            ai.title = std::string(translate_ui(lang, "Ask Piko AI: ", "Piko AI'ya Sor: ")) + q;
            ai.subtitle = "Gemini 3.5 Flash-Lite";
            ai.action_hint = translate_ui(lang, "Ask", "Sor");
            ai.payload = q;
            ai.score = 35;
            results.push_back(std::move(ai));
        }
    }

    std::stable_sort(results.begin(), results.end(), [](const SpotlightResult& a, const SpotlightResult& b) {
        return a.score > b.score;
    });
    if (results.size() > max_results) {
        results.resize(max_results);
    }
    return results;
}

} // namespace piko

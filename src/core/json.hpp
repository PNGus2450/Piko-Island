#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace piko {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;

    Json() : type_(Type::Null) {}
    Json(std::nullptr_t) : type_(Type::Null) {}
    Json(bool b) : type_(Type::Bool), bool_val_(b) {}
    Json(int i) : type_(Type::Number), num_val_(static_cast<double>(i)) {}
    Json(int64_t i) : type_(Type::Number), num_val_(static_cast<double>(i)) {}
    Json(double d) : type_(Type::Number), num_val_(d) {}
    Json(const char* s) : type_(Type::String), str_val_(s ? s : "") {}
    Json(std::string s) : type_(Type::String), str_val_(std::move(s)) {}
    Json(Array a) : type_(Type::Array), arr_val_(std::move(a)) {}
    Json(Object o) : type_(Type::Object), obj_val_(std::move(o)) {}

    static Json array() { return Json(Array{}); }
    static Json object() { return Json(Object{}); }

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool(bool def = false) const {
        return type_ == Type::Bool ? bool_val_ : def;
    }
    double as_number(double def = 0.0) const {
        return type_ == Type::Number ? num_val_ : def;
    }
    int as_int(int def = 0) const {
        return type_ == Type::Number ? static_cast<int>(num_val_) : def;
    }
    int64_t as_int64(int64_t def = 0) const {
        return type_ == Type::Number ? static_cast<int64_t>(num_val_) : def;
    }
    const std::string& as_string() const {
        static const std::string empty;
        return type_ == Type::String ? str_val_ : empty;
    }
    std::string as_string_or(const std::string& def) const {
        return type_ == Type::String ? str_val_ : def;
    }
    const Array& as_array() const {
        static const Array empty;
        return type_ == Type::Array ? arr_val_ : empty;
    }
    Array& as_array_mut() {
        if (type_ != Type::Array) {
            type_ = Type::Array;
            arr_val_.clear();
        }
        return arr_val_;
    }
    const Object& as_object() const {
        static const Object empty;
        return type_ == Type::Object ? obj_val_ : empty;
    }
    Object& as_object_mut() {
        if (type_ != Type::Object) {
            type_ = Type::Object;
            obj_val_.clear();
        }
        return obj_val_;
    }

    bool contains(const std::string& key) const {
        if (type_ != Type::Object) return false;
        return obj_val_.find(key) != obj_val_.end();
    }

    const Json& get(const std::string& key) const {
        static const Json null_json;
        if (type_ != Type::Object) return null_json;
        auto it = obj_val_.find(key);
        return it != obj_val_.end() ? it->second : null_json;
    }

    Json& operator[](const std::string& key) {
        if (type_ != Type::Object) {
            type_ = Type::Object;
            obj_val_.clear();
        }
        return obj_val_[key];
    }

    void push_back(Json val) {
        as_array_mut().push_back(std::move(val));
    }

    std::string dump(int indent = -1) const {
        std::string out;
        dump_into(out, indent, 0);
        return out;
    }

    static bool parse(const std::string& text, Json& out) {
        size_t pos = 0;
        skip_ws(text, pos);
        if (!parse_value(text, pos, out, 0)) return false;
        skip_ws(text, pos);
        return pos == text.size();
    }

    static Json parse_or_null(const std::string& text) {
        Json j;
        if (parse(text, j)) return j;
        return Json();
    }

private:
    Type type_ = Type::Null;
    bool bool_val_ = false;
    double num_val_ = 0.0;
    std::string str_val_;
    Array arr_val_;
    Object obj_val_;

    static void append_escaped(std::string& out, const std::string& s) {
        out.push_back('"');
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[7];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
                    break;
            }
        }
        out.push_back('"');
    }

    void dump_into(std::string& out, int indent, int depth) const {
        switch (type_) {
            case Type::Null:
                out += "null";
                break;
            case Type::Bool:
                out += (bool_val_ ? "true" : "false");
                break;
            case Type::Number: {
                double intpart = 0.0;
                if (std::modf(num_val_, &intpart) == 0.0 &&
                    num_val_ >= -9007199254740992.0 &&
                    num_val_ <= 9007199254740992.0) {
                    out += std::to_string(static_cast<int64_t>(num_val_));
                } else {
                    std::ostringstream oss;
                    oss << std::setprecision(15) << num_val_;
                    out += oss.str();
                }
                break;
            }
            case Type::String:
                append_escaped(out, str_val_);
                break;
            case Type::Array: {
                if (arr_val_.empty()) {
                    out += "[]";
                    break;
                }
                out.push_back('[');
                for (size_t i = 0; i < arr_val_.size(); ++i) {
                    if (i > 0) out.push_back(',');
                    if (indent >= 0) {
                        out.push_back('\n');
                        out.append((depth + 1) * indent, ' ');
                    }
                    arr_val_[i].dump_into(out, indent, depth + 1);
                }
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(depth * indent, ' ');
                }
                out.push_back(']');
                break;
            }
            case Type::Object: {
                if (obj_val_.empty()) {
                    out += "{}";
                    break;
                }
                out.push_back('{');
                size_t i = 0;
                for (const auto& kv : obj_val_) {
                    if (i++ > 0) out.push_back(',');
                    if (indent >= 0) {
                        out.push_back('\n');
                        out.append((depth + 1) * indent, ' ');
                    }
                    append_escaped(out, kv.first);
                    out.push_back(':');
                    if (indent >= 0) out.push_back(' ');
                    kv.second.dump_into(out, indent, depth + 1);
                }
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(depth * indent, ' ');
                }
                out.push_back('}');
                break;
            }
        }
    }

    static void skip_ws(const std::string& s, size_t& pos) {
        while (pos < s.size()) {
            char c = s[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos;
            } else {
                break;
            }
        }
    }

    static void append_utf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    static bool parse_hex4(const std::string& s, size_t& pos, uint32_t& out) {
        if (pos + 4 > s.size()) return false;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[pos++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (c - '0');
            else if (c >= 'a' && c <= 'f') v |= (c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (c - 'A' + 10);
            else return false;
        }
        out = v;
        return true;
    }

    static bool parse_string(const std::string& s, size_t& pos, std::string& out) {
        if (pos >= s.size() || s[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < s.size()) {
            unsigned char c = static_cast<unsigned char>(s[pos++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c == '\\') {
                if (pos >= s.size()) return false;
                char esc = s[pos++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parse_hex4(s, pos, cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (pos + 2 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                                pos += 2;
                                uint32_t low = 0;
                                if (!parse_hex4(s, pos, low)) return false;
                                if (low >= 0xDC00 && low <= 0xDFFF) {
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                } else {
                                    return false;
                                }
                            } else {
                                return false;
                            }
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return false;
    }

    static bool parse_number(const std::string& s, size_t& pos, double& out) {
        size_t start = pos;
        if (pos < s.size() && s[pos] == '-') ++pos;
        if (pos >= s.size()) return false;
        if (s[pos] == '0') {
            ++pos;
        } else if (s[pos] >= '1' && s[pos] <= '9') {
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        } else {
            return false;
        }
        if (pos < s.size() && s[pos] == '.') {
            ++pos;
            if (pos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos]))) return false;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        }
        if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
            ++pos;
            if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
            if (pos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos]))) return false;
            while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
        }
        std::string num_str = s.substr(start, pos - start);
        char* endptr = nullptr;
        out = std::strtod(num_str.c_str(), &endptr);
        return endptr == num_str.c_str() + num_str.size();
    }

    static bool parse_value(const std::string& s, size_t& pos, Json& out, int depth) {
        if (depth > 128) return false;
        skip_ws(s, pos);
        if (pos >= s.size()) return false;
        char c = s[pos];
        if (c == 'n') {
            if (s.compare(pos, 4, "null") == 0) {
                pos += 4;
                out = Json(nullptr);
                return true;
            }
            return false;
        }
        if (c == 't') {
            if (s.compare(pos, 4, "true") == 0) {
                pos += 4;
                out = Json(true);
                return true;
            }
            return false;
        }
        if (c == 'f') {
            if (s.compare(pos, 5, "false") == 0) {
                pos += 5;
                out = Json(false);
                return true;
            }
            return false;
        }
        if (c == '"') {
            std::string str;
            if (!parse_string(s, pos, str)) return false;
            out = Json(std::move(str));
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            double num = 0.0;
            if (!parse_number(s, pos, num)) return false;
            out = Json(num);
            return true;
        }
        if (c == '[') {
            ++pos;
            skip_ws(s, pos);
            Array arr;
            if (pos < s.size() && s[pos] == ']') {
                ++pos;
                out = Json(std::move(arr));
                return true;
            }
            while (pos < s.size()) {
                Json item;
                if (!parse_value(s, pos, item, depth + 1)) return false;
                arr.push_back(std::move(item));
                skip_ws(s, pos);
                if (pos >= s.size()) return false;
                if (s[pos] == ']') {
                    ++pos;
                    out = Json(std::move(arr));
                    return true;
                }
                if (s[pos] != ',') return false;
                ++pos;
            }
            return false;
        }
        if (c == '{') {
            ++pos;
            skip_ws(s, pos);
            Object obj;
            if (pos < s.size() && s[pos] == '}') {
                ++pos;
                out = Json(std::move(obj));
                return true;
            }
            while (pos < s.size()) {
                skip_ws(s, pos);
                std::string key;
                if (!parse_string(s, pos, key)) return false;
                skip_ws(s, pos);
                if (pos >= s.size() || s[pos] != ':') return false;
                ++pos;
                Json val;
                if (!parse_value(s, pos, val, depth + 1)) return false;
                obj[std::move(key)] = std::move(val);
                skip_ws(s, pos);
                if (pos >= s.size()) return false;
                if (s[pos] == '}') {
                    ++pos;
                    out = Json(std::move(obj));
                    return true;
                }
                if (s[pos] != ',') return false;
                ++pos;
            }
            return false;
        }
        return false;
    }
};

} // namespace piko

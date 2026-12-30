#include "file_share.hpp"
#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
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
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
using fs_sock_t = SOCKET;
static constexpr fs_sock_t kInvalidFsSock = INVALID_SOCKET;
inline void close_fs_sock(fs_sock_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using fs_sock_t = int;
static constexpr fs_sock_t kInvalidFsSock = -1;
inline void close_fs_sock(fs_sock_t s) { ::close(s); }
#endif

namespace piko {

namespace {

void ensure_share_net_init() {
#ifdef _WIN32
    static struct WinsockInit {
        WinsockInit() {
            WSADATA wsa {};
            WSAStartup(MAKEWORD(2, 2), &wsa);
        }
    } init;
#else
    static struct SigpipeIgnore {
        SigpipeIgnore() {
            ::signal(SIGPIPE, SIG_IGN);
        }
    } ignore;
#endif
}

bool send_all_bytes(fs_sock_t s, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int chunk = static_cast<int>(std::min<size_t>(len - sent, 65536));
        int n = ::send(s, data + sent, chunk, 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void set_fs_timeout(fs_sock_t s, int recv_sec, int send_sec) {
#ifdef _WIN32
    DWORD r_ms = static_cast<DWORD>(recv_sec * 1000);
    DWORD s_ms = static_cast<DWORD>(send_sec * 1000);
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&r_ms), sizeof(r_ms));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&s_ms), sizeof(s_ms));
#else
    struct timeval rtv {};
    rtv.tv_sec = recv_sec;
    struct timeval stv {};
    stv.tv_sec = send_sec;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &rtv, sizeof(rtv));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof(stv));
#endif
}

std::string pct_encode_filename(const std::string& s) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 2);
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

std::string ascii_safe_filename(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (c >= 32 && c < 127 && c != '"' && c != '\\' && c != '/' && c != ';') {
            out.push_back(static_cast<char>(c));
        } else if (c >= 128) {
            out.push_back('_');
        }
    }
    if (out.empty()) out = "file";
    return out;
}

std::string html_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out.push_back(c);
    }
    return out;
}

bool is_private_lan_ip(uint32_t host_order_ip) {
    uint8_t a = static_cast<uint8_t>((host_order_ip >> 24) & 0xFF);
    uint8_t b = static_cast<uint8_t>((host_order_ip >> 16) & 0xFF);
    if (a == 192 && b == 168) return true;
    if (a == 10) return true;
    if (a == 172 && b >= 16 && b <= 31) return true;
    return false;
}

} // namespace

std::string detect_lan_ipv4() {
    ensure_share_net_init();

    // Primary: UDP route probe to public DNS IP (does not send any packet)
    fs_sock_t udp = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (udp != kInvalidFsSock) {
        sockaddr_in remote {};
        remote.sin_family = AF_INET;
        remote.sin_port = htons(53);
        inet_pton(AF_INET, "8.8.8.8", &remote.sin_addr);
        if (::connect(udp, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) == 0) {
            sockaddr_in local {};
#ifdef _WIN32
            int len = sizeof(local);
#else
            socklen_t len = sizeof(local);
#endif
            if (::getsockname(udp, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
                char buf[INET_ADDRSTRLEN] {};
                if (inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf))) {
                    std::string ip(buf);
                    if (ip != "0.0.0.0" && ip != "127.0.0.1") {
                        close_fs_sock(udp);
                        return ip;
                    }
                }
            }
        }
        close_fs_sock(udp);
    }

#ifndef _WIN32
    struct ifaddrs* ifap = nullptr;
    if (getifaddrs(&ifap) == 0 && ifap) {
        std::string fallback;
        for (struct ifaddrs* ifa = ifap; ifa; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            auto* sa = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
            char buf[INET_ADDRSTRLEN] {};
            if (!inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof(buf))) continue;
            std::string ip(buf);
            if (ip == "127.0.0.1" || ip.rfind("169.254.", 0) == 0) continue;
            uint32_t h = ntohl(sa->sin_addr.s_addr);
            if (is_private_lan_ip(h)) {
                freeifaddrs(ifap);
                return ip;
            }
            if (fallback.empty()) fallback = ip;
        }
        freeifaddrs(ifap);
        if (!fallback.empty()) return fallback;
    }
#else
    char host[256] {};
    if (gethostname(host, sizeof(host)) == 0) {
        addrinfo hints {};
        hints.ai_family = AF_INET;
        addrinfo* res = nullptr;
        if (getaddrinfo(host, nullptr, &hints, &res) == 0 && res) {
            std::string fallback;
            for (addrinfo* p = res; p; p = p->ai_next) {
                auto* sa = reinterpret_cast<sockaddr_in*>(p->ai_addr);
                char buf[INET_ADDRSTRLEN] {};
                if (!inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof(buf))) continue;
                std::string ip(buf);
                if (ip == "127.0.0.1" || ip.rfind("169.254.", 0) == 0) continue;
                uint32_t h = ntohl(sa->sin_addr.s_addr);
                if (is_private_lan_ip(h)) {
                    freeaddrinfo(res);
                    return ip;
                }
                if (fallback.empty()) fallback = ip;
            }
            freeaddrinfo(res);
            if (!fallback.empty()) return fallback;
        }
    }
#endif
    return "127.0.0.1";
}

FileShareServer::~FileShareServer() {
    stop();
}

std::string FileShareServer::url() const {
    std::lock_guard<std::mutex> lock(mu_);
    return url_;
}

bool FileShareServer::start(
    const std::string& file_path,
    std::function<void()> on_download,
    std::string& out_url,
    std::string& out_error) {
    ensure_share_net_init();
    stop();
    out_url.clear();
    out_error.clear();

    std::error_code ec;
#ifdef _WIN32
    std::filesystem::path fp = std::filesystem::u8path(file_path);
#else
    std::filesystem::path fp(file_path);
#endif
    if (!std::filesystem::exists(fp, ec) || !std::filesystem::is_regular_file(fp, ec)) {
        out_error = "Selected path is not a readable file.";
        return false;
    }
    uint64_t fsz = std::filesystem::file_size(fp, ec);
    if (ec) {
        out_error = "Cannot read file size.";
        return false;
    }

    fs_sock_t ls = ::socket(AF_INET, SOCK_STREAM, 0);
    if (ls == kInvalidFsSock) {
        out_error = "Failed to open local share socket.";
        return false;
    }
    int yes = 1;
    ::setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(0);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (::bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(ls, 16) != 0) {
        close_fs_sock(ls);
        out_error = "Failed to bind local share port.";
        return false;
    }

    sockaddr_in bound {};
#ifdef _WIN32
    int blen = sizeof(bound);
#else
    socklen_t blen = sizeof(bound);
#endif
    if (::getsockname(ls, reinterpret_cast<sockaddr*>(&bound), &blen) != 0) {
        close_fs_sock(ls);
        out_error = "Failed to query bound port.";
        return false;
    }

    int bound_port = static_cast<int>(ntohs(bound.sin_port));
    std::string lan = detect_lan_ipv4();
    std::string tok = generate_random_hex_token(6);
#ifdef _WIN32
    std::string fname = fp.filename().u8string();
#else
    std::string fname = fp.filename().string();
#endif
    if (fname.empty()) fname = "file";

    std::string share_url = "http://" + lan + ":" + std::to_string(bound_port) +
                            "/d/" + tok + "/" + pct_encode_filename(fname);

    {
        std::lock_guard<std::mutex> lock(mu_);
        file_path_ = file_path;
        file_name_ = fname;
        token_ = tok;
        lan_ip_ = lan;
        url_ = share_url;
        file_size_ = fsz;
        on_download_ = std::move(on_download);
        port_ = bound_port;
        listen_sock_ = static_cast<intptr_t>(ls);
        download_count_.store(0);
    }

    running_.store(true);
    accept_thread_ = std::thread([this]() { accept_loop(); });
    out_url = share_url;
    return true;
}

void FileShareServer::stop() {
    bool was_running = running_.exchange(false);
    if (listen_sock_ != -1) {
        fs_sock_t s = static_cast<fs_sock_t>(listen_sock_);
        listen_sock_ = -1;
#ifdef _WIN32
        ::shutdown(s, SD_BOTH);
#else
        ::shutdown(s, SHUT_RDWR);
#endif
        close_fs_sock(s);
    }
    if (was_running && accept_thread_.joinable()) {
        accept_thread_.join();
    }
    std::lock_guard<std::mutex> lock(mu_);
    url_.clear();
    port_ = 0;
}

void FileShareServer::accept_loop() {
    while (running_.load()) {
        fs_sock_t ls = static_cast<fs_sock_t>(listen_sock_);
        if (ls == kInvalidFsSock) break;
        sockaddr_in peer {};
#ifdef _WIN32
        int peer_len = sizeof(peer);
#else
        socklen_t peer_len = sizeof(peer);
#endif
        fs_sock_t client = ::accept(ls, reinterpret_cast<sockaddr*>(&peer), &peer_len);
        if (client == kInvalidFsSock) {
            if (!running_.load()) break;
            continue;
        }
        intptr_t cs = static_cast<intptr_t>(client);
        std::thread([this, cs]() {
            handle_client(cs);
        }).detach();
    }
}

void FileShareServer::handle_client(intptr_t client_sock) {
    fs_sock_t s = static_cast<fs_sock_t>(client_sock);
    set_fs_timeout(s, 10, 60);

    std::string req_buf;
    char tmp[2048];
    size_t hdr_end = std::string::npos;
    while (req_buf.size() < 32768) {
        int n = ::recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) break;
        req_buf.append(tmp, static_cast<size_t>(n));
        hdr_end = req_buf.find("\r\n\r\n");
        if (hdr_end != std::string::npos) break;
    }
    if (hdr_end == std::string::npos) {
        close_fs_sock(s);
        return;
    }

    std::string first_line;
    {
        size_t eol = req_buf.find("\r\n");
        first_line = (eol == std::string::npos) ? req_buf.substr(0, hdr_end) : req_buf.substr(0, eol);
    }
    std::string method, req_path;
    {
        std::istringstream lss(first_line);
        lss >> method >> req_path;
    }
    size_t q = req_path.find('?');
    if (q != std::string::npos) req_path.resize(q);

    std::string file_path, file_name, tok;
    uint64_t fsz = 0;
    std::function<void()> dl_cb;
    {
        std::lock_guard<std::mutex> lock(mu_);
        file_path = file_path_;
        file_name = file_name_;
        tok = token_;
        fsz = file_size_;
        dl_cb = on_download_;
    }

    auto send_err = [&](int code, const char* msg) {
        std::ostringstream oss;
        std::string b = msg;
        oss << "HTTP/1.1 " << code << " Error\r\nContent-Type: text/plain\r\nContent-Length: "
            << b.size() << "\r\nConnection: close\r\n\r\n" << b;
        std::string r = oss.str();
        send_all_bytes(s, r.data(), r.size());
    };

    if (method != "GET" && method != "HEAD") {
        send_err(405, "Method Not Allowed");
        close_fs_sock(s);
        return;
    }

    std::string prefix = "/d/" + tok;
    if (req_path == "/" || req_path == "/index.html") {
        std::string dl_href = prefix + "/" + pct_encode_filename(file_name);
        std::string html =
            "<!doctype html><html><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>Piko Island Share</title>"
            "<style>body{font-family:-apple-system,BlinkMacSystemFont,sans-serif;background:#0e1118;color:#f5f7fb;"
            "display:flex;align-items:center;justify-content:center;min-height:100vh;margin:0;padding:20px;}"
            ".card{background:rgba(255,255,255,0.08);border:1px solid rgba(255,255,255,0.2);border-radius:20px;"
            "padding:28px;max-width:360px;width:100%;text-align:center;}"
            "h2{margin:0 0 8px;font-size:18px;word-break:break-word;}"
            "p{margin:0 0 22px;color:#9aa3b5;font-size:14px;}"
            "a.btn{display:inline-block;background:#ffffff;color:#0e1118;text-decoration:none;font-weight:600;"
            "padding:14px 26px;border-radius:999px;font-size:15px;}</style></head><body><div class=\"card\">"
            "<h2>" + html_escape(file_name) + "</h2><p>Piko Island Wi-Fi File Share</p>"
            "<a class=\"btn\" href=\"" + dl_href + "\">Download File</a></div></body></html>";
        std::ostringstream hdr;
        hdr << "HTTP/1.1 200 OK\r\n"
            << "Content-Type: text/html; charset=utf-8\r\n"
            << "Content-Length: " << html.size() << "\r\n"
            << "Cache-Control: no-store\r\n"
            << "Connection: close\r\n\r\n";
        std::string h = hdr.str();
        send_all_bytes(s, h.data(), h.size());
        if (method == "GET") send_all_bytes(s, html.data(), html.size());
        close_fs_sock(s);
        return;
    }

    if (req_path != prefix && req_path.rfind(prefix + "/", 0) != 0) {
        send_err(404, "Not Found");
        close_fs_sock(s);
        return;
    }

#ifdef _WIN32
    std::ifstream ifs(std::filesystem::u8path(file_path), std::ios::binary);
#else
    std::ifstream ifs(file_path, std::ios::binary);
#endif
    if (!ifs.is_open()) {
        send_err(404, "File Unavailable");
        close_fs_sock(s);
        return;
    }

    std::string ascii_name = ascii_safe_filename(file_name);
    std::string utf8_name = pct_encode_filename(file_name);
    std::ostringstream hdr;
    hdr << "HTTP/1.1 200 OK\r\n"
        << "Content-Type: application/octet-stream\r\n"
        << "Content-Disposition: attachment; filename=\"" << ascii_name
        << "\"; filename*=UTF-8''" << utf8_name << "\r\n"
        << "Content-Length: " << fsz << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n\r\n";
    std::string h = hdr.str();
    if (!send_all_bytes(s, h.data(), h.size())) {
        close_fs_sock(s);
        return;
    }

    if (method == "GET") {
        std::vector<char> chunk(65536);
        bool ok = true;
        while (ifs && running_.load()) {
            ifs.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
            std::streamsize got = ifs.gcount();
            if (got <= 0) break;
            if (!send_all_bytes(s, chunk.data(), static_cast<size_t>(got))) {
                ok = false;
                break;
            }
        }
        if (ok) {
            download_count_.fetch_add(1);
            if (dl_cb) dl_cb();
        }
    }

    close_fs_sock(s);
}

} // namespace piko

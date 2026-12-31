#include "file_share.hpp"
#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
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
inline void shutdown_fs_sock(fs_sock_t s) { ::shutdown(s, SD_BOTH); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
using fs_sock_t = int;
static constexpr fs_sock_t kInvalidFsSock = -1;
inline void close_fs_sock(fs_sock_t s) { ::close(s); }
inline void shutdown_fs_sock(fs_sock_t s) { ::shutdown(s, SHUT_RDWR); }
#endif

namespace piko {

namespace {

constexpr size_t kMaxShareConcurrentClients = 16;
constexpr size_t kMaxShareClientsPerIp = 4;
constexpr int kShareHeaderDeadlineMs = 3000;
constexpr size_t kMaxShareHeaderBytes = 8192;
constexpr int kShareTtlMinutes = 30;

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

bool constant_time_eq(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    }
    return diff == 0;
}

bool wait_fs_readable_until(
    fs_sock_t s,
    std::chrono::steady_clock::time_point deadline,
    const std::atomic<bool>& running) {
    while (running.load()) {
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return false;
        auto rem_ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        if (rem_ms <= 0) return false;
        long long slice_ms = std::min<long long>(rem_ms, 100LL);

#ifdef _WIN32
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(s, &rfds);
        struct timeval tv {};
        tv.tv_sec = static_cast<long>(slice_ms / 1000);
        tv.tv_usec = static_cast<long>((slice_ms % 1000) * 1000);
        int r = ::select(0, &rfds, nullptr, nullptr, &tv);
        if (r > 0 && FD_ISSET(s, &rfds)) return true;
        if (r < 0) return false;
#else
        struct pollfd pfd {};
        pfd.fd = s;
        pfd.events = POLLIN;
        int r = ::poll(&pfd, 1, static_cast<int>(slice_ms));
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) return false;
        if (r > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0) return true;
#endif
    }
    return false;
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
    (void)std::filesystem::file_size(fp, ec);
    if (ec) {
        out_error = "Cannot read file size.";
        return false;
    }

    std::string lan = detect_lan_ipv4();

    fs_sock_t ls = ::socket(AF_INET, SOCK_STREAM, 0);
    if (ls == kInvalidFsSock) {
        out_error = "Failed to open local share socket.";
        return false;
    }
    int yes = 1;
    ::setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

    // Bind specifically to the active LAN IPv4 interface (never expose across all VPN/guest interfaces via 0.0.0.0).
    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(0);
    if (inet_pton(AF_INET, lan.c_str(), &addr.sin_addr) != 1) {
        lan = "127.0.0.1";
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }

    if (::bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        // Safe loopback fallback if interface IP disappeared mid-bind
        lan = "127.0.0.1";
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            close_fs_sock(ls);
            out_error = "Failed to bind local share port.";
            return false;
        }
    }
    if (::listen(ls, 16) != 0) {
        close_fs_sock(ls);
        out_error = "Failed to listen on local share port.";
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
    // 128-bit CSPRNG secret token (never exposed on root '/')
    std::string tok = generate_random_hex_token(16);
#ifdef _WIN32
    std::string fname = fp.filename().u8string();
#else
    std::string fname = fp.filename().string();
#endif
    if (fname.empty()) fname = "file";

    std::string exact_path = "/d/" + tok + "/" + pct_encode_filename(fname);
    std::string share_url = "http://" + lan + ":" + std::to_string(bound_port) + exact_path;

    {
        std::lock_guard<std::mutex> lock(mu_);
        file_path_ = file_path;
        file_name_ = fname;
        token_ = tok;
        expected_path_ = exact_path;
        lan_ip_ = lan;
        url_ = share_url;
        expires_at_ = std::chrono::steady_clock::now() + std::chrono::minutes(kShareTtlMinutes);
        on_download_ = std::move(on_download);
        port_ = bound_port;
        listen_sock_.store(static_cast<intptr_t>(ls));
        download_count_.store(0);
    }

    running_.store(true);
    accept_thread_ = std::thread([this]() { accept_loop(); });
    out_url = share_url;
    return true;
}

void FileShareServer::stop() {
    bool was_running = running_.exchange(false);
    intptr_t prev_ls = listen_sock_.exchange(-1);
    if (prev_ls != -1) {
        fs_sock_t s = static_cast<fs_sock_t>(prev_ls);
        shutdown_fs_sock(s);
        close_fs_sock(s);
    }
    if (was_running && accept_thread_.joinable()) {
        accept_thread_.join();
    }
    // Interrupt all in-flight client sockets and wait for every worker thread to finish (prevents UAF).
    {
        std::unique_lock<std::mutex> lock(clients_mu_);
        for (intptr_t cs : active_client_socks_) {
            shutdown_fs_sock(static_cast<fs_sock_t>(cs));
        }
        clients_cv_.wait(lock, [this]() { return active_workers_ == 0; });
    }
    std::lock_guard<std::mutex> lock(mu_);
    url_.clear();
    token_.clear();
    expected_path_.clear();
    port_ = 0;
}

void FileShareServer::accept_loop() {
    while (running_.load()) {
        intptr_t raw_ls = listen_sock_.load();
        if (raw_ls == -1) break;
        fs_sock_t ls = static_cast<fs_sock_t>(raw_ls);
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
        uint32_t peer_ip = ntohl(peer.sin_addr.s_addr);
        intptr_t cs = static_cast<intptr_t>(client);
        {
            std::lock_guard<std::mutex> lock(clients_mu_);
            if (!running_.load() ||
                active_workers_ >= kMaxShareConcurrentClients ||
                per_ip_counts_[peer_ip] >= kMaxShareClientsPerIp) {
                close_fs_sock(client);
                continue;
            }
            active_client_socks_.insert(cs);
            ++per_ip_counts_[peer_ip];
            ++active_workers_;
        }
        try {
            std::thread([this, cs, peer_ip]() {
                handle_client(cs, peer_ip);
            }).detach();
        } catch (...) {
            std::lock_guard<std::mutex> lock(clients_mu_);
            active_client_socks_.erase(cs);
            auto it = per_ip_counts_.find(peer_ip);
            if (it != per_ip_counts_.end()) {
                if (it->second <= 1) per_ip_counts_.erase(it);
                else --it->second;
            }
            if (active_workers_ > 0) --active_workers_;
            close_fs_sock(client);
            clients_cv_.notify_all();
        }
    }
}

void FileShareServer::handle_client(intptr_t client_sock, uint32_t peer_ip) {
    fs_sock_t s = static_cast<fs_sock_t>(client_sock);
    struct WorkerGuard {
        FileShareServer* self;
        intptr_t cs;
        uint32_t ip;
        fs_sock_t sock;
        ~WorkerGuard() {
            close_fs_sock(sock);
            std::lock_guard<std::mutex> lock(self->clients_mu_);
            self->active_client_socks_.erase(cs);
            auto it = self->per_ip_counts_.find(ip);
            if (it != self->per_ip_counts_.end()) {
                if (it->second <= 1) self->per_ip_counts_.erase(it);
                else --it->second;
            }
            if (self->active_workers_ > 0) --self->active_workers_;
            self->clients_cv_.notify_all();
        }
    } guard{this, client_sock, peer_ip, s};

    set_fs_timeout(s, 3, 30);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kShareHeaderDeadlineMs);
    std::string req_buf;
    char tmp[2048];
    size_t hdr_end = std::string::npos;
    while (req_buf.size() < kMaxShareHeaderBytes) {
        if (!running_.load()) return;
        if (!wait_fs_readable_until(s, deadline, running_)) return;
        int n = ::recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) return;
        req_buf.append(tmp, static_cast<size_t>(n));
        hdr_end = req_buf.find("\r\n\r\n");
        if (hdr_end != std::string::npos) break;
    }
    if (hdr_end == std::string::npos) return;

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

    std::string file_path, file_name, expected_path;
    std::chrono::steady_clock::time_point expires_at{};
    std::function<void()> dl_cb;
    {
        std::lock_guard<std::mutex> lock(mu_);
        file_path = file_path_;
        file_name = file_name_;
        expected_path = expected_path_;
        expires_at = expires_at_;
        dl_cb = on_download_;
    }

    auto send_err = [&](int code, const char* msg) {
        std::ostringstream oss;
        std::string b = msg;
        oss << "HTTP/1.1 " << code << " Error\r\n"
            << "Content-Type: text/plain\r\n"
            << "X-Content-Type-Options: nosniff\r\n"
            << "Referrer-Policy: no-referrer\r\n"
            << "Cache-Control: no-store\r\n"
            << "Content-Length: " << b.size() << "\r\n"
            << "Connection: close\r\n\r\n"
            << b;
        std::string r = oss.str();
        send_all_bytes(s, r.data(), r.size());
    };

    if (method != "GET" && method != "HEAD") {
        send_err(405, "Method Not Allowed");
        return;
    }

    // Strict constant-time exact path + 128-bit token validation; never leak token on '/'.
    if (expected_path.empty() || !constant_time_eq(req_path, expected_path)) {
        send_err(404, "Not Found");
        return;
    }

    if (std::chrono::steady_clock::now() > expires_at) {
        send_err(410, "Share Link Expired");
        return;
    }

    // Measure exact file size from the opened descriptor/stream and cap transmission to that exact Content-Length (eliminates TOCTOU).
#ifndef _WIN32
    int fd = ::open(file_path.c_str(), O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        send_err(404, "File Unavailable");
        return;
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
        ::close(fd);
        send_err(404, "File Unavailable");
        return;
    }
    uint64_t fsz = static_cast<uint64_t>(st.st_size);
#else
    std::ifstream ifs(std::filesystem::u8path(file_path), std::ios::binary);
    if (!ifs.is_open()) {
        send_err(404, "File Unavailable");
        return;
    }
    ifs.seekg(0, std::ios::end);
    std::streamoff end_pos = ifs.tellg();
    if (end_pos < 0) {
        send_err(404, "File Unavailable");
        return;
    }
    uint64_t fsz = static_cast<uint64_t>(end_pos);
    ifs.seekg(0, std::ios::beg);
#endif

    std::string ascii_name = ascii_safe_filename(file_name);
    std::string utf8_name = pct_encode_filename(file_name);
    std::ostringstream hdr;
    hdr << "HTTP/1.1 200 OK\r\n"
        << "Content-Type: application/octet-stream\r\n"
        << "Content-Disposition: attachment; filename=\"" << ascii_name
        << "\"; filename*=UTF-8''" << utf8_name << "\r\n"
        << "X-Content-Type-Options: nosniff\r\n"
        << "Referrer-Policy: no-referrer\r\n"
        << "Content-Length: " << fsz << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "Connection: close\r\n\r\n";
    std::string h = hdr.str();
    if (!send_all_bytes(s, h.data(), h.size())) {
#ifndef _WIN32
        ::close(fd);
#endif
        return;
    }

    if (method == "GET") {
        std::vector<char> chunk(65536);
        uint64_t remaining = fsz;
        bool ok = true;
        while (remaining > 0 && running_.load()) {
            size_t want = static_cast<size_t>(std::min<uint64_t>(chunk.size(), remaining));
#ifndef _WIN32
            ssize_t got = ::read(fd, chunk.data(), want);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) {
                ok = false;
                break;
            }
            size_t nbytes = static_cast<size_t>(got);
#else
            ifs.read(chunk.data(), static_cast<std::streamsize>(want));
            std::streamsize got = ifs.gcount();
            if (got <= 0) {
                ok = false;
                break;
            }
            size_t nbytes = static_cast<size_t>(got);
#endif
            if (!send_all_bytes(s, chunk.data(), nbytes)) {
                ok = false;
                break;
            }
            remaining -= nbytes;
        }
        if (ok && remaining == 0) {
            download_count_.fetch_add(1);
            if (dl_cb) dl_cb();
        }
    }

#ifndef _WIN32
    ::close(fd);
#endif
}

} // namespace piko

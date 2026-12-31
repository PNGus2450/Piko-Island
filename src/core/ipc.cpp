#include "ipc.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <sstream>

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
using sock_t = SOCKET;
static constexpr sock_t kInvalidSock = INVALID_SOCKET;
inline void close_sock(sock_t s) { closesocket(s); }
inline void shutdown_sock(sock_t s) { ::shutdown(s, SD_BOTH); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using sock_t = int;
static constexpr sock_t kInvalidSock = -1;
inline void close_sock(sock_t s) { ::close(s); }
inline void shutdown_sock(sock_t s) { ::shutdown(s, SHUT_RDWR); }
#endif

namespace piko {

namespace {

constexpr size_t kMaxIpcConcurrentClients = 8;
constexpr int kIpcRequestDeadlineMs = 2000;
constexpr size_t kMaxIpcRequestBytes = 16 * 1024;

void ensure_net_init() {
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

std::string to_lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim_ws(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool constant_time_eq(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    }
    return diff == 0;
}

bool wait_readable_until(
    sock_t s,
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

bool send_all(sock_t s, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int chunk = static_cast<int>(std::min<size_t>(len - sent, 65536));
        int n = ::send(s, data + sent, chunk, 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void set_sock_timeout(sock_t s, int sec) {
#ifdef _WIN32
    DWORD ms = static_cast<DWORD>(sec * 1000);
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
    struct timeval tv {};
    tv.tv_sec = sec;
    tv.tv_usec = 0;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

struct HttpRequest {
    std::string method;
    std::string path;
    std::string token;
    std::string body;
};

bool read_http_request(sock_t s, HttpRequest& req, const std::atomic<bool>& running) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kIpcRequestDeadlineMs);
    std::string buf;
    char tmp[2048];
    size_t header_end = std::string::npos;

    while (buf.size() < kMaxIpcRequestBytes) {
        if (!running.load()) return false;
        if (!wait_readable_until(s, deadline, running)) return false;
        int n = ::recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) return false;
        buf.append(tmp, static_cast<size_t>(n));
        header_end = buf.find("\r\n\r\n");
        if (header_end != std::string::npos) break;
    }
    if (header_end == std::string::npos) return false;

    std::string head = buf.substr(0, header_end);
    std::istringstream iss(head);
    std::string line;
    if (!std::getline(iss, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    {
        std::istringstream lss(line);
        lss >> req.method >> req.path;
    }
    size_t q = req.path.find('?');
    if (q != std::string::npos) req.path.resize(q);

    size_t content_len = 0;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = to_lower(trim_ws(line.substr(0, colon)));
        std::string val = trim_ws(line.substr(colon + 1));
        if (key == "content-length") {
            content_len = static_cast<size_t>(std::strtoull(val.c_str(), nullptr, 10));
        } else if (key == "x-piko-token") {
            req.token = val;
        }
    }
    if (content_len > kMaxIpcRequestBytes) return false;

    size_t body_start = header_end + 4;
    req.body = buf.substr(body_start);
    while (req.body.size() < content_len) {
        if (!running.load()) return false;
        if (!wait_readable_until(s, deadline, running)) return false;
        int n = ::recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) break;
        req.body.append(tmp, static_cast<size_t>(n));
    }
    if (req.body.size() > content_len) req.body.resize(content_len);
    return req.body.size() == content_len;
}

void write_http_response(sock_t s, int status, const std::string& json_body) {
    const char* reason = "OK";
    if (status == 400) reason = "Bad Request";
    else if (status == 401) reason = "Unauthorized";
    else if (status == 404) reason = "Not Found";
    else if (status == 408) reason = "Request Timeout";

    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << reason << "\r\n"
        << "Content-Type: application/json\r\n"
        << "X-Content-Type-Options: nosniff\r\n"
        << "Cache-Control: no-store\r\n"
        << "Content-Length: " << json_body.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << json_body;
    std::string resp = oss.str();
    send_all(s, resp.data(), resp.size());
}

bool http_local_request(
    int port,
    const std::string& method,
    const std::string& path,
    const std::string& token,
    const std::string& body,
    int timeout_sec,
    int& out_status,
    std::string& out_body) {
    ensure_net_init();
    sock_t s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kInvalidSock) return false;

    set_sock_timeout(s, timeout_sec);

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        close_sock(s);
        return false;
    }

    std::ostringstream req;
    req << method << " " << path << " HTTP/1.1\r\n"
        << "Host: 127.0.0.1:" << port << "\r\n"
        << "Connection: close\r\n";
    if (!token.empty()) {
        req << "X-Piko-Token: " << token << "\r\n";
    }
    if (!body.empty()) {
        req << "Content-Type: application/json\r\n"
            << "Content-Length: " << body.size() << "\r\n";
    } else {
        req << "Content-Length: 0\r\n";
    }
    req << "\r\n" << body;

    std::string req_str = req.str();
    if (!send_all(s, req_str.data(), req_str.size())) {
        close_sock(s);
        return false;
    }

    std::string raw;
    char tmp[2048];
    while (raw.size() < 64 * 1024) {
        int n = ::recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) break;
        raw.append(tmp, static_cast<size_t>(n));
    }
    close_sock(s);

    size_t hdr_end = raw.find("\r\n\r\n");
    if (hdr_end == std::string::npos) return false;

    size_t sp1 = raw.find(' ');
    if (sp1 == std::string::npos || sp1 > hdr_end) return false;
    out_status = std::atoi(raw.c_str() + sp1 + 1);
    out_body = raw.substr(hdr_end + 4);
    return true;
}

} // namespace

IpcServer::~IpcServer() {
    stop();
}

bool IpcServer::start(
    const std::string& token,
    int preferred_port,
    ActionHandler on_toggle,
    int& out_port) {
    ensure_net_init();
    stop();

    token_ = token;
    on_toggle_ = std::move(on_toggle);

    sock_t ls = kInvalidSock;
    int bound_port = 0;
    for (int p = preferred_port; p <= preferred_port + 9; ++p) {
        sock_t cand = ::socket(AF_INET, SOCK_STREAM, 0);
        if (cand == kInvalidSock) continue;
        int yes = 1;
        ::setsockopt(cand, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

        sockaddr_in addr {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(p));
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

        if (::bind(cand, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 &&
            ::listen(cand, 16) == 0) {
            ls = cand;
            bound_port = p;
            break;
        }
        close_sock(cand);
    }
    if (ls == kInvalidSock) return false;

    listen_sock_.store(static_cast<intptr_t>(ls));
    port_ = bound_port;
    out_port = bound_port;
    running_.store(true);
    accept_thread_ = std::thread([this]() { accept_loop(); });
    return true;
}

void IpcServer::stop() {
    bool was_running = running_.exchange(false);
    intptr_t prev_ls = listen_sock_.exchange(-1);
    if (prev_ls != -1) {
        sock_t s = static_cast<sock_t>(prev_ls);
        shutdown_sock(s);
        close_sock(s);
    }
    if (was_running && accept_thread_.joinable()) {
        accept_thread_.join();
    }
    // Interrupt all active client sockets and wait for every worker thread to exit cleanly (prevents UAF).
    std::unique_lock<std::mutex> lock(clients_mu_);
    for (intptr_t cs : active_client_socks_) {
        shutdown_sock(static_cast<sock_t>(cs));
    }
    clients_cv_.wait(lock, [this]() { return active_workers_ == 0; });
}

void IpcServer::accept_loop() {
    while (running_.load()) {
        intptr_t raw_ls = listen_sock_.load();
        if (raw_ls == -1) break;
        sock_t ls = static_cast<sock_t>(raw_ls);
        sockaddr_in peer {};
#ifdef _WIN32
        int peer_len = sizeof(peer);
#else
        socklen_t peer_len = sizeof(peer);
#endif
        sock_t client = ::accept(ls, reinterpret_cast<sockaddr*>(&peer), &peer_len);
        if (client == kInvalidSock) {
            if (!running_.load()) break;
            continue;
        }
        intptr_t cs = static_cast<intptr_t>(client);
        {
            std::lock_guard<std::mutex> lock(clients_mu_);
            if (!running_.load() || active_workers_ >= kMaxIpcConcurrentClients) {
                close_sock(client);
                continue;
            }
            active_client_socks_.insert(cs);
            ++active_workers_;
        }
        try {
            std::thread([this, cs]() {
                handle_client(cs);
            }).detach();
        } catch (...) {
            std::lock_guard<std::mutex> lock(clients_mu_);
            active_client_socks_.erase(cs);
            if (active_workers_ > 0) --active_workers_;
            close_sock(client);
            clients_cv_.notify_all();
        }
    }
}

void IpcServer::handle_client(intptr_t client_sock) {
    sock_t s = static_cast<sock_t>(client_sock);
    struct WorkerGuard {
        IpcServer* self;
        intptr_t cs;
        sock_t sock;
        ~WorkerGuard() {
            close_sock(sock);
            std::lock_guard<std::mutex> lock(self->clients_mu_);
            self->active_client_socks_.erase(cs);
            if (self->active_workers_ > 0) --self->active_workers_;
            self->clients_cv_.notify_all();
        }
    } guard{this, client_sock, s};

    set_sock_timeout(s, 2);

    HttpRequest req;
    if (!read_http_request(s, req, running_)) {
        if (running_.load()) {
            write_http_response(s, 400, R"({"error":"bad_request"})");
        }
        return;
    }

    if (token_.empty() || !constant_time_eq(req.token, token_)) {
        write_http_response(s, 401, R"({"error":"unauthorized"})");
        return;
    }

    if (req.method == "GET" && req.path == "/health") {
        write_http_response(s, 200, R"({"ok":true,"app":"piko-island"})");
        return;
    }

    if (req.method == "POST" && req.path == "/toggle") {
        if (on_toggle_) on_toggle_();
        write_http_response(s, 200, R"({"ok":true})");
        return;
    }

    write_http_response(s, 404, R"({"error":"not_found"})");
}

bool ipc_check_health(int port, const std::string& token) {
    int status = 0;
    std::string body;
    return http_local_request(port, "GET", "/health", token, "", 1, status, body) && status == 200;
}

bool ipc_post_action(int port, const std::string& token, const std::string& path) {
    int status = 0;
    std::string body;
    return http_local_request(port, "POST", path, token, "{}", 2, status, body) && status == 200;
}

} // namespace piko

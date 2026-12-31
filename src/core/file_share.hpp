#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace piko {

class FileShareServer {
public:
    FileShareServer() = default;
    ~FileShareServer();

    FileShareServer(const FileShareServer&) = delete;
    FileShareServer& operator=(const FileShareServer&) = delete;

    bool start(
        const std::string& file_path,
        std::function<void()> on_download,
        std::string& out_url,
        std::string& out_error);

    void stop();

    bool active() const { return running_.load(); }
    int port() const { return port_; }
    std::string url() const;
    int download_count() const { return download_count_.load(); }

private:
    void accept_loop();
    void handle_client(intptr_t client_sock, uint32_t peer_ip);

    mutable std::mutex mu_;
    std::string file_path_;
    std::string file_name_;
    std::string token_;
    std::string expected_path_;
    std::string lan_ip_;
    std::string url_;
    std::chrono::steady_clock::time_point expires_at_{};
    std::function<void()> on_download_;

    int port_ = 0;
    std::atomic<intptr_t> listen_sock_{-1};
    std::atomic<bool> running_{false};
    std::atomic<int> download_count_{0};
    std::thread accept_thread_;

    std::mutex clients_mu_;
    std::condition_variable clients_cv_;
    std::unordered_set<intptr_t> active_client_socks_;
    std::unordered_map<uint32_t, size_t> per_ip_counts_;
    size_t active_workers_ = 0;
};

std::string detect_lan_ipv4();

} // namespace piko

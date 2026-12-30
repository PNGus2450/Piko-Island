#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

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
    void handle_client(intptr_t client_sock);

    mutable std::mutex mu_;
    std::string file_path_;
    std::string file_name_;
    std::string token_;
    std::string lan_ip_;
    std::string url_;
    uint64_t file_size_ = 0;
    std::function<void()> on_download_;

    int port_ = 0;
    intptr_t listen_sock_ = -1;
    std::atomic<bool> running_{false};
    std::atomic<int> download_count_{0};
    std::thread accept_thread_;
};

std::string detect_lan_ipv4();

} // namespace piko

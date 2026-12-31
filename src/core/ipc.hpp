#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>

namespace piko {

class IpcServer {
public:
    using ActionHandler = std::function<void()>;

    IpcServer() = default;
    ~IpcServer();

    IpcServer(const IpcServer&) = delete;
    IpcServer& operator=(const IpcServer&) = delete;

    bool start(
        const std::string& token,
        int preferred_port,
        ActionHandler on_toggle,
        int& out_port);

    void stop();
    int port() const { return port_; }

private:
    void accept_loop();
    void handle_client(intptr_t client_sock);

    std::string token_;
    ActionHandler on_toggle_;

    int port_ = 0;
    std::atomic<intptr_t> listen_sock_{-1};
    std::atomic<bool> running_{false};
    std::thread accept_thread_;

    std::mutex clients_mu_;
    std::condition_variable clients_cv_;
    std::unordered_set<intptr_t> active_client_socks_;
    size_t active_workers_ = 0;
};

bool ipc_check_health(int port, const std::string& token);
bool ipc_post_action(int port, const std::string& token, const std::string& path);

} // namespace piko

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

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
    intptr_t listen_sock_ = -1;
    std::atomic<bool> running_{false};
    std::thread accept_thread_;
};

bool ipc_check_health(int port);
bool ipc_post_action(int port, const std::string& token, const std::string& path);

} // namespace piko

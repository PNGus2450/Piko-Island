#include "core/config.hpp"
#include "core/ipc.hpp"
#include "core/platform.hpp"
#include "core/types.hpp"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::string cfg_dir = piko::default_config_dir();

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            std::cout
                << "Piko Island " << piko::kAppVersion << " - Cross-platform Dynamic Island desktop companion\n"
                << "Usage:\n"
                << "  piko-island                 Launch Piko Island (or toggle running instance)\n"
                << "  piko-island --toggle        Toggle island expand/collapse\n"
                << "  piko-island --version       Print version\n";
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << "piko-island " << piko::kAppVersion << "\n";
            return 0;
        }
        if (arg == "--toggle") {
            piko::RuntimeInfo rt;
            if (piko::load_runtime_info(cfg_dir, rt)) {
                return piko::ipc_post_action(rt.port, rt.token, "/toggle") ? 0 : 1;
            }
            return 1;
        }
    }

    // Single-instance check: if already running, toggle expand/collapse and exit cleanly.
    piko::RuntimeInfo existing;
    if (piko::load_runtime_info(cfg_dir, existing) && piko::ipc_check_health(existing.port, existing.token)) {
        piko::ipc_post_action(existing.port, existing.token, "/toggle");
        return 0;
    }

    return piko::run_platform_app();
}

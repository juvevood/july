#include <malloc.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/signalfd.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "app/app.hpp"
#include "app/model/updates.hpp"
#include "app/state.hpp"
#include "core/log.hpp"
#include "gfx/context.hpp"
#include "media/types.hpp"
#include "sys/mpris.hpp"
#include "sys/paths.hpp"

namespace {
    std::optional<std::string> normalize_target(std::string_view arg) {
        if (arg.starts_with("http://") || arg.starts_with("https://") || july::parse_share_url(arg).has_value()) {
            return std::string(arg);
        }
        std::error_code ec;
        const std::filesystem::path p = july::paths::expand_user_path(arg);
        if (std::filesystem::exists(p, ec)) {
            const auto canon = std::filesystem::weakly_canonical(p, ec);
            return july::paths::file_uri(ec ? p.lexically_normal() : canon);
        }
        return std::nullopt;
    }
} // namespace

// --debug     debug logging
// --script F  replay synthetic input from F, one command per line (window geometry coordinates):
//             wait MS | move X Y | click X Y [right|double|back|ctrl|shift] | press X Y | release X Y | scroll DY [wheel]
//             key [ctrl+][shift+][alt+]KEYSYM | commit TEXT | preedit TEXT (input method) | shot FILE.png (next frame)
//             exec SHELL-COMMAND | resize W H | quit; "lyrics move|click|press|release|shot …" targets the desktop lyrics
int main(int argc, char **argv) {
    std::vector<std::string> script;
    std::vector<std::string> initial_uris;
    std::optional<july::RemoteCommand> remote_cmd;
    bool scripted = false;
    bool purge_cli = false;
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        if (a == "--help" || a == "-h") {
            std::println("Usage: july [--version] [--toggle | --next | --prev | --lyrics | --open URL|PATH | --purge] [--debug] [--script FILE] [URL|PATH...]");
            return 0;
        }
        if (a == "--version" || a == "-v") {
            std::println("july {}", july::app_version());
            return 0;
        }
        if (a == "--purge") {
            purge_cli = true;
        } else if (a == "--debug") {
            july::log::min_level = july::log::Level::debug;
        } else if (a == "--toggle") {
            remote_cmd = july::RemoteCommand::toggle;
        } else if (a == "--next") {
            remote_cmd = july::RemoteCommand::next;
        } else if (a == "--prev" || a == "--previous") {
            remote_cmd = july::RemoteCommand::previous;
        } else if (a == "--lyrics") {
            remote_cmd = july::RemoteCommand::lyrics;
        } else if (a == "--open") {
            if (i + 1 >= argc) {
                std::println(stderr, "july: --open requires a URL or file path");
                return 2;
            }
            std::string_view val = argv[++i];
            if (auto target = normalize_target(val)) {
                initial_uris.push_back(std::move(*target));
            } else {
                std::println(stderr, "july: not a recognized URL or existing path: {}", val);
                return 2;
            }
        } else if (a == "--script") {
            if (i + 1 >= argc) {
                std::println(stderr, "july: --script requires a file path");
                return 1;
            }
            scripted = true;
            const char *path = argv[++i];
            std::ifstream in(path);
            if (!in) {
                std::println(stderr, "july: cannot open script: {}", path);
                return 1;
            }
            for (std::string line; std::getline(in, line);) {
                script.push_back(std::move(line));
            }
        } else if (!a.starts_with('-')) {
            if (auto target = normalize_target(a)) {
                initial_uris.push_back(std::move(*target));
            } else {
                std::println(stderr, "july: not a recognized URL or existing path: {}", a);
                return 2;
            }
        } else {
            std::println(stderr, "july: unknown option: {}", a);
            return 2;
        }
    }
    if (scripted && script.empty()) {
        return 0;
    }
    mallopt(M_ARENA_MAX, 2);

    // Signals arrive through the loop; threads created later inherit the blocked mask.
    signal(SIGPIPE, SIG_IGN);
    struct sigaction chld{};
    chld.sa_handler = SIG_DFL;
    chld.sa_flags = SA_NOCLDWAIT;
    sigaction(SIGCHLD, &chld, nullptr);
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigprocmask(SIG_BLOCK, &mask, nullptr);
    int sfd = signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);

    july::Loop loop;
    july::Bus bus(loop);
    if (purge_cli) {
        if (july::instance_running(bus)) {
            std::println(stderr, "july: another instance is running; quit it first or use Settings -> General -> User data");
            return 1;
        }
        if (!july::paths::remove_user_data_dirs(july::paths::user_data_dirs())) {
            std::println(stderr, "july: some user data directories could not be removed");
            return 1;
        }
        std::println("july: all user data and configuration removed");
        return 0;
    }
    if (remote_cmd) {
        if (!bus.get() || !july::send_remote_command(bus, *remote_cmd)) {
            std::println(stderr, "july: no running instance responded");
            return 1;
        }
        return 0;
    }
    // One July per session: a second launch brings the running one forward and leaves. Scripted runs never do.
    if (!scripted && bus.get() && july::hand_over_to_running(bus, initial_uris)) {
        july::log::info("July is already running; brought it forward");
        return 0;
    }

    july::ConfigFile config = july::load_config();
    july::gfx::select_driver(config.config.gpu.device);
    loop.watch(sfd, EPOLLIN, [&](uint32_t) {
        signalfd_siginfo info;
        const ssize_t count = read(sfd, &info, sizeof info);
        if (count == sizeof info) {
            loop.quit();
        } else if (!(count < 0 && (errno == EAGAIN || errno == EINTR))) {
            july::log::error("signal fd read failed");
        }
    });
    bool purge = false;
    {
        july::App app(loop, bus, std::move(config), std::move(script), std::move(initial_uris));
        loop.run();
        purge = app.purge_requested();
    }
    if (purge) {
        july::cancel_state_writes();
        july::paths::remove_user_data_dirs(july::paths::user_data_dirs());
    }
    return 0;
}

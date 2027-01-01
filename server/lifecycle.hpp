#pragma once
#include "server_settings.hpp"
#include <chrono>
#include <csignal>

namespace server_lifecycle {
inline volatile std::sig_atomic_t requested = 0;
inline void signal(int) { requested = 1; }
inline void install() {
    std::signal(SIGINT, signal);
    std::signal(SIGTERM, signal);
}

// Idle time is wall time, not game time. A fresh lobby gets its first player
// before the empty policy arms; a returning player cancels the countdown.
struct Policy {
    bool had_players = false;
    std::optional<double> empty_since;
    const char* update(const server_config::Settings& settings, int players, bool finished, double now) {
        if (settings.on_finished == server_config::Action::Stop && finished) return "game finished";
        if (players > 0) { had_players = true; empty_since.reset(); }
        else if (had_players && settings.on_empty == server_config::Action::Stop) {
            if (!empty_since) empty_since = now;
            if (now - *empty_since >= settings.idle_seconds) return "no joined players remain";
        }
        return nullptr;
    }
};

// Optional local-only management channel. The manager supplies a fresh private
// directory. No remote packets, ports, or privileged process-killing are used.
class Control {
    std::filesystem::path dir_;
    bool ended_ = false;
public:
    void open(const std::filesystem::path& dir) {
        if (dir.empty()) return;
        const auto target = std::filesystem::absolute(dir);
        if (!std::filesystem::is_directory(target) ||
            std::filesystem::exists(target / "status.json") || std::filesystem::exists(target / "stop"))
            throw std::runtime_error("--control-dir needs a fresh existing directory");
        dir_ = target;
        if (!publish({{"state","starting"}})) throw std::runtime_error("Cannot write local server status");
    }
    bool active() const { return !dir_.empty(); }
    bool stop() const {
        std::error_code error;
        return active() && std::filesystem::is_regular_file(dir_ / "stop", error);
    }
    bool publish(const nlohmann::json& status) const {
        if (!active()) return true;
        try {
            const auto part = dir_ / "status.tmp";
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            out << status.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
            out.close();
            if (!out) return false;
            std::filesystem::rename(part, dir_ / "status.json");
            return true;
        } catch (...) { return false; }
    }
    void finish(int code, const char* reason) {
        ended_ = publish({{"state", code == 0 ? "stopped" : "failed"}, {"exit_code", code}, {"reason", reason}});
    }
    ~Control() { if (!ended_) finish(1, "server did not complete startup or shutdown"); }
};
}

#pragma once

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>

// The client keeps its diagnostics out of the console. Everything written to
// stderr, including Qt messages, goes to one log file for the whole session.
namespace client_log {

inline std::filesystem::path default_path(const char* who) {
    std::string name = "client-";
    for (const char* c = who; *c; ++c)
        name += static_cast<char>(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    char stamp[32]{};
    const std::time_t now = std::time(nullptr);
    // Called once, before any other thread exists.
    if (const std::tm* local = std::localtime(&now))
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
    return std::filesystem::path("logs") / (name + "-" + stamp + ".log");
}

// Returns the log path, or an empty path if no log could be opened. In that
// case stderr is left as it was, so diagnostics are not lost. `who` is the side,
// or "start" when it is still to be chosen.
inline std::filesystem::path open(const char* who) {
    const char* requested = std::getenv("HARPOON_CLIENT_LOG");
    const std::filesystem::path path = requested && *requested
        ? std::filesystem::path(requested) : default_path(who);
    std::error_code error;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), error);
    // Check first: a failed freopen would close stderr.
    std::FILE* probe = std::fopen(path.string().c_str(), "a");
    if (!probe) return {};
    std::fclose(probe);
    if (!std::freopen(path.string().c_str(), "a", stderr)) return {};
    std::setvbuf(stderr, nullptr, _IONBF, 0); // Keep the last lines after a crash.
    return path;
}

} // namespace client_log

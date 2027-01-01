#pragma once

#include "server_settings.hpp"
#include "start_game.hpp"
#include <cstdio>
#include <string>
#include <string_view>

namespace server_console {
using server_config::ConsoleMode;
using server_config::Severity;
using server_config::LogFormat;

enum class Trace { None, Contact, Network };

inline bool startup_message(std::string_view line) {
    for (const auto* prefix : {start_game::READY, start_game::RESUMED, start_game::RESUMING,
                               start_game::NOT_RESUMED, start_game::PORT_IN_USE, start_game::BAD_SCENARIO})
        if (line.starts_with(prefix)) return true;
    return false;
}
inline Trace trace(std::string_view line) {
    if (line.starts_with("[PICTURE TX")) return Trace::Network;
    if (line.starts_with("[LINEAGE ") || line.starts_with("CONTACT TRACE") ||
        line.find("] CONTACT TRACE") != std::string_view::npos ||
        line.find(" — observer #") != std::string_view::npos) return Trace::Contact;
    return Trace::None;
}
inline Severity severity(std::string_view line) {
    const auto contains = [&](std::string_view word) { return line.find(word) != std::string_view::npos; };
    if (line.starts_with(start_game::NOT_RESUMED) || line.starts_with(start_game::PORT_IN_USE) ||
        line.starts_with(start_game::BAD_SCENARIO) || contains("[ERROR]") || contains("ERROR:"))
        return Severity::Error;
    if (contains("[WARN]") || contains("WARNING:") || line.starts_with("[NET] Suppressed") ||
        line.starts_with("[NET] Message rate limit") || line.starts_with("[NET] Command queue full"))
        return Severity::Warning;
    if (trace(line) != Trace::None || contains("[DEBUG]")) return Severity::Debug;
    return Severity::Info;
}
inline const char* name(Severity s) {
    switch (s) {
        case Severity::Debug: return "debug";
        case Severity::Info: return "info";
        case Severity::Warning: return "warning";
        case Severity::Error: return "error";
    }
    return "info";
}
inline const char* name(Trace t) {
    switch (t) {
        case Trace::Contact: return "contact";
        case Trace::Network: return "network";
        case Trace::None: return "event";
    }
    return "event";
}
inline bool enabled_trace(Trace t, const server_config::Settings& s) {
    return t == Trace::None || (t == Trace::Contact ? s.trace_contacts : s.trace_network);
}
inline bool file_visible(std::string_view line, const server_config::Settings& s) {
    return s.logging_enabled && enabled_trace(trace(line), s) && severity(line) >= s.log_severity;
}
inline bool compact_notice(std::string_view line) {
    for (const auto* prefix : {"Harpoon MP Release ", "Server process PID ", "Authoritative diagnostic log: ",
         "Diagnostic logging disabled", "Data root: ", "Server settings: ", "Harpoon server listening ",
         "Play styles: ", "Random seed: ", "Game file: ", "Resuming ", "LOBBY:", "PLAYERS JOIN AT ",
         "GAME OVER:", "Server stopped:", "STATUS "})
        if (line.starts_with(prefix)) return true;
    return false;
}
inline bool console_visible(std::string_view line, const server_config::Settings& s, ConsoleMode actual_mode) {
    if (startup_message(line)) return true; // This is a client-facing interface, not a diagnostic severity.
    if (trace(line) != Trace::None || severity(line) < s.console_severity) return false;
    return actual_mode != ConsoleMode::Status || severity(line) >= Severity::Warning || compact_notice(line);
}
inline std::string record(const std::string& line, double sim_time, std::string_view utc, LogFormat format) {
    if (format == LogFormat::Text) return line;
    return nlohmann::json{{"time_utc", std::string(utc)}, {"game_time_sec", sim_time},
                          {"severity", name(severity(line))}, {"category", name(trace(line))}, {"message", line}}
        .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}
inline std::string one_line(std::string line) {
    for (auto& c : line) if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
    return line;
}
// Protocol lines must start at a real line boundary and never carry ANSI styling.
inline void write(FILE* stream, const std::string& line, std::string_view style = {}, bool dashboard = false) {
    const auto safe = one_line(line);
    if (startup_message(safe)) {
        if (dashboard) std::fputc('\n', stream);
        std::fprintf(stream, "%s\n", safe.c_str());
    } else if (!style.empty())
        std::fprintf(stream, "%.*s%s\033[0m\n", static_cast<int>(style.size()), style.data(), safe.c_str());
    else std::fprintf(stream, "%s\n", safe.c_str());
    std::fflush(stream);
}
} // namespace server_console

#pragma once

#include "decision_windows.hpp"
#include "game_clock.hpp"
#include "player_folder.hpp"
#include "scenario_hunt.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// SM2: one Qt-free contract for the dedicated server and its manager.
// NetworkSettings separately loads the shared network.json.
namespace server_config {
namespace fs = std::filesystem;
using Json = nlohmann::json;

enum class DebugView { Off, Local, Remote };
enum class ConsoleMode { Status, Dashboard, Events };
enum class Color { Auto, Always, Never };
enum class Severity { Debug, Info, Warning, Error };
enum class Destination { Stdout, Stderr };
enum class LogFormat { Text, JsonLines };
enum class Action { Continue, Stop };

struct Settings {
    fs::path logs, games;  // Absolute, resolved against the data root.
    fs::path scenario, resume; // Empty means no explicit choice.
    std::optional<scenario_hunt::Task> hunt;
    bool computer;
    std::string style_blue, style_red;
    std::optional<uint64_t> seed;
    int time_rate;
    double time_limit_min;
    DecisionWindows::Options turns;
    DebugView debug_view;
    ConsoleMode console_mode;
    Color color;
    Severity console_severity;
    Destination console_destination;
    double status_interval_sec;
    bool logging_enabled;
    Severity log_severity;
    LogFormat log_format;
    bool trace_contacts, trace_network;
    bool stop_with_input;
    Action on_empty, on_finished;
    double idle_seconds;
};

struct Loaded {
    Settings settings;
    Json effective; // Fully merged versioned document, before CLI/save overrides.
    Json overrides; // Only this administrator's changes; preserve when editing.
    fs::path file;
};

inline fs::path absolute(const fs::path& root, const fs::path& path) {
    return (path.is_absolute() ? path : root / path).lexically_normal();
}
inline fs::path own_file(const fs::path& root) { return absolute(root, player_folder::of(root)) / "server.json"; }
inline fs::path shipped_file(const fs::path& root) { return root / "config" / "server.json"; }
inline void require(bool okay, const std::string& key, const char* message) {
    if (!okay) throw std::runtime_error(key + ": " + message);
}
inline void keys(const Json& obj, const std::string& key, std::initializer_list<const char*> names) {
    require(obj.is_object(), key, "must be an object");
    for (const auto& [name, value] : obj.items()) {
        bool known = false;
        for (const auto* each : names) if (name == each) known = true;
        require(known, key + "." + name, "unknown setting");
    }
    for (const auto* name : names) require(obj.contains(name), key + "." + name, "missing setting");
}
inline std::string string(const Json& v, const std::string& key) {
    require(v.is_string(), key, "must be a string");
    auto s = v.get<std::string>();
    require(s.find('\0') == std::string::npos, key, "must not contain NUL");
    return s;
}
inline bool boolean(const Json& v, const std::string& key) {
    require(v.is_boolean(), key, "must be true or false");
    return v.get<bool>();
}
inline double number(const Json& v, const std::string& key, double min, double max) {
    require(v.is_number(), key, "must be a number");
    const double n = v.get<double>();
    require(std::isfinite(n) && n >= min && n <= max, key, "number out of range");
    return n;
}
inline int integer(const Json& v, const std::string& key, int min, int max) {
    require(v.is_number_integer(), key, "must be an integer");
    return static_cast<int>(number(v, key, min, max));
}
template<class E>
inline E choice(const Json& v, const std::string& key, std::initializer_list<std::pair<const char*, E>> choices) {
    const auto s = string(v, key);
    for (const auto& [name, value] : choices) if (s == name) return value;
    throw std::runtime_error(key + ": unknown choice '" + s + "'");
}
inline Severity severity(const Json& v, const std::string& key) {
    return choice<Severity>(v, key, {{"debug", Severity::Debug}, {"info", Severity::Info}, {"warning", Severity::Warning}, {"error", Severity::Error}});
}
inline fs::path path(const fs::path& root, const Json& v, const std::string& key, bool nullable = false) {
    if (nullable && v.is_null()) return {};
    const auto s = string(v, key);
    require(!s.empty(), key, "must not be empty");
    return absolute(root, fs::path(std::u8string(s.begin(), s.end())));
}

inline Settings read(const fs::path& data_root, const Json& j) {
    const auto root = fs::absolute(data_root).lexically_normal();
    keys(j, "server", {"schema_version", "paths", "game", "console", "logging", "lifecycle"});
    require(integer(j.at("schema_version"), "schema_version", 1, 1) == 1, "schema_version", "unsupported version");
    const auto& p = j.at("paths");
    const auto& g = j.at("game");
    const auto& c = j.at("console");
    const auto& l = j.at("logging");
    const auto& f = j.at("lifecycle");
    keys(p, "paths", {"logs", "games"});
    keys(g, "game", {"scenario", "resume", "random_hunt", "computer", "style_blue", "style_red", "seed", "time_rate", "time_limit_min", "turns", "debug_view"});
    const auto& t = g.at("turns");
    keys(t, "game.turns", {"game_min", "deadline_min", "missed"});
    keys(c, "console", {"mode", "color", "severity", "destination", "status_interval_sec"});
    keys(l, "logging", {"enabled", "severity", "format", "trace_contacts", "trace_network"});
    keys(f, "lifecycle", {"stop_with_input", "on_empty", "idle_seconds", "on_finished"});
    Settings s{};
    s.logs = path(root, p.at("logs"), "paths.logs");
    s.games = p.at("games").is_null() ? absolute(root, player_folder::games(root)) : path(root, p.at("games"), "paths.games");
    s.scenario = path(root, g.at("scenario"), "game.scenario", true);
    s.resume = path(root, g.at("resume"), "game.resume", true);
    if (!g.at("random_hunt").is_null()) {
        scenario_hunt::Task task;
        require(scenario_hunt::parse(string(g.at("random_hunt"), "game.random_hunt"), task), "game.random_hunt", "expected any, convoy, ferry or patrol");
        s.hunt = task;
    }
    require(static_cast<int>(!s.scenario.empty()) + static_cast<int>(!s.resume.empty()) + static_cast<int>(s.hunt.has_value()) <= 1,
            "game", "choose only one of scenario, resume and random_hunt");
    s.computer = boolean(g.at("computer"), "game.computer");
    s.style_blue = string(g.at("style_blue"), "game.style_blue");
    s.style_red = string(g.at("style_red"), "game.style_red");
    const auto& seed = g.at("seed");
    if (!seed.is_null()) {
        require(seed.is_number_unsigned() || (seed.is_number_integer() && seed.get<int64_t>() >= 0), "game.seed", "must be an unsigned 64-bit integer or null");
        s.seed = seed.get<uint64_t>();
    }
    s.time_rate = integer(g.at("time_rate"), "game.time_rate", 0, GameClock::RATES.back());
    require(s.time_rate == 0 || GameClock::valid(s.time_rate), "game.time_rate", "invalid game clock rate");
    s.time_limit_min = number(g.at("time_limit_min"), "game.time_limit_min", 0, 100000);
    require(s.time_limit_min == 0 || s.time_limit_min >= 1, "game.time_limit_min", "use zero or at least one minute");
    const double turn = number(t.at("game_min"), "game.turns.game_min", 0, DecisionWindows::LONGEST_MIN);
    require(turn == 0 || turn >= DecisionWindows::SHORTEST_SEC / 60, "game.turns.game_min", "use zero or at least three minutes");
    number(t.at("deadline_min"), "game.turns.deadline_min", 0, DecisionWindows::LONGEST_DEADLINE_MIN);
    string(t.at("missed"), "game.turns.missed");
    s.turns = DecisionWindows::load(t);
    s.debug_view = choice<DebugView>(g.at("debug_view"), "game.debug_view", {{"off", DebugView::Off}, {"local", DebugView::Local}, {"remote", DebugView::Remote}});
    s.console_mode = choice<ConsoleMode>(c.at("mode"), "console.mode", {{"status", ConsoleMode::Status}, {"dashboard", ConsoleMode::Dashboard}, {"events", ConsoleMode::Events}});
    s.color = choice<Color>(c.at("color"), "console.color", {{"auto", Color::Auto}, {"always", Color::Always}, {"never", Color::Never}});
    s.console_severity = severity(c.at("severity"), "console.severity");
    s.console_destination = choice<Destination>(c.at("destination"), "console.destination", {{"stdout", Destination::Stdout}, {"stderr", Destination::Stderr}});
    s.status_interval_sec = number(c.at("status_interval_sec"), "console.status_interval_sec", 0.1, 3600);
    s.logging_enabled = boolean(l.at("enabled"), "logging.enabled");
    s.log_severity = severity(l.at("severity"), "logging.severity");
    s.log_format = choice<LogFormat>(l.at("format"), "logging.format", {{"text", LogFormat::Text}, {"jsonl", LogFormat::JsonLines}});
    s.trace_contacts = boolean(l.at("trace_contacts"), "logging.trace_contacts");
    s.trace_network = boolean(l.at("trace_network"), "logging.trace_network");
    s.stop_with_input = boolean(f.at("stop_with_input"), "lifecycle.stop_with_input");
    s.on_empty = choice<Action>(f.at("on_empty"), "lifecycle.on_empty", {{"continue", Action::Continue}, {"stop", Action::Stop}});
    s.on_finished = choice<Action>(f.at("on_finished"), "lifecycle.on_finished", {{"continue", Action::Continue}, {"stop", Action::Stop}});
    s.idle_seconds = number(f.at("idle_seconds"), "lifecycle.idle_seconds", 0, 2592000);
    return s;
}

// Unlike JSON merge_patch, null is an explicit setting (e.g. clear a seed).
inline void overlay(Json& into, const Json& changes) {
    require(changes.is_object(), "override", "must be an object");
    for (const auto& [k, v] : changes.items()) {
        if (into.contains(k) && into[k].is_object() && v.is_object()) overlay(into[k], v);
        else into[k] = v;
    }
}

inline Json parse(const fs::path& file) {
    try {
        std::ifstream input(file, std::ios::binary);
        if (!input) throw std::runtime_error("cannot open");
        std::vector<std::set<std::string>> seen;
        auto callback = [&](int, Json::parse_event_t event, Json& value) {
            if (event == Json::parse_event_t::object_start) seen.emplace_back();
            else if (event == Json::parse_event_t::object_end) seen.pop_back();
            else if (event == Json::parse_event_t::key && !seen.back().insert(value.get<std::string>()).second)
                throw std::runtime_error("duplicate key: " + value.get<std::string>());
            return true;
        };
        auto j = Json::parse(input, callback);
        require(j.is_object(), "server", "must be an object");
        return j;
    } catch (const std::exception& e) { throw std::runtime_error(file.string() + ": " + e.what()); }
}

inline Loaded load(const fs::path& data_root, const fs::path& explicit_file = {}) {
    const auto root = fs::absolute(data_root).lexically_normal();
    const auto shipped = shipped_file(root);
    auto effective = parse(shipped);
    try { (void)read(root, effective); }
    catch (const std::exception& e) { throw std::runtime_error(shipped.string() + ": " + e.what()); }
    const auto file = explicit_file.empty() ? own_file(root) : absolute(root, explicit_file);
    Json overrides = Json::object();
    if (!explicit_file.empty() || fs::exists(file) || fs::is_symlink(fs::symlink_status(file))) overrides = parse(file);
    overlay(effective, overrides);
    try { return {read(root, effective), std::move(effective), std::move(overrides), file}; }
    catch (const std::exception& e) { throw std::runtime_error(file.string() + ": " + e.what()); }
}

// Change only the given keys. Validate the old file and the complete resulting
// document before writing anything. Same-filesystem rename publishes all at once.
inline Loaded save(const fs::path& data_root, const Json& changes, const fs::path& explicit_file = {}) {
    const auto root = fs::absolute(data_root).lexically_normal();
    const auto file = explicit_file.empty() ? own_file(root) : absolute(root, explicit_file);
    require(fs::weakly_canonical(file) != fs::weakly_canonical(shipped_file(root)), "override", "cannot overwrite shipped settings");
    if (fs::exists(file)) require(!fs::equivalent(file, shipped_file(root)), "override", "cannot overwrite shipped settings");
    require(!fs::is_symlink(fs::symlink_status(file)), "override", "cannot replace a symbolic link");
    auto shipped = parse(shipped_file(root));
    (void)read(root, shipped);
    Json overrides = fs::exists(file) ? parse(file) : Json::object();
    auto old = shipped;
    overlay(old, overrides);
    (void)read(root, old);
    overlay(overrides, changes);
    auto effective = shipped;
    overlay(effective, overrides);
    auto settings = read(root, effective);
    fs::create_directories(file.parent_path());
    fs::path temporary;
    std::random_device random;
    for (int i = 0; i < 32; ++i) {
        auto candidate = file.parent_path() / (".server-config-" + std::to_string(random()));
        if (fs::create_directory(candidate)) { temporary = std::move(candidate); break; }
    }
    require(!temporary.empty(), "override", "cannot create temporary directory");
    struct Cleanup {
        fs::path dir;
        ~Cleanup() { std::error_code ignored; fs::remove_all(dir, ignored); }
    } cleanup{temporary};
    const auto part = temporary / "server.json";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << overrides.dump(2) << '\n';
        out.close();
        require(static_cast<bool>(out), "override", "could not write settings");
    }
    fs::rename(part, file);
    return {std::move(settings), std::move(effective), std::move(overrides), file};
}
} // namespace server_config

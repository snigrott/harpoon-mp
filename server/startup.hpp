#pragma once
#include "server_settings.hpp"
#include "network_settings.hpp"
#include <charconv>
#include <cstdlib>
#include <string>
#include <vector>

// SM3: parse CLI choices separately from settings files, so the caller can
// discover the data directory first and then apply the proper precedence.
namespace server_startup {
using server_config::Json;
namespace fs = std::filesystem;
struct Options {
    fs::path data_root, config, scenario, resume, control_dir;
    std::optional<scenario_hunt::Task> hunt;
    Json changes = Json::object();
    std::string bind;
    uint16_t port = 0;
    std::optional<bool> lobby;
    bool start_window = false, help = false, version = false, check = false;
    bool turn_options = false, live_option = false;
    bool seed_option = false, rate_option = false, limit_option = false;

    bool source_selected() const { return !scenario.empty() || !resume.empty() || hunt.has_value(); }
};
inline constexpr const char* USAGE =
    "Usage: %s [--config=PATH] [--data-root=PATH] [--color=auto|always|never] [--port=NUMBER] [--bind=IPv4] [--lobby | --no-lobby]\n"
    "  [--debug-view | --debug-view-remote | --no-debug-view] [--computer=on|off] [--style-blue=STYLE] [--style-red=STYLE]\n"
    "  [--time-limit=GAME_MINUTES | --scenario-time-limit] [--live | --turns=GAME_MINUTES [--deadline=MINUTES] [--missed-deadline=standing-orders|wait|computer]]\n"
    "  [--time-rate=1..30] [--seed=NUMBER] [--stop-with-input | --keep-running] [--control-dir=PATH] [--scenario PATH | scenario.json | --random-hunt[=any|convoy|ferry|patrol]]\n"
    "  or: %s --resume=GAME_FILE [other options, but no scenario or seed]\n"
    "  or: %s --start-window | --help | --version\n"
    "  or: %s --check-config [--data-root=PATH] [--config=PATH] [other options]\n";

inline double minutes(const std::string& text, double least, double most, const char* option) {
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (text.empty() || *end || !std::isfinite(value) || value < least || value > most)
        throw std::runtime_error(std::string(option) + " is outside its permitted range");
    return value;
}
inline fs::path path(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

inline Options parse(const std::vector<std::string>& args) {
    Options o;
    auto& j = o.changes;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& a = args[i];
        const auto value = [&](size_t n) { return a.substr(n); };
        const auto next_path = [&](const std::string& option) {
            if (i + 1 >= args.size() || args[i+1].empty() || args[i+1][0] == '-')
                throw std::runtime_error(option + " requires a path");
            return path(args[++i]);
        };
        if (a == "--help" || a == "-h") o.help = true;
        else if (a == "--version") o.version = true;
        else if (a == "--check-config") o.check = true;
        else if (a == "--start-window") o.start_window = true;
        else if (a == "--config") o.config = next_path(a);
        else if (a.starts_with("--config=") && a.size() > 9) o.config = path(value(9));
        else if (a.starts_with("--data-root=") && a.size() > 12) o.data_root = path(value(12));
        else if (a == "--color=auto" || a == "--color=always" || a == "--color=never") j["console"]["color"] = value(8);
        else if (a == "--debug-view") {
            if (!j.contains("game") || j["game"].value("debug_view", std::string{}) != "remote") j["game"]["debug_view"] = "local";
        } else if (a == "--no-debug-view") j["game"]["debug_view"] = "off";
        else if (a == "--debug-view-remote") j["game"]["debug_view"] = "remote";
        else if (a == "--computer=on" || a == "--computer=off") j["game"]["computer"] = a == "--computer=on";
        else if (a.starts_with("--seed=")) {
            uint64_t n = 0;
            const auto end = a.data() + a.size();
            const auto result = std::from_chars(a.data()+7, end, n);
            if (result.ec != std::errc{} || result.ptr != end) throw std::runtime_error("--seed needs an unsigned 64-bit whole number");
            j["game"]["seed"] = n; o.seed_option = true;
        } else if (a.starts_with("--turns=")) {
            j["game"]["turns"]["game_min"] = minutes(value(8), DecisionWindows::SHORTEST_SEC/60, DecisionWindows::LONGEST_MIN, "--turns");
            o.turn_options = true;
        } else if (a.starts_with("--deadline=")) {
            j["game"]["turns"]["deadline_min"] = minutes(value(11), 0, DecisionWindows::LONGEST_DEADLINE_MIN, "--deadline");
            o.turn_options = true;
        } else if (a.starts_with("--missed-deadline=")) {
            DecisionWindows::Missed missed;
            if (!DecisionWindows::parse(value(18), missed)) throw std::runtime_error("--missed-deadline is standing-orders, wait or computer");
            j["game"]["turns"]["missed"] = DecisionWindows::name(missed); o.turn_options = true;
        } else if (a.starts_with("--time-rate=")) {
            int n = 0;
            const auto end = a.data() + a.size();
            const auto result = std::from_chars(a.data()+12, end, n);
            if (result.ec != std::errc{} || result.ptr != end || !GameClock::valid(n) || value(12) != std::to_string(n))
                throw std::runtime_error("--time-rate is a whole number from 1 to 30");
            j["game"]["time_rate"] = n; o.rate_option = true;
        } else if (a == "--random-hunt" || a.starts_with("--random-hunt=")) {
            if (!scenario_hunt::parse(a == "--random-hunt" ? "any" : value(14), o.hunt.emplace()))
                throw std::runtime_error("--random-hunt is any, convoy, ferry or patrol");
        } else if (a.starts_with("--resume=") && a.size() > 9) o.resume = path(value(9));
        else if (a == "--stop-with-input") j["lifecycle"]["stop_with_input"] = true;
        else if (a == "--keep-running") j["lifecycle"]["stop_with_input"] = false;
        else if (a.starts_with("--control-dir=") && a.size() > 14) o.control_dir = path(value(14));
        else if (a.starts_with("--bind=") && a.size() > 7) o.bind = value(7);
        else if (a == "--lobby" || a == "--no-lobby") o.lobby = a == "--lobby";
        else if (a == "--live") { j["game"]["turns"]["game_min"] = 0; o.live_option = true; }
        else if (a == "--scenario-time-limit") { j["game"]["time_limit_min"] = 0; o.limit_option = true; }
        else if (a.starts_with("--time-limit=")) {
            j["game"]["time_limit_min"] = minutes(value(13), 1, 100000, "--time-limit"); o.limit_option = true;
        } else if (a.starts_with("--style-blue=")) j["game"]["style_blue"] = value(13);
        else if (a.starts_with("--style-red=")) j["game"]["style_red"] = value(12);
        else if (a.starts_with("--port=")) {
            o.port = NetworkSettings::split("x:"+value(7), 0).port;
            if (!o.port) throw std::runtime_error("--port needs a number from 1 to 65535");
        } else if (a == "--scenario" || a.starts_with("--scenario=")) {
            if (!o.scenario.empty()) throw std::runtime_error("Specify only one scenario path");
            if (a == "--scenario") o.scenario = next_path(a);
            else if (a.size() > 11) o.scenario = path(value(11));
            else throw std::runtime_error("--scenario requires a path");
        } else if (!a.empty() && a[0] != '-' && o.scenario.empty()) o.scenario = path(a);
        else throw std::runtime_error("Unknown or duplicate argument: " + a);
    }
    if (static_cast<int>(o.help)+static_cast<int>(o.version)+static_cast<int>(o.start_window)>0 && args.size()!=1)
        throw std::runtime_error("--help, --version and --start-window take no other options");
    if (static_cast<int>(!o.scenario.empty())+static_cast<int>(!o.resume.empty())+static_cast<int>(o.hunt.has_value())>1)
        throw std::runtime_error("Choose only one of scenario, resume and random hunt");
    return o;
}

inline server_config::Settings apply(const fs::path& root, Json effective, const Options& o) {
    server_config::overlay(effective, o.changes);
    // The CLI source is a choice, not three independent fields. CLI paths will
    // be resolved by main with SM1's caller-relative fallback.
    if (o.source_selected()) {
        for (const auto k : {"scenario", "resume", "random_hunt"}) effective["game"][k] = nullptr;
    }
    auto s = server_config::read(root, effective);
    if (o.source_selected()) { s.scenario = o.scenario; s.resume = o.resume; s.hunt = o.hunt; }
    if (!s.resume.empty() && (o.seed_option || o.rate_option || o.limit_option || o.turn_options || o.live_option))
        throw std::runtime_error("Cannot resume: a saved game has its own seed, time limit, turns and speed of time");
    if (o.live_option && o.turn_options) throw std::runtime_error("--live cannot be combined with turn options");
    if (o.turn_options && !s.turns.on()) throw std::runtime_error("--deadline and --missed-deadline need --turns");
    return s;
}
// A journal's values are authoritative, including null turns (a live game).
// Return the names of conflicting settings so main can log them after opening
// the diagnostic file. A later scenario change should not inherit a saved
// game's duration as a command-line override.
inline std::vector<std::string> apply_saved(server_config::Settings& s,
        const Json& scenario, uint64_t seed, bool computer, const Json& turns, int rate) {
    if (rate != 0 && !GameClock::valid(rate)) throw std::runtime_error("its speed of time is not valid");
    const auto saved_turns = turns.is_null() ? DecisionWindows::Options{} : DecisionWindows::load(turns);
    if (!std::isfinite(saved_turns.game_min) || (saved_turns.game_min != 0 &&
        (saved_turns.game_min < DecisionWindows::SHORTEST_SEC / 60 || saved_turns.game_min > DecisionWindows::LONGEST_MIN)) ||
        !std::isfinite(saved_turns.deadline_min) || saved_turns.deadline_min < 0 ||
        saved_turns.deadline_min > DecisionWindows::LONGEST_DEADLINE_MIN)
        throw std::runtime_error("its turns or deadline are not valid");
    double limit = 0;
    if (scenario.contains("time") && scenario.at("time").is_object()) {
        const auto& time = scenario.at("time");
        if (time.contains("duration_min") && time.at("duration_min").is_number())
            limit = time.at("duration_min").get<double>();
    }
    auto blue = game_strategy::Catalog::style_of(scenario, "BLUE");
    auto red = game_strategy::Catalog::style_of(scenario, "RED");
    std::vector<std::string> overridden;
    if (DecisionWindows::save(s.turns) != DecisionWindows::save(saved_turns)) overridden.push_back("game.turns");
    if (s.time_rate != rate) overridden.push_back("game.time_rate");
    if (s.seed && *s.seed != seed) overridden.push_back("game.seed");
    if (s.computer != computer) overridden.push_back("game.computer");
    if (s.time_limit_min > 0 && s.time_limit_min != limit) overridden.push_back("game.time_limit_min");
    if (!s.style_blue.empty() && s.style_blue != blue) overridden.push_back("game.style_blue");
    if (!s.style_red.empty() && s.style_red != red) overridden.push_back("game.style_red");
    s.turns = saved_turns; s.time_rate = rate; s.seed = seed; s.computer = computer;
    s.time_limit_min = 0; s.style_blue = std::move(blue); s.style_red = std::move(red);
    return overridden;
}
} // namespace server_startup

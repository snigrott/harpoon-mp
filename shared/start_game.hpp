#pragma once

#include "decision_windows.hpp"
#include "sensors/visual_rules.hpp"
#include "protocol.hpp"
#include "network_settings.hpp"
#include "scenario_files.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

// What the client's start window does, apart from drawing it: finding the game's
// files, describing a scenario, and starting a server on this computer.
namespace start_game {
using Json = nlohmann::json;
namespace fs = std::filesystem;

struct Choice {
    std::string file;       // As scenario_files::list() names it.
    Side side = Side::Blue;
    bool computer = true;   // Commands BLUE and RED while they have no player.
    bool others = true;     // Players on other computers may join.
    bool lobby = false;     // GR-101: time waits until the host starts the game.
    bool debug_view = false;
    DecisionWindows::Options turns; // GR-065. Off: a live game.
    std::array<std::string, 2> styles{}; // GR-104: how BLUE and RED play. Empty: as the scenario says.
    int limit_min = 0;      // GR-112. Zero: as the scenario says.
};

inline constexpr const char* READY = "Scenario ready: "; // The server's line once it can be joined.
inline constexpr const char* RESUMED = "Game resumed at ";  // The same for a saved game, which is played again first.
inline constexpr const char* RESUMING = "Resuming: game time ";
inline constexpr const char* NOT_RESUMED = "Cannot resume ";
inline constexpr const char* PORT_IN_USE = "Failed to create ENet server on UDP port "; // And its number.
inline constexpr const char* BAD_SCENARIO = "Failed to load scenario JSON: ";

// The first folder that holds the game's files.
inline std::optional<fs::path> find_root(const std::vector<fs::path>& candidates) {
    std::error_code error;
    for (const auto& folder : candidates)
        if (!folder.empty() && fs::is_directory(folder / "database", error) && fs::is_directory(folder / "config", error) &&
            fs::is_directory(folder / "scenarios", error)) return fs::absolute(folder, error);
    return std::nullopt;
}

// Every word must occur in the title, the description or the file name.
inline bool matches(const Json& scenario, const std::string& search) {
    const auto lower = [](std::string text) {
        for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return text;
    };
    std::string text;
    for (const char* key : {"title", "description", "file"})
        if (scenario.contains(key) && scenario[key].is_string()) text += scenario[key].get<std::string>() + '\n';
    text = lower(std::move(text));
    std::istringstream words(lower(search));
    for (std::string word; words >> word;) if (text.find(word) == std::string::npos) return false;
    return true;
}

// "2 ships, 1 submarine". Numbers only: which ships they are stays unknown (GR-038).
inline std::string forces(const Json& scenario, Side side) {
    const auto all = scenario.value("forces", Json::object());
    const auto own = all.value(player_side_name(side), Json::object());
    std::string text;
    const char* const kinds[4][3] = {{"ships", "ship", "ships"}, {"submarines", "submarine", "submarines"},
                                     {"aircraft", "aircraft", "aircraft"}, {"bases", "base", "bases"}};
    for (const auto& [key, one, many] : kinds)
        if (const int count = own.value(key, 0); count > 0)
            text += (text.empty() ? "" : ", ") + std::to_string(count) + ' ' + (count == 1 ? one : many);
    return text.empty() ? "no units" : text;
}

// Without units there is nothing to command, but anybody may watch as NEUTRAL.
inline bool can_play(const Json& scenario, Side side) {
    return !scenario.contains("error") && (side == Side::Neutral || forces(scenario, side) != "no units");
}

inline Side playable_side(const Json& scenario, Side wanted) {
    for (const Side side : {wanted, Side::Blue, Side::Red}) if (can_play(scenario, side)) return side;
    return Side::Neutral;
}

inline std::string computer_text(Side side) {
    return side == Side::Neutral ? "The computer commands BLUE and RED while they have no player"
        : std::string("The computer commands ") + (side == Side::Blue ? "RED" : "BLUE") + " while it has no player";
}

struct Details { std::string place, date, weather, briefing; };

inline std::string degrees(double value, char positive, char negative) {
    const long minutes = std::lround(std::abs(value) * 60.0);
    char text[48];
    std::snprintf(text, sizeof(text), "%ld°%02ld′ %c", minutes / 60, minutes % 60, value < 0.0 ? negative : positive);
    return text;
}

// Only the briefing of the side asked for, as the server does. Whatever cannot be
// read stays empty: the server says what is wrong with the file.
inline Details details(const fs::path& root, const std::string& file, Side side) {
    Details result;
    const auto path = scenario_files::find(root, file);
    if (!path) return result;
    std::ifstream input(*path);
    const Json scenario = Json::parse(input, nullptr, false);
    if (!scenario.is_object()) return result;
    const auto section = [&](const char* key) {
        return scenario.contains(key) && scenario[key].is_object() ? scenario[key] : Json::object(); };
    const auto number = [](const Json& object, const char* key) {
        return object.contains(key) && object[key].is_number() ? std::optional<double>(object[key].get<double>()) : std::nullopt; };
    const auto word = [](const Json& object, const char* key) {
        return object.contains(key) && object[key].is_string() ? object[key].get<std::string>() : std::string{}; };

    const Json map = section("map"), environment = section("environment"), time = section("time");
    const auto latitude = number(map, "center_lat"), longitude = number(map, "center_lon");
    if (latitude && longitude) result.place = degrees(*latitude, 'N', 'S') + ", " + degrees(*longitude, 'E', 'W');

    const std::string start = word(time, "start_time_utc");
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    if (std::sscanf(start.c_str(), "%4d-%2d-%2dT%2d:%2d", &year, &month, &day, &hour, &minute) == 5 && month >= 1 && month <= 12) {
        static const char* const months[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                             "September", "October", "November", "December"};
        char text[64];
        std::snprintf(text, sizeof(text), "%d %s %d, %02d:%02d UTC", day, months[month - 1], year, hour, minute);
        result.date = text;
    }

    const Json sensors = environment.contains("game_sensor_environment") && environment["game_sensor_environment"].is_object()
        ? environment["game_sensor_environment"] : Json::object();
    const std::string rain = word(sensors, "rain").empty() ? "none" : word(sensors, "rain");
    std::vector<std::string> weather;
    try {
        const auto light = game_visual::Conditions::parse(environment, time);
        const bool night = light.is_night(0.0, latitude.value_or(0.0), longitude.value_or(0.0));
        weather.push_back(night ? "night" : "day");
        weather.push_back("visibility " + std::to_string(std::lround(light.visibility(night, rain, 0.0))) + " %");
    } catch (const std::exception&) {}
    if (rain != "none") weather.push_back(rain + " rain");
    if (const auto sea = number(environment, "sea_state")) weather.push_back("sea state " + std::to_string(std::lround(*sea)));
    if (const auto wind = number(environment, "wind_kts")) weather.push_back("wind " + std::to_string(std::lround(*wind)) + " kt");
    for (const auto& item : weather) result.weather += (result.weather.empty() ? "" : ", ") + item;
    if (!result.weather.empty() && result.weather[0] >= 'a' && result.weather[0] <= 'z')
        result.weather[0] = static_cast<char>(result.weather[0] - 'a' + 'A');

    if (scenario.contains("sides") && scenario["sides"].is_array())
        for (const auto& entry : scenario["sides"])
            if (entry.is_object() && word(entry, "id") == player_side_name(side)) result.briefing = word(entry, "briefing");
    return result;
}

// The same binary/data root and shutdown policy for either kind of local server.
inline std::vector<std::string> base_arguments(const fs::path& root, bool dedicated) {
    return {"--color=never", dedicated ? "--keep-running" : "--stop-with-input",
        "--data-root=" + scenario_files::utf8(root)};
}
inline std::vector<std::string> dedicated_arguments(const fs::path& root, const fs::path& control) {
    auto args = base_arguments(root,true);
    args.push_back("--control-dir=" + scenario_files::utf8(control));
    return args;
}
inline std::string listen_address(const NetworkSettings& network, bool others) {
    return others ? network.listen_on : "127.0.0.1";
}
inline std::string local_endpoint(const NetworkSettings& network, bool others) {
    auto address = listen_address(network,others);
    if (address == "0.0.0.0") address = "127.0.0.1";
    return address + ":" + std::to_string(network.port);
}
inline void local_arguments(std::vector<std::string>& args, const NetworkSettings& network, bool others, bool debug_view) {
    args.push_back("--bind=" + listen_address(network,others));
    args.push_back("--port=" + std::to_string(network.port));
    args.push_back(debug_view ? "--debug-view" : "--no-debug-view");
}
// Empty when the scenario is not there any more. Explicit window choices
// override dedicated defaults without writing any administrator settings.
inline std::vector<std::string> server_arguments(const Choice& choice, const fs::path& root, const NetworkSettings& network) {
    const auto path = scenario_files::find(root, choice.file);
    if (!path) return {};
    auto arguments = base_arguments(root,false);
    local_arguments(arguments, network, choice.others, choice.debug_view);
    arguments.push_back(choice.computer || !choice.others ? "--computer=on" : "--computer=off");
    arguments.push_back(choice.others && choice.lobby ? "--lobby" : "--no-lobby");
    arguments.push_back("--style-blue=" + choice.styles[0]);
    arguments.push_back("--style-red=" + choice.styles[1]);
    arguments.push_back(choice.limit_min > 0 ? "--time-limit=" + std::to_string(choice.limit_min) : "--scenario-time-limit");
    if (choice.turns.on()) {
        const auto number = [](double value) { char text[32]; std::snprintf(text, sizeof(text), "%.0f", value); return std::string(text); };
        arguments.push_back("--turns=" + number(choice.turns.game_min));
        arguments.push_back("--deadline=" + number(choice.turns.deadline_min));
        arguments.push_back(std::string("--missed-deadline=") + DecisionWindows::name(choice.turns.missed));
    } else arguments.push_back("--live");
    arguments.push_back("--scenario");
    arguments.push_back(scenario_files::utf8(*path));
    return arguments;
}

// GR-063. Scenario, seed, turns and the computer's part are in the file.
inline std::vector<std::string> resume_arguments(const fs::path& game, bool others, bool debug_view, const fs::path& root, const NetworkSettings& network) {
    auto arguments = base_arguments(root,false);
    local_arguments(arguments,network,others,debug_view);
    arguments.push_back("--resume=" + scenario_files::utf8(game));
    return arguments;
}

inline bool is_ready(const std::string& output, const char* line = READY) {
    return output.rfind(line, 0) == 0 || output.find(std::string("\n") + line) != std::string::npos;
}
// How far a saved game has been played again: "90 min". Empty at first.
inline std::string resumed_to(const std::string& output) {
    const auto at = output.rfind(RESUMING);
    if (at == std::string::npos) return {};
    const auto from = at + std::string(RESUMING).size();
    return output.substr(from, output.find_first_of("\r\n", from) - from);
}

// Why the server stopped before the game began, from what it printed.
inline std::string failure(const std::string& output) {
    if (const auto at = output.find(PORT_IN_USE); at != std::string::npos)
        return "Another game is already running on this computer: UDP port " + std::to_string(std::atoi(output.c_str() + at + std::string(PORT_IN_USE).size())) + " is in use. Close that game first, or use "
               "\"Join a Game\" with the address 127.0.0.1 to play in it.";
    if (const auto at = output.find(BAD_SCENARIO); at != std::string::npos) {
        const auto from = at + std::string(BAD_SCENARIO).size();
        return "This scenario cannot be played: " + output.substr(from, output.find_first_of("\r\n", from) - from) +
               "\nOpen it in the scenario editor to correct it, or choose another.";
    }
    if (const auto at = output.rfind(NOT_RESUMED); at != std::string::npos) {
        const auto end = output.find_first_of("\r\n", at);
        const std::string line = output.substr(at, end == std::string::npos ? end : end - at);
        const auto why = line.find(".hgame: ");
        return "This game cannot go on: " + (why == std::string::npos ? line : line.substr(why + 8)) + "\nThe file was left as it is.";
    }
    std::string last;
    std::istringstream lines(output);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) last = line;
    }
    return "The server stopped before the game could begin." + (last.empty() ? std::string{} : "\nIts last message was: " + last);
}

inline std::string no_answer(const std::string& host, int port) {
    return "There is no answer from " + host + ". Check the address, that the game is running there and open to other computers, "
           "and that the firewall of that computer lets UDP port " + std::to_string(port) + " through.";
}

inline std::string no_such_name(const std::string& host) {
    return "No computer was found under the name " + host + ". Check the spelling and this computer's connection to the internet.";
}

} // namespace start_game

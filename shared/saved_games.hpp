#pragma once
// GR-063: the saved games of player/games, for the start window. Reads only the first and the last lines of each.
#include "game_journal.hpp"
#include "player_folder.hpp"
#include <algorithm>
#include <chrono>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace saved_games {

struct Game {
    std::filesystem::path path;
    std::string title, problem;             // problem: why it cannot go on; empty if it probably can.
    std::filesystem::file_time_type saved{};
    double game_sec = 0.0;                  // To the last full minute.
    bool turns = false;
    std::optional<Side> side;               // Where somebody last played.
    std::string description;
    nlohmann::json scenario;
};

inline Game read(const std::filesystem::path& path) {
    Game game;
    game.path = path;
    std::error_code error;
    game.saved = std::filesystem::last_write_time(path, error);
    GameJournal::Start start;
    if (!GameJournal::read_start(path, start, game.problem)) {
        // Of another version: at least what it was called.
        std::ifstream in(path, std::ios::binary);
        std::string line;
        std::getline(in, line);
        const auto head = nlohmann::json::parse(line, nullptr, false);
        if (head.is_object() && head.contains("scenario") && head["scenario"].is_object()) start.scenario = head["scenario"];
        if (head.is_object() && head.contains("scenario_file") && head["scenario_file"].is_string()) start.scenario_file = head["scenario_file"].get<std::string>();
    }
    game.turns = !start.turns.is_null();
    game.scenario = std::move(start.scenario);
    if (const auto about = game.scenario.is_object() ? game.scenario.value("scenario", nlohmann::json::object()) : nlohmann::json::object(); about.is_object()) {
        const auto word = [&](const char* key) { return about.contains(key) && about[key].is_string() ? about[key].get<std::string>() : std::string{}; };
        game.title = word("title");
        game.description = word("description");
    }
    if (game.title.empty()) game.title = start.scenario_file.empty() ? path.stem().string() : start.scenario_file;
    // The end of the file says how far it went and who was there.
    constexpr std::uintmax_t TAIL = 512 * 1024;
    const auto size = std::filesystem::file_size(path, error);
    if (error) return game;
    std::ifstream in(path, std::ios::binary);
    in.seekg(static_cast<std::streamoff>(size > TAIL ? size - TAIL : 0));
    std::string line;
    std::getline(in, line); // The start, or half a line.
    while (std::getline(in, line)) {
        if (!line.starts_with("[\"check\"") && !line.starts_with("[\"step\"")) continue;
        const auto entry = nlohmann::json::parse(line, nullptr, false);
        if (!entry.is_array() || entry.size() < 2 || !entry[1].is_number()) continue;
        if (entry[0] == "check") game.game_sec = entry[1].get<double>();
        else if (entry.size() >= 5)
            for (const Side side : {Side::Blue, Side::Red}) // By their number, as the server counts them.
                if (const auto& there = entry[2 + static_cast<size_t>(side)]; there.is_number() && there.get<int>() > 0) { game.side = side; break; }
    }
    return game;
}

// The latest first.
inline std::vector<Game> list(const std::filesystem::path& root) {
    std::vector<Game> games;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(player_folder::games(root), error))
        if (entry.path().extension() == ".hgame") games.push_back(read(entry.path()));
    std::sort(games.begin(), games.end(), [](const Game& a, const Game& b) { return a.saved > b.saved; });
    return games;
}

inline std::string duration(double seconds) {
    const long minutes = static_cast<long>(seconds / 60.0);
    return minutes < 1 ? "less than a minute" : minutes < 60 ? std::to_string(minutes) + " min" : std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

} // namespace saved_games

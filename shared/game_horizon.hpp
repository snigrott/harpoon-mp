#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <nlohmann/json.hpp>

// GR-001: original game categories, not measured antenna heights.
enum class GameHorizonCategory : uint8_t { Waterline, Low, Standard, High };

inline GameHorizonCategory parse_game_horizon_category(const std::string& name) {
    if (name == "waterline") return GameHorizonCategory::Waterline;
    if (name == "low") return GameHorizonCategory::Low;
    if (name == "standard") return GameHorizonCategory::Standard;
    if (name == "high") return GameHorizonCategory::High;
    throw std::runtime_error("unknown game horizon category: " + name);
}

inline double game_horizon_contribution(GameHorizonCategory category) {
    switch (category) {
        case GameHorizonCategory::Waterline: return 0.0;
        case GameHorizonCategory::Low: return 0.75;
        case GameHorizonCategory::Standard: return 1.0;
        case GameHorizonCategory::High: return 1.25;
    }
    throw std::runtime_error("invalid game horizon category");
}

// Scenario overrides are explicit; source parameters and radar signature
// never select the category. Reject the retired numeric field rather than
// silently changing the behavior of a scenario that used it.
inline GameHorizonCategory resolve_game_horizon_category(
        const nlohmann::json& game_attributes, const nlohmann::json& unit) {
    if (unit.contains("game_horizon_elevation"))
        throw std::runtime_error("game_horizon_elevation retired; use game_horizon_category");
    if (unit.contains("game_horizon_category"))
        return parse_game_horizon_category(unit.at("game_horizon_category").get<std::string>());
    return parse_game_horizon_category(
        game_attributes.value("game_horizon_category", std::string("standard")));
}

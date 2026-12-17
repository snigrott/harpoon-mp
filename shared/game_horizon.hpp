#pragma once

#include <cstdint>
#include <cmath>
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

// Representative heights in game metres. These are synthetic defaults,
// chosen as squares to preserve the original category contributions.
inline constexpr double GAME_HORIZON_REFERENCE_HEIGHT_M = 16.0;

inline double game_horizon_height_m(GameHorizonCategory category) {
    switch (category) {
        case GameHorizonCategory::Waterline: return 0.0;
        case GameHorizonCategory::Low: return 9.0;
        case GameHorizonCategory::Standard: return GAME_HORIZON_REFERENCE_HEIGHT_M;
        case GameHorizonCategory::High: return 25.0;
    }
    throw std::runtime_error("invalid game horizon category");
}

inline double game_horizon_contribution(GameHorizonCategory category) {
    // Normalize the square-root height term to the standard category.
    // The scenario's existing scale stays in game nautical miles.
    return std::sqrt(game_horizon_height_m(category) / GAME_HORIZON_REFERENCE_HEIGHT_M);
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

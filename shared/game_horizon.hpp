#pragma once

#include <cstdint>
#include <cmath>
#include <stdexcept>
#include <string>
#include <nlohmann/json.hpp>

// GR-001: original game categories, not measured antenna heights.
enum class GameHorizonCategory : uint8_t {
    Waterline, Low, Standard, High,
    PatrolCraft, Corvette, Frigate, Destroyer, Cruiser, Battleship,
    AmphibiousAssault, AircraftCarrier, FishingCraft, SmallMerchant,
    GeneralCargo, Reefer, BulkCarrier, ProductTanker, CrudeTanker,
    LpgCarrier, LngCarrier, Roro, VehicleCarrier, ContainerShip,
    LargeContainerShip, CruiseShip, Ferry
};

struct GameHorizonClass {
    GameHorizonCategory category;
    const char* name;
    double height_m;
};

// Original, provisional game values; not real installation measurements.
inline constexpr GameHorizonClass GAME_HORIZON_CLASSES[] = {
    {GameHorizonCategory::Waterline, "waterline", 0},
    {GameHorizonCategory::Low, "low", 9},
    {GameHorizonCategory::Standard, "standard", 16},
    {GameHorizonCategory::High, "high", 25},
    {GameHorizonCategory::PatrolCraft, "patrol_craft", 9},
    {GameHorizonCategory::Corvette, "corvette", 12},
    {GameHorizonCategory::Frigate, "frigate", 16},
    {GameHorizonCategory::Destroyer, "destroyer", 20},
    {GameHorizonCategory::Cruiser, "cruiser", 20},
    {GameHorizonCategory::Battleship, "battleship", 25},
    {GameHorizonCategory::AmphibiousAssault, "amphibious_assault", 30},
    {GameHorizonCategory::AircraftCarrier, "aircraft_carrier", 36},
    {GameHorizonCategory::FishingCraft, "fishing_craft", 9},
    {GameHorizonCategory::SmallMerchant, "small_merchant", 12},
    {GameHorizonCategory::GeneralCargo, "general_cargo", 20},
    {GameHorizonCategory::Reefer, "reefer", 20},
    {GameHorizonCategory::BulkCarrier, "bulk_carrier", 25},
    {GameHorizonCategory::ProductTanker, "product_tanker", 20},
    {GameHorizonCategory::CrudeTanker, "crude_tanker", 25},
    {GameHorizonCategory::LpgCarrier, "lpg_carrier", 20},
    {GameHorizonCategory::LngCarrier, "lng_carrier", 25},
    {GameHorizonCategory::Roro, "roro", 25},
    {GameHorizonCategory::VehicleCarrier, "vehicle_carrier", 25},
    {GameHorizonCategory::ContainerShip, "container_ship", 25},
    {GameHorizonCategory::LargeContainerShip, "large_container_ship", 36},
    {GameHorizonCategory::CruiseShip, "cruise_ship", 36},
    {GameHorizonCategory::Ferry, "ferry", 16}
};

inline GameHorizonCategory parse_game_horizon_category(const std::string& name) {
    for (const auto& entry : GAME_HORIZON_CLASSES)
        if (name == entry.name) return entry.category;
    throw std::runtime_error("unknown game horizon category: " + name);
}

// Reference height preserves the legacy game-distance scale.
inline constexpr double GAME_HORIZON_REFERENCE_HEIGHT_M = 16.0;

inline double game_horizon_height_m(GameHorizonCategory category) {
    for (const auto& entry : GAME_HORIZON_CLASSES)
        if (category == entry.category) return entry.height_m;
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

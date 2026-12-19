#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <utility>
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
    LargeContainerShip, CruiseShip, Ferry, VeryLow
};

struct GameHorizonClass {
    GameHorizonCategory category;
    const char* name;
};

// Supported category keys. Numerical class defaults live in the game database.
inline constexpr GameHorizonClass GAME_HORIZON_CLASSES[] = {
    {GameHorizonCategory::Waterline, "waterline"},
    {GameHorizonCategory::VeryLow, "very_low"},
    {GameHorizonCategory::Low, "low"},
    {GameHorizonCategory::Standard, "standard"},
    {GameHorizonCategory::High, "high"},
    {GameHorizonCategory::PatrolCraft, "patrol_craft"},
    {GameHorizonCategory::Corvette, "corvette"},
    {GameHorizonCategory::Frigate, "frigate"},
    {GameHorizonCategory::Destroyer, "destroyer"},
    {GameHorizonCategory::Cruiser, "cruiser"},
    {GameHorizonCategory::Battleship, "battleship"},
    {GameHorizonCategory::AmphibiousAssault, "amphibious_assault"},
    {GameHorizonCategory::AircraftCarrier, "aircraft_carrier"},
    {GameHorizonCategory::FishingCraft, "fishing_craft"},
    {GameHorizonCategory::SmallMerchant, "small_merchant"},
    {GameHorizonCategory::GeneralCargo, "general_cargo"},
    {GameHorizonCategory::Reefer, "reefer"},
    {GameHorizonCategory::BulkCarrier, "bulk_carrier"},
    {GameHorizonCategory::ProductTanker, "product_tanker"},
    {GameHorizonCategory::CrudeTanker, "crude_tanker"},
    {GameHorizonCategory::LpgCarrier, "lpg_carrier"},
    {GameHorizonCategory::LngCarrier, "lng_carrier"},
    {GameHorizonCategory::Roro, "roro"},
    {GameHorizonCategory::VehicleCarrier, "vehicle_carrier"},
    {GameHorizonCategory::ContainerShip, "container_ship"},
    {GameHorizonCategory::LargeContainerShip, "large_container_ship"},
    {GameHorizonCategory::CruiseShip, "cruise_ship"},
    {GameHorizonCategory::Ferry, "ferry"}
};

inline GameHorizonCategory parse_game_horizon_category(const std::string& name) {
    for (const auto& entry : GAME_HORIZON_CLASSES)
        if (name == entry.name) return entry.category;
    throw std::runtime_error("unknown game horizon category: " + name);
}

// Reference height preserves the legacy game-distance scale.
inline constexpr double GAME_HORIZON_REFERENCE_HEIGHT_M = 16.0;

// One validated catalog per simulation. Legacy defaults are retained only
// for direct, catalog-free synthetic tests and programmatic legacy entities.
class GameHorizonCatalog {
    std::map<GameHorizonCategory, double> heights_{
        {GameHorizonCategory::Waterline, 0},
        {GameHorizonCategory::VeryLow, 4},
        {GameHorizonCategory::Low, 9},
        {GameHorizonCategory::Standard, GAME_HORIZON_REFERENCE_HEIGHT_M},
        {GameHorizonCategory::High, 25}
    };
public:
    void load(const std::filesystem::path& path) {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("cannot open game horizon catalog: " + path.string());
        nlohmann::json root;
        input >> root;
        assign(root);
    }

    void assign(const nlohmann::json& root) {
        if (root.at("schema_version") != "1.0")
            throw std::runtime_error("unsupported game horizon catalog schema");
        const auto& heights = root.at("heights_m");
        if (!heights.is_object())
            throw std::runtime_error("game horizon heights_m must be an object");
        std::map<GameHorizonCategory, double> parsed;
        for (const auto& [key, value] : heights.items()) {
            const auto category = parse_game_horizon_category(key);
            if (!value.is_number())
                throw std::runtime_error("invalid game height for " + key);
            const double height = value.get<double>();
            if (!std::isfinite(height) || height < 0)
                throw std::runtime_error("invalid game height for " + key);
            parsed.emplace(category, height);
        }
        for (const auto& entry : GAME_HORIZON_CLASSES)
            if (!parsed.count(entry.category))
                throw std::runtime_error("missing game height for " + std::string(entry.name));
        if (!(parsed.at(GameHorizonCategory::VeryLow) > 0 &&
              parsed.at(GameHorizonCategory::VeryLow) < parsed.at(GameHorizonCategory::Low)))
            throw std::runtime_error("very_low must be between waterline and low");
        // Preserve exact legacy override semantics.
        if (parsed.at(GameHorizonCategory::Waterline) != 0 ||
            parsed.at(GameHorizonCategory::Low) != 9 ||
            parsed.at(GameHorizonCategory::Standard) != GAME_HORIZON_REFERENCE_HEIGHT_M ||
            parsed.at(GameHorizonCategory::High) != 25)
            throw std::runtime_error("legacy game horizon heights must remain unchanged");
        heights_ = std::move(parsed);
    }

    double height_m(GameHorizonCategory category) const {
        const auto found = heights_.find(category);
        if (found == heights_.end())
            throw std::runtime_error("game horizon class catalog not loaded");
        return found->second;
    }

    double contribution(GameHorizonCategory category) const {
        // Preserve the existing normalized game-distance scale.
        return std::sqrt(height_m(category) / GAME_HORIZON_REFERENCE_HEIGHT_M);
    }
};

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

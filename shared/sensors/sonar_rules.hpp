#pragma once

#include "sonar_layers.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

// GR-022: Harpoon V sonar tables (5.4, pages 5-7 to 5-19) as plain functions.
// Nothing here knows about platforms, contacts or scheduling.
namespace game_sonar {

enum class Ice : uint8_t { None = 0, Marginal = 1, Pack = 2 };
enum class Mounting : uint8_t { AllRound = 0, Bow = 1, Keel = 2, Flank = 3, AftDeck = 4 };
enum class Nature : uint8_t { Unknown = 0, Ship = 1, Submarine = 2, Torpedo = 3 };

inline constexpr double MAX_CHANCE = 0.90;
inline constexpr double ALERTED_BONUS = 0.15;
inline constexpr double CLASSIFICATION_BONUS = 0.15;
inline constexpr double ALERTED_FOR_SEC = 720.0; // Four Tactical Turns.
inline constexpr double SHALLOW_WATER_M = 200.0; // Intermediate II or less.
inline constexpr double CONVERGENCE_DEPTH_M = 2100.0;
inline constexpr double STREAMED_MAX_KTS = 25.0;
inline constexpr double HIGH_SPEED_ARRAY_KTS = 7.0;
inline constexpr int PINGING_NOISE = 8;

// What the water does. Unknown depth (zero) means deep enough not to matter
// and gives no convergence zones or bottom bounce.
struct Conditions {
    double water_depth_m = 0.0;
    bool land_between = false;   // Then nothing is heard, on any path.
    double path_depth_m = -1.0; // Shallowest on the way of a long path; below zero, as water_depth_m.
    int shipping = 0; // 0 light, 1 moderate, 2 heavy.
    int rain = 0;     // 0 none to 4 torrential.
    Ice ice = Ice::None;
    bool rocky_bottom = false;
    bool mediterranean = false;
    double zone_spacing_nm = 30.0;
    // Set for each observer and target.
    bool alerted = false;      // This platform's sonars held the target in an earlier turn.
    bool contact_held = false; // Heard in an earlier turn and still held.

    bool shallow() const { return water_depth_m > 0.0 && water_depth_m <= SHALLOW_WATER_M; }

    double long_path_depth_m() const { return path_depth_m >= 0.0 ? path_depth_m : water_depth_m; }

    static Conditions parse(const nlohmann::json& environment, const std::string& rain_name, double latitude_deg) {
        Conditions result;
        const auto given = [&](const char* key) { return environment.contains(key) && !environment.at(key).is_null(); };
        const auto choice = [&](const char* key, const std::string& fallback) {
            return given(key) ? environment.at(key).get<std::string>() : fallback;
        };
        if (given("water_depth_m")) {
            result.water_depth_m = environment.at("water_depth_m").get<double>();
            if (!std::isfinite(result.water_depth_m) || result.water_depth_m <= 0.0)
                throw std::runtime_error("water_depth_m must be above zero");
        }
        const std::string traffic = choice("shipping", "light");
        if (traffic == "moderate") result.shipping = 1;
        else if (traffic == "heavy") result.shipping = 2;
        else if (traffic != "light") throw std::runtime_error("unknown shipping: " + traffic);
        const std::string ice_name = choice("ice", "none");
        if (ice_name == "marginal") result.ice = Ice::Marginal;
        else if (ice_name == "pack") result.ice = Ice::Pack;
        else if (ice_name != "none") throw std::runtime_error("unknown ice: " + ice_name);
        const std::string bottom = choice("sea_bottom", "soft");
        if (bottom == "rocky") result.rocky_bottom = true;
        else if (bottom != "soft") throw std::runtime_error("unknown sea_bottom: " + bottom);
        const std::string ocean = choice("ocean", "open");
        if (ocean == "mediterranean") result.mediterranean = true;
        else if (ocean != "open") throw std::runtime_error("unknown ocean: " + ocean);
        result.zone_spacing_nm = result.mediterranean ? 20.0 : std::abs(latitude_deg) >= 66.0 ? 25.0 : 30.0;
        result.rain = rain_name == "light" ? 1 : rain_name == "moderate" ? 2 :
            rain_name == "heavy" ? 3 : rain_name == "torrential" ? 4 : 0;
        return result;
    }
};

// Table columns 0-8, 9-15, 16-20, 21-25, 26-30 and over 30 knots.
inline int speed_step(double kts) {
    return kts > 30.0 ? 5 : kts > 25.0 ? 4 : kts > 20.0 ? 3 : kts > 15.0 ? 2 : kts > 8.0 ? 1 : 0;
}
inline bool blind(double searcher_kts) { return searcher_kts > 30.0; }

inline int passive_speed_modifier(double contact_kts, double searcher_kts) {
    constexpr int table[6][5]{{0, -1, -3, -6, -8}, {1, 0, -2, -4, -6}, {2, 1, -1, -3, -5},
        {3, 2, 0, -2, -4}, {4, 3, 1, -1, -3}, {5, 4, 2, 0, -2}};
    return table[speed_step(contact_kts)][std::min(4, speed_step(searcher_kts))];
}
inline int active_speed_modifier(double contact_kts, double searcher_kts) {
    constexpr int table[6][5]{{0, 0, -1, -2, -4}, {0, 0, 0, -1, -3}, {1, 0, 0, 0, -2},
        {1, 1, 1, 0, -1}, {2, 2, 1, 1, 0}, {2, 2, 2, 1, 0}};
    return table[speed_step(contact_kts)][std::min(4, speed_step(searcher_kts))];
}

// Only the noisiest source counts in open water; ice replaces rain and traffic.
inline int passive_environment_modifier(int sea_state, const Conditions& water, AcousticBand band) {
    constexpr int sea[]{1, 1, 0, 0, -1, -2, -4, -6, -8, -8};
    const int waves = sea[std::clamp(sea_state, 0, 9)];
    if (water.ice == Ice::Pack) return -3;
    if (water.ice == Ice::Marginal) return waves - (band >= AcousticBand::LMF ? 3 : 2);
    const int surface = waves - water.shipping;
    return water.rain > 0 ? std::min(surface, -2 * water.rain) : surface;
}
inline int active_environment_modifier(int sea_state, const Conditions& water) {
    constexpr int sea[]{0, 0, -1, -1, -2, -3, -5, -7, -9, -9};
    const int waves = sea[std::clamp(sea_state, 0, 9)];
    return water.ice == Ice::Pack ? -3 : water.ice == Ice::Marginal ? waves - 2 : waves;
}
inline int shallow_modifier(const Conditions& water, AcousticBand band) {
    if (!water.shallow()) return 0;
    return band == AcousticBand::HF ? -1 : band == AcousticBand::MF ? -2 : -3;
}

// "Sonar Range/Probability": 50% at the modified range, 5% for each tenth of
// it, at most 90%, and nothing past the 10% column.
inline double chance_at(double range_nm, double half_range_nm) {
    if (!std::isfinite(range_nm) || !std::isfinite(half_range_nm) || range_nm < 0.0 || half_range_nm <= 0.0) return 0.0;
    const double ratio = range_nm / half_range_nm;
    return ratio > 1.8 + 1e-9 ? 0.0 : std::min(MAX_CHANCE, 1.0 - 0.5 * ratio);
}

// Bearing from the bow, 0 to 180 degrees either side.
inline bool in_baffles(Mounting mounting, double relative_bearing_deg) {
    const double off_bow = std::abs(std::remainder(relative_bearing_deg, 360.0));
    switch (mounting) {
        case Mounting::Bow: return off_bow > 150.0;
        case Mounting::Keel: return off_bow > 135.0;
        case Mounting::Flank: return off_bow < 30.0 || off_bow > 150.0;
        case Mounting::AftDeck: return off_bow < 45.0;
        case Mounting::AllRound: break;
    }
    return false;
}

// Aspect Diagram, page 10-2: narrow within 20 degrees of bow or stern, broad
// within 30 degrees of the beam.
inline int aspect_modifier(double bearing_from_target_bow_deg) {
    const double off_bow = std::abs(std::remainder(bearing_from_target_bow_deg, 360.0));
    const double off_axis = std::min(off_bow, 180.0 - off_bow);
    return off_axis < 20.0 ? -1 : off_axis > 60.0 ? 1 : 0;
}

// ---- Convergence zones and bottom bounce (5.4.7) ----

// The zone this range lies in, counted from one, or zero between zones.
inline int zone_at(double range_nm, double spacing_nm) {
    if (!(range_nm > 0.0) || !(spacing_nm > 0.0)) return 0;
    const int zone = static_cast<int>(std::lround(range_nm / spacing_nm));
    return zone >= 1 && std::abs(range_nm - zone * spacing_nm) <= 0.05 * zone * spacing_nm ? zone : 0;
}
inline bool zones_possible(const Conditions& water, AcousticBand band, int generation) {
    return generation >= 3 && water.long_path_depth_m() >= CONVERGENCE_DEPTH_M && band != AcousticBand::HF &&
        (band != AcousticBand::MF || water.mediterranean);
}
inline int searcher_zone_modifier(double searcher_kts) {
    constexpr int values[]{0, -1, -2, -3, -3, -4};
    return values[speed_step(searcher_kts)];
}
// noise_rank runs from 0 (extremely quiet) to 4 (loud).
inline int passive_zones(int noise_rank, AcousticBand band, double contact_kts, double searcher_kts) {
    if (noise_rank < 0) return 0;
    constexpr int added[5][6]{{0, 0, 0, 1, 1, 2}, {0, 0, 1, 1, 2, 2}, {0, 1, 1, 2, 2, 3},
        {0, 1, 2, 2, 3, 3}, {0, 1, 2, 3, 3, 4}};
    // Very quiet targets start one zone down (errata, GR-025).
    const int base = noise_rank == 4 ? (band <= AcousticBand::LF ? 2 : 1) :
        noise_rank == 3 ? (band == AcousticBand::VLF ? 2 : 1) : noise_rank <= 1 ? -1 : 0;
    return base + added[std::min(noise_rank, 4)][speed_step(contact_kts)] + searcher_zone_modifier(searcher_kts);
}
inline int active_zones(int generation, double searcher_kts) {
    const int base = generation >= 7 ? 3 : generation >= 5 ? 2 : generation >= 3 ? 1 : 0;
    return base + searcher_zone_modifier(searcher_kts);
}
inline int generation_modifier(int generation) {
    return generation >= 6 ? 1 : generation == 5 ? 0 : generation == 4 ? -1 : -2;
}
inline double long_path_chance(int modifier_total, int zone = 1) {
    return std::clamp(0.60 + 0.05 * modifier_total - 0.10 * (zone - 1), 0.0, MAX_CHANCE);
}
// The table is linear in depth: 4-8 nm at 2,000 m to 10-20 nm at 5,000 m.
inline bool bottom_bounce_reaches(const Conditions& water, AcousticBand band, int generation, double range_nm) {
    return water.rocky_bottom && band == AcousticBand::LMF && generation >= 3 &&
        water.long_path_depth_m() >= 2000.0 && water.long_path_depth_m() <= 5000.0 &&
        range_nm >= water.long_path_depth_m() / 500.0 && range_nm <= water.long_path_depth_m() / 250.0;
}

// ---- Acoustic intercept receivers (5.4.5) ----

inline double intercept_factor(int generation, AcousticBand band) {
    if (band < AcousticBand::LMF) return 0.0;
    const double step = generation >= 5 ? 5.0 : generation >= 3 ? 4.0 : 3.0;
    return band == AcousticBand::HF ? step - 1.0 : step;
}
inline double intercept_bearing_error_deg(int generation) {
    constexpr double values[]{20.0, 15.0, 10.0, 5.0, 3.0};
    return values[std::clamp(generation, 1, 5) - 1];
}

// ---- Passive classification (5.4.6.6) ----
// 0 no data, 1 ship, submarine or torpedo, 2 adds propulsion, 3 the class.
inline int classification_level(double chance, double roll) {
    return roll < chance ? 3 : roll < chance + 0.10 ? 2 : roll < chance + 0.20 ? 1 : 0;
}

inline AcousticBand parse_band(const std::string& name) {
    if (name == "VLF") return AcousticBand::VLF;
    if (name == "LF") return AcousticBand::LF;
    if (name == "LMF") return AcousticBand::LMF;
    if (name == "MF") return AcousticBand::MF;
    if (name == "HF") return AcousticBand::HF;
    throw std::runtime_error("unknown sonar band: " + name);
}
inline const char* band_name(AcousticBand band) {
    constexpr const char* names[]{"VLF", "LF", "LMF", "MF", "HF"};
    return names[static_cast<int>(band)];
}
inline Mounting parse_mounting(const std::string& name) {
    if (name == "all_round") return Mounting::AllRound;
    if (name == "bow") return Mounting::Bow;
    if (name == "keel") return Mounting::Keel;
    if (name == "flank") return Mounting::Flank;
    if (name == "aft_deck") return Mounting::AftDeck;
    throw std::runtime_error("unknown sonar mounting: " + name);
}

} // namespace game_sonar

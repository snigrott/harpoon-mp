#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>

// GR-053: flying low, after Harpoon V 4.5.2 and 4.5.3. Nobody orders an aircraft into a
// hillside: its crew climbs over high ground by itself. What is left is the risk of flying
// so low that a gust or a turn is enough.
namespace game_low_flight {

inline constexpr double OVER_SEA_M = 30.0;        // Very low flight.
inline constexpr double OVER_LAND_M = 100.0;      // Between the hills, above the ground.
inline constexpr double CLEARANCE_M = 120.0;      // PROVISIONAL: above the highest ground when not flying between the hills.
inline constexpr double TURN_SEC = 180.0;         // The rulebook throws once in a turn...
inline constexpr double THROW_SEC = 30.0;         // ...the game more often, with the same risk in all.
inline constexpr double SHARP_TURN_DEG = 30.0;
inline constexpr double HILLS_MANEUVER = 0.5;     // Rating of an aeroplane between the hills.
inline constexpr double HOVER_KTS = 5.0;          // PROVISIONAL: slower than this a helicopter hovers.
inline constexpr double CLEAR_SIGHT_PCT = 50.0, NIGHT_VISION_PCT = 10.0; // Visibility needed between the hills.
// PROVISIONAL.
inline constexpr double LOOK_SEC = 2.0;           // Between looks at the ground ahead.
inline constexpr double AHEAD_SEC = 300.0, AHEAD_STEP_NM = 0.5;
inline constexpr int AHEAD_STEPS = 60;
inline constexpr double CLIMB_SHARE = 0.8;        // Of its best climb, counted on for the ground ahead.
inline constexpr double APPROACH_NM = 10.0;       // Round its own base it knows the way in and out.
inline constexpr double SHIP_APPROACH_NM = 3.0;

enum class Where : uint8_t { No, Sea, Hills };

// In percent for three minutes. Supersonic flight is not possible down there (GR-049).
inline double crash_pct(double speed_kts, double minutes_low, bool sharp_turn, bool under_fire) {
    if (speed_kts <= 150.0) return 0.0;
    const double base = speed_kts <= 250.0 ? 1.0 : speed_kts <= 350.0 ? 2.0 : speed_kts <= 450.0 ? 3.0 : speed_kts <= 550.0 ? 5.0 : 8.0;
    return base + std::min(5.0, std::floor(minutes_low / 3.0)) + (sharp_turn ? 2.0 : 0.0) + (under_fire ? 2.0 : 0.0);
}
inline double chance_each_throw(double pct) { return 1.0 - std::pow(1.0 - std::clamp(pct / 100.0, 0.0, 1.0), THROW_SEC / TURN_SEC); }

struct State {
    double next_look_sec = 0.0;
    double floor_m = 0.0;            // Not lower than this for the ground here and ahead.
    double ground_m = 0.0;           // Highest ground in this square mile; zero at sea.
    bool departing = false;          // Just launched, still climbing out.
    Where where = Where::No;
    double since_sec = 0.0, next_throw_sec = 0.0;
    std::array<double, 6> turned{};  // Degrees, in each of the last throws' time.
    size_t slot = 0;
    double last_heading_deg = 0.0;
    double under_fire_sec = -1.0e9;
    std::optional<double> told_for;  // The height that was ordered when the crew said it climbs.
    bool told_risk = false, told_blind = false, told_too_high = false;

    double turned_deg() const { double sum = 0.0; for (double d : turned) sum += d; return sum; }
    double pct(double speed_kts, double now_sec) const {
        return where == Where::No ? 0.0 : crash_pct(speed_kts, (now_sec - since_sec) / 60.0, turned_deg() > SHARP_TURN_DEG, now_sec - under_fire_sec <= TURN_SEC);
    }
};

} // namespace game_low_flight

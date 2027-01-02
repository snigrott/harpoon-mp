#pragma once

#include "game_flight_performance.hpp"
#include "units.hpp"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

// GR-049: how an aircraft turns, changes speed and burns fuel. Fuel is counted
// in miles at cruise speed, as Harpoon V 4.7 does. Players order a speed; the
// throttle follows from it. Factors are the rulebook's, joined up between the
// throttle settings because the game runs in real time.
namespace game_flight {

enum class Engine : uint8_t { None, Jet, Propeller, Turboshaft };
enum class Size : uint8_t { VerySmall, Small, Medium, Large };
enum class Throttle : uint8_t { None, Loiter, Cruise, High, Military, Afterburner, Hover };
enum class Fuel : uint8_t { Enough, Joker, Bingo, Unreachable };

inline constexpr double LOW_M = 2000.0, MEDIUM_M = 7500.0, HIGH_M = 15500.0;
inline constexpr double VERY_LOW_M = 30.0;
inline constexpr double LOITER_FACTOR = 0.8;       // 4.7.4.
inline constexpr double JET_MILITARY_FACTOR = 3.0, PROPELLER_MILITARY_FACTOR = 1.5, AFTERBURNER_FACTOR = 10.0;
inline constexpr double JET_LOW_FACTOR = 2.0;      // 4.7.3.
inline constexpr double MINIMUM_SPEED = 0.2;       // Of full military power, 4.2.
inline constexpr double MAX_TURN_DEG_PER_SEC = 6.0; // 180 degrees in 30 seconds, 4.4.
inline constexpr double SPEED_OF_SOUND_KTS = 661.0; // At sea level.
// With drop tanks, 4.2: 650 kt low, 640 kt medium, 570 kt above.
inline constexpr double TANK_LIMIT_KTS[3]{650.0, 640.0, 570.0};
// PROVISIONAL.
inline constexpr double LOITER_SPEED = 0.75;       // Of cruise speed: near the best endurance.
inline constexpr double RESERVE = 0.10;            // Of internal fuel, kept for the landing.
inline constexpr double JOKER_MARGIN = 0.10;
inline constexpr double GRAVITY = 9.80665;
// GR-055.
inline constexpr double REFUEL_SEC = 900.0;        // 4.9: about fifteen minutes to full.
inline constexpr double REFUEL_BESIDE_NM = 0.05, REFUEL_REACH_NM = 0.12, REFUEL_WAIT_NM = 0.4; // PROVISIONAL, with the next two.
inline constexpr double REFUEL_HEIGHT_M = 40.0, REFUEL_SPEED_KTS = 5.0;
// GR-056, PROVISIONAL.
inline constexpr double TANKER_REACH_NM = 0.5, TANKER_HEIGHT_M = 150.0, TANKER_SPEED_KTS = 20.0;

// GR-055 and GR-056: what fuel can be handed over with.
enum Gear : uint8_t { FROM_SHIP = 1, BOOM = 2, DROGUE = 4 };
inline uint8_t gear_named(const std::string& name) {
    if (name == "boom") return BOOM;
    if (name == "drogue") return DROGUE;
    throw std::runtime_error("unknown refuelling gear: " + name);
}
inline const char* gear_name(uint8_t gear) { return gear == BOOM ? "boom" : gear == DROGUE ? "drogue" : "hose"; }

struct Band { double cruise = 0.0, military = 0.0, afterburner = 0.0; double top() const { return std::max(military, afterburner); } };

struct Spec {
    Engine engine = Engine::None;
    Size size = Size::Medium;
    double maneuver = 1.0;
    Band bands[4];
    double minimum_kts = 0.0;
    double range_nm = 0.0;
    int max_tanks = 0;
    double tank_nm = 0.0;
    double runway_m = 0.0; // Zero takes off vertically.
    bool carrier_gear = false; // GR-057: for catapults and arresting gear.
    bool refuel_from_ships = false; // GR-055: takes fuel through a hose while it hovers beside one.
    uint8_t takes_fuel = 0, gives_fuel = 0; // GR-056: Gear bits, in the air.
    double kg_per_nm = 0.0;  // Fuel burned for each cruise mile.
    Performance performance; // GR-093. Without it, turning goes by the maneuver rating and fuel by factors.
    bool fitted() const { return engine != Engine::None; }
    bool vertical() const { return runway_m <= 0.0; }
    bool rotary() const { return engine == Engine::Turboshaft; }
};

inline int band_index(double altitude_m) { return altitude_m <= LOW_M ? 0 : altitude_m <= MEDIUM_M ? 1 : altitude_m <= HIGH_M ? 2 : 3; }

inline Spec read(const nlohmann::json& flight) {
    Spec s;
    const auto number = [](const nlohmann::json& from, const char* key) {
        const double value = from.at(key).get<double>();
        if (!std::isfinite(value) || value <= 0.0) throw std::runtime_error(std::string("invalid flight data: ") + key);
        return value;
    };
    const auto engine = flight.at("engine").get<std::string>(), size = flight.at("size").get<std::string>();
    s.engine = engine == "jet" ? Engine::Jet : engine == "propeller" ? Engine::Propeller : engine == "turboshaft" ? Engine::Turboshaft
        : throw std::runtime_error("unknown engine in flight data: " + engine);
    s.size = size == "very_small" ? Size::VerySmall : size == "small" ? Size::Small : size == "medium" ? Size::Medium : size == "large" ? Size::Large
        : throw std::runtime_error("unknown size in flight data: " + size);
    s.maneuver = number(flight, "maneuver_rating");
    s.range_nm = number(flight, "cruise_range_nm");
    const auto& speeds = flight.at("speeds_kts");
    constexpr const char* NAMES[]{"low", "medium", "high", "very_high"};
    for (size_t i = 0; i < 4; ++i) {
        if (!speeds.contains(NAMES[i])) {
            if (i == 0) throw std::runtime_error("flight data needs speeds_kts.low");
            s.bands[i] = s.bands[i - 1];
            continue;
        }
        const auto& from = speeds.at(NAMES[i]);
        s.bands[i] = {number(from, "cruise"), number(from, "full_military"), from.contains("afterburner") ? number(from, "afterburner") : 0.0};
        if (s.bands[i].military < s.bands[i].cruise || (s.bands[i].afterburner > 0.0 && s.bands[i].afterburner <= s.bands[i].military))
            throw std::runtime_error("flight speeds must rise from cruise to full military power to afterburner");
    }
    s.minimum_kts = s.rotary() ? 0.0 : flight.contains("minimum_speed_kts") ? number(flight, "minimum_speed_kts") : MINIMUM_SPEED * s.bands[0].military;
    if (const auto tanks = flight.find("drop_tanks"); tanks != flight.end()) {
        s.max_tanks = static_cast<int>(number(*tanks, "max"));
        s.tank_nm = number(*tanks, "added_range_nm");
    }
    if (flight.contains("runway_m")) s.runway_m = number(flight, "runway_m");
    s.carrier_gear = flight.value("carrier_gear", false);
    s.refuel_from_ships = flight.value("refuel_from_ships", false);
    if (flight.contains("takes_fuel")) s.takes_fuel = gear_named(flight.at("takes_fuel").get<std::string>());
    if (flight.contains("gives_fuel")) for (const auto& name : flight.at("gives_fuel")) s.gives_fuel |= gear_named(name.get<std::string>());
    if (s.refuel_from_ships && !s.rotary()) throw std::runtime_error("only helicopters can refuel_from_ships");
    return s;
}

// What it can do at this height, tanks and the sound barrier near the sea included.
inline double top_speed_kts(const Spec& s, double altitude_m, bool tanks, bool between_hills = false) {
    const int band = band_index(altitude_m);
    double top = s.bands[band].top();
    if (tanks) top = std::min(top, TANK_LIMIT_KTS[std::min(band, 2)]);
    return altitude_m <= VERY_LOW_M || between_hills ? std::min(top, SPEED_OF_SOUND_KTS * 0.95) : top;
}

inline Throttle throttle(const Spec& s, double speed_kts, double altitude_m) {
    if (!s.fitted()) return Throttle::None;
    const Band& b = s.bands[band_index(altitude_m)];
    if (s.rotary() && speed_kts < b.cruise * 0.4) return Throttle::Hover;
    if (speed_kts > b.military + 0.5) return Throttle::Afterburner;
    if (speed_kts > (b.cruise + b.military) / 2.0) return Throttle::Military;
    if (speed_kts > b.cruise + 0.5) return Throttle::High;
    return speed_kts <= b.cruise * (LOITER_SPEED + 0.1) ? Throttle::Loiter : Throttle::Cruise;
}
inline const char* throttle_name(Throttle t) {
    constexpr const char* NAMES[]{"", "loiter", "cruise", "above cruise", "full military power", "afterburner", "hover, full power"};
    return static_cast<size_t>(t) < 7 ? NAMES[static_cast<size_t>(t)] : "";
}

// GR-093: cruise miles burned each hour with the throttle fully open.
inline double full_power_nm_h(const Spec& s, bool afterburner, double speed_kts, double altitude_m) {
    return full_power_kg_h(s.performance, afterburner, speed_kts, altitude_m) / s.kg_per_nm;
}

// Cruise miles burned each hour. Without performance data exact at the rulebook's throttle settings.
inline double burn_per_hour(const Spec& s, double speed_kts, double altitude_m) {
    if (!s.fitted()) return 0.0;
    const Band& b = s.bands[band_index(altitude_m)];
    const double military = s.engine == Engine::Jet ? JET_MILITARY_FACTOR : PROPELLER_MILITARY_FACTOR;
    const double slow = LOITER_SPEED * b.cruise;
    const auto between = [](double v, double v0, double v1, double y0, double y1) {
        return v1 <= v0 ? y1 : y0 + (y1 - y0) * std::clamp((v - v0) / (v1 - v0), 0.0, 1.0);
    };
    if (s.performance.fitted() && speed_kts > b.cruise) { // GR-093: from cruise up to what the engines burn at full power.
        const double cruising = b.cruise * (altitude_m <= LOW_M ? JET_LOW_FACTOR : 1.0);
        const double full = std::max(cruising, full_power_nm_h(s, false, b.military, altitude_m));
        if (speed_kts <= b.military || b.afterburner <= 0.0) return between(speed_kts, b.cruise, b.military, cruising, full);
        return between(speed_kts, b.military, b.afterburner, full, std::max(full, full_power_nm_h(s, true, b.afterburner, altitude_m)));
    }
    double burn;
    // Hovering: by the rulebook full power, with data what the rotor needs (GR-100).
    const auto hover = [&] {
        const auto& p = s.performance;
        if (!p.fitted()) return military * b.military;
        return full_power_nm_h(s, false, 0.0, altitude_m) * std::clamp(rotor_power_needed_w(p, 1.0, p.usual_kg(), 0.0, altitude_m) / rotor_power_available_w(p, altitude_m), 0.0, 1.0);
    };
    if (speed_kts <= slow) burn = s.rotary() ? between(speed_kts, 0.0, slow, hover(), LOITER_FACTOR * b.cruise) : LOITER_FACTOR * b.cruise;
    else if (speed_kts <= b.cruise) burn = between(speed_kts, slow, b.cruise, LOITER_FACTOR * b.cruise, b.cruise);
    else if (speed_kts <= b.military || b.afterburner <= 0.0) burn = between(speed_kts, b.cruise, b.military, b.cruise, military * b.military);
    else burn = between(speed_kts, b.military, b.afterburner, military * b.military, AFTERBURNER_FACTOR * b.afterburner);
    return burn * (s.engine == Engine::Jet && altitude_m <= LOW_M ? JET_LOW_FACTOR : 1.0);
}

// A level turn at the load factor the rating stands for, never faster than 4.4 allows.
inline double turn_rate_deg_per_sec(double load_factor, double speed_kts) {
    const double v = units::knots_to_mps(std::max(speed_kts, 1.0));
    return std::min(MAX_TURN_DEG_PER_SEC, GRAVITY * std::sqrt(std::max(0.0, load_factor * load_factor - 1.0)) / v * 180.0 / 3.14159265358979323846);
}
// With its own load factor, not held to the rulebook's rate (GR-093).
inline double free_turn_deg_per_sec(double g, double speed_kts) {
    return GRAVITY * std::sqrt(std::max(0.0, g * g - 1.0)) / units::knots_to_mps(std::max(speed_kts, 1.0)) * 180.0 / 3.14159265358979323846;
}
// A helicopter that hardly moves could spin on the spot.
inline double turn_deg_per_sec(const Performance& p, double g, double speed_kts) {
    const double rate = free_turn_deg_per_sec(g, speed_kts);
    return p.drive == Drive::Rotor ? std::min(rate, p.physics.rotor_turn_deg_per_sec) : rate;
}
inline double load_factor(const Spec& s) { return 1.0 + 0.6 * s.maneuver; } // PROVISIONAL.
inline double turn_radius_nm(double rate_deg_per_sec, double speed_kts) {
    return rate_deg_per_sec <= 0.0 ? 0.0 : speed_kts / 3600.0 / (rate_deg_per_sec * 3.14159265358979323846 / 180.0);
}
inline double turn_towards(double heading_deg, double course_deg, double most_deg) {
    const double turn = std::remainder(course_deg - heading_deg, 360.0);
    return std::abs(turn) <= most_deg ? course_deg : std::fmod(heading_deg + std::copysign(most_deg, turn) + 360.0, 360.0);
}
// PROVISIONAL, knots each second.
// GR-017 (Harpoon V 9.7.1): homing torpedoes are dropped at no more than half the speed at full military power, down low.
inline constexpr double TORPEDO_DROP_SHARE = 0.5;
inline double torpedo_drop_kts(const Spec& s) {
    return s.fitted() ? std::max(TORPEDO_DROP_SHARE * s.bands[0].military, s.minimum_kts * 1.05) : std::numeric_limits<double>::infinity();
}

inline double acceleration_kts(const Spec& s) { return s.engine == Engine::Jet ? 6.0 : s.engine == Engine::Propeller ? 2.0 : 3.0; }

// An aircraft's own state.
struct State {
    Spec spec;
    double fuel_nm = 0.0;
    int tanks = 0;             // Drop tanks still carried.
    uint32_t home_id = 0;      // Where it was assigned; it may land elsewhere.
    uint32_t returning_to = 0; // On its way back, or zero.
    bool override_bingo = false; // Told to go on after the return began.
    Fuel told = Fuel::Enough;
    double to_home_nm = -1.0;  // To the base it would return to; negative without one.
    uint32_t nearest_base = 0;
    double next_check_sec = 0.0, next_approach_sec = 0.0;
    uint32_t refuel_from = 0;     // GR-055: a ship, or zero.
    double refuel_since_sec = -1.0, refuel_began_nm = 0.0; // Since it is alongside.
    double refuel_hookup_sec = 0.0, refuel_fill_sec = 0.0;  // The time to connect, then to fill up.
    uint8_t gear = 0;             // GR-056: what a tanker has fitted for this flight.
    bool fitted() const { return spec.fitted(); }
    double mass_kg() const { return spec.performance.empty_kg + spec.performance.load_kg + fuel_nm * spec.kg_per_nm; } // GR-093.
    double capacity_nm() const { return spec.range_nm + tanks * spec.tank_nm; }
    double reserve_nm() const { return RESERVE * spec.range_nm; }
    double hours_left(double speed_kts, double altitude_m) const {
        const double burn = burn_per_hour(spec, speed_kts, altitude_m);
        return burn > 0.0 ? fuel_nm / burn : 0.0;
    }
};

// Fuel aboard while the hose is connected: evenly up to full.
inline double refuelled_nm(const State& f, double now_sec) {
    return f.refuel_began_nm + (f.capacity_nm() - f.refuel_began_nm) * std::clamp((now_sec - f.refuel_since_sec - f.refuel_hookup_sec) / f.refuel_fill_sec, 0.0, 1.0);
}

// GR-056, Harpoon V 4.8.2: seconds to connect and to fill up.
inline std::pair<double, double> tanker_times(Size size, uint8_t gear) {
    if (size == Size::Large) return {360.0, gear == BOOM ? 1080.0 : 1440.0};
    return {180.0, gear == BOOM ? 180.0 : 360.0};
}

// The trip home at cruise speed. A jet down low climbs for it, so the low part is short.
inline double bingo_nm(const State& f) { return f.to_home_nm + f.reserve_nm(); }
inline Fuel judge(const State& f) {
    if (f.to_home_nm < 0.0) return Fuel::Enough;
    if (f.fuel_nm < f.to_home_nm) return Fuel::Unreachable;
    if (f.fuel_nm <= bingo_nm(f)) return Fuel::Bingo;
    return f.fuel_nm <= bingo_nm(f) + JOKER_MARGIN * f.spec.range_nm ? Fuel::Joker : Fuel::Enough;
}

// GR-056: what a tanker can hand over and still get home with its reserve, in its own cruise miles.
inline double to_give_nm(const State& f) {
    return f.gear ? std::max(0.0, f.fuel_nm - (f.to_home_nm < 0.0 ? 2.0 * f.reserve_nm() : bingo_nm(f))) : 0.0;
}

} // namespace game_flight

#pragma once
#include "player_folder.hpp"
#include "units.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

// GR-093: how hard an aircraft can turn, what that costs it, and what its engines burn, from the
// wing, thrust, weight and fuel use in its record. What all aircraft share is in config/flight.json.
namespace game_flight {

struct Physics {
    double ordinary_g = 0.0;
    double installed = 0.0, altitude_exponent = 0.0, gain_per_mach = 0.0;
    double parasite = 0.0, span_efficiency = 0.0, transonic_from = 0.0, transonic_to = 0.0, transonic_factor = 0.0;
    double lift_full_to = 0.0, lift_least_from = 0.0, lift_least = 0.0;
};

struct Performance {
    Physics physics;
    double wing_m2 = 0.0, span_m = 0.0, most_g = 0.0;
    double stall_kts = 0.0;                         // Level, at sea level, with half the fuel.
    double empty_kg = 0.0, load_kg = 0.0, fuel_kg = 0.0;
    double military_n = 0.0, afterburner_n = 0.0;   // All engines, standing at sea level.
    double military_kg_h = 0.0, afterburner_kg_h = 0.0; // What they burn then.
    bool fitted() const { return wing_m2 > 0.0; }
};

inline constexpr double EARTH_GRAVITY = 9.80665, KG_PER_G = 0.001, SECONDS_PER_HOUR = 3600.0;

// The standard atmosphere.
inline double air_density_ratio(double altitude_m) {
    const double h = std::max(0.0, altitude_m);
    return h <= 11000.0 ? std::pow(1.0 - 2.25577e-5 * h, 4.2559) : 0.29708 * std::exp(-(h - 11000.0) / 6341.6);
}
inline double mach(double speed_kts, double altitude_m) {
    return units::knots_to_mps(speed_kts) / std::sqrt(1.4 * 287.05 * (288.15 - 0.0065 * std::clamp(altitude_m, 0.0, 11000.0)));
}
inline double between(double v, double v0, double v1, double y0, double y1) { return y0 + (y1 - y0) * std::clamp((v - v0) / (v1 - v0), 0.0, 1.0); }

// Of the engines' figures at sea level: thrust and fuel alike.
inline double engine_share(const Performance& p, double speed_kts, double altitude_m) {
    return std::pow(air_density_ratio(altitude_m), p.physics.altitude_exponent) * (1.0 + p.physics.gain_per_mach * mach(speed_kts, altitude_m));
}
inline double thrust_n(const Performance& p, bool afterburner, double speed_kts, double altitude_m) {
    return (afterburner && p.afterburner_n > 0.0 ? p.afterburner_n : p.military_n) * p.physics.installed * engine_share(p, speed_kts, altitude_m);
}
inline double full_power_kg_h(const Performance& p, bool afterburner, double speed_kts, double altitude_m) {
    return (afterburner && p.afterburner_kg_h > 0.0 ? p.afterburner_kg_h : p.military_kg_h) * engine_share(p, speed_kts, altitude_m);
}
inline double pressure_on_wing_n(const Performance& p, double speed_kts, double altitude_m) {
    const double v = units::knots_to_mps(std::max(speed_kts, 1.0));
    return 0.5 * 1.225 * air_density_ratio(altitude_m) * v * v * p.wing_m2;
}
inline double drag_n(const Performance& p, double g, double mass_kg, double speed_kts, double altitude_m) {
    const auto& a = p.physics;
    const double push = pressure_on_wing_n(p, speed_kts, altitude_m), lift = g * mass_kg * EARTH_GRAVITY / push;
    const double parasite = a.parasite * between(mach(speed_kts, altitude_m), a.transonic_from, a.transonic_to, 1.0, a.transonic_factor);
    return push * (parasite + lift * lift * p.wing_m2 / (3.14159265358979323846 * a.span_efficiency * p.span_m * p.span_m));
}
// The hardest turn: by the wing when slow or high, by the airframe when fast.
inline double hardest_g(const Performance& p, double mass_kg, double speed_kts, double altitude_m) {
    const auto& a = p.physics;
    const double usual_kg = p.empty_kg + p.load_kg + p.fuel_kg / 2.0;
    const double lift = air_density_ratio(altitude_m) * std::pow(speed_kts / p.stall_kts, 2) * usual_kg / mass_kg *
        between(mach(speed_kts, altitude_m), a.lift_full_to, a.lift_least_from, 1.0, a.lift_least);
    return std::clamp(lift, 1.02, p.most_g);
}
// The hardest turn that costs no speed: there drag equals thrust.
inline double sustained_g(const Performance& p, bool afterburner, double mass_kg, double speed_kts, double altitude_m) {
    const double straight = drag_n(p, 0.0, mass_kg, speed_kts, altitude_m), each = drag_n(p, 1.0, mass_kg, speed_kts, altitude_m) - straight;
    const double left = (thrust_n(p, afterburner, speed_kts, altitude_m) - straight) / each;
    return std::clamp(std::sqrt(std::max(left, 0.0)), 1.02, hardest_g(p, mass_kg, speed_kts, altitude_m));
}
// About where the sustained turn is best: the wing gives this share of the g limit.
inline constexpr double LONG_TURN_SHARE = 0.5;
inline double long_turn_kts(const Performance& p, double mass_kg, double altitude_m) {
    const double usual_kg = p.empty_kg + p.load_kg + p.fuel_kg / 2.0;
    return p.stall_kts * std::sqrt(LONG_TURN_SHARE * p.most_g / air_density_ratio(altitude_m) * mass_kg / usual_kg);
}
// Knots each second; negative slows it down.
inline double speed_change_kts(const Performance& p, bool afterburner, double g, double mass_kg, double speed_kts, double altitude_m) {
    return (thrust_n(p, afterburner, speed_kts, altitude_m) - drag_n(p, g, mass_kg, speed_kts, altitude_m)) / mass_kg / units::knots_to_mps(1.0);
}

inline Physics read_physics(const nlohmann::json& j) {
    const auto number = [](const nlohmann::json& from, const char* key, double least, double most) {
        const double v = from.at(key).get<double>();
        if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(key) + " is out of range");
        return v;
    };
    Physics p;
    const auto &thrust = j.at("thrust"), &drag = j.at("drag"), &lift = j.at("lift");
    p.ordinary_g = number(j, "ordinary_turn_g", 1.05, 9.0);
    p.installed = number(thrust, "installed", 0.1, 1.5);
    p.altitude_exponent = number(thrust, "altitude_exponent", 0.0, 2.0);
    p.gain_per_mach = number(thrust, "gain_per_mach", 0.0, 2.0);
    p.parasite = number(drag, "parasite", 0.001, 0.2);
    p.span_efficiency = number(drag, "span_efficiency", 0.05, 1.0);
    p.transonic_from = number(drag, "transonic_from_mach", 0.3, 1.5);
    p.transonic_to = number(drag, "transonic_to_mach", 0.3, 2.0);
    p.transonic_factor = number(drag, "transonic_factor", 1.0, 10.0);
    p.lift_full_to = number(lift, "full_to_mach", 0.1, 1.5);
    p.lift_least_from = number(lift, "least_from_mach", 0.1, 2.0);
    p.lift_least = number(lift, "least_share", 0.1, 1.0);
    if (p.transonic_to <= p.transonic_from || p.lift_least_from <= p.lift_full_to) throw std::runtime_error("the second Mach number must be the higher one");
    return p;
}

inline Physics load_physics(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "flight.json");
    const auto own = player_folder::of(root) / "flight.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read_physics(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read_physics(supplied);
}

// Of an aircraft record: flight.performance and characteristics.
inline Performance read_performance(const nlohmann::json& from, const nlohmann::json& body, double minimum_kts, const Physics& physics) {
    const auto number = [](const nlohmann::json& in, const char* key) {
        const double v = in.at(key).get<double>();
        if (!std::isfinite(v) || v <= 0.0) throw std::runtime_error(std::string("invalid flight performance: ") + key);
        return v;
    };
    Performance p;
    p.physics = physics;
    p.wing_m2 = number(from, "wing_area_m2"); p.most_g = number(from, "max_load_factor_g"); p.load_kg = number(from, "load_kg");
    p.stall_kts = from.contains("stall_speed_kts") ? number(from, "stall_speed_kts") : minimum_kts;
    p.span_m = number(body, "wingspan_m"); p.empty_kg = number(body, "empty_weight_kg"); p.fuel_kg = number(body, "fuel_kg");
    const double engines = number(body, "engine_count");
    const auto &thrust = from.at("thrust_each_kn"), &burns = from.at("fuel_g_per_kn_s");
    p.military_n = number(thrust, "military") * 1000.0 * engines;
    p.military_kg_h = p.military_n / 1000.0 * number(burns, "military") * KG_PER_G * SECONDS_PER_HOUR;
    if (thrust.contains("afterburner")) {
        p.afterburner_n = number(thrust, "afterburner") * 1000.0 * engines;
        p.afterburner_kg_h = p.afterburner_n / 1000.0 * number(burns, "afterburner") * KG_PER_G * SECONDS_PER_HOUR;
        if (p.afterburner_n <= p.military_n) throw std::runtime_error("afterburner thrust must be above military thrust");
    }
    if (p.most_g <= 1.05) throw std::runtime_error("max_load_factor_g must be above 1.05");
    return p;
}

} // namespace game_flight

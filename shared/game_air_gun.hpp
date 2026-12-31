#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

// GR-096: a fighter's gun. What belongs to the gun is in the aircraft record, how pilots
// shoot with it in config/dogfight.json. Where the shells go is worked out, not looked up.
namespace game_air_gun {

inline constexpr double PI = 3.14159265358979323846, EARTH_GRAVITY = 9.80665;

struct Gun {
    std::string name;
    int rounds = 0;
    double per_minute = 0.0, muzzle_mps = 0.0, shell_kg = 0.0;
    bool fitted() const { return rounds > 0; }
};

// GR-107: a gun that somebody else than the pilot aims.
enum class Aimed { Hand, Power, Radar };
struct Mount {
    Gun gun;
    Aimed aimed = Aimed::Hand;
    double faces_deg = 0.0, arc_deg = 0.0; // Middle of its arc from the nose, and how far it turns to each side.
    int rounds = 0;
    uint32_t target = 0;
    double aims_since_sec = -1.0, fires_again_sec = 0.0;
};

struct Skill {
    double burst_sec = 0.0, pause_sec = 0.0;
    double nearest_m = 0.0, farthest_m = 0.0;
    double aim_within_deg = 0.0, steady_sec = 0.0; // The nose must be this close to the lead, for this long.
    double scatter_mrad = 0.0;                     // Of gun and pilot together, at a target that flies straight.
    double turn_surprise = 0.0;                    // The share of the target's turn that he does not foresee.
    double hundred_gram_dp = 0.0, weight_power = 0.0; // Damage of one shell.
};

inline double metres_across(double angle_mrad, double range_m) { return angle_mrad / 1000.0 * range_m; }

struct Gunner { double farthest_m = 0.0, scatter_mrad = 0.0; };
struct Gunners {
    double burst_sec = 0.0, pause_sec = 0.0, steady_sec = 0.0;
    double attacks_within_deg = 0.0; // Whose nose is this close to him is attacking.
    Gunner hand, power, radar;
    const Gunner& of(Aimed how) const { return how == Aimed::Hand ? hand : how == Aimed::Power ? power : radar; }
};

// The share of the shells that hit: scattered evenly to all sides around the aim, at a target of this size.
inline double share_of_hits(const Skill& s, double range_m, double flight_sec, double target_g, double area_m2) {
    const double jink = 0.5 * target_g * EARTH_GRAVITY * flight_sec * flight_sec * s.turn_surprise;
    const double spread = std::hypot(metres_across(s.scatter_mrad, range_m), jink);
    return 1.0 - std::exp(-area_m2 / (2.0 * PI * spread * spread));
}
// What it shows, from length, span and height: least from ahead and behind, more from the side, most when it banks into a turn.
inline double area_m2(double length_m, double span_m, double height_m, double off_tail_deg, double g) {
    const double end = 0.1 * span_m * height_m, side = 0.35 * length_m * height_m, top = 0.25 * length_m * span_m;
    const double across = std::abs(std::sin(off_tail_deg * PI / 180.0));
    const double bank = g > 1.0 ? std::sqrt(1.0 - 1.0 / (g * g)) : 0.0; // A level turn of so many g needs this bank.
    return end + across * ((1.0 - bank) * side + bank * top);
}
inline double shell_dp(const Skill& s, double shell_kg) { return s.hundred_gram_dp * std::pow(shell_kg / 0.1, s.weight_power); }

// How many of them hit, from one throw between 0 and 1.
inline int hits(double expected, double roll) {
    double p = std::exp(-expected), sum = p;
    int n = 0;
    while (roll >= sum && n < 1000) { ++n; p *= expected / n; sum += p; }
    return n;
}

inline Gun read_gun(const nlohmann::json& j) {
    Gun g;
    g.name = j.at("name").get<std::string>();
    g.rounds = j.at("rounds").get<int>();
    g.per_minute = j.at("rounds_per_minute").get<double>();
    g.muzzle_mps = j.at("muzzle_velocity_mps").get<double>();
    g.shell_kg = j.at("shell_g").get<double>() / 1000.0;
    if (g.rounds <= 0 || !(g.per_minute > 0.0) || !(g.muzzle_mps > 0.0) || !(g.shell_kg > 0.0)) throw std::runtime_error("invalid gun");
    return g;
}

inline Mount read_mount(const nlohmann::json& j) {
    Mount m;
    m.gun = read_gun(j);
    m.rounds = m.gun.rounds;
    const auto how = j.at("aimed").get<std::string>();
    m.aimed = how == "power" ? Aimed::Power : how == "radar" ? Aimed::Radar : Aimed::Hand;
    m.faces_deg = j.at("faces_deg").get<double>(); m.arc_deg = j.at("arc_deg").get<double>();
    return m;
}

} // namespace game_air_gun

#pragma once
// GR-117: bases as targets: their parts, how likely each is hit, runways that are cut and filled again. Values from
// config/strikes.json, with what player/strikes.json changes.
#include "player_folder.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

namespace strikes {

inline constexpr std::array<const char*, static_cast<size_t>(BasePart::Count)> PART_NAMES{"the base", "a runway", "the aircraft shelters", "the buildings", "the air defences", "the radar"};

enum class Bombsight : uint8_t { Ballistic, Computing, Advanced };
inline Bombsight bombsight_named(const std::string& name) {
    if (name == "ballistic") return Bombsight::Ballistic;
    if (name == "computing") return Bombsight::Computing;
    if (name == "advanced") return Bombsight::Advanced;
    throw std::runtime_error("unknown bombsight \"" + name + "\"");
}
enum class BombKind : uint8_t { None, Free, Laser, Satellite, Retarded, Cluster, Rocket, Gun };
// GR-122: only a heavy bomb that comes down hard makes a hole in a runway.
inline bool cuts_runways(BombKind kind) { return kind == BombKind::Free || kind == BombKind::Laser || kind == BombKind::Satellite; }
inline bool aimed_by_pilot(BombKind kind) { return kind != BombKind::Laser && kind != BombKind::Satellite; }
inline BombKind bomb_named(const std::string& name) {
    if (name.empty()) return BombKind::None;
    if (name == "free") return BombKind::Free;
    if (name == "laser") return BombKind::Laser;
    if (name == "satellite") return BombKind::Satellite;
    if (name == "retarded") return BombKind::Retarded;
    if (name == "cluster") return BombKind::Cluster;
    if (name == "rocket") return BombKind::Rocket;
    throw std::runtime_error("unknown kind of bomb \"" + name + "\"");
}
inline double fall_sec(double height_m) { return std::sqrt(2.0 * std::max(height_m, 0.0) / 9.81); }
// How far before the target it is let go. A guided bomb glides farther than it is thrown.
inline double drop_distance_m(BombKind kind, double height_m, double speed_mps) {
    return (kind == BombKind::Satellite ? 2.0 : kind == BombKind::Laser ? 1.3 : 1.0) * speed_mps * fall_sec(height_m);
}
// Chance that a bomb with this CEP comes down on a ship of this size.
inline double on_deck(double length_m, double beam_m, double cep_m) {
    const double k = 0.5 / (std::max(cep_m, 0.1) / 1.1774 * std::sqrt(2.0));
    return std::erf(length_m * k) * std::erf(beam_m * k);
}

struct Bombs { std::array<double, 3> mils{}; double least_cep_m = 8.0, under_fire = 1.4, lowest_m = 100.0, dodge = 0.15, within_deg = 20.0; };

// GR-122. Zero highest_m: from any height. Zero reach_m: thrown by the speed of the aircraft.
struct Low { double lowest_m = 0.0, highest_m = 0.0, attack_m = 0.0, reach_m = 0.0, speed_mps = 0.0; };

struct Settings {
    Bombs bombs;
    Low retarded, cluster, rockets, strafing;
    double braked = 0.5, covers_m = 40.0, burst_sec = 2.0, strafing_dp = 2.0;
    Low flown(BombKind kind) const {
        return kind == BombKind::Retarded ? retarded : kind == BombKind::Cluster ? cluster : kind == BombKind::Rocket ? rockets : kind == BombKind::Gun ? strafing : Low{bombs.lowest_m, 0.0, 0.0, 0.0, 0.0};
    }
    double drop_m(BombKind kind, double height_m, double speed_mps) const {
        const Low how = flown(kind);
        if (how.reach_m > 0.0) return how.reach_m;
        return (kind == BombKind::Retarded ? braked : 1.0) * drop_distance_m(kind, height_m, speed_mps);
    }
    double best = 0.85, default_cep_m = 15.0, repair_sec = 10800.0, runway_damage = 0.25, runway_shell_mm = 120.0;
    std::array<double, static_cast<size_t>(BasePart::Count)> size_m{};  // By BasePart.
    std::array<double, static_cast<size_t>(BasePart::Count)> shells{};  // Shares, 0 to 1.
    // Half of the weapons fall within the CEP.
    double chance(BasePart part, double cep_m, double covers = 0.0) const {
        const double cep = cep_m > 0.0 ? cep_m : default_cep_m, r = (size_m[static_cast<size_t>(part)] + covers) / cep;
        return best * (1.0 - std::exp2(-r * r));
    }
    // What a salvo that is on target comes down on. roll: 0 to 1. Automatic: empty ground.
    BasePart shelled(double roll) const {
        for (const BasePart part : {BasePart::Runway, BasePart::Shelters, BasePart::Buildings, BasePart::Defences, BasePart::Radar})
            if ((roll -= shells[static_cast<size_t>(part)]) < 0.0) return part;
        return BasePart::Automatic;
    }
};

// n cuts anywhere leave this much of a runway in one piece, on average.
inline double longest_piece(int cuts) {
    double sum = 0.0;
    for (int i = 1; i <= cuts + 1; ++i) sum += 1.0 / i;
    return sum / (cuts + 1);
}

struct Runway { double length_m = 0.0; int cuts = 0; double usable_m() const { return length_m * longest_piece(cuts); } };
struct Field {
    std::vector<Runway> runways;
    double repaired_sec = -1.0; // When the next cut is filled; negative: nobody works.
    double longest_m() const { double most = 0.0; for (const auto& r : runways) most = std::max(most, r.usable_m()); return most; }
    int cuts() const { int all = 0; for (const auto& r : runways) all += r.cuts; return all; }
    // The one that is of most use.
    void cut(double now, double repair_sec) {
        const auto r = std::max_element(runways.begin(), runways.end(), [](const Runway& a, const Runway& b) { return a.usable_m() < b.usable_m(); });
        if (r == runways.end()) return;
        ++r->cuts;
        if (repaired_sec < 0.0) repaired_sec = now + repair_sec;
    }
    // One cut after the other, first where it helps most. True when one was filled.
    bool repair(double now, double repair_sec) {
        if (repaired_sec < 0.0 || now < repaired_sec) return false;
        Runway* best = nullptr;
        double gain = 0.0;
        for (auto& r : runways) if (r.cuts > 0) if (const double after = r.length_m * longest_piece(r.cuts - 1); after > gain) { gain = after; best = &r; }
        if (best) --best->cuts;
        repaired_sec = cuts() ? now + repair_sec : -1.0;
        return best != nullptr;
    }
};

inline Settings read(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& from, const char* name, double least, double most) {
        const auto value = from.value(name, nlohmann::json());
        if (!value.is_number() || !(value.get<double>() >= least && value.get<double>() <= most)) throw std::runtime_error(std::string("\"") + name + "\" is not a number in its range");
        return value.get<double>();
    };
    Settings s;
    s.best = number(file, "best_hit_percent", 0, 100) / 100.0;
    s.default_cep_m = number(file, "default_cep_m", 0.1, 10000);
    s.repair_sec = number(file, "cut_repair_hours", 0.01, 1000) * 3600.0;
    s.runway_damage = number(file, "runway_damage_percent", 0, 100) / 100.0; // A hole costs the base less than a building.
    s.runway_shell_mm = number(file, "smallest_shell_for_runway_mm", 0, 1000);
    const auto& bombs = file.at("bombs");
    const auto& sights = bombs.at("cep_m_per_km");
    s.bombs.mils = {number(sights, "ballistic", 0, 1000), number(sights, "computing", 0, 1000), number(sights, "advanced", 0, 1000)};
    s.bombs.least_cep_m = number(bombs, "least_cep_m", 0.1, 1000);
    s.bombs.under_fire = number(bombs, "under_fire_factor", 1, 10);
    s.bombs.lowest_m = number(bombs, "lowest_drop_m", 0, 10000);
    s.bombs.dodge = number(bombs, "ship_dodges_share", 0, 1);
    s.bombs.within_deg = number(bombs, "drop_within_deg", 1, 90);
    const auto& low = file.at("low_attacks");
    const auto low_of = [&](const char* name, bool dives) {
        const auto& from = low.at(name);
        Low way{number(from, "lowest_m", 0, 5000)};
        if (dives) { way.highest_m = number(from, "highest_m", 50, 10000); way.attack_m = number(from, "attack_m", 30, 10000); way.reach_m = number(from, "reach_m", 100, 10000); }
        return way;
    };
    s.retarded = low_of("retarded", false); s.braked = number(low.at("retarded"), "thrown_share", 0.05, 1);
    s.cluster = low_of("cluster", false); s.covers_m = number(low.at("cluster"), "covers_m", 0, 1000);
    s.rockets = low_of("rockets", true); s.rockets.speed_mps = number(low.at("rockets"), "speed_mps", 50, 3000);
    s.strafing = low_of("strafing", true); s.burst_sec = number(low.at("strafing"), "burst_sec", 0.1, 30); s.strafing_dp = number(low.at("strafing"), "base_damage", 0, 100);
    if (s.rockets.attack_m > s.rockets.highest_m || s.strafing.attack_m > s.strafing.highest_m) throw std::runtime_error("attack_m must not be above highest_m");
    const auto& size = file.at("size_m");
    const auto& shells = file.at("shells");
    for (const auto& [name, part] : {std::pair{"runway", BasePart::Runway}, std::pair{"shelters", BasePart::Shelters}, std::pair{"buildings", BasePart::Buildings}, std::pair{"defences", BasePart::Defences}, std::pair{"radar", BasePart::Radar}}) {
        s.size_m[static_cast<size_t>(part)] = number(size, name, 1, 1000);
        s.shells[static_cast<size_t>(part)] = number(shells, name, 0, 100) / 100.0;
    }
    return s;
}

// A player's file that cannot be used is left out, and problem says why.
inline Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "strikes.json");
    const auto own = player_folder::of(root) / "strikes.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace strikes

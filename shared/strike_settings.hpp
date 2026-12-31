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

struct Settings {
    double best = 0.85, default_cep_m = 15.0, repair_sec = 10800.0, runway_shell_mm = 120.0;
    std::array<double, static_cast<size_t>(BasePart::Count)> size_m{};  // By BasePart.
    std::array<double, static_cast<size_t>(BasePart::Count)> shells{};  // Shares, 0 to 1.
    // Half of the weapons fall within the CEP.
    double chance(BasePart part, double cep_m) const {
        const double cep = cep_m > 0.0 ? cep_m : default_cep_m, r = size_m[static_cast<size_t>(part)] / cep;
        return best * (1.0 - std::exp2(-r * r));
    }
    // What a salvo that is on target comes down on. roll: 0 to 1. Automatic: empty ground.
    BasePart shelled(double roll) const {
        for (const BasePart part : {BasePart::Runway, BasePart::Shelters, BasePart::Buildings, BasePart::Defences})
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
    s.runway_shell_mm = number(file, "smallest_shell_for_runway_mm", 0, 1000);
    const auto& size = file.at("size_m");
    const auto& shells = file.at("shells");
    for (const auto& [name, part] : {std::pair{"runway", BasePart::Runway}, std::pair{"shelters", BasePart::Shelters}, std::pair{"buildings", BasePart::Buildings}, std::pair{"defences", BasePart::Defences}, std::pair{"radar", BasePart::Radar}}) {
        s.size_m[static_cast<size_t>(part)] = number(size, name, 1, 1000);
        if (part != BasePart::Radar) s.shells[static_cast<size_t>(part)] = number(shells, name, 0, 100) / 100.0;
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

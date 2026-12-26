#pragma once

#include "game_sensor_detection.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>

// GR-042: getting underway from harbour (Harpoon V 3.6).
namespace game_underway {

enum class Readiness : uint8_t { Ready = 0, ColdIron = 1, InportSteaming = 2 };

inline constexpr double TACTICAL_TURN_SEC = 180.0;
inline constexpr double INPORT_SPEED = 0.25; // Of the top speed, on one boiler.

inline Readiness readiness_from_string(const std::string& text) {
    if (text == "ready") return Readiness::Ready;
    if (text == "cold_iron") return Readiness::ColdIron;
    if (text == "inport_steaming") return Readiness::InportSteaming;
    throw std::runtime_error("invalid engine_readiness: " + text);
}

inline bool nuclear(AcousticPropulsionType type) { return type == AcousticPropulsionType::Nuclear; }
inline bool raises_steam(AcousticPropulsionType type) { return type == AcousticPropulsionType::SteamTurbine || nuclear(type); }

// size: 0 for class A to 5 for F and G. die(sides) throws one die.
template<class Die>
double time_sec(AcousticPropulsionType plant, Readiness from, int size, const Die& die) {
    double seconds = 0.0;
    if (raises_steam(plant)) {
        const int throws = die(6) + die(6);
        seconds = throws * 600.0 / (size <= 1 ? 1.0 : size <= 3 ? 2.0 : 3.0) * (nuclear(plant) ? 2.0 : 1.0);
    } else seconds = die(10) * TACTICAL_TURN_SEC / (size <= 1 ? 2.0 : size <= 3 ? 3.0 : 4.0);
    return from == Readiness::Ready ? 0.0 : from == Readiness::InportSteaming ? seconds / 2.0 : seconds;
}

} // namespace game_underway

#pragma once

#include "game_flight.hpp"
#include <algorithm>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <string>

// GR-050: aircraft aboard ships and at bases. Times are those of Harpoon V 4.6.7,
// in minutes, by aircraft size from very small to large; helicopters need half
// the alert time.
namespace game_air_operations {

enum class Status : uint8_t { Parked, Turnaround, Arming, Alerting, Ready, Launching };
enum class Load : uint8_t { None, AirToAir, Unguided, Guided, AntiSubmarine };

inline constexpr double MINUTE = 60.0;
inline constexpr double READY_AFTER_ALERT_MIN = 5.0, READY_FOR_MIN = 60.0;
inline constexpr double SPOT_SEC = 180.0;      // One helicopter for each spot in three minutes.
inline constexpr double RUNWAY_SEC = 60.0;     // PROVISIONAL: aircraft follow each other on a runway.
inline constexpr int SAFE_SEA_STATE = 3;
inline constexpr double STEP_RISK = 0.20;      // Chance of a crash for each sea state above the safe one.
inline constexpr double ROLLING_KTS = 0.25;    // Helicopters leave and land at a quarter of full speed.

inline double fuel_min(game_flight::Size size) { constexpr double T[]{10, 20, 30, 90}; return T[static_cast<size_t>(size)]; }
inline double arm_min(Load load, game_flight::Size size) {
    constexpr double T[][4]{{0, 0, 0, 0}, {20, 30, 40, 40}, {20, 30, 40, 180}, {30, 50, 60, 240}, {20, 20, 40, 60}};
    return T[static_cast<size_t>(load)][static_cast<size_t>(size)];
}
inline double alert_min(game_flight::Size size, bool helicopter) {
    constexpr double T[]{20, 40, 40, 120};
    return T[static_cast<size_t>(size)] * (helicopter ? 0.5 : 1.0);
}
inline const char* status_name(Status s) {
    constexpr const char* NAMES[]{"parked", "refuelling", "arming", "alerted", "Ready 5", "launching"};
    return static_cast<size_t>(s) < 6 ? NAMES[static_cast<size_t>(s)] : "";
}

// What a ship or base has for aircraft.
struct Host {
    int capacity = 0;     // Hangar and parking.
    int spots = 0;        // For helicopters to leave and land.
    double runway_m = 0.0;
    int steadiness = 0;   // Stabilizers and size, in sea states (4.6.4).
    bool haul_down = false; // Helps landing helicopters.
    double next_free_sec = 0.0; // Deck or runway.
    int keep_ready = 0;         // Aircraft it keeps at Ready 5 by itself.
    bool fitted() const { return capacity > 0; }
    bool takes(const game_flight::Spec& aircraft) const {
        return fitted() && (aircraft.vertical() ? spots > 0 : runway_m >= aircraft.runway_m);
    }
    double interval_sec(const game_flight::Spec& aircraft) const {
        return aircraft.vertical() ? SPOT_SEC / std::max(1, spots) : RUNWAY_SEC;
    }
};

// Ship records list facilities by name; those without a list have room for the aircraft they carry.
inline Host read_ship(const nlohmann::json& ship) {
    Host host;
    const auto body = ship.value("characteristics", nlohmann::json::object());
    for (const auto& place : body.value("aircraft_facilities", nlohmann::json::array())) {
        const std::string name = place.value("name", std::string{});
        const int room = place.contains("capacity") && place.at("capacity").is_number_integer() ? place.at("capacity").get<int>() : 0;
        host.capacity += room;
        if (name.find("Pad") != std::string::npos) host.spots += std::max(1, room);
    }
    if (!host.capacity)
        for (const auto& group : ship.value("aircraft", nlohmann::json::array()))
            if (group.contains("quantity") && group.at("quantity").is_number_integer()) host.capacity += group.at("quantity").get<int>();
    if (host.capacity && !host.spots) host.spots = 1;
    if (const auto deck = body.find("flight_deck"); deck != body.end()) {
        host.steadiness = deck->value("stabilizers", 0);
        host.haul_down = deck->value("haul_down", false);
    }
    return host;
}

// 4.6.4. The sea does not matter ashore.
inline int safe_sea_state(const Host& host, char size, bool landing, const game_flight::Spec& aircraft, double ship_kts) {
    if (host.runway_m > 0.0) return 9;
    return SAFE_SEA_STATE + (size == 'A' ? 2 : size == 'B' ? 1 : 0) + (host.steadiness && ship_kts >= 8.0 ? host.steadiness : 0) +
        (aircraft.size >= game_flight::Size::Medium ? 1 : 0) + (landing && host.haul_down && aircraft.rotary() ? 1 : 0);
}
inline double crash_chance(int sea_state, int safe) { return std::clamp((sea_state - safe) * STEP_RISK, 0.0, 1.0); }

// The work on one aircraft aboard. Fuelling and arming go on side by side; the alert
// follows them, and an aircraft is held ready for an hour at most.
struct Work {
    Status status = Status::Parked;
    bool armed = false;
    bool prepare = false, launch = false, accept_risk = false;
    double fuel_done_sec = -1.0, arm_done_sec = -1.0, alert_done_sec = -1.0, ready_until_sec = -1.0;
    bool refused = false; // Told once why it does not leave.
    bool watch = false;   // Its base chose it for the Ready 5 watch, not the player.
    double stood_down_sec = -1.0e9;

    void begin(double now, Load load, const game_flight::Spec& aircraft) {
        prepare = true;
        if (!armed && arm_done_sec < 0.0) arm_done_sec = now + arm_min(load, aircraft.size) * MINUTE;
        advance(now, aircraft);
    }
    void stand_down() {
        prepare = launch = refused = watch = false;
        alert_done_sec = ready_until_sec = -1.0;
        if (!armed) arm_done_sec = -1.0;
        status = fuel_done_sec >= 0.0 ? Status::Turnaround : Status::Parked;
    }
    // True when the wait at ready ran out.
    bool advance(double now, const game_flight::Spec& aircraft) {
        if (fuel_done_sec >= 0.0 && now >= fuel_done_sec) fuel_done_sec = -1.0;
        if (arm_done_sec >= 0.0 && now >= arm_done_sec) { arm_done_sec = -1.0; armed = true; }
        if (fuel_done_sec >= 0.0 && fuel_done_sec >= arm_done_sec) { status = Status::Turnaround; return false; }
        if (arm_done_sec >= 0.0) { status = Status::Arming; return false; }
        if (!prepare) { status = Status::Parked; return false; }
        if (ready_until_sec < 0.0) {
            if (alert_done_sec < 0.0) alert_done_sec = now + (alert_min(aircraft.size, aircraft.rotary()) + READY_AFTER_ALERT_MIN) * MINUTE;
            if (now < alert_done_sec) { status = Status::Alerting; return false; }
            ready_until_sec = now + READY_FOR_MIN * MINUTE;
        }
        status = launch ? Status::Launching : Status::Ready;
        if (now < ready_until_sec || launch) return false;
        stand_down();
        return true;
    }
    // Until it is ready, or from ready until it must stand down.
    double minutes_left(double now, Load load, const game_flight::Spec& aircraft) const {
        if (status == Status::Ready) return std::max(0.0, ready_until_sec - now) / MINUTE;
        if (status == Status::Launching) return 0.0;
        double at = std::max({now, fuel_done_sec, arm_done_sec});
        if (alert_done_sec >= 0.0) return std::max(0.0, alert_done_sec - now) / MINUTE;
        if (!armed && arm_done_sec < 0.0) at = std::max(at, now + arm_min(load, aircraft.size) * MINUTE);
        return (at - now) / MINUTE + alert_min(aircraft.size, aircraft.rotary()) + READY_AFTER_ALERT_MIN;
    }
};

} // namespace game_air_operations

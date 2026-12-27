#pragma once

#include "game_flight.hpp"
#include <algorithm>
#include <iterator>
#include <utility>
#include <cmath>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>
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

// GR-057, Harpoon V 4.6.4.
inline constexpr double DECK_WIND_KTS = 30.0;     // Over the deck, for catapults and arresting gear.
inline constexpr double CATAPULT_SEC = 120.0;     // Each catapult.
inline constexpr double FLY_OFF_SEC = 30.0;       // Aeroplanes that need no catapult.
inline constexpr double WIRE_SEC = 60.0;          // One landing a minute.
inline constexpr double CLEAR_DECK_SEC = 30.0;    // PROVISIONAL: a catapult launch on a deck that also takes landings.
inline constexpr double TURN_FOR_LANDING_NM = 10.0, TURN_FOR_LANDING_SEC = 240.0; // PROVISIONAL: when the ship turns into the wind.
inline constexpr double SEA_ROOM_NM = 5.0;        // PROVISIONAL: she does not turn towards land nearer than this.

enum class Deck : uint8_t { None, Straight, Angled, Dual }; // Dual: launches from the bow while others land.
enum class Part : uint8_t { Forward, Amidships, Aft };
enum class Way : uint8_t { None, Runway, Pad, FlyOff, Catapult, Wire };
inline bool needs_wind(Way way) { return way == Way::Catapult || way == Way::Wire; }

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
    double next_free_sec = 0.0; // Spots or runway.
    Deck deck = Deck::None;     // GR-057, with the rest down to wire_free_sec.
    int catapults = 0, bow_catapults = 0;
    bool arresting_gear = false;
    double catapult_free_sec = 0.0, fly_off_free_sec = 0.0, wire_free_sec = 0.0;
    double landing_until_sec = -1.0; // Someone lands or waits to: that goes first.
    bool wrecked[3]{};          // GR-061: hits on the flight deck, by Part.
    int keep_ready = 0;         // Aircraft it keeps at Ready 5 by itself.
    bool fitted() const { return capacity > 0; }
    // GR-061: catapults and arresting gear go with their part of the deck.
    void wreck(Part part) {
        if (std::exchange(wrecked[static_cast<size_t>(part)], true)) return;
        if (deck == Deck::None) { spots = 0; return; } // One small pad.
        if (part == Part::Forward) catapults -= std::exchange(bow_catapults, 0);
        else if (part == Part::Amidships) catapults = bow_catapults;
        else arresting_gear = false;
        const int whole = 3 - static_cast<int>(std::count(std::begin(wrecked), std::end(wrecked), true));
        spots = whole ? std::max(1, spots * whole / (whole + 1)) : 0;
    }
    Way way_up(const game_flight::Spec& aircraft) const {
        if (!fitted()) return Way::None;
        if (aircraft.vertical()) return spots <= 0 ? Way::None : deck != Deck::None && !aircraft.rotary() ? Way::FlyOff : Way::Pad;
        if (runway_m >= aircraft.runway_m) return Way::Runway;
        return catapults > 0 && !wrecked[0] && aircraft.carrier_gear ? Way::Catapult : Way::None;
    }
    Way way_down(const game_flight::Spec& aircraft) const {
        if (!fitted()) return Way::None;
        if (aircraft.vertical()) return spots > 0 ? Way::Pad : Way::None;
        if (runway_m >= aircraft.runway_m) return Way::Runway;
        return arresting_gear && aircraft.carrier_gear ? Way::Wire : Way::None;
    }
    // It must be able to leave again as well.
    bool takes(const game_flight::Spec& aircraft) const {
        return way_down(aircraft) != Way::None && (way_up(aircraft) != Way::None || wrecked[0] || wrecked[1]); // Better there than in the sea.
    }
    double spots_sec() const { return SPOT_SEC / std::max(1, spots); }
    bool landing(double now) const { return now < landing_until_sec; }
    bool one_strip() const { return deck == Deck::Straight || deck == Deck::Angled; }

    bool may_leave(Way way, double now) const {
        switch (way) {
        case Way::Runway: case Way::Pad: return now >= next_free_sec;
        case Way::FlyOff: return now >= next_free_sec && now >= fly_off_free_sec && now >= wire_free_sec && !landing(now);
        case Way::Catapult: return now >= catapult_free_sec && now >= fly_off_free_sec && !(one_strip() && (now < wire_free_sec || landing(now)));
        default: return false;
        }
    }
    void leaves(Way way, double now) {
        if (way == Way::Runway) next_free_sec = now + RUNWAY_SEC;
        else if (way == Way::Pad) next_free_sec = now + spots_sec();
        else if (way == Way::FlyOff) fly_off_free_sec = now + FLY_OFF_SEC;
        else if (way == Way::Catapult) {
            // While others land only those in the bow are clear.
            const int clear = deck == Deck::Dual && (landing(now) || now < wire_free_sec) && bow_catapults > 0 ? bow_catapults : catapults;
            catapult_free_sec = now + CATAPULT_SEC / std::max(1, clear);
            if (one_strip()) wire_free_sec = std::max(wire_free_sec, now + CLEAR_DECK_SEC);
        }
    }
    bool may_land(Way way, double now) const {
        if (way == Way::Wire) return now >= wire_free_sec && now >= fly_off_free_sec;
        return way != Way::None && now >= next_free_sec && now >= fly_off_free_sec;
    }
    void lands(Way way, double now) {
        if (way == Way::Runway) next_free_sec = now + RUNWAY_SEC;
        else if (way == Way::Pad) next_free_sec = now + spots_sec();
        else if (way == Way::Wire) wire_free_sec = now + WIRE_SEC;
    }
};

// Along the deck. The wind blows from from_deg; a head wind adds to the ship's own speed.
inline double deck_wind_kts(double course_deg, double speed_kts, double from_deg, double wind_kts) {
    return speed_kts + wind_kts * std::cos((from_deg - course_deg) * 3.14159265358979323846 / 180.0);
}
// PROVISIONAL: the middle of each sea state's usual wind, for a scenario that names only a direction.
inline double usual_wind_kts(int sea_state) {
    constexpr double T[]{0, 3, 6, 10, 16, 21, 27, 40, 55, 65};
    return T[std::clamp(sea_state, 0, 9)];
}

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
        const std::string type = deck->value("type", std::string{});
        host.deck = type == "straight" ? Deck::Straight : type == "angled" ? Deck::Angled : type == "dual" ? Deck::Dual
            : type.empty() ? Deck::None : throw std::runtime_error("unknown flight deck: " + type);
        host.catapults = deck->value("catapults", 0);
        host.bow_catapults = deck->value("bow_catapults", 0);
        host.arresting_gear = deck->value("arresting_gear", false);
        host.spots = deck->value("helicopter_spots", host.spots);
        if (host.catapults < 0 || host.bow_catapults < 0 || host.bow_catapults > host.catapults || host.spots < 0 || (host.catapults > 0 && host.deck == Deck::None))
            throw std::runtime_error("flight_deck does not add up");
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

#pragma once

#include <algorithm>
#include <cmath>

// GR-037: batteries, snorkels and air-independent power of diesel-electric
// submarines. Charge is in Harpoon V units. Nothing here names a platform.
namespace game_submarine_battery {

inline constexpr double HOTEL_UNITS_PER_HOUR = 1.0;     // Lights, air and sensors.
inline constexpr double DRIVE_UNITS_PER_HOUR = 0.0205;  // Times speed cubed.
inline constexpr double MIN_UNITS_PER_HOUR = 4.0;       // Creeping, Harpoon V 3.2.4.
inline constexpr double OLD_BATTERY_KTS = 10.0;         // From here an old battery drains twice as fast.
inline constexpr double CHARGE_UNITS_PER_HOUR = 20.0;
inline constexpr double FULL_CHARGE_RATE_UP_TO = 0.8;   // Then half as fast.
inline constexpr double AIP_UNITS_PER_HOUR = 6.0;       // Harpoon V 3.2.5.
inline constexpr double AIP_TOTAL_UNITS = 2400.0;
inline constexpr double AIP_SPEED_KTS = 6.0;            // The most AIP can drive alone.
inline constexpr double RESTART_LEVEL = 0.05;           // An empty battery needs this much to drive again.

struct Battery {
    double capacity = 0.0; // Zero: no battery is modelled.
    double charge = 0.0;
    bool old_technology = false;
    bool lithium = false;
    double aip_capacity = 0.0;
    double aip_left = 0.0;
    bool exhausted = false;

    bool fitted() const { return capacity > 0.0; }
    double level() const { return fitted() ? charge / capacity : 0.0; }
};

// Power for a speed. The motor needs the cube of the speed; this follows the
// Harpoon V discharge rates to about a fifth between 4 and 25 knots.
inline double drain_per_hour(const Battery& battery, double speed_kts) {
    const double speed = std::max(0.0, speed_kts);
    const double units = std::max(MIN_UNITS_PER_HOUR, HOTEL_UNITS_PER_HOUR + DRIVE_UNITS_PER_HOUR * speed * speed * speed);
    return battery.old_technology && speed >= OLD_BATTERY_KTS ? units * 2.0 : units;
}

inline double charge_per_hour(const Battery& battery, double speed_kts, double full_speed_kts) {
    double units = CHARGE_UNITS_PER_HOUR * (battery.lithium ? 2.0 : 1.0);
    if (battery.level() >= FULL_CHARGE_RATE_UP_TO) units *= 0.5;
    if (speed_kts > full_speed_kts * 0.5) units *= 0.5;
    return units;
}

// Change of charge per hour now: positive when charging.
inline double rate_per_hour(const Battery& battery, double speed_kts, double full_speed_kts, bool diesels) {
    if (diesels) return battery.charge < battery.capacity ? charge_per_hour(battery, speed_kts, full_speed_kts) : 0.0;
    const double net = (battery.aip_left > 0.0 ? AIP_UNITS_PER_HOUR : 0.0) - drain_per_hour(battery, speed_kts);
    return net > 0.0 && battery.charge >= battery.capacity ? 0.0 : net;
}

inline void advance(Battery& battery, double speed_kts, double full_speed_kts, bool diesels, double dt_sec) {
    if (!battery.fitted() || dt_sec <= 0.0) return;
    const double hours = dt_sec / 3600.0;
    const double before = battery.charge;
    battery.charge = std::clamp(before + rate_per_hour(battery, speed_kts, full_speed_kts, diesels) * hours, 0.0, battery.capacity);
    if (!diesels && battery.aip_left > 0.0) {
        // Oxygen is used only for the power that was needed or stored.
        const double used = drain_per_hour(battery, speed_kts) * hours + battery.charge - before;
        battery.aip_left = std::max(0.0, battery.aip_left - std::clamp(used, 0.0, AIP_UNITS_PER_HOUR * hours));
    }
    if (battery.charge <= 0.0) battery.exhausted = true;
    else if (diesels || battery.level() >= RESTART_LEVEL) battery.exhausted = false;
}

// Top speed the electric motor still allows under water.
inline double limit_kts(const Battery& battery, double normal_kts) {
    if (!battery.fitted() || !battery.exhausted) return normal_kts;
    return battery.aip_left > 0.0 ? std::min(normal_kts, AIP_SPEED_KTS) : 0.0;
}

// Hours until empty or full at this rate; negative when the charge is steady.
inline double hours_left(const Battery& battery, double rate) {
    if (std::abs(rate) < 1e-9) return -1.0;
    return rate < 0.0 ? battery.charge / -rate : (battery.capacity - battery.charge) / rate;
}

// A battery hit destroys part of the cells, charged and empty alike.
inline void lose_cells(Battery& battery, double share) {
    const double left = 1.0 - std::clamp(share, 0.0, 1.0);
    battery.capacity *= left;
    battery.charge *= left;
}

} // namespace game_submarine_battery

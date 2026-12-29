#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

// GR-082: how reports travel between the units of a side (Harpoon V 5.8.10, 6.3.9, 6.3.10).
// The tables only. Who has heard what is worked out in shared/sim/comms.cpp.
namespace game_comms {

// In the order of their worth. Own: seen with the unit's own sensors.
enum class Link : unsigned char { None, Voice, Slow, NearRealTime, RealTime, Own };

inline const char* name(Link link) {
    constexpr const char* names[]{"none", "voice", "slow", "near_real_time", "real_time", "own"};
    return names[static_cast<unsigned char>(link)];
}
inline Link link_from_string(const std::string& text) {
    for (const Link link : {Link::Voice, Link::Slow, Link::NearRealTime, Link::RealTime}) if (text == name(link)) return link;
    throw std::runtime_error("invalid data link type: " + text);
}

// What a ship has fitted. Two units use a data link only if theirs belong to the same family;
// everybody has voice and teletype besides.
struct DataLink {
    Link type = Link::Voice;
    std::string family; // Whose net it is on: "NATO".
};

// Seconds between two reports of a unit whose radio is on Active. PROVISIONAL.
inline constexpr double VOICE_SEC = 60.0, SLOW_SEC = 30.0;
inline double active_interval_sec(Link link) { return link == Link::Voice ? VOICE_SEC : link == Link::Slow ? SLOW_SEC : 0.0; }

// What a receiver has to add to the doubt about a position it has only been told. PROVISIONAL.
inline double added_doubt_nm(Link link) {
    return link == Link::Own || link == Link::RealTime ? 0.0 : link == Link::NearRealTime ? 0.5 : 2.0;
}

// A wire that a submerged boat streams, so that its end floats at the surface. It hears
// broadcasts, in the quality of teletype, and cannot send. Without limits none is fitted.
struct WireAntenna {
    double max_speed_kts = 0.0, max_depth_m = 0.0;
    bool streamed = false;
    double ready_sec = 0.0; // When it is all out.

    bool fitted() const { return max_speed_kts > 0.0 && max_depth_m > 0.0; }
    bool hears(double now, double speed_kts, double depth_m) const {
        return streamed && now >= ready_sec && speed_kts <= max_speed_kts && depth_m <= max_depth_m;
    }
};
inline constexpr double STREAM_SEC = 180.0; // One tactical turn. PROVISIONAL.

inline constexpr double FRESH_SEC = 30.0;  // A unit reports what it has noticed in this time.
inline constexpr double URGENT_SEC = 60.0; // It goes on calling this long after an attack.

// 5-25: how far a signal lamp is read, in thousands of yards, by the visibility in per cent.
inline double lamp_kyd(double visibility_pct, bool night) {
    if (night) return visibility_pct >= 20.0 ? 20.0 : visibility_pct >= 10.0 ? 10.0 : visibility_pct >= 5.0 ? 5.0 : 2.0;
    return visibility_pct >= 10.0 ? 0.16 * std::min(visibility_pct, 100.0) : visibility_pct >= 5.0 ? 0.8 : 0.3;
}

} // namespace game_comms

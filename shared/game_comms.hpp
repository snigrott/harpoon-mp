#pragma once
#include <array>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// GR-082: how reports travel between the units of a side (Harpoon V 5.8.10, 6.3.9, 6.3.10).
// What there is; the values are in config/communications.json (comms_settings.hpp). Who has heard what is worked out in shared/sim/comms.cpp.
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
    std::string name;   // "Link 16".
    std::string family; // Whose net it is on: "NATO".
};

// The values of config/communications.json, and of the player's own file. None is in the code.
struct Settings {
    struct PerLink { double active_report_sec = 0.0, added_doubt_nm = 0.0; };
    std::array<PerLink, 6> links{}; // By Link. None and Own stay zero.
    double report_covers_sec = 0.0;  // A report tells what was noticed in this time.
    double bearings_cross_sec = 0.0; // Bearings of two ships must be this close together in time.
    double link_cue_sec = 0.0;       // A fast link helps the operators with a contact as new as this.
    double attack_reports_sec = 0.0; // It goes on calling this long after an attack.
    double on_air_sec = 25.0;        // GR-124.
    std::array<bool, 6> gives_away{}; // By Link.
    double wire_stream_sec = 0.0;    // Until a wire antenna is all out.
    std::vector<std::pair<double, double>> lamp_day, lamp_night; // Visibility in per cent, thousands of yards; best first.

    const PerLink& of(Link link) const { return links[static_cast<size_t>(link)]; }

    // How far a signal lamp is read. By day in proportion between two rows, by night the lower row counts.
    double lamp_kyd(double visibility_pct, bool night) const {
        const auto& table = night ? lamp_night : lamp_day;
        if (table.empty()) return 0.0;
        for (size_t i = 0; i < table.size(); ++i) {
            if (visibility_pct < table[i].first) continue;
            if (night || i == 0) return table[i].second;
            const auto [low, near] = table[i];
            const auto [high, far] = table[i - 1];
            return near + (far - near) * (visibility_pct - low) / (high - low);
        }
        return table.back().second;
    }
};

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

} // namespace game_comms

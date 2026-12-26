#pragma once

#include "protocol.hpp"
#include <cstdint>
#include <optional>

// GR-043: unmanned vehicles and their control link (Harpoon V 2.5).
namespace game_unmanned {

inline constexpr double TAKE_OVER_SEC = 180.0; // One Tactical Turn.
inline constexpr double CHECK_SEC = 5.0;
inline constexpr int MAX_VEHICLES = 4;         // Three that fly by themselves and the one the operator flies.
inline constexpr double WANDER_SEC = 180.0;    // How often a lost vehicle takes another course.
inline constexpr double MAX_REACH_RATIO = 100.0;

enum class Control : uint8_t { Manned = 0, Autonomous = 1, TakingOver = 2, Direct = 3, NoLink = 4 };

// Acoustic: a submerged vehicle near its ship. It takes orders, but reports one contact at a time.
enum class Link : uint8_t { None = 0, LineOfSight = 1, Satellite = 2, Acoustic = 3 };

inline constexpr double TURN_SEC = 180.0;
inline constexpr double MAST_UP_SEC = TURN_SEC;  // Before a mast link works.
inline constexpr double CALL_NM = 20.0;          // How far the signal to come up can be heard by the vehicle.
inline constexpr double CALL_SIGNAL_NM = 5.0;    // Others hear it like an active sonar of this range.
inline constexpr double CALL_SIGNAL_SEC = 60.0;
inline constexpr double REPORT_SEC = TURN_SEC;   // One contact for this long, then the next.
inline constexpr size_t MAX_REPORT_LINES = 12;    // Of its records, when it has a link again.
inline constexpr double CHECK_IN_SEC = 3600.0;   // Comes up by itself this long after its last contact.

inline const char* link_name(Link link) {
    return link == Link::LineOfSight ? "in line of sight" : link == Link::Satellite ? "by satellite" : link == Link::Acoustic ? "by acoustic modem" : "by nobody";
}

// Interferes with the control links of other sides, and with satellite navigation if navigation_nm is set.
struct Jammer {
    bool fitted = false, on = false;
    double reach_ratio = 1.0;   // Drowns a signal when it is nearer than this many times the sender's distance.
    double navigation_nm = 0.0;
};

// Both signals weaken with the square of the distance, so only the ratio of the distances counts.
inline bool drowned(double jammer_nm, double sender_nm, double reach_ratio) { return jammer_nm < reach_ratio * sender_nm; }

struct State {
    bool fitted = false;
    uint32_t controller_id = 0;
    double range_nm = 0.0;      // Line-of-sight link; zero when it has none.
    bool satellite = false;
    bool shore = false;         // Flown from ashore by a crew of its own, by satellite.
    Link via = Link::None;
    bool jammed = false;        // The line-of-sight link, at the last check.
    bool lost = false;          // Neither link nor satellite navigation: it wanders.
    double next_wander_sec = 0.0;
    double acoustic_nm = 0.0;   // Acoustic modem; zero when it has none.
    bool on_route = false;      // At the last check.
    bool coming_up = false;     // To periscope depth, to use its mast.
    double radio_from_sec = -1.0;    // After a call it needs until then to answer.
    double check_in_sec = -1.0;
    uint32_t reported_id = 0;        // Over the modem.
    double reported_until_sec = -1.0;
    bool direct = false, link = true, returning = false;
    double direct_at_sec = -1.0, next_check_sec = 0.0;
    double home_x = 0.0, home_y = 0.0; // Where the controller was last heard.
    std::optional<CommandPacket> waiting; // Carried out once the operator has taken over.
    Control control() const {
        return !fitted ? Control::Manned : !link ? Control::NoLink : direct ? Control::Direct
            : direct_at_sec >= 0.0 ? Control::TakingOver : Control::Autonomous;
    }
};

} // namespace game_unmanned

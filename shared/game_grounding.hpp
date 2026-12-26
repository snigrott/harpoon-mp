#pragma once

#include <algorithm>
#include <cmath>

// GR-041: running aground (Harpoon V 3.4), and keeping clear of land.
namespace game_grounding {

inline constexpr double INTERMEDIATE_TURN_SEC = 1800.0;
inline constexpr double WARNING_SEC = 360.0;       // Land this far ahead is reported.
inline constexpr double LOOKOUT_SEC = 5.0;         // How often a course is checked.

inline double damage(int d6, double speed_kts) { return d6 * speed_kts; }
inline double aground_sec(int d6_a, int d6_b) { return (d6_a + d6_b) * INTERMEDIATE_TURN_SEC; }

// How far a ship that keeps clear by itself looks ahead.
inline double lookout_nm(double speed_kts) { return std::clamp(speed_kts * 0.2, 2.0, 6.0); }

// Slow enough to turn in the room there is, on the course steered now.
inline constexpr double SLOW_KTS = 5.0;
inline double safe_speed_kts(double room_nm) { return std::max(SLOW_KTS, room_nm * 10.0); }

// With land this close ahead a ship backs off until it has room to turn.
inline constexpr double BACK_OFF_NM = 0.3, BACKED_OFF_NM = 0.7, BACKING_KTS = 6.0;
inline constexpr double TURNING_ROOM_NM = 0.8;

// The course nearest to the wanted one with open water ahead. room(course, reach) is
// the distance to land, at most reach. side is the way it turned last time, -1 or 1,
// or 0; keeping to a side stops a ship from wavering in front of a coast. A turn that
// does not sweep across near land comes first.
template<class Room>
double clear_course(double heading, double wanted, double reach, int& side, const Room& room) {
    const auto open = [&](double course, double nm) {
        return std::min({room(course, nm), room(course - 8.0, nm), room(course + 8.0, nm)}); };
    const auto turns_clear = [&](double course) {
        const double turn = std::remainder(course - heading, 360.0);
        for (double part = 30.0; part < std::abs(turn); part += 30.0)
            if (room(heading + std::copysign(part, turn), TURNING_ROOM_NM) < TURNING_ROOM_NM) return false;
        return true;
    };
    if (open(wanted, reach) >= reach && turns_clear(wanted)) { side = 0; return wanted; }
    double best = wanted, best_room = -1.0;
    for (const bool careful : {true, false})
        for (const double nm : {reach, reach / 2.0, reach / 4.0})
            for (int step = careful ? 1 : 0; step <= 18; ++step)
              for (const int way : {side ? side : 1, side ? -side : -1}) {
                const double course = std::fmod(wanted + way * step * 10.0 + 720.0, 360.0), found = open(course, nm);
                if (found >= nm && (!careful || turns_clear(course))) { side = way; return course; }
                if (found > best_room) { best_room = found; best = course; }
            }
    return best;
}

} // namespace game_grounding

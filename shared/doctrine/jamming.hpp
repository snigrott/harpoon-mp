#pragma once
// GR-123. What a crew under the computer does with its jammer: noise helps its friends, and tells everybody where it is.
#include "../protocol.hpp"

namespace doctrine {

struct JammerCrew {
    double nearest_foe_nm = 1.0e9; // Of the hostile units it knows of.
    double works_nm = 0.0;
    bool friends_near = false;     // Somebody to hide.
    bool may_transmit = true;      // Its radar orders are not Passive.
};
inline bool should_jam(const JammerCrew& crew) { return crew.may_transmit && crew.friends_near && crew.nearest_foe_nm <= crew.works_nm; }

// The first chaff away from the ship: before the missile looks for her.
inline bool should_distract(bool may_defend, double missile_nm, double fires_nm, double close_nm) { return may_defend && missile_nm <= fires_nm && missile_nm > close_nm; }

} // namespace doctrine

#pragma once

#include "protocol.hpp"
#include <cstdint>
#include <optional>

// GR-043: unmanned vehicles and their control link (Harpoon V 2.5).
namespace game_unmanned {

inline constexpr double TAKE_OVER_SEC = 180.0; // One Tactical Turn.
inline constexpr double CHECK_SEC = 5.0;
inline constexpr int MAX_VEHICLES = 3;         // One control element can mind this many.

enum class Control : uint8_t { Manned = 0, Autonomous = 1, TakingOver = 2, Direct = 3, NoLink = 4 };

struct State {
    bool fitted = false;
    uint32_t controller_id = 0;
    double range_nm = 0.0;      // Line-of-sight link.
    bool satellite = false;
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

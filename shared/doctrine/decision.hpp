#pragma once
#include <cstdint>

// GR-081: the order in which every unit decides. What stands higher comes first.
namespace doctrine {

enum class Stage : uint8_t { Survive, Rules, Fight, Identify, Mission };

inline const char* name(Stage stage) {
    constexpr const char* names[]{"SURVIVE", "RULES", "FIGHT", "IDENTIFY", "MISSION"};
    return names[static_cast<uint8_t>(stage)];
}

} // namespace doctrine

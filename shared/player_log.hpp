#pragma once

#include <string_view>

// GR-070: which messages a player gets. The log is for decisions: contacts won and lost,
// weapons, damage, and what units do on their own. All the rest is in the server's log file,
// and the picture itself shows what the sensors see.
namespace player_log {

inline bool routine(std::string_view message) {
    if (message.starts_with("[T+")) {
        const auto end = message.find("] ");
        if (end != std::string_view::npos) message.remove_prefix(end + 2);
    }
    for (const std::string_view kind : {"RADAR OBSERVATION [", "PASSIVE SONAR [", "ACTIVE SONAR ECHO [", "MAGNETIC CONTACT [", "ESM ["}) if (message.starts_with(kind)) return true;
    if (message.starts_with("AFFILIATION [")) // Said by IDENTIFIED, or by the name VAMPIRE.
        return message.ends_with(" (identified)") || message.find(" (missile ") != message.npos && message.find(" (missile came from") == message.npos;
    if (message.starts_with("COUNTERMEASURES:")) return message.ends_with(" dissipated");
    if (message.starts_with("EMCON:")) return message.ends_with(" is under attack; radars on") || message.ends_with(": attack over, radars as ordered");
    return false;
}

} // namespace player_log

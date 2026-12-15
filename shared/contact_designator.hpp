#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

// Stable NATO-phonetic track designator for contacts that have not reached
// positive identification. The same deterministic ID is used for surface
// contacts and missiles so UI and logs never need authoritative platform names.
inline std::string nato_unknown_contact_callsign(uint32_t track_id, bool missile) {
    static constexpr const char* phonetic[] = {
        "ALFA","BRAVO","CHARLIE","DELTA","ECHO","FOXTROT","GOLF","HOTEL",
        "INDIA","JULIETT","KILO","LIMA","MIKE","NOVEMBER","OSCAR","PAPA",
        "QUEBEC","ROMEO","SIERRA","TANGO","UNIFORM","VICTOR","WHISKEY","XRAY",
        "YANKEE","ZULU"
    };
    const uint32_t n = track_id ? track_id - 1 : 0;
    char out[32];
    std::snprintf(out, sizeof(out), "%s-%02u%s",
                  phonetic[n % 26], static_cast<unsigned>((n / 26) % 100 + 1),
                  missile ? " MSL" : "");
    return out;
}

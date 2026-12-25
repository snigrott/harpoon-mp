#pragma once
#include "protocol.hpp"
#include <cstdio>
#include <string>

// Release number and source commit of one program.
struct VersionInfo {
    std::string number;
    std::string build;
    bool known() const { return !number.empty(); }
};

inline ServerVersionPacket make_version_packet(const VersionInfo& info) {
    ServerVersionPacket packet{};
    std::snprintf(packet.number, sizeof(packet.number), "%s", info.number.c_str());
    std::snprintf(packet.build, sizeof(packet.build), "%s", info.build.c_str());
    return packet;
}

// The text comes from another computer: keep only plain version characters.
inline VersionInfo read_version_packet(const ServerVersionPacket& packet) {
    const auto clean = [](const char* text, size_t size) {
        std::string result;
        for (size_t i = 0; i < size && text[i]; ++i) {
            const char c = text[i];
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                c == '.' || c == '-' || c == '+') result += c;
        }
        return result;
    };
    return {clean(packet.number, sizeof(packet.number)), clean(packet.build, sizeof(packet.build))};
}

// One number while both sides agree, both when they do not.
inline std::string version_title(const VersionInfo& client, const VersionInfo& server) {
    if (!server.known() || server.number == client.number) return client.number;
    return client.number + " (server " + server.number + ")";
}

inline bool same_build(const VersionInfo& client, const VersionInfo& server) {
    return client.number == server.number && client.build == server.build;
}

// Shown when the protocol differs and the client cannot join.
inline std::string version_mismatch_text(const VersionInfo& client, const VersionInfo& server) {
    if (server.known() && server.number != client.number)
        return "Cannot join: server is version " + server.number + ", this client is " + client.number + " - update both";
    return "Cannot join: server and client are different builds - update both";
}

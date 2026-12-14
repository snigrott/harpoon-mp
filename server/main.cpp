#include "sim_core.hpp"
#include <enet/enet.h>
#include <cstdio>
#include <chrono>
#include <thread>
#include <unordered_map>

int main(int argc, char** argv) {
    std::puts("Harpoon MP Phase 1B.3");
    const char* db_path = (argc > 1) ? argv[1] : "harpoon.db";

    Simulation sim;
    if (!sim.load_scenario(db_path)) {
        std::fprintf(stderr, "Failed to load SQLite DB: %s\n", db_path);
        return 1;
    }

    // Optional owner data: DB path, Blue platform JSON, Red platform JSON,
    // then the weapon lookup JSON. Legacy SQLite-only startup remains supported.
    if (argc == 5) {
        if (!sim.load_platform_data({argv[2], argv[3]}, argv[4])) {
            std::fprintf(stderr, "Failed to load supplied platform data.\n");
            return 1;
        }
    } else if (argc != 1 && argc != 2) {
        std::fprintf(stderr,
            "Usage: %s [scenario.db [blue-platform.json red-platform.json weapons.json]]\n",
            argv[0]);
        return 2;
    }

    for (const auto& line : sim.event_log) {
        std::printf("%s\n", line.c_str());
    }
    sim.event_log.clear();

    if (enet_initialize() != 0) return 1;
    ENetAddress address{ENET_HOST_ANY, 7777};
    ENetHost* server = enet_host_create(&address, 8, 2, 0, 0);
    if (!server) return 1;

    std::printf("Harpoon Server listening on UDP 7777 (DB: %s)\n", db_path);
    std::unordered_map<ENetPeer*, Side> peer_sides;

    while (true) {
        ENetEvent event;
        while (enet_host_service(server, &event, 10) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) {
                peer_sides[event.peer] = Side::Neutral;
                std::printf("Client connected.\n");
            } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                if (event.packet->dataLength >= 1) {
                    auto type = static_cast<PacketType>(event.packet->data[0]);
                    if (type == PacketType::JoinSide && event.packet->dataLength == sizeof(JoinPacket)) {
                        auto* pkt = reinterpret_cast<JoinPacket*>(event.packet->data);
                        if ((pkt->side != Side::Blue && pkt->side != Side::Red) ||
                            peer_sides.at(event.peer) != Side::Neutral) {
                            enet_packet_destroy(event.packet);
                            continue;
                        }
                        bool occupied = false;
                        for (const auto& entry : peer_sides) if (entry.second == pkt->side) occupied = true;
                        if (occupied) {
                            enet_peer_disconnect(event.peer, 0);
                            enet_packet_destroy(event.packet);
                            continue;
                        }
                        peer_sides.at(event.peer) = pkt->side;
                        std::printf("Client assigned to side %d\n", (int)pkt->side);
                    } else if (type == PacketType::CommandOrder && event.packet->dataLength == sizeof(CommandPacket)) {
                        auto* pkt = reinterpret_cast<CommandPacket*>(event.packet->data);
                        sim.apply_command(peer_sides[event.peer], *pkt);
                    }
                }
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                peer_sides.erase(event.peer);
                std::printf("Client disconnected.\n");
            }
        }

        // Advance simulation (10x time compression: 1.0s sim per 0.1s real tick)
        sim.tick(1.0);

        for (const auto& line : sim.event_log) {
            std::printf("%s\n", line.c_str());
        }
        sim.event_log.clear();

        if (static_cast<int>(sim.sim_time) % 10 == 0) {
            sim.print_debug_telemetry();
        }

        for (auto& [peer, side] : peer_sides) {
            if (side == Side::Neutral) continue;
            SnapshotPacket snap = sim.build_snapshot(side);
            ENetPacket* pkt = enet_packet_create(&snap, sizeof(snap), ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
            if (pkt && enet_peer_send(peer, 0, pkt) != 0) enet_packet_destroy(pkt);
        }
        enet_host_flush(server);
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
    }

    enet_host_destroy(server);
    enet_deinitialize();
    return 0;
}

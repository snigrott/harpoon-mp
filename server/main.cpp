#include "sim_core.hpp"

#ifndef HARPOON_MP_VERSION
#define HARPOON_MP_VERSION "2.2"
#endif
#include <enet/enet.h>
#include <cstdio>
#include <chrono>
#include <thread>
#include <unordered_map>

int main(int argc, char** argv) {
    std::printf("Harpoon MP %s\n", HARPOON_MP_VERSION);
    if (argc != 3) {
        std::fprintf(stderr, "Usage: %s <scenario.db3> <reference.db3>\n", argv[0]);
        return 2;
    }
    const char* scenario_db_path = argv[1];
    const char* reference_db_path = argv[2];

    Simulation sim;
    if (!sim.load_scenario(scenario_db_path, reference_db_path)) {
        std::fprintf(stderr, "Failed to load scenario/reference database: %s\n", sim.load_error.c_str());
        return 1;
    }

    for (const auto& line : sim.event_log) {
        std::printf("%s\n", line.c_str());
    }
    sim.event_log.clear();

    if (enet_initialize() != 0) return 1;
    ENetAddress address{ENET_HOST_ANY, 7777};
    ENetHost* server = enet_host_create(&address, 8, 2, 0, 0);
    if (!server) return 1;

    std::printf("Harpoon Server listening on UDP 7777 (scenario: %s; reference: %s)\n", scenario_db_path, reference_db_path);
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

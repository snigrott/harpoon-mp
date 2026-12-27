// The picture must keep coming however much of it gets lost on the way. ENet 1.3.18 counts
// what is left of a lost picture as waiting for ever, and takes nothing more after 32 MB.
#include "picture_socket.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: CHECK(%s)\n", __LINE__, #x); std::exit(1); } } while (0)

int main() {
    CHECK(enet_initialize() == 0);
    ENetAddress address{}; enet_address_set_host(&address, "127.0.0.1"); address.port = ENET_PORT_ANY;
    ENetHost* server = enet_host_create(&address, 1, 2, 0, 0);
    ENetHost* client = enet_host_create(nullptr, 1, 2, 0, 0);
    CHECK(server && client);
    picture_socket::widen(client); // Accepted by the system, or left as it was.
    CHECK(client->maximumWaitingData == ENET_HOST_DEFAULT_MAXIMUM_WAITING_DATA);
    address.port = server->address.port;
    ENetPeer* up = enet_host_connect(client, &address, 2, 0); ENetPeer* down = nullptr;
    ENetEvent event;
    // Every 7th datagram is lost.
    static unsigned datagrams; static bool lossy;
    client->intercept = [](ENetHost*, ENetEvent*) -> int { return lossy && ++datagrams % 7 == 0; };
    const std::vector<unsigned char> picture(20000, 7);
    int before = 0, after = 0; size_t most = 0;
    for (int i = 0; i < 6000; ++i) {
        while (enet_host_service(server, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) down = event.peer;
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        }
        // All the losses come first; then the line is good again.
        lossy = down && i < 5000;
        if (down) {
            ENetPacket* packet = enet_packet_create(picture.data(), picture.size(), ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
            if (enet_peer_send(down, 0, packet) != 0) enet_packet_destroy(packet);
            enet_host_flush(server);
        }
        while (enet_host_service(client, &event, down ? 0 : 1) > 0)
            if (event.type == ENET_EVENT_TYPE_RECEIVE) { ++(i < 5000 ? before : after); enet_packet_destroy(event.packet); }
        most = std::max(most, up->totalWaitingData);
    }
    std::printf("%d pictures over the bad line, %d after it, at most %zu bytes waiting\n", before, after, most);
    CHECK(after > 900 && most < 4u << 20);
    enet_host_destroy(client); enet_host_destroy(server); enet_deinitialize();
    std::puts("connection: ok");
}

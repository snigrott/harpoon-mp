#pragma once

#include "enet_library.hpp"
#include <initializer_list>

namespace picture_socket {

// The picture of a large battle is a few hundred kilobytes, sent in one burst. One missing
// piece spoils it, so there must be room for all of them. A system that allows less keeps
// its own size.
inline void widen(ENetHost* host) {
    for (const int bytes : {4 << 20, 2 << 20, 1 << 20}) if (enet_socket_set_option(host->socket, ENET_SOCKOPT_RCVBUF, bytes) == 0) return;
}

} // namespace picture_socket

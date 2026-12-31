#pragma once
// GR-101: under which addresses others reach the server. Behind a router the computer does not have the
// public address itself, so a server on the internet is asked what it sees: STUN, RFC 8489.
#include "enet_library.hpp"
#include "network_settings.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>

namespace public_address {

inline constexpr const char* AUTO = "auto";
using Request = std::array<uint8_t, 20>;

inline Request request() {
    Request r{0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42}; // Binding request, no attributes, magic cookie.
    std::random_device random;
    for (size_t i = 8; i < r.size(); ++i) r[i] = static_cast<uint8_t>(random());
    return r;
}

// The address in the answer to this request. Nothing for any other packet.
inline std::optional<std::string> read(const Request& asked, const uint8_t* data, size_t size) {
    if (size < 20 || data[0] != 0x01 || data[1] != 0x01) return std::nullopt;
    for (size_t i = 4; i < 20; ++i) if (data[i] != asked[i]) return std::nullopt;
    const size_t end = 20 + static_cast<size_t>(data[2] << 8 | data[3]);
    if (end > size) return std::nullopt;
    for (size_t at = 20; at + 4 <= end;) {
        const int type = data[at] << 8 | data[at + 1];
        const size_t length = static_cast<size_t>(data[at + 2] << 8 | data[at + 3]);
        const uint8_t* value = data + at + 4;
        if (at + 4 + length > end) return std::nullopt;
        const bool hidden = type == 0x0020; // XOR-MAPPED-ADDRESS; 0x0001 is the older, plain one.
        if ((hidden || type == 0x0001) && length >= 8 && value[1] == 0x01) { // IPv4
            std::string text;
            for (size_t i = 0; i < 4; ++i) text += (i ? "." : "") + std::to_string(value[4 + i] ^ (hidden ? asked[4 + i] : 0));
            return text;
        }
        at += 4 + (length + 3) / 4 * 4;
    }
    return std::nullopt;
}

class Socket {
public:
    Socket() : handle_(enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM)) {}
    ~Socket() { if (handle_ != ENET_SOCKET_NULL) enet_socket_destroy(handle_); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    operator ENetSocket() const { return handle_; }
private:
    ENetSocket handle_;
};

// This computer's address in its own network. Connecting a UDP socket sends nothing.
inline std::string local() {
    Socket socket;
    ENetAddress far_away{}, here{};
    char text[64]{};
    if (socket == ENET_SOCKET_NULL || enet_address_set_host_ip(&far_away, "192.0.2.1") != 0) return {};
    far_away.port = 9;
    if (enet_socket_connect(socket, &far_away) != 0 || enet_socket_get_address(socket, &here) != 0 ||
        enet_address_get_host_ip(&here, text, sizeof(text)) != 0) return {};
    return std::string(text) == "0.0.0.0" ? std::string{} : text;
}

// Asks "host:port". Takes up to about four seconds, and longer when the name cannot be looked up.
inline std::string ask(const std::string& server) {
    const auto wanted = NetworkSettings::split(server, 3478);
    Socket socket;
    ENetAddress to{};
    if (wanted.host.empty() || socket == ENET_SOCKET_NULL || enet_address_set_host(&to, wanted.host.c_str()) != 0) return {};
    to.port = wanted.port;
    enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1);
    auto asked = request();
    for (int attempt = 0; attempt < 4; ++attempt) {
        ENetBuffer out{};
        out.data = asked.data();
        out.dataLength = asked.size();
        if (enet_socket_send(socket, &to, &out, 1) < 0) return {};
        enet_uint32 waiting = ENET_SOCKET_WAIT_RECEIVE;
        if (enet_socket_wait(socket, &waiting, 1000) != 0 || !(waiting & ENET_SOCKET_WAIT_RECEIVE)) continue;
        std::array<uint8_t, 1024> bytes{};
        ENetBuffer in{};
        in.data = bytes.data();
        in.dataLength = bytes.size();
        ENetAddress from{};
        const int size = enet_socket_receive(socket, &from, &in, 1);
        if (size > 0) if (const auto found = read(asked, bytes.data(), static_cast<size_t>(size))) return *found;
    }
    return {};
}

// Looks for both beside the game, which does not wait for it.
class Finder {
public:
    // setting: "auto", an address or name to show as it is, or nothing to leave it out.
    void start(const std::string& setting, const std::string& server) {
        found_ = std::make_shared<Found>();
        told_ = false;
        std::thread([found = found_, setting, server] {
            found->local = public_address::local();
            found->internet = setting == AUTO ? ask(server) : setting;
            found->done = true;
        }).detach();
    }
    // True once, when the answer is there.
    bool arrived() {
        if (!found_ || told_ || !found_->done) return false;
        return told_ = true;
    }
    std::string local() const { return told_ ? found_->local : std::string{}; }
    std::string internet() const { return told_ ? found_->internet : std::string{}; }

private:
    struct Found { std::string local, internet; std::atomic<bool> done{false}; };
    std::shared_ptr<Found> found_;
    bool told_ = false;
};

// Finds the computer behind "192.168.1.20" or "game.example.org". Names are looked up on the side: that can take many seconds.
class Lookup {
public:
    void start(const std::string& name) {
        answer_ = std::make_shared<Answer>();
        if (enet_address_set_host_ip(&answer_->address, name.c_str()) == 0) { answer_->found = answer_->done = true; return; }
        std::thread([answer = answer_, name] {
            answer->found = !name.empty() && enet_address_set_host(&answer->address, name.c_str()) == 0;
            answer->done = true;
        }).detach();
    }
    void stop() { answer_.reset(); }
    bool running() const { return answer_ != nullptr; }
    bool done() const { return answer_ && answer_->done; }
    // Only when done. Nothing: there is no such name, or no network. The port is still to be set.
    std::optional<ENetAddress> take() {
        const auto answer = std::move(answer_);
        return answer && answer->found ? std::optional(answer->address) : std::nullopt;
    }

private:
    struct Answer { ENetAddress address{}; bool found = false; std::atomic<bool> done{false}; };
    std::shared_ptr<Answer> answer_;
};

} // namespace public_address

#pragma once
// Socket and hash differences between POSIX systems and Windows. Include after
// <enet/enet.h>, which pulls in winsock2.h ahead of windows.h on Windows.
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <openssl/sha.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace platform {
using Sha1Digest = std::array<unsigned char, 20>;

#ifdef _WIN32
using Socket = SOCKET; // Wider than int on 64-bit Windows.
inline bool valid(Socket s) { return s != INVALID_SOCKET; }
inline void close_socket(Socket s) { ::closesocket(s); }
inline bool interrupted() { return WSAGetLastError() == WSAEINTR; }
inline void print_socket_error(const char* what) {
    std::fprintf(stderr, "%s: Windows socket error %d\n", what, WSAGetLastError());
}
// >0 when readable or closed, 0 on timeout, <0 on error.
inline int wait_readable(Socket s, int timeout_ms) {
    WSAPOLLFD ready{};
    ready.fd = s;
    ready.events = POLLIN;
    return ::WSAPoll(&ready, 1, timeout_ms);
}
inline void set_timeouts(Socket s, int seconds) {
    const DWORD timeout = static_cast<DWORD>(seconds) * 1000; // Not a timeval.
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
}
// SO_REUSEADDR on Windows would let another process take over the live port.
// Rebinding after a restart works without it.
inline void prepare_listener(Socket s) {
    const BOOL yes = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof(yes));
}
// Windows supplies SHA-1 itself, so the gateway needs no OpenSSL there.
inline Sha1Digest sha1(const std::string& input) {
    static const BCRYPT_ALG_HANDLE algorithm = [] {
        BCRYPT_ALG_HANDLE handle = nullptr;
        return BCryptOpenAlgorithmProvider(&handle, BCRYPT_SHA1_ALGORITHM, nullptr, 0) == 0 ? handle : nullptr;
    }();
    Sha1Digest digest{};
    if (!algorithm ||
        BCryptHash(algorithm, nullptr, 0,
                   reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())), static_cast<ULONG>(input.size()),
                   digest.data(), static_cast<ULONG>(digest.size())) != 0)
        throw std::runtime_error("SHA-1 is unavailable");
    return digest;
}
#else
using Socket = int;
inline bool valid(Socket s) { return s >= 0; }
inline void close_socket(Socket s) { ::close(s); }
inline bool interrupted() { return errno == EINTR; }
inline void print_socket_error(const char* what) { std::perror(what); }
// poll() has no FD_SETSIZE limit; select() corrupts memory above it.
inline int wait_readable(Socket s, int timeout_ms) {
    pollfd ready{s, POLLIN, 0};
    return ::poll(&ready, 1, timeout_ms);
}
inline void set_timeouts(Socket s, int seconds) {
    const timeval timeout{seconds, 0};
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
}
inline void prepare_listener(Socket s) {
    const int yes = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
}
inline Sha1Digest sha1(const std::string& input) {
    Sha1Digest digest{};
    SHA1(reinterpret_cast<const unsigned char*>(input.data()), input.size(), digest.data());
    return digest;
}
#endif

// Winsock takes char buffers and int lengths; every caller stays far below 1 GiB.
inline std::ptrdiff_t send_some(Socket s, const char* data, size_t size) {
#ifdef _WIN32
    return ::send(s, data, static_cast<int>(size < (1u << 30) ? size : (1u << 30)), 0);
#else
    return ::send(s, data, size, 0);
#endif
}
inline std::ptrdiff_t receive_some(Socket s, void* data, size_t size) {
#ifdef _WIN32
    return ::recv(s, static_cast<char*>(data), static_cast<int>(size), 0);
#else
    return ::recv(s, data, size, 0);
#endif
}
} // namespace platform

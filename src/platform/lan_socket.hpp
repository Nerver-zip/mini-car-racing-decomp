#pragma once

// Socket primitives behind the one LanEndpoint implementation. POSIX
// (lan_posix.cpp) and Winsock (lan_winsock.cpp) provide them; the session,
// discovery and stream logic in lan_endpoint.cpp is shared. Every socket is
// non-blocking and is never inherited by child processes.

#include "mcr/platform/lan.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace mcr::platform::net {

// IPv4 address as a.b.c.d == (a << 24) | (b << 16) | (c << 8) | d.
using Ip = std::uint32_t;

struct Route {
    LanInterface interface;
    Ip local{};
    Ip mask{};
    Ip broadcast{};
    unsigned index{};

    // Same subnet, not the broadcast address itself.
    [[nodiscard]] bool accepts(Ip source) const noexcept {
        return source && source != broadcast && ((source ^ local) & mask) == 0;
    }
};

// Up IPv4 interfaces with loopback or broadcast capability, non-loopback
// first. Subnets smaller than four addresses are skipped.
[[nodiscard]] std::vector<Route> routes();
[[nodiscard]] std::string ip_text(Ip ip);
[[nodiscard]] std::optional<Ip> parse_ip(const std::string &text);
[[nodiscard]] std::uint64_t now_ms();
[[nodiscard]] std::uint32_t random_word();

class Socket {
  public:
    using Handle = std::intptr_t;
    static constexpr Handle invalid = -1;

    Socket() = default;
    explicit Socket(Handle h) : handle_(h) {}
    ~Socket() { reset(); }
    Socket(Socket &&s) noexcept : handle_(std::exchange(s.handle_, invalid)) {}
    Socket &operator=(Socket &&s) noexcept {
        if (this != &s) {
            reset();
            handle_ = std::exchange(s.handle_, invalid);
        }
        return *this;
    }
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;

    void reset() noexcept;
    [[nodiscard]] bool open() const noexcept { return handle_ != invalid; }
    [[nodiscard]] Handle get() const noexcept { return handle_; }
    [[nodiscard]] std::uint16_t port() const noexcept;

  private:
    Handle handle_{invalid};
};

enum class Kind { datagram, stream };
enum class Progress { done, pending, failed };

[[nodiscard]] Socket make_socket(Kind kind);
[[nodiscard]] bool enable_broadcast(const Socket &s);
[[nodiscard]] bool enable_packet_info(const Socket &s);
[[nodiscard]] bool enable_reuse(const Socket &s);
[[nodiscard]] bool enable_no_delay(const Socket &s);
// Tests shrink the send buffer to provoke back-pressure quickly.
[[nodiscard]] bool set_send_buffer(const Socket &s, int bytes);
[[nodiscard]] bool bind_to(const Socket &s, Ip ip, std::uint16_t port);
// The host's discovery responder must hear broadcasts on the route only:
// POSIX binds the broadcast address, Windows the interface address.
[[nodiscard]] bool bind_discovery(const Socket &s, const Route &route, std::uint16_t port);
// Where a browser sends each query for this route.
[[nodiscard]] std::vector<Ip> query_destinations(const Route &route);
[[nodiscard]] bool listen_on(const Socket &s, int backlog);
// An accepted, non-blocking stream, or a closed socket when none is waiting.
[[nodiscard]] Socket accept_from(const Socket &listener, Ip &from);
[[nodiscard]] Progress connect_start(const Socket &s, Ip ip, std::uint16_t port);
[[nodiscard]] Progress connect_poll(const Socket &s);

// Stream transfer: > 0 bytes moved, 0 orderly close (receive only),
// would_block, or failed.
inline constexpr long would_block = -1;
inline constexpr long failed = -2;
[[nodiscard]] long send_stream(const Socket &s, std::span<const std::uint8_t> bytes);
[[nodiscard]] long receive_stream(const Socket &s, std::span<std::uint8_t> buffer);
// Half-close: queue a FIN behind the data already sent.
void shutdown_send(const Socket &s);
[[nodiscard]] long send_datagram(const Socket &s, Ip ip, std::uint16_t port,
                                 std::span<const std::uint8_t> bytes);

struct Datagram {
    std::size_t size{};
    Ip from{};
    std::uint16_t from_port{};
    std::optional<unsigned> interface;  // receiving interface (IP_PKTINFO)
    bool truncated{};
};
// nullopt when nothing more is waiting or the socket failed.
[[nodiscard]] std::optional<Datagram> receive_datagram(const Socket &s,
                                                       std::span<std::uint8_t> buffer);

} // namespace mcr::platform::net

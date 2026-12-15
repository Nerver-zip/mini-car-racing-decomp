#pragma once

#include "mcr/lan/discovery.hpp"
#include "mcr/lan/session.hpp"

#include <memory>

namespace mcr::platform {

struct LanInterface {
    std::string name;
    std::string address;
    bool loopback{};
    bool operator==(const LanInterface &) const = default;
};

struct NetworkStats {
    std::uint64_t sent{};
    std::uint64_t received{};
    std::uint64_t datagrams{};
    std::uint64_t rejected{};
    std::size_t backlog{};
    std::size_t sockets{};
};

[[nodiscard]] std::vector<LanInterface> lan_interfaces();
[[nodiscard]] lan::Generation new_lan_generation();

// One endpoint per game process. No background thread. Construction and
// destruction in offline play never enumerate interfaces or open handles.
class LanEndpoint {
  public:
    static constexpr std::uint16_t discovery_port = 45816;
    static constexpr std::size_t max_backlog = 64 * 1024;
    static constexpr std::uint64_t connect_ms = 5000;

    explicit LanEndpoint(lan::Session &session);
    ~LanEndpoint();
    LanEndpoint(const LanEndpoint &) = delete;
    LanEndpoint &operator=(const LanEndpoint &) = delete;

    [[nodiscard]] bool browse(const LanInterface &interface, std::uint16_t port = discovery_port);
    [[nodiscard]] bool create(lan::Generation id, std::uint32_t seed,
                              const std::vector<lan::Seat> &seats, std::uint16_t tcp_port = 0);
    [[nodiscard]] bool join(lan::Generation id, const std::vector<lan::Seat> &seats);
    void pump();
    void stop(lan::Reason reason = lan::Reason::left);

    [[nodiscard]] const lan::Directory &directory() const noexcept;
    [[nodiscard]] lan::Reason problem() const noexcept;
    [[nodiscard]] NetworkStats stats() const noexcept;
    [[nodiscard]] std::uint16_t port() const noexcept;
    [[nodiscard]] std::uint16_t game_port() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcr::platform

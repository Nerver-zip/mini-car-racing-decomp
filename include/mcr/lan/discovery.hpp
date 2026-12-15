#pragma once

#include "mcr/lan/protocol.hpp"

namespace mcr::lan {

// The transport supplies an opaque source address. Never trust a destination
// address from an advertisement. Keep just one entry for a game generation.
struct Game {
    Generation generation{};
    std::string address;
    Listing info;
    Reason problem{};
    std::uint64_t seen{};
};

class Directory {
  public:
    static constexpr std::size_t capacity = 16;
    static constexpr std::uint64_t refresh_ms = 600;
    static constexpr std::uint64_t expiry_ms = 2400;

    explicit Directory(Compatibility compatibility = {}) : compatibility_(compatibility) {}
    [[nodiscard]] const std::vector<Game> &games() const noexcept { return games_; }
    [[nodiscard]] const Game *game(Generation id) const noexcept;
    [[nodiscard]] std::optional<Message> query(std::uint64_t now, std::uint32_t nonce);
    [[nodiscard]] bool update(std::uint64_t now, const std::string &from, const Message &message);

  private:
    Compatibility compatibility_;
    std::vector<Game> games_;
    std::uint32_t nonce_{};
    std::uint64_t sent_{};
};

} // namespace mcr::lan

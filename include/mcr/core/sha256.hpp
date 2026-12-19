#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace mcr {

// FIPS 180-4 SHA-256 over a stream. Used to identify the player's own game
// files and to check packages against authenticated metadata; signatures are
// verified by a separate library.
class Sha256 {
  public:
    using Digest = std::array<std::byte, 32>;

    void update(std::span<const std::byte> bytes) noexcept;
    // Pads and returns the digest. The object must not be reused afterwards.
    [[nodiscard]] Digest finish() noexcept;

  private:
    void block(const std::byte *data) noexcept;
    std::array<std::uint32_t, 8> state_{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
    std::array<std::byte, 64> pending_{};
    std::size_t pending_size_{};
    std::uint64_t total_{};
};

[[nodiscard]] Sha256::Digest sha256(std::span<const std::byte> bytes) noexcept;
[[nodiscard]] std::string to_hex(std::span<const std::byte> bytes);
[[nodiscard]] std::string sha256_hex(std::span<const std::byte> bytes);

} // namespace mcr

#pragma once

#include "mcr/lan/protocol.hpp"

#include <bit>
#include <concepts>
#include <type_traits>

namespace mcr::lan {

// FNV-1a over explicit fields in wire order. A synchronization check, with
// no authentication role. No padding, pointers or native endian bytes.
class Hash {
  public:
    void add(std::uint8_t byte) noexcept {
        hash_ ^= byte;
        hash_ *= 1099511628211ULL;
    }
    void add(bool value) noexcept { add(static_cast<std::uint8_t>(value)); }
    template <std::integral T> void add(T value) noexcept {
        auto bits = static_cast<std::make_unsigned_t<T>>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            add(static_cast<std::uint8_t>(bits));
            bits = static_cast<decltype(bits)>(bits >> 8);
        }
    }
    void add(float value) noexcept { add(std::bit_cast<std::uint32_t>(value)); }
    void add(double value) noexcept { add(std::bit_cast<std::uint64_t>(value)); }
    void add(std::string_view value) noexcept {
        add(static_cast<std::uint32_t>(value.size()));
        for (const char c : value)
            add(static_cast<std::uint8_t>(c));
    }
    void add(const Command &c) noexcept {
        add(command_flags(c));
        add(c.steering);
        add(c.throttle);
    }
    template <typename T, std::size_t N> void add(const std::array<T, N> &values) noexcept {
        for (auto &v : values)
            add(v);
    }
    [[nodiscard]] Digest value() const noexcept { return hash_; }

  private:
    Digest hash_{14695981039346656037ULL};
};

} // namespace mcr::lan

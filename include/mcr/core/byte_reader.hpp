#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr {

// Random read access to bytes, so that a format reader needs to know neither
// files nor the system. mcr/platform/file_reader.hpp opens files.
class ByteReader {
  public:
    virtual ~ByteReader() = default;
    [[nodiscard]] virtual std::uint64_t size() const noexcept = 0;
    // Fill all of `into` from `offset`, or throw. Nothing lies beyond size().
    virtual void read(std::uint64_t offset, std::span<std::byte> into) const = 0;
};

} // namespace mcr

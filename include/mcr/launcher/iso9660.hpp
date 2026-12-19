#pragma once

// The part of ISO 9660 that a disc image of Asphalt Duell needs: the folders
// of the first session, with Joliet names when the image has them. Portable;
// the bytes come from a ByteReader and are only read.
//
// Not supported: blocks other than 2048 bytes, Rock Ridge names, UDF, later
// sessions, files in several extents or interleaved, and images that keep raw
// 2352-byte sectors (BIN/CUE, NRG, MDF).

#include "mcr/core/byte_reader.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace mcr::launcher::iso9660 {

class Error : public std::runtime_error {
  public:
    enum class Kind : std::uint8_t {
        not_iso,
        truncated,   // the file ends before something the image refers to
        damaged,     // its structure contradicts itself
        unsupported, // valid, but outside the limits above
    };
    Error(Kind kind, const char *what) : std::runtime_error(what), kind(kind) {}
    Kind kind;
};

struct Entry {
    std::string name;       // without version; characters outside ASCII become '?'
    std::uint64_t offset{}; // in the image, in bytes
    std::uint64_t size{};
    bool folder{};
    bool contiguous{true}; // false: the range does not hold the whole file
};

class Image {
  public:
    // Finds the volume. `bytes` must outlive the image.
    explicit Image(const ByteReader &bytes);
    [[nodiscard]] const Entry &root() const noexcept { return root_; }
    // Without Joliet, long names may have been cut to eight characters.
    [[nodiscard]] bool long_names() const noexcept { return joliet_; }
    // Names and places only. A listed file may still lie beyond the end.
    [[nodiscard]] std::vector<Entry> list(const Entry &folder) const;

  private:
    const ByteReader &bytes_;
    Entry root_;
    bool joliet_{};
};

} // namespace mcr::launcher::iso9660

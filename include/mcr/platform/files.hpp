#pragma once

// Durable file operations shared by the game, the launcher and the release
// tool. Every replacement is complete or absent after a crash or power loss.

#include "mcr/core/byte_reader.hpp"
#include "mcr/core/sha256.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace mcr::platform {

// A failed operation, the path it concerned and the system's reason.
class FileError : public std::filesystem::filesystem_error {
  public:
    using filesystem_error::filesystem_error;
    [[nodiscard]] bool no_space() const noexcept;
    [[nodiscard]] bool denied() const noexcept;
};

[[nodiscard]] std::string utf8(const std::filesystem::path &path);
[[nodiscard]] std::filesystem::path from_utf8(std::string_view text);

// Compare existing files by identity. For a new file, resolve links in
// the existing part of the path. Return false if the comparison fails.
[[nodiscard]] bool distinct_paths(const std::filesystem::path &a, const std::filesystem::path &b);

// nullopt when the file is absent, unreadable or larger than `limit`.
[[nodiscard]] std::optional<std::vector<std::byte>> read_file(const std::filesystem::path &path,
                                                              std::uint64_t limit);
// Exactly `size` bytes from `offset`, or FileError.
[[nodiscard]] std::vector<std::byte> read_range(const std::filesystem::path &path,
                                                std::uint64_t offset, std::uint64_t size);
[[nodiscard]] std::optional<std::string> read_text(const std::filesystem::path &path,
                                                   std::uint64_t limit);

// Flush a file's contents, or a directory's entries, to the device.
void sync_file(const std::filesystem::path &path);
void sync_directory(const std::filesystem::path &path) noexcept;

// Write beside the target, flush, then replace it in one step.
void write_durable(const std::filesystem::path &path, std::span<const std::byte> bytes);
void write_durable(const std::filesystem::path &path, std::string_view text);
// Rename a file or folder within one volume and flush both directories.
// Replaces a file, never a folder. Windows retries while something briefly
// holds it, such as a scanner.
void rename_durable(const std::filesystem::path &from, const std::filesystem::path &to);

// Return false from the callback to stop; the operation then returns nullopt
// and leaves no output behind.
using Progress = std::function<bool(std::uint64_t done)>;
[[nodiscard]] std::optional<std::string> hash_file(const std::filesystem::path &path,
                                                   const Progress &progress = {});
// Copy the bytes into a new independent file and flush it. Returns the
// SHA-256 read back from the copy, so it describes what was stored.
// `checking` follows that second pass.
[[nodiscard]] std::optional<std::string> store_copy(const std::filesystem::path &from,
                                                    const std::filesystem::path &to,
                                                    const Progress &progress = {},
                                                    const Progress &checking = {});
// The same for a part of something open: `size` bytes from `offset`.
[[nodiscard]] std::optional<std::string> store_copy(const ByteReader &from, std::uint64_t offset,
                                                    std::uint64_t size,
                                                    const std::filesystem::path &to,
                                                    const Progress &progress = {},
                                                    const Progress &checking = {});

// Free bytes for the current user on the volume that would hold `path`.
[[nodiscard]] std::uint64_t free_space(const std::filesystem::path &path);
[[nodiscard]] unsigned long process_id() noexcept;

} // namespace mcr::platform

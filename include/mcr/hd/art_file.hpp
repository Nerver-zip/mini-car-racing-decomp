#pragma once

#include "mcr/core/sha256.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::hd {

enum class PixelFormat : std::uint32_t { rgba8 = 0, bc7 = 1, rgb565 = 2, rgba4 = 3, r8 = 4, jpeg = 5 };

// One generated picture. Levels follow each other from large to small. A JPEG
// picture holds the largest level only; `levels` says how many a texture needs.
struct ArtPicture {
    PixelFormat format{};
    std::uint32_t width{}, height{}, levels{1};
    std::vector<std::byte> bytes;
};

// The size of all levels, or nothing for a picture that cannot exist or, like
// JPEG, has no fixed size.
[[nodiscard]] std::optional<std::size_t> art_picture_size(PixelFormat format, std::uint32_t width,
                                                          std::uint32_t height,
                                                          std::uint32_t levels) noexcept;

// Says exactly what a file was made from, so that a changed game file, recipe
// or scale is noticed without looking at the pictures.
struct ArtStamp {
    std::uint32_t resource{}, scale{};
    Sha256::Digest source{}; // of the original archive entry
    std::string recipe;      // name and version of the method
    friend bool operator==(const ArtStamp &, const ArtStamp &) = default;
};

// Enhanced pictures of one archive entry, in the order of decode_pictures or
// of CourseArt::pages. Made on the player's computer from their own game, or by
// the Track Studio for a course of this project.
class ArtFile {
  public:
    struct Entry {
        PixelFormat format{};
        std::uint32_t width{}, height{}, levels{}, checksum{};
        std::uint64_t offset{}, size{};
    };
    // Throws std::runtime_error when the file is missing, damaged or cut off.
    explicit ArtFile(const std::filesystem::path &path);

    [[nodiscard]] const ArtStamp &stamp() const noexcept { return stamp_; }
    [[nodiscard]] const std::vector<Entry> &entries() const noexcept { return entries_; }
    // Checks the picture's checksum.
    [[nodiscard]] ArtPicture read(std::size_t index);

  private:
    friend class ArtWriter;
    ArtFile(const std::filesystem::path &path, bool unfinished);
    std::ifstream file_;
    std::filesystem::path path_;
    ArtStamp stamp_;
    std::vector<Entry> entries_;
};

// Writes pictures one by one beside the final name, and renames the file when
// it is complete. An interrupted run leaves no file that looks finished, but the
// next run goes on after its last picture.
class ArtWriter {
  public:
    ArtWriter(std::filesystem::path path, const ArtStamp &stamp, std::size_t pictures);
    ~ArtWriter(); // removes a file without pictures
    ArtWriter(const ArtWriter &) = delete;
    ArtWriter &operator=(const ArtWriter &) = delete;
    // How many pictures an earlier run with the same stamp has left. The next
    // one to add is the one after them. The static form does not check them.
    [[nodiscard]] std::size_t kept() const noexcept { return kept_; }
    [[nodiscard]] static std::size_t kept(const std::filesystem::path &path, const ArtStamp &stamp);
    void add(const ArtPicture &picture);
    void finish();

  private:
    [[nodiscard]] std::vector<std::byte> head() const;
    void write_head();
    std::filesystem::path path_, unfinished_;
    ArtStamp stamp_;
    std::size_t pictures_, kept_{};
    std::uint64_t end_{};
    std::vector<ArtFile::Entry> entries_;
    std::fstream out_;
};
void write_art_file(const std::filesystem::path &path, const ArtStamp &stamp,
                    std::span<const ArtPicture> pictures);
inline constexpr std::string_view unfinished_art = ".part";

[[nodiscard]] std::uint32_t crc32(std::span<const std::byte> bytes) noexcept;

// <cache>/<recipe>/<scale>x/<resource>.art
[[nodiscard]] std::filesystem::path art_file_path(const std::filesystem::path &cache,
                                                  const ArtStamp &stamp);

} // namespace mcr::hd

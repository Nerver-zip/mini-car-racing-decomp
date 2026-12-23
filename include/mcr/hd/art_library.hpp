#pragma once

#include "mcr/hd/art_catalog.hpp"
#include "mcr/hd/art_file.hpp"
#include "mcr/hd/art_maker.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace mcr::hd {

// Enhanced art is made and removed in groups that players understand.
enum class ArtGroup : std::uint8_t { race, menus, cars, courses, fun, moon };
struct ArtGroupInfo {
    ArtGroup group{};
    std::string_view key, title;
};
// In the order in which they are made.
[[nodiscard]] std::span<const ArtGroupInfo> art_groups() noexcept;
// Nothing for entries that need no enhanced art: sounds, tables, movies and
// the route lines, which are drawn at any size without it.
[[nodiscard]] std::optional<ArtGroup> art_group(std::size_t resource) noexcept;

// Every entry of a group.
[[nodiscard]] std::vector<std::size_t> art_entries(ArtGroup group);

// The enhanced files of one game copy on this computer.
class ArtLibrary {
  public:
    using ReadEntry = std::function<std::vector<std::byte>(std::size_t resource)>;
    ArtLibrary(std::filesystem::path cache, std::uint32_t scale, ReadEntry read,
               std::optional<render::PinnedWheelTexture> wheel);

    enum class State : std::uint8_t { missing, outdated, current };
    // Looks at the file's own description, not at every picture in it.
    [[nodiscard]] State state(std::size_t resource) const;
    [[nodiscard]] std::uint64_t bytes(std::size_t resource) const;

    // Pictures of an entry, the work of making them in network pixels, and
    // about how large the file will be.
    struct Work {
        std::size_t pictures{};
        std::uint64_t pixels{}, bytes{};
    };
    // What is left to make of one entry.
    [[nodiscard]] Work work(std::size_t resource) const;
    // Makes one entry, or the rest of it after an interrupted run. `done` hears
    // the finished network pixels after every picture; `waiting` is how many
    // pictures may be finished at once. Throws Cancelled when stopped.
    void make(std::size_t resource, const ArtMaker &maker, unsigned waiting,
              const std::function<void(std::uint64_t pixels)> &done) const;

    // Removes the art of other recipes.
    void clean() const;
    // Removes the art of all scales, or of one group. Returns the bytes freed.
    static std::uint64_t remove(const std::filesystem::path &cache, std::optional<ArtGroup> group);

  private:
    [[nodiscard]] ArtStamp stamp(std::size_t resource, std::span<const std::byte> source) const;
    std::filesystem::path cache_;
    std::uint32_t scale_;
    ReadEntry read_;
    std::optional<render::PinnedWheelTexture> wheel_;
};

} // namespace mcr::hd

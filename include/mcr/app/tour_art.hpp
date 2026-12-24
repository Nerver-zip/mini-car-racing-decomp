#pragma once

#include "mcr/app/tour_layout.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mcr::app {

inline constexpr int tour_picture_width = 640;
inline constexpr int tour_picture_height = 480;
inline constexpr int tour_master_scale = 2; // of the stored picture

// The asset package "championship-tour": the pictures behind the Tour screens
// in the order of tour_layout.hpp, and the places on them.
class TourArt {
  public:
    // Throws std::runtime_error for a file that is missing or wrong.
    explicit TourArt(const std::filesystem::path &package);

    std::shared_ptr<const TourPlaces> places;
    // 640x480 RGB565 for the original's menu canvas.
    [[nodiscard]] std::vector<std::uint16_t> picture(std::size_t index) const;
    // The stored 1280x960 picture as RGBA8, followed by its smaller levels.
    [[nodiscard]] std::vector<std::byte> master(std::size_t index, unsigned levels) const;

  private:
    std::array<std::vector<std::byte>, tour_picture_count> files_;
};

// The newest package in `assets` that works, or none. `problem` then says
// what the newest one was refused for, or stays empty if there is none.
[[nodiscard]] std::optional<TourArt> find_tour_art(const std::filesystem::path &assets,
                                                   std::string &problem);

} // namespace mcr::app

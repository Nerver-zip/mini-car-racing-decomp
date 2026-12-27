// Drives a finished course with the game's own physics and race rules, without
// a window: does every car reach the finish, how long does it take, and can a
// car get stuck?
#pragma once

#include "track.hpp"

#include <filesystem>
#include <span>
#include <string>

namespace studio {

struct DriveSettings {
    std::filesystem::path data; // datfile.dat of the original game, for the cars
    std::filesystem::path script; // folder for the inputs of each run, if any
    int model{-1}; // one car only
    bool rough{true}; // also drive badly and see whether the car recovers
};

// One JSON object with the results of every car. Throws when the course or the
// data cannot be read.
std::string drive_course(const std::string &id, const Track &track,
                         std::span<const std::byte> course, const DriveSettings &settings);

} // namespace studio

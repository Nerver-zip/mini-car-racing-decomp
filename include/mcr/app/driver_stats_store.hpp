#pragma once

#include "mcr/app/driver_stats.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// Driver statistics live in their own file beside the original profile,
// which has no room for them and stays readable by the original game. See
// formats/DRIVER-STATISTICS-SAVE.md.
// Version 2 has the rewards of the World Tour. A file without them is still
// written as version 1, so that an earlier version of the game can open it.
inline constexpr int stats_file_version = 2;
inline constexpr std::size_t stats_unclaimed_limit = 64;
inline constexpr std::size_t stats_commit_limit = 32;

// How the statistics recognise a driver of the profile. The original gives a
// driver no number of their own, and two of them can share a name.
struct StatDriver {
    std::string name;
    std::string record; // SHA-256 of the driver's part of the profile
    bool emblem{};      // an emblem was chosen, which a new driver has not
    bool operator==(const StatDriver &) const = default;
};
using StatDrivers = std::array<StatDriver, 8>;
// Empty names are free places. Takes the bytes of a whole profile.
[[nodiscard]] StatDrivers stat_drivers(std::span<const std::byte> profile);

// For each driver of the profile, the one of the file that it certainly is.
// The profile may have been changed by the original game or by Classic. A
// driver who only might be the same gets nothing.
[[nodiscard]] std::array<std::optional<std::size_t>, 8> match_drivers(const StatDrivers &saved,
                                                                     const StatDrivers &now);

struct StatsFile {
    enum class Status : std::uint8_t { good, damaged, newer };
    Status status{Status::good};
    StatDrivers drivers;
    std::array<std::shared_ptr<const DriverHistory>, 8> histories{};
    std::vector<StatUnclaimed> unclaimed;
    std::vector<std::string> commits; // the last ones, oldest first
};
[[nodiscard]] std::string format_stats(const StatsFile &file);
// Everything is checked before it is used. One bad value rejects the file.
[[nodiscard]] StatsFile parse_stats(std::string_view text);

// What changes the file besides the races.
struct StatsProfile {
    StatDrivers drivers;
    std::array<std::shared_ptr<const DriverHistory>, 8> histories{};
};

// The statistics of one profile. Every write takes a lock, reads the file
// again and adds to what it finds, so two games cannot undo each other.
class StatsStore {
  public:
    explicit StatsStore(std::filesystem::path path) : path_(std::move(path)) {}
    // Reads the file and finds the history of every driver. New drivers get
    // an empty one. False when the file has to be left alone.
    [[nodiscard]] bool open(const StatDrivers &drivers, std::uint64_t now);
    // Drivers that had no history in the file, and whose name it never saw.
    [[nodiscard]] const std::array<bool, 8> &unknown() const noexcept { return unknown_; }

    // Something a driver did. Kept in memory until it is written.
    void add(std::string_view id, const DriverStats &delta);
    // Join a history without a driver into that of a driver.
    void adopt(std::string_view from, std::string_view into);
    // Writes everything that waits, and the drivers of the profile. Histories
    // that left `profile` since the last call belonged to deleted drivers.
    // False when it could not be written; it stays in memory then.
    bool commit(const StatsProfile &profile);

    // As the driver should see it, with what could not be written yet.
    [[nodiscard]] std::shared_ptr<const DriverHistory> view(const DriverHistory &known) const;
    [[nodiscard]] const StatsFile &file() const noexcept { return file_; }
    // Where a file that could not be read was put aside.
    [[nodiscard]] const std::optional<std::filesystem::path> &damaged() const noexcept {
        return damaged_;
    }
    [[nodiscard]] const std::string &problem() const noexcept { return problem_; }

  private:
    struct Change {
        std::string id;
        DriverStats stats;
    };
    struct Batch {
        std::vector<Change> changes;
        std::vector<std::array<std::string, 2>> adoptions; // from, into
        [[nodiscard]] bool empty() const noexcept { return changes.empty() && adoptions.empty(); }
        void add(std::string_view id, const DriverStats &delta);
    };
    // The present file. Sets a damaged one aside. Nothing for a newer one.
    [[nodiscard]] std::optional<StatsFile> read();
    [[nodiscard]] StatsFile joined(const StatsFile &present, const StatsProfile &profile) const;

    std::filesystem::path path_;
    StatsFile file_; // as last read or written
    bool on_disk_{};
    Batch waiting_;    // never tried
    Batch attempted_;  // the last write failed, but may have reached the disk
    std::string attempt_;
    std::array<bool, 8> unknown_{};
    std::optional<std::filesystem::path> damaged_;
    std::string problem_;
};

// 128 random bits as 32 hexadecimal digits.
[[nodiscard]] std::string new_stats_id();

} // namespace mcr::app

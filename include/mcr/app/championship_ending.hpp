#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/app/intro_playback.hpp"
#include "mcr/formats/asphalt_duell_msd_decoder.hpp"
#include "mcr/simulation/championship_progress.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr::app {

inline constexpr std::size_t championship_ending_resource_id = 359U;

// The container parser already validates MSD0. The word immediately after
// the magic is zero in DAT 359. Dimensions begin at byte 6, ahead of the frame rate.
[[nodiscard]] constexpr bool valid_championship_movie(std::span<const std::byte> header) noexcept {
    const auto timing = intro_timing(header);
    if (timing.frames_per_second != 20U || timing.total_frames != 2079U) return false;
    const auto word = [&](std::size_t offset) {
        return std::to_integer<unsigned>(header[offset]) |
               (std::to_integer<unsigned>(header[offset + 1]) << 8U);
    };
    return word(6) == formats::msd_intro_width && word(8) == formats::msd_intro_height;
}

enum class ChampionshipResolutionAction : std::uint8_t {
    eliminated_human,
    play_terminal_media,
};

struct ChampionshipResolutionStep {
    ChampionshipResolutionAction action{};
    std::uint8_t participant{};
    std::uint8_t driver_slot{frontend_no_player};
    std::uint16_t media_resource{};
};

// The original coordinator handles failed local humans in participant order,
// then requests terminal media for surviving humans in participant order.
// The caller can walk this fixed-size plan in that order and stop after an
// interrupted dialog or media action.
struct ChampionshipResolutionSequence {
    std::array<ChampionshipResolutionStep, 8> steps{};
    std::uint8_t size{};
    std::uint8_t cursor{};
    bool aborted{};

    [[nodiscard]] constexpr bool done() const noexcept { return aborted || cursor >= size; }
    [[nodiscard]] constexpr const ChampionshipResolutionStep *current() const noexcept {
        return done() ? nullptr : &steps[cursor];
    }
    constexpr void acknowledge() noexcept {
        if (!done())
            ++cursor;
    }
    constexpr void abort() noexcept { aborted = true; }
};

// `driver_slots` is indexed by stable participant ID. Failed humans without a
// valid local/profile mapping are omitted, matching the original dialog guard.
[[nodiscard]] ChampionshipResolutionSequence
plan_championship_resolution(const simulation::ChampionshipTransition &transition,
                             const simulation::ChampionshipProgress &progress,
                             const std::array<std::uint8_t, 8> &driver_slots) noexcept;

} // namespace mcr::app

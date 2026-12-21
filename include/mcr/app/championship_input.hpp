#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace mcr::app {

inline constexpr std::size_t championship_local_input_limit = frontend_local_player_limit;
inline constexpr std::uint8_t championship_no_driver = frontend_no_player;
inline constexpr std::int32_t championship_input_sample_period = 6;

// Viewports compact after elimination. Race requests still use the original
// race row, keyboard bindings use the selected profile slot, and a surviving
// player's controller follows their initial local seat throughout the league.
struct ChampionshipLocalInputOwner {
    std::uint8_t race_row{championship_no_driver};
    std::uint8_t profile_slot{championship_no_driver};
    std::uint8_t controller_seat{championship_no_driver};
};

using ChampionshipLocalInputMap =
    std::array<ChampionshipLocalInputOwner, championship_local_input_limit>;
using ChampionshipDriverBindingSet = std::array<std::uint16_t, 9U>;

// Resolve a race row to its original local seat ordinal. A populated map is
// authoritative even when the owner is not row zero. Only sessions with no
// mapped local seats use the ordinary solo row-zero fallback.
[[nodiscard]] inline constexpr std::optional<std::size_t>
championship_local_input_seat(const ChampionshipLocalInputMap &local_inputs,
                              std::size_t race_row) noexcept {
    bool has_local_owner = false;
    for (std::size_t seat = 0U; seat < local_inputs.size(); ++seat) {
        const auto &owner = local_inputs[seat];
        if (owner.race_row == championship_no_driver) continue;
        has_local_owner = true;
        if (owner.race_row != race_row || owner.profile_slot == championship_no_driver) continue;
        if (owner.controller_seat == championship_no_driver) return seat;
        if (owner.controller_seat < local_inputs.size()) return owner.controller_seat;
        return std::nullopt;
    }
    if (!has_local_owner && race_row == 0U) return 0U;
    return std::nullopt;
}

// Use the first living local participant as the race loop's generic player
// state. If every local participant has been eliminated, retain the first
// assigned row so HUD and audio timing do not fall through to CPU row zero.
[[nodiscard]] constexpr std::optional<std::size_t> championship_local_race_row(
    const ChampionshipLocalInputMap& local_inputs, std::size_t race_size,
    std::span<const bool> active_rows = {}) noexcept {
    std::optional<std::size_t> fallback;
    for (const auto& owner : local_inputs) {
        if (owner.race_row == championship_no_driver ||
            owner.profile_slot == championship_no_driver || owner.race_row >= race_size ||
            (!active_rows.empty() && owner.race_row >= active_rows.size()))
            continue;
        const auto row = static_cast<std::size_t>(owner.race_row);
        if (!fallback) fallback = row;
        if (active_rows.empty() || active_rows[row]) return row;
    }
    return fallback;
}

// Inputs are sampled from one shared race tick. Between sample ticks, the
// previous RaceRequest values remain latched, matching the original's
// six-tick sampler cadence.
[[nodiscard]] constexpr bool championship_input_sample_tick(
    std::int32_t shared_tick) noexcept {
    return shared_tick >= 0 &&
           shared_tick % championship_input_sample_period == 0;
}

// Read held SDL scancodes supplied by the platform layer and map each local
// participant's configured driving keys to its mapped race row. Frontend
// binding order is up, left, right, down, extra, rear, front 0, front 1,
// front 2. The button channels follow the existing RaceRequest convention:
// front bits 0..2, extra bit 3, rear bit 4. Invalid/unselected map entries and
// unbound scancode zero are ignored. CPU requests outside the local rows are
// left untouched.
// Returns false without changing requests on ticks between shared samples.
[[nodiscard]] inline bool sample_championship_local_inputs(
    std::int32_t shared_tick,
    std::span<const std::uint16_t> held_scancodes,
    const ChampionshipLocalInputMap& local_inputs,
    std::span<const ChampionshipDriverBindingSet> binding_sets,
    std::span<simulation::RaceRequest> requests) noexcept {
    if (!championship_input_sample_tick(shared_tick)) return false;

    const auto held = [held_scancodes](std::uint16_t scancode) noexcept {
        if (scancode == 0U) return false;
        for (const auto pressed : held_scancodes)
            if (pressed == scancode) return true;
        return false;
    };

    // Array order is original local participant order. Map through to the
    // race row rather than assuming participant ID == race row.
    for (std::size_t participant_id = 0U; participant_id < local_inputs.size();
         ++participant_id) {
        const auto owner = local_inputs[participant_id];
        if (owner.race_row == championship_no_driver ||
            owner.profile_slot == championship_no_driver ||
            static_cast<std::size_t>(owner.race_row) >= requests.size() ||
            static_cast<std::size_t>(owner.profile_slot) >= binding_sets.size())
            continue;

        const auto& bindings = binding_sets[owner.profile_slot];
        const bool up = held(bindings[0U]);
        const bool left = held(bindings[1U]);
        const bool right = held(bindings[2U]);
        const bool down = held(bindings[3U]);
        std::uint32_t buttons{};
        for (std::size_t front = 0U; front < 3U; ++front)
            if (held(bindings[6U + front])) buttons |= 1U << front;
        if (held(bindings[4U])) buttons |= 1U << 3U;
        if (held(bindings[5U])) buttons |= 1U << 4U;

        auto& request = requests[owner.race_row];
        request.input = simulation::original_input_from_drive_keys(left, right, up, down);
        request.input.buttons = buttons;
        request.source = nullptr;
        request.clear_contact = false;
    }
    return true;
}

} // namespace mcr::app

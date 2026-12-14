#pragma once

#include "mcr/app/championship_input.hpp"
#include "mcr/render/race_viewport.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::app {

using ChampionshipViewportTarget = render::NativeRaceViewport;

struct ChampionshipPlayerViewport {
    std::uint8_t race_row{championship_no_driver};
    std::uint8_t local_slot{championship_no_driver};
    ChampionshipViewportTarget target{};
};

struct ChampionshipViewportSet {
    std::array<ChampionshipPlayerViewport, 4U> players{};
    std::size_t count{};
};

// FUN_0041ed10 dispatches on local count. Three and four share the
// four-rectangle branch. Only populated viewports get a camera.
[[nodiscard]] constexpr std::optional<ChampionshipViewportSet>
championship_viewports(const ChampionshipLocalInputMap& local_inputs) noexcept {
    ChampionshipViewportSet result{};
    for (std::size_t slot = 0; slot < local_inputs.size(); ++slot) {
        const auto& owner = local_inputs[slot];
        if (owner.race_row == championship_no_driver) continue;
        if (owner.race_row >= 8U || owner.profile_slot == championship_no_driver ||
            result.count >= result.players.size())
            return std::nullopt;
        for (std::size_t previous = 0; previous < result.count; ++previous) {
            if (result.players[previous].race_row == owner.race_row) return std::nullopt;
        }
        auto& view = result.players[result.count++];
        view.race_row = owner.race_row;
        view.local_slot = static_cast<std::uint8_t>(slot);
    }
    if (result.count == 0U) return std::nullopt;

    const int columns = result.count > 2U ? 2 : 1;
    const int width = 640 / columns;
    const int height = result.count == 1U ? 460 : 220;
    for (std::size_t i = 0; i < result.count; ++i) {
        const int index = static_cast<int>(i);
        const bool upper = result.count > 1U && index < columns;
        const int x = index % columns * width;
        const int y = upper ? 20 : 460 - height;
        result.players[i].target = {x, y, width, height, 20, upper ? 0 : 460, i, result.count};
    }
    return result;
}

} // namespace mcr::app

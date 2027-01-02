// Snow, ice, scorched rock and molten rock: how the ground of the glacial and the volcanic
// circuits looks. Everything follows the original's own snow and volcanic courses, where the
// ground is combed in short strokes along its fall. Snow scatters light evenly and never shines.
// Ice reflects, and the lighting of a night race reads that from `mirror` and `shine`.
#pragma once

#include "kit.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace studio::elements {

struct Snow {
    V lit{.76F, .79F, .85F};    // where the wind packs it
    V hollow{.50F, .59F, .77F}; // where it lies deep
    float drift{1.F};           // height of the ripples
    float strokes{1.F};         // how strongly the wind combed it
    std::uint32_t seed{1};
};
Paint snow(const Snow &look = {});
// The ground of a snow course: combed snow on open land, smooth and lilac beside roads and on the
// shores of lakes, and dark rock with snow in its cracks.
struct Snowfield {
    float light{1.F};
    std::function<float(P2)> rock, smooth; // shares from 0 to 1
    float waves{1.F}, patches{1.F};        // snow in waves, and old snow with bare spots
    std::uint32_t seed{1};
};
Paint snowfield(Snowfield look);
Paint rock_face(float light = 1.F, std::uint32_t seed = 17);
// Trodden snow with dead grass in it: the rough ground beside the roads of snow courses.
Paint rough_snow(float light = 1.F, std::uint32_t seed = 15);
// Snow lies on everything that faces up: `from` no snow, `to` all of it, as the
// height of the surface normal.
Paint capped(Paint below, const Snow &look = {}, float from = .55F, float to = .82F);

// A frozen lake: dashes of white and blue over dark water.
struct Ice {
    V deep{.0065F, .015F, .062F}, middle{.022F, .062F, .22F}, pale{.30F, .44F, .66F};
    float polish{1.F};
    std::uint32_t seed{5};
};
Paint frozen(const Ice &look = {});

// Volcanic ground: black rock that glows in strokes where it ran and in cracks where it lay.
struct Scorch {
    float heat{.5F}; // how much of it glows
    float glow{.5F}; // how strongly, which matters at night
    std::uint32_t seed{21};
};
Paint scorched(const Scorch &look = {});
// Loose cinders beside the road: the rough ground that burns a car. The same on all volcanic
// circuits, so that a driver knows it at once.
Paint embers(float glow = 1.F, std::uint32_t seed = 27);
// Molten rock, bright orange with yellow and dark red in it. `heat` from 0, half set, to 1, a
// flood.
Paint lava(float heat, std::uint32_t seed = 31);
inline constexpr V ember{1.25F, .25F, .03F};

} // namespace studio::elements

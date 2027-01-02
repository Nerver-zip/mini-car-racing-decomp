// What every circuit of the collection needs besides its own scenery: light, paved
// roads with their forks and bridges, barriers, lamps and race furniture.
#pragma once

#include "matter.hpp"
#include "props.hpp"

#include "../classic/roadside.hpp"

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace studio::elements {

using classic::beacon;
using classic::bed_roads;
using classic::lit;

// ---- light ------------------------------------------------------------------

struct Day {
    float azimuth{34}, height{42};
    V sun{2.3F, 2.12F, 1.85F}, zenith{rgb(0x4f6ea3)}, horizon{rgb(0xa9bdd6)};
    float exposure{1.F}, saturation{1.08F}, contrast{1.08F}, bounce{1.F}, bloom{.12F};
    V shadow{.13F, .15F, .24F}; // of cars
};
void daylight(Work &w, const Day &day);

// A night as the lighting of a race shows it. The ground is baked under a brighter
// moon, so that the circuit can be driven without that lighting, and dimmed by it.
struct Night {
    float azimuth{40}, height{36};
    V moon{.12F, .15F, .24F}, zenith{.03F, .05F, .11F}, horizon{.06F, .08F, .16F};
    float exposure{1.14F}, bounce{.34F}, bloom{.28F}, bloom_from{.72F};
    V ambient{.12F, .15F, .24F}, shade{.04F, .05F, .10F}, sky{.17F, .21F, .33F};
    float vehicles{1.15F}, ground{1.28F}, shine{1.1F}, headlights{1.12F}, lamps_on_cars{1.7F};
};
void nightfall(Work &w, const Night &night);

// ---- roads ------------------------------------------------------------------

// A road as the original paints it: dark asphalt with rectangular repairs and old stains, lines
// along both edges, and a kerb in red and white.
struct Pavement {
    V tar{.072F, .074F, .078F};
    V line{.74F, .74F, .70F};
    bool two_lines{};  // at every edge, as on volcanic courses
    float kerbed{1.F}; // share of the edges that have a kerb
    V kerb{.78F, .77F, .74F}, kerb_other{.58F, .020F, .018F};
    Paint apron;              // rough ground beside the road
    V deck{.38F, .40F, .43F}; // of bridges
    float deck_thick{.11F}, pier_step{2.2F}, pier_depth{1.9F};
    float grain{1.F}; // of the asphalt in the light of the cars
};
void pave_roads(Work &w, const Pavement &look);
// As on the volcanic and on the snow courses of the original. `light` dims the snow at night.
Pavement volcanic_road();
Pavement snowy_road(float light = 1.F);

// Dashes, arrows, corner boards, fork signs, start line, grid and everything that lies
// on the road. Returns the places on the main road that carry no lines.
struct Signs {
    V paint{.90F, .86F, .74F}, board{.85F, .62F, .12F}, stripes{.03F, .03F, .035F};
    std::optional<V> arrow{};
    float glow{}, sharp{.36F}, wear{.2F};
    int post{}, rail{}, pale{}, dark{};
    bool centre{true};
    std::vector<Span> skip{};
};
void sign_roads(Work &w, const Signs &look);
// The same with the colours of the original, and with green boards before the bends.
void volcanic_signs(Work &w, const Land &land);
void snowy_signs(Work &w, const Land &land);

// ---- barriers ---------------------------------------------------------------

// The same material for poles and wires, which the headlights pass.
int slim(Work &w, int material);
// Cuts a line where the kind of its places changes.
std::vector<std::pair<int, Line3>> parts_of(const Line3 &line,
                                            const std::function<int(V place)> &kind);
// Whether a barrier stands between the viewer and the road it guards, where it must stay low.
bool before_road(const Track &track, V place);
// Concrete blocks. The side towards the viewer is lower, as it would hide the cars.
void curb_wall(Work &w, const Line3 &line, int concrete, float height, float front_height);
// The barriers of the original along every road: a concrete wall on the far side, with boards of
// sponsors on it in the snow; a low one with posts behind it towards the viewer; open railings on
// bridges and above deep ground. `stone` are the stretches of the main road that have walls of
// field stones. `own` is not 0 where a circuit builds its own barrier. Those lines come back with
// it.
struct Guards {
    int wall{}, low{}, railing{}, stones{};
    bool boards{}, bars{}; // `bars` stand upright in the railings
    bool glow{};           // lamps light the boards
    std::vector<Span> stone{};
    std::function<int(V place)> own{};
};
std::vector<std::pair<int, Line3>> guard_roads(Work &w, const Land &land, const Guards &look);
std::vector<std::pair<int, Line3>> volcanic_guards(Work &w, const Land &land,
                                                   std::vector<Span> stone = {},
                                                   std::function<int(V)> own = {});
std::vector<std::pair<int, Line3>> snowy_guards(Work &w, const Land &land, bool night,
                                                std::vector<Span> stone = {},
                                                std::function<int(V)> own = {});
// Whether a place on a barrier belongs to a bridge.
bool on_bridge(const Track &track, V place);
// Ribs of concrete over the road, which throw bars of shade on it.
void ribs(Work &w, const Road &road, float from, float to, int concrete);
// The same with a roof of corrugated steel, which hides the cars below it for a moment. `light` is
// the light in there.
void gallery(Work &w, const Road &road, float from, float to, int concrete, V light = {});
// Two portals with cables between them that carry a bridge.
void suspend(Work &w, const Road &road, float from, float to, int steel);

// ---- lamps and boards ---------------------------------------------------------

// Street lamps along the roads of a night circuit, and two at every underpass.
void lamps(Work &w, const Land &land, V color, float strength, float spacing,
           std::function<bool(const Road &, float s)> dark = {});

// Free ground beside the roads. Everything that stands there asks for its place, so that
// nothing covers a road, leaves the picture or runs into something else.
struct Want {
    V size{.3F, .3F, .5F}; // half its width, half its depth, and its height
    float turn{};          // from facing right in the picture
    float margin{.3F};     // to the roads
    float sink{.02F};
    float reach{1.6F}; // how far from the wish it may end up
    std::function<bool(P2 seen)> where{};
    std::optional<float> level{}; // stands at this height instead of on the ground
};
class Plot {
  public:
    Plot(const Track &t, const Land &land);
    // The nearest place to (u, v) that suits. Says so if there is none for a thing with a name.
    std::optional<Frame> find(const char *what, P2 wish, const Want &want);
    [[nodiscard]] bool free(P2 p, float radius) const;
    void take(P2 p, float radius) { taken_.push_back({p, radius}); }
    // Whether the picture of the course shows something of this height.
    [[nodiscard]] bool shown(P2 p, float height, float half = 0) const;

  private:
    const Land &land_;
    std::vector<V> roads_; // as seen, with half their width
    std::vector<std::pair<P2, float>> taken_;
};

// ---- small things that the original puts beside its roads -----------------------

// Green boards with an arrow on the straights before the bends.
void way_signs(Work &w, const Land &land, int post);
// What grows and lies on the open ground of the two themes, where `here` allows it.
void burnt_ground(Work &w, const Land &land, Plot &plot, const std::function<bool(P2 seen)> &here);
// Broken rock below the cliffs of a snow course, and a few snowmen near the road.
void snowy_ground(Work &w, const Land &land, Plot &plot, float light,
                  const std::function<float(P2 seen)> &rock,
                  const std::function<bool(P2 seen)> &here);

struct Poster {
    P2 at;
    const char *brand, *tag;
    std::uint32_t back, band;
    AdTheme theme;
};
// Billboards on two posts that face the camera, with lamps of their own at night.
void posters(Work &w, Plot &plot, int post, std::initializer_list<Poster> list, bool lit = false);

// ---- bridges and lava -----------------------------------------------------------

// A bridge of red brick, with walls of it along the road and arches of `bay` below it, one of them
// at `centre`: put that where another road passes. Hand the result to the guards, which then leave
// that stretch out.
std::function<int(V)> viaduct(Work &w, const Land &land, const Road &road, float from, float to,
                              float centre, float bay);
// The light of molten rock at one place of a pool.
void glow_from(Work &w, V p, float strength, float reach);

} // namespace studio::elements

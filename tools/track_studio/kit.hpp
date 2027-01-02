// Shared workshop for all tracks: land, roads, fences, plants, rocks, water,
// surfaces and the start. A track combines these with shapes of its own.
#pragma once

#include "course_file.hpp"
#include "scene.hpp"
#include "track.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace studio {

// Everything about one track while it is made.
struct Work {
    Scene scene;
    Track track;
    Random random{1};
    std::vector<Lamps> lamps;
    int shadow_color{0x404040};
    int detail{56};
    float margin_x{640}, margin_y{330}; // picture around the road, in pixels
    [[nodiscard]] Mesh &mesh() { return scene.mesh; }
};

// ---- surfaces ---------------------------------------------------------------

Paint plain(V color, float variation = .08F, float scale = 9.F);
Paint gloss(V color, float mirror = .05F, float shine = .5F, float size = 60);
Paint glowing(V color, float strength = 3.F, V body = {.02F, .02F, .02F});
Paint metal(V color, float mirror = .35F, float rough = .15F);
Paint planks(V color, float width, float length, float gap = .012F,
             int axis = 0); // along x or y of the texture place
Paint bricks(V color, V mortar, float width, float height, float gap = .1F);
Paint concrete(V color, float joints = 0.F);
Paint rock(V light, V dark, float scale = 1.F);
Paint bark(V color);
Paint leaves(V color, V other, float glow = .25F); // with some light from behind
Paint checks(V a, V b, float size);
Paint glass(V tint, float mirror = .12F);

// Marks on a road. The texture place is (along, to the left, width).
struct Markings {
    V paint{rgb(0xe8e4d8)};
    float edge{.045F}; // of lines beside the road, 0 for none
    float edge_in{.07F}; // distance from the border
    float dash{.35F}, gap{.35F}, centre{.022F}; // centre 0 for none
    V centre_paint{rgb(0xe8e4d8)};
    float wear{.35F};
};
struct Asphalt {
    V color{rgb(0x55565a)};
    float patches{.6F}, cracks{.5F}, grain{1.F};
    Markings marks;
    float shine{0}, mirror{0}; // wet road
};
Paint asphalt(const Asphalt &look);
Paint dirt(V color, V dark, float ruts = 1.F);
Paint painted_line(V color, float wear = .2F, float glow = 0.F);
// Paint that lies on a road. It has no thickness, so it casts no shadow, and the
// road shows a little through it, more where it is worn.
int road_paint(Scene &scene, V color, float wear = .25F, float glow = 0.F);
// The same look as another material, without a shadow.
int on_road(Scene &scene, int material);

// Colour of a line pattern at a place on a road; returns how much paint.
float marking(const Hit &hit, const Markings &marks);

// ---- land -------------------------------------------------------------------

// Ground that meets every road at its height.
class Land {
  public:
    using Base = std::function<float(P2)>;
    Land(const Track &track, Base base, float margin = .25F, float fade = .9F);
    // Roads on bridges do not lift the ground below them.
    Land &skip(const std::string &road) { return skipped_.push_back(road), forget(); }
    Land &skip(const std::string &road, float from, float to) {
        return spans_.push_back({road, {from, to, 0, 0}}), forget();
    }
    [[nodiscard]] float at(P2 p) const;
    // The same from a table, for paint, which asks for it at every eye ray.
    [[nodiscard]] float quick(P2 p) const;
    [[nodiscard]] V normal(P2 p, float step = .05F) const;
    // How high something may stand here, from the ground up, before the camera
    // sees it in front of a road. Large where no road lies behind.
    [[nodiscard]] float room(P2 p) const { return view(p) - at(p); }
    // Keeps the land itself below the roads behind it; on unless switched off.
    Land &open_view(bool on) { return keeps_view_ = on, forget(); }
    // Distance beyond the border of the nearest road or area; negative on it.
    [[nodiscard]] float gap(P2 p, float reach = 4.F) const;
    void lay(Mesh &mesh, int material, P2 low, P2 high, float cell = .06F,
             const std::function<bool(P2)> &keep = {}) const;
    [[nodiscard]] Frame frame(P2 p, float yaw = 0, float scale = 1, float sink = 0) const {
        return place(lift(p, at(p) - sink), yaw, scale);
    }

  private:
    Land &forget() { return table_ = std::make_shared<Table>(), *this; }
    [[nodiscard]] bool passes(const Road &road, float s) const;
    [[nodiscard]] float view(P2 p) const; // the greatest height that hides nothing
    void look();
    const Track &track_;
    bool keeps_view_{true};
    std::vector<float> view_;
    struct Table {
        std::once_flag made;
        std::vector<float> heights;
    };
    std::shared_ptr<Table> table_{std::make_shared<Table>()};
    Base base_;
    float margin_, fade_;
    std::vector<std::string> skipped_;
    std::vector<std::pair<std::string, Span>> spans_;
};

// ---- roads ------------------------------------------------------------------

struct Pave {
    float from{0}, to{-1};
    float lift{0};
    float beyond{0}; // past the outer edge on both sides
    bool shoulders{true}; // with the rough ground beside the road
    float thick{0}; // a slab with sides and an underside, for bridges
};
void pave(Mesh &mesh, const Road &road, int material, const Pave &how = {});
void pave(Mesh &mesh, const Area &area, int material, float thick = 0, float rise = 0);
// A strip painted on a road: `side` is its middle.
void stripe(Mesh &mesh, const Road &road, int material, float from, float to, float side,
            float width, float rise = .003F);

// ---- lines and fences ---------------------------------------------------------

struct Line3 {
    std::vector<V> points;
    bool closed{};
};
Line3 beside(const Wall &wall, float out, float up = 0); // moved away from the road
Line3 beside(const Road &road, float from, float to, float side, float up = 0, float step = .06F);
float length(const Line3 &line);
// Places at even steps, with the local x axis along the line.
void every(const Line3 &line, float step, const std::function<void(const Frame &, int)> &put,
           float start = 0);
// Moves a profile of (out to the right, up) points along a line.
void sweep(Mesh &mesh, const Line3 &line, std::span<const P2> profile, bool round = true,
           bool closed_profile = false);
inline void sweep(Mesh &mesh, const Line3 &line, std::initializer_list<P2> profile,
                  bool round = true, bool closed_profile = false) {
    sweep(mesh, line, std::span(profile.begin(), profile.size()), round, closed_profile);
}
// Sets objects end to end: `straight` gets a frame in the middle of every piece
// that fits within `tolerance` of the line (local x along it, z up) and the
// length; where the line bends more, `bent` gets short steps of `small`.
void line_up(const Line3 &line, float piece, float tolerance,
             const std::function<void(const Frame &, float)> &straight, float small,
             const std::function<void(const Frame &, int)> &bent);

// Whether a place stands between the road and the viewer.
bool near_side(const Road &road, P2 p);
// The same where roads cross: `wall` tells which of them is meant.
bool near_side(const Road &road, const Wall &wall, P2 p);
// Cuts a line where the kind of its places changes.
std::vector<std::pair<int, Line3>> split(const Line3 &line, const std::function<int(P2)> &kind);

// ---- lettering ------------------------------------------------------------------

// Capital letters, digits and . , ! ? - + / : = < > % * ( ) ^ (an arrow up).
bool ink(char c, float x, float y); // x and y from 0 to 1 within the letter
float text_width(const std::string &text, float height);
// Text in the local xy plane of `f`, x to the right and y up. `place` 0 puts
// the start at the origin, .5 the middle, 1 the end. With `thick` it is solid.
void letters(Mesh &mesh, const Frame &f, const std::string &text, float height, int material,
             float place = .5F, float thick = 0);
// An upright plane that is read by someone who looks along `yaw`. The camera
// looks along uv_yaw + pi / 2: signs with that yaw face it squarely.
Frame facing(V foot, float yaw);

void guard_rail(Mesh &mesh, const Line3 &line, int rail, int post, float height = .11F);
void wood_fence(Mesh &mesh, const Line3 &line, int wood, float height = .13F, float spacing = .32F,
                int rails = 2);
void kerb(Mesh &mesh, const Line3 &line, int material, float width = .07F, float height = .03F);
void stone_wall(Mesh &mesh, const Line3 &line, int material, Random &random, float height = .12F,
                float size = .1F);
void rope_fence(Mesh &mesh, const Line3 &line, int post, int rope, float height = .13F,
                float spacing = .4F);
void tyre_wall(Mesh &mesh, const Line3 &line, int tyre, int stripe);

// ---- plants and rocks -----------------------------------------------------------

// Small leaves in a ball or egg. Good from far and near.
void foliage(Mesh &mesh, V centre, V size, int leaves, float leaf, Random &random);
void broadleaf(Mesh &mesh, const Frame &f, int bark, int leaf, float height, Random &random,
               float dense = 1);
void pine(Mesh &mesh, const Frame &f, int bark, int leaf, float height, Random &random,
          int layers = 7);
void palm(Mesh &mesh, const Frame &f, int bark, int leaf, float height, Random &random);
void cactus(Mesh &mesh, const Frame &f, int material, float height, Random &random);
void barrel_cactus(Mesh &mesh, const Frame &f, int material, float radius, Random &random);
void tuft(Mesh &mesh, V foot, int blades, float height, Random &random, float spread = .06F);
void boulder(Mesh &mesh, V centre, V size, Random &random, int detail = 10, float rough = .35F);
// Calls `put` at random places that `fits` accepts, no closer than `apart`.
void scatter(Random &random, int tries, P2 low, P2 high, float apart,
             const std::function<bool(P2)> &fits, const std::function<void(P2)> &put);

// Graphic themes for original late-90s arcade motorsport advertising.
enum class AdTheme { oil, tires, spark, soda, chrono, brakes, stereo, fuel };

// Trackside motorsport hoarding with graphic emblems and original fictional brands.
// The line is its lower edge: on top of a wall that stands in front of it.
void sponsor_hoarding(Work &work, const Line3 &line, float height = .15F, float panel_len = .62F,
                      bool glow = false);
// The same for several lines, which share their looks and the order of the brands.
void sponsor_hoarding(Work &work, std::span<const Line3> lines, float height, float panel_len,
                      bool glow);
// Freestanding twin-post roadside billboard facing `yaw` (default: facing the camera).
void billboard(Work &work, V foot, const std::string &brand, const std::string &tag,
               V background, V stripe_color, V ink_color, int post, float width = .92F,
               float height = .42F, float leg = .28F, float yaw = pi * .75F,
               bool lit_panel = false, AdTheme theme = AdTheme::oil);
// Tall multi-lamp floodlight mast for real-world night venues (grids, yards, docks, quarries).
void floodlight_tower(Work &work, V foot, float yaw, int post, int bulb, V color,
                      float height = 1.45F, float strength = 1.55F, float reach = 5.6F,
                      bool red_beacon = false);

// ---- race furniture ---------------------------------------------------------------

struct Gantry {
    int post{}, board{}, checks{}, lamp{};
    float height{.62F};
    float beyond{.14F}; // outside the road
};
// The arch over the start line with the four lamps of the countdown.
void start_gantry(Work &work, const Gantry &look);
// The line itself, and places for the cars.
void start_marks(Work &work, int white, int checks);
void finish_line(Work &work, int white, int checks);
// Lights where the game draws its countdown; for starts without an arch.
void lamp_row(Work &work, V first, V step, int box, int count = 4);
// Arrows for every booster and marks for everything else that lies on the road.
// With `splashes`, oil and glue look as in the original: pointed splashes with a dark rim.
void paint_records(Work &work, bool splashes = false);
void chevrons(Mesh &mesh, const Road &road, float s, float side, int material, float size = .16F,
              int count = 3, float step = .2F);

int checker(Work &work, float size = .0625F);
// A sign with a chevron pattern for the outside of a sharp bend.
void bend_signs(Work &work, const Road &road, float from, float to, int side, int board, int post,
                float out = .22F, float step = .5F, float size = 1);

// Lines that show the way at speed, as on the roads of the original: thin dashes
// in the middle that become one line through a bend, and a line along each edge.
// A material below 0 leaves its lines out.
struct Lane {
    int centre{-1}, edge{-1};
    float dash{.2F}, gap{.24F}, width{.026F};
    float edge_width{.024F}, edge_in{.07F};
    std::vector<Span> skip{}; // places without lines
    float rise{.0045F};
};
void lane(Work &work, const Road &road, const Lane &look);
// The bends of a road that are sharper than `sharp`, each with its side: the
// outside is to the left for 1 and to the right for -1.
struct Bend {
    float from{}, to{};
    int outside{};
};
std::vector<Bend> bends(const Road &road, float sharp = .36F, float turn = .7F);
// An arrow in the middle of a lane, `middle` to the left of the road's own: `turn`
// is 1 to the left and -1 to the right.
void lane_arrow(Mesh &mesh, const Road &road, int material, float at, float middle, float turn,
                float rise = .005F);
// Shows every such bend: on the straight before it an arrow in each lane, never on
// the line between them, and boards with chevrons along its outside, where they
// hide nothing.
struct Guide {
    int arrow{-1}, board{-1}, post{-1};
    float sharp{.36F};
    float before{.6F}; // of the arrows
    std::vector<Span> skip{};
    float rise{.005F};
};
void guide(Work &work, const Road &road, const Guide &look);
// The usual paint of chevron boards.
int chevron_board(Work &work, V color, V stripes);
// All of it at once: dashes, lines at the edges, arrows and boards.
struct Marks {
    V paint{.86F, .85F, .8F};
    std::optional<V> arrow{}; // as the paint if none
    V board{.85F, .62F, .09F}, stripes{.03F, .03F, .035F};
    bool centre{true}, edges{false}, boards{true};
    float wear{.25F}, glow{};
    float sharp{.36F};
    std::vector<Span> skip{};
    float rise{.0045F};
};
void mark(Work &work, const Road &road, int post, const Marks &look = {});

// ---- light ----------------------------------------------------------------------------

void sun(Scene &scene, float azimuth, float height, V color, V zenith, V horizon,
         float softness = .02F);
void lamp_post(Work &work, V foot, float yaw, int metal, int bulb, V color, float strength,
               float height = .8F, float reach = 3.2F);

// A lit tube along a line, with lamps every `step` that colour what is near.
void neon(Work &work, const Line3 &line, V color, float strength = .5F, float radius = .012F,
          float step = .7F, float reach = 1.8F);

} // namespace studio

// Roads as the game's physics needs them: where a car can drive, where walls
// stand, and which lines make up the route.
#pragma once

#include "mesh.hpp"

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace studio {

struct Knot {
    float x{}, y{}, z{};
    float w{1.F}; // full width of the road
    float r{.8F}; // corner radius, for Path::corners
};

// How a road rises. A car rests on one point and leaves the ground wherever the
// slope falls away faster than it can follow, so a road needs even slopes: in a
// bend that climbs, it must lean the way a plane would.
struct Grade {
    float hold{.12F}; // how firmly heights keep to the drawing
    float upright{.04F}; // how firmly the road stays level from side to side
    struct Keep {
        P2 p;
        float reach{};
    };
    float floor{-1e9F}; // the road never sinks below this height
    std::vector<Keep> keep{}; // places that stay exactly as drawn, such as jumps
};

// A curve through the world with a height and a width.
class Path {
  public:
    // A smooth curve through all knots.
    static Path smooth(std::vector<Knot> knots, bool closed, float ease = .5F);
    // Straight lines with round corners.
    static Path corners(std::vector<Knot> knots, bool closed, float ease = .5F);
    // Any finely stepped points; x, y, z and w count.
    static Path points(std::vector<Knot> dense, bool closed, float ease = 0.F);
    // The same way with even slopes. Where it crosses itself, the heights stay.
    [[nodiscard]] Path graded(const Grade &grade = {}) const;
    // The same way, level with `other` wherever both cover the same ground, so
    // that no step remains where a branch leaves it.
    [[nodiscard]] Path joined(const Path &other) const;

    struct Place {
        V p;
        P2 way; // unit direction of travel
        float width{};
        float bend{}; // 1 / radius, positive to the left
        float climb{};
        float bank{}; // rise per unit to the left
        float s{};
        [[nodiscard]] P2 left() const { return left_of(way); }
        [[nodiscard]] V beside(float side, float up = 0.F) const { // positive to the left
            return {p.x + left().x * side, p.y + left().y * side,
                    p.z + up + bank * std::clamp(side, -1.2F, 1.2F)};
        }
        [[nodiscard]] float yaw() const { return std::atan2(way.y, way.x); }
        [[nodiscard]] Frame frame(float side = 0.F, float up = 0.F) const {
            return studio::place(beside(side, up), yaw());
        }
    };
    [[nodiscard]] Place at(float s) const;
    [[nodiscard]] float length() const { return length_; }
    [[nodiscard]] bool closed() const { return closed_; }

    struct Near {
        float s{}, side{}, distance{1e9F}; // distance to the middle line
        float z{}, width{};
    };
    // The nearest place no further than `reach` from the middle line. With
    // `z`, places at about that height win over others.
    [[nodiscard]] Near nearest(P2 p, float reach = 3.F, const float *z = nullptr) const;
    // Distance along the path of the place nearest to a point.
    [[nodiscard]] float where(P2 p) const { return nearest(p, 200.F).s; }

  private:
    struct Dot {
        V p;
        float w, s;
        P2 way;
        float bank{};
    };
    void finish(std::vector<Knot> dense, bool closed, float ease);
    std::vector<Dot> dots_;
    float length_{};
    bool closed_{};
    std::vector<std::vector<int>> grid_;
    static constexpr float cell_ = .5F;
    static constexpr int cells_ = 200;
};

struct Span {
    float from{}, to{}, value{}, ease{};
};
// A value along a path: a base with spans that replace it.
class Along {
  public:
    explicit Along(float base = 0.F) : base_(base) {}
    void set(float from, float to, float value, float ease = 0.F) {
        spans_.push_back({from, to, value, ease});
    }
    void base(float value) { base_ = value; }
    // Spans may run past the end of a closed path of this length.
    [[nodiscard]] float at(float s, float length) const;
    [[nodiscard]] const std::vector<Span> &spans() const { return spans_; }

  private:
    float base_;
    std::vector<Span> spans_;
};

enum class Edge { open, wall };

struct Road {
    std::string name;
    Path path;
    float from{}, to{}; // the part that exists; all of it by default
    Along level; // 1 on a bridge, which does not lift the land below it
    Along gap; // 1 where there is no road
    Along open_left, open_right; // 1 where nothing stops a car at the edge
    Along extra_left, extra_right; // rough ground beside the road
    Along rough; // 1 where the road itself is rough
    Along surface; // special surface number, 0 for none
    Along bank; // rise per unit towards the left, besides that of the path
    // Filled by Track::build. 1 where the road passes in front of another one,
    // as the viewer sees it, or above it: cars there show over what lies behind.
    Along layer;
    bool open_ends{true};
    bool no_deck{}; // areas are the ground, the road only shows the way
    int extra_surface{}; // special surface of the ground beside

    explicit Road(std::string name, Path way)
        : name(std::move(name)), path(std::move(way)), to(path.length()) {}
    [[nodiscard]] float half(float s, int side) const { // with the rough ground
        return path.at(s).width / 2 + (side > 0 ? extra_left : extra_right).at(s, path.length());
    }
    [[nodiscard]] V edge(float s, int side) const; // outer edge
    [[nodiscard]] V on(float s, float side, float up = 0.F) const;
    [[nodiscard]] bool exists(float s) const;
    [[nodiscard]] float limit(float s) const; // wraps a closed path
};

// A level or sloped surface of any outline, with holes.
struct Area {
    std::string name;
    std::vector<P2> outline;
    std::vector<std::vector<P2>> holes;
    std::function<float(P2)> z;
    int level{}; // like that of a road; `build` finds the layer
    int layer{};
    bool rough{};
    int surface{};
    bool walls{true};
    float grain{1.5F}; // largest step along an edge
    float reach{}; // areas that only touch are joined within this distance
};

struct Face {
    std::array<int, 3> v;
    std::array<int, 3> beside; // face across each edge, -1 for a wall
    int level{}, flags{};
};
struct Line {
    V a, b; // left to right in the direction of travel
    int kind{}, checkpoint{};
    float left{}; // route that remains
};
// The records of the original game. Its volcanic courses use `magma` (20 damage) and its snow
// courses `ice` (the car spins), and no other course has either.
enum class Thing { oil = 0, glue = 1, magma = 2, booster = 3, brake = 4, ice = 5 };
struct Record {
    Thing thing{};
    V p, way;
    int level{};
};

struct Wall {
    std::vector<V> points; // the road is on the left
    bool closed{};
    int level{};
};

// Special surfaces of the experimental league, kept in bits that the original
// game leaves empty.
enum Surface { surface_none = 0, surface_ice = 1, surface_mud = 2, surface_grip = 3 };

class Track {
  public:
    std::deque<Road> roads; // references stay valid while more are added
    std::vector<Area> areas;
    std::size_t main{};
    float start{}; // place of the start line on the main road
    float finish{-1}; // for a track with two ends
    int laps{1};
    std::vector<float> checkpoints; // places on the main road
    struct Branch {
        std::size_t road;
        float leaves, returns; // on the main road
        std::vector<Span> no_lines{}; // places on the branch where no car may return
    };
    std::vector<Branch> branches;
    std::vector<Record> records;
    float line_step{.6F};
    std::vector<Span> no_lines; // places on the main road where no car may return
    // Places on the main road made to throw cars into the air, besides gaps.
    std::vector<Span> airs;
    // Whether a car is meant to fly at a place: near a gap or in one of `airs`.
    [[nodiscard]] bool flight(const Road &road, float s) const;
    [[nodiscard]] bool flight(V p) const;
    bool route_minimap{}; // Draw the route as a stroke instead of filling the road footprint.
    int theme{4};
    float extent{15};
    std::function<float(P2)> fall; // height at which a falling car is lost
    // Moves a car that crosses it, along the view, so that nothing shows.
    struct Seam {
        P2 a, b; // crossed from the right of a to b
        V move;
        float z{};
    };
    std::vector<Seam> seams;
    // The main road has two ends, but a seam leads from the last to the first:
    // laps go on. It must run a little past the seam.
    bool joined{};
    float joint{}; // place of the seam on the main road, near its end
    [[nodiscard]] bool loops() const { return finish < 0 && (joined || route().path.closed()); }
    [[nodiscard]] float lap() const { return joined ? joint : route().path.length(); }
    // Any distance as one that lies on the main road.
    [[nodiscard]] float onto(float s) const {
        return joined ? s - std::floor(s / joint) * joint : s;
    }

    Road &road(std::string name, Path path) {
        roads.emplace_back(std::move(name), std::move(path));
        return roads.back();
    }
    [[nodiscard]] Road &route() { return roads[main]; }
    [[nodiscard]] const Road &route() const { return roads[main]; }

    // `s` on the main road; `side` to the left.
    void boosters(const Road &on, float s, float side = 0.F, int count = 3, bool brake = false);
    void thing(const Road &on, Thing kind, float s, float side);

    // Fills the results below.
    void build();
    std::vector<V> vertices;
    std::vector<Face> faces;
    // Places where three roads lie behind each other: two layers cannot show that.
    std::vector<V> stacks;
    std::vector<Wall> walls;
    std::vector<Line> lines;
    std::array<V, 8> grid;
    std::array<float, 8> grid_yaw{};
    int required{};

    // Height of the drivable surface at a place, near `z` if there are several.
    struct Floor {
        float z{};
        int level{}, face{-1};
    };
    [[nodiscard]] std::vector<Floor> floors(P2 p) const;
    [[nodiscard]] bool drivable(P2 p, float z, int but = -1, float tolerance = .07F) const;

  private:
    struct Sheet {
        std::vector<V> v;
        std::vector<Face> f;
        std::vector<std::array<bool, 3>> open; // edges the author opened
        std::vector<std::array<P2, 3>> corners;
    };
    [[nodiscard]] bool can_return(V left, V right) const; // and go on from this line
    void check_returns() const;
    void raise(); // vertices, faces and walls from roads and areas
    void arrange(); // layers, from what the viewer sees
    void lay(const Road &road, Sheet &sheet, int number) const;
    void lay(const Area &area, Sheet &sheet, int number) const;
    [[nodiscard]] bool covers(int sheet, P2 p, float z, float tolerance) const;
    void draw_lines();
    std::vector<int> sheets_; // the road or area of every face
    std::vector<std::vector<int>> cells_;
    static constexpr float cell_ = .5F;
    static constexpr int side_ = 200;
};

} // namespace studio

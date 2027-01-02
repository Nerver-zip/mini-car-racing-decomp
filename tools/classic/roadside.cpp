#include "roadside.hpp"

#include "circuits.hpp"

#include <algorithm>
#include <ranges>
#include <stdexcept>

namespace studio::classic {

int lit(Work &w, int color, float strength) {
    return w.scene.add(glowing(rgb(color), strength, rgb(color) * .15F));
}

void grid_marks(Work &w, int rail, int pale, int dark, int post, bool thin_arch) {
    auto &t = w.track;
    const auto &road = t.route();
    auto &m = w.mesh();
    const auto start = road.path.at(t.start);
    const int far = to_uv(start.left()).y >= 0.F ? 1 : -1;
    // Pure E/W roads show an overhead arch edge-on; use a camera-facing truss tower there.
    const bool end_on = std::abs(to_uv(start.way).x) > .92F;
    const int timing = checker(w);
    w.scene.materials.at(static_cast<std::size_t>(timing)).thin = thin_arch;
    if (!end_on) {
        // Proper illuminated start gantry arch over E/W and diagonal grids.
        start_gantry(
            w, {.post = post, .board = rail, .checks = timing, .lamp = dark, .height = .50F});
        w.scene.lights.push_back({start.beside(0, .55F), rgb(0xffe0b0) * .55F, 3.2F, .04F});
    } else {
        // On N/S grids an end-on gantry would stack its lamps; build a tall
        // cantilevered steel truss signal tower facing the camera cleanly.
        const float side = static_cast<float>(far) * (road.half(t.start, far) + .42F);
        const auto f = place(road.on(t.start, side), uv_yaw);
        m.use(post);
        for (float x : {-.22F, .22F}) {
            m.box(f, {x - .022F, -.03F, -.22F}, {x + .022F, .03F, .38F});
            m.rod(f.at({x, 0, .05F}), f.at({-x, 0, .28F}), .01F, 5);
        }
        m.use(rail).box(f, {-.30F, -.04F, .10F}, {.30F, .04F, .37F});
        m.use(dark).box(f, {-.26F, -.065F, .13F}, {.26F, -.03F, .34F});
        lamp_row(w, f.at({-.166F, -.085F, .21F}), f.dir({.11F, 0, 0}), dark);
        w.scene.lights.push_back({f.at({0, -.25F, .42F}), rgb(0xffe0b0) * .48F, 2.8F, .04F});
    }
    stripe(m, road, on_road(w.scene, timing), t.start - .072F, t.start + .072F, 0.F, start.width);
    for (int i = 0; i < places; ++i) {
        const auto [s, side] = grid(t, i);
        const auto stem = road.path.at(s);
        const auto p = seated(t, {s, side});
        for (float x : {-.37F, .09F}) {
            for (float y : {-.13F, .13F}) {
                const auto corner = flat(p) + stem.way * x + stem.left() * y;
                if (t.floors(corner).empty() || road.path.nearest(corner).distance >
                                                  stem.width * .5F - .035F)
                    throw std::runtime_error("night grid exceeds pavement");
            }
        }
        stripe(m, road, pale, s - .014F, s + .006F, side, .218F);
        for (float y : {side - .10F, side + .10F})
            stripe(m, road, pale, s - .11F, s, y, .018F);
    }
}

bool footprint_clear(const Land &land, const Frame &f, float hx, float hy, float top_z,
                     float margin) {
    for (const float x : {-hx, 0.F, hx})
        for (const float y : {-hy, 0.F, hy}) {
            const P2 q = flat(f.at({x, y, 0.F}));
            if (land.gap(q) < margin || land.room(q) < top_z) return false;
        }
    return true;
}

void beacon(Scene &s, V at, V color, float strength, float reach, float hz, float depth,
            const char *tag, int layer) {
    s.lights.push_back({at, color * (strength * (1.F - depth)), reach, .03F});
    s.dynamic_lighting.extra.push_back({.position = at,
                                        .color = color,
                                        .intensity = strength * depth,
                                        .range = reach,
                                        .affects_ground = true,
                                        .affects_vehicles = true,
                                        .layer = layer,
                                        .pulse_hz = hz,
                                        .pulse_depth = 1.F,
                                        .tag = tag});
}

// Collision layers split a wall at the entrance and exit of a bridge.
// Follow the matching endpoints before sweeping its visible profile.
std::vector<Line3> wall_lines(const Track &track) {
    std::vector<Wall> pending = track.walls;
    std::vector<Line3> lines;
    // A fork places successive ends a few centimetres apart on either side
    // of the joint. Stitch those ends in travel order, across layers too.
    constexpr float joint = .22F;
    while (!pending.empty()) {
        Wall wall = std::move(pending.back());
        pending.pop_back();
        while (!wall.closed) {
            auto next = pending.end();
            float nearest = joint;
            for (auto part = pending.begin(); part != pending.end(); ++part) {
                if (part->closed) continue;
                const float gap = length(wall.points.back() - part->points.front());
                if (gap < nearest) {
                    next = part;
                    nearest = gap;
                }
            }
            if (next == pending.end()) {
                const float gap = length(wall.points.front() - wall.points.back());
                if (wall.points.size() > 2 && gap < joint) {
                    if (gap < .001F) wall.points.pop_back();
                    wall.closed = true;
                }
                break;
            }
            const auto first = next->points.begin() + (nearest < .001F ? 1 : 0);
            wall.points.insert(wall.points.end(), first, next->points.end());
            pending.erase(next);
        }
        lines.push_back(beside(wall, .012F));
    }
    return lines;
}

// Both meshes cover the same flat patch at a junction. Use the interior of
// their union for the asphalt and stripe only its exposed boundary.
V pavement(const Road &road, V point) {
    const auto near = road.path.nearest(flat(point), 2.F, &point.z);
    if (near.distance > 1.5F || std::abs(point.z - near.z) > .04F ||
        near.distance > std::abs(near.side) + .015F)
        return {0, 2.F, 0};
    return {near.s, near.side, near.width};
}

// Keep the terrain cell cleanly below road shoulders and open under bridges.
void bed_roads(Mesh &m, const Track &t) {
    for (auto &vertex : m.vertices) {
        const auto p = flat(vertex.p);
        constexpr float bed = 0.F;
        for (const auto &piece : t.roads) {
            auto near = piece.path.nearest(p, 2.1F);
            if (near.distance > 1.58F) continue;
            if (near.z > .40F) {
                const auto low = piece.path.nearest(p, 2.2F, &bed);
                if (low.distance < low.width * .5F + .50F && low.z + .32F < near.z)
                    near = low;
            }
            const int side = near.side >= 0.F ? 1 : -1;
            const float half = piece.half(near.s, side);
            const float verge = near.distance - half;
            if (verge > .47F) continue;
            const auto place = piece.path.at(near.s);
            const float raised = smooth(.2F, .95F, place.p.z) *
                                 (piece.level.at(near.s, piece.path.length()) > .5F ? 1.F : 0.F);
            const float rim = piece.on(near.s, std::clamp(near.side, -half, half)).z;
            const float ceiling = mix(rim - .085F, std::min(rim - .38F, -.24F), raised);
            vertex.p.z = std::min(vertex.p.z, ceiling + 1.2F * smooth(.25F, .47F, verge));
        }
    }
}

} // namespace studio::classic

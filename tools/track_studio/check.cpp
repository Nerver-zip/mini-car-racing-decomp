#include "check.hpp"
#include "catalogue.hpp"
#include "screen.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cstdio>
#include <stdexcept>
#include <variant>

namespace studio {

std::size_t most_faces(const mcr::simulation::CourseCollisionWorld &world, float extent) {
    std::size_t most = 0;
    std::vector<std::uint32_t> found;
    for (float y = -extent; y < extent; y += .2F)
        for (float x = -extent; x < extent; x += .2F) {
            world.collect_faces(x - .2F, y - .2F, x + .2F, y + .2F, found);
            most = std::max(most, found.size());
        }
    if (most >= 380)
        throw std::runtime_error("too many faces in one place: " + std::to_string(most));
    return most;
}

std::vector<std::string> hidden_stretches(const Track &track, const Scene &scene,
                                          const Tracer &tracer, float most) {
    constexpr float step = .05F, roof = .07F;
    const auto solid = solid_only(scene);
    const V viewer = unit(Camera::direction() * -1.F);
    std::vector<std::string> all;
    for (const Road &road : track.roads) {
        // Every line on its own: a car that keeps to one side does not see the gaps of the others.
        float longest = most + step, place = -1;
        for (const float side : {-.25F, 0.F, .25F}) {
            float from = road.from;
            for (float s = road.from; s < road.to + step; s += step) {
                if (s < road.to && road.exists(s) &&
                    tracer.first({road.on(s, side, roof), viewer}, .02F, 1e9F, &solid).any())
                    continue;
                if (s - from > longest) longest = s - from, place = (from + s) / 2;
                from = s;
            }
        }
        if (place < 0) continue;
        const P2 q = to_uv(flat(road.path.at(place).p));
        std::array<char, 128> line{};
        std::snprintf(line.data(), line.size(), "%s hides a car for %.2f units at u %.2f v %.2f",
                      road.name.c_str(), static_cast<double>(longest - step),
                      static_cast<double>(q.x), static_cast<double>(q.y));
        all.emplace_back(line.data());
    }
    return all;
}

Flyby closest_flyby(const Track &track, const Road &road) {
    Flyby best;
    const Path &path = road.path;
    const auto on = [&](float s) { return path.at(path.closed() ? std::fmod(s, path.length()) : s); };
    // From every place, at every speed up to that of a fast car behind a booster.
    for (const float speed : {3.5F, 5.5F, 7.F, 8.F})
        for (float s = road.from; s < road.to; s += .1F) {
            const auto start = on(s);
            for (float time = .01F; time < 2.5F; time += .01F) {
                if (!path.closed() && s + speed * time > road.to) break;
                const auto below = on(s + speed * time);
                const V car = lift(flat(below.p), start.p.z + speed * start.climb * time -
                                                      1.5F * time * time);
                // It lands, or the road turns away from under it.
                if (car.z < below.p.z - (time < .12F ? .003F : 0.F)) break;
                if (dot(below.way, start.way) < .93F) break;
                for (const auto &floor : track.floors(flat(car)))
                    if (std::abs(floor.z - below.p.z) > .25F &&
                        std::abs(floor.z - car.z) < best.gap)
                        best = {std::abs(floor.z - car.z), speed, car};
            }
        }
    return best;
}

Overpasses overpasses(const mcr::simulation::CourseCollisionWorld &world,
                      std::span<const std::byte> course) {
    const Screen screen(course);
    Mesh mesh;
    std::vector<std::array<V, 3>> corners;
    for (const auto &face : world.faces()) {
        std::array<std::uint32_t, 3> v{};
        std::array<V, 3> p{};
        for (std::size_t i = 0; i < 3; ++i) {
            const auto &q = world.vertices()[static_cast<std::size_t>(face.vertices[i])];
            p[i] = {q.x, q.y, q.z}, v[i] = mesh.vertex(p[i], {0, 0, 1}, {});
        }
        mesh.face(v[0], v[1], v[2]), corners.push_back(p);
    }
    const Tracer floors(mesh);
    const V away = Camera::direction(), across{.7071F, .7071F, 0};
    Overpasses all;
    for (std::size_t f = 0; f < corners.size(); ++f) {
        const auto &[a, b, c] = corners[f];
        const int layer = world.faces()[f].layer;
        const int steps = std::max(
            1, static_cast<int>(std::max({length(b - a), length(c - a), length(c - b)}) / .12F));
        for (int i = 0; i < steps; ++i)
            for (int j = 0; i + j < steps; ++j) {
                const float u = (static_cast<float>(i) + .33F) / static_cast<float>(steps),
                            w = (static_cast<float>(j) + .33F) / static_cast<float>(steps);
                const V p = a * (1 - u - w) + b * u + c * w + V{0, 0, .06F};
                // Well inside the other road, not at its edge.
                const auto inside = [&](V at, V way) {
                    for (const V side : {V{}, across * .14F, across * -.14F, V{0, 0, .05F}})
                        if (!floors.first({at + side, way}, .3F, 1e9F).any()) return false;
                    return true;
                };
                const auto meets = [&](V way) { return inside(p, way); };
                if (meets(away * -1.F)) {
                    // The middle of a car, its wheels and its roof.
                    bool whole = screen.hides(p, layer);
                    for (const V &part : {V{.09F, 0, -.05F}, V{-.09F, 0, -.05F}, V{0, .09F, -.05F},
                                          V{0, -.09F, -.05F}, V{.09F, 0, .06F}, V{-.09F, 0, .06F},
                                          V{0, .09F, .06F}, V{0, -.09F, .06F}})
                        whole &= screen.hides(p + part, layer) || !inside(p + part, away * -1.F);
                    ++all.under, all.shown += !whole;
                } else if (!floors.first({p, away * -1.F}, .3F, 1e9F).any() && meets(away)) {
                    ++all.over, all.lost += screen.hides(p, layer);
                }
            }
    }
    return all;
}

std::vector<std::string> obstacles(const Track &track, const Scene &scene, const Tracer &tracer) {
    constexpr float step = .08F, roof = .13F, above = .035F, border = .13F;
    const auto solid = solid_only(scene);
    // A barrier stops cars, so what stands at one is no surprise, as where roads part.
    const auto at_barrier = [&](V p) {
        for (const Wall &wall : track.walls)
            for (std::size_t i = 0; i + (wall.closed ? 0 : 1) < wall.points.size(); ++i) {
                const V a = wall.points[i], d = wall.points[(i + 1) % wall.points.size()] - a;
                const float t = clamp01(dot(p - a, d) / std::max(1e-6F, dot(d, d)));
                const V away = p - a - d * t;
                if (std::abs(away.z) < .3F && studio::length(flat(away)) < .26F) return true;
            }
        return false;
    };
    std::vector<std::string> all;
    for (const Road &road : track.roads) {
        int hits = 0, quiet = 0;
        float most = 0;
        V place;
        const auto finish = [&] {
            if (hits > 3 && most > .06F) { // not a pebble, nor the thickness of a ruler
                const P2 q = to_uv(flat(place));
                std::array<char, 128> line{};
                std::snprintf(line.data(), line.size(),
                              "%s at u %.2f v %.2f: %d places, up to %.2f high", road.name.c_str(),
                              static_cast<double>(q.x), static_cast<double>(q.y), hits,
                              static_cast<double>(most));
                all.emplace_back(line.data());
            }
            hits = 0, most = 0;
        };
        for (float s = road.from; s < road.to; s += step) {
            bool any = false;
            const float half = road.path.at(s).width / 2 - border, next = s + step,
                        inner = half - .1F;
            const auto found = [&](V at, float height) {
                if (at_barrier(at)) return;
                if (!hits) place = at;
                any = true, ++hits, most = std::max(most, height);
            };
            const auto between = [&](V a, V b) {
                return tracer.first({a, unit(b - a)}, 0, length(b - a), &solid).any();
            };
            for (float side = -half; road.exists(s) && side <= half; side += .06F) {
                // From above: what covers the road.
                const V top = road.on(s, side, roof);
                const auto hit = tracer.first({top, {0, 0, -1}}, 0, roof - above, &solid);
                if (hit.any()) found(top, roof - hit.distance);
                // Along it: what stands on it, also when it is higher than a car.
                for (const float up : {.07F, .11F})
                    if (std::abs(side) < inner && road.exists(next) && next < road.to &&
                        between(road.on(s, side, up), road.on(next, side, up)))
                        found(top, up);
            }
            for (const float up : {.07F, .11F}) // and across
                if (road.exists(s) && between(road.on(s, -inner, up), road.on(s, inner, up)))
                    found(road.on(s, 0, up), up);
            quiet = any ? 0 : quiet + 1;
            if (quiet == 4) finish();
        }
        finish();
    }
    return all;
}

void check_course(std::span<const std::byte> course, const Rgb8 &picture,
                  const Coverage &coverage) {
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(course);
    const auto *payload = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!payload) {
        const auto &e = std::get<mcr::formats::AsphaltDuellCourseError>(decoded);
        throw std::runtime_error("the game cannot read this course: error " +
                                 std::to_string(static_cast<int>(e.code)) + " at " +
                                 std::to_string(e.offset));
    }
    if (!payload->has_face_grid || !payload->has_checkpoint_tail)
        throw std::runtime_error("the course has no faces or lines");
    if (!mcr::render::decode_native_visibility_map(course))
        throw std::runtime_error("the game cannot read the hidden places");
    if (!mcr::formats::decode_course_minimap_mask(payload->minimap_rle_bytes()))
        throw std::runtime_error("the game cannot read the small map");
    const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(*payload);
    const std::size_t most = most_faces(world, payload->world_half_extent());
    const auto roads = overpasses(world, course);
    std::printf("overpasses: a car shows at %d of %d places below, vanishes at %d of %d above\n",
                roads.shown, roads.under, roads.lost, roads.over);
    if (!roads.good()) throw std::runtime_error("cars show through an overpass");
    mcr::hd::CourseArt art(*payload, course);
    double error = 0, count = 0;
    for (int y = 0; y < coverage.height; y += 3)
        for (int x = 0; x < coverage.width; x += 7) {
            if (!coverage.at(x, y)) continue;
            const auto tile = art.decode({x * 16, y * 16, 16, 16}, mcr::hd::CourseColors::game);
            for (int i = 0; i < 256; ++i)
                for (int c = 0; c < 3; ++c) {
                    const auto at = (static_cast<std::size_t>(y * 16 + i / 16) *
                                         static_cast<std::size_t>(picture.width) +
                                     static_cast<std::size_t>(x * 16 + i % 16)) *
                                        3 +
                                    static_cast<std::size_t>(c);
                    const double d =
                        static_cast<double>(tile.rgb[static_cast<std::size_t>(i * 3 + c)]) -
                        picture.rgb[at];
                    error += d * d, ++count;
                }
        }
    std::printf("read back: %.1f dB, at most %zu faces around a car\n",
                10 * std::log10(65025 / std::max(1e-6, error / count)), most);
}

} // namespace studio

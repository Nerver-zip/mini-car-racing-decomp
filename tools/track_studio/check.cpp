#include "check.hpp"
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

#include "check.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cstdio>
#include <stdexcept>
#include <variant>

namespace studio {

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
    // No more faces around a car than one query returns.
    const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(*payload);
    std::size_t most = 0;
    std::vector<std::uint32_t> found;
    const float extent = payload->world_half_extent();
    for (float y = -extent; y < extent; y += .4F)
        for (float x = -extent; x < extent; x += .4F) {
            world.collect_faces(x - .2F, y - .2F, x + .2F, y + .2F, found);
            most = std::max(most, found.size());
        }
    if (most >= 380)
        throw std::runtime_error("too many faces in one place: " + std::to_string(most));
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

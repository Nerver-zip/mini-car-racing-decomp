#include "course.hpp"

#include "mcr/platform/files.hpp"
#include "mcr/render/asphalt_duell_tile_renderer.hpp"

#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace mcr::app::race {

namespace {

constexpr std::array<std::uint32_t, 3U> observed_rgb565_masks{0xf800U, 0x07e0U, 0x001fU};
[[nodiscard]] render::AsphaltDuellPixelFormatFields pixel_format_fields() {
    const auto result = render::make_asphalt_duell_pixel_format_fields(observed_rgb565_masks);
    const auto *fields = std::get_if<render::AsphaltDuellPixelFormatFields>(&result);
    if (fields == nullptr) throw std::runtime_error("captured RGB565 masks were rejected");
    return *fields;
}

} // namespace

render::AsphaltDuellCourseTileMapImage
render_course_raster_at(const formats::AsphaltDuellCoursePayloadView &payload,
                        std::array<std::int32_t, 2U> camera,
                        render::AsphaltDuellCourseTileMapRenderCache &cache,
                        std::size_t width, std::size_t height) {
    const auto rendered = render::render_asphalt_duell_course_tile_map_rgb565(
        payload, pixel_format_fields(), {width, height, camera[0], camera[1], 0U}, cache);
    const auto *raster = std::get_if<render::AsphaltDuellCourseTileMapImage>(&rendered);
    if (raster == nullptr) {
        const auto &error = std::get<render::AsphaltDuellCourseTileMapError>(rendered);
        throw std::runtime_error("course raster failed at row " + std::to_string(error.row) +
                                 ", column " + std::to_string(error.column) + ", resource offset " +
                                 std::to_string(error.resource_offset) + " (error " +
                                 std::to_string(static_cast<int>(error.code)) + ")");
    }
    return *raster;
}

[[nodiscard]] render::AsphaltDuellCourseTileMapImage
scroll_course_raster(const formats::AsphaltDuellCoursePayloadView &payload,
                     const render::AsphaltDuellCourseTileMapImage &previous,
                     std::array<std::int32_t, 2U> previous_camera,
                     std::array<std::int32_t, 2U> next_camera,
                     render::AsphaltDuellCourseTileMapRenderCache &cache) {
    const auto rendered = render::scroll_asphalt_duell_course_tile_map_rgb565(
        payload, pixel_format_fields(), previous, previous_camera, next_camera, cache);
    const auto *raster = std::get_if<render::AsphaltDuellCourseTileMapImage>(&rendered);
    if (raster == nullptr) {
        const auto &error = std::get<render::AsphaltDuellCourseTileMapError>(rendered);
        throw std::runtime_error("scrolled course raster failed at row " +
                                 std::to_string(error.row) + ", column " +
                                 std::to_string(error.column) + ", resource offset " +
                                 std::to_string(error.resource_offset) + " (error " +
                                 std::to_string(static_cast<int>(error.code)) + ")");
    }
    return *raster;
}

namespace {

LoadedCourse prepare(std::vector<std::byte> encoded, std::size_t resource_id) {
    LoadedCourse result;
    result.resource_id = resource_id;
    result.encoded = std::move(encoded);
    const auto parsed = formats::decode_asphalt_duell_course_payload(result.encoded);
    const auto *payload = std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (payload == nullptr) {
        const auto &error = std::get<formats::AsphaltDuellCourseError>(parsed);
        throw std::runtime_error("course decoder rejected offset " + std::to_string(error.offset) +
                                 " (error " + std::to_string(static_cast<int>(error.code)) + ")");
    }
    result.payload = *payload;
    result.visibility = render::decode_native_visibility_map(result.encoded);
    const auto start =
        app::course_raster_start(resource_id, result.payload, raster_width, raster_height);
    result.camera = start.position;
    result.camera_source = start.source;
    result.raster = render_course_raster_at(result.payload, result.camera, result.render_cache);
    return result;
}

} // namespace

LoadedCourse load_course(DatFile &dat, std::size_t resource_id) {
    return prepare(dat.read(resource_id, formats::asphalt_duell_course_max_payload_size, "course"),
                   resource_id);
}

LoadedCourse load_course(const std::filesystem::path &file, std::size_t number) {
    auto bytes = platform::read_file(file, formats::asphalt_duell_course_max_payload_size);
    if (!bytes) throw std::runtime_error("could not read course " + platform::utf8(file));
    return prepare(std::move(*bytes), number);
}

} // namespace mcr::app::race

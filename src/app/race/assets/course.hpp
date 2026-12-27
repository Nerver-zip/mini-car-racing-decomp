#pragma once

#include "dat.hpp"

#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

inline constexpr std::size_t raster_width = 640U;
inline constexpr std::size_t raster_height = 460U;

// The payload borrows encoded. Keep the owner together with the cache
// and the current camera so switching courses updates them as a unit.
struct LoadedCourse {
    std::size_t resource_id{};
    std::vector<std::byte> encoded;
    formats::AsphaltDuellCoursePayloadView payload;
    std::array<std::int32_t, 2U> camera{};
    app::CourseRasterStartSource camera_source{app::CourseRasterStartSource::empty_map_fallback};
    render::AsphaltDuellCourseTileMapRenderCache render_cache;
    render::AsphaltDuellCourseTileMapImage raster;
    std::optional<render::NativeVisibilityMap> visibility;
};

[[nodiscard]] LoadedCourse load_course(DatFile &dat, std::size_t resource_id);
// From a file of the Experimental League. `number` names it in messages.
[[nodiscard]] LoadedCourse load_course(const std::filesystem::path &file, std::size_t number);
[[nodiscard]] render::AsphaltDuellCourseTileMapImage
render_course_raster_at(const formats::AsphaltDuellCoursePayloadView &payload,
                        std::array<std::int32_t, 2U> camera,
                        render::AsphaltDuellCourseTileMapRenderCache &cache,
                        std::size_t width = raster_width,
                        std::size_t height = raster_height);
[[nodiscard]] render::AsphaltDuellCourseTileMapImage
scroll_course_raster(const formats::AsphaltDuellCoursePayloadView &payload,
                     const render::AsphaltDuellCourseTileMapImage &previous,
                     std::array<std::int32_t, 2U> previous_camera,
                     std::array<std::int32_t, 2U> next_camera,
                     render::AsphaltDuellCourseTileMapRenderCache &cache);

} // namespace mcr::app::race

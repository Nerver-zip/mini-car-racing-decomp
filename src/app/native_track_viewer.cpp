#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"
#include "mcr/render/course_minimap_layout.hpp"
#include "mcr/render/liga_stage_selector.hpp"
#include "mcr/render/native_track_renderer.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace mcr;

struct Options {
    std::filesystem::path dat_path{"extracted/asphalt-duell/datfile.dat"};
    std::size_t candidate_resource_id{0U};
    std::optional<std::filesystem::path> capture_path;
    std::optional<std::array<double, 5>> camera_pose;
    std::optional<std::array<std::int32_t, 2>> raster_camera;
    double raster_zoom{1.0};
    bool start_with_overview{};
    bool start_with_coverage_overlay{};
    bool start_with_stage_selector{};
    bool wireframe{};
    bool show_heightfield{true};
    bool show_triangle_mesh{true};
    bool show_course_map_surface{};
    bool show_course_raster{};
    bool explicit_view_mode{};
    bool start_low_angle_view{true};
    bool low_angle_view_requested{};
};

struct LoadedCourse {
    std::size_t resource_id{};
    std::size_t resource_size{};
    std::vector<std::byte> encoded;
    formats::AsphaltDuellCoursePayloadView payload;
    render::TrackWorldMesh world_mesh;
    std::optional<render::CourseTileWorldProjection> world_projection;
    bool source_texture_uploaded{};
};

[[nodiscard]] bool parse_size(std::string_view text, std::size_t& value) {
    if (text.empty()) return false;
    std::size_t parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

[[nodiscard]] bool parse_int32(std::string_view text, std::int32_t& value) {
    if (text.empty()) return false;
    std::int32_t parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

[[nodiscard]] bool parse_double(std::string_view text, double& value) {
    if (text.empty()) return false;
    double parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
        !std::isfinite(parsed)) return false;
    value = parsed;
    return true;
}

void print_usage(std::ostream& out, const char* executable) {
    out << "Usage: " << executable
        << " [--dat PATH] [--track RESOURCE_ID] [--wireframe] [--no-heightfield]"
        << " [--mesh|--no-mesh] [--free-camera|--source-grid] [--capture PATH.ppm]"
        << " [--camera X Y Z YAW_DEG PITCH_DEG] [--raster-camera X Y]"
        << " [--raster-zoom FACTOR] [--raster-view|--overview] [--low-view]\n"
        << " [--coverage-overlay] [--stage-selector]\n"
        << "Loads one of the 35 verified Liga A-G course resources (0-34)\n"
        << "from a local datfile.dat; each Liga has five stages.\n"
        << "Default view: camera-aligned course raster composed from DAT tiles."
        << " Press V for the inferred low-angle course view. G toggles"
        << " low-angle and survey presets. --free-camera starts in survey;"
        << " --low-view starts low-angle. --raster-view also starts in the raster."
        << " --camera overrides these presets and disables G."
        << " The viewer tries three road-color masks for an inferred affine"
        << " face-to-road fit and accepts scores F1 0.30 or higher; otherwise it"
        << " uses the centered, aspect-preserving fallback."
        << " This registration is inferred, not an original UV transform."
        << " --source-grid opens a"
        << " flat surface in direct DAT tile-grid coordinates; --diagnostic is an"
        << " alias for the heightfield view.\n"
        << "Raster camera coordinates are course-raster pixels; --raster-camera"
        << " overrides the track preset. Arrow keys pan 16 screen px, WASD 128 px,"
        << " Shift+arrows 512 px, PageUp/PageDown one viewport. Mouse wheel or"
        << " +/- zooms 50%-400% around the view center; left-drag pans.\n"
        << "O toggles the whole-course tile overview; click a map cell to recenter.\n"
        << "B toggles raster coverage markers: magenta empty references, gray unpopulated cells.\n"
        << "Observed raster cameras: resource 0 (5143,1925), 1 (5751,2261),"
        << " 2 (5914,1463); other starts use tile-coverage navigation views.\n"
        << "Comma/period browse adjacent A-G stages; browsing stops at A1/G5.\n"
        << "K toggles the clickable 7-by-5 Liga A-G stage selector.\n"
        << "Free-camera controls: WASD move over the course, Q/E lower/raise,"
        << " mouse-look while holding right mouse, Shift moves faster; R resets.\n"
        << "N toggles the decoded-tile mini-map in free-camera view; click a populated,"
        << " projectable tile to move there.\n"
        << "0-9 select resources 0-9 directly; comma/period browse adjacent A-G stages.\n"
        << "F wireframe, H switches source-grid/heightfield surface, T source tile"
        << " texture, M toggles the DAT course-face surface (visible by default;"
        << " --no-mesh starts without it), X axes; Escape exits.\n"
        << "Recorded background comparisons: resource 0 at (5143,1925),"
        << " 294400/294400 exact; resource 1 at (5751,2261), 294400/294400;"
        << " resource 2 at (5914,1463), 294400/294400. Background only; other states remain unverified.\n"
        << "Heightfield placement is inferred; --source-grid uses source map"
        << " coordinates directly. M textures DAT face records on accepted"
        << " fits; the original draw path remains unverified.\n"
        << "DAT reference SHA-256: 0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4\n";
}

[[nodiscard]] std::optional<Options> parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--help") {
            print_usage(std::cout, argv[0]);
            return std::nullopt;
        }
        if (arg == "--dat" && i + 1 < argc) {
            options.dat_path = argv[++i];
        } else if (arg == "--track" && i + 1 < argc) {
            if (!parse_size(argv[++i], options.candidate_resource_id) ||
                !app::is_confirmed_liga_course_resource(
                    options.candidate_resource_id)) {
                throw std::runtime_error(
                    "--track must be a verified Liga A-G resource ID from 0-34");
            }
        } else if (arg == "--capture" && i + 1 < argc) {
            options.capture_path = std::filesystem::path(argv[++i]);
        } else if (arg == "--camera" && i + 5 < argc) {
            std::array<double, 5> pose{};
            for (std::size_t coordinate = 0; coordinate < pose.size(); ++coordinate) {
                if (!parse_double(argv[++i], pose[coordinate]))
                    throw std::runtime_error("--camera expects five finite numbers");
            }
            options.camera_pose = pose;
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--raster-camera" && i + 2 < argc) {
            std::array<std::int32_t, 2> camera{};
            if (!parse_int32(argv[++i], camera[0]) ||
                !parse_int32(argv[++i], camera[1])) {
                throw std::runtime_error(
                    "--raster-camera expects two signed 32-bit integers");
            }
            options.raster_camera = camera;
            options.show_course_raster = true;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--raster-zoom" && i + 1 < argc) {
            if (!parse_double(argv[++i], options.raster_zoom) ||
                options.raster_zoom < app::minimum_course_raster_zoom ||
                options.raster_zoom > app::maximum_course_raster_zoom) {
                throw std::runtime_error(
                    "--raster-zoom must be a finite factor from 0.5 to 4.0");
            }
            options.show_course_raster = true;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--raster-view") {
            options.show_course_raster = true;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--overview") {
            options.show_course_raster = true;
            options.start_with_overview = true;
            options.start_with_coverage_overlay = false;
            options.explicit_view_mode = true;
        } else if (arg == "--coverage-overlay") {
            options.show_course_raster = true;
            options.start_with_overview = false;
            options.start_with_coverage_overlay = true;
            options.explicit_view_mode = true;
        } else if (arg == "--stage-selector") {
            options.start_with_stage_selector = true;
        } else if (arg == "--low-view") {
            options.start_low_angle_view = true;
            options.low_angle_view_requested = true;
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
            options.show_course_map_surface = false;
            options.show_heightfield = true;
        } else if (arg == "--wireframe") {
            options.wireframe = true;
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--no-heightfield") {
            options.show_heightfield = false;
            options.start_low_angle_view = false;
            options.show_triangle_mesh = false;
            options.show_course_raster = true;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--mesh") {
            options.show_triangle_mesh = true;
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--no-mesh") {
            options.show_triangle_mesh = false;
            options.show_heightfield = true;
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.explicit_view_mode = true;
        } else if (arg == "--diagnostic") {
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.start_low_angle_view = false;
            options.low_angle_view_requested = false;
            options.show_triangle_mesh = false;
            options.show_course_map_surface = false;
            options.show_heightfield = true;
            options.explicit_view_mode = true;
        } else if (arg == "--free-camera") {
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.start_low_angle_view = false;
            options.low_angle_view_requested = false;
            options.show_course_map_surface = false;
            options.show_heightfield = true;
            options.explicit_view_mode = true;
        } else if (arg == "--source-grid") {
            options.show_course_raster = false;
            options.start_with_overview = false;
            options.start_low_angle_view = false;
            options.low_angle_view_requested = false;
            options.show_triangle_mesh = false;
            options.show_course_map_surface = true;
            options.show_heightfield = false;
            options.explicit_view_mode = true;
        } else {
            print_usage(std::cerr, argv[0]);
            throw std::runtime_error("unknown or incomplete argument: " + std::string(arg));
        }
    }
    if (!options.explicit_view_mode) options.show_course_raster = true;
    if (options.start_with_coverage_overlay && !options.show_course_raster) {
        throw std::runtime_error("--coverage-overlay requires raster view mode");
    }
    if (options.show_triangle_mesh) {
        options.show_course_map_surface = false;
        options.show_heightfield = true;
    }
    if (options.camera_pose && !options.low_angle_view_requested)
        options.start_low_angle_view = false;
    if (options.start_low_angle_view && options.camera_pose)
        throw std::runtime_error("--low-view cannot be combined with --camera");
    if (options.start_low_angle_view && options.show_course_map_surface)
        throw std::runtime_error("--low-view cannot be combined with --source-grid");
    if (options.start_low_angle_view && !options.show_heightfield)
        throw std::runtime_error("--low-view requires the heightfield");
    return options;
}

[[nodiscard]] formats::DatfileIndex read_dat_index(const std::filesystem::path& path,
                                                   std::ifstream& file) {
    const auto size = std::filesystem::file_size(path);
    if (size < formats::datfile_index_size)
        throw std::runtime_error("DAT file is smaller than its index table");
    file.open(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    std::array<std::byte, formats::datfile_index_size> raw_index{};
    file.read(reinterpret_cast<char*>(raw_index.data()),
              static_cast<std::streamsize>(raw_index.size()));
    if (file.gcount() != static_cast<std::streamsize>(raw_index.size()))
        throw std::runtime_error("could not read DAT index table");
    const auto parsed = formats::parse_datfile_index(raw_index, size);
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    return *index;
}

[[nodiscard]] LoadedCourse load_course(std::ifstream& file,
                                       const formats::DatfileIndex& index,
                                       std::size_t resource_id) {
    const auto extent = index.entry(resource_id);
    if (!extent) throw std::runtime_error("course resource ID is outside the DAT index");
    if (extent->length > formats::asphalt_duell_course_max_payload_size)
        throw std::runtime_error("course resource exceeds the bounded parser limit");
    std::vector<std::byte> encoded(extent->length);
    file.clear();
    file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    file.read(reinterpret_cast<char*>(encoded.data()),
              static_cast<std::streamsize>(encoded.size()));
    if (file.gcount() != static_cast<std::streamsize>(encoded.size()))
        throw std::runtime_error("could not read selected course resource extent");

    const auto decoded = formats::decode_asphalt_duell_course_payload(encoded);
    const auto* payload = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (payload == nullptr) {
        const auto& error = std::get<formats::AsphaltDuellCourseError>(decoded);
        throw std::runtime_error("course resource decoder rejected offset " +
                                 std::to_string(error.offset) + " (error " +
                                 std::to_string(static_cast<int>(error.code)) + ")");
    }
    const auto world = render::prepare_track_world_mesh(*payload);
    const auto* mesh = std::get_if<render::TrackWorldMesh>(&world);
    if (mesh == nullptr) {
        const auto& error = std::get<render::TrackWorldMeshError>(world);
        throw std::runtime_error("course geometry preparation rejected element " +
                                 std::to_string(error.index) + " (error " +
                                 std::to_string(static_cast<int>(error.code)) + ")");
    }
    LoadedCourse loaded;
    loaded.resource_id = resource_id;
    loaded.resource_size = encoded.size();
    loaded.encoded = std::move(encoded);
    loaded.payload = *payload;
    loaded.world_mesh = *mesh;
    return loaded;
}

void write_ppm(const std::filesystem::path& path, int width, int height,
               const std::vector<std::uint8_t>& rgba) {
    if (width <= 0 || height <= 0 || rgba.size() !=
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U) {
        throw std::runtime_error("track screenshot buffer size is invalid");
    }
    if (!path.parent_path().empty())
        std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not create screenshot: " + path.string());
    file << "P6\n" << width << ' ' << height << "\n255\n";
    const auto pixel_count = static_cast<std::size_t>(width) *
                             static_cast<std::size_t>(height);
    for (std::size_t pixel = 0; pixel < pixel_count; ++pixel) {
        const std::array<char, 3> rgb{
            static_cast<char>(rgba[pixel * 4U]),
            static_cast<char>(rgba[pixel * 4U + 1U]),
            static_cast<char>(rgba[pixel * 4U + 2U])};
        file.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
    }
    if (!file) throw std::runtime_error("could not finish screenshot: " + path.string());
}

[[nodiscard]] std::string course_display_label(std::size_t resource_id) {
    if (const auto stage = app::confirmed_course_stage(resource_id)) {
        return "Liga " + std::string(1U, stage->liga) + " stage " +
               std::to_string(stage->stage) + " (resource " +
               std::to_string(resource_id) + ")";
    }
    return "course resource " + std::to_string(resource_id);
}

void print_loaded_course(const LoadedCourse& course) {
    std::cout << "track=\"" << course_display_label(course.resource_id) << "\""
              << " candidate_resource=" << course.resource_id
              << " resource_bytes=" << course.resource_size
              << " height_grid=" << course.payload.height_grid_dimension << 'x'
              << course.payload.height_grid_dimension
              << " triangle_vertices=" << course.payload.vertex_count
              << " triangle_faces=" << course.payload.face_count
              << " world_half_extent=" << course.payload.world_half_extent()
              << " terrain_vertices=" << course.world_mesh.terrain_vertices.size()
              << " elevation_range=[" << course.world_mesh.minimum_elevation << ','
              << course.world_mesh.maximum_elevation << "]"
              << " terrain_triangles=" << course.world_mesh.terrain_triangle_count
              << " geometry=diagnostic\n";
}

constexpr std::size_t course_raster_width = 640U;
constexpr std::size_t course_raster_height = 460U;
constexpr std::array<std::uint32_t, 3U> observed_rgb565_masks{
    0x0000f800U, 0x000007e0U, 0x0000001fU};

[[nodiscard]] render::AsphaltDuellPixelFormatFields course_pixel_format_fields() {
    const auto result = render::make_asphalt_duell_pixel_format_fields(
        observed_rgb565_masks);
    const auto* fields =
        std::get_if<render::AsphaltDuellPixelFormatFields>(&result);
    if (fields == nullptr)
        throw std::runtime_error("captured RGB565 channel masks were rejected");
    return *fields;
}

[[nodiscard]] render::AsphaltDuellCourseTileMapCoverage update_course_raster(
    render::NativeTrackRenderer& renderer,
    const LoadedCourse& course,
    const app::CourseRasterView& view,
    std::string_view camera_source,
    bool show_coverage_overlay) {
    render::AsphaltDuellCourseTileMapRequest request;
    const auto extent = view.extent(course_raster_width, course_raster_height);
    request.width = extent[0];
    request.height = extent[1];
    request.camera_x = view.camera_x;
    request.camera_y = view.camera_y;
    const auto rendered = render::render_asphalt_duell_course_tile_map_rgb565(
        course.payload, course_pixel_format_fields(), request);
    const auto* image =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&rendered);
    if (image == nullptr) {
        const auto& error =
            std::get<render::AsphaltDuellCourseTileMapError>(rendered);
        throw std::runtime_error(
            "course tile-map raster failed at row " + std::to_string(error.row) +
            ", column " + std::to_string(error.column) + ", resource offset " +
            std::to_string(error.resource_offset) + " (error " +
            std::to_string(static_cast<int>(error.code)) + ")");
    }
    if (show_coverage_overlay) {
        auto pixels = image->pixels;
        if (pixels.size() != image->width * image->height) {
            throw std::runtime_error("course raster coverage overlay size mismatch");
        }
        const auto floor_divide_by_16 = [](std::int64_t coordinate) {
            return coordinate >= 0 ? coordinate / 16
                                   : (coordinate - 15) / 16;
        };
        for (std::size_t y = 0U; y < image->height; ++y) {
            const auto world_y = static_cast<std::int64_t>(view.camera_y) +
                                 static_cast<std::int64_t>(y);
            const auto row_index = floor_divide_by_16(world_y);
            const bool valid_row =
                row_index >= 0 &&
                row_index < static_cast<std::int64_t>(
                                formats::asphalt_duell_course_tile_map_row_count);
            std::optional<formats::AsphaltDuellCourseTileMapRowView> row;
            if (valid_row) {
                row = course.payload.tile_map_row(
                    static_cast<std::size_t>(row_index));
            }
            const auto row_offset = y * image->width;
            if (!row || !row->has_cells()) {
                std::fill_n(pixels.begin() +
                                static_cast<std::ptrdiff_t>(row_offset),
                            image->width,
                            render::asphalt_duell_overview_unpopulated_pixel);
                continue;
            }

            std::size_t x = 0U;
            while (x < image->width) {
                const auto world_x = static_cast<std::int64_t>(view.camera_x) +
                                     static_cast<std::int64_t>(x);
                const auto column = floor_divide_by_16(world_x);
                const auto local_x = world_x - column * 16;
                const auto segment_width = std::min<std::size_t>(
                    image->width - x,
                    static_cast<std::size_t>(16 - local_x));
                auto marker = std::uint16_t{};
                if (column < row->minimum_column ||
                    column > row->maximum_column) {
                    marker = render::asphalt_duell_overview_unpopulated_pixel;
                } else if (!course.payload.tile_pattern(
                               static_cast<std::size_t>(row_index),
                               static_cast<std::int32_t>(column))) {
                    marker =
                        render::asphalt_duell_overview_empty_reference_pixel;
                }
                if (marker != 0U) {
                    std::fill_n(
                        pixels.begin() + static_cast<std::ptrdiff_t>(row_offset + x),
                        segment_width, marker);
                }
                x += segment_width;
            }
        }
        renderer.replace_course_raster_rgb565(image->width, image->height,
                                              pixels);
    } else {
        renderer.replace_course_raster_rgb565(image->width, image->height,
                                              image->pixels);
    }
    const auto& coverage = image->coverage;
    std::cout << "course_raster=partial candidate_resource=" << course.resource_id
              << " size=" << image->width << 'x' << image->height
              << " camera=" << view.camera_x << ',' << view.camera_y
              << " zoom=" << view.zoom
              << " camera_source=" << camera_source
              << " tile_cells=" << coverage.referenced_tile_cells << '/'
              << coverage.visible_tile_cells
              << " unpopulated_cells=" << coverage.unpopulated_map_cells
              << " empty_references=" << coverage.empty_pattern_reference_cells
              << " black_from_tiles=" << coverage.black_pixels_from_tiles
              << " black_without_tiles=" << coverage.black_pixels_without_tiles
              << " viewport_outside_map_grid="
              << (coverage.viewport_fully_outside_map_grid ? "yes" : "no")
              << " coverage_overlay=" << (show_coverage_overlay ? "on" : "off")
              << '\n';
    return coverage;
}

[[nodiscard]] render::AsphaltDuellCourseTileMapOverview make_course_overview(
    const LoadedCourse& course) {
    const auto rendered = render::render_asphalt_duell_course_tile_map_overview_rgb565(
        course.payload, course_pixel_format_fields());
    const auto* overview =
        std::get_if<render::AsphaltDuellCourseTileMapOverview>(&rendered);
    if (overview == nullptr) {
        const auto& error =
            std::get<render::AsphaltDuellCourseTileMapError>(rendered);
        throw std::runtime_error(
            "course overview failed at row " + std::to_string(error.row) +
            ", column " + std::to_string(error.column) +
            ", resource offset " + std::to_string(error.resource_offset) +
            " (error " + std::to_string(static_cast<int>(error.code)) + ")");
    }
    std::cout << "course_overview=decoded-tile-texture candidate_resource="
              << course.resource_id << " size=" << overview->width << 'x'
              << overview->height << " texture="
              << overview->tile_texture_width << 'x'
              << overview->tile_texture_height << " pixels_per_cell="
              << overview->tile_texture_pixels_per_cell
              << " origin=" << overview->minimum_column
              << ',' << overview->minimum_row << " referenced_tiles="
              << overview->referenced_tile_cells << " empty_references="
              << overview->empty_pattern_reference_cells << " unpopulated_cells="
              << overview->unpopulated_map_cells << '\n';
    return *overview;
}

void apply_course_tile_overlay(
    LoadedCourse& course,
    const render::AsphaltDuellCourseTileMapOverview& overview) {
    const auto stats = render::apply_course_tile_map_projection(
        course.world_mesh, overview,
        course.world_projection ? &*course.world_projection : nullptr);
    if (!stats) {
        std::cout << "course_3d_tile_overlay=unavailable"
                  << " reason=invalid-overview-or-heightfield-bounds\n";
        return;
    }
    std::cout << "course_3d_tile_overlay=tile-map-projection"
              << " overview=" << overview.width << 'x' << overview.height
              << " height_grid="
              << course.payload.height_grid_dimension << 'x'
              << course.payload.height_grid_dimension
              << " vertices_with_tiles=" << stats->vertices_with_tile_data
              << " vertices_without_tiles=" << stats->vertices_without_tile_data
              << " face_texture_vertices="
              << stats->face_vertices_with_tile_texture << '/'
              << (stats->face_vertices_with_tile_texture +
                  stats->face_vertices_without_tile_texture)
              << " mapping="
              << (course.world_projection ? "face-road-affine" :
                                            "centered-aspect-preserving")
              << " map_alignment="
              << (course.world_projection ? "inferred-from-indexed-faces" :
                                            "fallback-inferred");
    if (course.world_projection) {
        std::cout << " fit_f1=" << std::fixed << std::setprecision(3)
                  << course.world_projection->alignment_f1;
    }
    std::cout << '\n';
}

void replace_course_scene(
    render::NativeTrackRenderer& renderer,
    LoadedCourse& course,
    const render::AsphaltDuellCourseTileMapOverview& overview) {
    const auto map_surface = render::apply_course_tile_map_grid_surface(
        course.world_mesh, overview);
    if (!map_surface) {
        throw std::runtime_error("course tile-map grid surface is invalid");
    }
    std::cout << "course_3d_tile_surface=source-map-grid"
              << " size=" << overview.width << 'x' << overview.height
              << " cells=" << map_surface->cells
              << " referenced=" << map_surface->referenced_cells
              << " empty_references=" << map_surface->empty_reference_cells
              << " unpopulated=" << map_surface->unpopulated_cells
              << " coordinate_units=tile-cells"
              << " world_alignment=unknown\n";
    course.world_projection = render::estimate_course_tile_world_projection(
        course.world_mesh, overview);
    if (course.world_projection) {
        std::cout << "course_world_projection=face-road-affine"
                  << " resource=" << course.resource_id
                  << " fit_f1=" << std::fixed << std::setprecision(3)
                  << course.world_projection->alignment_f1
                  << " status=inferred-not-original-uv\n";
    } else {
        std::cout << "course_world_projection=unavailable"
                  << " resource=" << course.resource_id
                  << " fallback=centered-aspect-preserving\n";
    }
    apply_course_tile_overlay(course, overview);
    const auto texture_uploaded = renderer.replace_scene(
        course.world_mesh, overview.tile_texture_width,
        overview.tile_texture_height, overview.tile_texture_pixels,
        overview.width, overview.height, overview.tile_cell_coverage);
    renderer.replace_course_minimap_rgb565(
        overview.width, overview.height, overview.pixels);
    course.source_texture_uploaded = texture_uploaded;
    std::cout << "course_3d_tile_texture="
              << (texture_uploaded
                      ? "decoded-rgb565-source-tiles-with-missing-cell-mask"
                      : "per-vertex-average-fallback")
              << " size=" << overview.tile_texture_width << 'x'
              << overview.tile_texture_height
              << " pixels_per_cell="
              << overview.tile_texture_pixels_per_cell << '\n';
}

void reset_course_map_camera(
    render::FreeCamera& camera,
    const LoadedCourse& course,
    const render::AsphaltDuellCourseTileMapOverview& overview,
    std::array<std::int32_t, 2> raster_camera,
    const std::optional<std::array<double, 5>>& camera_pose_override) {
    if (camera_pose_override) {
        const auto& pose = *camera_pose_override;
        camera.set_pose({pose[0], pose[1], pose[2]}, pose[3], pose[4]);
        std::cout << "free_camera_reset=explicit-pose resource="
                  << course.resource_id << '\n';
        return;
    }

    auto pose = render::make_course_tile_map_camera_pose(
        overview, raster_camera, course_raster_width, course_raster_height);
    auto reset_kind = "source-map-raster-location";
    if (!pose) {
        const auto visible_rows =
            static_cast<double>(course_raster_height) /
            static_cast<double>(render::asphalt_duell_tile_pixel_dimension);
        pose = std::array<double, 5>{
            0.0, 0.0, visible_rows * std::sqrt(3.0) * 0.5,
            90.0, -90.0};
        reset_kind = "source-map-center-fallback";
    }
    camera.set_pose({(*pose)[0], (*pose)[1], (*pose)[2]},
                    (*pose)[3], (*pose)[4]);
    std::cout << "free_camera_reset=" << reset_kind
              << " resource=" << course.resource_id
              << " raster_pixels=" << raster_camera[0] << ','
              << raster_camera[1]
              << " map_grid_world=" << std::fixed << std::setprecision(3)
              << (*pose)[0] << ',' << (*pose)[1]
              << " altitude=" << (*pose)[2]
              << " transform=direct-tile-grid\n";
}

[[nodiscard]] std::optional<std::array<std::int32_t, 2>>
course_raster_camera_from_map_position(
    const render::AsphaltDuellCourseTileMapOverview& overview,
    std::array<double, 3> camera_position) noexcept {
    if (overview.width == 0U || overview.height == 0U) return std::nullopt;
    for (const auto coordinate : camera_position) {
        if (!std::isfinite(coordinate)) return std::nullopt;
    }
    const auto source_column = camera_position[0] +
                               static_cast<double>(overview.width) * 0.5 +
                               static_cast<double>(overview.minimum_column);
    const auto source_row = static_cast<double>(overview.minimum_row) +
                            static_cast<double>(overview.height) * 0.5 -
                            camera_position[1];
    const auto camera_x = source_column *
                              static_cast<double>(render::asphalt_duell_tile_pixel_dimension) -
                          static_cast<double>(course_raster_width) * 0.5;
    const auto camera_y = source_row *
                              static_cast<double>(render::asphalt_duell_tile_pixel_dimension) -
                          static_cast<double>(course_raster_height) * 0.5;
    if (!std::isfinite(camera_x) || !std::isfinite(camera_y) ||
        camera_x < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        camera_x > static_cast<double>(std::numeric_limits<std::int32_t>::max()) ||
        camera_y < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        camera_y > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
        return std::nullopt;
    }
    return std::array<std::int32_t, 2>{
        static_cast<std::int32_t>(std::llround(camera_x)),
        static_cast<std::int32_t>(std::llround(camera_y))};
}

void reset_course_free_camera(
    render::FreeCamera& camera,
    const LoadedCourse& course,
    const render::AsphaltDuellCourseTileMapOverview& overview,
    std::array<std::int32_t, 2> raster_camera,
    const std::optional<std::array<double, 5>>& camera_pose_override,
    bool low_angle_view, bool include_course_faces) {
    if (camera_pose_override) {
        const auto& pose = *camera_pose_override;
        camera.set_pose({pose[0], pose[1], pose[2]}, pose[3], pose[4]);
        std::cout << "free_camera_reset=explicit-pose resource="
                  << course.resource_id << '\n';
        return;
    }

    const auto pose = render::make_inferred_course_free_camera_pose(
        course.world_mesh, overview, raster_camera,
        course_raster_width, course_raster_height,
        course.world_projection ? &*course.world_projection : nullptr,
        low_angle_view ? render::CourseFreeCameraPreset::low_angle
                       : render::CourseFreeCameraPreset::survey,
        include_course_faces);
    if (!pose) {
        camera.reset();
        std::cout << "free_camera_reset=overview-fallback resource="
                  << course.resource_id
                  << " reason=raster-center-has-no-tile-or-heightfield-projection\n";
        return;
    }

    camera.set_pose({(*pose)[0], (*pose)[1], (*pose)[2]},
                    (*pose)[3], (*pose)[4]);
    std::ostringstream reset_message;
    reset_message << "free_camera_reset=inferred-raster-location"
                  << " preset=" << (low_angle_view ? "low-angle" : "survey")
                  << " resource=" << course.resource_id
                  << " raster_pixels=" << raster_camera[0] << ','
                  << raster_camera[1]
                  << " world=" << std::fixed << std::setprecision(3)
                  << (*pose)[0] << ',' << (*pose)[1] << ',' << (*pose)[2]
                  << " yaw_pitch=" << (*pose)[3] << ',' << (*pose)[4]
                  << " transform="
                  << (course.world_projection ? "face-road-affine" :
                                                "centered-aspect-inferred")
                  << '\n';
    std::cout << reset_message.str();
}

struct OverviewTexture {
    std::size_t width{};
    std::size_t height{};
    std::vector<std::uint16_t> pixels;
};

[[nodiscard]] OverviewTexture overview_texture_with_viewport(
    const render::AsphaltDuellCourseTileMapOverview& overview,
    const app::CourseRasterView& view) {
    const auto scale = overview.tile_texture_pixels_per_cell;
    const auto has_tile_texture =
        scale > 0U && overview.width > 0U && overview.height > 0U &&
        overview.width <= std::numeric_limits<std::size_t>::max() / scale &&
        overview.height <= std::numeric_limits<std::size_t>::max() / scale &&
        overview.tile_texture_width == overview.width * scale &&
        overview.tile_texture_height == overview.height * scale &&
        overview.tile_texture_height > 0U &&
        overview.tile_texture_width <=
            std::numeric_limits<std::size_t>::max() /
                overview.tile_texture_height &&
        overview.tile_texture_pixels.size() ==
            overview.tile_texture_width * overview.tile_texture_height;
    const auto raster_scale = has_tile_texture ? scale : 1U;
    OverviewTexture texture{
        has_tile_texture ? overview.tile_texture_width : overview.width,
        has_tile_texture ? overview.tile_texture_height : overview.height,
        has_tile_texture ? overview.tile_texture_pixels : overview.pixels};
    if (texture.width == 0U || texture.height == 0U) return texture;

    const auto extent = view.extent(course_raster_width, course_raster_height);
    const auto floor_tile = [](std::int64_t coordinate) {
        return coordinate >= 0 ? coordinate / 16 : (coordinate - 15) / 16;
    };
    const auto left_cell = floor_tile(view.camera_x) - overview.minimum_column;
    const auto top_cell = floor_tile(view.camera_y) -
                          static_cast<std::int64_t>(overview.minimum_row);
    const auto right_cell = floor_tile(
        static_cast<std::int64_t>(view.camera_x) +
        static_cast<std::int64_t>(extent[0]) - 1) - overview.minimum_column;
    const auto bottom_cell = floor_tile(
        static_cast<std::int64_t>(view.camera_y) +
        static_cast<std::int64_t>(extent[1]) - 1) -
                            static_cast<std::int64_t>(overview.minimum_row);
    if (left_cell > right_cell || top_cell > bottom_cell) return texture;

    const auto left = left_cell * static_cast<std::int64_t>(raster_scale);
    const auto top = top_cell * static_cast<std::int64_t>(raster_scale);
    const auto right = (right_cell + 1) *
                           static_cast<std::int64_t>(raster_scale) -
                       1;
    const auto bottom = (bottom_cell + 1) *
                            static_cast<std::int64_t>(raster_scale) -
                        1;
    constexpr std::uint16_t viewport_border = 0x07ffU;
    const auto set_pixel = [&](std::int64_t x, std::int64_t y) {
        if (x < 0 || y < 0 ||
            x >= static_cast<std::int64_t>(texture.width) ||
            y >= static_cast<std::int64_t>(texture.height)) {
            return;
        }
        texture.pixels[static_cast<std::size_t>(y) * texture.width +
               static_cast<std::size_t>(x)] = viewport_border;
    };
    const auto draw_horizontal = [&](std::int64_t y) {
        for (auto x = std::max<std::int64_t>(left, 0);
             x <= std::min<std::int64_t>(
                      right, static_cast<std::int64_t>(texture.width) - 1);
             ++x) {
            set_pixel(x, y);
        }
    };
    const auto draw_vertical = [&](std::int64_t x) {
        for (auto y = std::max<std::int64_t>(top, 0);
             y <= std::min<std::int64_t>(
                      bottom, static_cast<std::int64_t>(texture.height) - 1);
             ++y) {
            set_pixel(x, y);
        }
    };
    // At fit-to-window scale, one tile's width keeps the outline visible.
    const auto viewport_border_width =
        static_cast<std::int64_t>(raster_scale);
    for (std::int64_t offset = 0; offset < viewport_border_width; ++offset) {
        draw_horizontal(top + offset);
        draw_horizontal(bottom - offset);
        draw_vertical(left + offset);
        draw_vertical(right - offset);
    }
    return texture;
}

void display_course_overview(
    render::NativeTrackRenderer& renderer,
    const render::AsphaltDuellCourseTileMapOverview& overview,
    const app::CourseRasterView& view) {
    const auto texture = overview_texture_with_viewport(overview, view);
    renderer.replace_course_raster_rgb565(texture.width, texture.height,
                                          texture.pixels);
}

[[nodiscard]] std::string camera_source_label(
    app::CourseRasterStartSource source, bool has_override) {
    if (has_override) return "manual override";
    switch (source) {
    case app::CourseRasterStartSource::observed_game_camera:
        return "observed game camera";
    case app::CourseRasterStartSource::tile_coverage_navigation_start:
        return "tile-coverage navigation start";
    case app::CourseRasterStartSource::empty_map_fallback:
        return "empty-map fallback";
    }
    return "unknown start";
}

[[nodiscard]] std::string make_title(const LoadedCourse& course,
                                     const render::FreeCamera& camera,
                                     bool source_raster,
                                     bool overview_mode,
                                     bool coverage_overlay,
                                     bool low_angle_view,
                                     bool show_minimap,
                                     const app::CourseRasterView& raster_view,
                                     std::string_view raster_camera_source,
                                     const render::AsphaltDuellCourseTileMapCoverage& coverage,
                                     bool wireframe, bool heightfield,
                                     bool map_surface, bool mesh,
                                     bool tile_map_overlay,
                                     bool face_texture_available) {
    std::ostringstream out;
    out << "Asphalt Duell " << course_display_label(course.resource_id)
        << " | view ";
    if (source_raster) {
        if (overview_mode) {
            out << "whole-course tile overview | click to recenter";
        } else {
            out << "course raster at " << raster_view.camera_x << ','
                << raster_view.camera_y << " (zoom " << std::fixed
                << std::setprecision(0) << raster_view.zoom * 100.0 << "%, "
                << raster_camera_source << ')';
            out << " | cells " << coverage.referenced_tile_cells << '/'
                << coverage.visible_tile_cells
                << " | empty map/ref " << coverage.unpopulated_map_cells << '/'
                << coverage.empty_pattern_reference_cells
                << " | black source/empty " << coverage.black_pixels_from_tiles
                << '/' << coverage.black_pixels_without_tiles;
            if (coverage.viewport_fully_outside_map_grid)
                out << " | outside map grid";
            if (coverage_overlay) out << " | B coverage overlay";
        }
    } else {
        const auto position = camera.position();
        out << "free camera " << std::fixed << std::setprecision(1)
            << position[0] << ',' << position[1] << ',' << position[2]
            << (map_surface ? " | source tile-grid plane"
                            : low_angle_view ? " | low-angle heightfield view"
                                             : " | survey heightfield view");
        out << (show_minimap ? " | course mini-map" : " | mini-map off");
    }
    const bool face_texture_on = mesh && tile_map_overlay &&
                                 face_texture_available;
    out << " | " << (wireframe ? "wire" : "fill")
        << " heightfield " << (heightfield ? "on" : "off")
        << " course-face mesh "
        << (mesh ? (face_texture_on ? "textured" : "diagnostic") : "off")
        << " source tile texture " << (tile_map_overlay ? "on" : "off");
    if (!map_surface && heightfield)
        out << " (map-to-heightfield placement inferred)";
    return out.str();
}

void select_course_candidate(std::ifstream& dat_file,
                             const formats::DatfileIndex& index,
                             std::size_t resource_id,
                             LoadedCourse& loaded,
                             render::NativeTrackRenderer& renderer,
                             render::FreeCamera& camera,
                             app::CourseRasterView& raster_view,
                             std::string& raster_camera_source,
                             render::AsphaltDuellCourseTileMapCoverage& raster_coverage,
                             std::optional<render::AsphaltDuellCourseTileMapOverview>&
                                 course_overview,
                             bool map_surface_active,
                             const std::optional<std::array<std::int32_t, 2U>>&
                                 raster_camera_override,
                             const std::optional<std::array<double, 5>>&
                                 camera_pose_override,
                             double raster_zoom_default,
                             bool low_angle_view,
                             bool show_triangle_mesh,
                             bool show_coverage_overlay) {
    if (!app::is_confirmed_liga_course_resource(resource_id)) return;
    if (resource_id == loaded.resource_id) return;
    loaded = load_course(dat_file, index, resource_id);
    course_overview = make_course_overview(loaded);
    replace_course_scene(renderer, loaded, *course_overview);
    const auto start = app::course_raster_start(
        resource_id, loaded.payload, course_raster_width, course_raster_height);
    const auto reset_camera = raster_camera_override.value_or(start.position);
    if (map_surface_active) {
        reset_course_map_camera(camera, loaded, *course_overview, reset_camera,
                                camera_pose_override);
    } else {
        reset_course_free_camera(camera, loaded, *course_overview, reset_camera,
                                 camera_pose_override, low_angle_view,
                                 show_triangle_mesh);
    }
    raster_view = {reset_camera[0], reset_camera[1], 1.0};
    raster_view.set_zoom(raster_zoom_default, course_raster_width,
                         course_raster_height);
    raster_camera_source = camera_source_label(
        start.source, raster_camera_override.has_value());
    raster_coverage = update_course_raster(
        renderer, loaded, raster_view, raster_camera_source,
        show_coverage_overlay);
    print_loaded_course(loaded);
}

int run_viewer(const Options& options) {
    std::ifstream dat_file;
    const auto index = read_dat_index(options.dat_path, dat_file);
    auto loaded = load_course(dat_file, index, options.candidate_resource_id);
    auto course_overview = std::optional<render::AsphaltDuellCourseTileMapOverview>{
        make_course_overview(loaded)};
    print_loaded_course(loaded);

    render::NativeTrackRendererConfig renderer_config;
    renderer_config.hidden = options.capture_path.has_value();
    render::NativeTrackRenderer renderer(renderer_config);
    replace_course_scene(renderer, loaded, *course_overview);
    const auto initial_start = app::course_raster_start(
        loaded.resource_id, loaded.payload, course_raster_width,
        course_raster_height);
    const auto initial_raster_camera = options.raster_camera.value_or(
        initial_start.position);
    bool low_angle_view = options.start_low_angle_view;
    app::CourseRasterView raster_view{initial_raster_camera[0],
                                      initial_raster_camera[1], 1.0};
    raster_view.set_zoom(options.raster_zoom, course_raster_width,
                         course_raster_height);
    auto raster_camera_source = camera_source_label(
        initial_start.source, options.raster_camera.has_value());
    bool show_course_coverage_overlay = options.start_with_coverage_overlay;
    auto raster_coverage = update_course_raster(
        renderer, loaded, raster_view, raster_camera_source,
        show_course_coverage_overlay);
    render::FreeCamera camera;
    if (options.show_course_map_surface) {
        reset_course_map_camera(camera, loaded, *course_overview,
                                initial_raster_camera, options.camera_pose);
    } else {
        reset_course_free_camera(camera, loaded, *course_overview,
                                 initial_raster_camera, options.camera_pose,
                                 low_angle_view, options.show_triangle_mesh);
    }

    bool running = true;
    bool looking = false;
    bool dragging_raster = false;
    double raster_drag_remainder_x{};
    double raster_drag_remainder_y{};
    bool wireframe = options.wireframe;
    bool show_heightfield = options.show_heightfield;
    bool show_course_map_surface = options.show_course_map_surface;
    bool show_course_tile_map_overlay = true;
    bool show_triangle_mesh = options.show_triangle_mesh;
    bool show_course_raster = options.show_course_raster;
    bool show_course_overview = options.start_with_overview;
    bool show_liga_stage_selector = options.start_with_stage_selector;
    bool show_course_minimap = true;
    std::array<bool, SDL_SCANCODE_COUNT> key_down{};
    if (show_course_overview) {
        display_course_overview(renderer, *course_overview, raster_view);
    }
    // Keep the textured course view clean; X enables coordinate axes when
    // inspecting the inferred world placement.
    bool show_axes = false;
    auto previous_frame = std::chrono::steady_clock::now();
    auto next_title_update = previous_frame;

    if (!options.capture_path) {
        std::cout << "graphics=" << renderer.graphics_description()
                  << "\nControls: raster arrows pan 16 screen px, WASD pan 128 px,"
                  << " PageUp/PageDown pan one viewport; Shift+arrows pan 512 px;"
                  << " left-drag pans; mouse wheel or +/- zoom around the center;"
                  << " O shows whole-course overview and click recenters;"
                  << " B toggles raster coverage markers (magenta=empty ref, gray=unpopulated);"
                  << " R resets to the track start. V toggles source raster/free camera."
                  << " Free camera: WASD across the course, Q/E altitude,"
                  << " left-click visible surface to move there,"
                  << " RMB mouse look,"
                  << " Shift fast; G switches survey/low-angle"
                  << " presets. Low-angle WASD follows the rendered surface"
                  << " (including DAT faces when M is enabled); Q/E adjusts"
                  << " clearance."
                  << " N toggles the live course mini-map in free-camera view;"
                  << " click a populated, projectable tile there"
                  << " to move the camera."
                  << " K toggles the clickable 7-by-5 Liga A-G stage selector."
                  << " 0-9 selects a resource and"
                  << " comma/period browse Liga A-G stages (stop at A1/G5);"
                  << " F wireframe, H source-grid/heightfield surface,"
                  << " T source texture, M DAT course-face surface"
                  << " (fitted texture when available),"
                  << " X axes, Esc quit.\n";
    }

    const auto change_raster_zoom = [&](double wheel_steps) {
        const auto bounded_steps = std::clamp(wheel_steps, -8.0, 8.0);
        const auto previous_zoom = raster_view.zoom;
        raster_view.set_zoom(previous_zoom * std::pow(1.2, bounded_steps),
                             course_raster_width, course_raster_height);
        if (raster_view.zoom == previous_zoom) return;
        raster_drag_remainder_x = 0.0;
        raster_drag_remainder_y = 0.0;
        raster_camera_source = "manual zoom";
        raster_coverage = update_course_raster(
            renderer, loaded, raster_view, raster_camera_source,
            show_course_coverage_overlay);
    };
    const auto pan_distance = [&](std::int32_t screen_pixels) {
        return static_cast<std::int32_t>(std::max<long long>(
            1LL, std::llround(static_cast<double>(screen_pixels) /
                              raster_view.zoom)));
    };
    const auto add_checked = [](std::int32_t value, std::int32_t delta) {
        const auto candidate = static_cast<std::int64_t>(value) + delta;
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(
            candidate, std::numeric_limits<std::int32_t>::min(),
            std::numeric_limits<std::int32_t>::max()));
    };
    const auto choose_course_resource = [&](std::size_t resource_id) {
        if (!app::is_confirmed_liga_course_resource(resource_id)) return;
        const bool was_overview = show_course_overview;
        dragging_raster = false;
        show_course_overview = false;
        raster_drag_remainder_x = 0.0;
        raster_drag_remainder_y = 0.0;
        if (resource_id == loaded.resource_id) {
            if (was_overview && show_course_raster) {
                raster_coverage = update_course_raster(
                    renderer, loaded, raster_view, raster_camera_source,
                    show_course_coverage_overlay);
            }
            return;
        }
        select_course_candidate(
            dat_file, index, resource_id, loaded, renderer, camera, raster_view,
            raster_camera_source, raster_coverage, course_overview,
            show_course_map_surface, options.raster_camera, options.camera_pose,
            options.raster_zoom, low_angle_view, show_triangle_mesh,
            show_course_coverage_overlay);
    };
    const auto stage_selector_pointer = [&](float pointer_x, float pointer_y) {
        int window_width = 0;
        int window_height = 0;
        int pixel_width = 0;
        int pixel_height = 0;
        if (!SDL_GetWindowSize(renderer.window(), &window_width,
                               &window_height) ||
            !SDL_GetWindowSizeInPixels(renderer.window(), &pixel_width,
                                       &pixel_height)) {
            throw std::runtime_error(
                std::string("could not query track window size: ") +
                SDL_GetError());
        }
        if (window_width <= 0 || window_height <= 0 || pixel_width <= 0 ||
            pixel_height <= 0) {
            return std::pair<bool, std::optional<std::size_t>>{false,
                                                               std::nullopt};
        }
        const auto pixel_x = static_cast<double>(pointer_x) * pixel_width /
                             window_width;
        const auto pixel_y = static_cast<double>(pointer_y) * pixel_height /
                             window_height;
        const auto layout = render::liga_stage_selector_layout(pixel_width,
                                                                pixel_height);
        return std::pair<bool, std::optional<std::size_t>>{
            layout.contains(pixel_x, pixel_y),
            render::liga_stage_selector_resource_at(layout, pixel_x, pixel_y)};
    };
    const auto raster_content_rect = [](int window_width, int window_height,
                                        std::size_t source_width,
                                        std::size_t source_height) {
        const auto raster_aspect = static_cast<double>(source_width) /
                                   static_cast<double>(source_height);
        const auto window_aspect = static_cast<double>(window_width) /
                                   static_cast<double>(window_height);
        auto content_width = static_cast<double>(window_width);
        auto content_height = static_cast<double>(window_height);
        if (raster_aspect > window_aspect)
            content_height = content_width / raster_aspect;
        else
            content_width = content_height * raster_aspect;
        return std::array<double, 4U>{
            (static_cast<double>(window_width) - content_width) / 2.0,
            (static_cast<double>(window_height) - content_height) / 2.0,
            content_width, content_height};
    };
    const auto recenter_from_overview = [&](double pointer_x, double pointer_y,
                                            const std::array<double, 4U>& rect) {
        if (!course_overview || pointer_x < rect[0] ||
            pointer_x >= rect[0] + rect[2] || pointer_y < rect[1] ||
            pointer_y >= rect[1] + rect[3]) {
            return;
        }
        const auto normalized_x = (pointer_x - rect[0]) / rect[2];
        const auto normalized_y = (pointer_y - rect[1]) / rect[3];
        const auto overview_x = std::min(
            course_overview->width - 1U,
            static_cast<std::size_t>(normalized_x * course_overview->width));
        const auto overview_y = std::min(
            course_overview->height - 1U,
            static_cast<std::size_t>(normalized_y * course_overview->height));
        const auto centered = app::course_raster_camera_for_overview_cell(
            course_overview->minimum_column, course_overview->minimum_row,
            course_overview->width, course_overview->height, overview_x,
            overview_y, raster_view, course_raster_width,
            course_raster_height);
        if (!centered) return;
        raster_view.camera_x = (*centered)[0];
        raster_view.camera_y = (*centered)[1];
        show_course_overview = false;
        raster_camera_source = "overview selection";
        raster_coverage = update_course_raster(
            renderer, loaded, raster_view, raster_camera_source,
            show_course_coverage_overlay);
    };
    const auto recenter_from_minimap = [&](float pointer_x, float pointer_y) {
        if (!course_overview || !show_course_minimap) return false;
        int window_width = 0;
        int window_height = 0;
        int pixel_width = 0;
        int pixel_height = 0;
        if (!SDL_GetWindowSize(renderer.window(), &window_width,
                               &window_height) ||
            !SDL_GetWindowSizeInPixels(renderer.window(), &pixel_width,
                                       &pixel_height)) {
            throw std::runtime_error(
                std::string("could not query track window size: ") +
                SDL_GetError());
        }
        if (window_width <= 0 || window_height <= 0 || pixel_width <= 0 ||
            pixel_height <= 0 || !std::isfinite(pointer_x) ||
            !std::isfinite(pointer_y)) {
            return false;
        }
        const auto rect = render::course_minimap_layout(
            pixel_width, pixel_height, course_overview->width,
            course_overview->height);
        if (!rect) return false;
        const auto pixel_x = static_cast<int>(std::floor(
            static_cast<double>(pointer_x) * pixel_width / window_width));
        const auto pixel_y = static_cast<int>(std::floor(
            static_cast<double>(pointer_y) * pixel_height / window_height));
        const auto pointer_over_minimap =
            pixel_x >= rect->x && pixel_x < rect->x + rect->width &&
            pixel_y >= rect->y && pixel_y < rect->y + rect->height;
        if (!pointer_over_minimap) return false;
        const auto cell = render::course_minimap_cell_from_pointer(
            *rect, course_overview->width, course_overview->height,
            pixel_x, pixel_y);
        if (!cell) return true;
        const auto centered = app::course_raster_camera_for_overview_cell(
            course_overview->minimum_column, course_overview->minimum_row,
            course_overview->width, course_overview->height,
            (*cell)[0], (*cell)[1], raster_view, course_raster_width,
            course_raster_height);
        if (!centered) return true;
        if (!show_course_map_surface &&
            !render::make_inferred_course_free_camera_pose(
                loaded.world_mesh, *course_overview, *centered,
                course_raster_width, course_raster_height,
                loaded.world_projection ? &*loaded.world_projection : nullptr,
                low_angle_view ? render::CourseFreeCameraPreset::low_angle
                               : render::CourseFreeCameraPreset::survey,
                show_triangle_mesh)) {
            return true;
        }
        raster_view.camera_x = (*centered)[0];
        raster_view.camera_y = (*centered)[1];
        raster_camera_source = "mini-map selection";
        if (show_course_map_surface) {
            reset_course_map_camera(camera, loaded, *course_overview,
                                    *centered, std::nullopt);
        } else {
            reset_course_free_camera(camera, loaded, *course_overview,
                                     *centered, std::nullopt, low_angle_view,
                                     show_triangle_mesh);
        }
        return true;
    };
    const auto move_free_camera_to_visible_surface = [&](float pointer_x,
                                                          float pointer_y) {
        int window_width = 0;
        int window_height = 0;
        int pixel_width = 0;
        int pixel_height = 0;
        if (!SDL_GetWindowSize(renderer.window(), &window_width,
                               &window_height) ||
            !SDL_GetWindowSizeInPixels(renderer.window(), &pixel_width,
                                       &pixel_height)) {
            throw std::runtime_error(
                std::string("could not query track window size: ") +
                SDL_GetError());
        }
        if (window_width <= 0 || window_height <= 0 || pixel_width <= 0 ||
            pixel_height <= 0 || !std::isfinite(pointer_x) ||
            !std::isfinite(pointer_y)) {
            return false;
        }
        const auto pixel_x = static_cast<double>(pointer_x) * pixel_width /
                             window_width;
        const auto pixel_y = static_cast<double>(pointer_y) * pixel_height /
                             window_height;
        const auto direction = camera.ray_direction_for_pixel(
            pixel_x, pixel_y, pixel_width, pixel_height);
        if (!direction) return false;
        const auto hit = render::intersect_course_surface_ray(
            loaded.world_mesh, camera.position(), *direction,
            show_triangle_mesh);
        if (!hit) return false;

        const auto clearance = low_angle_view
            ? render::course_low_angle_camera_clearance
            : 8.0;
        const std::array<double, 3> camera_position{
            hit->position[0], hit->position[1],
            hit->position[2] + clearance};
        camera.set_pose(camera_position, camera.yaw_degrees(),
                        camera.pitch_degrees());
        raster_camera_source = "surface click";
        std::ostringstream message;
        message << "free_camera_pick=visible_surface resource="
                << loaded.resource_id
                << " source="
                << (hit->surface == render::CourseSurfaceKind::course_faces
                        ? "course_faces"
                        : "heightfield")
                << " hit_world=" << std::fixed << std::setprecision(3)
                << hit->position[0] << ',' << hit->position[1] << ','
                << hit->position[2]
                << " camera_world=" << camera_position[0] << ','
                << camera_position[1] << ',' << camera_position[2]
                << " clearance=" << clearance << '\n';
        std::cout << message.str();
        return true;
    };
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                dragging_raster = false;
                key_down.fill(false);
                raster_drag_remainder_x = 0.0;
                raster_drag_remainder_y = 0.0;
                if (looking) {
                    looking = false;
                    (void)SDL_SetWindowRelativeMouseMode(renderer.window(), false);
                }
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                const auto key = event.key.key;
                const auto scancode = static_cast<std::size_t>(event.key.scancode);
                if (scancode < key_down.size()) key_down[scancode] = true;
                if (!event.key.repeat) {
                    if (key == SDLK_ESCAPE) running = false;
                    else if (key == SDLK_R) {
                        if (show_course_raster) {
                            dragging_raster = false;
                            show_course_overview = false;
                            raster_drag_remainder_x = 0.0;
                            raster_drag_remainder_y = 0.0;
                            const auto start = app::course_raster_start(
                                loaded.resource_id, loaded.payload,
                                course_raster_width, course_raster_height);
                            const auto reset_camera = options.raster_camera.value_or(
                                start.position);
                            raster_view = {reset_camera[0], reset_camera[1], 1.0};
                            raster_view.set_zoom(options.raster_zoom,
                                                 course_raster_width,
                                                 course_raster_height);
                            raster_camera_source = camera_source_label(
                                start.source, options.raster_camera.has_value());
                            raster_coverage = update_course_raster(
                                renderer, loaded, raster_view,
                                raster_camera_source,
                                show_course_coverage_overlay);
                        } else {
                            const auto start = app::course_raster_start(
                                loaded.resource_id, loaded.payload,
                                course_raster_width, course_raster_height);
                            const auto reset_camera = options.raster_camera.value_or(
                                start.position);
                            if (show_course_map_surface) {
                                reset_course_map_camera(
                                    camera, loaded, *course_overview, reset_camera,
                                    options.camera_pose);
                            } else {
                                reset_course_free_camera(
                                    camera, loaded, *course_overview,
                                    reset_camera, options.camera_pose,
                                    low_angle_view, show_triangle_mesh);
                            }
                        }
                    }
                    else if (key == SDLK_V) {
                        if (show_course_overview) {
                            show_course_overview = false;
                            raster_coverage = update_course_raster(
                                renderer, loaded, raster_view,
                                raster_camera_source,
                                show_course_coverage_overlay);
                        }
                        if (show_course_raster) {
                            show_course_raster = false;
                            if (show_course_map_surface) {
                                reset_course_map_camera(
                                    camera, loaded, *course_overview,
                                    {raster_view.camera_x, raster_view.camera_y},
                                    options.camera_pose);
                            } else {
                                reset_course_free_camera(
                                    camera, loaded, *course_overview,
                                    {raster_view.camera_x, raster_view.camera_y},
                                    options.camera_pose, low_angle_view,
                                    show_triangle_mesh);
                            }
                        } else {
                            const auto camera_position = camera.position();
                            const auto linked_camera = show_course_map_surface
                                ? course_raster_camera_from_map_position(
                                      *course_overview, camera_position)
                                : render::make_inferred_course_raster_camera_position(
                                      loaded.world_mesh, *course_overview,
                                      camera_position, course_raster_width,
                                      course_raster_height,
                                      loaded.world_projection
                                          ? &*loaded.world_projection
                                          : nullptr);
                            if (linked_camera) {
                                raster_view.camera_x = (*linked_camera)[0];
                                raster_view.camera_y = (*linked_camera)[1];
                                raster_camera_source = show_course_map_surface
                                    ? "free-camera map position"
                                    : "free-camera inferred terrain position";
                            }
                            show_course_raster = true;
                            show_course_overview = false;
                            raster_coverage = update_course_raster(
                                renderer, loaded, raster_view,
                                raster_camera_source,
                                show_course_coverage_overlay);
                        }
                        dragging_raster = false;
                    }
                    else if (key == SDLK_G) {
                        if (options.camera_pose) {
                            std::cout << "camera_preset_change=ignored"
                                      << " reason=explicit-camera-override\n";
                        } else if (show_course_map_surface) {
                            std::cout << "camera_preset_change=ignored"
                                      << " reason=source-grid-view-use-H-first\n";
                        } else {
                            if (!show_course_raster) {
                                const auto linked_camera =
                                    render::make_inferred_course_raster_camera_position(
                                        loaded.world_mesh, *course_overview,
                                        camera.position(), course_raster_width,
                                        course_raster_height,
                                        loaded.world_projection
                                            ? &*loaded.world_projection
                                            : nullptr);
                                if (linked_camera) {
                                    raster_view.camera_x = (*linked_camera)[0];
                                    raster_view.camera_y = (*linked_camera)[1];
                                }
                            }
                            low_angle_view = !low_angle_view;
                            show_course_raster = false;
                            show_course_overview = false;
                            dragging_raster = false;
                            reset_course_free_camera(
                                camera, loaded, *course_overview,
                                {raster_view.camera_x, raster_view.camera_y},
                                options.camera_pose, low_angle_view,
                                show_triangle_mesh);
                        }
                    }
                    else if (key == SDLK_O && show_course_raster) {
                        dragging_raster = false;
                        if (show_course_overview) {
                            show_course_overview = false;
                            raster_coverage = update_course_raster(
                                renderer, loaded, raster_view,
                                raster_camera_source,
                                show_course_coverage_overlay);
                        } else {
                            show_course_overview = true;
                            display_course_overview(renderer, *course_overview,
                                                    raster_view);
                        }
                    }
                    else if (key == SDLK_B && show_course_raster &&
                             !show_course_overview) {
                        show_course_coverage_overlay =
                            !show_course_coverage_overlay;
                        raster_coverage = update_course_raster(
                            renderer, loaded, raster_view,
                            raster_camera_source,
                            show_course_coverage_overlay);
                    }
                    else if (show_course_raster &&
                             (key == SDLK_EQUALS || key == SDLK_KP_PLUS)) {
                        change_raster_zoom(1.0);
                    }
                    else if (show_course_raster &&
                             (key == SDLK_MINUS || key == SDLK_KP_MINUS)) {
                        change_raster_zoom(-1.0);
                    }
                    else if (key == SDLK_F) wireframe = !wireframe;
                    else if (key == SDLK_H) {
                        show_course_map_surface = !show_course_map_surface;
                        if (show_course_map_surface) {
                            show_heightfield = false;
                            show_triangle_mesh = false;
                            show_axes = false;
                        } else {
                            show_heightfield = true;
                            show_axes = true;
                        }
                        if (!show_course_raster) {
                            const auto start = app::course_raster_start(
                                loaded.resource_id, loaded.payload,
                                course_raster_width, course_raster_height);
                            const auto reset_camera = options.raster_camera.value_or(
                                start.position);
                            if (show_course_map_surface) {
                                reset_course_map_camera(
                                    camera, loaded, *course_overview, reset_camera,
                                    options.camera_pose);
                            } else {
                                reset_course_free_camera(
                                    camera, loaded, *course_overview,
                                    reset_camera, options.camera_pose,
                                    low_angle_view, show_triangle_mesh);
                            }
                        }
                    }
                    else if (key == SDLK_T)
                        show_course_tile_map_overlay =
                            !show_course_tile_map_overlay;
                    else if (key == SDLK_N)
                        show_course_minimap = !show_course_minimap;
                    else if (key == SDLK_K)
                        show_liga_stage_selector = !show_liga_stage_selector;
                    else if (key == SDLK_M) {
                        const bool changed_from_course_map_surface =
                            show_course_map_surface;
                        if (show_course_map_surface) {
                            show_course_map_surface = false;
                            show_heightfield = true;
                            show_axes = true;
                        }
                        show_triangle_mesh = !show_triangle_mesh;
                        if (changed_from_course_map_surface &&
                            !show_course_raster) {
                            const auto start = app::course_raster_start(
                                loaded.resource_id, loaded.payload,
                                course_raster_width, course_raster_height);
                            reset_course_free_camera(
                                camera, loaded, *course_overview,
                                options.raster_camera.value_or(start.position),
                                options.camera_pose, low_angle_view,
                                show_triangle_mesh);
                        }
                    }
                    else if (key == SDLK_X) show_axes = !show_axes;
                    else if (key == SDLK_COMMA || key == SDLK_PERIOD) {
                        const auto selection =
                            app::adjacent_confirmed_liga_course_resource(
                                loaded.resource_id, key == SDLK_PERIOD);
                        if (selection) choose_course_resource(*selection);
                    } else if (key >= SDLK_0 && key <= SDLK_9) {
                        const auto selection = static_cast<std::size_t>(key - SDLK_0);
                        choose_course_resource(selection);
                    }
                }
                if (show_course_raster && !show_course_overview) {
                    std::int32_t pan_x{};
                    std::int32_t pan_y{};
                    auto pan_step = pan_distance(
                        (event.key.mod & SDL_KMOD_SHIFT) != 0 ? 512 : 16);
                    if (key == SDLK_W || key == SDLK_A || key == SDLK_S ||
                        key == SDLK_D) pan_step = pan_distance(128);
                    if (key == SDLK_LEFT) pan_x = -pan_step;
                    else if (key == SDLK_RIGHT) pan_x = pan_step;
                    else if (key == SDLK_UP) pan_y = -pan_step;
                    else if (key == SDLK_DOWN) pan_y = pan_step;
                    else if (key == SDLK_A) pan_x = -pan_step;
                    else if (key == SDLK_D) pan_x = pan_step;
                    else if (key == SDLK_W) pan_y = -pan_step;
                    else if (key == SDLK_S) pan_y = pan_step;
                    else if (key == SDLK_PAGEUP) pan_y = -static_cast<std::int32_t>(
                        raster_view.extent(course_raster_width,
                                           course_raster_height)[1]);
                    else if (key == SDLK_PAGEDOWN) pan_y = static_cast<std::int32_t>(
                        raster_view.extent(course_raster_width,
                                           course_raster_height)[1]);
                    if (pan_x != 0 || pan_y != 0) {
                        raster_view.camera_x = add_checked(raster_view.camera_x,
                                                           pan_x);
                        raster_view.camera_y = add_checked(raster_view.camera_y,
                                                           pan_y);
                        raster_camera_source = "manual pan";
                        raster_coverage = update_course_raster(
                            renderer, loaded, raster_view,
                            raster_camera_source,
                            show_course_coverage_overlay);
                    }
                }
            } else if (event.type == SDL_EVENT_KEY_UP) {
                const auto scancode = static_cast<std::size_t>(event.key.scancode);
                if (scancode < key_down.size()) key_down[scancode] = false;
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL &&
                       show_course_raster && !show_course_overview &&
                       event.wheel.y != 0.0F) {
                auto wheel_steps = static_cast<double>(event.wheel.y);
                if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                    wheel_steps = -wheel_steps;
                change_raster_zoom(wheel_steps);
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                const auto [selector_panel_hit, selector_resource] =
                    show_liga_stage_selector
                        ? stage_selector_pointer(event.button.x, event.button.y)
                        : std::pair<bool, std::optional<std::size_t>>{
                              false, std::nullopt};
                if (selector_panel_hit) {
                    if (selector_resource)
                        choose_course_resource(*selector_resource);
                } else if (show_course_raster) {
                    int window_width = 0;
                    int window_height = 0;
                    if (!SDL_GetWindowSize(renderer.window(), &window_width,
                                           &window_height)) {
                        throw std::runtime_error(
                            std::string("could not query track window size: ") +
                            SDL_GetError());
                    }
                    window_width = std::max(window_width, 1);
                    window_height = std::max(window_height, 1);
                    if (show_course_overview && course_overview) {
                        const auto rect = raster_content_rect(
                            window_width, window_height,
                            course_overview->width, course_overview->height);
                        recenter_from_overview(event.button.x, event.button.y,
                                               rect);
                    } else {
                        const auto extent = raster_view.extent(
                            course_raster_width, course_raster_height);
                        const auto rect = raster_content_rect(
                            window_width, window_height,
                            extent[0], extent[1]);
                        dragging_raster = event.button.x >= rect[0] &&
                            event.button.x < rect[0] + rect[2] &&
                            event.button.y >= rect[1] &&
                            event.button.y < rect[1] + rect[3];
                    }
                    raster_drag_remainder_x = 0.0;
                    raster_drag_remainder_y = 0.0;
                } else if (!looking) {
                    const auto minimap_selected =
                        show_course_minimap && recenter_from_minimap(
                            event.button.x, event.button.y);
                    if (!minimap_selected && show_heightfield &&
                        !show_course_map_surface) {
                        (void)move_free_camera_to_visible_surface(
                            event.button.x, event.button.y);
                    }
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT) {
                dragging_raster = false;
                raster_drag_remainder_x = 0.0;
                raster_drag_remainder_y = 0.0;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_RIGHT) {
                if (!show_course_raster) {
                    looking = true;
                    (void)SDL_SetWindowRelativeMouseMode(renderer.window(), true);
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_RIGHT) {
                looking = false;
                (void)SDL_SetWindowRelativeMouseMode(renderer.window(), false);
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                if (show_course_raster && !show_course_overview &&
                    dragging_raster) {
                    int window_width = 0;
                    int window_height = 0;
                    if (!SDL_GetWindowSize(renderer.window(), &window_width,
                                           &window_height)) {
                        throw std::runtime_error(
                            std::string("could not query track window size: ") +
                            SDL_GetError());
                    }
                    window_width = std::max(window_width, 1);
                    window_height = std::max(window_height, 1);
                    const auto extent = raster_view.extent(
                        course_raster_width, course_raster_height);
                    const auto rect = raster_content_rect(
                        window_width, window_height, extent[0], extent[1]);
                    const auto delta_x = app::course_raster_camera_delta_for_drag(
                        event.motion.xrel,
                        rect[2] / static_cast<double>(extent[0]),
                        raster_drag_remainder_x);
                    const auto delta_y = app::course_raster_camera_delta_for_drag(
                        event.motion.yrel,
                        rect[3] / static_cast<double>(extent[1]),
                        raster_drag_remainder_y);
                    if (delta_x != 0 || delta_y != 0) {
                        raster_view.camera_x = add_checked(
                            raster_view.camera_x, delta_x);
                        raster_view.camera_y = add_checked(
                            raster_view.camera_y, delta_y);
                        raster_camera_source = "manual drag";
                        raster_coverage = update_course_raster(
                            renderer, loaded, raster_view,
                            raster_camera_source,
                            show_course_coverage_overlay);
                    }
                } else if (looking) {
                    camera.look(event.motion.xrel, event.motion.yrel);
                }
            }
        }
        if (!running) break;

        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration<float>(now - previous_frame).count();
        previous_frame = now;
        if (!options.capture_path && !show_course_raster) {
            const auto forward = static_cast<float>(key_down[SDL_SCANCODE_W]) -
                                 static_cast<float>(key_down[SDL_SCANCODE_S]);
            const auto right = static_cast<float>(key_down[SDL_SCANCODE_D]) -
                               static_cast<float>(key_down[SDL_SCANCODE_A]);
            const auto vertical = static_cast<float>(key_down[SDL_SCANCODE_E]) -
                                  static_cast<float>(key_down[SDL_SCANCODE_Q]);
            const bool fast = key_down[SDL_SCANCODE_LSHIFT] ||
                              key_down[SDL_SCANCODE_RSHIFT];
            if (low_angle_view && !show_course_map_surface) {
                const auto previous_position = camera.position();
                const auto previous_height =
                    render::sample_course_surface_height(
                        loaded.world_mesh,
                        {previous_position[0], previous_position[1]},
                        show_triangle_mesh);
                // Ground-level course navigation should let the tile-defined
                // terrain pass at a pace that keeps nearby track detail usable.
                camera.move(forward, right, vertical, elapsed * 0.25F, fast,
                            true);
                const auto moved_position = camera.position();
                const auto moved_height =
                    render::sample_course_surface_height(
                        loaded.world_mesh,
                        {moved_position[0], moved_position[1]},
                        show_triangle_mesh);
                if (moved_height) {
                    const auto previous_clearance = previous_height
                        ? previous_position[2] - *previous_height
                        : render::course_low_angle_camera_clearance;
                    const auto clearance = std::max(
                        render::course_low_angle_camera_clearance,
                        previous_clearance +
                            moved_position[2] - previous_position[2]);
                    camera.set_pose(
                        {moved_position[0], moved_position[1],
                         *moved_height + clearance},
                        camera.yaw_degrees(), camera.pitch_degrees());
                }
            } else {
                camera.move(forward, right, vertical, elapsed, fast,
                            show_course_map_surface);
            }
        }

        int width = 0;
        int height = 0;
        if (!SDL_GetWindowSizeInPixels(renderer.window(), &width, &height))
            throw std::runtime_error(std::string("could not query track window size: ") +
                                     SDL_GetError());
        render::NativeTrackFrameOptions frame;
        frame.width = width;
        frame.height = height;
        frame.wireframe = wireframe;
        frame.show_heightfield = show_heightfield;
        frame.show_course_map_surface = show_course_map_surface;
        frame.show_course_tile_map_overlay = show_course_tile_map_overlay;
        frame.show_triangle_mesh = show_triangle_mesh;
        frame.show_course_face_texture =
            show_course_tile_map_overlay && loaded.source_texture_uploaded &&
            loaded.world_projection.has_value();
        frame.show_world_axes = show_axes;
        frame.show_course_raster = show_course_raster;
        frame.show_course_minimap = show_course_minimap &&
                                    !show_course_raster;
        frame.show_liga_stage_selector = show_liga_stage_selector;
        frame.selected_course_resource = loaded.resource_id;
        if (frame.show_course_minimap) {
            const auto linked_camera = show_course_map_surface
                ? course_raster_camera_from_map_position(
                      *course_overview, camera.position())
                : render::make_inferred_course_raster_camera_position(
                      loaded.world_mesh, *course_overview, camera.position(),
                      course_raster_width, course_raster_height,
                      loaded.world_projection ? &*loaded.world_projection
                                              : nullptr);
            if (linked_camera) {
                frame.course_minimap_marker_uv =
                    app::course_overview_marker_for_raster_camera(
                        (*linked_camera)[0], (*linked_camera)[1],
                        course_raster_width, course_raster_height,
                        course_overview->minimum_column,
                        course_overview->minimum_row,
                        course_overview->width, course_overview->height);
            }
        }
        renderer.draw(camera, frame);

        if (options.capture_path) {
            auto rgba = renderer.read_rgba(width, height);
            write_ppm(*options.capture_path, width, height, rgba);
            std::cout << "capture=" << options.capture_path->string()
                      << " size=" << width << 'x' << height << '\n';
            break;
        }
        renderer.present();
        if (now >= next_title_update) {
            SDL_SetWindowTitle(renderer.window(),
                make_title(loaded, camera, show_course_raster,
                           show_course_overview,
                           show_course_coverage_overlay, low_angle_view,
                           show_course_minimap, raster_view,
                           raster_camera_source,
                           raster_coverage, wireframe,
                           show_heightfield, show_course_map_surface,
                           show_triangle_mesh,
                           show_course_tile_map_overlay,
                           loaded.source_texture_uploaded &&
                               loaded.world_projection.has_value()).c_str());
            next_title_update = now + std::chrono::milliseconds(250);
        }
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const auto options = parse_options(argc, argv);
        if (!options) return 0;
        return run_viewer(*options);
    } catch (const std::exception& error) {
        std::cerr << "mcr_track_viewer: " << error.what() << '\n';
        return 1;
    }
}

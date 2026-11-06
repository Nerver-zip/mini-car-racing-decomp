#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"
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
    bool wireframe{};
    bool show_heightfield{true};
    bool show_triangle_mesh{true};
    bool show_course_raster{true};
};

struct LoadedCourse {
    std::size_t resource_id{};
    std::size_t resource_size{};
    std::vector<std::byte> encoded;
    formats::AsphaltDuellCoursePayloadView payload;
    render::TrackWorldMesh world_mesh;
};

constexpr std::array<std::size_t, 50U> course_candidate_resource_ids = [] {
    std::array<std::size_t, 50U> ids{};
    for (std::size_t i = 0U; i < 40U; ++i) ids[i] = i;
    for (std::size_t i = 0U; i < 10U; ++i) ids[40U + i] = 41U + i;
    return ids;
}();

[[nodiscard]] bool is_course_candidate_resource(std::size_t resource_id) {
    return std::find(course_candidate_resource_ids.begin(),
                     course_candidate_resource_ids.end(), resource_id) !=
           course_candidate_resource_ids.end();
}

[[nodiscard]] std::size_t adjacent_course_candidate_resource(
    std::size_t current_resource_id, bool next) {
    const auto current = std::find(course_candidate_resource_ids.begin(),
                                   course_candidate_resource_ids.end(),
                                   current_resource_id);
    if (current == course_candidate_resource_ids.end())
        throw std::logic_error("current course resource is not a table candidate");
    const auto current_index = static_cast<std::size_t>(
        std::distance(course_candidate_resource_ids.begin(), current));
    const auto next_index = next
        ? (current_index + 1U) % course_candidate_resource_ids.size()
        : (current_index + course_candidate_resource_ids.size() - 1U) %
              course_candidate_resource_ids.size();
    return course_candidate_resource_ids[next_index];
}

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
        << " [--dat PATH] [--track CANDIDATE_ID] [--wireframe] [--no-heightfield]"
        << " [--no-mesh] [--diagnostic] [--capture PATH.ppm]"
        << " [--camera X Y Z YAW_DEG PITCH_DEG] [--raster-camera X Y]\n"
        << "Loads one of 50 static selector-table candidate resources (0-39, 41-50)\n"
        << "from a local datfile.dat; this does not establish UI track selection.\n"
        << "Default view: partial course tile raster. Press V for the diagnostic"
        << " free-camera view.\n"
        << "Raster camera coordinates are course-raster pixels; --raster-camera"
        << " sets the initial/reset view. Arrow keys pan by 16 pixels.\n"
        << "Diagnostic controls: WASD move, Q/E lower/raise, mouse-look while holding"
        << " right mouse, Shift moves faster; R resets the camera.\n"
        << "0-9 select candidate IDs; comma/period select previous/next candidate.\n"
        << "F wireframe, H height samples, M triangle records,"
        << " X axes; Escape exits.\n"
        << "Recorded background comparisons: resource 0 at (5143,1925),"
        << " 293081/294400 exact; resource 2 at (5914,1463), 294350/294400"
        << " exact. Remaining differences are open.\n"
        << "Terrain uses an elevation color ramp; triangle records use a diagnostic"
        << " color. Neither is a recovered game material.\n"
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
                !is_course_candidate_resource(options.candidate_resource_id)) {
                throw std::runtime_error(
                    "--track must be a candidate resource ID from 0-39 or 41-50");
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
        } else if (arg == "--raster-camera" && i + 2 < argc) {
            std::array<std::int32_t, 2> camera{};
            if (!parse_int32(argv[++i], camera[0]) ||
                !parse_int32(argv[++i], camera[1])) {
                throw std::runtime_error(
                    "--raster-camera expects two signed 32-bit integers");
            }
            options.raster_camera = camera;
        } else if (arg == "--wireframe") {
            options.wireframe = true;
        } else if (arg == "--no-heightfield") {
            options.show_heightfield = false;
        } else if (arg == "--no-mesh") {
            options.show_triangle_mesh = false;
        } else if (arg == "--diagnostic") {
            options.show_course_raster = false;
        } else {
            print_usage(std::cerr, argv[0]);
            throw std::runtime_error("unknown or incomplete argument: " + std::string(arg));
        }
    }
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

void print_loaded_course(const LoadedCourse& course) {
    std::cout << "candidate_resource=" << course.resource_id
              << " resource_bytes=" << course.resource_size
              << " height_grid=" << course.payload.height_grid_dimension << 'x'
              << course.payload.height_grid_dimension
              << " triangle_vertices=" << course.payload.vertex_count
              << " triangle_faces=" << course.payload.face_count
              << " world_half_extent=" << course.payload.world_half_extent()
              << " elevation_range=[" << course.world_mesh.minimum_elevation << ','
              << course.world_mesh.maximum_elevation << "]"
              << " terrain_triangles=" << course.world_mesh.terrain_triangle_count
              << " geometry=diagnostic\n";
}

constexpr std::size_t course_raster_width = 640U;
constexpr std::size_t course_raster_height = 460U;
constexpr std::int32_t initial_course_camera_x = 5143;
constexpr std::int32_t initial_course_camera_y = 1925;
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

void update_course_raster(render::NativeTrackRenderer& renderer,
                          const LoadedCourse& course,
                          std::int32_t camera_x,
                          std::int32_t camera_y) {
    render::AsphaltDuellCourseTileMapRequest request;
    request.width = course_raster_width;
    request.height = course_raster_height;
    request.camera_x = camera_x;
    request.camera_y = camera_y;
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
    renderer.replace_course_raster_rgb565(image->width, image->height,
                                          image->pixels);
    std::cout << "course_raster=partial candidate_resource=" << course.resource_id
              << " size=" << image->width << 'x' << image->height
              << " camera=" << camera_x << ',' << camera_y << '\n';
}

[[nodiscard]] std::string make_title(const LoadedCourse& course,
                                     const render::FreeCamera& camera,
                                     bool source_raster,
                                     std::int32_t raster_camera_x,
                                     std::int32_t raster_camera_y,
                                     bool wireframe, bool heightfield, bool mesh) {
    std::ostringstream out;
    out << "Asphalt Duell candidate resource " << course.resource_id << " | view ";
    if (source_raster) {
        out << "course raster at " << raster_camera_x << ',' << raster_camera_y;
    } else {
        const auto position = camera.position();
        out << "diagnostic camera " << std::fixed << std::setprecision(1)
            << position[0] << ',' << position[1] << ',' << position[2];
    }
    out << " | " << (wireframe ? "wire" : "fill")
        << " height " << (heightfield ? "on" : "off")
        << " mesh " << (mesh ? "on" : "off");
    return out.str();
}

void select_course_candidate(std::ifstream& dat_file,
                             const formats::DatfileIndex& index,
                             std::size_t resource_id,
                             LoadedCourse& loaded,
                             render::NativeTrackRenderer& renderer,
                             render::FreeCamera& camera,
                             std::int32_t& raster_camera_x,
                             std::int32_t& raster_camera_y,
                             std::int32_t reset_camera_x,
                             std::int32_t reset_camera_y) {
    if (!is_course_candidate_resource(resource_id)) return;
    if (resource_id == loaded.resource_id) return;
    loaded = load_course(dat_file, index, resource_id);
    renderer.replace_scene(loaded.world_mesh);
    camera.reset();
    raster_camera_x = reset_camera_x;
    raster_camera_y = reset_camera_y;
    update_course_raster(renderer, loaded, raster_camera_x, raster_camera_y);
    print_loaded_course(loaded);
}

int run_viewer(const Options& options) {
    std::ifstream dat_file;
    const auto index = read_dat_index(options.dat_path, dat_file);
    auto loaded = load_course(dat_file, index, options.candidate_resource_id);
    print_loaded_course(loaded);

    render::NativeTrackRendererConfig renderer_config;
    renderer_config.hidden = options.capture_path.has_value();
    render::NativeTrackRenderer renderer(renderer_config);
    renderer.replace_scene(loaded.world_mesh);
    const auto initial_raster_camera = options.raster_camera.value_or(
        std::array<std::int32_t, 2>{initial_course_camera_x,
                                    initial_course_camera_y});
    auto raster_camera_x = initial_raster_camera[0];
    auto raster_camera_y = initial_raster_camera[1];
    update_course_raster(renderer, loaded, raster_camera_x, raster_camera_y);
    render::FreeCamera camera;
    camera.reset();
    if (options.camera_pose) {
        const auto& pose = *options.camera_pose;
        camera.set_pose({pose[0], pose[1], pose[2]}, pose[3], pose[4]);
    }

    bool running = true;
    bool looking = false;
    bool wireframe = options.wireframe;
    bool show_heightfield = options.show_heightfield;
    bool show_triangle_mesh = options.show_triangle_mesh;
    bool show_course_raster = options.show_course_raster;
    bool show_axes = true;
    auto previous_frame = std::chrono::steady_clock::now();
    auto next_title_update = previous_frame;

    if (!options.capture_path) {
        std::cout << "graphics=" << renderer.graphics_description()
                  << "\nControls: default course raster; arrows pan 16 px, R resets,"
                  << " V toggles diagnostic free camera. In diagnostic view: WASD,"
                  << " Q/E, RMB mouse look, Shift fast. 0-9 selects an ID and"
                  << " comma/period browse candidates; F wireframe, H heightfield,"
                  << " M mesh, X axes, Esc quit.\n";
    }

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto key = event.key.key;
                if (key == SDLK_ESCAPE) running = false;
                else if (key == SDLK_R) {
                    if (show_course_raster) {
                        raster_camera_x = initial_raster_camera[0];
                        raster_camera_y = initial_raster_camera[1];
                        update_course_raster(renderer, loaded, raster_camera_x,
                                             raster_camera_y);
                    } else {
                        camera.reset();
                    }
                }
                else if (key == SDLK_V) show_course_raster = !show_course_raster;
                else if (key == SDLK_F) wireframe = !wireframe;
                else if (key == SDLK_H) show_heightfield = !show_heightfield;
                else if (key == SDLK_M) show_triangle_mesh = !show_triangle_mesh;
                else if (key == SDLK_X) show_axes = !show_axes;
                else if (key == SDLK_COMMA || key == SDLK_PERIOD) {
                    const auto selection = adjacent_course_candidate_resource(
                        loaded.resource_id, key == SDLK_PERIOD);
                    select_course_candidate(dat_file, index, selection, loaded,
                                            renderer, camera, raster_camera_x,
                                            raster_camera_y,
                                            initial_raster_camera[0],
                                            initial_raster_camera[1]);
                } else if (key >= SDLK_0 && key <= SDLK_9) {
                    const auto selection = static_cast<std::size_t>(key - SDLK_0);
                    select_course_candidate(dat_file, index, selection, loaded,
                                            renderer, camera, raster_camera_x,
                                            raster_camera_y,
                                            initial_raster_camera[0],
                                            initial_raster_camera[1]);
                } else if (show_course_raster &&
                           (key == SDLK_LEFT || key == SDLK_RIGHT ||
                            key == SDLK_UP || key == SDLK_DOWN)) {
                    constexpr std::int32_t pan_step = 16;
                    const auto add_checked = [](std::int32_t value,
                                                std::int32_t delta) {
                        const auto candidate = static_cast<std::int64_t>(value) + delta;
                        return static_cast<std::int32_t>(std::clamp<std::int64_t>(
                            candidate, std::numeric_limits<std::int32_t>::min(),
                            std::numeric_limits<std::int32_t>::max()));
                    };
                    if (key == SDLK_LEFT)
                        raster_camera_x = add_checked(raster_camera_x, -pan_step);
                    else if (key == SDLK_RIGHT)
                        raster_camera_x = add_checked(raster_camera_x, pan_step);
                    else if (key == SDLK_UP)
                        raster_camera_y = add_checked(raster_camera_y, -pan_step);
                    else
                        raster_camera_y = add_checked(raster_camera_y, pan_step);
                    update_course_raster(renderer, loaded, raster_camera_x,
                                         raster_camera_y);
                }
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
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && looking) {
                camera.look(event.motion.xrel, event.motion.yrel);
            }
        }
        if (!running) break;

        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration<float>(now - previous_frame).count();
        previous_frame = now;
        if (!options.capture_path && !show_course_raster) {
            const auto* keys = SDL_GetKeyboardState(nullptr);
            const auto forward = static_cast<float>(keys[SDL_SCANCODE_W]) -
                                 static_cast<float>(keys[SDL_SCANCODE_S]);
            const auto right = static_cast<float>(keys[SDL_SCANCODE_D]) -
                               static_cast<float>(keys[SDL_SCANCODE_A]);
            const auto vertical = static_cast<float>(keys[SDL_SCANCODE_E]) -
                                  static_cast<float>(keys[SDL_SCANCODE_Q]);
            const bool fast = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
            camera.move(forward, right, vertical, elapsed, fast);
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
        frame.show_triangle_mesh = show_triangle_mesh;
        frame.show_world_axes = show_axes;
        frame.show_course_raster = show_course_raster;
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
                           raster_camera_x, raster_camera_y, wireframe,
                           show_heightfield, show_triangle_mesh).c_str());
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

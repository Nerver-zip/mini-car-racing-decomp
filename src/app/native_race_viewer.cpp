#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/app/native_drive_loop.hpp"
#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/formats/asphalt_duell_texture_bank.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"
#include "mcr/render/catalog_selection.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/scene_state.hpp"
#include "mcr/render/vehicle_mesh.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "mcr/render/explosion_overlay.hpp"
#include "mcr/render/time_trial_hud.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace mcr;

constexpr std::size_t raster_width = 640U;
constexpr std::size_t raster_height = 460U;

// Object 10's recovered 16-vertex low-poly fireball sphere (scene dump at
// tick 52; object +0x40 vertex array, +0x48 = 16 vertices). The face array is
// 18 records; the fireball is drawn through the type-0 mesh path and its
// per-face gradient is applied at render time.
constexpr std::array<std::array<std::int16_t, 3U>, 16U>
    destruction_fireball_vertices{{
        {{38, 77, 0}},   {{-38, 77, 0}},  {{38, 54, 54}},
        {{-38, 54, 54}}, {{38, 0, 77}},   {{-38, 0, 77}},
        {{38, -53, 54}}, {{-38, -53, 54}}, {{38, -76, 0}},
        {{-38, -76, 0}}, {{38, -53, -55}}, {{-38, -53, -55}},
        {{38, 0, -77}},  {{-38, 0, -77}}, {{38, 54, -55}},
        {{-38, 54, -55}},
    }};
constexpr std::uint32_t canonical_course_resource = 0U;
constexpr std::size_t canonical_vehicle_model = 2U;
constexpr std::int32_t canonical_vehicle_variant = 8;
constexpr std::int32_t captured_a1_viewport_offset_x = 320;
constexpr std::int32_t captured_a1_viewport_offset_y = 230;
// Analyst-selected conversion between the reconstructed plane and the DAT
// raster camera. No original runtime field-to-raster scale is known yet.
constexpr double drive_raster_pixels_per_vehicle_unit = 4.0;
// Inferred from the captured A1 start-lane direction: screen-space travel is
// rotated about 23 degrees upward from the raster's positive X axis.
constexpr double drive_raster_heading_offset_radians = -0.40;
constexpr std::array<std::uint32_t, 3U> observed_rgb565_masks{
    0xf800U, 0x07e0U, 0x001fU};
// Renderer +0x128/+0x12c/+0x130, captured at the A1 vehicle draw
// in the hash-pinned original. Reused with the captured view as an
// approximation while driving; live moving-camera values remain unknown.
constexpr std::array<std::int32_t, 3U> captured_a1_light{10498, 10498, 0};
constexpr std::array<std::uint32_t, 16U> captured_a1_main_matrix_bits{
    0x41c71f0cU, 0x41c71f0cU, 0x00000000U, 0x00000000U,
    0xc0752c2cU, 0x40752c2cU, 0x416e27dcU, 0x00000000U,
    0x413b1cdfU, 0xc13b1cdfU, 0x40c0a031U, 0x00000000U,
    0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U,
};
constexpr std::array<std::uint32_t, 16U> captured_a1_face_orientation_matrix_bits{
    0x3f3504f3U, 0x3f3504f3U, 0x00000000U, 0x00000000U,
    0xbe77a627U, 0x3e77a627U, 0x3f708fb2U, 0x00000000U,
    0x3f2a1a3fU, 0xbf2a1a3fU, 0x3eaf1d44U, 0x00000000U,
    0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U,
};

struct PreparedRaceBodySource {
    render::NativeRaceBodyPreparedVertices prepared_vertices;
    std::int32_t z_alignment_reference{};
};

struct DriveCaptureRequest {
    std::uint64_t tick{};
    std::filesystem::path path;
    bool captured{};
};

struct Options {
    std::filesystem::path dat_path{"extracted/asphalt-duell/datfile.dat"};
    std::filesystem::path executable_path{"original/asphalt-duell/AsphaltDuell.exe"};
    bool executable_explicit{};
    std::size_t initial_course{canonical_course_resource};
    std::size_t initial_model{canonical_vehicle_model};
    std::int32_t initial_variant{canonical_vehicle_variant};
    std::optional<std::filesystem::path> capture_path;
    std::optional<std::filesystem::path> original_record_trace_path;
    std::optional<std::filesystem::path> original_replay_path;
    std::optional<std::filesystem::path> original_live_replay_path;
    std::optional<std::filesystem::path> legacy_record_trace_path;
    std::optional<std::filesystem::path> legacy_replay_path;
    std::optional<std::filesystem::path> legacy_live_replay_path;
    std::optional<std::filesystem::path> drive_diagnostic_trace_path;
    std::vector<DriveCaptureRequest> drive_captures;
    std::int32_t projected_culling_mode{1};
    bool drive_mode{};
    bool time_trial{};
    std::size_t time_trial_laps{1};  // observed in the original Time Trial: [coord+0x41420] = 1
    std::size_t time_trial_start_stage{0};  // QA: retained green-start replays
    int best_time_centis{};  // --best-time-centis (profile record, see HUD evidence)
    bool best_time_centis_set{};
    std::optional<std::filesystem::path> profile_path;  // AsphaltDuell.ini
    bool legacy_drive_mode{};
    bool drive_diagnostics{};
    int width{1280};
    int height{800};
};

struct LoadedCourse {
    std::size_t resource_id{};
    std::vector<std::byte> encoded;
    formats::AsphaltDuellCoursePayloadView payload;
    std::array<std::int32_t, 2U> camera{};
    app::CourseRasterStartSource camera_source{
        app::CourseRasterStartSource::empty_map_fallback};
    render::AsphaltDuellCourseTileMapRenderCache render_cache;
    render::AsphaltDuellCourseTileMapImage raster;
    std::optional<render::NativeVisibilityMap> visibility;
};

struct LoadedVehicle {
    std::size_t model{};
    std::int32_t variant{};
    std::size_t dat_resource{};
    std::vector<std::byte> encoded_payload;
    formats::AsphaltDuellMeshPayloadView payload;
    render::VehicleMesh mesh;
    render::DiagnosticMaterial material;
    std::optional<PreparedRaceBodySource> prepared_race_body_source;
    std::optional<render::NativePickerProjection> race_projection;
};

struct NativeDriveSceneProfile {
    std::uint64_t scene_updates{};
    std::uint64_t raster_updates{};
    std::uint64_t raster_scroll_nanoseconds{};
    std::uint64_t background_upload_nanoseconds{};
    std::uint64_t projection_nanoseconds{};
    std::uint64_t visibility_nanoseconds{};
    std::uint64_t shadow_nanoseconds{};
};

[[nodiscard]] bool submit_projected_ground_shadow(
    render::NativeRenderer& renderer,
    const std::optional<render::NativeVisibilityMap>& visibility,
    std::array<std::int32_t, 2U> camera,
    const std::optional<render::NativeRaceGroundShadow>& shadow,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::uint16_t shadow_mask) {
    if (!shadow || !visibility || viewport_width <= 0 || viewport_height <= 0) {
        renderer.clear_race_ground_shadow();
        return true;
    }
    const auto clamped_left =
        std::clamp(shadow->bounds[0U], 0, viewport_width);
    const auto clamped_top =
        std::clamp(shadow->bounds[1U], 0, viewport_height - 1);
    const auto clamped_right =
        std::clamp(shadow->bounds[2U], clamped_left, viewport_width);
    const auto clamped_bottom =
        std::clamp(shadow->bounds[3U], clamped_top, viewport_height);
    auto shadow_runs = render::build_native_visibility_runs(
        visibility->grid(),
        {clamped_left, clamped_top, clamped_right, clamped_bottom},
        camera[0], camera[1]);
    const auto* ground =
        std::get_if<render::NativeVisibilityRuns>(&shadow_runs);
    if (!ground) {
        return false;
    }
    renderer.replace_race_ground_shadow(
        std::vector<render::NativeProjectedVertex>(
            shadow->polygon.begin(), shadow->polygon.end()),
        *ground, clamped_top, shadow_mask);
    return true;
}

[[nodiscard]] bool parse_size(std::string_view text, std::size_t& value) {
    if (text.empty()) return false;
    std::size_t parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return false;
    value = parsed;
    return true;
}

[[nodiscard]] bool parse_positive_int(std::string_view text, int& value) {
    std::size_t parsed{};
    if (!parse_size(text, parsed) || parsed == 0U || parsed > 16384U) return false;
    value = static_cast<int>(parsed);
    return true;
}

void print_usage(std::ostream& out, const char* executable) {
    out << "Usage: " << executable
        << " [--dat PATH] [--exe PATH] [--course 0-34] [--model 0-7]"
        << " [--variant 0-12] [--capture PATH.ppm] [--size WIDTH HEIGHT]\n"
        << " [--projected-culling off|normal|reversed] [--drive]"
        << " [--record-original-trace PATH.mcrtrace]"
        << " [--original-drive-replay PATH.mcrtrace]"
        << " [--original-drive-live-replay PATH.mcrtrace]\n"
        << " [--legacy-drive] [--legacy-record-trace PATH.mcrtrace]"
        << " [--legacy-drive-replay PATH.mcrtrace]"
        << " [--legacy-drive-live-replay PATH.mcrtrace]\n"
        << " [--time-trial] [--time-trial-laps N] [--time-trial-start-stage 0..3]"
        << " [--drive-diagnostics] [--drive-diagnostic-trace PATH.csv]"
        << " [--drive-capture-at TICK PATH.ppm]...\n"
        << "Displays the decoded original course raster with an original DAT vehicle.\n"
        << "Default reference: A1 resource 0, vehicle row 2 variant 8 (DAT 261).\n"
        << "Mode-1 vehicles default to the captured A1 matrix projection; exact vertex replay is verified only for the A1 reference.\n"
        << "Other vehicle rows and courses use this matrix diagnostically; P toggles the inspection orbit.\n"
        << "Diagnostic controls: 0-7 select vehicle row; Left/Right select variant;"
        << " comma/period select course; left-drag orbits the vehicle; wheel zooms;"
        << " R restores the A1 reference; Escape exits.\n"
        << "The A1 vehicle uses captured zero-angle body and wheel projection vertices."
        << " Non-A1 selections retain the A1 matrix as a diagnostic preview; their"
        << " original pose and Z alignment are unverified. P shows the centered"
        << " inspection orbit.\n"
        << "A1 background uses the observed raster camera (5143,1925). Other observed"
        << " states are A2 (5751,2261) and A3 (5914,1463); remaining course starts"
        << " are tile-coverage navigation positions.\n"
        << "--capture renders one hidden diagnostic frame and writes a PPM.\n"
        << "--drive starts keyboard driving on the selected course and vehicle"
        << " (W/Up, S/Down, A/Left, D/Right, R reset, Escape exit; 0-7 model,"
        << " [/] or PageUp/PageDown variant, comma/period course).\n"
        << "--record-original-trace writes an OriginalVehicleState replay.\n"
        << "--original-drive-replay plays an original-state tick trace as fast as rendering allows.\n"
        << "--original-drive-live-replay schedules original-state inputs on the live 120 Hz clock.\n"
        << "--legacy-drive explicitly selects the old VehicleState viewer path. Its v2 options are prefixed --legacy-.\n"
        << "--drive-diagnostics reports fixed-step, motion and render timings.\n"
        << "--drive-diagnostic-trace writes per-tick motion diagnostics to CSV.\n"
        << "--drive-capture-at captures a replay/live pose once its tick is reached.\n"
        << "--profile <AsphaltDuell.ini> reads the persisted 200-entry best-time table;\n"
        << "  course N uses tick index 160+N and ticks*100/120 centiseconds.\n";
}

[[nodiscard]] formats::AsphaltDuellProfile read_asphalt_duell_profile(
    const std::filesystem::path& path);

[[nodiscard]] Options parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const auto take = [&](const char* name) -> std::string_view {
            if (i + 1 >= argc) throw std::runtime_error(std::string("missing value for ") + name);
            return argv[++i];
        };
        if (arg == "--help" || arg == "-h") {
            print_usage(std::cout, argv[0]);
            std::exit(0);
        } else if (arg == "--drive") {
            options.drive_mode = true;
        } else if (arg == "--time-trial") {
            options.time_trial = true;
        } else if (arg == "--time-trial-laps") {
            std::size_t laps{};
            if (!parse_size(take("--time-trial-laps"), laps) || laps == 0U || laps > 99U)
                throw std::runtime_error("--time-trial-laps must be 1..99");
            options.time_trial_laps = laps;
        } else if (arg == "--time-trial-start-stage") {
            std::size_t stage{};
            if (!parse_size(take("--time-trial-start-stage"), stage) || stage > 3U)
                throw std::runtime_error(
                    "--time-trial-start-stage must be 0..3");
            options.time_trial_start_stage = stage;
        } else if (arg == "--best-time-centis") {
            std::size_t centis{};
            if (!parse_size(take("--best-time-centis"), centis) || centis > 9'999'999U)
                throw std::runtime_error("--best-time-centis must be 0..9999999");
            options.best_time_centis = static_cast<int>(centis);
            options.best_time_centis_set = true;
        } else if (arg == "--profile") {
            options.profile_path = std::filesystem::path(take("--profile"));
        } else if (arg == "--legacy-drive") {
            options.legacy_drive_mode = true;
        } else if (arg == "--record-original-trace") {
            options.original_record_trace_path =
                std::filesystem::path(take("--record-original-trace"));
        } else if (arg == "--original-drive-replay") {
            options.original_replay_path =
                std::filesystem::path(take("--original-drive-replay"));
        } else if (arg == "--original-drive-live-replay") {
            options.original_live_replay_path =
                std::filesystem::path(take("--original-drive-live-replay"));
        } else if (arg == "--legacy-record-trace") {
            options.legacy_record_trace_path =
                std::filesystem::path(take("--legacy-record-trace"));
        } else if (arg == "--legacy-drive-replay") {
            options.legacy_replay_path =
                std::filesystem::path(take("--legacy-drive-replay"));
        } else if (arg == "--legacy-drive-live-replay") {
            options.legacy_live_replay_path =
                std::filesystem::path(take("--legacy-drive-live-replay"));
        } else if (arg == "--drive-diagnostics") {
            options.drive_diagnostics = true;
        } else if (arg == "--drive-diagnostic-trace") {
            options.drive_diagnostic_trace_path =
                std::filesystem::path(take("--drive-diagnostic-trace"));
        } else if (arg == "--drive-capture-at") {
            std::size_t tick{};
            if (!parse_size(take("--drive-capture-at"), tick))
                throw std::runtime_error("--drive-capture-at tick must be an unsigned integer");
            options.drive_captures.push_back({
                static_cast<std::uint64_t>(tick),
                std::filesystem::path(take("--drive-capture-at")), false});
        } else if (arg == "--dat") {
            options.dat_path = take("--dat");
        } else if (arg == "--exe") {
            options.executable_path = take("--exe");
            options.executable_explicit = true;
        } else if (arg == "--course") {
            if (!parse_size(take("--course"), options.initial_course) ||
                options.initial_course >= app::confirmed_liga_stage_count)
                throw std::runtime_error("--course must select a confirmed Liga A-G resource (0-34)");
        } else if (arg == "--model") {
            if (!parse_size(take("--model"), options.initial_model) ||
                options.initial_model >= formats::asphalt_duell_vehicle_model_count)
                throw std::runtime_error("--model must be in the range 0-7");
        } else if (arg == "--variant") {
            std::size_t parsed{};
            if (!parse_size(take("--variant"), parsed) ||
                parsed >= formats::asphalt_duell_vehicle_variant_count)
                throw std::runtime_error("--variant must be in the range 0-12");
            options.initial_variant = static_cast<std::int32_t>(parsed);
        } else if (arg == "--capture") {
            options.capture_path = std::filesystem::path(take("--capture"));
        } else if (arg == "--projected-culling") {
            const auto mode = take("--projected-culling");
            if (mode == "off") options.projected_culling_mode = 0;
            else if (mode == "normal") options.projected_culling_mode = 1;
            else if (mode == "reversed") options.projected_culling_mode = 2;
            else throw std::runtime_error(
                "--projected-culling must be off, normal, or reversed");
        } else if (arg == "--size") {
            const auto width = take("--size");
            const auto height = take("--size");
            if (!parse_positive_int(width, options.width) ||
                !parse_positive_int(height, options.height))
                throw std::runtime_error("--size dimensions must be in the range 1-16384");
        } else {
            print_usage(std::cerr, argv[0]);
            throw std::runtime_error("unknown argument: " + std::string(arg));
        }
    }
    const bool original_trace = options.original_record_trace_path ||
                                options.original_replay_path ||
                                options.original_live_replay_path;
    const bool legacy_trace = options.legacy_record_trace_path ||
                              options.legacy_replay_path ||
                              options.legacy_live_replay_path;
    if (options.drive_mode && options.legacy_drive_mode) {
        throw std::runtime_error("--drive and --legacy-drive are mutually exclusive");
    }
    if (options.time_trial && !options.drive_mode) {
        throw std::runtime_error("--time-trial requires --drive");
    }
    if (original_trace && !options.drive_mode) {
        throw std::runtime_error("original trace options require --drive");
    }
    if (legacy_trace && !options.legacy_drive_mode) {
        throw std::runtime_error("legacy v2 trace options require --legacy-drive");
    }
    if (options.original_record_trace_path &&
        (options.original_replay_path || options.original_live_replay_path)) {
        throw std::runtime_error("original replay cannot be combined with recording");
    }
    if (options.original_replay_path && options.original_live_replay_path) {
        throw std::runtime_error("original replay modes are mutually exclusive");
    }
    if (options.legacy_record_trace_path &&
        (options.legacy_replay_path || options.legacy_live_replay_path)) {
        throw std::runtime_error("legacy replay cannot be combined with recording");
    }
    if (options.legacy_replay_path && options.legacy_live_replay_path) {
        throw std::runtime_error("legacy replay modes are mutually exclusive");
    }
    if ((options.drive_diagnostics || options.drive_diagnostic_trace_path ||
         !options.drive_captures.empty()) &&
        !(options.drive_mode || options.legacy_drive_mode)) {
        throw std::runtime_error("drive diagnostics and captures require a drive mode");
    }
    if ((options.drive_mode || options.legacy_drive_mode) && options.capture_path) {
        throw std::runtime_error("--capture cannot be combined with drive mode");
    }
    for (const auto* path : {&options.original_record_trace_path,
                             &options.original_replay_path,
                             &options.original_live_replay_path,
                             &options.legacy_record_trace_path,
                             &options.legacy_replay_path,
                             &options.legacy_live_replay_path}) {
        if (*path && (*path)->empty()) {
            throw std::runtime_error("replay/record path must not be empty");
        }
    }
    if (options.drive_diagnostic_trace_path &&
        options.drive_diagnostic_trace_path->empty()) {
        throw std::runtime_error("--drive-diagnostic-trace requires a non-empty path");
    }
    for (const auto& capture : options.drive_captures) {
        if (capture.path.empty()) {
            throw std::runtime_error("--drive-capture-at requires a non-empty path");
        }
    }
    if (options.profile_path && !options.best_time_centis_set) {
        const auto profile = read_asphalt_duell_profile(*options.profile_path);
        if (const auto best = formats::asphalt_duell_profile_best_centis(
                profile, options.initial_course)) {
            options.best_time_centis = *best;
        }
    }
    return options;
}

[[nodiscard]] simulation::VehicleReplay read_vehicle_replay(
    const std::filesystem::path& path) {
    constexpr std::uintmax_t maximum_replay_bytes = 16U * 1024U * 1024U;
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_replay_bytes) {
        throw std::runtime_error("drive replay exceeds the 16 MiB input limit: " +
                                 path.string());
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open drive replay: " + path.string());
    std::string encoded((std::istreambuf_iterator<char>(file)),
                        std::istreambuf_iterator<char>());
    if (file.bad()) {
        throw std::runtime_error("could not read drive replay: " + path.string());
    }
    const auto parsed = simulation::parse_vehicle_replay(encoded);
    if (const auto* replay = std::get_if<simulation::VehicleReplay>(&parsed)) {
        return *replay;
    }
    const auto& error = std::get<simulation::VehicleReplayParseError>(parsed);
    throw std::runtime_error("drive replay rejected at line " +
        std::to_string(error.line) + ": " + error.message);
}

[[nodiscard]] simulation::OriginalVehicleReplay read_original_vehicle_replay(
    const std::filesystem::path& path) {
    constexpr std::uintmax_t maximum_replay_bytes = 16U * 1024U * 1024U;
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_replay_bytes) {
        throw std::runtime_error("original drive replay exceeds the 16 MiB limit: " +
                                 path.string());
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open original replay: " + path.string());
    std::string encoded((std::istreambuf_iterator<char>(file)),
                        std::istreambuf_iterator<char>());
    if (file.bad()) throw std::runtime_error("could not read original replay: " + path.string());
    const auto parsed = simulation::parse_original_vehicle_replay(encoded);
    if (const auto* replay =
            std::get_if<simulation::OriginalVehicleReplay>(&parsed)) {
        return *replay;
    }
    const auto& error =
        std::get<simulation::OriginalVehicleReplayParseError>(parsed);
    throw std::runtime_error("original replay rejected at line " +
        std::to_string(error.line) + ": " + error.message);
}

[[nodiscard]] formats::AsphaltDuellProfile read_asphalt_duell_profile(
    const std::filesystem::path& path) {
    constexpr std::uintmax_t maximum_profile_bytes = 64U * 1024U;
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_profile_bytes) {
        throw std::runtime_error("profile exceeds the 64 KiB input limit: " +
                                 path.string());
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open profile: " + path.string());
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        file.read(reinterpret_cast<char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    if (!file) throw std::runtime_error("could not read profile: " + path.string());

    const auto parsed = formats::parse_asphalt_duell_profile(bytes);
    if (const auto* profile =
            std::get_if<formats::AsphaltDuellProfile>(&parsed)) {
        return *profile;
    }
    const auto& error = std::get<formats::AsphaltDuellProfileError>(parsed);
    if (error.code == formats::AsphaltDuellProfileErrorCode::too_small) {
        throw std::runtime_error("profile is smaller than the 0x1a54-byte "
                                 "AsphaltDuell.ini format: " + path.string());
    }
    throw std::runtime_error("unsupported profile version " +
                             std::to_string(error.version) + " (expected 2): " +
                             path.string());
}

[[nodiscard]] formats::DatfileIndex read_dat_index(
    const std::filesystem::path& path, std::ifstream& file) {
    const auto size = std::filesystem::file_size(path);
    if (size < formats::datfile_index_size)
        throw std::runtime_error("DAT file is smaller than its index table: " + path.string());
    file.open(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    std::array<std::byte, formats::datfile_index_size> bytes{};
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size()))
        throw std::runtime_error("could not read DAT index table");
    const auto parsed = formats::parse_datfile_index(bytes, size);
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    return *index;
}

[[nodiscard]] std::vector<std::byte> read_resource(
    std::ifstream& file, const formats::DatfileIndex& index,
    std::size_t resource_id, std::size_t maximum_size, const char* type) {
    const auto extent = index.entry(resource_id);
    if (!extent) throw std::runtime_error(std::string(type) + " resource is outside DAT index");
    if (extent->length > maximum_size)
        throw std::runtime_error(std::string(type) + " resource exceeds the bounded decoder limit");
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size()))
        throw std::runtime_error(std::string("could not read indexed ") + type + " resource");
    return bytes;
}

[[nodiscard]] render::AsphaltDuellPixelFormatFields pixel_format_fields() {
    const auto result = render::make_asphalt_duell_pixel_format_fields(
        observed_rgb565_masks);
    const auto* fields =
        std::get_if<render::AsphaltDuellPixelFormatFields>(&result);
    if (fields == nullptr) throw std::runtime_error("captured RGB565 masks were rejected");
    return *fields;
}

[[nodiscard]] render::AsphaltDuellCourseTileMapImage render_course_raster(
    const formats::AsphaltDuellCoursePayloadView& payload,
    std::array<std::int32_t, 2U> camera,
    render::AsphaltDuellCourseTileMapRenderCache& cache) {
    const auto rendered = render::render_asphalt_duell_course_tile_map_rgb565(
        payload, pixel_format_fields(),
        {raster_width, raster_height, camera[0], camera[1], 0U}, cache);
    const auto* raster =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&rendered);
    if (raster == nullptr) {
        const auto& error = std::get<render::AsphaltDuellCourseTileMapError>(rendered);
        throw std::runtime_error("course raster failed at row " +
            std::to_string(error.row) + ", column " +
            std::to_string(error.column) + ", resource offset " +
            std::to_string(error.resource_offset) + " (error " +
            std::to_string(static_cast<int>(error.code)) + ")");
    }
    return *raster;
}

[[nodiscard]] render::AsphaltDuellCourseTileMapImage scroll_course_raster(
    const formats::AsphaltDuellCoursePayloadView& payload,
    const render::AsphaltDuellCourseTileMapImage& previous,
    std::array<std::int32_t, 2U> previous_camera,
    std::array<std::int32_t, 2U> next_camera,
    render::AsphaltDuellCourseTileMapRenderCache& cache) {
    const auto rendered = render::scroll_asphalt_duell_course_tile_map_rgb565(
        payload, pixel_format_fields(), previous, previous_camera, next_camera,
        cache);
    const auto* raster =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&rendered);
    if (raster == nullptr) {
        const auto& error = std::get<render::AsphaltDuellCourseTileMapError>(rendered);
        throw std::runtime_error("scrolled course raster failed at row " +
            std::to_string(error.row) + ", column " +
            std::to_string(error.column) + ", resource offset " +
            std::to_string(error.resource_offset) + " (error " +
            std::to_string(static_cast<int>(error.code)) + ")");
    }
    return *raster;
}

[[nodiscard]] LoadedCourse load_course(std::ifstream& file,
                                       const formats::DatfileIndex& index,
                                       std::size_t resource_id) {
    LoadedCourse result;
    result.resource_id = resource_id;
    result.encoded = read_resource(file, index, resource_id,
        formats::asphalt_duell_course_max_payload_size, "course");
    const auto parsed = formats::decode_asphalt_duell_course_payload(result.encoded);
    const auto* payload = std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (payload == nullptr) {
        const auto& error = std::get<formats::AsphaltDuellCourseError>(parsed);
        throw std::runtime_error("course decoder rejected offset " +
            std::to_string(error.offset) + " (error " +
            std::to_string(static_cast<int>(error.code)) + ")");
    }
    result.payload = *payload;
    result.visibility = render::decode_native_visibility_map(result.encoded);
    const auto start = app::course_raster_start(resource_id, result.payload,
                                                raster_width, raster_height);
    result.camera = start.position;
    result.camera_source = start.source;
    result.raster = render_course_raster(
        result.payload, result.camera, result.render_cache);
    return result;
}

[[nodiscard]] std::optional<render::PinnedWheelTexture> load_wheel_texture(
    const Options& options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " + options.executable_path.string());
        std::cerr << "wheel_texture=unavailable executable_missing diagnostic_fallback\n";
        return std::nullopt;
    }
    const auto decoded = render::load_pinned_wheel_texture(options.executable_path);
    const auto* texture = std::get_if<render::PinnedWheelTexture>(&decoded);
    if (texture == nullptr) {
        const auto& error = std::get<render::PinnedWheelTextureError>(decoded);
        if (error.code == render::PinnedWheelTextureErrorCode::digest_mismatch)
            throw std::runtime_error("wheel texture executable SHA-256 is not the pinned build");
        throw std::runtime_error("could not decode pinned executable wheel texture");
    }
    return *texture;
}

[[nodiscard]] render::PinnedSmokeNoiseTable load_smoke_noise_table(
    const Options& options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " + options.executable_path.string());
        std::cerr << "smoke_noise_table=unavailable executable_missing uniform_fallback\n";
        return render::fallback_smoke_noise_table();
    }
    const auto loaded = render::load_pinned_smoke_noise_table(options.executable_path);
    const auto* table = std::get_if<render::PinnedSmokeNoiseTable>(&loaded);
    if (table == nullptr) {
        const auto& error = std::get<render::PinnedWheelTextureError>(loaded);
        if (error.code == render::PinnedWheelTextureErrorCode::digest_mismatch)
            throw std::runtime_error("smoke noise executable SHA-256 is not the pinned build");
        throw std::runtime_error("could not read pinned executable smoke noise table");
    }
    return *table;
}

using DestructionMeshArray = std::array<
    formats::AsphaltDuellDestructionMesh,
    formats::asphalt_duell_destruction_mesh_count>;

[[nodiscard]] std::optional<DestructionMeshArray> load_destruction_meshes(
    const Options& options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " +
                                     options.executable_path.string());
        std::cerr << "destruction_meshes=unavailable executable_missing\n";
        return std::nullopt;
    }
    std::ifstream file(options.executable_path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("could not open pinned executable for "
                                 "destruction meshes: " +
                                 options.executable_path.string());
    }
    std::vector<std::byte> bytes;
    char byte = 0;
    while (file.get(byte)) {
        bytes.push_back(static_cast<std::byte>(byte));
    }
    if (bytes.empty()) {
        throw std::runtime_error("pinned executable is empty: " +
                                 options.executable_path.string());
    }
    const auto parsed =
        formats::parse_asphalt_duell_destruction_meshes(bytes);
    if (const auto* meshes = std::get_if<DestructionMeshArray>(&parsed)) {
        return *meshes;
    }
    const auto& error =
        std::get<formats::AsphaltDuellDestructionMeshError>(parsed);
    throw std::runtime_error(
        "could not decode pinned executable destruction mesh " +
        std::to_string(error.mesh_index) + " (error " +
        std::to_string(static_cast<int>(error.code)) + ")");
}

[[nodiscard]] std::array<float, 16U> captured_a1_main_matrix() {
    // Captured from the mode-1 renderer's +0x204 matrix for FUN_00413700
    // (RVA 0x13700), group zero, in pinned AsphaltDuell.exe SHA-256
    // 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af.
    // Capture run 20261110T223240Z-89518 artifact mcr08-body-matrix-204.bin
    // SHA-256 68a27647345268882309ef2f0d38ea24e50cc915d8247ac2511d3fdeb22bec71.
    std::array<float, 16U> matrix{};
    for (std::size_t index = 0U; index < matrix.size(); ++index) {
        matrix[index] = std::bit_cast<float>(captured_a1_main_matrix_bits[index]);
    }
    return matrix;
}

[[nodiscard]] std::array<float, 16U> captured_a1_face_orientation_matrix() {
    // Captured from renderer +0x244 in the same pinned A1 mode-1 sample as
    // +0x204. The rotation-only matrix is consumed by FUN_00413e40's normal
    // orientation gate; it is not the scaled projection matrix.
    std::array<float, 16U> matrix{};
    for (std::size_t index = 0U; index < matrix.size(); ++index) {
        matrix[index] = std::bit_cast<float>(
            captured_a1_face_orientation_matrix_bits[index]);
    }
    return matrix;
}

[[nodiscard]] LoadedVehicle load_vehicle(
    std::ifstream& file, const formats::DatfileIndex& index,
    std::size_t model, std::int32_t variant,
    const std::optional<render::PinnedWheelTexture>& wheel_texture) {
    const auto resource_id = formats::asphalt_duell_vehicle_model_resource_id(model, variant);
    if (!resource_id) throw std::runtime_error("unsupported vehicle model or variant");
    auto encoded = read_resource(file, index, *resource_id,
        formats::asphalt_duell_mesh_max_payload_size, "vehicle");
    const auto decoded = formats::decode_asphalt_duell_mesh_payload(encoded);
    const auto* payload = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (payload == nullptr) throw std::runtime_error("vehicle mesh payload decoder rejected the resource");
    const auto prepared_mesh = render::prepare_vehicle_mesh(*payload);
    const auto* mesh = std::get_if<render::VehicleMesh>(&prepared_mesh);
    if (mesh == nullptr) throw std::runtime_error("vehicle geometry preparation rejected the resource");
    std::optional<PreparedRaceBodySource> prepared_race_body_source;
    std::optional<render::NativePickerProjection> race_projection;
    const bool canonical_a1_vehicle = model == canonical_vehicle_model &&
                                     variant == canonical_vehicle_variant;
    if (payload->mode == 1U && mesh->native_wheels) {
        // Renderer +0x2e0 is the sixth stack argument of the mode-1 loader
        // FUN_00417ae0 (stored at VA 0x417af9). Its callers pass 0 (0x424d3b) or a
        // table that is 0 for model rows 0-6 (0x41e4b5), and live B1 captures read
        // +0x2e0 == 0 for models 1 and 4. The earlier "source minimum" inference
        // matched only DAT 261 and shifted other models vertically.
        // Caller table at VA 0x41e3c6-0x41e3f7 (indexed by the model row): 0 for
        // rows 0-6 and -89 (0xffffffa7) for row 7; live +0x2e0 reads: 0 (models
        // 1, 4, 6) and 0xffffffa7 (model 7).
        const std::int32_t z_alignment_reference =
            model == 7U ? -89 : 0;
        const auto prepared_body = render::prepare_native_race_body_source_vertices(
            *payload, z_alignment_reference, true);
        const auto* source = std::get_if<render::NativeRaceBodyPreparedVertices>(
            &prepared_body);
        if (source == nullptr) {
            if (canonical_a1_vehicle) {
                throw std::runtime_error(
                    "canonical A1 vehicle source translation could not be prepared");
            }
        } else {
            prepared_race_body_source = PreparedRaceBodySource{
                *source, z_alignment_reference};
            if (canonical_a1_vehicle &&
                (source->translation.x != 0 || source->translation.y != 138 ||
                 source->translation.z != 0)) {
                throw std::runtime_error(
                    "A1 DAT 261 source translation differs from captured (0,138,0)");
            }

            const auto main_matrix = captured_a1_main_matrix();
            const auto face_orientation_matrix =
                captured_a1_face_orientation_matrix();
            const auto projected_result = render::project_native_race_vehicle_zero_angle(
                *payload, *mesh->native_wheels, main_matrix,
                z_alignment_reference, face_orientation_matrix);
            const auto* projected =
                std::get_if<render::NativePickerProjection>(&projected_result);
            if (projected != nullptr) {
                auto placed = *projected;
                const auto clipping_succeeded =
                    render::apply_native_main_viewport_mode1(
                        placed, static_cast<std::int32_t>(raster_width),
                        static_cast<std::int32_t>(raster_height),
                        captured_a1_viewport_offset_x,
                        captured_a1_viewport_offset_y);
                if (clipping_succeeded) {
                    if (canonical_a1_vehicle &&
                        (placed.bounds.x_origin != 285 ||
                         placed.bounds.y_origin != 202 ||
                         placed.bounds.width != 170 ||
                         placed.bounds.height != 36)) {
                        throw std::runtime_error(
                            "captured A1 full vehicle bounds differ from (285,202,170,36)");
                    }
                    race_projection = std::move(placed);
                } else if (canonical_a1_vehicle) {
                    throw std::runtime_error(
                        "captured A1 vehicle projection was clipped out of view");
                }
            } else if (canonical_a1_vehicle) {
                throw std::runtime_error(
                    "captured A1 body and wheel projection could not be prepared");
            }
        }
    } else if (canonical_a1_vehicle) {
        throw std::runtime_error(
            "canonical A1 vehicle lacks mode-1 body or wheel source data");
    }
    const auto prepared_material = render::prepare_material_diagnostic(*payload);
    const auto* material = std::get_if<render::DiagnosticMaterial>(&prepared_material);
    if (material == nullptr) throw std::runtime_error("vehicle material preparation rejected the resource");
    auto material_copy = *material;
    if (wheel_texture && !render::append_pinned_wheel_texture(material_copy, *wheel_texture))
        throw std::runtime_error("pinned wheel texture could not bind its palette");
    return {model, variant, *resource_id, std::move(encoded), *payload, *mesh,
            std::move(material_copy), std::move(prepared_race_body_source),
            std::move(race_projection)};
}

void write_ppm(const std::filesystem::path& path, int width, int height,
               const std::vector<std::uint8_t>& rgba) {
    const auto expected = static_cast<std::size_t>(width) *
                         static_cast<std::size_t>(height) * 4U;
    if (width <= 0 || height <= 0 || rgba.size() != expected)
        throw std::runtime_error("capture buffer dimensions are invalid");
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not create capture: " + path.string());
    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (std::size_t i = 0U; i < rgba.size(); i += 4U) {
        file.put(static_cast<char>(rgba[i]));
        file.put(static_cast<char>(rgba[i + 1U]));
        file.put(static_cast<char>(rgba[i + 2U]));
    }
    if (!file) throw std::runtime_error("failed while writing capture");
}

[[nodiscard]] const char* camera_source_name(app::CourseRasterStartSource source) {
    switch (source) {
    case app::CourseRasterStartSource::observed_game_camera: return "observed-game-camera";
    case app::CourseRasterStartSource::tile_coverage_navigation_start:
        return "tile-coverage-navigation-start";
    case app::CourseRasterStartSource::empty_map_fallback: return "empty-map-fallback";
    }
    return "unknown";
}

void report_state(
    const LoadedCourse& course, const LoadedVehicle& vehicle,
    std::string_view graphics_description, bool projection_enabled,
    const render::NativePickerProjection* race_projection,
    std::int32_t projected_culling_mode) {
    const bool projection_available = race_projection != nullptr &&
        vehicle.prepared_race_body_source.has_value();
    const bool canonical_a1 = course.resource_id == canonical_course_resource &&
        vehicle.model == canonical_vehicle_model &&
        vehicle.variant == canonical_vehicle_variant;
    const bool projection_active = projection_available && projection_enabled;
    const auto stage = app::confirmed_course_stage(course.resource_id);
    std::cout << "scene="
              << (projection_active
                      ? (canonical_a1 ? "captured-a1-mode1-vehicle-projection"
                                      : "diagnostic-a1-camera-vehicle-projection")
                      : "provisional-diagnostic-composite")
              << " course_resource=" << course.resource_id;
    if (stage) std::cout << " liga=" << stage->liga << " stage="
                         << static_cast<unsigned>(stage->stage);
    std::cout << " course_camera=" << course.camera[0] << ',' << course.camera[1]
              << " course_camera_source=" << camera_source_name(course.camera_source)
              << " background=" << course.raster.width << 'x' << course.raster.height
              << " rgb565_pixels=" << course.raster.pixels.size()
              << " vehicle_model=" << vehicle.model
              << " vehicle_variant=" << vehicle.variant
              << " vehicle_dat_resource=" << vehicle.dat_resource
              << " vehicle_vertices=" << vehicle.mesh.source_vertices.size()
              << " vehicle_faces=" << vehicle.mesh.faces.size()
              << " vehicle_triangles=" << vehicle.mesh.triangle_count
              << " viewport=" << course.raster.width << 'x' << course.raster.height
              << " graphics=" << graphics_description << '\n';
    if (const auto attrs = simulation::original_vehicle_attributes(vehicle.model)) {
        const auto stats = simulation::compute_original_vehicle_ui_stats(vehicle.model);
        std::cout << "original_vehicle_attributes=model=" << attrs->model_index
                  << " name=" << attrs->name_en
                  << " drive_power=" << attrs->drive_power_or_speed
                  << " raw_accel=" << attrs->raw_acceleration
                  << " drag=" << attrs->drag_coefficient
                  << " roll=" << attrs->rolling_resistance
                  << " steer_sens=" << attrs->steering_sensitivity
                  << " armor=" << attrs->armor_units
                  << " ui_metric=" << attrs->ui_speed_metric;
        if (stats) {
            std::cout << " ui_armor=" << stats->armor_norm
                      << " ui_traction=" << stats->traction_norm
                      << " ui_accel=" << stats->acceleration_norm
                      << " ui_speed=" << stats->speed_norm;
        }
        std::cout << '\n';
    }
    if (projection_active) {
        const auto& source_state = *vehicle.prepared_race_body_source;
        const auto& translation = source_state.prepared_vertices.translation;
        const auto& bounds = race_projection->bounds;
        std::cout << "placement="
                  << (canonical_a1 ? "captured-a1-mode1-body-and-wheel-zero-angle"
                                   : "diagnostic-captured-a1-matrix-zero-angle")
                  << " source_translation=" << translation.x << ','
                  << translation.y << ',' << translation.z
                  << " z_alignment_reference="
                  << source_state.z_alignment_reference
                  << " z_alignment_reference_source=caller-table-0x41e3c6"
                  << " offsets=" << captured_a1_viewport_offset_x << ','
                  << captured_a1_viewport_offset_y
                  << " offsets_source=renderer+0x0c/+0x10-numeric-replay"
                  << " projected_vertices=" << race_projection->vertices.size()
                  << " bounds=" << bounds.x_origin << ',' << bounds.y_origin << ','
                  << bounds.width << ',' << bounds.height
                  << " culling="
                  << (projected_culling_mode == 0 ? "off"
                      : projected_culling_mode == 1 ? "source-face-normal-dot"
                                                     : "reversed-screen-winding")
                  << " culling_evidence=FUN_00413e40-RVA-0x13e40-with-captured-0x244-matrix"
                  << " status="
                  << (canonical_a1
                          ? "A1-zero-angle-vertex-projection-replayed;face-gate-and-painter-approximation;full-pixel-parity-unverified"
                          : "A1-matrix-used-as-diagnostic;original-pose-and-Z-baseline-unverified")
                  << '\n';
    } else if (projection_available) {
        std::cout << "placement=diagnostic-centered-orbit scale=viewer-normalized"
                  << " a1_camera_projection=available"
                  << " status=diagnostic-orbit\n";
    } else {
        std::cout << "placement=diagnostic-centered-orbit scale=viewer-normalized"
                  << " status=provisional-other-course-or-vehicle-translation-unverified\n";
    }
}

int run(const Options& options) {
    std::optional<simulation::VehicleReplay> legacy_drive_playback;
    const auto legacy_replay_path = options.legacy_live_replay_path
        ? options.legacy_live_replay_path : options.legacy_replay_path;
    if (legacy_replay_path) {
        legacy_drive_playback = read_vehicle_replay(*legacy_replay_path);
    }
    std::optional<simulation::OriginalVehicleReplay> original_drive_playback;
    const auto original_replay_path = options.original_live_replay_path
        ? options.original_live_replay_path : options.original_replay_path;
    if (original_replay_path) {
        original_drive_playback = read_original_vehicle_replay(*original_replay_path);
    }
    std::ifstream dat_file;
    const auto index = read_dat_index(options.dat_path, dat_file);
    const auto wheel_texture = load_wheel_texture(options);
    const auto smoke_noise_table = load_smoke_noise_table(options);
    const auto destruction_meshes = load_destruction_meshes(options);
    std::vector<std::byte> fire_sprite_bank_data;
    std::optional<formats::Bm15SpriteBank> fire_sprite_bank;
    try {
        fire_sprite_bank_data = read_resource(
            dat_file, index, 357U, 8U * 1024U * 1024U, "BM15 fire sprite");
        fire_sprite_bank =
            formats::find_bm15_fire_bank(fire_sprite_bank_data);
        if (!fire_sprite_bank) {
            std::cerr << "fire_sprite_bank=unavailable bank_not_found\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "fire_sprite_bank=unavailable " << error.what() << '\n';
    }
    auto course = load_course(dat_file, index, options.initial_course);
    auto vehicle = load_vehicle(dat_file, index, options.initial_model,
                                options.initial_variant, wheel_texture);
    auto scene = render::SceneState::canonical_a1();
    if (!scene.select_course(options.initial_course) ||
        !scene.select_vehicle_model(options.initial_model) ||
        !scene.vehicle.select_variant(options.initial_variant))
        throw std::runtime_error("initial scene selection is outside verified support");
    // Course resources 3-34 do not have observed original camera values.
    // Retain their DAT-derived navigation starts explicitly as diagnostic state.
    scene.background_raster_camera = course.camera;

    render::NativeRendererConfig renderer_config;
    renderer_config.title = (options.drive_mode || options.legacy_drive_mode)
        ? "Asphalt Duell - A1 Drive (inferred dynamics)"
        : "Asphalt Duell - Integrated Race Scene (diagnostic placement)";
    renderer_config.width = options.width;
    renderer_config.height = options.height;
    renderer_config.hidden = options.capture_path.has_value();
    render::NativeRenderer renderer(renderer_config);
    renderer.set_race_smoke_noise_table(smoke_noise_table);
    const bool drive_profile_enabled = (options.drive_mode || options.legacy_drive_mode) &&
        (options.drive_diagnostics || options.drive_diagnostic_trace_path.has_value());
    renderer.set_render_profiling_enabled(drive_profile_enabled);
    render::OrbitCamera camera;
    camera.fit(vehicle.mesh.display_minimum, vehicle.mesh.display_maximum);
    std::optional<render::NativePickerProjection> active_race_projection;
    bool use_a1_matrix_projection = true;

    const auto refresh_race_projection = [&] {
        renderer.clear_race_projection();
        renderer.clear_race_visibility();
        renderer.clear_race_ground_shadow();
        active_race_projection = vehicle.race_projection;
        if (active_race_projection) {
            renderer.replace_race_projection(*active_race_projection, true);
            if (course.visibility) {
                const auto& b = active_race_projection->bounds;
                auto runs = render::build_native_visibility_runs(
                    course.visibility->grid(),
                    {b.x_origin, b.y_origin, b.x_origin + b.width / 2,
                     b.y_origin + b.height}, course.camera[0], course.camera[1]);
                const auto* decoded = std::get_if<render::NativeVisibilityRuns>(&runs);
                if (decoded) {
                    renderer.replace_race_visibility(*decoded, b.y_origin, 0x6U);
                }
                if (vehicle.prepared_race_body_source && vehicle.mesh.native_wheels) {
                    const auto shadow = render::project_native_race_ground_shadow(
                        vehicle.payload,
                        *vehicle.mesh.native_wheels,
                        captured_a1_main_matrix(),
                        vehicle.prepared_race_body_source->z_alignment_reference,
                        0.0, 0.0, 0.0, 0.0F,
                        captured_a1_viewport_offset_x,
                        captured_a1_viewport_offset_y,
                        static_cast<std::int32_t>(raster_width),
                        static_cast<std::int32_t>(raster_height));
                    (void)submit_projected_ground_shadow(
                        renderer, course.visibility, course.camera, shadow,
                        static_cast<std::int32_t>(raster_width),
                        static_cast<std::int32_t>(raster_height), 0x7U);
                }
            }
        }
    };

    const auto replace_background = [&] {
        renderer.replace_background_rgb565(course.raster.width, course.raster.height,
                                           course.raster.pixels);
    };
    const auto replace_vehicle = [&] {
        const auto selected_resource = formats::asphalt_duell_vehicle_model_resource_id(
            scene.vehicle.model_index(), scene.vehicle.variant());
        if (!selected_resource) throw std::runtime_error("selected vehicle resource is unsupported");
        auto next = load_vehicle(dat_file, index, scene.vehicle.model_index(),
                                 scene.vehicle.variant(), wheel_texture);
        renderer.replace_scene(next.mesh, next.material);
        vehicle = std::move(next);
        refresh_race_projection();
    };
    const auto replace_course = [&](std::size_t resource_id) {
        auto next = load_course(dat_file, index, resource_id);
        renderer.replace_background_rgb565(next.raster.width, next.raster.height,
                                           next.raster.pixels);
        course = std::move(next);
        scene.background_raster_camera = course.camera;
        refresh_race_projection();
    };

    replace_background();
    renderer.replace_scene(vehicle.mesh, vehicle.material);
    refresh_race_projection();

    render::NativeFrameOptions frame;
    frame.width = options.width;
    frame.height = options.height;
    frame.show_texture_atlas = false;
    frame.native_scanline_preview = false;
    auto projected_culling_mode = options.projected_culling_mode;
    frame.race_projection_preview = use_a1_matrix_projection &&
                                    active_race_projection.has_value();
    frame.backface_culling = frame.race_projection_preview &&
                             projected_culling_mode != 0;
    frame.reverse_scanline_winding = frame.race_projection_preview &&
                                     projected_culling_mode == 2;
    report_state(course, vehicle, renderer.graphics_description(),
                 frame.race_projection_preview,
                 active_race_projection ? &*active_race_projection : nullptr,
                 projected_culling_mode);
    if (options.drive_mode || options.legacy_drive_mode) {
        frame.race_projection_preview = true;
        frame.backface_culling = projected_culling_mode != 0;
        frame.reverse_scanline_winding = projected_culling_mode == 2;
        std::array<double, 2U> captured_vehicle_anchor{};

        simulation::CourseCollisionWorld collision_world =
            simulation::CourseCollisionWorld::from_course_payload(course.payload);
        simulation::OriginalVehicleParameters orig_params =
            simulation::OriginalVehicleParameters::from_model_index(vehicle.model);
        (void)simulation::apply_original_model_collision_ellipse(
            orig_params, vehicle.payload);
        float original_camera_center =
            simulation::original_model_start_camera_center(vehicle.payload);
        if (!std::isfinite(original_camera_center)) {
            throw std::runtime_error(
                "selected vehicle has no finite original camera-center scalar");
        }
        const auto original_camera_matrix =
            render::original_race_camera_matrix();
        simulation::SkidMarkPool skid_marks;
        // FUN_00413060/FUN_00413220 drift-smoke pool (kind 1, slip > 30).
        simulation::OriginalSmokePool drift_smoke;
        const auto make_course_initial_state = [&] {
            constexpr auto race_mode =
                simulation::OriginalRaceMode::time_trial;
            const auto start_slot_index =
                simulation::original_player_start_slot(race_mode);
            auto state = simulation::make_original_race_start_state(
                course.payload, vehicle.payload, race_mode);
            if (!start_slot_index || !state) {
                throw std::runtime_error(
                    "selected course has no original Time Trial player start slot");
            }
            state->max_health = orig_params.max_health;
            state->current_health = orig_params.max_health;
            if (!std::isfinite(state->pos_x) || !std::isfinite(state->pos_y) ||
                !std::isfinite(state->pos_z) || !std::isfinite(state->yaw)) {
                throw std::runtime_error(
                    "selected course/model produced an invalid original start pose");
            }
            std::cout << std::setprecision(9)
                      << "drive_start=course_resource=" << course.resource_id
                      << " model_resource=" << vehicle.dat_resource
                      << " slot=" << *start_slot_index
                      << " slot_selection=selector3-literal-descriptor"
                      << " position=" << state->pos_x << ','
                      << state->pos_y << ',' << state->pos_z
                      << " yaw=" << state->yaw
                      << " model_half_extent="
                      << simulation::original_model_start_half_extent(
                             vehicle.payload)
                      << " ground_z_source=slot-z-assumption"
                      << " contact=on-ground-assumption\n";
            return *state;
        };
        simulation::OriginalVehicleState orig_state = make_course_initial_state();
        // The captured body/wheel/shadow projections come from the A1 reference
        // start, whose original world yaw is pi/2 (resource 0, slot 1). The
        // drawn heading is therefore world yaw relative to that fixed capture
        // yaw, never relative to the current course's own start yaw.
        constexpr double captured_projection_world_yaw =
            1.5707963705062866;
        const auto course_camera_offsets = [&] {
            return std::array<float, 2U>{
                std::bit_cast<float>(course.payload.metadata_words[0]),
                std::bit_cast<float>(course.payload.metadata_words[1]),
            };
        };
        const auto camera_origin_for_state = [&] (
            const simulation::OriginalVehicleState& state)
            -> std::optional<std::array<std::int32_t, 2U>> {
            const auto anchor = render::original_race_camera_anchor(
                {state.pos_x, state.pos_y, state.pos_z},
                {state.forward_x, state.forward_y, state.forward_z},
                original_camera_center);
            if (!anchor) return std::nullopt;
            return render::project_original_race_camera_anchor(
                *anchor, original_camera_matrix, course_camera_offsets(),
                640, 460);
        };
        const auto initial_camera_from_start =
            camera_origin_for_state(orig_state);
        if (!initial_camera_from_start) {
            throw std::runtime_error(
                "selected course/model produced an invalid original camera origin");
        }
        const auto initial_view_offsets = course_camera_offsets();
        std::cout << std::setprecision(9)
                  << "drive_camera=origin=" << (*initial_camera_from_start)[0]
                  << ',' << (*initial_camera_from_start)[1]
                  << " course_offsets=" << initial_view_offsets[0] << ','
                  << initial_view_offsets[1]
                  << " model_camera_center=" << original_camera_center
                  << " vector_source=OriginalVehicleState.forward-inferred"
                  << " framing_parity=unverified\n";
        std::vector<std::uint16_t> composited_raster_pixels;
        std::vector<std::uint16_t> full_frame_pixels;
        render::NativeSkidRasterPool native_skid_raster_pool;
        // FUN_00407ce0 clears the four per-wheel phase bytes before race updates.
        std::array<std::uint8_t, 4U> skid_pattern_states{};
        const simulation::SkidMarkPool* skid_cache_pool{};
        std::uint64_t skid_cache_generation{};
        bool skid_background_uploaded{};
        // Time Trial starting lamps (FUN_00421170): mask of simulation::kLamp*.
        std::uint8_t hud_lamps{};
        // Time Trial HUD (layout from an original race screenshot; placeholder font).
        bool hud_active{};
        int hud_explosion_age{-1};
        bool hud_false_start_banner_visible{};
        bool hud_display_destroyed{};
        simulation::OriginalVehicleState hud_frozen_state;
        simulation::OriginalVehicleState last_stepped_state;
        // Experimental textured destruction billboards (DAT 138 AR bank);
        // enabled with MCR_DESTRUCTION_TEXTURES for the dense-frame compare.
        struct TextureParticle {
            double x{}, y{}, z{};
            double vx{}, vy{}, vz{};
            double angle{}, spin{};
            int age{};
            int type{5};
            bool active{};
        };
        struct ObjectTexture {
            int width{};
            int height{};
            std::vector<std::uint8_t> pixels;
        };
        std::optional<formats::TextureBank> particle_textures;
        std::array<TextureParticle, 14U> texture_particles{};
        struct FireballSpriteState {
            double x{};
            double y{};
            double z{};
            bool active{};
        };
        FireballSpriteState fireball_sprite;
        std::array<ObjectTexture, 14U> object_textures;
        std::vector<std::uint16_t> object_atlas;
        bool object_dump_ready{};
        bool object_dump_tried{};
        bool texture_effect_active{};
        std::uint32_t texture_rng{0x9e3779b9U};
        std::optional<formats::HudSprite> hud_false_start_banner;  // resource 240
        int hud_lap{1};
        int hud_time_centis{};
        int hud_health{};
        int hud_max_health{80};
        std::optional<formats::HudSprite> hud_lap_label;  // resource 218
        std::optional<formats::HudSprite> hud_colon;      // resource 223
        // Hidden-vehicle direction indicator state (course-10 bridge frame).
        bool hud_arrow_visible{};
        double hud_arrow_x{};
        double hud_arrow_y{};
        double hud_arrow_angle{};
        std::optional<formats::CourseMinimapMask> hud_minimap;
        // Original HUD digit sprites (DAT resources 198..207 large, 208..217 small).
        std::array<std::optional<formats::HudSprite>, 10> hud_big_digits;
        std::array<std::optional<formats::HudSprite>, 10> hud_small_digits;
        std::optional<formats::HudSprite> hud_bt_label;  // resource 242 (English `BT:`)
        bool hud_sprites_tried = false;
        if (const char* forced = std::getenv("MCR_DEBUG_FORCE_LAMPS")) {
            hud_lamps = static_cast<std::uint8_t>(std::atoi(forced));  // QA aid only
        }

        const auto prepare_drive_context = [&] {
            if (!vehicle.mesh.native_wheels || !vehicle.prepared_race_body_source) {
                throw std::runtime_error(
                    "native driving requires mode-1 body and wheel data");
            }
            orig_params =
                simulation::OriginalVehicleParameters::from_model_index(vehicle.model);
            if (!simulation::apply_original_model_collision_ellipse(
                    orig_params, vehicle.payload)) {
                throw std::runtime_error(
                    "selected vehicle has no recoverable collision ellipse");
            }
            orig_params.model_contact_anchors =
                simulation::original_model_contact_anchors(vehicle.payload);
            if (!orig_params.model_contact_anchors) {
                throw std::runtime_error(
                    "selected vehicle has no recoverable original contact anchors");
            }
            const auto zero_pose_result = render::project_native_race_vehicle_pose(
                vehicle.payload, *vehicle.mesh.native_wheels,
                captured_a1_main_matrix(),
                vehicle.prepared_race_body_source->z_alignment_reference,
                0.0, 0.0, 0.0, captured_a1_face_orientation_matrix(),
                captured_a1_light);
            const auto* zero_pose = std::get_if<render::NativePickerProjection>(
                &zero_pose_result);
            if (zero_pose == nullptr || !zero_pose->reference_anchor.valid) {
                throw std::runtime_error(
                    "vehicle zero pose did not expose its projected axle anchor");
            }
            // Preserve the captured zero pose: move the reference target by the
            // DAT axle marker's offset from the old AABB center, then keep that
            // physical point fixed as the vehicle turns.
            // Original B1 captures (all 8 captured course/model pairs) show the
            // body node projects exactly (320,230) from the camera origin, i.e.
            // the projected model origin is pinned at the viewport centre for
            // every model. Deriving the target from each model's AABB centre
            // (the previous approach) is only right for the A1 reference car.
            captured_vehicle_anchor = {320.0, 230.0};
            const auto initial_vehicle_offsets =
                render::native_drive_projection_centering_offsets(
                    *zero_pose, captured_vehicle_anchor[0],
                    captured_vehicle_anchor[1]);
            if (!initial_vehicle_offsets) {
                throw std::runtime_error(
                    "vehicle bounds cannot be centered safely");
            }
            if (vehicle.model == canonical_vehicle_model &&
                vehicle.variant == canonical_vehicle_variant &&
                *initial_vehicle_offsets !=
                    std::array<std::int32_t, 2>{
                        captured_a1_viewport_offset_x,
                        captured_a1_viewport_offset_y}) {
                throw std::runtime_error(
                    "DAT axle anchor no longer preserves the captured A1 zero pose");
            }
        };
        prepare_drive_context();

        NativeDriveSceneProfile scene_profile;
        auto drive_captures = options.drive_captures;
        std::stable_sort(drive_captures.begin(), drive_captures.end(),
            [](const auto& left, const auto& right) {
                return left.tick < right.tick;
            });
        simulation::VehicleState current_legacy_drive_state = legacy_drive_playback
            ? legacy_drive_playback->initial_state
            : simulation::canonical_vehicle_state();
        const auto elapsed_nanoseconds = [](auto start) {
            return static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - start).count());
        };
        const auto synchronize_skid_generation = [&] (
            const simulation::SkidMarkPool& active_skid_marks) {
            if (skid_cache_pool != &active_skid_marks ||
                skid_cache_generation != active_skid_marks.render_generation()) {
                native_skid_raster_pool.clear();
                skid_pattern_states.fill(0U);
                skid_cache_pool = &active_skid_marks;
                skid_cache_generation = active_skid_marks.render_generation();
            }
        };
        const auto ingest_skid_emissions = [&] (
            const simulation::OriginalVehicleState& active_state,
            simulation::SkidMarkPool& active_skid_marks,
            bool age_after_tick) {
            synchronize_skid_generation(active_skid_marks);
            const auto raster_camera = camera_origin_for_state(active_state);
            if (!raster_camera) {
                throw std::runtime_error(
                    "skid records cannot be mapped to a bounded raster camera");
            }
            auto emitted_segments = active_skid_marks.take_emitted_segments();
            std::sort(emitted_segments.begin(), emitted_segments.end(),
                [](const auto& left, const auto& right) {
                    if (left.created_tick != right.created_tick) {
                        return left.created_tick < right.created_tick;
                    }
                    return left.render_sequence < right.render_sequence;
                });
            for (const auto& seg : emitted_segments) {
                const auto raster_projection_offsets = course_camera_offsets();
                const auto projected_start = render::project_original_race_world_point(
                    {seg.x0, seg.y0, seg.z0}, original_camera_matrix,
                    raster_projection_offsets);
                const auto projected_end = render::project_original_race_world_point(
                    {seg.x1, seg.y1, seg.z1}, original_camera_matrix,
                    raster_projection_offsets);
                if (!projected_start || !projected_end) {
                    throw std::runtime_error(
                        "a skid segment could not be projected into course raster space");
                }
                const auto local_point = [&](const std::array<std::int32_t, 2U>& projected)
                    -> std::optional<render::NativeSkidRasterPoint> {
                    const auto x = static_cast<std::int64_t>(projected[0]) -
                                   (*raster_camera)[0];
                    const auto y = static_cast<std::int64_t>(projected[1]) -
                                   (*raster_camera)[1];
                    if (x < std::numeric_limits<std::int32_t>::min() ||
                        x > std::numeric_limits<std::int32_t>::max() ||
                        y < std::numeric_limits<std::int32_t>::min() ||
                        y > std::numeric_limits<std::int32_t>::max()) {
                        return std::nullopt;
                    }
                    return render::NativeSkidRasterPoint{
                        static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)};
                };
                const auto start = local_point(*projected_start);
                const auto end = local_point(*projected_end);
                if (start && end) {
                    constexpr std::int64_t clip_min = -32'768;
                    constexpr std::int64_t clip_max = 32'767;
                    const auto bounds = render::NativeVisibilityBounds{
                        static_cast<std::int32_t>(std::max<std::int64_t>(
                            clip_min,
                            static_cast<std::int64_t>(std::min(start->x, end->x)) - 1)),
                        static_cast<std::int32_t>(std::max<std::int64_t>(
                            clip_min,
                            static_cast<std::int64_t>(std::min(start->y, end->y)) - 1)),
                        static_cast<std::int32_t>(std::min<std::int64_t>(
                            clip_max,
                            static_cast<std::int64_t>(std::max(start->x, end->x)) + 1)),
                        static_cast<std::int32_t>(std::min<std::int64_t>(
                            clip_max,
                            static_cast<std::int64_t>(std::max(start->y, end->y)) + 1)),
                    };
                    render::NativeVisibilityRuns line_visibility;
                    std::int32_t visibility_top{};
                    if (course.visibility) {
                        const auto visibility_result = render::build_native_visibility_runs(
                            course.visibility->grid(), bounds, (*raster_camera)[0],
                            (*raster_camera)[1]);
                        if (const auto* decoded =
                                std::get_if<render::NativeVisibilityRuns>(&visibility_result)) {
                            line_visibility = *decoded;
                            visibility_top = bounds.top;
                        }
                    }
                    const auto wheel = static_cast<std::size_t>(seg.wheel_index);
                    const auto initial_phase = wheel < skid_pattern_states.size()
                        ? skid_pattern_states[wheel]
                        : std::uint8_t{};
                    const auto visibility_mode = seg.surface_material == 0
                        ? 0x0006U : 0x0104U;
                    const auto rasterized = render::rasterize_native_skid_line(
                        *start, *end, initial_phase, line_visibility, visibility_top,
                        static_cast<std::uint16_t>(visibility_mode));
                    if (const auto* line =
                            std::get_if<render::NativeSkidRasterLine>(&rasterized)) {
                        if (wheel < skid_pattern_states.size()) {
                            skid_pattern_states[wheel] = line->pattern_state;
                        }
                        for (const auto& record : line->records) {
                            const auto world_x = static_cast<std::int64_t>(record.x) +
                                                 (*raster_camera)[0];
                            const auto world_y = static_cast<std::int64_t>(record.y) +
                                                 (*raster_camera)[1];
                            if (world_x < std::numeric_limits<std::int32_t>::min() ||
                                world_x > std::numeric_limits<std::int32_t>::max() ||
                                world_y < std::numeric_limits<std::int32_t>::min() ||
                                world_y > std::numeric_limits<std::int32_t>::max()) {
                                continue;
                            }
                            native_skid_raster_pool.add_record({
                                static_cast<std::int32_t>(world_x),
                                static_cast<std::int32_t>(world_y), record.mask});
                        }
                    }
                }
            }
            if (age_after_tick) native_skid_raster_pool.step_lifetimes(1);
        };
        app::NativeLegacyDriveLoopCallbacks legacy_callbacks;
        legacy_callbacks.on_step = [&](const simulation::VehicleInput& in,
                                std::uint64_t /*tick*/) {
            const simulation::OriginalVehicleInput orig_in{
                static_cast<float>(-in.steering),
                static_cast<float>(in.throttle - in.brake_or_reverse),
                0U,
            };
            simulation::step_original_vehicle(
                orig_state, orig_in, orig_params, collision_world,
                &skid_marks, &drift_smoke, true);
            skid_marks.step_lifetimes(1);
            ingest_skid_emissions(orig_state, skid_marks, true);
        };
        legacy_callbacks.on_reset = [&] {
            orig_state = make_course_initial_state();
            skid_marks.clear();
            drift_smoke.clear();
        };
        const auto update_original_scene = [&] (
            const simulation::OriginalVehicleState& stepped_state,
            const simulation::SkidMarkPool& active_skid_marks,
            const simulation::OriginalSmokePool& active_smoke_pool) {
            // While the session reports the car destroyed, the original keeps
            // the camera and visual car at the destruction pose; a replay that
            // integrates past death must not move the presentation camera.
            const auto& active_state =
                hud_display_destroyed ? hud_frozen_state : stepped_state;
            ++scene_profile.scene_updates;
            synchronize_skid_generation(active_skid_marks);
            const auto next_camera = camera_origin_for_state(active_state);
            if (!next_camera) {
                throw std::runtime_error(
                    "vehicle state cannot be converted to a bounded raster camera");
            }
            bool camera_moved = (*next_camera != course.camera);
            if (camera_moved) {
                const auto raster_scroll_start =
                    std::chrono::steady_clock::now();
                const auto previous_camera = course.camera;
                course.raster = scroll_course_raster(
                    course.payload, course.raster, previous_camera,
                    *next_camera, course.render_cache);
                scene_profile.raster_scroll_nanoseconds +=
                    elapsed_nanoseconds(raster_scroll_start);
                course.camera = *next_camera;
                scene.background_raster_camera = course.camera;
            }
            if (!native_skid_raster_pool.records().empty() ||
                hud_lamps != 0U ||
                hud_active || hud_explosion_age >= 0) {
                composited_raster_pixels = course.raster.pixels;
                if (!native_skid_raster_pool.records().empty() &&
                    !render::composite_native_skid_records_rgb565(
                        composited_raster_pixels,
                        static_cast<std::int32_t>(course.raster.width),
                        static_cast<std::int32_t>(course.raster.height),
                        course.camera[0], course.camera[1],
                        native_skid_raster_pool.records())) {
                    throw std::runtime_error(
                        "skid raster records could not be composited into the course image");
                }
                // HUD sprites and minimap decode once per race.
                if (hud_active && !hud_sprites_tried) {
                    hud_sprites_tried = true;
                    try {
                        for (std::size_t d = 0; d < 10U; ++d) {
                            hud_big_digits[d] = formats::decode_hud_sprite(read_resource(
                                dat_file, index, 198U + d, 4096U, "HUD digit"));
                            hud_small_digits[d] = formats::decode_hud_sprite(read_resource(
                                dat_file, index, 208U + d, 4096U, "HUD digit"));
                        }
                        hud_lap_label = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 218U, 4096U, "HUD label"));
                        hud_colon = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 223U, 4096U, "HUD colon"));
                        hud_bt_label = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 242U, 4096U, "HUD label"));
                        hud_false_start_banner = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 240U, 4096U, "HUD banner"));
                        try {
                            particle_textures = formats::decode_texture_bank(
                                read_resource(dat_file, index, 138U, 16384U,
                                              "particle textures"));
                        } catch (const std::exception&) {
                            particle_textures.reset();
                        }
                    } catch (const std::exception&) {
                        hud_bt_label.reset();
                        hud_lap_label.reset();
                        hud_colon.reset();
                        hud_big_digits = {};
                        hud_small_digits = {};
                    }
                }
                if ((hud_active || hud_explosion_age >= 0) && !object_dump_tried) {
                    object_dump_tried = true;
                    if (const char* object_dir =
                            std::getenv("MCR_DESTRUCTION_OBJECT_DUMP")) {
                        static constexpr int dims[14][2] = {
                            {318, 198}, {46, 33}, {46, 33}, {46, 33}, {46, 33},
                            {47, 42}, {47, 48}, {53, 52}, {7, 6}, {39, 42},
                            {18, 16}, {2, 4}, {4, 7}, {2, 4}};
                        bool ok = true;
                        for (int i = 5; i < 14 && ok; ++i) {
                            std::ifstream in(
                                std::filesystem::path(object_dir) /
                                    ("scene_frame_000040_" + std::to_string(i) +
                                     "_0.bin"),
                                std::ios::binary);
                            if (!in) { ok = false; break; }
                            auto& tex = object_textures[static_cast<std::size_t>(i)];
                            tex.width = dims[i][0];
                            tex.height = dims[i][1];
                            tex.pixels.resize(
                                static_cast<std::size_t>(tex.width) * tex.height);
                            in.read(reinterpret_cast<char*>(tex.pixels.data()),
                                    static_cast<std::streamsize>(tex.pixels.size()));
                            if (!in) ok = false;
                        }
                        if (ok) {
                            std::ifstream in(
                                std::filesystem::path(object_dir) /
                                    "scene_atlas_000040.bin",
                                std::ios::binary);
                            object_atlas.resize(32768U);
                            in.read(reinterpret_cast<char*>(object_atlas.data()),
                                    static_cast<std::streamsize>(
                                        object_atlas.size() * 2U));
                            if (!in) ok = false;
                        }
                        object_dump_ready = ok;
                        if (!ok) {
                            object_textures = {};
                            object_atlas.clear();
                        }
                    }
                }
                if (hud_active && !hud_minimap) {
                    hud_minimap = formats::decode_course_minimap_mask(
                        course.payload.minimap_rle_bytes());
                    if (hud_minimap != std::nullopt) {
                        if (const char* mask_path =
                                std::getenv("MCR_DEBUG_MINIMAP_MASK")) {
                            std::ofstream out(mask_path, std::ios::binary);
                            if (out) {
                                out << "P5\n" << hud_minimap->width << ' '
                                    << hud_minimap->height << "\n255\n";
                                for (const auto coverage : hud_minimap->pixels) {
                                    out.put(static_cast<char>(coverage * 31U));
                                }
                            }
                        }
                    }
                }
                if (hud_explosion_age >= 0) {
                    // Textured particle path (QA experiment, DAT 138 frames
                    // 7/1) or the fitted 2D overlay. The camera and car pose
                    // are frozen at the destruction state above.
                    const auto offsets = course_camera_offsets();
                    const bool use_meshes =
                        std::getenv("MCR_DESTRUCTION_MESHES") != nullptr &&
                        destruction_meshes.has_value() &&
                        texture_effect_active;
                    const bool use_object =
                        std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr &&
                        object_dump_ready && texture_effect_active &&
                        !use_meshes;
                    const bool use_textures =
                        std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr &&
                        particle_textures.has_value() && texture_effect_active &&
                        !use_object && !use_meshes;
                    if (use_meshes) {
                        // Type-0 destruction meshes: the five static debris
                        // blocks decoded from the pinned executable. Each
                        // particle is a flat-shaded triangle mesh; painter
                        // sort the triangles far-to-near.
                        static bool logged_mesh_path = false;
                        if (!logged_mesh_path) {
                            logged_mesh_path = true;
                            std::cout << "destruction_mesh_path=active\n";
                        }
                        double mesh_scale = 0.002;
                        if (const char* scale_env =
                                std::getenv("MCR_DESTRUCTION_MESH_SCALE")) {
                            mesh_scale = std::atof(scale_env);
                        }
                        double depth_sign = 1.0;
                        if (const char* sign_env =
                                std::getenv("MCR_DESTRUCTION_MESH_DEPTH_SIGN")) {
                            depth_sign = std::atof(sign_env);
                        }
                        struct MeshScreenVertex {
                            double x{};
                            double y{};
                            double depth{};
                            std::array<double, 3U> world{};
                            bool valid{};
                        };
                        struct MeshTriangle {
                            std::array<double, 6U> screen{};
                            double depth{};
                            std::uint16_t color{};
                        };
                        const auto& meshes = *destruction_meshes;
                        std::vector<MeshTriangle> triangles;
                        triangles.reserve(texture_particles.size() * 64U);
                        constexpr std::array<double, 3U> light{
                            -0.35, -0.45, 0.82};
                        const auto mesh_for_type =
                            [&](int type)
                            -> const formats::AsphaltDuellDestructionMesh* {
                            switch (type) {
                                case 5: return &meshes[0U];
                                case 6: return &meshes[1U];
                                case 7: return &meshes[2U];
                                case 8: return &meshes[3U];
                                case 9: return &meshes[4U];
                                case 10: return nullptr;
                                case 11:
                                case 12:
                                case 13: return &meshes[3U];
                                default: return nullptr;
                            }
                        };
                        const auto pack_rgb565 = [](unsigned r, unsigned g,
                                                    unsigned b) {
                            return static_cast<std::uint16_t>(
                                ((std::min(255U, r) >> 3U) << 11U) |
                                ((std::min(255U, g) >> 2U) << 5U) |
                                (std::min(255U, b) >> 3U));
                        };
                        for (const auto& p : texture_particles) {
                            if (!p.active) continue;
                            const auto* mesh = mesh_for_type(p.type);
                            if (mesh == nullptr || mesh->vertices.empty()) {
                                continue;
                            }
                            const double yaw = p.angle;
                            const double pitch = p.spin * 8.0;
                            const double roll = p.spin * 4.0;
                            const double cy = std::cos(yaw);
                            const double sy = std::sin(yaw);
                            const double cp = std::cos(pitch);
                            const double sp = std::sin(pitch);
                            const double cr = std::cos(roll);
                            const double sr = std::sin(roll);
                            std::vector<MeshScreenVertex> projected(
                                mesh->vertices.size());
                            for (std::size_t i = 0;
                                 i < mesh->vertices.size(); ++i) {
                                const auto& v = mesh->vertices[i];
                                const double lx =
                                    static_cast<double>(v.x) * mesh_scale;
                                const double ly =
                                    static_cast<double>(v.y) * mesh_scale;
                                const double lz =
                                    static_cast<double>(v.z) * mesh_scale;
                                const double x1 = lx * cy - ly * sy;
                                const double y1 = lx * sy + ly * cy;
                                const double z1 = lz;
                                const double y2 = y1 * cp - z1 * sp;
                                const double z2 = y1 * sp + z1 * cp;
                                const double x3 = x1 * cr + z2 * sr;
                                const double z3 = -x1 * sr + z2 * cr;
                                const std::array<double, 3U> world{
                                    p.x + x3, p.y + y2, p.z + z3};
                                auto& out = projected[i];
                                out.world = world;
                                const auto screen =
                                    render::project_original_race_world_point(
                                        world, original_camera_matrix, offsets);
                                if (!screen) continue;
                                out.x = static_cast<double>((*screen)[0]) -
                                        course.camera[0];
                                out.y = static_cast<double>((*screen)[1]) -
                                        course.camera[1];
                                out.depth =
                                    world[0] *
                                        static_cast<double>(
                                            original_camera_matrix[8U]) +
                                    world[1] *
                                        static_cast<double>(
                                            original_camera_matrix[9U]) +
                                    world[2] *
                                        static_cast<double>(
                                            original_camera_matrix[10U]) +
                                    static_cast<double>(
                                        original_camera_matrix[11U]);
                                out.valid = true;
                            }
                            for (const auto& face : mesh->faces) {
                                std::array<std::size_t, 4U> indices{};
                                const std::size_t corners = face.corner_count;
                                if (corners < 3U || corners > 4U) continue;
                                bool valid = true;
                                for (std::size_t k = 0; k < corners; ++k) {
                                    indices[k] = face.vertex_indices[k];
                                    if (indices[k] >= projected.size() ||
                                        !projected[indices[k]].valid) {
                                        valid = false;
                                    }
                                }
                                if (!valid) continue;
                                const auto& a = projected[indices[0U]].world;
                                const auto& b = projected[indices[1U]].world;
                                const auto& c = projected[indices[2U]].world;
                                const std::array<double, 3U> e1{
                                    b[0] - a[0], b[1] - a[1], b[2] - a[2]};
                                const std::array<double, 3U> e2{
                                    c[0] - a[0], c[1] - a[1], c[2] - a[2]};
                                std::array<double, 3U> normal{
                                    e1[1] * e2[2] - e1[2] * e2[1],
                                    e1[2] * e2[0] - e1[0] * e2[2],
                                    e1[0] * e2[1] - e1[1] * e2[0]};
                                const double length = std::sqrt(
                                    normal[0] * normal[0] +
                                    normal[1] * normal[1] +
                                    normal[2] * normal[2]);
                                if (length <= 1e-9) continue;
                                normal[0] /= length;
                                normal[1] /= length;
                                normal[2] /= length;
                                const double diffuse = std::abs(
                                    normal[0] * light[0] +
                                    normal[1] * light[1] +
                                    normal[2] * light[2]);
                                const double shade = 0.55 + 0.45 * diffuse;
                                const auto color = pack_rgb565(
                                    static_cast<unsigned>(
                                        face.red * shade),
                                    static_cast<unsigned>(
                                        face.green * shade),
                                    static_cast<unsigned>(
                                        face.blue * shade));
                                double depth = 0.0;
                                for (std::size_t k = 0; k < corners; ++k) {
                                    depth += projected[indices[k]].depth;
                                }
                                depth /= static_cast<double>(corners);
                                const auto add_triangle =
                                    [&](std::size_t i0, std::size_t i1,
                                        std::size_t i2) {
                                    MeshTriangle tri;
                                    tri.screen = {
                                        projected[indices[i0]].x,
                                        projected[indices[i0]].y,
                                        projected[indices[i1]].x,
                                        projected[indices[i1]].y,
                                        projected[indices[i2]].x,
                                        projected[indices[i2]].y};
                                    tri.depth = depth;
                                    tri.color = color;
                                    triangles.push_back(tri);
                                };
                                add_triangle(0U, 1U, 2U);
                                if (corners == 4U) {
                                    add_triangle(0U, 2U, 3U);
                                }
                            }
                        }
                        std::sort(triangles.begin(), triangles.end(),
                                  [depth_sign](const MeshTriangle& lhs,
                                               const MeshTriangle& rhs) {
                                      return depth_sign >= 0.0
                                                 ? lhs.depth > rhs.depth
                                                 : lhs.depth < rhs.depth;
                                  });
                        {
                            static bool logged_triangles = false;
                            if (!logged_triangles) {
                                logged_triangles = true;
                                std::cout << "destruction_mesh_triangles="
                                          << triangles.size()
                                          << " explosion_age="
                                          << hud_explosion_age << '\n';
                            }
                        }
                        const auto fill_triangle =
                            [&](const MeshTriangle& tri) {
                            const auto& s = tri.screen;
                            const double min_x =
                                std::min({s[0], s[2], s[4]});
                            const double max_x =
                                std::max({s[0], s[2], s[4]});
                            const double min_y =
                                std::min({s[1], s[3], s[5]});
                            const double max_y =
                                std::max({s[1], s[3], s[5]});
                            const auto x0 = static_cast<int>(
                                std::floor(min_x));
                            const auto x1 = static_cast<int>(
                                std::ceil(max_x));
                            const auto y0 = static_cast<int>(
                                std::floor(min_y));
                            const auto y1 = static_cast<int>(
                                std::ceil(max_y));
                            if (x1 < 0 || y1 < 0 ||
                                x0 >= static_cast<int>(
                                          course.raster.width) ||
                                y0 >= static_cast<int>(
                                          course.raster.height)) {
                                return;
                            }
                            const int xs = std::max(0, x0);
                            const int xe = std::min(
                                static_cast<int>(course.raster.width) - 1, x1);
                            const int ys = std::max(0, y0);
                            const int ye = std::min(
                                static_cast<int>(course.raster.height) - 1, y1);
                            for (int y = ys; y <= ye; ++y) {
                                const double scan = y + 0.5;
                                std::array<double, 3U> hits{};
                                std::size_t hit_count = 0U;
                                const auto edge =
                                    [&](double ax, double ay, double bx,
                                        double by) {
                                    if ((ay <= scan && by > scan) ||
                                        (by <= scan && ay > scan)) {
                                        const double t =
                                            (scan - ay) / (by - ay);
                                        if (hit_count < hits.size()) {
                                            hits[hit_count++] =
                                                ax + t * (bx - ax);
                                        }
                                    }
                                };
                                edge(s[0], s[1], s[2], s[3]);
                                edge(s[2], s[3], s[4], s[5]);
                                edge(s[4], s[5], s[0], s[1]);
                                if (hit_count < 2U) continue;
                                std::sort(hits.begin(),
                                          hits.begin() +
                                              static_cast<std::ptrdiff_t>(
                                                  hit_count));
                                const int start = std::max(
                                    xs, static_cast<int>(
                                            std::ceil(hits[0] - 0.5)));
                                const int end = std::min(
                                    xe, static_cast<int>(
                                            std::floor(hits[1] - 0.5)));
                                for (int x = start; x <= end; ++x) {
                                    composited_raster_pixels[
                                        static_cast<std::size_t>(y) *
                                            course.raster.width +
                                        static_cast<std::size_t>(x)] =
                                        tri.color;
                                }
                            }
                        };
                        for (const auto& tri : triangles) {
                            fill_triangle(tri);
                        }
                        // The fitted fire/smoke layer is still required: the original
                        // effect composites the flame sprite over the tumbling
                        // debris meshes. Draw the debris first, then the fitted
                        // flame so the fire remains in front.
                        {
                            const auto here =
                                render::project_original_race_world_point(
                                    {static_cast<float>(
                                         active_state.pos_x),
                                     static_cast<float>(
                                         active_state.pos_y),
                                     static_cast<float>(
                                         active_state.pos_z)},
                                    original_camera_matrix, offsets);
                            const auto ahead =
                                render::project_original_race_world_point(
                                    {static_cast<float>(
                                         active_state.pos_x +
                                         active_state.forward_x),
                                     static_cast<float>(
                                         active_state.pos_y +
                                         active_state.forward_y),
                                     static_cast<float>(
                                         active_state.pos_z)},
                                    original_camera_matrix, offsets);
                            if (here && ahead) {
                                const double cx =
                                    static_cast<double>((*here)[0]) -
                                    course.camera[0];
                                const double cy =
                                    static_cast<double>((*here)[1]) -
                                    course.camera[1] - 8.0;
                                const double yaw_screen = std::atan2(
                                    static_cast<double>((*ahead)[1] -
                                                        (*here)[1]),
                                    static_cast<double>((*ahead)[0] -
                                                        (*here)[0]));
                                render::draw_explosion(
                                    composited_raster_pixels,
                                    course.raster.width,
                                    course.raster.height, cx, cy, yaw_screen,
                                    hud_explosion_age);
                            }
                        }
                        // Object 10: the 16-vertex fireball sphere. Use its
                        // projected extent to size a soft fire gradient; the
                        // exact per-face gradient is computed by the original
                        // renderer from the record age/type.
                        double fireball_scale = 0.0014;
                        if (const char* fb_env =
                                std::getenv("MCR_DESTRUCTION_FIREBALL_SCALE")) {
                            fireball_scale = std::atof(fb_env);
                        }
                        double fireball_lift = 0.35;
                        if (const char* lift_env =
                                std::getenv("MCR_DESTRUCTION_FIREBALL_LIFT")) {
                            fireball_lift = std::atof(lift_env);
                        }
                        const bool draw_fireball =
                            std::getenv("MCR_DESTRUCTION_FIREBALL") != nullptr;
                        for (const auto& p : texture_particles) {
                            if (!draw_fireball || !p.active || p.type != 10) {
                                continue;
                            }
                            const double yaw = p.angle;
                            const double pitch = p.spin * 8.0;
                            const double roll = p.spin * 4.0;
                            const double cy = std::cos(yaw);
                            const double sy = std::sin(yaw);
                            const double cp = std::cos(pitch);
                            const double sp = std::sin(pitch);
                            const double cr = std::cos(roll);
                            const double sr = std::sin(roll);
                            const auto center_projected =
                                render::project_original_race_world_point(
                                    {static_cast<float>(p.x),
                                     static_cast<float>(p.y),
                                     static_cast<float>(p.z +
                                                         fireball_lift)},
                                    original_camera_matrix, offsets);
                            if (!center_projected) continue;
                            const double ccx =
                                static_cast<double>((*center_projected)[0]) -
                                course.camera[0];
                            const double ccy =
                                static_cast<double>((*center_projected)[1]) -
                                course.camera[1] - 8.0;
                            const double age_scale =
                                0.55 + std::min(60, std::max(0, p.age)) /
                                           60.0 * 0.65;
                            double radius = 0.0;
                            for (const auto& v : destruction_fireball_vertices) {
                                const double lx =
                                    static_cast<double>(v[0]) *
                                    fireball_scale * age_scale;
                                const double ly =
                                    static_cast<double>(v[1]) *
                                    fireball_scale * age_scale;
                                const double lz =
                                    static_cast<double>(v[2]) *
                                    fireball_scale * age_scale;
                                const double x1 = lx * cy - ly * sy;
                                const double y1 = lx * sy + ly * cy;
                                const double z1 = lz;
                                const double y2 = y1 * cp - z1 * sp;
                                const double z2 = y1 * sp + z1 * cp;
                                const double x3 = x1 * cr + z2 * sr;
                                const double z3 = -x1 * sr + z2 * cr;
                                const auto vp =
                                    render::project_original_race_world_point(
                                        {p.x + x3, p.y + y2,
                                         p.z + z3 + fireball_lift},
                                        original_camera_matrix, offsets);
                                if (!vp) continue;
                                const double vx =
                                    static_cast<double>((*vp)[0]) -
                                    course.camera[0];
                                const double vy =
                                    static_cast<double>((*vp)[1]) -
                                    course.camera[1] - 8.0;
                                radius = std::max(
                                    radius, std::hypot(vx - ccx, vy - ccy));
                            }
                            if (radius < 1.0) continue;
                            const double core[3] = {255.0, 150.0, 20.0};
                            const double edge[3] = {180.0, 30.0, 0.0};
                            render::detail::blob(
                                composited_raster_pixels, course.raster.width,
                                course.raster.height, ccx, ccy, radius * 1.05,
                                radius, yaw, 0.92, core, edge,
                                static_cast<std::uint32_t>(p.type * 131U) +
                                    static_cast<std::uint32_t>(p.age),
                                0.35);
                            const double inner_core[3] = {255.0, 245.0, 180.0};
                            const double inner_edge[3] = {255.0, 140.0, 10.0};
                            render::detail::blob(
                                composited_raster_pixels, course.raster.width,
                                course.raster.height, ccx, ccy - radius * 0.08,
                                radius * 0.55, radius * 0.55, yaw * 1.3, 0.9,
                                inner_core, inner_edge,
                                static_cast<std::uint32_t>(p.type * 197U) +
                                    static_cast<std::uint32_t>(p.age),
                                0.4);
                        }
                    } else if (use_object) {
                        int atlas_row = 16;
                        if (const char* row_env =
                                std::getenv("MCR_DESTRUCTION_OBJECT_ROW")) {
                            atlas_row = std::atoi(row_env);
                        }
                        atlas_row = std::clamp(atlas_row, 0, 127);
                        double object_scale = 1.5;
                        if (const char* scale_env =
                                std::getenv("MCR_DESTRUCTION_OBJECT_SCALE")) {
                            object_scale = std::atof(scale_env);
                        }
                        double object_alpha = 0.85;
                        if (const char* alpha_env =
                                std::getenv("MCR_DESTRUCTION_OBJECT_ALPHA")) {
                            object_alpha = std::atof(alpha_env);
                        }
                        for (const auto& p : texture_particles) {
                            if (!p.active || p.type < 5 || p.type > 13) continue;
                            const auto& tex = object_textures[
                                static_cast<std::size_t>(p.type)];
                            if (tex.pixels.empty() || tex.width <= 0 ||
                                tex.height <= 0) {
                                continue;
                            }
                            const auto projected =
                                render::project_original_race_world_point(
                                    {static_cast<float>(p.x),
                                     static_cast<float>(p.y),
                                     static_cast<float>(p.z)},
                                    original_camera_matrix, offsets);
                            if (!projected) continue;
                            const std::int64_t cx =
                                static_cast<std::int64_t>(
                                    static_cast<double>((*projected)[0]) -
                                    course.camera[0]);
                            const std::int64_t cy =
                                static_cast<std::int64_t>(
                                    static_cast<double>((*projected)[1]) -
                                    course.camera[1]) - 8;
                            const double half_w =
                                std::max(1.0, tex.width * object_scale * 0.5);
                            const double half_h =
                                std::max(1.0, tex.height * object_scale * 0.5);
                            const int iw = static_cast<int>(half_w);
                            const int ih = static_cast<int>(half_h);
                            const double c = std::cos(p.angle);
                            const double s = std::sin(p.angle);
                            for (int dy = -ih; dy <= ih; ++dy) {
                                for (int dx = -iw; dx <= iw; ++dx) {
                                    const double rx = dx * c + dy * s;
                                    const double ry = -dx * s + dy * c;
                                    const int tx = static_cast<int>(
                                        (rx / (2.0 * half_w) + 0.5) * tex.width);
                                    const int ty = static_cast<int>(
                                        (ry / (2.0 * half_h) + 0.5) * tex.height);
                                    if (tx < 0 || ty < 0 || tx >= tex.width ||
                                        ty >= tex.height) {
                                        continue;
                                    }
                                    const unsigned m = tex.pixels[
                                        static_cast<std::size_t>(ty) * tex.width + tx];
                                    if (m == 0U) continue;
                                    const std::uint16_t color = object_atlas[
                                        static_cast<std::size_t>(atlas_row) * 256U + m];
                                    const unsigned sr = (color >> 11) & 31U;
                                    const unsigned sg = (color >> 5) & 63U;
                                    const unsigned sb = color & 31U;
                                    if (sr + sg + sb < 4U) continue;
                                    const std::int64_t px = cx + dx;
                                    const std::int64_t py = cy + dy;
                                    if (px < 0 || py < 0 ||
                                        px >= static_cast<std::int64_t>(
                                                  course.raster.width) ||
                                        py >= static_cast<std::int64_t>(
                                                  course.raster.height)) {
                                        continue;
                                    }
                                    auto& dst = composited_raster_pixels[
                                        static_cast<std::size_t>(py) *
                                            course.raster.width +
                                        static_cast<std::size_t>(px)];
                                    const unsigned dr = (dst >> 11) & 31U;
                                    const unsigned dg = (dst >> 5) & 63U;
                                    const unsigned db = dst & 31U;
                                    const double alpha = object_alpha;
                                    const unsigned nr = static_cast<unsigned>(
                                        dr * (1.0 - alpha) + sr * alpha);
                                    const unsigned ng = static_cast<unsigned>(
                                        dg * (1.0 - alpha) + sg * alpha);
                                    const unsigned nb = static_cast<unsigned>(
                                        db * (1.0 - alpha) + sb * alpha);
                                    dst = static_cast<std::uint16_t>(
                                        (nr << 11) | (ng << 5) | nb);
                                }
                            }
                        }
                    } else if (use_textures) {
                        const auto& frames = particle_textures->frames;
                        for (const auto& p : texture_particles) {
                            if (!p.active) continue;
                            const auto projected =
                                render::project_original_race_world_point(
                                    {static_cast<float>(p.x),
                                     static_cast<float>(p.y),
                                     static_cast<float>(p.z)},
                                    original_camera_matrix, offsets);
                            if (!projected) continue;
                            const std::int64_t cx =
                                static_cast<std::int64_t>(
                                    static_cast<double>((*projected)[0]) -
                                    course.camera[0]);
                            const std::int64_t cy =
                                static_cast<std::int64_t>(
                                    static_cast<double>((*projected)[1]) -
                                    course.camera[1]) - 8;
                            // DAT 138 phase mapping recovered from the
                            // 13-frame bank: 4 = red flash, 7 = orange flame,
                            // 3 = tan dust, 1 = gray smoke.
                            std::size_t frame_index = 1U;
                            double scale = 8.0;
                            double alpha =
                                std::max(0.2, 0.8 - (p.age - 50) * 0.006);
                            if (p.age < 8) {
                                frame_index = 4U;
                                scale = 5.0 + p.age * 0.12;
                                alpha = 0.95;
                            } else if (p.age < 24) {
                                frame_index = 7U;
                                scale = 6.0 + (p.age - 8) * 0.06;
                                alpha = 0.9;
                            } else if (p.age < 50) {
                                frame_index = 3U;
                                scale = 7.0 + (p.age - 24) * 0.04;
                                alpha = 0.82;
                            }
                            if (frame_index >= frames.size()) continue;
                            const auto& tex = frames[frame_index];
                            if (tex.pixels.empty() || tex.width == 0U ||
                                tex.height == 0U) {
                                continue;
                            }
                            const int half = std::max(
                                1, static_cast<int>(8.0 * scale));
                            const double c = std::cos(p.angle);
                            const double s = std::sin(p.angle);
                            for (int dy = -half; dy <= half; ++dy) {
                                for (int dx = -half; dx <= half; ++dx) {
                                    const double rx = dx * c + dy * s;
                                    const double ry = -dx * s + dy * c;
                                    const int tx = static_cast<int>(
                                        (rx / (2.0 * half) + 0.5) * tex.width);
                                    const int ty = static_cast<int>(
                                        (ry / (2.0 * half) + 0.5) * tex.height);
                                    if (tx < 0 || ty < 0 ||
                                        tx >= static_cast<int>(tex.width) ||
                                        ty >= static_cast<int>(tex.height)) {
                                        continue;
                                    }
                                    const std::uint16_t v =
                                        tex.pixels[static_cast<std::size_t>(ty) *
                                                       tex.width +
                                                   static_cast<std::size_t>(tx)];
                                    const unsigned r5 = (v >> 11) & 31U;
                                    const unsigned g6 = (v >> 5) & 63U;
                                    const unsigned b5 = v & 31U;
                                    if (r5 + g6 + b5 < 4U) continue;
                                    const std::int64_t px = cx + dx;
                                    const std::int64_t py = cy + dy;
                                    if (px < 0 || py < 0 ||
                                        px >= static_cast<std::int64_t>(
                                                  course.raster.width) ||
                                        py >= static_cast<std::int64_t>(
                                                  course.raster.height)) {
                                        continue;
                                    }
                                    auto& dst = composited_raster_pixels[
                                        static_cast<std::size_t>(py) *
                                            course.raster.width +
                                        static_cast<std::size_t>(px)];
                                    const unsigned dr = (dst >> 11) & 31U;
                                    const unsigned dg = (dst >> 5) & 63U;
                                    const unsigned db = dst & 31U;
                                    const unsigned nr = static_cast<unsigned>(
                                        dr * (1.0 - alpha) + r5 * alpha);
                                    const unsigned ng = static_cast<unsigned>(
                                        dg * (1.0 - alpha) + g6 * alpha);
                                    const unsigned nb = static_cast<unsigned>(
                                        db * (1.0 - alpha) + b5 * alpha);
                                    dst = static_cast<std::uint16_t>(
                                        (nr << 11) | (ng << 5) | nb);
                                }
                            }
                        }
                    } else {
                        const auto here = render::project_original_race_world_point(
                            {static_cast<float>(active_state.pos_x),
                             static_cast<float>(active_state.pos_y),
                             static_cast<float>(active_state.pos_z)},
                            original_camera_matrix, offsets);
                        const auto ahead = render::project_original_race_world_point(
                            {static_cast<float>(active_state.pos_x + active_state.forward_x),
                             static_cast<float>(active_state.pos_y + active_state.forward_y),
                             static_cast<float>(active_state.pos_z)},
                            original_camera_matrix, offsets);
                        if (!fire_sprite_bank && here && ahead) {
                            const double cx = static_cast<double>((*here)[0]) - course.camera[0];
                            const double cy = static_cast<double>((*here)[1]) - course.camera[1] - 8.0;
                            const double yaw_screen = std::atan2(
                                static_cast<double>((*ahead)[1] - (*here)[1]),
                                static_cast<double>((*ahead)[0] - (*here)[0]));
                            render::draw_explosion(composited_raster_pixels,
                                                   course.raster.width, course.raster.height,
                                                   cx, cy, yaw_screen, hud_explosion_age);
                        }
                    }
                    // Type-1 fireball sprite: the original record selects a
                    // frame from the 25-frame BM15 bank in DAT resource 357.
                    // Frame 4 (74x81) and frame 7 (96x96) were captured at
                    // explosion ages 16 and 27; the frame advances with age.
                    if (fire_sprite_bank && fireball_sprite.active &&
                        hud_explosion_age >= 0) {
                        const int frame_index = std::clamp(
                            (hud_explosion_age + 1) / 4, 0,
                            static_cast<int>(fire_sprite_bank->frames.size()) -
                                1);
                        const auto& frame =
                            fire_sprite_bank->frames[static_cast<std::size_t>(
                                frame_index)];
                        const auto projected =
                            render::project_original_race_world_point(
                                {static_cast<float>(fireball_sprite.x),
                                 static_cast<float>(fireball_sprite.y),
                                 static_cast<float>(
                                     fireball_sprite.z +
                                     hud_explosion_age * 0.00015)},
                                original_camera_matrix, offsets);
                        if (projected) {
                            const int left =
                                static_cast<int>((*projected)[0]) -
                                course.camera[0] + frame.x_offset;
                            const int top =
                                static_cast<int>((*projected)[1]) -
                                course.camera[1] + frame.y_offset;
                            const int width = frame.width;
                            const int height = frame.height;
                            const int raster_w =
                                static_cast<int>(course.raster.width);
                            const int raster_h =
                                static_cast<int>(course.raster.height);
                            for (int y = 0; y < height; ++y) {
                                const int py = top + y;
                                if (py < 0 || py >= raster_h) continue;
                                for (int x = 0; x < width; ++x) {
                                    const int px = left + x;
                                    if (px < 0 || px >= raster_w) continue;
                                    const auto alpha_byte =
                                        std::to_integer<unsigned>(
                                            frame.alpha_nibbles[
                                                static_cast<std::size_t>(y) *
                                                    (static_cast<std::size_t>(
                                                         width) /
                                                     2U) +
                                                static_cast<std::size_t>(x) /
                                                    2U]);
                                    const unsigned alpha =
                                        (x & 1) == 0 ? (alpha_byte >> 4U)
                                                     : (alpha_byte & 0xfU);
                                    if (alpha == 0U) continue;
                                    const auto palette_index =
                                        std::to_integer<std::size_t>(
                                            frame.color_indices[
                                                static_cast<std::size_t>(y) *
                                                    static_cast<std::size_t>(
                                                        width) +
                                                static_cast<std::size_t>(x)]);
                                    if (palette_index >=
                                        fire_sprite_bank->palette.size()) {
                                        continue;
                                    }
                                    const auto src =
                                        fire_sprite_bank
                                            ->palette[palette_index];
                                    auto& dst =
                                        composited_raster_pixels[
                                            static_cast<std::size_t>(py) *
                                                course.raster.width +
                                            static_cast<std::size_t>(px)];
                                    if (alpha >= 8U) {
                                        dst = src;
                                        continue;
                                    }
                                    const unsigned sr = (src >> 11) & 31U;
                                    const unsigned sg = (src >> 5) & 63U;
                                    const unsigned sb = src & 31U;
                                    const unsigned dr = (dst >> 11) & 31U;
                                    const unsigned dg = (dst >> 5) & 63U;
                                    const unsigned db = dst & 31U;
                                    const unsigned inv = 8U - alpha;
                                    dst = static_cast<std::uint16_t>(
                                        (((sr * alpha + dr * inv) >> 3U)
                                         << 11U) |
                                        (((sg * alpha + dg * inv) >> 3U)
                                         << 5U) |
                                        ((sb * alpha + db * inv) >> 3U));
                                }
                            }
                        }
                    }
                }
                if (hud_lamps != 0U) {
                    // Lamp discs at the gantry light points (metadata words 3..38).
                    // Sprite look is approximate; positions use the same world->raster
                    // projection as the skid marks.
                    const auto offsets = course_camera_offsets();
                    const auto rgb565 = [](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
                        return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
                    };
                    // Original lamps are 11x11 shaded discs with a bright
                    // core, a saturated mid ring and a dark bezel. The ring
                    // colours below are the measured radial means of the four
                    // stage-1 red lamps (frame 120) and four stage-3 green
                    // lamps (frame 359); the previous radius-4 linear ramp was
                    // too small and decayed too fast.
                    const auto draw_lamp = [&](const formats::AsphaltDuellCoursePoint& p,
                                               const std::array<std::array<std::uint8_t, 3U>, 6U>& rings) {
                        const auto projected = render::project_original_race_world_point(
                            {p.x, p.y, p.z}, original_camera_matrix, offsets);
                        if (!projected) return;
                        const std::int64_t cx = static_cast<std::int64_t>((*projected)[0]) - course.camera[0];
                        const std::int64_t cy = static_cast<std::int64_t>((*projected)[1]) - course.camera[1];
                        constexpr std::int64_t radius = 5;
                        for (std::int64_t y = -radius; y <= radius; ++y) {
                            for (std::int64_t x = -radius; x <= radius; ++x) {
                                const double d2 = static_cast<double>(x * x + y * y);
                                if (d2 > static_cast<double>(radius * radius)) continue;
                                const auto ring = static_cast<std::size_t>(
                                    std::min<std::int64_t>(
                                        radius,
                                        static_cast<std::int64_t>(
                                            std::lround(std::sqrt(d2)))));
                                const auto& colour = rings[ring];
                                const std::int64_t px = cx + x;
                                const std::int64_t py = cy + y;
                                if (px < 0 || py < 0 ||
                                    px >= static_cast<std::int64_t>(course.raster.width) ||
                                    py >= static_cast<std::int64_t>(course.raster.height)) {
                                    continue;
                                }
                                composited_raster_pixels[static_cast<std::size_t>(py) *
                                    course.raster.width + static_cast<std::size_t>(px)] =
                                    rgb565(colour[0], colour[1], colour[2]);
                            }
                        }
                    };
                    for (std::size_t g = 0; g < course.payload.gantry_light_count(); ++g) {
                        const auto set = course.payload.gantry_light_set(g);
                        if (!set) continue;
                        // Original countdown lamps (owner screenshots plus
                        // the valid-start full frames): stages 1 and 2 light
                        // the four red lamps only; stage 3 switches the red
                        // lamps off and lights the green lamps at the lower
                        // points. The frames show no separately visible yellow
                        // row on this course, so the yellow bit is displayed
                        // as red. Colours are the HUD constructor palette
                        // (0xff2020 red, 0x60ff60 green).
                        const std::array<std::array<std::uint8_t, 3U>, 6U>
                            red_rings{{
                                {{255, 170, 181}},
                                {{255, 165, 170}},
                                {{255, 149, 152}},
                                {{255, 107, 115}},
                                {{216, 46, 47}},
                                {{81, 16, 14}},
                            }};
                        const std::array<std::array<std::uint8_t, 3U>, 6U>
                            green_rings{{
                                {{202, 235, 198}},
                                {{196, 235, 190}},
                                {{178, 235, 170}},
                                {{146, 228, 137}},
                                {{102, 187, 81}},
                                {{55, 131, 37}},
                            }};
                        if (hud_lamps & simulation::kLampRed) {
                            draw_lamp(set->red, red_rings);
                        }
                        if (hud_lamps & simulation::kLampYellow) {
                            // The stage-2 row is drawn in the same red shade in
                            // the original frames; the yellow point sits one
                            // lamp row below the red point.
                            draw_lamp(set->yellow, red_rings);
                        }
                        if (hud_lamps & simulation::kLampGreen) {
                            draw_lamp(set->green, green_rings);
                        }
                    }
                }
                if (hud_arrow_visible) {
                    render::hud_draw_hidden_vehicle_arrow(
                        composited_raster_pixels, course.raster.width,
                        course.raster.height, hud_arrow_x, hud_arrow_y,
                        hud_arrow_angle);
                }
                // Full 640x480 presentation: the original renders the race
                // scene into the top 640x460 viewport and the HUD (including
                // the 20-px bottom status strip) into the 640x480 surface.
                std::size_t upload_width = course.raster.width;
                std::size_t upload_height = course.raster.height;
                const std::vector<std::uint16_t>* upload_pixels =
                    &composited_raster_pixels;
                if (hud_active && course.raster.width == 640U) {
                    if (std::getenv("MCR_DEBUG_HUD_FRAME") != nullptr) {
                        std::cout << "hud_frame raster=" << course.raster.width << 'x'
                                  << course.raster.height << " composited="
                                  << composited_raster_pixels.size() << "\n";
                    }
                    constexpr std::size_t full_width = 640U;
                    constexpr std::size_t full_height = 480U;
                    full_frame_pixels.assign(full_width * full_height, 0U);
                    std::copy(composited_raster_pixels.begin(),
                              composited_raster_pixels.begin() +
                                  static_cast<std::ptrdiff_t>(full_width * 460U),
                              full_frame_pixels.begin());
                    render::TimeTrialHudSprites sprites;
                    sprites.lap_label = hud_lap_label;
                    sprites.best_label = hud_bt_label;
                    sprites.false_start_banner = hud_false_start_banner;
                    sprites.colon = hud_colon;
                    sprites.big_digits = hud_big_digits;
                    sprites.small_digits = hud_small_digits;
                    render::TimeTrialHudState hud_state;
                    hud_state.lap = hud_lap;
                    hud_state.time_centis = hud_time_centis;
                    hud_state.best_centis = options.best_time_centis;
                    // The session's shadow car owns destruction/respawn; the
                    // replayed state owns damage already present when the
                    // replay starts. The lower value is the displayed health.
                    hud_state.health = std::min(
                        hud_health, static_cast<int>(active_state.current_health));
                    hud_state.max_health = hud_max_health;
                    if (const char* forced_health =
                            std::getenv("MCR_DEBUG_FORCE_HEALTH")) {
                        hud_state.health = std::atoi(forced_health);  // QA aid only
                    }
                    const auto marker = formats::course_minimap_position(
                        active_state.pos_x, active_state.pos_y,
                        course.payload.minimap_world_scale());
                    hud_state.marker_x = marker.x;
                    hud_state.marker_y = marker.y;
                    hud_state.marker_visible = hud_minimap.has_value();
                    if (std::getenv("MCR_DEBUG_MINIMAP_MARKER") != nullptr) {
                        std::cout << "marker tick=" << active_state.tick
                                  << " x=" << marker.x << " y=" << marker.y
                                  << " pos=" << active_state.pos_x << ','
                                  << active_state.pos_y << '\n';
                    }
                    hud_state.false_start_banner_visible =
                        hud_false_start_banner_visible;
                    render::draw_time_trial_hud(full_frame_pixels, full_width,
                                                full_height, sprites, hud_state,
                                                hud_minimap ? &*hud_minimap : nullptr);
                    if (std::getenv("MCR_DEBUG_HUD_FRAME_DUMP") != nullptr) {
                        {
                            std::vector<std::uint8_t> rgba(full_width * full_height * 4U);
                            for (std::size_t i = 0; i < full_frame_pixels.size(); ++i) {
                                const auto v = full_frame_pixels[i];
                                rgba[i * 4U + 0U] = static_cast<std::uint8_t>(((v >> 11) & 31U) << 3);
                                rgba[i * 4U + 1U] = static_cast<std::uint8_t>(((v >> 5) & 63U) << 2);
                                rgba[i * 4U + 2U] = static_cast<std::uint8_t>((v & 31U) << 3);
                                rgba[i * 4U + 3U] = 255U;
                            }
                            write_ppm(std::filesystem::path(
                                std::getenv("MCR_DEBUG_HUD_FRAME_DUMP")),
                                static_cast<int>(full_width),
                                static_cast<int>(full_height), rgba);
                        }
                    }
                    upload_width = full_width;
                    upload_height = full_height;
                    upload_pixels = &full_frame_pixels;
                }
                const auto background_upload_start = std::chrono::steady_clock::now();
                renderer.replace_background_rgb565(
                    upload_width, upload_height, *upload_pixels);
                scene_profile.background_upload_nanoseconds +=
                    elapsed_nanoseconds(background_upload_start);
                ++scene_profile.raster_updates;
                skid_background_uploaded = true;
            } else {
                if (camera_moved || skid_background_uploaded) {
                    const auto background_upload_start =
                        std::chrono::steady_clock::now();
                    renderer.replace_background_rgb565(
                        course.raster.width, course.raster.height,
                        course.raster.pixels);
                    scene_profile.background_upload_nanoseconds +=
                        elapsed_nanoseconds(background_upload_start);
                    ++scene_profile.raster_updates;
                    skid_background_uploaded = false;
                }
            }

            const double visual_heading = active_state.yaw - captured_projection_world_yaw;
            // Original body placement (FUN_00423c50 -> FUN_00416e60/FUN_00413700):
            // the body path passes no height-above-ground state, and FUN_00413a60
            // applies the v118 sun displacement only in the shadow mode
            // (param_4 == 0; the body calls it with param_4 == 1). The airborne
            // body therefore keeps the pinned anchor exactly, and the earlier
            // * 119.0 upward anchor shift was an inference, not original
            // behavior (removed; see MCR-10-COURSE-4-AIRBORNE-RENDER.md).
            const std::array<double, 2U>& airborne_anchor = captured_vehicle_anchor;
            const auto projection_start = std::chrono::steady_clock::now();
            // Original AsphaltDuell.exe FUN_0040bb80 (0x40bba3) -> 0x423fe5:
            // visual steer byte is quantized with kSlideYawMultiplier (1.3f) and pi,
            // then reconstructed with 2*pi/256, giving an amplification factor
            // of 2.0 / 1.3 (~1.538x) for visual front wheel steering during drift/turn.
            constexpr float kPi = 3.14159265358979323846F;
            constexpr float kSlideYawMultiplier = 1.3F;
            const auto byte_steer = static_cast<std::int8_t>(std::clamp(
                std::lround((static_cast<double>(active_state.visual_steer_angle) /
                             (static_cast<double>(kSlideYawMultiplier) * static_cast<double>(kPi))) * 256.0),
                -128L, 127L));
            const double visual_wheel_steer =
                static_cast<double>(byte_steer) * (2.0 * static_cast<double>(kPi) / 256.0);
            // FUN_0040b9c0 (0x40b9d2..0x40bad9, 0x40bb5d..0x40bb82): body roll
            // adds visual drift lean (`lat_accel / -300`, clamped `[-0.3, 0.3]`,
            // zeroed while spinning), while shadow roll at 0x40bc33 omits it.
            const double visual_roll =
                active_state.roll +
                static_cast<double>(
                    simulation::original_vehicle_visual_drift_roll(active_state));
            const auto pose_result = render::project_native_race_vehicle_pose(
                vehicle.payload, *vehicle.mesh.native_wheels,
                captured_a1_main_matrix(),
                vehicle.prepared_race_body_source->z_alignment_reference,
                visual_heading, visual_wheel_steer,
                static_cast<double>(active_state.wheel_spin),
                captured_a1_face_orientation_matrix(), captured_a1_light,
                active_state.pitch, visual_roll);
            const auto* pose =
                std::get_if<render::NativePickerProjection>(&pose_result);
            if (!pose) {
                throw std::runtime_error(
                    "inferred A1 vehicle pose could not be projected");
            }
            auto placed = *pose;
            const auto viewport_offsets =
                render::native_drive_projection_centering_offsets(
                    placed, airborne_anchor[0], airborne_anchor[1]);
            if (!viewport_offsets) {
                throw std::runtime_error(
                    "inferred A1 vehicle bounds cannot be centered safely");
            }
            if (!render::apply_native_main_viewport_mode1(
                    placed, static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height),
                    (*viewport_offsets)[0], (*viewport_offsets)[1])) {
                throw std::runtime_error(
                    "following-camera vehicle projection left the A1 viewport");
            }
            if (std::getenv("MCR10_DUMP_PROJECTION") != nullptr) {
                static bool dumped = false;
                if (!dumped) {
                    dumped = true;
                    std::cerr << std::setprecision(17) << "native_anchor "
                              << captured_vehicle_anchor[0] << ' '
                              << captured_vehicle_anchor[1] << '\n';
                    std::cerr << "native_projection bounds="
                              << placed.bounds.x_origin << ','
                              << placed.bounds.y_origin << ','
                              << placed.bounds.width << ','
                              << placed.bounds.height
                              << " vertices=" << placed.vertices.size()
                              << '\n';
                    const auto& pv =
                        vehicle.prepared_race_body_source->prepared_vertices;
                    std::cerr
                        << "native_prepared translation=" << pv.translation.x
                        << ',' << pv.translation.y << ',' << pv.translation.z
                        << " z_ref="
                        << vehicle.prepared_race_body_source
                               ->z_alignment_reference
                        << '\n';
                    for (std::size_t i = 0; i < placed.vertices.size(); ++i) {
                        std::cerr << "nv " << i << ' '
                                  << placed.vertices[i].x_16_16 << ' '
                                  << placed.vertices[i].y << ' '
                                  << placed.vertices[i].z_16_16 << '\n';
                    }
                }
            }
            renderer.replace_race_projection(placed, true);
            active_race_projection = std::move(placed);
            scene_profile.projection_nanoseconds +=
                elapsed_nanoseconds(projection_start);

            const auto visibility_start = std::chrono::steady_clock::now();
            renderer.clear_race_visibility();
            if (course.visibility) {
                const auto& bounds = active_race_projection->bounds;
                auto visibility_result = render::build_native_visibility_runs(
                    course.visibility->grid(),
                    {bounds.x_origin, bounds.y_origin,
                     bounds.x_origin + bounds.width / 2,
                     bounds.y_origin + bounds.height},
                    course.camera[0], course.camera[1]);
                const auto* visibility =
                    std::get_if<render::NativeVisibilityRuns>(&visibility_result);
                if (!visibility) {
                    throw std::runtime_error(
                        "dynamic vehicle visibility could not be rebuilt");
                }
                // FUN_004137a0 layer selection: 0x6U for ground (layer 0),
                // 0x4U for elevated road/bridges (layer != 0).
                const std::uint16_t vehicle_vis_mask =
                    (active_state.surface_material == 0) ? 0x6U : 0x4U;
                renderer.replace_race_visibility(
                    *visibility, bounds.y_origin, vehicle_vis_mask);
                // Hidden-vehicle direction indicator: if the projected body
                // centre falls in a hidden visibility run, the car is
                // occluded by world geometry. The owner-supplied course-10
                // bridge frame shows a yellow chevron at the vehicle position
                // in exactly that situation.
                // Hidden-vehicle direction indicator: the owner-supplied
                // course-10 bridge frame shows the chevron only when the car
                // is fully covered by world geometry. A centre-point test
                // produced false positives on the bridge round trip (the car
                // is plainly visible at those ticks in the original full
                // frames), so require every row of the projected body span to
                // be inside a non-empty hidden run.
                const int body_x0 = bounds.x_origin;
                const int body_x1 = bounds.x_origin + bounds.width / 2;
                const int body_y0 = bounds.y_origin;
                const int body_y1 = bounds.y_origin + bounds.height;
                bool body_hidden =
                    body_x1 > body_x0 && body_y1 > body_y0;
                for (int y = body_y0; y < body_y1 && body_hidden; ++y) {
                    const int row = y - bounds.y_origin;
                    if (row < 0 || static_cast<std::size_t>(row) >=
                                      visibility->rows.size()) {
                        body_hidden = false;
                        break;
                    }
                    bool row_hidden = false;
                    for (const auto& run :
                         visibility->rows[static_cast<std::size_t>(row)]) {
                        if (run.left_x <= body_x0 && run.right_x >= body_x1) {
                            row_hidden =
                                run.code != 0U &&
                                (run.code & vehicle_vis_mask) == 0U;
                            break;
                        }
                    }
                    if (!row_hidden) body_hidden = false;
                }
                hud_arrow_visible = body_hidden;
                const int centre_x = bounds.x_origin + bounds.width / 4;
                const int centre_y = bounds.y_origin + bounds.height / 2;
                if (std::getenv("MCR_DEBUG_ARROW_DUMP") != nullptr) {
                    std::cout << "arrow tick=" << active_state.tick
                              << " visible=" << (hud_arrow_visible ? 1 : 0)
                              << " centre=" << centre_x << ',' << centre_y
                              << " pos=" << active_state.pos_x << ','
                              << active_state.pos_y << ','
                              << active_state.pos_z << '\n';
                }
                if (hud_arrow_visible) {
                    hud_arrow_x = static_cast<double>(centre_x);
                    hud_arrow_y = static_cast<double>(centre_y);
                    const auto offsets = course_camera_offsets();
                    const auto here = render::project_original_race_world_point(
                        {static_cast<float>(active_state.pos_x),
                         static_cast<float>(active_state.pos_y),
                         static_cast<float>(active_state.pos_z)},
                        original_camera_matrix, offsets);
                    const auto ahead = render::project_original_race_world_point(
                        {static_cast<float>(active_state.pos_x + active_state.forward_x),
                         static_cast<float>(active_state.pos_y + active_state.forward_y),
                         static_cast<float>(active_state.pos_z)},
                        original_camera_matrix, offsets);
                    if (here && ahead) {
                        hud_arrow_angle = std::atan2(
                            static_cast<double>((*ahead)[1] - (*here)[1]),
                            static_cast<double>((*ahead)[0] - (*here)[0]));
                    }
                }
            }
            scene_profile.visibility_nanoseconds +=
                elapsed_nanoseconds(visibility_start);

            const auto shadow_start = std::chrono::steady_clock::now();
            const auto height_above_ground = std::max(
                0.0F,
                static_cast<float>(active_state.pos_z) -
                    static_cast<float>(active_state.ground_z));
            const auto shadow = render::project_native_race_ground_shadow(
                vehicle.payload,
                *vehicle.mesh.native_wheels,
                captured_a1_main_matrix(),
                vehicle.prepared_race_body_source->z_alignment_reference,
                visual_heading,
                active_state.pitch,
                active_state.roll,
                height_above_ground,
                (*viewport_offsets)[0],
                (*viewport_offsets)[1],
                static_cast<std::int32_t>(raster_width),
                static_cast<std::int32_t>(raster_height));
            // FUN_00413a10 shadow layer selection: 0x7U for ground (layer 0),
            // 0x5U for elevated road/bridges (layer != 0).
            const std::uint16_t shadow_vis_mask =
                (active_state.surface_material == 0) ? 0x7U : 0x5U;
            if (!submit_projected_ground_shadow(
                    renderer, course.visibility, course.camera, shadow,
                    static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height),
                    shadow_vis_mask)) {
                throw std::runtime_error(
                    "dynamic ground-shadow visibility could not be rebuilt");
            }
            scene_profile.shadow_nanoseconds +=
                elapsed_nanoseconds(shadow_start);
            if (hud_explosion_age >= 0) {
                // Destroyed driver (+0x795 == 0): the car and its shadow are gone;
                // the explosion effect is composited into the raster instead.
                // Keep the projection installed (the renderer requires one) but move
                // every vertex far below the viewport so the car is not visible.
                auto hidden = *active_race_projection;
                for (auto& vertex : hidden.vertices) vertex.y += 100000;
                std::fill(hidden.native_face_visibility.begin(),
                          hidden.native_face_visibility.end(), std::uint8_t{0});
                renderer.replace_race_projection(hidden, true);
                renderer.clear_race_ground_shadow();
            }

            // FUN_00423c50 (0x424093..0x42410a): build smoke/dust ribbon quads for
            // the renderer to draw after shadows (0x423dbc) and before vehicle
            // bodies (0x42410a) via FUN_0043a7d0/FUN_0043a090.
            std::vector<render::NativeSmokeRibbonQuad> smoke_quads;
            const auto smoke_offsets = course_camera_offsets();
            const std::optional<render::NativeVisibilityGrid> smoke_visibility_grid =
                course.visibility ? std::optional<render::NativeVisibilityGrid>(
                                        course.visibility->grid())
                                  : std::nullopt;
            for (std::size_t wheel = 0U;
                 wheel < simulation::OriginalSmokePool::kWheelCount; ++wheel) {
                const auto trail = active_smoke_pool.wheel_trail_puffs(wheel);
                if (trail.size() < 2U) continue;
                std::vector<render::NativeSmokeTrailPuffInput> inputs;
                inputs.reserve(trail.size());
                for (const auto& puff : trail) {
                    inputs.push_back(render::NativeSmokeTrailPuffInput{
                        puff.x, puff.y, puff.z, puff.lifetime, puff.sequence,
                        puff.kind, puff.layer, puff.dir_x, puff.dir_y});
                }
                auto wheel_quads = render::build_native_smoke_ribbon_quads(
                    inputs, original_camera_matrix, smoke_offsets,
                    course.camera[0], course.camera[1],
                    static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height),
                    smoke_visibility_grid ? &*smoke_visibility_grid : nullptr);
                smoke_quads.insert(smoke_quads.end(),
                                   std::make_move_iterator(wheel_quads.begin()),
                                   std::make_move_iterator(wheel_quads.end()));
            }
            if (smoke_quads.empty()) {
                renderer.clear_race_smoke_ribbons();
            } else {
                renderer.replace_race_smoke_ribbons(std::move(smoke_quads));
            }
        };
        legacy_callbacks.update_scene = [&](const simulation::VehicleState& state) {
            current_legacy_drive_state = state;
            update_original_scene(orig_state, skid_marks, drift_smoke);
        };
        const auto handle_context_key = [&](SDL_Keycode key,
                                            bool context_change_allowed) -> bool {
            if (!context_change_allowed &&
                ((key >= SDLK_0 && key <= SDLK_7) ||
                 key == SDLK_LEFTBRACKET || key == SDLK_PAGEUP ||
                 key == SDLK_RIGHTBRACKET || key == SDLK_PAGEDOWN ||
                 key == SDLK_COMMA || key == SDLK_PERIOD)) {
                std::cout << "drive_context_change=rejected while trace is active\n";
                return false;
            }
            bool reload_vehicle = false;
            bool reload_course = false;
            std::size_t next_course = course.resource_id;
            if (key >= SDLK_0 && key <= SDLK_7) {
                reload_vehicle = scene.select_vehicle_model(
                    static_cast<std::size_t>(key - SDLK_0));
            } else if (key == SDLK_LEFTBRACKET || key == SDLK_PAGEUP) {
                scene.vehicle.cycle_variant(-1);
                reload_vehicle = true;
            } else if (key == SDLK_RIGHTBRACKET || key == SDLK_PAGEDOWN) {
                scene.vehicle.cycle_variant(1);
                reload_vehicle = true;
            } else if (key == SDLK_COMMA) {
                next_course = (course.resource_id + app::confirmed_liga_stage_count - 1U) %
                              app::confirmed_liga_stage_count;
                reload_course = true;
            } else if (key == SDLK_PERIOD) {
                next_course = (course.resource_id + 1U) %
                              app::confirmed_liga_stage_count;
                reload_course = true;
            } else {
                return false;
            }
            if (reload_vehicle) {
                replace_vehicle();
                orig_params = simulation::OriginalVehicleParameters::from_model_index(
                    vehicle.model);
                (void)simulation::apply_original_model_collision_ellipse(
                    orig_params, vehicle.payload);
                original_camera_center =
                    simulation::original_model_start_camera_center(vehicle.payload);
                if (!std::isfinite(original_camera_center)) {
                    throw std::runtime_error(
                        "selected vehicle has no finite original camera-center scalar");
                }
                orig_state = make_course_initial_state();
                const auto next_camera = camera_origin_for_state(orig_state);
                if (!next_camera) {
                    throw std::runtime_error(
                        "selected vehicle produced an invalid original start camera");
                }
            }
            if (reload_course) {
                replace_course(next_course);
                collision_world =
                    simulation::CourseCollisionWorld::from_course_payload(
                        course.payload);
                orig_state = make_course_initial_state();
                const auto next_camera = camera_origin_for_state(orig_state);
                if (!next_camera) {
                    throw std::runtime_error(
                        "selected course produced an invalid original start camera");
                }
                skid_marks.clear();
                drift_smoke.clear();
            }
            if (reload_vehicle || reload_course) {
                prepare_drive_context();
                report_state(course, vehicle, renderer.graphics_description(),
                             frame.race_projection_preview,
                             active_race_projection ? &*active_race_projection
                                                    : nullptr,
                             projected_culling_mode);
                return true;
            }
            return false;
        };
        legacy_callbacks.on_key_down = [&](SDL_Keycode key) {
            const bool trace_active = options.legacy_record_trace_path ||
                                      legacy_drive_playback;
            return handle_context_key(key, !trace_active);
        };
        const auto render_frame = [&](std::uint64_t rendered_tick) {
            renderer.draw(camera, frame);
            for (auto& capture : drive_captures) {
                if (capture.captured || rendered_tick < capture.tick) {
                    continue;
                }
                int capture_width{};
                int capture_height{};
                const auto pixels = renderer.read_rgba(
                    capture_width, capture_height);
                write_ppm(capture.path, capture_width, capture_height, pixels);
                capture.captured = true;
                std::cout << "drive_capture=target_tick=" << capture.tick
                          << " actual_tick=" << rendered_tick
                          << " path=" << capture.path.string() << '\n';
            }
            renderer.present();
        };
        legacy_callbacks.render = [&] {
            render_frame(current_legacy_drive_state.tick);
        };
        std::cout << "drive_scene=DAT RGB565 raster with reconstructed original"
                     " race-camera projection and per-course offsets\n"
                  << "drive_pose=body yaw, steering, wheel spin, and shadow rotation"
                     " are reconstructed approximations; reset restores captured pose\n";
        int drive_result{};
        if (options.drive_mode) {
            const auto make_original_context = [&] {
                return app::OriginalVehicleDriveContext{
                    .identity = {
                        static_cast<std::uint32_t>(course.resource_id),
                        static_cast<std::uint32_t>(vehicle.dat_resource),
                        static_cast<std::uint32_t>(vehicle.model),
                        static_cast<std::uint32_t>(vehicle.variant),
                    },
                    .initial_state = make_course_initial_state(),
                    .parameters = orig_params,
                    .collision_world = collision_world,
                };
            };
            auto original_context = make_original_context();
            app::NativeOriginalDriveLoopCallbacks original_callbacks;
            original_callbacks.on_step =
                [&](const simulation::OriginalVehicleState& state,
                    simulation::SkidMarkPool& marks) {
                    last_stepped_state = state;
                    ingest_skid_emissions(state, marks, true);
                };
            original_callbacks.on_session =
                [&](const simulation::TimeTrialSession& session) {
                    hud_lamps = session.lamps();
                    hud_active = true;
                    hud_explosion_age = session.driver().explosion_age;
                    // The false-start message is independent of
                    // last_hud_event: FUN_0040d380 overwrites that with 7 on
                    // the destroyed pass, while the banner keeps blinking
                    // until the post-green respawn (measured windows in
                    // time_trial_hud.hpp).
                    hud_false_start_banner_visible =
                        session.driver().false_start &&
                        render::false_start_banner_visible_for(
                            session.driver().false_start_ticks);
                    if (session.driver().explosion_age == 0 &&
                        !hud_display_destroyed) {
                        hud_frozen_state = last_stepped_state;
                        hud_frozen_state.pos_x = session.driver().destruction_x;
                        hud_frozen_state.pos_y = session.driver().destruction_y;
                        hud_frozen_state.pos_z = session.driver().destruction_z;
                        hud_frozen_state.speed = 0.0;
                        hud_frozen_state.speed_2d = 0.0F;
                        hud_frozen_state.signed_speed = 0.0F;
                        hud_frozen_state.vel_x = 0.0;
                        hud_frozen_state.vel_y = 0.0;
                        hud_frozen_state.vel_z = 0.0;
                        hud_display_destroyed = true;
                    }
                    if (session.driver().explosion_age == 0) {
                        fireball_sprite.x = session.driver().destruction_x;
                        fireball_sprite.y = session.driver().destruction_y;
                        fireball_sprite.z = session.driver().destruction_z;
                        fireball_sprite.active = true;
                    }
                    if (session.driver().explosion_age < 0) {
                        fireball_sprite.active = false;
                    }
                    if (session.driver().explosion_age == 0 &&
                        (std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr ||
                         std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr ||
                         std::getenv("MCR_DESTRUCTION_MESHES") != nullptr) &&
                        (particle_textures != std::nullopt ||
                         object_dump_ready ||
                         destruction_meshes.has_value())) {
                        // Experimental textured burst: DAT 138 frames 7 (fire)
                        // and 1 (smoke), using the recovered spawn cone and
                        // the integrator from FUN_00410460/FUN_004103a0.
                        constexpr double pi = 3.14159265358979323846;
                        auto next = [&]() {
                            texture_rng = texture_rng * 1664525U + 1013904223U;
                            return texture_rng >> 8U;
                        };
                        std::size_t particle_index = 0;
                        for (auto& p : texture_particles) {
                            const double a1 = static_cast<double>(next() & 0x7fffU) /
                                              32768.0 * pi;
                            const double a2 = static_cast<double>(next() & 0x7fffU) /
                                                  32768.0 * (pi / 4.0) -
                                              pi / 2.0;
                            const double radius =
                                0.55 + static_cast<double>(next() & 0x7fffU) /
                                           32768.0 * 0.35;
                            p.x = session.driver().destruction_x;
                            p.y = session.driver().destruction_y;
                            p.z = session.driver().destruction_z;
                            p.vx = session.driver().destruction_planar_vx * 0.25 +
                                   std::cos(a2) * std::cos(a1) * radius;
                            p.vy = session.driver().destruction_planar_vy * 0.25 +
                                   std::sin(a2) * radius;
                            p.vz = session.driver().destruction_vz * 0.25 +
                                   std::cos(a2) * std::sin(a1) * radius;
                            p.angle = static_cast<double>(next() & 0x7ffU) /
                                      2048.0 * 2.0 * pi;
                            p.spin = (static_cast<double>(next() & 0x3ffU) /
                                          1024.0 - 0.5) * 0.2;
                            p.age = 0;
                            const bool fire_only =
                                std::getenv("MCR_DESTRUCTION_OBJECT_FIRE_ONLY") !=
                                nullptr;
                            p.type = static_cast<int>(
                                fire_only ? 5 + particle_index % 2U
                                          : 5 + particle_index % 9U);
                            ++particle_index;
                            p.active = true;
                        }
                        texture_effect_active = true;
                    } else if (session.driver().explosion_age > 0 &&
                               texture_effect_active) {
                        for (auto& p : texture_particles) {
                            if (!p.active) continue;
                            p.vz -= 1.0 / 120.0;
                            p.x += p.vx / 120.0;
                            p.y += p.vy / 120.0;
                            p.z += p.vz / 120.0;
                            p.angle += p.spin;
                            ++p.age;
                            if (p.z <= -0.05) p.active = false;
                        }
                    }
                    if (session.driver().explosion_age < 0) {
                        hud_display_destroyed = false;
                        texture_effect_active = false;
                    }
                    // Original display: laps_started == -1 before the start
                    // line shows `0`; after the crossing it shows `1`. The
                    // renderer indexes the big-digit table with the raw value
                    // (base + 0x22c), so the displayed lap is laps_started + 1.
                    hud_lap = std::clamp(session.driver().laps_started + 1, 0,
                                         std::max(0, session.config().laps));
                    // The original current-time field is the driver's race
                    // tick counter +0xae8 (zeroed while stage <= 2), converted
                    // with ticks * 100 / 120.
                    hud_time_centis =
                        static_cast<int>(session.driver().total_ticks) * 100 / 120;
                    // The session advances the authoritative HUD car; in
                    // replay mode this is a shadow copy that still applies the
                    // false-start damage and respawn.
                    hud_health = session.driver().hud_health;
                    hud_max_health = session.driver().hud_max_health;
                };
            original_callbacks.update_scene =
                [&](const simulation::OriginalVehicleState& state,
                    const simulation::SkidMarkPool& marks,
                    const simulation::OriginalSmokePool& smoke_pool) {
                    update_original_scene(state, marks, smoke_pool);
                };
            original_callbacks.render =
                [&](const simulation::OriginalVehicleState& state,
                    const simulation::SkidMarkPool&) {
                    render_frame(state.tick);
                };
            original_callbacks.on_key_down =
                [&](SDL_Keycode key, bool context_change_allowed)
                    -> std::optional<app::OriginalVehicleDriveContext> {
                    if (!handle_context_key(key, context_change_allowed)) {
                        return std::nullopt;
                    }
                    return make_original_context();
                };
            app::NativeOriginalDriveLoopOptions drive_options;
            drive_options.record_trace_path =
                options.original_record_trace_path;
            drive_options.collect_diagnostics = options.drive_diagnostics ||
                options.drive_diagnostic_trace_path.has_value();
            drive_options.diagnostic_trace_path =
                options.drive_diagnostic_trace_path;
            drive_options.playback_replay = original_drive_playback;
            drive_options.playback_live_clock =
                options.original_live_replay_path.has_value();
            drive_options.playback_render_every_tick =
                !options.drive_captures.empty();
            if (options.time_trial) {
                drive_options.time_trial = simulation::make_time_trial_config(
                    course.payload,
                    simulation::original_model_start_half_extent(vehicle.payload),
                    static_cast<std::int32_t>(options.time_trial_laps),
                    orig_params.max_health);
                // Retained QA traces whose first record is already green do
                // not carry the countdown phase; start the HUD shadow session
                // at green so total_ticks/running time align with the trace.
                drive_options.time_trial->start_stage =
                    static_cast<std::int32_t>(options.time_trial_start_stage);
            }
            drive_result = app::run_native_original_drive_loop(
                renderer.window(), std::move(original_context),
                std::move(original_callbacks), std::move(drive_options));
        } else {
            app::NativeLegacyDriveLoopOptions drive_options;
            drive_options.record_trace_path =
                options.legacy_record_trace_path;
            drive_options.collect_diagnostics = options.drive_diagnostics ||
                options.drive_diagnostic_trace_path.has_value();
            drive_options.diagnostic_trace_path =
                options.drive_diagnostic_trace_path;
            drive_options.playback_replay = legacy_drive_playback;
            drive_options.playback_live_clock =
                options.legacy_live_replay_path.has_value();
            drive_result = app::run_native_legacy_drive_loop(
                renderer.window(), std::move(legacy_callbacks),
                std::move(drive_options));
        }
        const auto average_milliseconds = [](std::uint64_t total,
                                             std::uint64_t count) {
            return count == 0U ? 0.0 : static_cast<double>(total) /
                static_cast<double>(count) / 1'000'000.0;
        };
        std::cout << std::fixed << std::setprecision(2)
                  << "drive_scene_perf=updates=" << scene_profile.scene_updates
                  << " raster_refreshes=" << scene_profile.raster_updates
                  << " avg_raster_scroll_ms="
                  << average_milliseconds(
                      scene_profile.raster_scroll_nanoseconds,
                      scene_profile.raster_updates)
                  << " avg_background_upload_ms="
                  << average_milliseconds(
                      scene_profile.background_upload_nanoseconds,
                                          scene_profile.raster_updates)
                  << " avg_projection_ms="
                  << average_milliseconds(scene_profile.projection_nanoseconds,
                                          scene_profile.scene_updates)
                  << " avg_visibility_ms="
                  << average_milliseconds(scene_profile.visibility_nanoseconds,
                                          scene_profile.scene_updates)
                  << " avg_shadow_ms="
                  << average_milliseconds(scene_profile.shadow_nanoseconds,
                                          scene_profile.scene_updates)
                  << '\n';
        for (const auto& capture : drive_captures) {
            if (!capture.captured) {
                std::cout << "drive_capture=not_reached target_tick="
                          << capture.tick << " path=" << capture.path.string()
                          << '\n';
            }
        }
        if (drive_profile_enabled) {
            const auto profile = renderer.render_profile();
            std::cout << std::fixed << std::setprecision(3)
                      << "drive_render_profile=frames=" << profile.draw_frames
                      << " scanline_frames=" << profile.scanline_frames
                      << " setup_ms_per_frame="
                      << average_milliseconds(profile.scanline_setup_cpu_nanoseconds,
                                              profile.draw_frames)
                      << " face_raster_ms_per_frame="
                      << average_milliseconds(profile.face_raster_cpu_nanoseconds,
                                              profile.draw_frames)
                      << " resolve_convert_ms_per_frame="
                      << average_milliseconds(profile.scanline_resolve_cpu_nanoseconds,
                                              profile.draw_frames)
                      << " rgba_upload_ms_per_frame="
                      << average_milliseconds(
                          profile.scanline_texture_upload_cpu_nanoseconds,
                          profile.draw_frames)
                      << " draw_submit_ms_per_frame="
                      << average_milliseconds(profile.draw_call_cpu_nanoseconds,
                                              profile.draw_frames)
                      << " gpu_draw_ms_per_sample="
                      << average_milliseconds(profile.gpu_draw_call_nanoseconds,
                                              profile.gpu_draw_call_samples)
                      << " gpu_draw_samples=" << profile.gpu_draw_call_samples
                      << " gpu_draw_pending="
                      << profile.gpu_draw_call_samples_pending
                      << " gpu_draw_skipped="
                      << profile.gpu_draw_call_samples_skipped
                      << " gpu_timer_queries="
                      << (profile.gpu_draw_timer_queries_available ? "available"
                                                                   : "unavailable")
                      << " swap_ms_per_frame="
                      << average_milliseconds(profile.present_swap_nanoseconds,
                                              profile.present_calls)
                      << '\n';
        }
        return drive_result;
    }
    std::cout << "controls=0-7:model Left/Right:variant comma/period:course "
                 "P:A1-matrix-projection/diagnostic-orbit left-drag:diagnostic-orbit "
                 "C:projected-winding-cull-mode mouse-wheel:diagnostic-zoom "
                 "R:reset-A1-reference Esc:quit\n"
              << (frame.race_projection_preview &&
                          course.resource_id == canonical_course_resource &&
                          vehicle.model == canonical_vehicle_model &&
                          vehicle.variant == canonical_vehicle_variant
                      ? "fidelity=A1 zero-angle body+wheel vertices replayed;"
                        " face preparation, lighting, pose, HUD and full-frame parity unverified\n"
                      : frame.race_projection_preview
                          ? "fidelity=captured A1 matrix is diagnostic for this DAT selection;"
                            " original pose, Z baseline and face parity are unverified\n"
                          : "fidelity=background-only exact captures; projected mode unavailable or toggled off\n");
    if (options.capture_path) {
        renderer.draw(camera, frame);
        renderer.present();
        int capture_width{};
        int capture_height{};
        const auto pixels = renderer.read_rgba(capture_width, capture_height);
        write_ppm(*options.capture_path, capture_width, capture_height, pixels);
        std::cout << "capture=" << options.capture_path->string()
                  << " size=" << capture_width << 'x' << capture_height << '\n';
        return 0;
    }

    bool running = true;
    bool needs_redraw = true;
    bool orbit_dragging = false;
    float previous_mouse_x{};
    float previous_mouse_y{};
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            // This is a static scene: recompute and upload only after input or
            // a window event, rather than rebuilding the raster every frame.
            needs_redraw = true;
            if (event.type == SDL_EVENT_QUIT) running = false;
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                     event.button.button == SDL_BUTTON_LEFT) {
                orbit_dragging = true;
                previous_mouse_x = event.button.x;
                previous_mouse_y = event.button.y;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT) {
                orbit_dragging = false;
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && orbit_dragging) {
                camera.orbit(event.motion.x - previous_mouse_x,
                             event.motion.y - previous_mouse_y);
                previous_mouse_x = event.motion.x;
                previous_mouse_y = event.motion.y;
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                camera.zoom(static_cast<float>(event.wheel.y));
            }
            else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const auto key = event.key.key;
                bool reload_vehicle = false;
                if (key == SDLK_ESCAPE) running = false;
                else if (key == SDLK_P) {
                    use_a1_matrix_projection = !use_a1_matrix_projection;
                }
                else if (key == SDLK_C) {
                    projected_culling_mode = (projected_culling_mode + 1) % 3;
                    frame.backface_culling = projected_culling_mode != 0;
                    frame.reverse_scanline_winding = projected_culling_mode == 2;
                    std::cout << "projected_culling_mode="
                              << (projected_culling_mode == 0 ? "off"
                                  : projected_culling_mode == 1 ? "normal" : "reversed")
                              << '\n';
                }
                else if (key >= SDLK_0 && key <= SDLK_7) {
                    reload_vehicle = scene.select_vehicle_model(
                        static_cast<std::size_t>(key - SDLK_0));
                } else if (key == SDLK_LEFT || key == SDLK_RIGHT) {
                    scene.vehicle.cycle_variant(key == SDLK_RIGHT ? 1 : -1);
                    reload_vehicle = true;
                } else if (key == SDLK_COMMA || key == SDLK_PERIOD) {
                    const auto next = app::adjacent_confirmed_liga_course_resource(
                        course.resource_id, key == SDLK_PERIOD);
                    if (next && scene.select_course(*next)) replace_course(*next);
                    else std::cerr << "course selection is bounded to confirmed Liga A-G resources 0-34\n";
                } else if (key == SDLK_R) {
                    scene.reset_to_canonical_a1();
                    replace_course(scene.course_resource_id);
                    replace_vehicle();
                    camera.fit(vehicle.mesh.display_minimum,
                               vehicle.mesh.display_maximum);
                    use_a1_matrix_projection = true;
                    projected_culling_mode = 1;
                }
                if (reload_vehicle) replace_vehicle();
                frame.race_projection_preview = use_a1_matrix_projection &&
                    active_race_projection.has_value();
                frame.backface_culling = frame.race_projection_preview &&
                                         projected_culling_mode != 0;
                frame.reverse_scanline_winding = frame.race_projection_preview &&
                                                 projected_culling_mode == 2;
                if (key == SDLK_P && !active_race_projection) {
                    std::cout << "a1_matrix_projection=unavailable for current vehicle;"
                                 " using diagnostic orbit\n";
                }
                if (reload_vehicle || key == SDLK_COMMA || key == SDLK_PERIOD ||
                    key == SDLK_R || key == SDLK_P) {
                    report_state(course, vehicle, renderer.graphics_description(),
                                 frame.race_projection_preview,
                                 active_race_projection
                                     ? &*active_race_projection : nullptr,
                                 projected_culling_mode);
                }
            }
        }
        frame.width = options.width;
        frame.height = options.height;
        frame.race_projection_preview = use_a1_matrix_projection &&
            active_race_projection.has_value();
        frame.backface_culling = frame.race_projection_preview &&
                                 projected_culling_mode != 0;
        frame.reverse_scanline_winding = frame.race_projection_preview &&
                                         projected_culling_mode == 2;
        if (running && needs_redraw) {
            renderer.draw(camera, frame);
            renderer.present();
            needs_redraw = false;
        }
        SDL_Delay(16);
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(parse_options(argc, argv));
    } catch (const std::exception& error) {
        std::cerr << "mcr_race_viewer: " << error.what() << '\n';
        return 1;
    }
}

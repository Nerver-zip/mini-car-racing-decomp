#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "mcr/app/native_drive_loop.hpp"
#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/combat_cues.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/audio/sound_record_queue.hpp"
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/audio/race_audio_controls.hpp"
#include "mcr/audio/race_voice.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/formats/asphalt_duell_texture_bank.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"
#include "mcr/render/catalog_selection.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/fun_tracer_line.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/scene_state.hpp"
#include "mcr/render/vehicle_mesh.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_low_health_particle_position.hpp"
#include "mcr/simulation/fun_nitro_flame_emitter.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"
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
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/simulation/ghost_track.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

using namespace mcr;

constexpr std::size_t raster_width = 640U;
constexpr std::size_t raster_height = 460U;

// Object 10's generated low-poly sphere vertices, observed in the original
// scene dump. Its type-0 mesh is distinct from the BM15 fireball sprite.
constexpr std::array<std::array<std::int16_t, 3U>, 16U>
    destruction_sphere_vertices{{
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
    std::filesystem::path system_font8_path{
        "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"};
    bool executable_explicit{};
    bool frontend_session{};
    bool sandbox_course{};
    bool course_explicit{};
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
    // Options "Car Graphics": 0 Normal, 1 Good, 2 Excellent. The Time Trial
    // draws Normal as Good (0x41eed3..0x41eeee).
    std::size_t car_graphics{1U};
    bool realistic_car_shadow{};
    bool drive_mode{};
    bool no_audio{};
    unsigned master_volume{100U};  // original 0..100 Sound-Volume
    bool time_trial{};
    std::size_t time_trial_laps{1};  // observed in the original Time Trial: [coord+0x41420] = 1
    std::size_t time_trial_start_stage{0};  // QA: retained green-start replays
    int best_time_centis{};  // --best-time-centis (profile record, see HUD evidence)
    bool best_time_centis_set{};
    std::optional<std::int32_t> best_record_ticks;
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
    std::uint16_t shadow_mask,
    std::optional<std::uint16_t> flat_color = std::nullopt) {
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
        *ground, clamped_top, shadow_mask, flat_color);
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
        << " [--dat PATH] [--exe PATH] [--course 0-34 | --sandbox-course 41-51] [--model 0-7]"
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
        << " [--drive-capture-at TICK PATH.ppm]... [--no-audio] [--master-volume 0..100]\n"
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
        << "--sandbox-course loads a candidate DAT course for exploration; "
        << "its start slot and Fun-mode behavior are unverified. Requires --drive.\n"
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
        } else if (arg == "--frontend-session") {
            options.frontend_session = true;
        } else if (arg == "--font8") {
            options.system_font8_path = take("--font8");
        } else if (arg == "--drive") {
            options.drive_mode = true;
        } else if (arg == "--master-volume") {
            std::size_t master{};
            if (!parse_size(take("--master-volume"), master) || master > 100U)
                throw std::runtime_error("--master-volume must be 0..100");
            options.master_volume = static_cast<unsigned>(master);
        } else if (arg == "--no-audio") {
            options.no_audio = true;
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
        } else if (arg == "--sandbox-course") {
            options.sandbox_course = true;
            if (!parse_size(take("--sandbox-course"), options.initial_course) ||
                options.initial_course < 41U || options.initial_course > 51U)
                throw std::runtime_error("--sandbox-course must be a candidate resource in 41..51");
        } else if (arg == "--course") {
            options.course_explicit = true;
            if (!parse_size(take("--course"), options.initial_course) ||
                options.initial_course >= app::confirmed_liga_stage_count)
                throw std::runtime_error("--course must select a confirmed Liga A-G resource (0-34)");
        } else if (arg == "--model") {
            if (!parse_size(take("--model"), options.initial_model) ||
                options.initial_model >= formats::asphalt_duell_vehicle_model_count)
                throw std::runtime_error("--model must be in the range 0-7");
        } else if (arg == "--car-graphics") {
            if (!parse_size(take("--car-graphics"), options.car_graphics) ||
                options.car_graphics > 2U)
                throw std::runtime_error("--car-graphics must be 0, 1 or 2");
        } else if (arg == "--realistic-car-shadow") {
            options.realistic_car_shadow = true;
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
    if (options.sandbox_course &&
        (!options.drive_mode || options.course_explicit || options.time_trial ||
         options.profile_path)) {
        throw std::runtime_error(
            "--sandbox-course requires --drive and cannot be combined with "
            "--course, --time-trial or --profile");
    }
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
    if (options.profile_path) {
        const auto profile = read_asphalt_duell_profile(*options.profile_path);
        options.best_record_ticks = formats::asphalt_duell_profile_course_tick(
            profile, options.initial_course);
        if (!options.best_time_centis_set) {
            if (const auto best = formats::asphalt_duell_profile_best_centis(
                    profile, options.initial_course)) {
                options.best_time_centis = *best;
            }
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

constexpr std::size_t frontend_canvas_width = 640U;
constexpr std::size_t frontend_canvas_height = 480U;

struct FrontendWidgetPixels {
    render::FrontendPointer pointer;
    std::vector<std::uint16_t> button;
    std::vector<std::uint16_t> button_focused;
    std::vector<std::uint16_t> list_frame;
    std::vector<std::uint16_t> button_pressed;

    [[nodiscard]] render::FrontendWidgetArt art() const noexcept {
        return {button, button_focused, list_frame, button_pressed};
    }
};

[[nodiscard]] FrontendWidgetPixels load_frontend_widgets(
    std::ifstream& file, const formats::DatfileIndex& index) {
    const auto load = [&](std::size_t id, std::size_t pixels) {
        const auto bytes = read_resource(file, index, id, 64U * 1024U,
                                         "frontend widget");
        if (bytes.size() != pixels * 3U) {
            throw std::runtime_error("frontend widget art has unexpected size");
        }
        return render::frontend_rgb24_to_rgb565(bytes);
    };
    auto pointer = render::decode_frontend_pointer(
        read_resource(file, index, render::frontend_pointer_resource_id,
                      64U * 1024U, "frontend pointer"));
    if (!pointer) throw std::runtime_error("DAT pointer sprite is invalid");
    return {std::move(*pointer),
            load(111U, render::frontend_button_art_pixels),
            load(113U, render::frontend_button_art_pixels),
            load(114U, render::frontend_list_frame_pixels),
            load(112U, render::frontend_button_art_pixels)};
}

// Copy the current race back buffer into a 640x480 RGB565 canvas, sampling the
// letterboxed viewport when the window was resized.
[[nodiscard]] render::FrontendCanvas capture_race_canvas(
    render::NativeRenderer& renderer) {
    int width = 0;
    int height = 0;
    const auto rgba = renderer.read_rgba(width, height);
    const float scale = std::min(
        static_cast<float>(width) / render::frontend_width,
        static_cast<float>(height) / render::frontend_height);
    const float left = (static_cast<float>(width) -
                        scale * render::frontend_width) * 0.5F;
    const float top = (static_cast<float>(height) -
                       scale * render::frontend_height) * 0.5F;
    render::FrontendCanvas canvas;
    for (int y = 0; y < render::frontend_height; ++y) {
        const int source_y = std::clamp(static_cast<int>(
            top + (static_cast<float>(y) + 0.5F) * scale), 0, height - 1);
        for (int x = 0; x < render::frontend_width; ++x) {
            const int source_x = std::clamp(static_cast<int>(
                left + (static_cast<float>(x) + 0.5F) * scale), 0, width - 1);
            const auto at = (static_cast<std::size_t>(source_y) *
                             static_cast<std::size_t>(width) +
                             static_cast<std::size_t>(source_x)) * 4U;
            canvas.put(x, y, static_cast<std::uint16_t>(
                ((rgba[at] >> 3U) << 11U) | ((rgba[at + 1U] >> 2U) << 5U) |
                (rgba[at + 2U] >> 3U)));
        }
    }
    return canvas;
}

// Opaque upload: the RGB565 overlay path treats black as transparent.
void present_race_canvas(render::NativeRenderer& renderer,
                         const render::FrontendCanvas& canvas) {
    std::vector<std::uint8_t> rgba;
    rgba.reserve(canvas.pixels().size() * 4U);
    for (const auto pixel : canvas.pixels()) {
        const unsigned red = (pixel >> 11U) & 31U;
        const unsigned green = (pixel >> 5U) & 63U;
        const unsigned blue = pixel & 31U;
        rgba.push_back(static_cast<std::uint8_t>((red << 3U) | (red >> 2U)));
        rgba.push_back(static_cast<std::uint8_t>((green << 2U) | (green >> 4U)));
        rgba.push_back(static_cast<std::uint8_t>((blue << 3U) | (blue >> 2U)));
        rgba.push_back(255U);
    }
    renderer.begin_letterboxed_frame(frontend_canvas_width,
                                     frontend_canvas_height);
    renderer.draw_screen_overlay_rgba(frontend_canvas_width,
                                      frontend_canvas_height, rgba);
    renderer.present();
}

[[nodiscard]] app::FrontendKey race_box_key(SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_UP: return app::FrontendKey::up;
    case SDLK_DOWN: return app::FrontendKey::down;
    case SDLK_LEFT: return app::FrontendKey::left;
    case SDLK_RIGHT: return app::FrontendKey::right;
    case SDLK_TAB: return app::FrontendKey::tab;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return app::FrontendKey::enter;
    default: return app::FrontendKey::other;
    }
}

// Run a modal dialog over the frozen race frame. `focused` starts on the
// original's initial button; app::FrontendRaceBox holds the input rules.
// Returns the activated button, or nullopt when the window is closed.
[[nodiscard]] std::optional<int> run_race_dialog(
    render::NativeRenderer& renderer, std::span<const render::FrontendRect> buttons,
    int focused, const render::FrontendCanvas& background,
    const std::function<void(render::FrontendCanvas&, int, int)>& draw,
    const render::FrontendPointer& pointer) {
    (void)SDL_HideCursor();
    std::optional<std::pair<int, int>> mouse;
    app::FrontendRaceBox box{static_cast<int>(buttons.size()), focused};
    // QA only: one line per state change, for the scripted scenario.
    const bool log = std::getenv("MCR_QA_RACE_BOX_LOG") != nullptr;
    std::pair<int, int> logged{-2, -2};
    const auto log_state = [&] {
        const std::pair state{box.focused, box.pressed_look()};
        if (log && state != logged) {
            std::cout << "race_box focused=" << state.first
                      << " pressed=" << state.second << std::endl;
        }
        logged = state;
    };
    const auto present = [&] {
        render::FrontendCanvas canvas = background;
        log_state();
        draw(canvas, box.focused, box.pressed_look());
        if (mouse)
            render::draw_frontend_pointer(
                canvas, pointer, mouse->first, mouse->second,
                static_cast<unsigned>(SDL_GetTicks() /
                                      render::frontend_pointer_frame_ms));
        present_race_canvas(renderer, canvas);
    };
    const auto hit_test = [&](float x, float y) -> int {
        int window_width = 0;
        int window_height = 0;
        SDL_GetWindowSize(renderer.window(), &window_width, &window_height);
        if (window_width <= 0 || window_height <= 0) return -1;
        const float scale = std::min(
            static_cast<float>(window_width) / render::frontend_width,
            static_cast<float>(window_height) / render::frontend_height);
        const float left = (static_cast<float>(window_width) -
                            scale * render::frontend_width) * 0.5F;
        const float top = (static_cast<float>(window_height) -
                           scale * render::frontend_height) * 0.5F;
        const int logical_x = static_cast<int>((x - left) / scale);
        const int logical_y = static_cast<int>((y - top) / scale);
        mouse = std::pair{logical_x, logical_y};
        for (std::size_t i = 0U; i < buttons.size(); ++i) {
            if (buttons[i].contains(logical_x, logical_y))
                return static_cast<int>(i);
        }
        return -1;
    };
    // Input pressed before the dialog opened must not activate a button.
    SDL_FlushEvents(SDL_EVENT_KEY_DOWN, SDL_EVENT_MOUSE_WHEEL);
    present();
    // Input sent from here on reaches the box.
    if (log) std::cout << "race_box_open" << std::endl;
    while (true) {
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, static_cast<Sint32>(
                                  render::frontend_pointer_frame_ms))) {
            if (mouse) present();
            continue;
        }
        // Drain the queue and redraw once: a present waits for the display,
        // so one per motion event falls ever further behind the mouse.
        bool redraw = false;
        std::optional<int> activated;
        do {
            if (event.type == SDL_EVENT_QUIT) return std::nullopt;
            if (event.type == SDL_EVENT_WINDOW_EXPOSED ||
                event.type == SDL_EVENT_WINDOW_RESIZED) {
                redraw = true;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                box.key_down(race_box_key(event.key.key));
                redraw = true;
            } else if (event.type == SDL_EVENT_KEY_UP &&
                       race_box_key(event.key.key) ==
                           app::FrontendKey::enter) {
                activated = box.enter_released();
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                box.pointer_moved(hit_test(event.motion.x, event.motion.y));
                redraw = true;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                box.button_down(hit_test(event.button.x, event.button.y));
                redraw = true;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT) {
                activated =
                    box.button_up(hit_test(event.button.x, event.button.y));
                redraw = true;
            }
            // Later events of the batch belong to the closed box.
        } while (!activated && SDL_PollEvent(&event));
        if (activated) {
            if (log) std::cout << "race_box activated=" << *activated
                               << std::endl;
            return activated;
        }
        if (redraw) present();
    }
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

struct DestructionAssets {
    DestructionMeshArray meshes;
    render::DiagnosticMaterial static_material;
    render::DiagnosticMaterial sphere_material;
};

[[nodiscard]] std::optional<DestructionAssets> load_destruction_assets(
    const Options& options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " +
                                     options.executable_path.string());
        std::cerr << "destruction_assets=unavailable executable_missing\n";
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
    auto parsed =
        formats::parse_asphalt_duell_destruction_meshes(bytes);
    auto parsed_texture =
        formats::parse_asphalt_duell_destruction_texture(bytes);
    auto parsed_sphere_texture =
        formats::parse_asphalt_duell_destruction_sphere_texture(bytes);
    if (auto* meshes = std::get_if<DestructionMeshArray>(&parsed)) {
        auto* texture = std::get_if<formats::AsphaltDuellDestructionTexture>(
            &parsed_texture);
        if (texture == nullptr) {
            const auto& error = std::get<
                formats::AsphaltDuellDestructionMeshError>(parsed_texture);
            throw std::runtime_error(
                "could not decode pinned executable destruction texture "
                "(error " + std::to_string(static_cast<int>(error.code)) +
                ")");
        }
        auto* sphere_texture =
            std::get_if<formats::AsphaltDuellDestructionTexture>(
                &parsed_sphere_texture);
        if (sphere_texture == nullptr) {
            const auto& error = std::get<
                formats::AsphaltDuellDestructionMeshError>(
                    parsed_sphere_texture);
            throw std::runtime_error(
                "could not decode pinned executable procedural sphere "
                "texture (error " +
                std::to_string(static_cast<int>(error.code)) + ")");
        }
        DestructionAssets assets;
        assets.meshes = std::move(*meshes);
        const auto make_material = [](formats::AsphaltDuellDestructionTexture&
                                          source) {
            render::DiagnosticMaterial material;
            render::DiagnosticTexture diagnostic_texture;
            diagnostic_texture.width = source.width;
            diagnostic_texture.height = source.height;
            diagnostic_texture.opaque_word = source.opaque_word;
            diagnostic_texture.palette_base = 0U;
            diagnostic_texture.palette_count = static_cast<std::uint32_t>(
                source.palette_words.size());
            diagnostic_texture.sample_bytes = std::move(source.sample_bytes);
            // FUN_004153d0 scales bytes low-to-high, then packs high/middle/
            // low into the red/green/blue masks. The native ramp helper uses
            // that same numeric 0x00RRGGBB order, so retain source words.
            material.raw_palette_words = std::move(source.palette_words);
            material.textures.push_back(std::move(diagnostic_texture));
            return material;
        };
        assets.static_material = make_material(*texture);
        assets.sphere_material = make_material(*sphere_texture);
        return assets;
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

struct DestructionRenderVertex {
    std::array<double, 3U> position{};
};

struct DestructionRenderFace {
    std::array<std::size_t, 4U> vertex_indices{};
    std::array<std::uint8_t, 3U> color{};
    std::uint8_t corner_count{};
    std::uint8_t backface_flags{};
    std::array<std::uint32_t, 4U> packed_corner_words{};
    std::uint8_t texture_selector{0x80U};
};

struct DestructionRenderMesh {
    std::uint16_t object_index{};
    std::vector<DestructionRenderVertex> vertices;
    std::vector<DestructionRenderFace> faces;
};

using CanonicalDestructionGeometry = std::array<DestructionRenderMesh, 7U>;

void recenter_destruction_mesh(
    DestructionRenderMesh& mesh,
    std::array<std::int32_t, 3U> pre_center_translation = {}) noexcept {
    if (mesh.vertices.empty()) return;
    std::array<std::int32_t, 3U> minimum{};
    std::array<std::int32_t, 3U> maximum{};
    for (std::size_t axis = 0U; axis < minimum.size(); ++axis) {
        const auto coordinate = static_cast<std::int32_t>(
            mesh.vertices.front().position[axis]);
        minimum[axis] = coordinate;
        maximum[axis] = coordinate;
    }
    for (const auto& vertex : mesh.vertices) {
        for (std::size_t axis = 0U; axis < minimum.size(); ++axis) {
            const auto coordinate =
                static_cast<std::int32_t>(vertex.position[axis]);
            minimum[axis] = std::min(minimum[axis], coordinate);
            maximum[axis] = std::max(maximum[axis], coordinate);
        }
    }
    for (auto& vertex : mesh.vertices) {
        for (std::size_t axis = 0U; axis < minimum.size(); ++axis) {
            const auto coordinate = static_cast<std::int32_t>(
                vertex.position[axis]);
            vertex.position[axis] = static_cast<double>(
                render::destruction_recenter_coordinate_after_input_translation(
                    coordinate, minimum[axis], maximum[axis],
                    pre_center_translation[axis]));
        }
    }
}

[[nodiscard]] std::optional<CanonicalDestructionGeometry>
build_canonical_destruction_geometry(
    const DestructionMeshArray& executable_meshes,
    const LoadedVehicle& vehicle) {
    // Paint variants of a model share vertices, faces and component groups.
    if (vehicle.model != canonical_vehicle_model ||
        !vehicle.prepared_race_body_source) {
        return std::nullopt;
    }

    const auto& body_translation = vehicle.prepared_race_body_source
                                       ->prepared_vertices.translation;
    const std::array<std::int32_t, 3U> component_pre_center_translation{{
        body_translation.x, body_translation.y, body_translation.z}};

    CanonicalDestructionGeometry geometry{};
    for (std::size_t object_index = 7U; object_index <= 9U;
         ++object_index) {
        auto& output = geometry[object_index - 7U];
        output.object_index = static_cast<std::uint16_t>(object_index);
        const auto& input = executable_meshes[object_index - 5U];
        output.vertices.reserve(input.vertices.size());
        for (const auto& vertex : input.vertices) {
            output.vertices.push_back({{
                {static_cast<double>(vertex.x),
                 static_cast<double>(vertex.y),
                 static_cast<double>(vertex.z)}}});
        }
        output.faces.reserve(input.faces.size());
        for (const auto& face : input.faces) {
            DestructionRenderFace render_face;
            render_face.vertex_indices = {
                static_cast<std::size_t>(face.vertex_indices[0U]),
                static_cast<std::size_t>(face.vertex_indices[1U]),
                static_cast<std::size_t>(face.vertex_indices[2U]),
                static_cast<std::size_t>(face.vertex_indices[3U])};
            render_face.color = {face.red, face.green, face.blue};
            render_face.corner_count = face.corner_count;
            render_face.packed_corner_words = face.packed_corner_words;
            render_face.texture_selector = face.texture_selector;
            // FUN_00416b40 copies source +0x20 to the signed runtime texture
            // selector at face +0x2c. Backface flags live in the separate
            // object +0x4c array.
            output.faces.push_back(render_face);
        }
        // FUN_00424900 calls FUN_004179d0(object, 1.0f) after construction.
        recenter_destruction_mesh(output);
    }

    // FUN_00424900 creates object 10 procedurally with a 16-vertex, 18-face
    // low-poly sphere. FUN_00415ec0 generates the face topology and selectors:
    // sixteen flat zero-color shell faces (selector 0xff) and two textured
    // end caps (selector 0) using the separate 64x16 data texture.
    {
        auto& sphere = geometry[3U];
        sphere.object_index = 10U;
        sphere.vertices.reserve(destruction_sphere_vertices.size());
        for (const auto& vertex : destruction_sphere_vertices) {
            sphere.vertices.push_back({{
                {static_cast<double>(vertex[0U]),
                 static_cast<double>(vertex[1U]),
                 static_cast<double>(vertex[2U])}}});
        }
        sphere.faces.reserve(18U);
        const auto add_face = [&](std::array<std::size_t, 4U> indices,
                                  std::uint8_t corners,
                                  std::uint8_t texture_selector,
                                  std::array<std::uint32_t, 4U> packed_uv = {}) {
            DestructionRenderFace face;
            face.vertex_indices = indices;
            face.corner_count = corners;
            face.packed_corner_words = packed_uv;
            face.texture_selector = texture_selector;
            sphere.faces.push_back(face);
        };
        for (std::size_t side = 0U; side < 8U; ++side) {
            const auto next = (side + 1U) % 8U;
            add_face({2U * side, 2U * side + 1U, 2U * next + 1U,
                      2U * next},
                     4U, 0xffU);
        }
        for (std::size_t cap = 0U; cap < 4U; ++cap) {
            const auto first = 4U * cap;
            add_face({first, (first + 2U) % 16U, (first + 4U) % 16U, 0U},
                     3U, 0xffU);
        }
        for (std::size_t cap = 0U; cap < 4U; ++cap) {
            const auto first = 1U + 4U * cap;
            const auto second = (first + 4U) % 16U;
            const auto third = (first + 2U) % 16U;
            add_face({first, second, third, 0U}, 3U, 0xffU);
        }
        constexpr auto u_max = static_cast<std::uint16_t>(
            formats::asphalt_duell_destruction_sphere_texture_width << 8U);
        constexpr auto v_max = static_cast<std::uint16_t>(
            formats::asphalt_duell_destruction_sphere_texture_height << 6U);
        const auto packed_uv = [](std::uint16_t u, std::uint16_t v) {
            return static_cast<std::uint32_t>(u) |
                   (static_cast<std::uint32_t>(v) << 16U);
        };
        const std::array<std::uint32_t, 4U> cap_uv{{
            packed_uv(0U, 0U), packed_uv(u_max, 0U),
            packed_uv(u_max, v_max), packed_uv(0U, v_max)}};
        // FUN_00415ec0 writes the opposite V orientation for the second cap
        // (captured object-10 face 17 at scene ticks 146, 170, 200 and 236).
        const std::array<std::uint32_t, 4U> reverse_cap_uv{{
            packed_uv(0U, 0U), packed_uv(0U, v_max),
            packed_uv(u_max, v_max), packed_uv(u_max, 0U)}};
        add_face({0U, 4U, 8U, 12U}, 4U, 0U, cap_uv);
        add_face({1U, 13U, 9U, 5U}, 4U, 0U, reverse_cap_uv);
        recenter_destruction_mesh(sphere);
    }

    // FUN_00424a70 copies body component groups 1..3 into objects 11..13 for
    // the canonical DAT 261 A1 car. The matching scene dump has 4/2, 7/4 and
    // 4/2 vertex/face counts. Keep this mapping scoped to that loaded model.
    constexpr std::array<std::size_t, 3U> expected_vertices{{4U, 7U, 4U}};
    constexpr std::array<std::size_t, 3U> expected_faces{{2U, 4U, 2U}};
    for (std::size_t group = 1U; group <= 3U; ++group) {
        auto& output = geometry[10U + group - 7U];
        output.object_index = static_cast<std::uint16_t>(10U + group);
        std::vector<std::size_t> vertex_remap(
            vehicle.mesh.source_vertices.size(),
            std::numeric_limits<std::size_t>::max());
        for (const auto& input_face : vehicle.mesh.faces) {
            if (input_face.component_group_id != group) continue;
            if (input_face.corner_count < 3U || input_face.corner_count > 4U) {
                return std::nullopt;
            }
            DestructionRenderFace face;
            face.corner_count = input_face.corner_count;
            // The isolated scene-frame dumps show runtime object+0x4c flags
            // of 0xf0 for every face in objects 11..13 (all captured ticks
            // 137..369). FUN_00413e40 consults these flags for back-facing
            // faces; a flagged backface passes the visibility gate and takes
            // the flat-color branch, independently of the texture selector.
            face.backface_flags = 0xf0U;
            // FUN_00417ae0's DAT color bytes (128,0,128) are not the runtime
            // flat-color inputs for these fragment objects. Across 125 A1
            // scene dumps, +0x28..+0x2a resolve to RGB565 channel values
            // (25,51,6), whose captured flat words match FUN_00413e40.
            face.color = render::canonical_a1_component_flat_rgb888;
            face.packed_corner_words = input_face.packed_corner_words;
            face.texture_selector = input_face.texture_selector;
            for (std::size_t corner = 0U; corner < face.corner_count;
                 ++corner) {
                const auto source_index =
                    static_cast<std::size_t>(input_face.vertex_indices[corner]);
                if (source_index >= vehicle.mesh.source_vertices.size()) {
                    return std::nullopt;
                }
                auto& mapped = vertex_remap[source_index];
                if (mapped == std::numeric_limits<std::size_t>::max()) {
                    // FUN_00424a70 copies vertices after the mode-1 loader's
                    // FUN_004176d0 translation, then FUN_004179d0 recenters
                    // each fragment. Preserve that order: signed division of
                    // odd negative bounds makes group 3 differ by one unit if
                    // the shared translation is omitted before recentering.
                    const auto& source =
                        vehicle.mesh.source_vertices[source_index];
                    mapped = output.vertices.size();
                    output.vertices.push_back({{
                        {static_cast<double>(source.x),
                         static_cast<double>(source.y),
                         static_cast<double>(source.z)}}});
                }
                face.vertex_indices[corner] = mapped;
            }
            output.faces.push_back(face);
        }
        const auto group_index = group - 1U;
        if (output.vertices.size() != expected_vertices[group_index] ||
            output.faces.size() != expected_faces[group_index]) {
            return std::nullopt;
        }
        // FUN_00424a70 clones the loaded body group, then calls
        // FUN_004179d0(object, 1.0f), which recenters that group's vertices.
        recenter_destruction_mesh(output,
                                  component_pre_center_translation);
    }
    return geometry;
}

// FUN_004156c0 for the race's sample grid.
[[nodiscard]] bool apply_race_viewport(
    render::NativePickerProjection& projection, std::int32_t width,
    std::int32_t height, std::int32_t offset_x, std::int32_t offset_y) {
    return projection.vertical_samples == 2
        ? render::apply_native_picker_viewport_mode2(projection, width, height,
                                                     offset_x, offset_y)
        : render::apply_native_main_viewport_mode1(projection, width, height,
                                                   offset_x, offset_y);
}

[[nodiscard]] std::size_t draw_canonical_destruction_debris(
    std::vector<std::uint16_t>& pixels, std::size_t width, std::size_t height,
    const CanonicalDestructionGeometry& geometry,
    const render::DiagnosticMaterial& material,
    const render::DiagnosticMaterial& static_material,
    const render::DiagnosticMaterial& sphere_material,
    const render::NativeVisibilityGrid* visibility_grid,
    std::uint16_t object_mask,
    std::span<const render::DestructionParticle, 14U> particles,
    std::span<const float, 16U> main_matrix,
    std::span<const float, 16U> face_orientation_matrix,
    std::array<std::int32_t, 3U> light,
    std::span<const float, 16U> projection_matrix,
    std::array<float, 2U> course_offsets,
    std::array<std::int32_t, 2U> raster_camera,
    std::size_t sample_rows) {
    struct ScreenVertex {
        double x{};
        double y{};
        std::int32_t depth{};
    };
    struct PreparedFace {
        std::array<render::NativeProjectedVertex, 4U> vertices{};
        std::uint8_t corner_count{};
        std::size_t record_order{};
        std::size_t face_order{};
        double record_depth{};
        std::int32_t depth{};
        int light_level{};
        std::uint16_t flat_color{};
        std::uint16_t shadow_flat_color{};
        std::int16_t texture_layer{-1};
        std::int32_t visibility_index{-1};
        std::uint16_t visibility_mask{};
        std::uint8_t material_kind{};
    };
    struct PreparedVisibility {
        render::NativeVisibilityRuns runs;
        std::int32_t top{};
    };
    std::vector<PreparedFace> faces;
    faces.reserve(96U);
    std::vector<PreparedVisibility> visibility_sets;
    visibility_sets.reserve(particles.size());
    const auto pixel_format = render::observed_wine_rgb565_pixel_format();
    const auto make_scanline_palette = [&](const render::DiagnosticMaterial& source) {
        return source.raw_palette_words.empty()
                   ? std::vector<std::uint8_t>{}
                   : render::expand_native_intensity_ramp(
                         source.raw_palette_words, pixel_format);
    };
    const auto vehicle_scanline_palette = make_scanline_palette(material);
    const auto static_scanline_palette =
        make_scanline_palette(static_material);
    const auto sphere_scanline_palette =
        make_scanline_palette(sphere_material);

    for (std::size_t particle_order = 0U;
         particle_order < particles.size(); ++particle_order) {
        const auto& particle = particles[particle_order];
        if (!particle.active || particle.object_index < 7U ||
            particle.object_index > 13U ||
            (object_mask & (std::uint16_t{1U} << particle.object_index)) == 0U) {
            continue;
        }
        const auto& mesh = geometry[particle.object_index - 7U];
        if (mesh.vertices.empty() || mesh.faces.empty()) continue;
        const auto origin = render::project_original_race_world_point(
            {particle.x, particle.y, particle.z}, projection_matrix,
            course_offsets);
        if (!origin) continue;
        // FUN_00416e60 composes the record angles with this object's own
        // +0x184 base matrix. The dense original scene dumps show distinct
        // fixed bases for objects 7..9; objects 10..13 use the shared A1
        // reference matrix. The captured +0x1c4 orientation base is common to
        // all seven objects.
        const auto object_main_matrix =
            render::destruction_object_base_view_matrix(
                main_matrix, particle.object_index);
        auto matrix = render::destruction_mesh_instance_matrix(
            object_main_matrix, 1.0,
            render::destruction_record_angles(particle));
        std::array<std::int32_t, 12U> projection_8_8{};
        for (std::size_t row = 0U; row < 3U; ++row) {
            for (std::size_t column = 0U; column < 4U; ++column) {
                projection_8_8[row * 4U + column] =
                    render::native_projection_coefficient_to_8_8(
                        static_cast<float>(matrix[row * 4U + column]) *
                        (row == 1U ? static_cast<float>(sample_rows) : 1.0F));
            }
        }
        // FUN_00413700 passes the per-vertex-group flag to FUN_00413a60.
        // Destruction vertices use group 0, so FUN_00416470 copies this
        // composed +0x204 matrix directly; the row-0 scale branch is skipped.
        const auto orientation = render::destruction_mesh_instance_matrix(
            face_orientation_matrix, 1.0,
            render::destruction_record_angles(particle));
        std::array<std::int32_t, 12U> orientation_8_8{};
        for (std::size_t row = 0U; row < 3U; ++row) {
            for (std::size_t column = 0U; column < 4U; ++column) {
                orientation_8_8[row * 4U + column] =
                    render::native_projection_coefficient_to_8_8(
                        static_cast<float>(
                            orientation[row * 4U + column]));
            }
        }
        std::vector<ScreenVertex> projected(mesh.vertices.size());
        const double origin_x =
            static_cast<double>((*origin)[0U] - raster_camera[0U]);
        const double origin_y =
            static_cast<double>((*origin)[1U] - raster_camera[1U]);
        for (std::size_t vertex_index = 0U;
             vertex_index < mesh.vertices.size(); ++vertex_index) {
            const auto& vertex = mesh.vertices[vertex_index].position;
            const auto x = static_cast<std::int32_t>(vertex[0U]);
            const auto y = static_cast<std::int32_t>(vertex[1U]);
            const auto z = static_cast<std::int32_t>(vertex[2U]);
            const auto transform_row = [&](std::size_t row) {
                const auto base = row * 4U;
                std::uint32_t transformed =
                    static_cast<std::uint32_t>(projection_8_8[base]) *
                    static_cast<std::uint32_t>(x);
                transformed +=
                    static_cast<std::uint32_t>(projection_8_8[base + 1U]) *
                    static_cast<std::uint32_t>(y);
                transformed +=
                    static_cast<std::uint32_t>(projection_8_8[base + 2U]) *
                    static_cast<std::uint32_t>(z);
                transformed += static_cast<std::uint32_t>(
                    std::bit_cast<std::int32_t>(
                        static_cast<std::uint32_t>(
                            projection_8_8[base + 3U]) << 8U));
                return std::bit_cast<std::int32_t>(transformed);
            };
            auto& out = projected[vertex_index];
            // FUN_00413700 selects mode 1 for this race path. FUN_004156c0
            // bounds the horizontal supersample grid at 2x, and
            // FUN_004137a0/FUN_00414d00 resolve each horizontal pair to one
            // output pixel. The final screen-space X displacement is half
            // the projected 16.16 value; vertical displacement is unchanged.
            out.x = origin_x +
                    static_cast<double>(transform_row(0U)) / 131072.0;
            out.y = origin_y -
                    static_cast<double>(transform_row(1U)) /
                        (65536.0 * static_cast<double>(sample_rows));
            out.depth = transform_row(2U);
        }
        std::optional<render::NativeVisibilityRuns> particle_visibility;
        std::int32_t particle_visibility_top{};
        if (visibility_grid != nullptr) {
            double minimum_x = std::numeric_limits<double>::infinity();
            double minimum_y = std::numeric_limits<double>::infinity();
            double maximum_x = -std::numeric_limits<double>::infinity();
            double maximum_y = -std::numeric_limits<double>::infinity();
            for (const auto& vertex : projected) {
                minimum_x = std::min(minimum_x, vertex.x);
                minimum_y = std::min(minimum_y, vertex.y);
                maximum_x = std::max(maximum_x, vertex.x);
                maximum_y = std::max(maximum_y, vertex.y);
            }
            const auto bounded_coordinate = [](double value) {
                return static_cast<std::int32_t>(std::clamp(
                    value, static_cast<double>(std::numeric_limits<std::int16_t>::min()),
                    static_cast<double>(std::numeric_limits<std::int16_t>::max())));
            };
            const render::NativeVisibilityBounds bounds{
                bounded_coordinate(std::floor(minimum_x) - 1.0),
                bounded_coordinate(std::floor(minimum_y) - 1.0),
                bounded_coordinate(std::ceil(maximum_x) + 1.0),
                bounded_coordinate(std::ceil(maximum_y) + 1.0),
            };
            const auto visibility = render::build_native_visibility_runs(
                *visibility_grid, bounds, raster_camera[0U], raster_camera[1U]);
            if (const auto* runs =
                    std::get_if<render::NativeVisibilityRuns>(&visibility)) {
                particle_visibility = *runs;
                particle_visibility_top = bounds.top;
            } else {
                continue;
            }
        }
        std::int32_t visibility_index = -1;
        if (particle_visibility) {
            visibility_index = static_cast<std::int32_t>(
                visibility_sets.size());
            visibility_sets.push_back(
                {std::move(*particle_visibility), particle_visibility_top});
        }

        for (std::size_t face_order = 0U; face_order < mesh.faces.size();
             ++face_order) {
            const auto& face = mesh.faces[face_order];
            if (face.corner_count < 3U || face.corner_count > 4U) continue;
            bool valid = true;
            for (std::size_t corner = 0U; corner < face.corner_count;
                 ++corner) {
                if (face.vertex_indices[corner] >= projected.size()) {
                    valid = false;
                    break;
                }
            }
            if (!valid) continue;
            const auto& a = mesh.vertices[face.vertex_indices[0U]].position;
            const auto& b = mesh.vertices[face.vertex_indices[1U]].position;
            const auto& c = mesh.vertices[face.vertex_indices[2U]].position;
            const auto normal = render::destruction_mesh_face_normal(
                {static_cast<std::int32_t>(a[0U]),
                 static_cast<std::int32_t>(a[1U]),
                 static_cast<std::int32_t>(a[2U])},
                {static_cast<std::int32_t>(b[0U]),
                 static_cast<std::int32_t>(b[1U]),
                 static_cast<std::int32_t>(b[2U])},
                {static_cast<std::int32_t>(c[0U]),
                 static_cast<std::int32_t>(c[1U]),
                 static_cast<std::int32_t>(c[2U])});
            const std::int64_t facing =
                static_cast<std::int64_t>(normal[0U]) *
                    orientation_8_8[8U] +
                static_cast<std::int64_t>(normal[1U]) *
                    orientation_8_8[9U] +
                static_cast<std::int64_t>(normal[2U]) *
                    orientation_8_8[10U];
            const bool two_sided = render::destruction_face_two_sided(
                face.backface_flags);
            const bool flagged_backface =
                render::destruction_face_backface_exception(
                    facing, face.backface_flags);
            if (facing < 0 && !two_sided) continue;
            const auto level = render::native_face_light_level(
                normal, orientation_8_8, light,
                two_sided);
            const auto lit_rgb = render::expand_native_face_color(
                pixel_format, face.color, static_cast<std::uint32_t>(level));
            const auto lit_color = render::pack_native_rgb_to_16(
                pixel_format, lit_rgb);
            PreparedFace prepared;
            prepared.corner_count = face.corner_count;
            prepared.record_order = particle_order;
            prepared.face_order = face_order;
            // FUN_00423910 builds the queue key from the vertical camera row,
            // scales it, rounds with +0.5/FUN_00451f30, then negates it.
            // FUN_00424610 sorts queue keys ascending, so records draw in
            // descending projected vertical depth.
            prepared.record_depth =
                static_cast<double>(particle.x) * projection_matrix[4U] +
                static_cast<double>(particle.y) * projection_matrix[5U] +
                static_cast<double>(particle.z) * projection_matrix[6U] +
                projection_matrix[7U];
            prepared.light_level = static_cast<int>(level);
            prepared.flat_color = lit_color;
            prepared.shadow_flat_color = render::pack_native_rgb_to_16(
                pixel_format, render::expand_native_face_color(
                                  pixel_format, face.color, 5U));
            prepared.visibility_index = visibility_index;
            prepared.visibility_mask =
                render::destruction_visibility_mask(particle.layer);
            prepared.material_kind = particle.object_index <= 9U
                                         ? 1U
                                         : (particle.object_index == 10U ? 2U
                                                                         : 0U);
            if (render::destruction_face_uses_texture(
                    face.texture_selector, flagged_backface)) {
                prepared.texture_layer = face.texture_selector;
            }
            bool projectable = true;
            std::array<std::int32_t, 4U> vertex_depths{};
            for (std::size_t corner = 0U; corner < face.corner_count;
                 ++corner) {
                const auto& source = projected[face.vertex_indices[corner]];
                // The pinned mode-1 path stores projected geometry in the
                // horizontal 2x sample buffer before FUN_00414d00 resolves
                // each pair to the DirectDraw target.
                const double fixed_x = std::trunc(source.x * 2.0 * 65536.0);
                const double integer_y = std::trunc(
                    source.y * static_cast<double>(sample_rows));
                if (!std::isfinite(fixed_x) ||
                    fixed_x < std::numeric_limits<std::int32_t>::min() ||
                    fixed_x > std::numeric_limits<std::int32_t>::max() ||
                    integer_y < std::numeric_limits<std::int16_t>::min() ||
                    integer_y > std::numeric_limits<std::int16_t>::max()) {
                    projectable = false;
                    break;
                }
                const auto packed_uv = face.packed_corner_words[corner];
                prepared.vertices[corner] = {
                    static_cast<std::int32_t>(fixed_x),
                    static_cast<std::int16_t>(integer_y),
                    std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(
                        packed_uv & 0xffffU)),
                    std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(
                        packed_uv >> 16U)),
                };
                vertex_depths[corner] = source.depth;
            }
            if (!projectable) continue;
            prepared.depth = render::destruction_face_depth_average(
                vertex_depths, face.corner_count);
            faces.push_back(prepared);
        }
    }

    // FUN_00424610 orders type-0 records by their projected vertical key
    // before FUN_00423c50 draws them. FUN_00414140 separately orders each
    // object's faces by average camera depth. Preserve those two levels
    // instead of globally interleaving faces from different particle objects.
    std::stable_sort(faces.begin(), faces.end(),
                     [](const PreparedFace& lhs, const PreparedFace& rhs) {
                         if (lhs.record_depth != rhs.record_depth) {
                             return lhs.record_depth > rhs.record_depth;
                         }
                         if (lhs.record_order != rhs.record_order) {
                             return lhs.record_order < rhs.record_order;
                         }
                         if (lhs.depth != rhs.depth) {
                             return lhs.depth < rhs.depth;
                         }
                         // FUN_00414140's strict less-than merge chooses the
                         // right run on ties, reversing equal-depth face
                         // submission order.
                         return lhs.face_order > rhs.face_order;
                     });

    if (width == 0U || height == 0U ||
        width > std::numeric_limits<std::size_t>::max() / 2U ||
        width * 2U > std::numeric_limits<std::size_t>::max() / height) {
        return 0U;
    }
    const auto render_width = width * 2U;
    const auto render_height = height * sample_rows;
    const auto sample_count = render_width * render_height;
    std::vector<std::uint16_t> sample_pixels(sample_count, 0U);
    std::vector<std::uint8_t> sample_covered(sample_count, 0U);
    std::vector<std::uint32_t> packed_pairs(width * height, 0U);
    std::size_t drawn = 0U;
    auto active_record = std::numeric_limits<std::size_t>::max();
    const auto resolve_record = [&] {
        if (active_record == std::numeric_limits<std::size_t>::max()) return;
        if (sample_rows == 2U) {
            for (std::size_t i = 0U; i < sample_count; ++i) {
                if (sample_covered[i] == 0U) sample_pixels[i] = 0U;
                if (sample_pixels[i] != 0U) ++drawn;
            }
            if (!render::resolve_native_2x_rgb16(
                    sample_pixels, render_width, render_height, pixels, width,
                    0U, 0U, pixel_format)) {
                throw std::runtime_error(
                    "canonical destruction 2x2 resolve rejected its buffers");
            }
            std::fill(sample_covered.begin(), sample_covered.end(), 0U);
            active_record = std::numeric_limits<std::size_t>::max();
            return;
        }
        for (std::size_t y = 0U; y < height; ++y) {
            for (std::size_t x = 0U; x < width; ++x) {
                const auto first_index = y * render_width + x * 2U;
                const auto second_index = first_index + 1U;
                const auto first = sample_covered[first_index] != 0U
                    ? sample_pixels[first_index] : std::uint16_t{0U};
                const auto second = sample_covered[second_index] != 0U
                    ? sample_pixels[second_index] : std::uint16_t{0U};
                packed_pairs[y * width + x] =
                    static_cast<std::uint32_t>(first) |
                    (static_cast<std::uint32_t>(second) << 16U);
                if (first != 0U || second != 0U) ++drawn;
            }
        }
        if (!render::resolve_native_2x1_rgb16(
                packed_pairs, width, height, pixels, width, 0U, 0U,
                pixel_format)) {
            throw std::runtime_error(
                "canonical destruction mode-1 sample resolve rejected its buffers");
        }
        std::fill(sample_covered.begin(), sample_covered.end(), 0U);
        active_record = std::numeric_limits<std::size_t>::max();
    };
    for (const auto& face : faces) {
        if (active_record != face.record_order) {
            resolve_record();
            active_record = face.record_order;
        }
        const auto raster = render::rasterize_native_projected_polygon(
            std::span<const render::NativeProjectedVertex>(
                face.vertices.data(), face.corner_count),
            static_cast<std::int32_t>(render_width),
            static_cast<std::int32_t>(render_height));
        const auto* spans =
            std::get_if<std::vector<render::NativeScanlineSpan>>(&raster);
        if (spans == nullptr) continue;
        const render::DiagnosticMaterial* face_material = &material;
        const std::vector<std::uint8_t>* scanline_palette =
            &vehicle_scanline_palette;
        if (face.material_kind == 1U) {
            face_material = &static_material;
            scanline_palette = &static_scanline_palette;
        } else if (face.material_kind == 2U) {
            face_material = &sphere_material;
            scanline_palette = &sphere_scanline_palette;
        }
        const std::size_t palette_width =
            face_material->raw_palette_words.size();
        const render::DiagnosticTexture* texture = nullptr;
        if (face.texture_layer >= 0) {
            const auto texture_index =
                static_cast<std::size_t>(face.texture_layer);
            if (texture_index >= face_material->textures.size()) continue;
            texture = &face_material->textures[texture_index];
        }
        for (const auto& span : *spans) {
            if (span.y < 0 ||
                span.y >= static_cast<std::int32_t>(render_height)) {
                continue;
            }
            auto packed_uv = span.packed_uv;
            for (std::int32_t x = span.left_x; x < span.right_x; ++x) {
                if (x >= 0 && x < static_cast<std::int32_t>(render_width)) {
                    std::uint16_t run_code = 0U;
                    if (face.visibility_index >= 0) {
                        const auto& visibility = visibility_sets[
                            static_cast<std::size_t>(face.visibility_index)];
                        const auto code =
                            render::native_visibility_mode1_code(
                                visibility.runs, visibility.top, x,
                                span.y / static_cast<std::int32_t>(sample_rows));
                        if (!code ||
                            (*code & face.visibility_mask) != 0U) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        // The run's low bit selects shadow shading separately
                        // from the face visibility mask.
                        run_code = *code;
                    }
                    const bool shadowed =
                        render::destruction_visibility_run_shadowed(
                            run_code);
                    auto color = shadowed ? face.shadow_flat_color
                                          : face.flat_color;
                    if (texture != nullptr) {
                        if (texture->sample_bytes.empty() ||
                            face_material->raw_palette_words.empty() ||
                            palette_width == 0U) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        const auto sample_index =
                            render::native_scanline_sample_index(
                                packed_uv, texture->opaque_word,
                                texture->sample_bytes.size());
                        if (!sample_index) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        const auto palette_index =
                            static_cast<std::size_t>(texture->palette_base) +
                            texture->sample_bytes[*sample_index];
                        const auto level = static_cast<std::size_t>(
                            render::destruction_texture_face_level(
                                static_cast<std::uint8_t>(std::clamp(
                                    face.light_level, 0, 31)),
                                run_code));
                        const auto palette_offset =
                            (level * palette_width + palette_index) * 3U;
                        if (palette_index >=
                                face_material->raw_palette_words.size() ||
                            palette_offset + 2U >= scanline_palette->size()) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        const std::array<std::uint8_t, 3U> rgb{
                            (*scanline_palette)[palette_offset],
                            (*scanline_palette)[palette_offset + 1U],
                            (*scanline_palette)[palette_offset + 2U]};
                        color = render::pack_native_rgb_to_16(
                            pixel_format, rgb);
                    }
                    const auto sample_index =
                        static_cast<std::size_t>(span.y) * render_width +
                        static_cast<std::size_t>(x);
                    sample_pixels[sample_index] = color;
                    sample_covered[sample_index] = 1U;
                }
                packed_uv += span.packed_uv_step;
            }
        }
    }
    resolve_record();
    return drawn;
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
    const bool canonical_a1_vehicle = model == canonical_vehicle_model;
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
    auto race_mesh = *mesh;
    if (!render::apply_original_vehicle_race_face_colors(race_mesh, *payload, model))
        throw std::runtime_error("vehicle race face-color substitution failed");
    return {model, variant, *resource_id, std::move(encoded), *payload, std::move(race_mesh),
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

// Process-lifetime Fun gameplay RNG. The frontend starts each race through a
// new run() call, so the state must live outside a single call.
simulation::FunGameplayRng& process_fun_gameplay_rng() {
    static simulation::FunGameplayRng rng;
    return rng;
}

simulation::FunCosmeticRng& process_fun_cosmetic_rng() {
    static simulation::FunCosmeticRng rng;
    return rng;
}

int run(const Options& options, app::FrontendRaceRecord* frontend_record,
        SDL_Window* frontend_window) {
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
    std::optional<formats::SystemFont> frontend_pause_font;
    std::optional<FrontendWidgetPixels> frontend_widgets;
    // Course record; a frontend session owns it across races.
    // Sample rows of the car anti-aliasing: "Excellent" resolves 2x2.
    const std::int32_t sample_rows = options.car_graphics == 2U ? 2 : 1;
    std::optional<std::int32_t> record_ticks = options.best_record_ticks;
    int record_centis = options.best_time_centis;
    if (frontend_record != nullptr && frontend_record->best_ticks) {
        record_ticks = frontend_record->best_ticks;
        record_centis = static_cast<int>(
            static_cast<std::int64_t>(*record_ticks) * 100 / 120);
    }
    const bool versus_session = frontend_record && frontend_record->versus.has_value();
    if (options.frontend_session) {
        if (!options.drive_mode || (!options.time_trial && !options.sandbox_course && !versus_session) ||
            original_drive_playback || options.legacy_drive_mode) {
            throw std::invalid_argument(
                "--frontend-session requires an interactive race");
        }
        std::ifstream font_file(options.system_font8_path,
                                std::ios::binary | std::ios::ate);
        if (!font_file) {
            throw std::runtime_error("could not open frontend font: " +
                                     options.system_font8_path.string());
        }
        const auto font_size = font_file.tellg();
        if (font_size < 0 || font_size > 64 * 1024) {
            throw std::runtime_error("frontend font exceeds the bounded read size");
        }
        std::vector<std::byte> font_bytes(static_cast<std::size_t>(font_size));
        font_file.seekg(0);
        font_file.read(reinterpret_cast<char*>(font_bytes.data()),
                       static_cast<std::streamsize>(font_bytes.size()));
        if (!font_file) throw std::runtime_error("could not read frontend font");
        frontend_pause_font = formats::decode_system_font(font_bytes);
        if (!frontend_pause_font) {
            throw std::runtime_error("frontend font failed native format validation");
        }
        frontend_widgets = load_frontend_widgets(dat_file, index);
    }
    const auto wheel_texture = load_wheel_texture(options);
    const auto smoke_noise_table = load_smoke_noise_table(options);
    const auto weapon_lookup_result = render::load_pinned_weapon_visual_lookup(options.executable_path);
    const auto* weapon_lookup = std::get_if<render::OriginalWeaponVisualLookup>(&weapon_lookup_result);
    const auto weapon_palettes = render::make_original_weapon_visual_palettes_rgb565();
    const auto destruction_assets = load_destruction_assets(options);
    std::vector<std::byte> fire_sprite_bank_data;
    std::optional<formats::Bm15SpriteBank> fire_sprite_bank;
    std::optional<formats::Bm15SpriteBank> spark_sprite_bank;
    std::optional<formats::Bm15SpriteBank> low_health_sprite_bank;
    std::optional<formats::Bm15SpriteBank> nitro_flame_sprite_bank;
    std::optional<formats::Bm15SpriteBank> laser_impact_sprite_bank;
    std::optional<formats::Bm15SpriteBank> emp_hit_sprite_bank;
    std::optional<formats::Bm15SpriteBank> emp_active_sprite_bank;
    // Accepted-hit, terrain, mine-contact and cluster-expiry impact banks of FUN_00412650, FUN_004128f0 and FUN_0040fcd0 (slots 11, 12, 13, 19 and 20; see fun_projectile_impact_effects.hpp).
    std::optional<formats::Bm15SpriteBank> impact_slot11_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot12_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot13_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot19_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot20_sprite_bank;
    std::optional<formats::Bm15SpriteBank> flag_sprite_bank;
    std::optional<formats::Bm15SpriteBank> refill_sprite_bank;
    std::optional<formats::Bm15SpriteBank> armor_sprite_bank;
    std::optional<formats::Bm15SpriteBank> attack_bonus_pickup_sprite_bank;
    std::optional<formats::Bm15SpriteBank> plasma_sprite_bank;
    std::optional<formats::Bm15SpriteBank> quantum_sprite_bank;
    std::optional<formats::Bm15SpriteBank> fragment_sprite_bank;
    struct ProjectileMesh {
        std::vector<std::array<std::int32_t, 3U>> vertices;
        std::vector<render::OriginalWeaponMeshFace> faces;
    };
    std::optional<ProjectileMesh> swarmer_mesh;
    std::optional<ProjectileMesh> missile_mesh;
    std::optional<ProjectileMesh> homing_mesh;
    std::optional<ProjectileMesh> emp_missile_mesh;
    std::array<std::optional<formats::Bm15SpriteBank>, 5U> rear_object_sprite_banks;
    std::optional<formats::HudSprite> fun_ammo_banner;
    std::optional<formats::HudSprite> fun_armor_banner;
    std::optional<formats::HudSprite> fun_attack_bonus_banner;
    std::optional<formats::HudSprite> fun_combo_x_sprite;
    std::optional<formats::Bm15SpriteBank> lamp_sprite_bank;
    try {
        fire_sprite_bank_data = read_resource(
            dat_file, index, 357U, 8U * 1024U * 1024U, "BM15 fire sprite");
        fire_sprite_bank =
            formats::find_bm15_fire_bank(fire_sprite_bank_data);
        spark_sprite_bank = formats::find_bm15_spark_bank(fire_sprite_bank_data);
        for (const auto [offset, frames, bank] : {
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(459151U, 9U, &emp_hit_sprite_bank),
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(501246U, 30U, &emp_active_sprite_bank),
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(130138U, 10U, &impact_slot11_sprite_bank),
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(142829U, 23U, &impact_slot12_sprite_bank),
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(178661U, 19U, &impact_slot13_sprite_bank),
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(565031U, 9U, &impact_slot19_sprite_bank),
                 std::tuple<std::size_t, std::size_t, std::optional<formats::Bm15SpriteBank>*>(575374U, 29U, &impact_slot20_sprite_bank)}) {
            if (fire_sprite_bank_data.size() <= offset) continue;
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(offset));
            if (const auto* candidate = std::get_if<formats::Bm15SpriteBank>(&parsed);
                candidate && candidate->frames.size() == frames) *bank = *candidate;
        }
        // Effect entries 3, 1, 0 and 2 supply Swarmer, Missile, Homing and EMP models.
        // Source data stays local to the user's canonical resource.
        for (const auto [offset, expected_mode, target] : {
                 std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh>*>(6946U, 1U, &swarmer_mesh),
                 std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh>*>(1978U, 0U, &missile_mesh),
                 std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh>*>(8U, 0U, &homing_mesh),
                 std::tuple<std::size_t, std::uint32_t, std::optional<ProjectileMesh>*>(3948U, 1U, &emp_missile_mesh)}) {
            if (fire_sprite_bank_data.size() > offset) {
            const auto decoded = formats::decode_asphalt_duell_mesh_payload(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(offset));
            if (const auto* mesh = std::get_if<formats::AsphaltDuellMeshPayloadView>(&decoded);
                mesh && mesh->mode == expected_mode && mesh->vertex_count == 33U && mesh->face_count == 46U) {
                ProjectileMesh candidate;
                bool valid = true;
                for (std::size_t v = 0; v < mesh->vertex_count; ++v) {
                    const auto source = mesh->vertex(v);
                    if (!source) { valid = false; break; }
                    candidate.vertices.push_back({source->x, source->y, source->z});
                }
                for (std::size_t f = 0; valid && f < mesh->face_count; ++f) {
                    const auto source = mesh->face(f);
                    if (!source || source->corner_count < 3U || source->corner_count > 4U ||
                        source->texture_selector < 0x80U) { valid = false; break; }
                    render::OriginalWeaponMeshFace face;
                    face.corner_count = source->corner_count;
                    face.color = source->color_components;
                    for (std::size_t j = 0; j < face.corner_count; ++j) {
                        if (source->vertex_indices[j] < 0 ||
                            static_cast<std::size_t>(source->vertex_indices[j]) >= candidate.vertices.size()) {
                            valid = false; break;
                        }
                        face.vertices[j] = static_cast<std::uint16_t>(source->vertex_indices[j]);
                    }
                    candidate.faces.push_back(face);
                }
                if (valid) *target = std::move(candidate);
            }
        }
        }
        // Original car-local 13-frame plume, identified by the r118 draw trace.
        constexpr std::size_t low_health_bank_offset = 113592U;
        if (fire_sprite_bank_data.size() > low_health_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(low_health_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 13U && bank->frames.size() == 13U &&
                bank->frames[0].width == 22U && bank->frames[0].height == 16U &&
                bank->frames[0].x_offset == -9 && bank->frames[0].y_offset == -8 &&
                bank->frames[10].width == 40U && bank->frames[10].height == 29U)
                low_health_sprite_bank = *bank;
        }
        // DAT 357 BM15 Nitro flame bank: 23 frames, frame 0 76x55 at (-38,-17). Observed
        // in the Nitro capture (analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md).
        constexpr std::size_t nitro_flame_bank_offset = 142829U;
        if (fire_sprite_bank_data.size() > nitro_flame_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(nitro_flame_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 23U && bank->frames.size() == 23U &&
                bank->frames[0].width == 76U && bank->frames[0].height == 55U &&
                bank->frames[0].x_offset == -38 && bank->frames[0].y_offset == -17)
                nitro_flame_sprite_bank = *bank;
        }
        // Original attached Laser vehicle-hit bank, observed in r129.
        constexpr std::size_t laser_impact_bank_offset = 474534U;
        if (fire_sprite_bank_data.size() > laser_impact_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(laser_impact_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 9U && bank->frames.size() == 9U &&
                bank->frames[0].width == 24U && bank->frames[0].height == 17U)
                laser_impact_sprite_bank = *bank;
        }
        // DAT 357 effect 21 is the single-frame subtype-1 Plasma sprite.
        constexpr std::size_t plasma_bank_offset = 52048U;
        if (fire_sprite_bank_data.size() > plasma_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(plasma_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames.size() == 1U &&
                bank->frames[0].width == 50U && bank->frames[0].height == 33U &&
                bank->frames[0].x_offset == -25 && bank->frames[0].y_offset == -9)
                plasma_sprite_bank = *bank;
        }
        // DAT 357 effect 23 is the six-frame Quantumtorpedo sprite.
        constexpr std::size_t quantum_bank_offset = 55695U;
        if (fire_sprite_bank_data.size() > quantum_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(quantum_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 6U && bank->frames.size() == 6U &&
                bank->frames[0].width == 44U && bank->frames[0].height == 44U &&
                bank->frames[0].x_offset == -22 && bank->frames[0].y_offset == -22)
                quantum_sprite_bank = *bank;
        }
        // DAT 357 effect 22 is the single-frame cluster-fragment sprite: weapon 9's
        // descriptor selects scene slot 2 (subtype 1, one frame, divisor 4), and the
        // scene lookup maps effect 22 to slot 2 (type 1) in captured dumps.
        constexpr std::size_t fragment_bank_offset = 55067U;
        if (fire_sprite_bank_data.size() > fragment_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(fragment_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames.size() == 1U &&
                bank->frames[0].width == 8U && bank->frames[0].height == 7U &&
                bank->frames[0].x_offset == -4 && bank->frames[0].y_offset == 0)
                fragment_sprite_bank = *bank;
        }
        // DAT 357 effect entry 111 points to this 23-frame BM15 bank.
        constexpr std::size_t flag_bank_offset = 142829U;
        if (fire_sprite_bank_data.size() > flag_bank_offset) {
            const auto parsed_flag = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(flag_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed_flag);
                bank && bank->frame_count == 23U)
                flag_sprite_bank = *bank;
        }
        // DAT 357 effect entry 121 is the definition-9 repair pickup.
        constexpr std::size_t armor_bank_offset = 703254U;
        if (fire_sprite_bank_data.size() > armor_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(armor_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames[0].width == 28U &&
                bank->frames[0].height == 15U && bank->frames[0].x_offset == -14 &&
                bank->frames[0].y_offset == -10) armor_sprite_bank = *bank;
        }
        // FUN_0040f060 maps definition 5's kind-20 row to DAT 357 effect 60.
        // Its 30-frame BM15 bank is the rotating gold dollar pickup.
        constexpr std::size_t attack_bonus_pickup_bank_offset = 103390U;
        if (fire_sprite_bank_data.size() > attack_bonus_pickup_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(
                    attack_bonus_pickup_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 30U && bank->frames.size() == 30U &&
                bank->frames[0].width == 14U && bank->frames[0].height == 18U &&
                bank->frames[0].x_offset == -7 && bank->frames[0].y_offset == -17)
                attack_bonus_pickup_sprite_bank = *bank;
        }
        constexpr std::size_t refill_bank_offset = 704428U;
        if (fire_sprite_bank_data.size() > refill_bank_offset) {
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(refill_bank_offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == 1U && bank->frames[0].width == 28U &&
                bank->frames[0].height == 15U && bank->frames[0].x_offset == -14 &&
                bank->frames[0].y_offset == -10) refill_sprite_bank = *bank;
        }
        // FUN_0040f060 (0x40f44f..0x40f496) rear-object DAT 357 effect banks:
        // 0=mine (40), 1=oil (50), 2=glue (51), 3=emp (41), 4=cluster (42).
        struct RearBankSpec {
            std::size_t offset;
            std::uint16_t frames;
            std::uint16_t width;
            std::uint16_t height;
            std::int16_t x_offset;
            std::int16_t y_offset;
        };
        constexpr std::array<RearBankSpec, 5U> kRearBankSpecs{{
            {73313U, 10U, 24U, 12U, -11, -7},
            {85703U, 10U, 40U, 15U, -15, -6},
            {94356U, 10U, 40U, 15U, -16, -6},
            {79005U, 10U, 24U, 12U, -11, -7},
            {84697U, 1U, 22U, 14U, -11, -2},
        }};
        for (std::size_t i = 0U; i < kRearBankSpecs.size(); ++i) {
            const auto& spec = kRearBankSpecs[i];
            if (fire_sprite_bank_data.size() <= spec.offset) continue;
            const auto parsed = formats::parse_bm15_sprite_bank(
                std::span<const std::byte>{fire_sprite_bank_data}.subspan(spec.offset));
            if (const auto* bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
                bank && bank->frame_count == spec.frames && !bank->frames.empty() &&
                bank->frames[0].width == spec.width &&
                bank->frames[0].height == spec.height &&
                bank->frames[0].x_offset == spec.x_offset &&
                bank->frames[0].y_offset == spec.y_offset) {
                rear_object_sprite_banks[i] = *bank;
            }
        }
        lamp_sprite_bank = formats::find_bm15_lamp_bank(fire_sprite_bank_data);
        if (!fire_sprite_bank) {
            std::cerr << "fire_sprite_bank=unavailable bank_not_found\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "fire_sprite_bank=unavailable " << error.what() << '\n';
    }
    try {
        fun_ammo_banner = formats::decode_hud_sprite(
            read_resource(dat_file, index, 234U, 4096U, "Ammo up banner"));
        fun_armor_banner = formats::decode_hud_sprite(
            read_resource(dat_file, index, 239U, 4096U, "Armor up banner"));
        fun_attack_bonus_banner = formats::decode_hud_sprite(
            read_resource(dat_file, index, 236U, 4096U, "Attack bonus banner"));
        fun_combo_x_sprite = formats::decode_hud_sprite(
            read_resource(dat_file, index, 224U, 4096U, "Fun combo x glyph"));
    } catch (const std::exception& error) {
        std::cerr << "fun_ammo_banner=unavailable " << error.what() << '\n';
    }
    auto course = load_course(dat_file, index, options.initial_course);
    auto vehicle = load_vehicle(dat_file, index, options.initial_model,
                                options.initial_variant, wheel_texture);
    // The captured two-driver model-4 encounter uses variant 4 for P1.
    // Keep this selection inside the explicit prepared QA fixture.
    std::optional<LoadedVehicle> qa_emp_target_vehicle;
    if (std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr && vehicle.model == 4U)
        qa_emp_target_vehicle = load_vehicle(dat_file, index, 4U, 4, wheel_texture);
    // The machine-gun, Laser and standard Missile Originals' stationary P1 is drawn red
    // with the owner's model (variant 4): mcr13-v4-mg-line-c (pass V5),
    // mcr13-r83-original-target and mcr13-v-missile-dump-a. Only with the QA participant.
    else if (std::getenv("MCR_QA_FUN_CONTROLLED_PARTICIPANT") != nullptr &&
             (std::getenv("MCR_QA_FUN_MG_POSE") != nullptr ||
              std::getenv("MCR_QA_FUN_TARGET_DISTANCE") != nullptr ||
              (std::getenv("MCR_QA_FUN_MISSILE_MATCH") != nullptr &&
               std::getenv("MCR_QA_FUN_EMP_IMPACT") != nullptr)))
        qa_emp_target_vehicle = load_vehicle(dat_file, index, vehicle.model, 4, wheel_texture);
    std::optional<CanonicalDestructionGeometry> destruction_geometry;
    if (destruction_assets && vehicle.model == canonical_vehicle_model) {
        destruction_geometry = build_canonical_destruction_geometry(
            destruction_assets->meshes, vehicle);
        if (!destruction_geometry) {
            throw std::runtime_error(
                "canonical A1 destruction component groups differ from the "
                "captured object-11..13 vertex/face counts");
        }
        std::cout << "destruction_geometry=canonical-a1 "
                     "static_objects=7,8,9 generated_object=10 "
                     "vehicle_groups=1,2,3";
        for (std::size_t group = 1U; group <= 3U; ++group) {
            const auto& mesh = (*destruction_geometry)[10U + group - 7U];
            std::size_t textured_faces = 0U;
            for (const auto& face : mesh.faces) {
                textured_faces += face.texture_selector < 0x80U ? 1U : 0U;
            }
            std::cout << " object=" << mesh.object_index
                      << " faces=" << mesh.faces.size()
                      << " textured=" << textured_faces;
        }
        std::cout << '\n';
    }
    auto scene = render::SceneState::canonical_a1();
    // Candidate tracks are intentionally confined to the explicit diagnostic
    // path; do not relax the Liga stage selector or assign them Liga labels.
    const bool course_selected = options.sandbox_course
        ? (scene.course_resource_id = options.initial_course, true)
        : scene.select_course(options.initial_course);
    if (!course_selected ||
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
    renderer_config.window = frontend_window;
    render::NativeRenderer renderer(renderer_config);
    // Declare clips before the device so its callback is stopped before clip
    // storage is released. Only the statically mapped effects are preloaded.
    // MCR-13 fire keys (379, 383, 395, 401, 405), vehicle-impact keys (381, 396, 399, 403, 406).
    // The first 34 indices are fixed (the loop clips below index into them). Every other
    // key the MCR-13 combat routing can play is appended once, so the preload follows the table.
    std::vector<std::size_t> sound_ids{360U, 361U, 364U, 366U, 368U, 365U, 370U, 411U, 413U, 363U, 422U, 419U, 420U, 423U, 424U, 416U, 408U, 409U, 410U, 412U, 380U, 415U, 414U, 398U,
                                       379U, 383U, 395U, 401U, 405U, 381U, 396U, 399U, 403U, 406U};
    for (const auto key : audio::combat_playable_keys()) {
        if (std::find(sound_ids.begin(), sound_ids.end(), static_cast<std::size_t>(key)) == sound_ids.end())
            sound_ids.push_back(key);
    }
    std::vector<std::optional<audio::AudioClip>> sound_clips(sound_ids.size());
    std::unique_ptr<platform::SdlAudioBackend> sound_backend;
    const char* audio_env = std::getenv("MCR_AUDIO");
    const bool audio_enabled = options.drive_mode && !options.no_audio &&
        !(audio_env && std::string_view(audio_env) == "0");
    if (audio_enabled) {
        for (std::size_t i = 0; i < sound_ids.size(); ++i) {
            try {
                const auto bytes = read_resource(dat_file, index, sound_ids[i],
                                                 8U * 1024U * 1024U, "race audio");
                sound_clips[i] = audio::decode_original_pcm_u8(bytes);
            } catch (const std::exception& error) {
                std::cerr << "audio resource " << sound_ids[i] << ": " << error.what() << '\n';
            }
        }
        sound_backend = std::make_unique<platform::SdlAudioBackend>();
        if (!sound_backend->available())
            std::cerr << "audio unavailable: " << SDL_GetError() << '\n';
    }
    std::ofstream sound_log;
    if (const char* log_path = std::getenv("MCR_AUDIO_EVENT_LOG"); log_path && *log_path) {
        sound_log.open(log_path);
        if (!sound_log) std::cerr << "could not open audio event log\n";
        else sound_log << "tick,id,resource\n";
    }
    // Positional one-shots keep their source and fade with the car's distance.
    struct PositionalVoice {
        float x{}, y{};
        unsigned level{};
        bool active{};
    };
    std::array<PositionalVoice, audio::AudioMixer::voice_count> placed{};
    std::array<float, 2U> listener{};
    // Live sound records (FUN_00443e10 queue, 100 records). A one-shot is released when its
    // clip has played out; the release tick is an inference (see SoundRecordQueue).
    audio::SoundRecordQueue records;
    const auto clip_ticks = [](const audio::AudioClip& clip) -> std::uint64_t {
        const std::uint64_t frames = clip.channels ? clip.samples.size() / clip.channels : 0U;
        return clip.sample_rate ? (frames * 120U + clip.sample_rate - 1U) / clip.sample_rate : 0U;
    };
    // `level` overrides the queued volume byte (the barrier, spark and tracked segment sounds).
    const auto play_sound = [&](audio::SoundId id, std::uint64_t tick,
                                std::optional<unsigned> level = std::nullopt,
                                std::optional<std::array<float, 2U>> source = std::nullopt) {
        const auto key = static_cast<std::size_t>(id);
        if (sound_log) sound_log << tick << ',' << key << ',' << key << std::endl;
        const auto found = std::find(sound_ids.begin(), sound_ids.end(), key);
        if (sound_backend && found != sound_ids.end()) {
            const auto i = static_cast<std::size_t>(found - sound_ids.begin());
            if (sound_clips[i]) {
                // FUN_00443e10: a full queue returns -1 and the request is dropped.
                const auto handle = records.enqueue(tick + clip_ticks(*sound_clips[i]));
                if (handle < 0) return;
                // FUN_00443fc0: the request's volume byte is stored on its record.
                records.set_volume(handle, level.value_or(audio::original_queued_level(options.master_volume)));
                const auto volume = records.volume(handle).value_or(0U);
                // Countdown, green, finish and flag requests carry no coordinates (audio::race_one_shot_voice).
                const auto voice = audio::race_one_shot_voice(id, volume, options.master_volume);
                const bool positional = voice.positional;
                const int slot = sound_backend->play(*sound_clips[i], voice.parameters);
                if (slot >= 0) {
                    placed[static_cast<std::size_t>(slot)] = {
                        source ? (*source)[0] : listener[0], source ? (*source)[1] : listener[1],
                        volume, positional};
                } else {
                    // No mixer voice: nothing plays, so the record is not kept.
                    records.release(handle);
                }
            }
        }
    };
    // Cue events resolve through the MCR-13 table; unwired cues are silent.
    // Terrain impacts resolve through their expiry reason (simulation::sound_for_cue_event).
    // The SetVolume byte of a spark or tracked-segment event is the record's volume.
    const auto play_cues = [&](std::span<const simulation::CombatCueEvent> events) {
        simulation::route_cue_events_with_volume(events, [&](audio::SoundId id, std::uint64_t tick,
                                                             std::optional<std::array<float, 2U>> source,
                                                             std::optional<std::uint8_t> volume) {
            play_sound(id, tick, volume ? std::optional<unsigned>(*volume) : std::nullopt, source);
        });
    };
    // Persistent hazard loop 417 (FUN_0040c280): its own slot, started and stopped by the presenter.
    simulation::HazardLoopPresenter hazard_loop;
    int hazard_slot = -1;
    const auto hazard_clip = static_cast<std::size_t>(
        std::find(sound_ids.begin(), sound_ids.end(), std::size_t{417}) - sound_ids.begin());
    // Key 362 (FUN_0040c9f0) needs the time-trial lap state; set by on_session, read by on_step.
    std::int32_t tt_segment_index = 0;
    std::int32_t tt_lap_count = 0;
    audio::RaceAudioControls loop_controls;
    std::array<int, 4U> loop_slots{-1, -1, -1, -1}; // engine, skid, nitro, emp
    std::ofstream loop_log;
    if (const char* path = std::getenv("MCR_AUDIO_LOOP_LOG"); path && *path) {
        loop_log.open(path);
        if (loop_log) loop_log << "tick,engine_active,engine_hz,engine_volume,skid_active,skid_volume,slip,grounded\n";
        else std::cerr << "could not open audio loop log\n";
    }
    const auto update_audio_loops = [&](const simulation::OriginalVehicleState& state,
                                        float nominal_speed) {
        const auto attrs = simulation::original_vehicle_attributes(vehicle.model);
        const int base = attrs ? static_cast<int>(attrs->engine_pitch_parameter * 441.0F) : 30870;
        const auto output = loop_controls.step({state.vel_x, state.vel_y,
            state.ctrl_throttle_target, nominal_speed, state.slip_ratio,
            base, state.car_active,
            state.contact_state != simulation::GroundContactState::airborne,
            state.booster_timer > 0, state.emp.mask != 0U});
        if (loop_log) loop_log << (state.tick ? state.tick - 1U : 0U) << ','
            << output.engine_active << ',' << output.engine_frequency << ','
            << static_cast<unsigned>(output.engine_volume) << ',' << output.skid_active << ','
            << static_cast<unsigned>(output.skid_volume) << ',' << state.slip_ratio << ','
            << (state.contact_state != simulation::GroundContactState::airborne) << '\n';
        if (!sound_backend || !sound_backend->available()) return;
        const std::array<bool, 4U> active{
            output.engine_active, output.skid_active, output.nitro_active, output.emp_active};
        const std::array<float, 4U> gain{
            audio::original_race_voice_gain(output.engine_volume,
                                            options.master_volume, true),
            audio::original_race_voice_gain(output.skid_volume,
                                            options.master_volume, true),
            audio::original_race_voice_gain(255U, options.master_volume, true),
            audio::original_race_voice_gain(255U, options.master_volume, true)};
        const std::array<float, 4U> pitch{output.engine_frequency / 22050.0F, 1.0F, 1.0F, 1.0F};
        const std::array<std::size_t, 4U> clip_indices{5U, 4U, 20U, 21U};
        for (std::size_t i = 0; i < loop_slots.size(); ++i) {
            if (!active[i]) {
                if (loop_slots[i] >= 0) sound_backend->stop(loop_slots[i]);
                loop_slots[i] = -1;
                continue;
            }
            audio::AudioMixer::Parameters p;
            p.gain = gain[i]; p.pitch = pitch[i]; p.priority = 1; p.loop = true;
            if (loop_slots[i] >= 0 && !sound_backend->update(loop_slots[i], p)) loop_slots[i] = -1;
            if (loop_slots[i] < 0 && sound_clips[clip_indices[i]]) {
                loop_slots[i] = sound_backend->play(*sound_clips[clip_indices[i]], p);
                if (loop_slots[i] >= 0)
                    placed[static_cast<std::size_t>(loop_slots[i])] = {};
            }
        }
    };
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
        destruction_geometry = destruction_assets
            ? build_canonical_destruction_geometry(destruction_assets->meshes,
                                                   vehicle)
            : std::nullopt;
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
    if (qa_emp_target_vehicle)
        renderer.replace_race_ghost_scene(qa_emp_target_vehicle->mesh, qa_emp_target_vehicle->material);
    refresh_race_projection();

    render::NativeFrameOptions frame;
    frame.race_viewport_height = static_cast<int>(raster_height);
    frame.width = options.width;
    frame.height = options.height;
    // A window manager may resize or tile the window; captures keep the
    // requested size.
    const auto fit_frame_to_window = [&] {
        int width = 0;
        int height = 0;
        if (!options.capture_path &&
            SDL_GetWindowSizeInPixels(renderer.window(), &width, &height) &&
            width > 0 && height > 0) {
            frame.width = width;
            frame.height = height;
        }
    };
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
        const auto make_vehicle_parameters = [&] {
            return frontend_record && (frontend_record->fun_session || versus_session) && frontend_record->fun_loadout
                ? fun_vehicle_parameters(vehicle.model, *frontend_record->fun_loadout)
                : simulation::OriginalVehicleParameters::from_model_index(vehicle.model);
        };
        simulation::OriginalVehicleParameters orig_params = make_vehicle_parameters();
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
        std::optional<simulation::OriginalSmokePool> qa_smoke_snapshot;
        const auto make_course_initial_state = [&] {
            // The first Fun player appears to use descriptor 0; intermediate
            // callbacks and the runtime pose still require verification.
            constexpr auto race_mode = simulation::OriginalRaceMode::time_trial;
            const auto start_slot_index = options.sandbox_course || versus_session
                ? std::optional<std::size_t>{0U}
                : simulation::original_player_start_slot(race_mode);
            const auto slot = start_slot_index
                ? course.payload.start_slot(*start_slot_index) : std::nullopt;
            auto state = slot
                ? std::optional{simulation::make_original_vehicle_start_state(
                      *slot, vehicle.payload)} : std::nullopt;
            if (!start_slot_index || !state) {
                throw std::runtime_error("selected course has no player start slot");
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
                      << (options.sandbox_course
                          ? " slot_selection=fun-slot-0-inferred"
                          : " slot_selection=selector3-literal-descriptor")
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
        // Presentation snapshot; gameplay is owned by the portable session.
        std::string fun_hud_text = "FUN PRACTICE";
        int fun_hud_score = 0;
        std::array<std::int32_t, 3U> fun_hud_weapon_ids{-1, -1, -1};
        std::array<std::uint32_t, 3U> fun_hud_ammo{};
        std::int32_t fun_hud_rear_id{-1};
        std::uint32_t fun_hud_rear_ammo{};
        std::int32_t fun_hud_extra_id{-1};
        std::uint32_t fun_hud_extra_ammo{};
        if (frontend_record && frontend_record->fun_loadout) {
            fun_hud_weapon_ids = fun_front_weapon_ids(*frontend_record->fun_loadout);
            const auto back = frontend_record->fun_loadout->back;
            if (back.level > 0U && back.level <= app::garage_maximum_level && back.cell <= 4U)
                fun_hud_rear_id = back.cell;
            const auto extra = frontend_record->fun_loadout->extra;
            if (extra.level > 0U && extra.level <= app::garage_maximum_level &&
                (extra.cell == 2U || extra.cell == 3U))
                fun_hud_extra_id = static_cast<std::int32_t>(extra.cell) - 2;
        }
        std::uint64_t fun_audio_tick = 0U;
        std::optional<int> fun_hud_remaining_centis;
        std::optional<formats::HudSprite> fun_pts_label;
        std::optional<formats::HudSprite> fun_dot_sprite; // resource 225
        std::optional<simulation::FunObjectiveCandidate> fun_ground_flag;
        std::vector<simulation::FunInitialPickup> fun_refill_items;
        std::vector<simulation::FunFrontProjectileWorld::Shot> fun_projectile_shots;
        std::vector<simulation::FunRearMineWorld::Mine> fun_rear_mines;
        render::FunBannerState fun_banners{};
        bool fun_flag_placement_failed{};
        bool fun_flag_carried{};
        bool fun_capture_mode{};
        std::optional<simulation::FunCaptureLine> fun_capture_line;
        struct CollisionSpark {
            std::array<float, 3U> position;
            std::uint64_t tick;
        };
        std::vector<CollisionSpark> collision_sparks;
        const auto update_collision_sparks = [&](const simulation::OriginalVehicleState& state) {
            std::erase_if(collision_sparks, [&](const auto& spark) {
                return state.tick < spark.tick || state.tick - spark.tick >= 59U;
            });
            if (state.collision_spark_this_tick) {
                if (collision_sparks.size() >= 140U) collision_sparks.erase(collision_sparks.begin());
                collision_sparks.push_back({state.collision_spark_position, state.tick});
            }
        };
        render::NativeSkidRasterPool native_skid_raster_pool;
        // FUN_00407ce0 clears the four per-wheel phase bytes before race updates.
        std::array<std::array<render::NativeSkidWheelTrail, 4U>, 8U> skid_wheel_trails{};
        std::ofstream skid_log;
        if (const char* path = std::getenv("MCR_QA_SKID_LOG"); path && *path) {
            skid_log.open(path);
            if (skid_log) skid_log << "tick,driver,wheel,x0,y0,start_x,start_y,x1,y1,end_x,end_y\n";
        }
        const simulation::SkidMarkPool* skid_cache_pool{};
        std::uint64_t skid_cache_generation{};
        bool skid_background_uploaded{};
        // Time Trial ghost of the best run of this stay on the course; only
        // the frontend session has the finish box that promotes a run.
        std::optional<simulation::GhostTrack> ghost_track;
        std::uint64_t ghost_race_steps{};
        if (options.frontend_session && options.time_trial) {
            ghost_track.emplace();
            ghost_track->begin_race();
        }
        // Time Trial starting lamps (FUN_00421170): mask of simulation::kLamp*.
        std::uint8_t hud_lamps{};
        // Time Trial HUD (layout from an original race screenshot; placeholder font).
        bool hud_active{};
        int hud_explosion_age{-1};
        bool hud_false_start_banner_visible{};
        bool hud_wrong_way_banner_visible{};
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
            std::int32_t layer{};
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
        std::optional<formats::HudSprite> hud_wrong_way_banner;    // resource 235
        int hud_lap{1};
        int hud_time_centis{};
        int hud_health{};
        int hud_max_health{80};
        std::optional<formats::HudSprite> hud_lap_label;  // resource 218
        std::optional<formats::HudSprite> hud_colon;      // resource 223
        std::optional<formats::HudImage> hud_status_strip; // resource 227
        std::vector<formats::HudImage> hud_health_frames;  // resource 228
        std::vector<formats::HudImage> fun_hud_ammo_frames; // resource 229
        std::optional<formats::TextureBank> fun_hud_weapon_icons; // resource 230
        std::optional<formats::TextureBank> fun_hud_rear_icons; // resource 231
        std::optional<formats::TextureBank> fun_hud_extra_icons; // resource 232
        // Hidden-vehicle scene marker state, prepared with the current race
        // projection and completed after the body raster pass.
        bool hud_arrow_position_valid{};
        bool hud_arrow_visible{};
        bool hud_arrow_previous_view_flag{};
        int hud_arrow_alpha{-1};
        double hud_arrow_x{};
        double hud_arrow_y{};
        double hud_arrow_angle{};
        render::HiddenVehicleArrowPose hud_arrow_cached_pose{};
        std::array<render::DestructionParticle, 14U>
            canonical_destruction_particles{};
        std::uint32_t canonical_destruction_rng{};
        int canonical_destruction_integrated_age{-1};
        float canonical_destruction_ground_z{};
        bool canonical_destruction_active{};
        std::optional<formats::CourseMinimapMask> hud_minimap;
        // Original HUD digit sprites (DAT resources 198..207 large, 208..217 small).
        std::array<std::optional<formats::HudSprite>, 10> hud_big_digits;
        std::array<std::optional<formats::HudSprite>, 10> hud_small_digits;
        std::array<std::optional<formats::HudSprite>, 4> hud_ordinal_suffixes;
        std::optional<formats::HudSprite> hud_bt_label;  // resource 242 (English `BT:`)
        std::optional<formats::HudSprite> fun_first_suffix; // resource 219
        bool hud_sprites_tried = false;
        if (const char* forced = std::getenv("MCR_DEBUG_FORCE_LAMPS")) {
            hud_lamps = static_cast<std::uint8_t>(std::atoi(forced));  // QA aid only
        }

        const auto prepare_drive_context = [&] {
            if (!vehicle.mesh.native_wheels || !vehicle.prepared_race_body_source) {
                throw std::runtime_error(
                    "native driving requires mode-1 body and wheel data");
            }
            orig_params = make_vehicle_parameters();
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
                skid_wheel_trails.fill({});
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
                auto start = local_point(*projected_start);
                const auto end = local_point(*projected_end);
                const auto wheel = static_cast<std::size_t>(seg.wheel_index);
                auto& trail = skid_wheel_trails.at(seg.participant_index).at(wheel);
                if (start && end) {
                    const auto stored = trail.start(
                        seg.created_tick,
                        {(*projected_start)[0], (*projected_start)[1]});
                    start = local_point({stored.x, stored.y});
                }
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
                    const auto visibility_mode = seg.surface_material == 0
                        ? 0x0006U : 0x0104U;
                    const auto rasterized = render::rasterize_native_skid_line(
                        *start, *end, trail.pattern_state, line_visibility, visibility_top,
                        static_cast<std::uint16_t>(visibility_mode));
                    if (const auto* line =
                            std::get_if<render::NativeSkidRasterLine>(&rasterized)) {
                        trail.pattern_state = line->pattern_state;
                        trail.store(seg.created_tick, {
                            line->endpoint.x + (*raster_camera)[0],
                            line->endpoint.y + (*raster_camera)[1]});
                        if (skid_log.is_open()) {
                            skid_log << seg.created_tick << ',' << unsigned(seg.participant_index)
                                     << ',' << wheel << ',' << (*projected_start)[0] << ','
                                     << (*projected_start)[1] << ',' << start->x + (*raster_camera)[0]
                                     << ',' << start->y + (*raster_camera)[1] << ',' << (*projected_end)[0]
                                     << ',' << (*projected_end)[1] << ',' << trail.point->x
                                     << ',' << trail.point->y << '\n';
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
            update_collision_sparks(orig_state);
            skid_marks.step_lifetimes(1);
            ingest_skid_emissions(orig_state, skid_marks, true);
        };
        legacy_callbacks.on_reset = [&] {
            orig_state = make_course_initial_state();
            skid_marks.clear();
            drift_smoke.clear();
            collision_sparks.clear();
            hud_arrow_previous_view_flag = false;
            hud_arrow_alpha = -1;
            hud_arrow_cached_pose = {};
        };
        // QA targets use the same mesh as the local car. This is a controlled
        // fixture, not original multiplayer rendering or destruction effects.
        std::vector<simulation::FunLaserImpactVisual> laser_impact_visuals;
        std::vector<simulation::FunEmpImpactVisual> emp_impact_visuals;
        std::vector<std::array<std::int32_t, 3U>> emp_depth_trace;
        std::optional<simulation::OriginalVehicleState> qa_target_view;
        std::optional<render::NativePickerProjection> qa_target_projection;
        std::optional<simulation::FunLowHealthLatch> qa_target_low_health;
        std::optional<simulation::OriginalVehicleState> local_low_health_state;
        std::optional<simulation::FunLowHealthLatch> local_low_health;
        std::vector<LoadedVehicle> versus_vehicle_scenes;
        std::vector<std::size_t> versus_scene_for_driver;
        std::vector<simulation::OriginalVehicleState> versus_car_states;
        std::vector<simulation::OriginalVehicleParameters> versus_car_parameters;
        bool versus_render_scenes_ready{};
        std::size_t versus_player_rank{};
        // QA-only diagnostic (default off): frame the controlled target as the
        // Original's P1 split view does, and place the local car at the camera
        // difference. Observed in MCR-13-FULLFRAME-VIEWPORT.md; not x86-verified.
        const bool camera_subject_target = std::getenv("MCR_QA_FUN_CAMERA_SUBJECT") != nullptr;
        // Returns {subject origin, local origin} while the subject view is active: the
        // target is the camera subject and the local car's shifted projection stays on the
        // 640x460 frame. Outside that range the ordinary local-car camera is used. A
        // destroyed target keeps its last position as the subject (observed in the Original
        // P1 frames 600 and 605 of mcr13-r5-laser-original-a: the view stays on the
        // explosion, not on the local car).
        const auto camera_subject_origins = [&](const simulation::OriginalVehicleState& local_state)
            -> std::optional<std::pair<std::array<std::int32_t, 2U>, std::array<std::int32_t, 2U>>> {
            if (!camera_subject_target || !qa_target_view) {
                return std::nullopt;
            }
            const auto local = camera_origin_for_state(local_state);
            const auto subject = camera_origin_for_state(*qa_target_view);
            if (!local || !subject) return std::nullopt;
            if (std::abs((*local)[0] - (*subject)[0]) > 320 ||
                std::abs((*local)[1] - (*subject)[1]) > 230) {
                return std::nullopt;
            }
            return std::pair{*subject, *local};
        };

        const auto update_ghost_car = [&] {
            renderer.clear_race_ghost();
            qa_target_projection.reset();
            std::optional<simulation::GhostPose> sample;
            const bool qa_target = qa_target_view.has_value();
            if (qa_target && qa_target_view->car_active) {
                const auto& car = *qa_target_view;
                simulation::GhostPose pose{};
                pose.position = {static_cast<float>(car.pos_x - car.forward_x * original_camera_center),
                                 static_cast<float>(car.pos_y - car.forward_y * original_camera_center),
                                 static_cast<float>(car.pos_z - car.forward_z * original_camera_center)};
                pose.yaw = static_cast<float>(car.yaw - std::numbers::pi / 2.0);
                pose.pitch = static_cast<float>(car.pitch);
                // FUN_0040b9c0 adds lateral-acceleration lean to the body,
                // including controlled participants; the shadow omits it.
                pose.roll = static_cast<float>(car.roll +
                    static_cast<double>(simulation::original_vehicle_visual_drift_roll(car)));
                pose.steer = car.visual_steer_angle; pose.spin = car.wheel_spin;
                pose.layer = static_cast<std::uint8_t>(car.surface_material) & 0x7fU;
                sample = pose;
            } else if (!qa_target && ghost_track) {
                sample = ghost_track->sample(ghost_race_steps == 0U ? 0U : ghost_race_steps - 1U);
            }
            if (!sample) return;
            const auto origin = render::project_original_race_camera_anchor(
                sample->position, original_camera_matrix, course_camera_offsets(),
                640, 460);
            if (!origin) return;
            const std::array<double, 2U> anchor{
                captured_vehicle_anchor[0] + (*origin)[0] - course.camera[0],
                captured_vehicle_anchor[1] + (*origin)[1] - course.camera[1]};
            // Far outside the view; also keeps the offsets representable.
            if (std::abs(anchor[0]) > 2000.0 || std::abs(anchor[1]) > 2000.0) return;
            const auto& ghost_vehicle = qa_target && qa_emp_target_vehicle ? *qa_emp_target_vehicle : vehicle;
            const auto pose_result = render::project_native_race_vehicle_pose(
                ghost_vehicle.payload, *ghost_vehicle.mesh.native_wheels,
                captured_a1_main_matrix(),
                ghost_vehicle.prepared_race_body_source->z_alignment_reference,
                sample->yaw,
                qa_target ? render::original_visual_wheel_angle(qa_target_view->visual_steer_angle, 1.3F) : sample->steer,
                qa_target ? render::original_visual_wheel_angle(qa_target_view->wheel_spin, 2.0) : sample->spin,
                captured_a1_face_orientation_matrix(), captured_a1_light,
                qa_target ? render::original_render_angle(sample->pitch) : sample->pitch,
                qa_target ? render::original_render_angle(sample->roll) : sample->roll, sample_rows);
            const auto* pose = std::get_if<render::NativePickerProjection>(&pose_result);
            if (!pose) return;
            render::NativeRaceGhost ghost;
            ghost.projection = *pose;
            const auto offsets = render::native_drive_projection_centering_offsets(
                ghost.projection, anchor[0], anchor[1]);
            if (!offsets || !apply_race_viewport(
                    ghost.projection, static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height),
                    (*offsets)[0], (*offsets)[1])) {
                return;
            }
            if (course.visibility) {
                const auto& b = ghost.projection.bounds;
                auto runs = render::build_native_visibility_runs(
                    course.visibility->grid(),
                    {b.x_origin, b.y_origin, b.x_origin + b.width / 2,
                     b.y_origin + b.height}, course.camera[0], course.camera[1]);
                if (auto* decoded = std::get_if<render::NativeVisibilityRuns>(&runs)) {
                    ghost.visibility = std::move(*decoded);
                    ghost.visibility_top = b.y_origin;
                    ghost.visibility_mask = sample->layer == 0U ? 0x6U : 0x4U;
                } else {
                    return;
                }
            }
            if (qa_target && course.visibility) {
                const auto& car = *qa_target_view;
                const auto shadow_pose = render::original_race_shadow_pose(
                    car.pitch, car.target_pitch, car.roll, car.target_roll,
                    car.pos_z, car.forward_z,
                    orig_params.model_contact_anchors ? orig_params.model_contact_anchors->center_offset : 0.0F,
                    car.ground_z);
                const auto shadow = render::project_native_race_ground_shadow(
                    ghost_vehicle.payload, *ghost_vehicle.mesh.native_wheels,
                    captured_a1_main_matrix(), ghost_vehicle.prepared_race_body_source->z_alignment_reference,
                    render::original_render_angle(sample->yaw), shadow_pose.pitch, shadow_pose.roll,
                    shadow_pose.height_above_ground, (*offsets)[0], (*offsets)[1],
                    static_cast<std::int32_t>(raster_width), static_cast<std::int32_t>(raster_height));
                if (shadow) {
                    const auto left = std::clamp(shadow->bounds[0], 0, static_cast<int>(raster_width));
                    const auto top = std::clamp(shadow->bounds[1], 0, static_cast<int>(raster_height) - 1);
                    const auto right = std::clamp(shadow->bounds[2], left, static_cast<int>(raster_width));
                    const auto bottom = std::clamp(shadow->bounds[3], top, static_cast<int>(raster_height));
                    auto runs = render::build_native_visibility_runs(course.visibility->grid(),
                        {left, top, right, bottom}, course.camera[0], course.camera[1]);
                    if (const auto* visibility = std::get_if<render::NativeVisibilityRuns>(&runs))
                        ghost.shadow = render::NativeRaceGhostShadow{
                            {shadow->polygon.begin(), shadow->polygon.end()}, *visibility, top,
                            static_cast<std::uint16_t>(car.surface_material == 0 ? 0x7U : 0x5U),
                            options.sandbox_course && !options.realistic_car_shadow
                                ? std::optional{render::original_flat_ground_shadow_rgb565(course.payload.metadata_words[39U])}
                                : std::nullopt};
                }
            }
            // Draw order by screen height (inferred from the shared car list).
            ghost.over_player = anchor[1] > captured_vehicle_anchor[1];
            ghost.opaque = qa_target;
            if (qa_target && std::getenv("MCR_QA_FUN_CAPTURE_PROJECTION") != nullptr)
                qa_target_projection = ghost.projection;
            renderer.replace_race_ghost(std::move(ghost));
        };
        const auto update_versus_opponents = [&] {
            if (!versus_render_scenes_ready || versus_car_states.size() < 2U) {
                renderer.replace_race_opponents({});
                return;
            }
            std::vector<render::NativeRaceOpponent> opponents;
            opponents.reserve(versus_car_states.size() - 1U);
            for (std::size_t i = 1U; i < versus_car_states.size(); ++i) {
                const auto& state = versus_car_states[i];
                if (!state.car_active) continue;
                const auto scene_index = versus_scene_for_driver.at(i);
                const auto& opponent_vehicle = versus_vehicle_scenes.at(scene_index);
                if (!opponent_vehicle.mesh.native_wheels ||
                    !opponent_vehicle.prepared_race_body_source) {
                    continue;
                }
                const auto model_camera_center =
                    simulation::original_model_start_camera_center(
                        opponent_vehicle.payload);
                if (!std::isfinite(model_camera_center)) continue;
                const simulation::GhostPose camera_pose{
                    {static_cast<float>(state.pos_x - state.forward_x * model_camera_center),
                     static_cast<float>(state.pos_y - state.forward_y * model_camera_center),
                     static_cast<float>(state.pos_z - state.forward_z * model_camera_center)},
                    static_cast<float>(state.yaw - captured_projection_world_yaw),
                    static_cast<float>(state.pitch),
                    static_cast<float>(state.roll + static_cast<double>(
                        simulation::original_vehicle_visual_drift_roll(state))),
                    state.visual_steer_angle, state.wheel_spin,
                    static_cast<std::uint8_t>(state.surface_material & 0x7f)};
                const auto origin = render::project_original_race_camera_anchor(
                    camera_pose.position, original_camera_matrix,
                    course_camera_offsets(), 640, 460);
                if (!origin) continue;
                const std::array<double, 2U> anchor{
                    captured_vehicle_anchor[0] + (*origin)[0] - course.camera[0],
                    captured_vehicle_anchor[1] + (*origin)[1] - course.camera[1]};
                if (std::abs(anchor[0]) > 2000.0 ||
                    std::abs(anchor[1]) > 2000.0) continue;
                const auto pose_result = render::project_native_race_vehicle_pose(
                    opponent_vehicle.payload, *opponent_vehicle.mesh.native_wheels,
                    captured_a1_main_matrix(),
                    opponent_vehicle.prepared_race_body_source->z_alignment_reference,
                    camera_pose.yaw,
                    render::original_visual_wheel_angle(state.visual_steer_angle, 1.3F),
                    render::original_visual_wheel_angle(state.wheel_spin, 2.0),
                    captured_a1_face_orientation_matrix(), captured_a1_light,
                    render::original_render_angle(state.pitch),
                    render::original_render_angle(camera_pose.roll), sample_rows);
                const auto* pose =
                    std::get_if<render::NativePickerProjection>(&pose_result);
                if (!pose) continue;
                render::NativeRaceOpponent opponent;
                opponent.scene_index = scene_index;
                opponent.projection = *pose;
                const auto offsets = render::native_drive_projection_centering_offsets(
                    opponent.projection, anchor[0], anchor[1]);
                if (!offsets || !apply_race_viewport(
                        opponent.projection, static_cast<std::int32_t>(raster_width),
                        static_cast<std::int32_t>(raster_height),
                        (*offsets)[0], (*offsets)[1])) continue;
                if (course.visibility) {
                    const auto& bounds = opponent.projection.bounds;
                    auto runs = render::build_native_visibility_runs(
                        course.visibility->grid(),
                        {bounds.x_origin, bounds.y_origin,
                         bounds.x_origin + bounds.width / 2,
                         bounds.y_origin + bounds.height},
                        course.camera[0], course.camera[1]);
                    auto* decoded = std::get_if<render::NativeVisibilityRuns>(&runs);
                    if (!decoded) continue;
                    opponent.visibility = std::move(*decoded);
                    opponent.visibility_top = bounds.y_origin;
                    opponent.visibility_mask = state.surface_material == 0
                        ? 0x6U : 0x4U;
                }
                if (course.visibility) {
                    const auto& parameters = versus_car_parameters.at(i);
                    const auto shadow_pose = render::original_race_shadow_pose(
                        state.pitch, state.target_pitch, state.roll,
                        state.target_roll, state.pos_z, state.forward_z,
                        parameters.model_contact_anchors
                            ? parameters.model_contact_anchors->center_offset : 0.0F,
                        state.ground_z);
                    const auto shadow = render::project_native_race_ground_shadow(
                        opponent_vehicle.payload, *opponent_vehicle.mesh.native_wheels,
                        captured_a1_main_matrix(),
                        opponent_vehicle.prepared_race_body_source->z_alignment_reference,
                        render::original_render_angle(camera_pose.yaw),
                        shadow_pose.pitch, shadow_pose.roll,
                        shadow_pose.height_above_ground, (*offsets)[0], (*offsets)[1],
                        static_cast<std::int32_t>(raster_width),
                        static_cast<std::int32_t>(raster_height));
                    if (shadow) {
                        const int left = std::clamp(shadow->bounds[0], 0,
                            static_cast<int>(raster_width));
                        const int top = std::clamp(shadow->bounds[1], 0,
                            static_cast<int>(raster_height) - 1);
                        const int right = std::clamp(shadow->bounds[2], left,
                            static_cast<int>(raster_width));
                        const int bottom = std::clamp(shadow->bounds[3], top,
                            static_cast<int>(raster_height));
                        auto runs = render::build_native_visibility_runs(
                            course.visibility->grid(), {left, top, right, bottom},
                            course.camera[0], course.camera[1]);
                        if (const auto* visibility =
                                std::get_if<render::NativeVisibilityRuns>(&runs)) {
                            opponent.shadow = render::NativeRaceGhostShadow{
                                {shadow->polygon.begin(), shadow->polygon.end()},
                                *visibility, top,
                                static_cast<std::uint16_t>(
                                    state.surface_material == 0 ? 0x7U : 0x5U),
                                std::nullopt};
                        }
                    }
                }
                opponent.over_player = anchor[1] > captured_vehicle_anchor[1];
                opponents.push_back(std::move(opponent));
            }
            renderer.replace_race_opponents(std::move(opponents));
        };
        const auto update_original_scene = [&] (
            const simulation::OriginalVehicleState& stepped_state,
            const simulation::SkidMarkPool& active_skid_marks,
            const simulation::OriginalSmokePool& active_smoke_pool) {
            if (std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr ||
                std::getenv("MCR_QA_FUN_HOMING_MATCH") != nullptr ||
                std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr ||
                std::getenv("MCR_QA_FUN_STEEP_MISSILE") != nullptr)
                qa_smoke_snapshot = active_smoke_pool;
            hud_arrow_alpha = render::hidden_vehicle_arrow_next_alpha(
                hud_arrow_alpha, hud_arrow_previous_view_flag);
            hud_arrow_position_valid = false;
            hud_arrow_visible = false;
            // While the session reports the car destroyed, the original keeps
            // the camera and visual car at the destruction pose; a replay that
            // integrates past death must not move the presentation camera.
            const auto& active_state =
                hud_display_destroyed ? hud_frozen_state : stepped_state;
            ++scene_profile.scene_updates;
            renderer.replace_race_weapon_quads({});
            renderer.replace_race_weapon_meshes({});
            renderer.replace_race_effect_sprites({});
            synchronize_skid_generation(active_skid_marks);
            auto next_camera = camera_origin_for_state(active_state);
            if (const auto subject = camera_subject_origins(active_state)) {
                next_camera = subject->first;
            }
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
            if (!collision_sparks.empty() || !native_skid_raster_pool.records().empty() ||
                hud_lamps != 0U ||
                hud_active || hud_explosion_age >= 0 ||
                (options.sandbox_course && options.frontend_session)) {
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
                // Type-0 projectile ground shadows are drawn in the original
                // shadow pass before vehicle and projectile models (r139).
                if ((swarmer_mesh || missile_mesh || homing_mesh || emp_missile_mesh) && sample_rows == 1 && course.visibility) {
                    for (const auto& projectile : fun_projectile_shots) {
                        const auto& mesh = projectile.weapon_id == 5 ? swarmer_mesh :
                                           projectile.weapon_id == 3 ? missile_mesh :
                                           projectile.weapon_id == 1 ? homing_mesh : emp_missile_mesh;
                        if ((projectile.weapon_id != 5 && projectile.weapon_id != 3 &&
                             projectile.weapon_id != 1 && projectile.weapon_id != 6) || !mesh) continue;
                        const auto angles = render::original_weapon_mesh_angles(
                            projectile.motion.direction, projectile.follows_ground,
                            projectile.visual_ground_correction);
                        const auto origin = render::project_original_race_world_point(
                            {projectile.motion.position.x, projectile.motion.position.y, projectile.motion.position.z},
                            original_camera_matrix, course_camera_offsets());
                        if (!angles || !origin) continue;
                        const auto base_view = captured_a1_main_matrix();
                        const auto basis = render::original_weapon_mesh_view_basis(base_view,
                            projectile.weapon_id == 5 ? 0.9F : 1.4F);
                        const auto posed = render::destruction_mesh_instance_matrix(basis, 1.0, *angles);
                        std::array<std::int32_t, 12U> transform{};
                        for (std::size_t j = 0; j < 12U; ++j)
                            transform[j] = render::native_projection_coefficient_to_8_8(
                                static_cast<float>(posed[j]) * (j < 4U ? 0.5F : 1.0F));
                        auto min_x = std::numeric_limits<std::int32_t>::max();
                        auto min_y = min_x;
                        auto max_x = std::numeric_limits<std::int32_t>::min();
                        auto max_y = max_x;
                        for (const auto& v : mesh->vertices) {
                            min_x = std::min(min_x, v[0]); min_y = std::min(min_y, v[1]);
                            max_x = std::max(max_x, v[0]); max_y = std::max(max_y, v[1]);
                        }
                        const auto h = std::max(0.0F, projectile.motion.position.z - projectile.ground_height);
                        const auto v118 = static_cast<std::int32_t>(std::trunc(-static_cast<double>(h) * 2560.0 + 0.5));
                        const auto polygon = render::project_original_weapon_shadow_mode1(
                            {min_x, min_y, max_x, max_y}, 0, transform, v118,
                            {(*origin)[0] - course.camera[0], (*origin)[1] - course.camera[1]});
                        auto left = std::numeric_limits<std::int32_t>::max();
                        auto top = left;
                        auto right = std::numeric_limits<std::int32_t>::min();
                        auto bottom = right;
                        for (const auto& v : polygon) {
                            left = std::min(left, v.x_16_16 >> 16); right = std::max(right, (v.x_16_16 >> 16) + 1);
                            top = std::min(top, static_cast<std::int32_t>(v.y)); bottom = std::max(bottom, static_cast<std::int32_t>(v.y) + 1);
                        }
                        left = std::clamp(left, 0, static_cast<int>(course.raster.width));
                        right = std::clamp(right, left, static_cast<int>(course.raster.width));
                        top = std::clamp(top, 0, static_cast<int>(course.raster.height) - 1);
                        bottom = std::clamp(bottom, top, static_cast<int>(course.raster.height));
                        const auto built = render::build_native_visibility_runs(
                            course.visibility->grid(), {left, top, right, bottom}, course.camera[0], course.camera[1]);
                        if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) {
                            const auto color = options.sandbox_course && !options.realistic_car_shadow
                                ? std::optional{render::original_flat_ground_shadow_rgb565(course.payload.metadata_words[39U])}
                                : std::nullopt;
                            (void)render::apply_native_ground_shadow_rgb565(composited_raster_pixels,
                                static_cast<std::int32_t>(course.raster.width), static_cast<std::int32_t>(course.raster.height),
                                polygon, *runs, top, projectile.layer == 0 ? 7U : 5U, color);
                        }
                    }
                }
                // HUD sprites and minimap decode once per race.
                if ((hud_active || (options.sandbox_course && options.frontend_session)) &&
                    !hud_sprites_tried) {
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
                        for (std::size_t suffix = 0U;
                             suffix < hud_ordinal_suffixes.size(); ++suffix) {
                            hud_ordinal_suffixes[suffix] = formats::decode_hud_sprite(
                                read_resource(dat_file, index, 219U + suffix, 4096U,
                                              "HUD ordinal suffix"));
                        }
                        fun_first_suffix = hud_ordinal_suffixes[0U];
                        hud_colon = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 223U, 4096U, "HUD colon"));
                        hud_status_strip = formats::decode_hud_image(
                            read_resource(dat_file, index, 227U, 8192U, "HUD strip"));
                        hud_health_frames = formats::decode_hud_image_set(
                            read_resource(dat_file, index, 228U, 4096U, "HUD health"))
                            .value_or(std::vector<formats::HudImage>{});
                        fun_hud_ammo_frames = formats::decode_hud_image_set(
                            read_resource(dat_file, index, 229U, 4096U, "Fun ammunition"))
                            .value_or(std::vector<formats::HudImage>{});
                        fun_hud_weapon_icons = formats::decode_texture_bank(
                            read_resource(dat_file, index, 230U, 8192U, "Fun weapon icons"));
                        fun_hud_rear_icons = formats::decode_texture_bank(
                            read_resource(dat_file, index, 231U, 8192U, "Fun rear icons"));
                        fun_hud_extra_icons = formats::decode_texture_bank(
                            read_resource(dat_file, index, 232U, 8192U, "Fun extra icons"));
                        hud_bt_label = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 242U, 4096U, "HUD label"));
                        fun_pts_label = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 241U, 4096U, "Fun points label"));
                        fun_dot_sprite = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 225U, 4096U, "Fun decimal dot"));
                        hud_wrong_way_banner = formats::decode_hud_sprite(
                            read_resource(dat_file, index, 235U, 4096U, "HUD banner"));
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
                        fun_first_suffix.reset();
                        hud_ordinal_suffixes = {};
                        hud_colon.reset();
                        hud_status_strip.reset();
                        hud_health_frames.clear();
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
                if ((hud_active || (options.sandbox_course && options.frontend_session)) && !hud_minimap) {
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
                    const bool experimental_debris_path =
                        std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr ||
                        std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr ||
                        std::getenv("MCR_DESTRUCTION_MESHES") != nullptr;
                    if (!experimental_debris_path &&
                        canonical_destruction_active && destruction_geometry &&
                        destruction_assets.has_value() &&
                        course.resource_id == canonical_course_resource &&
                        vehicle.model == canonical_vehicle_model) {
                        const auto destruction_main_matrix =
                            captured_a1_main_matrix();
                        const auto destruction_face_orientation =
                            captured_a1_face_orientation_matrix();
                        const auto destruction_visibility_grid =
                            course.visibility
                                ? std::optional<render::NativeVisibilityGrid>{
                                      course.visibility->grid()}
                                : std::nullopt;
                        std::uint16_t destruction_object_mask = 0x3f80U;
                        if (const char* object_mask =
                                std::getenv("MCR_DESTRUCTION_OBJECT_MASK")) {
                            char* parsed_end = nullptr;
                            const auto parsed = std::strtoul(
                                object_mask, &parsed_end, 0);
                            if (parsed_end != object_mask &&
                                *parsed_end == '\0' && parsed <= 0xffffU) {
                                destruction_object_mask =
                                    static_cast<std::uint16_t>(parsed);
                            }
                        }
                        const auto triangle_pixels =
                            draw_canonical_destruction_debris(
                                composited_raster_pixels,
                                course.raster.width, course.raster.height,
                                *destruction_geometry,
                                vehicle.material,
                                destruction_assets->static_material,
                                destruction_assets->sphere_material,
                                destruction_visibility_grid
                                    ? &*destruction_visibility_grid : nullptr,
                                destruction_object_mask,
                                canonical_destruction_particles,
                                destruction_main_matrix,
                                destruction_face_orientation,
                                captured_a1_light,
                                original_camera_matrix,
                                course_camera_offsets(), course.camera,
                                static_cast<std::size_t>(sample_rows));
                        static bool logged_canonical_debris = false;
                        if (!logged_canonical_debris) {
                            logged_canonical_debris = true;
                            std::size_t active_objects = 0U;
                            for (const auto& particle :
                                 canonical_destruction_particles) {
                                if (particle.active) ++active_objects;
                            }
                            std::cout << "destruction_debris=canonical-a1 "
                                      << "active_objects=" << active_objects
                                      << " raster_pixels=" << triangle_pixels
                                      << " object10=runtime-generated-sphere\n";
                        }
                    }
                    // Textured particle path (QA experiment, DAT 138 frames
                    // 7/1) or the fitted 2D overlay. The camera and car pose
                    // are frozen at the destruction state above.
                    const auto offsets = course_camera_offsets();
                    const bool use_meshes =
                        std::getenv("MCR_DESTRUCTION_MESHES") != nullptr &&
                        destruction_assets.has_value() &&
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
                        const auto& meshes = destruction_assets->meshes;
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
                        // The original flame is the DAT 357 fire sprite, drawn after
                        // all destruction modes (type-1 fireball block below), so the
                        // fitted flame is only the fallback for a missing bank.
                        if (!fire_sprite_bank) {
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
                            for (const auto& v : destruction_sphere_vertices) {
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
                    const auto fireball_frame_index = fire_sprite_bank
                        ? render::destruction_fireball_frame_index(
                              hud_explosion_age,
                              fire_sprite_bank->frames.size())
                        : std::nullopt;
                    if (fire_sprite_bank && fireball_sprite.active &&
                        fireball_frame_index) {
                        const auto& frame =
                            fire_sprite_bank->frames[*fireball_frame_index];
                        const float fireball_projection_lift =
                            canonical_destruction_active
                                ? 0.0F
                                : static_cast<float>(hud_explosion_age) *
                                      0.00015F;
                        const auto projected =
                            render::project_original_race_world_point(
                                {static_cast<float>(fireball_sprite.x),
                                 static_cast<float>(fireball_sprite.y),
                                 static_cast<float>(
                                     fireball_sprite.z +
                                     fireball_projection_lift)},
                                original_camera_matrix, offsets);
                        if (projected) {
                            const int projected_x =
                                static_cast<int>((*projected)[0]) -
                                course.camera[0];
                            const int projected_y =
                                static_cast<int>((*projected)[1]) -
                                course.camera[1];
                            const auto sprite_anchor =
                                canonical_destruction_active
                                    ? render::canonical_a1_fireball_screen_anchor(
                                          projected_x, projected_y)
                                    : std::array<int, 2U>{projected_x,
                                                          projected_y};
                            const int left = sprite_anchor[0] + frame.x_offset;
                            const int top = sprite_anchor[1] + frame.y_offset;
                            const int width = frame.width;
                            const int height = frame.height;
                            if (std::getenv("MCR_DEBUG_FIREBALL_DUMP") !=
                                nullptr) {
                                std::cout << "fireball age=" << hud_explosion_age
                                          << " frame=" << *fireball_frame_index
                                          << " projected=" << projected_x
                                          << ',' << projected_y
                                          << " anchor=" << sprite_anchor[0]
                                          << ',' << sprite_anchor[1]
                                          << " top_left=" << left << ',' << top
                                          << " size=" << width << 'x' << height
                                          << '\n';
                            }
                            const int raster_w =
                                static_cast<int>(course.raster.width);
                            const int raster_h =
                                static_cast<int>(course.raster.height);
                            // FUN_00423c50 builds the course runs under the
                            // sprite before FUN_00401120 draws it, so scenery
                            // hides it (0x423f4c..0x423f66).
                            std::optional<render::NativeVisibilityRuns> cover;
                            if (course.visibility) {
                                const auto built = render::build_native_visibility_runs(
                                    course.visibility->grid(),
                                    {left, top, left + width, top + height},
                                    course.camera[0], course.camera[1]);
                                if (const auto* runs =
                                        std::get_if<render::NativeVisibilityRuns>(&built)) {
                                    cover = *runs;
                                }
                            }
                            const std::uint16_t cover_mask =
                                render::destruction_visibility_mask(
                                    static_cast<std::uint8_t>(fireball_sprite.layer));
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
                                    if (cover && !render::native_sprite_pixel_visible(
                                            *cover, top, px, py, cover_mask)) {
                                        continue;
                                    }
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
                if (hud_lamps != 0U && lamp_sprite_bank) {
                    // Starting lamps at the gantry light points (metadata
                    // words 3..38): the type-1 sprites of DAT 357, projected
                    // like the other sprites. Stages 1 and 2 light red
                    // frames, stage 3 the green frame at the lower points.
                    const auto draw_lamp = [&](const formats::AsphaltDuellCoursePoint& p,
                                               std::size_t colour) {
                        const auto projected = render::project_original_race_world_point(
                            {p.x, p.y, p.z}, original_camera_matrix,
                            course_camera_offsets());
                        if (!projected) return;
                        const auto& frame = lamp_sprite_bank->frames[colour];
                        const int left = (*projected)[0] - course.camera[0] + frame.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + frame.y_offset;
                        for (int y = 0; y < frame.height; ++y) {
                            const int py = top + y;
                            if (py < 0 || py >= static_cast<int>(course.raster.height)) continue;
                            for (int x = 0; x < frame.width; ++x) {
                                const int px = left + x;
                                if (px < 0 || px >= static_cast<int>(course.raster.width)) continue;
                                const auto pixel = static_cast<std::size_t>(y) * frame.width +
                                                   static_cast<std::size_t>(x);
                                const auto nibbles = std::to_integer<unsigned>(
                                    frame.alpha_nibbles[pixel / 2U]);
                                const unsigned alpha =
                                    (pixel & 1U) == 0U ? nibbles >> 4U : nibbles & 0xfU;
                                if (alpha == 0U) continue;
                                const auto index = std::to_integer<std::size_t>(
                                    frame.color_indices[pixel]);
                                if (index >= lamp_sprite_bank->palette.size()) continue;
                                const unsigned src = lamp_sprite_bank->palette[index];
                                auto& dst = composited_raster_pixels[
                                    static_cast<std::size_t>(py) * course.raster.width +
                                    static_cast<std::size_t>(px)];
                                if (alpha >= 8U) {
                                    dst = static_cast<std::uint16_t>(src);
                                    continue;
                                }
                                const unsigned inv = 8U - alpha;
                                const unsigned base = dst;
                                dst = static_cast<std::uint16_t>(
                                    (((((src >> 11U) & 31U) * alpha +
                                       ((base >> 11U) & 31U) * inv) >> 3U) << 11U) |
                                    (((((src >> 5U) & 63U) * alpha +
                                       ((base >> 5U) & 63U) * inv) >> 3U) << 5U) |
                                    (((src & 31U) * alpha + (base & 31U) * inv) >> 3U));
                            }
                        }
                    };
                    for (std::size_t g = 0; g < course.payload.gantry_light_count(); ++g) {
                        const auto set = course.payload.gantry_light_set(g);
                        if (!set) continue;
                        if (hud_lamps & simulation::kLampRed) draw_lamp(set->red, 0U);
                        if (hud_lamps & simulation::kLampYellow) draw_lamp(set->yellow, 0U);
                        if (hud_lamps & simulation::kLampGreen) draw_lamp(set->green, 1U);
                    }
                }
                // Collision billboard: original resource and frame cadence;
                // depth ordering and shared-RNG cooldown remain approximations.
                if (spark_sprite_bank) {
                    for (const auto& spark : collision_sparks) {
                        if (active_state.tick < spark.tick) continue;
                        const auto age = active_state.tick - spark.tick;
                        const auto frame_index = age < 5U ? 0U : 1U + (age - 5U) / 6U;
                        if (frame_index >= spark_sprite_bank->frames.size()) continue;
                        const auto projected = render::project_original_race_world_point(
                            {spark.position[0], spark.position[1], spark.position[2]},
                            original_camera_matrix, course_camera_offsets());
                        if (!projected) continue;
                        const auto& frame = spark_sprite_bank->frames[frame_index];
                        const int left = (*projected)[0] - course.camera[0] + frame.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + frame.y_offset;
                        for (int y = 0; y < frame.height; ++y) {
                            const int py = top + y;
                            if (py < 0 || py >= static_cast<int>(course.raster.height)) continue;
                            for (int x = 0; x < frame.width; ++x) {
                                const int px = left + x;
                                if (px < 0 || px >= static_cast<int>(course.raster.width)) continue;
                                const auto pixel = static_cast<std::size_t>(y) * frame.width + x;
                                const auto packed = std::to_integer<unsigned>(frame.alpha_nibbles[pixel / 2U]);
                                const unsigned alpha = (pixel & 1U) ? packed & 15U : packed >> 4U;
                                if (!alpha) continue;
                                const auto index = std::to_integer<std::size_t>(frame.color_indices[pixel]);
                                if (index >= spark_sprite_bank->palette.size()) continue;
                                const auto src = spark_sprite_bank->palette[index];
                                auto& dst = composited_raster_pixels[static_cast<std::size_t>(py) * course.raster.width + px];
                                if (alpha >= 8U) { dst = src; continue; }
                                const unsigned inv = 8U - alpha;
                                dst = static_cast<std::uint16_t>(((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                                    (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                                    (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
                            }
                        }
                    }
                }
                // Flag effect bank and anchor are recovered. Its frames appear
                // to be distance levels; use a stable frame pending LOD evidence.
                // Depth ordering remains a presentation approximation.
                if (flag_sprite_bank && !flag_sprite_bank->frames.empty() &&
                    (fun_ground_flag || fun_flag_carried)) {
                    const auto position = fun_ground_flag
                        ? std::array<double, 3U>{fun_ground_flag->position.x,
                            fun_ground_flag->position.y, fun_ground_flag->position.z}
                        : std::array<double, 3U>{static_cast<float>(active_state.pos_x),
                            static_cast<float>(active_state.pos_y),
                            static_cast<float>(active_state.pos_z + 0.2)};
                    const auto projected = render::project_original_race_world_point(
                        position, original_camera_matrix, course_camera_offsets());
                    if (projected) {
                        const auto& sprite = flag_sprite_bank->frames.front();
                        const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                        for (int y = 0; y < sprite.height; ++y) {
                            const int py = top + y;
                            if (py < 0 || py >= static_cast<int>(course.raster.height)) continue;
                            for (int x = 0; x < sprite.width; ++x) {
                                const int px = left + x;
                                if (px < 0 || px >= static_cast<int>(course.raster.width)) continue;
                                const auto pixel = static_cast<std::size_t>(y) * sprite.width + x;
                                const auto packed = std::to_integer<unsigned>(sprite.alpha_nibbles[pixel / 2U]);
                                const unsigned alpha = (pixel & 1U) ? packed & 15U : packed >> 4U;
                                if (!alpha) continue;
                                const auto index = std::to_integer<std::size_t>(sprite.color_indices[pixel]);
                                if (index >= flag_sprite_bank->palette.size()) continue;
                                const auto src = flag_sprite_bank->palette[index];
                                auto& dst = composited_raster_pixels[static_cast<std::size_t>(py) * course.raster.width + px];
                                if (alpha >= 8U) { dst = src; continue; }
                                const unsigned inv = 8U - alpha;
                                dst = static_cast<std::uint16_t>(((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                                    (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                                    (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
                            }
                        }
                    }
                }
                {
                    const auto composite_bm15_sprite = [&](
                        const formats::Bm15SpriteBank& bank, std::size_t frame_index,
                        float wx, float wy, float wz) {
                        if (bank.frames.empty()) return;
                        const auto& sprite = bank.frames[frame_index % bank.frames.size()];
                        const auto projected = render::project_original_race_world_point(
                            {wx, wy, wz}, original_camera_matrix, course_camera_offsets());
                        if (!projected) return;
                        const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                        for (int y = 0; y < sprite.height; ++y) {
                            const int py = top + y;
                            if (py < 0 || py >= static_cast<int>(course.raster.height)) continue;
                            for (int x = 0; x < sprite.width; ++x) {
                                const int px = left + x;
                                if (px < 0 || px >= static_cast<int>(course.raster.width)) continue;
                                const auto pixel = static_cast<std::size_t>(y) * sprite.width + x;
                                const auto packed = std::to_integer<unsigned>(sprite.alpha_nibbles[pixel / 2U]);
                                const unsigned alpha = (pixel & 1U) ? packed & 15U : packed >> 4U;
                                if (!alpha) continue;
                                const auto index = std::to_integer<std::size_t>(sprite.color_indices[pixel]);
                                if (index >= bank.palette.size()) continue;
                                const auto src = bank.palette[index];
                                auto& dst = composited_raster_pixels[static_cast<std::size_t>(py) * course.raster.width + px];
                                if (alpha >= 8U) { dst = src; continue; }
                                const unsigned inv = 8U - alpha;
                                dst = static_cast<std::uint16_t>(((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                                    (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                                    (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
                            }
                        }
                    };
                    // Original queues the car-local plume sprites by projected
                    // depth. The prepared target fireball follows these records
                    // in the captured encounter; broader scene ordering is open.
                    struct PlumeDraw { simulation::FunLowHealthParticlePosition value; std::uint8_t layer; std::int32_t depth; };
                    std::vector<PlumeDraw> plume_draws;
                    const auto offsets_for_plume = course_camera_offsets();
                    const render::AffineQueueProjection plume_projection{
                        {original_camera_matrix[0], original_camera_matrix[1], original_camera_matrix[2]},
                        original_camera_matrix[3],
                        {original_camera_matrix[4], original_camera_matrix[5], original_camera_matrix[6]},
                        original_camera_matrix[7], offsets_for_plume[0], offsets_for_plume[1]};
                    const auto collect_plume = [&](const auto& car, const auto& latch) {
                        if (!low_health_sprite_bank || car.low_health_emitter_history_size < 24U) return;
                        for (const auto& particle : latch.particles()) {
                            if (!particle.active || !particle.velocity_known) continue;
                            const auto position = simulation::original_low_health_particle_position(
                                particle.age, 120, static_cast<std::int32_t>(low_health_sprite_bank->frames.size()),
                                {}, particle.velocity, car.low_health_emitter_history);
                            if (!position) continue;
                            const auto projected = render::project_affine_queue_point_bounded(
                                plume_projection, {position->position[0], position->position[1], position->position[2]});
                            if (projected) plume_draws.push_back({*position, particle.layer, projected.point.depth});
                        }
                    };
                    if (local_low_health_state && local_low_health) collect_plume(*local_low_health_state, *local_low_health);
                    if (qa_target_view && qa_target_low_health) collect_plume(*qa_target_view, *qa_target_low_health);
                    std::reverse(plume_draws.begin(), plume_draws.end());
                    std::stable_sort(plume_draws.begin(), plume_draws.end(),
                                     [](const auto& a, const auto& b) { return a.depth < b.depth; });
                    for (const auto& draw : plume_draws) {
                        const auto& sprite = low_health_sprite_bank->frames[draw.value.frame];
                        const auto p = render::project_original_race_world_point(
                            {draw.value.position[0], draw.value.position[1], draw.value.position[2]},
                            original_camera_matrix, course_camera_offsets());
                        if (!p) continue;
                        const int left = (*p)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*p)[1] - course.camera[1] + sprite.y_offset;
                        std::optional<render::NativeVisibilityRuns> cover;
                        if (course.visibility) {
                            const auto built = render::build_native_visibility_runs(
                                course.visibility->grid(), {left, top, left + sprite.width, top + sprite.height},
                                course.camera[0], course.camera[1]);
                            if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                        }
                        (void)render::composite_original_weapon_sprite(
                            composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                            static_cast<std::int32_t>(course.raster.height), sprite, low_health_sprite_bank->palette,
                            left, top, draw.layer, cover ? &*cover : nullptr);
                    }
                    // Nitro flame (FUN_0040b9c0 0x40be41..): one record per nozzle sample while
                    // boosting, drawn from the DAT 357 bank through the original compositor. The
                    // cosmetic stream is advanced once per drawn frame, as the capture shows.
                    // Emission order only; global scene ordering against other effects is open.
                    if (nitro_flame_sprite_bank && local_low_health_state &&
                        local_low_health_state->nitro_nozzle_base &&
                        local_low_health_state->nitro_nozzle_lateral) {
                        const auto& car = *local_low_health_state;
                        simulation::FunNitroFlameInputs nitro_inputs;
                        nitro_inputs.matrix = simulation::original_vehicle_rotation_matrix(car);
                        nitro_inputs.position = {car.pos_x, car.pos_y, car.pos_z};
                        nitro_inputs.nozzle_base = *car.nitro_nozzle_base;
                        nitro_inputs.nozzle_lateral = *car.nitro_nozzle_lateral;
                        nitro_inputs.booster_timer = car.booster_timer;
                        nitro_inputs.car_active = car.car_active;
                        nitro_inputs.layer = 0U;
                        auto& cosmetic = process_fun_cosmetic_rng();
                        const auto flame = simulation::original_nitro_flame_records(
                            nitro_inputs, [&cosmetic] {
                                return simulation::next_fun_cosmetic_random(cosmetic.state());
                            });
                        for (const auto& record : flame) {
                            if (record.frame >= nitro_flame_sprite_bank->frames.size()) continue;
                            const auto& sprite = nitro_flame_sprite_bank->frames[record.frame];
                            const auto projected = render::project_original_race_world_point(
                                {record.position[0], record.position[1], record.position[2]},
                                original_camera_matrix, course_camera_offsets());
                            if (!projected) continue;
                            const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                            const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                            std::optional<render::NativeVisibilityRuns> cover;
                            if (course.visibility) {
                                const auto built = render::build_native_visibility_runs(
                                    course.visibility->grid(), {left, top, left + sprite.width, top + sprite.height},
                                    course.camera[0], course.camera[1]);
                                if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                            }
                            (void)render::composite_original_weapon_sprite(
                                composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                                static_cast<std::int32_t>(course.raster.height), sprite,
                                nitro_flame_sprite_bank->palette, left, top, record.layer,
                                cover ? &*cover : nullptr);
                        }
                    }
                    // The captured scene queues these impacts after the plume
                    // and before the target fireball. Global depth ordering is open.
                    if (laser_impact_sprite_bank) for (const auto& effect : laser_impact_visuals) {
                        if (effect.frame >= laser_impact_sprite_bank->frames.size()) continue;
                        const auto& sprite = laser_impact_sprite_bank->frames[effect.frame];
                        const auto projected = render::project_original_race_world_point(
                            {effect.position[0], effect.position[1], effect.position[2]},
                            original_camera_matrix, course_camera_offsets());
                        if (!projected) continue;
                        const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                        std::optional<render::NativeVisibilityRuns> cover;
                        if (course.visibility) {
                            const auto built = render::build_native_visibility_runs(
                                course.visibility->grid(), {left, top, left + sprite.width, top + sprite.height},
                                course.camera[0], course.camera[1]);
                            if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                        }
                        (void)render::composite_original_weapon_sprite(
                            composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                            static_cast<std::int32_t>(course.raster.height), sprite,
                            laser_impact_sprite_bank->palette, left, top, effect.layer, cover ? &*cover : nullptr);
                    }
                    std::vector<render::NativeRaceEffectSprite> emp_sprites;
                    const auto emp_offsets = course_camera_offsets();
                    const render::AffineQueueProjection emp_projection{
                        {original_camera_matrix[0], original_camera_matrix[1], original_camera_matrix[2]},
                        original_camera_matrix[3],
                        {original_camera_matrix[4], original_camera_matrix[5], original_camera_matrix[6]},
                        original_camera_matrix[7], emp_offsets[0], emp_offsets[1]};
                    const auto car_queue_depth = [&](const simulation::OriginalVehicleState& car) {
                        const auto component = [&](double position, double forward) {
                            return static_cast<float>(static_cast<double>(static_cast<float>(position)) -
                                static_cast<double>(static_cast<float>(forward)) * original_camera_center);
                        };
                        return render::project_affine_queue_point_bounded(emp_projection,
                            {component(car.pos_x, car.forward_x), component(car.pos_y, car.forward_y),
                             component(car.pos_z, car.forward_z)});
                    };
                    const auto emp_owner_depth = car_queue_depth(active_state);
                    std::optional<std::int32_t> emp_target_depth;
                    if (qa_target_view && qa_target_view->car_active) {
                        const auto target = car_queue_depth(*qa_target_view);
                        if (target) emp_target_depth = target.point.depth;
                    }
                    for (const auto& effect : emp_impact_visuals) {
                        // Slot k is the k-th BM15 bank of DAT 357 (sprite-object index).
                        const std::optional<formats::Bm15SpriteBank>* bank_slot = nullptr;
                        switch (effect.effect_id) {
                            case 11U: bank_slot = &impact_slot11_sprite_bank; break;
                            case 12U: bank_slot = &impact_slot12_sprite_bank; break;
                            case 13U: bank_slot = &impact_slot13_sprite_bank; break;
                            case 15U: bank_slot = &emp_hit_sprite_bank; break;
                            case 18U: bank_slot = &emp_active_sprite_bank; break;
                            case 19U: bank_slot = &impact_slot19_sprite_bank; break;
                            case 20U: bank_slot = &impact_slot20_sprite_bank; break;
                            default: break;
                        }
                        if (!bank_slot) continue;
                        const auto& bank = *bank_slot;
                        if (!bank || effect.frame >= bank->frames.size()) continue;
                        const auto& sprite = bank->frames[effect.frame];
                        const auto projected = render::project_original_race_world_point(
                            {effect.position[0], effect.position[1], effect.position[2]},
                            original_camera_matrix, course_camera_offsets());
                        if (!projected) continue;
                        const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                        std::optional<render::NativeVisibilityRuns> cover;
                        if (course.visibility) {
                            const auto built = render::build_native_visibility_runs(
                                course.visibility->grid(), {left, top, left + sprite.width, top + sprite.height},
                                course.camera[0], course.camera[1]);
                            if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                        }
                        const auto depth = render::project_affine_queue_point_bounded(emp_projection,
                            {effect.position[0], effect.position[1], effect.position[2]});
                        // FUN_00407a70 copies the EMP entries' flag bit 0 to
                        // type-1 +0x19; FUN_00423a20 then adds 10000 to the key.
                        const auto key = depth ? render::original_biased_scene_depth(depth.point.depth) : 0;
                        const auto phase = depth && emp_owner_depth
                            ? render::effect_vehicle_draw_phase(key, emp_owner_depth.point.depth,
                                                                emp_target_depth)
                            : 2U;
                        emp_sprites.push_back({sprite, bank->palette, std::move(cover), left, top, effect.layer,
                                               key, static_cast<std::uint8_t>(phase),
                                               effect.effect_id});
                    }
                    // The original merge takes the right run first at equal depth.
                    std::reverse(emp_sprites.begin(), emp_sprites.end());
                    std::stable_sort(emp_sprites.begin(), emp_sprites.end(), [](const auto& a, const auto& b) {
                        return a.scene_depth < b.scene_depth;
                    });
                    emp_depth_trace.clear();
                    if (std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr)
                        for (const auto& sprite : emp_sprites)
                            emp_depth_trace.push_back({sprite.effect_id, sprite.scene_depth, sprite.vehicle_phase});
                    renderer.replace_race_effect_sprites(std::move(emp_sprites));
                    // FUN_004201b0 passes the destroyed car's +0xb68 render
                    // position into the fireball effect. The stationary QA
                    // target keeps that pose during its respawn timer. Other
                    // participants, moving targets and visibility remain open.
                    if (qa_target_view && !qa_target_view->car_active &&
                        qa_target_view->respawn_timer > 0 && fire_sprite_bank) {
                        const auto age = 120 - qa_target_view->respawn_timer;
                        const auto frame = render::destruction_fireball_frame_index(
                            age, fire_sprite_bank->frames.size());
                        if (frame) composite_bm15_sprite(
                            *fire_sprite_bank, *frame,
                            static_cast<float>(qa_target_view->pos_x - qa_target_view->forward_x * original_camera_center),
                            static_cast<float>(qa_target_view->pos_y - qa_target_view->forward_y * original_camera_center),
                            static_cast<float>(qa_target_view->pos_z - qa_target_view->forward_z * original_camera_center));
                    }
                    if (versus_session && fire_sprite_bank) {
                        for (std::size_t i = 1U; i < versus_car_states.size(); ++i) {
                            const auto& driver = versus_car_states[i];
                            if (driver.car_active || driver.respawn_timer <= 0) continue;
                            const auto age = 120 - driver.respawn_timer;
                            const auto frame = render::destruction_fireball_frame_index(
                                age, fire_sprite_bank->frames.size());
                            if (!frame) continue;
                            auto camera_center = original_camera_center;
                            if (i < versus_scene_for_driver.size()) {
                                const auto scene_index = versus_scene_for_driver[i];
                                if (scene_index < versus_vehicle_scenes.size())
                                    camera_center = simulation::original_model_start_camera_center(
                                        versus_vehicle_scenes[scene_index].payload);
                            }
                            composite_bm15_sprite(
                                *fire_sprite_bank, *frame,
                                static_cast<float>(driver.pos_x -
                                                   driver.forward_x * camera_center),
                                static_cast<float>(driver.pos_y -
                                                   driver.forward_y * camera_center),
                                static_cast<float>(driver.pos_z -
                                                   driver.forward_z * camera_center));
                        }
                    }
                    for (const auto& item : fun_refill_items) {
                        const formats::Bm15SpriteBank* bank = nullptr;
                        if (item.definition == 5U && attack_bonus_pickup_sprite_bank)
                            bank = &*attack_bonus_pickup_sprite_bank;
                        else if (item.definition == 9U && armor_sprite_bank)
                            bank = &*armor_sprite_bank;
                        else if (item.definition == 10U && refill_sprite_bank)
                            bank = &*refill_sprite_bank;
                        if (!bank) continue;
                        const auto& p = item.placement.position;
                        // Definition 5's original bank rotates through 30 frames.
                        // The native item clock and initial phase are not recovered;
                        // frame 0 preserves the observed dollar sprite until then.
                        composite_bm15_sprite(
                            *bank, 0U, p.x, p.y,
                            p.z + (item.definition == 10U ? 0.01F : 0.0F));
                    }
                    // Laser and Disruptor use the recovered subtype-4 quad when local
                    // pinned tables are available. Screen placement and
                    // native visibility remain subject to frame comparison.
                    const auto composite_weapon_sprite = [&](const formats::Bm15SpriteBank& bank,
                            std::size_t frame_index, const simulation::FunFrontProjectileWorld::Shot& shot) {
                        const auto& sprite = bank.frames[frame_index];
                        const auto projected = render::project_original_race_world_point(
                            {shot.motion.position.x, shot.motion.position.y, shot.motion.position.z},
                            original_camera_matrix, course_camera_offsets());
                        if (!projected) return false;
                        const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                        std::optional<render::NativeVisibilityRuns> cover;
                        if (course.visibility) {
                            const auto built = render::build_native_visibility_runs(
                                course.visibility->grid(),
                                {left, top, left + sprite.width, top + sprite.height},
                                course.camera[0], course.camera[1]);
                            if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                        }
                        return render::composite_original_weapon_sprite(
                            composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                            static_cast<std::int32_t>(course.raster.height), sprite, bank.palette,
                            left, top, static_cast<std::uint8_t>(shot.layer), cover ? &*cover : nullptr);
                    };
                    const auto offsets = course_camera_offsets();
                    const render::AffineQueueProjection queue_projection{
                        {original_camera_matrix[0], original_camera_matrix[1], original_camera_matrix[2]},
                        original_camera_matrix[3],
                        {original_camera_matrix[4], original_camera_matrix[5], original_camera_matrix[6]},
                        original_camera_matrix[7], offsets[0], offsets[1]};
                    // FUN_0040bada stores float32(pos) - float32(forward) * center.
                    const auto body_coordinate = [original_camera_center](double pos, double forward) {
                        return static_cast<float>(static_cast<double>(static_cast<float>(pos)) -
                            static_cast<double>(static_cast<float>(forward)) * original_camera_center);
                    };
                    const auto body_depth = render::project_affine_queue_point_bounded(
                        queue_projection, {body_coordinate(active_state.pos_x, active_state.forward_x),
                                           body_coordinate(active_state.pos_y, active_state.forward_y),
                                           body_coordinate(active_state.pos_z, active_state.forward_z)});
                    std::vector<const simulation::FunFrontProjectileWorld::Shot*> ordered_shots;
                    for (const auto& shot : fun_projectile_shots) ordered_shots.push_back(&shot);
                    const auto shot_depth = [&](const auto& shot) {
                        const auto& p = shot.motion.position;
                        return render::project_affine_queue_point_bounded(queue_projection, {p.x, p.y, p.z});
                    };
                    if (std::all_of(ordered_shots.begin(), ordered_shots.end(),
                                    [&](const auto* shot) { return bool(shot_depth(*shot)); })) {
                        // Equal-depth nodes are taken from the right merge run first.
                        std::reverse(ordered_shots.begin(), ordered_shots.end());
                        std::stable_sort(ordered_shots.begin(), ordered_shots.end(), [&](const auto* a, const auto* b) {
                            return shot_depth(*a).point.depth < shot_depth(*b).point.depth;
                        });
                    }
                    std::vector<render::NativeRaceWeaponQuad> deferred_quads;
                    std::vector<render::NativeRaceWeaponMesh> deferred_meshes;
                    for (const auto* shot_ptr : ordered_shots) {
                        const auto& rendered_shot = *shot_ptr;
                        const auto& shot = rendered_shot.motion;
                        const auto& mesh = rendered_shot.weapon_id == 5 ? swarmer_mesh :
                                           rendered_shot.weapon_id == 3 ? missile_mesh :
                                           rendered_shot.weapon_id == 1 ? homing_mesh : emp_missile_mesh;
                        if ((rendered_shot.weapon_id == 5 || rendered_shot.weapon_id == 3 ||
                             rendered_shot.weapon_id == 1 || rendered_shot.weapon_id == 6) && mesh && sample_rows == 1) {
                            const auto angles = render::original_weapon_mesh_angles(
                                shot.direction, rendered_shot.follows_ground,
                                rendered_shot.visual_ground_correction);
                            const auto origin = render::project_original_race_world_point(
                                {shot.position.x, shot.position.y, shot.position.z},
                                original_camera_matrix, course_camera_offsets());
                            if (angles && origin) {
                                const auto base_view = captured_a1_main_matrix();
                                const auto basis = render::original_weapon_mesh_view_basis(base_view,
                                    rendered_shot.weapon_id == 5 ? 0.9F : 1.4F);
                                const auto composed = render::destruction_mesh_instance_matrix(basis, 1.0, *angles);
                                const auto orientation_basis = captured_a1_face_orientation_matrix();
                                const auto orientation_composed = render::destruction_mesh_instance_matrix(
                                    orientation_basis, 1.0, *angles);
                                std::array<std::int32_t, 12U> transform{}, orientation{};
                                for (std::size_t j = 0; j < 12U; ++j) {
                                    transform[j] = render::native_projection_coefficient_to_8_8(static_cast<float>(composed[j]));
                                    orientation[j] = render::native_projection_coefficient_to_8_8(static_cast<float>(orientation_composed[j]));
                                }
                                const std::array<std::int32_t, 2U> screen{{(*origin)[0] - course.camera[0],
                                                                             (*origin)[1] - course.camera[1]}};
                                const auto projection = render::project_original_weapon_mesh_mode1(mesh->vertices, transform);
                                std::optional<render::NativeVisibilityRuns> cover;
                                std::int32_t cover_top = 0;
                                bool can_draw = static_cast<bool>(projection);
                                if (projection && course.visibility) {
                                    const auto left = screen[0] + projection->bounds_origin[0] / 2;
                                    cover_top = screen[1] + projection->bounds_origin[1];
                                    std::int32_t right = left, bottom = cover_top;
                                    for (const auto& vertex : projection->vertices) {
                                        right = std::max(right, left + (vertex[0] >> 17) + 2);
                                        bottom = std::max(bottom, cover_top + (vertex[1] >> 16) + 1);
                                    }
                                    const auto built = render::build_native_visibility_runs(
                                        course.visibility->grid(), {left, cover_top, right, bottom},
                                        course.camera[0], course.camera[1]);
                                    if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                                    else can_draw = false;
                                }
                                if (can_draw) {
                                    const auto depth = shot_depth(rendered_shot);
                                    deferred_meshes.push_back({mesh->vertices, mesh->faces,
                                        transform, orientation, captured_a1_light, screen, std::move(cover),
                                        cover_top, static_cast<std::uint16_t>(rendered_shot.layer == 0 ? 6U : 4U),
                                        body_depth && depth && depth.point.depth > body_depth.point.depth,
                                        depth ? depth.point.depth : 0});
                                    continue;
                                }
                            }
                        }
                        if (rendered_shot.weapon_id == 2 && plasma_sprite_bank) {
                            if (composite_weapon_sprite(*plasma_sprite_bank, 0U, rendered_shot)) continue;
                        }
                        if (rendered_shot.weapon_id == 7 && quantum_sprite_bank) {
                            const auto frame = render::original_quantum_sprite_frame(rendered_shot.lifetime);
                            if (frame) {
                                if (composite_weapon_sprite(*quantum_sprite_bank, *frame, rendered_shot)) continue;
                            }
                        }
                        // Subtype-1 descriptor with one frame: frame = (lifetime / 4) % 1 = 0.
                        if (rendered_shot.weapon_id == 9 && fragment_sprite_bank) {
                            if (composite_weapon_sprite(*fragment_sprite_bank, 0U, rendered_shot)) continue;
                        }
                        const auto quad_palette = render::original_weapon_quad_palette(rendered_shot.weapon_id);
                        if (quad_palette) {
                            if (weapon_lookup) {
                                const auto projected = render::project_original_race_world_point(
                                    {shot.position.x, shot.position.y, shot.position.z},
                                    original_camera_matrix, course_camera_offsets());
                                if (projected) {
                                    const std::array<std::int32_t, 2U> origin{{
                                        (*projected)[0] - course.camera[0],
                                        (*projected)[1] - course.camera[1]}};
                                    const auto quad = render::prepare_original_laser_quad(
                                        shot.direction, original_camera_matrix, origin);
                                    if (quad) {
                                        auto left = (*quad)[0].x_16_16 >> 16, right = left;
                                        auto top = static_cast<int>((*quad)[0].y), bottom = top;
                                        for (const auto& vertex : *quad) {
                                            left = std::min(left, vertex.x_16_16 >> 16);
                                            right = std::max(right, vertex.x_16_16 >> 16);
                                            top = std::min(top, static_cast<int>(vertex.y));
                                            bottom = std::max(bottom, static_cast<int>(vertex.y));
                                        }
                                        const int width = static_cast<int>(course.raster.width);
                                        const int height = static_cast<int>(course.raster.height);
                                        std::vector<std::uint8_t> hidden;
                                        if (course.visibility && left < right && top < bottom) {
                                            const auto built = render::build_native_visibility_runs(
                                                course.visibility->grid(), {left, top, right + 2, bottom + 1},
                                                course.camera[0], course.camera[1]);
                                            if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) {
                                                hidden.resize(static_cast<std::size_t>(width) * height);
                                                const std::uint16_t mask = rendered_shot.layer == 0 ? 6U : 4U;
                                                for (int y = std::max(0, top); y < std::min(height, bottom); ++y)
                                                    for (int x = std::max(0, left); x < std::min(width, right + 1); ++x)
                                                        hidden[static_cast<std::size_t>(y) * width + x] =
                                                            !render::native_weapon_pixel_visible(*runs, top, x, y, mask);
                                            }
                                        }
                                        const auto depth = shot_depth(rendered_shot);
                                        if (body_depth && depth && depth.point.depth > body_depth.point.depth) {
                                            deferred_quads.push_back({width, height, *quad, *weapon_lookup,
                                                weapon_palettes[*quad_palette], std::move(hidden)});
                                            continue;
                                        }
                                        if (render::rasterize_original_weapon_visual_unoccluded(
                                                composited_raster_pixels, width, height, *quad,
                                                *weapon_lookup, weapon_palettes[*quad_palette], hidden)) continue;
                                    }
                                }
                            }
                            if (rendered_shot.weapon_id == 4) {
                                render::draw_approximate_laser(
                                    composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                                    static_cast<std::int32_t>(course.raster.height), shot.position, shot.direction,
                                    original_camera_matrix, course_camera_offsets(), course.camera);
                                continue;
                            }
                        }
                        // Machine gun (weapon 0): the original subtype-3 line draw
                        // (FUN_00437750 -> FUN_004377a0/FUN_004379a0). The tail is the float32
                        // V = P - 0.025 D S of producer 0x41203c; both ends use the Original's
                        // projection operand order (FUN_00423910 / FUN_00423a20), relative to
                        // the course camera origin, as the marker is.
                        if (rendered_shot.weapon_id == 0) {
                            const std::array<float, 3U> head_point{shot.position.x, shot.position.y,
                                                                   shot.position.z};
                            const auto tail_point = render::original_tracer_tail_point(
                                head_point, {shot.direction.x, shot.direction.y, shot.direction.z},
                                shot.speed);
                            const auto head = render::original_tracer_screen_point(
                                head_point, original_camera_matrix, course_camera_offsets());
                            const auto tail = render::original_tracer_screen_point(
                                tail_point, original_camera_matrix, course_camera_offsets());
                            if (head && tail) {
                                // Endpoint order is the captured one: P1 is the head (object
                                // +0x44/+0x48), P2 the tail (+0x3c/+0x40). Swapping them changes
                                // 46 pixels per captured call (LASER evidence, pass V5).
                                render::OriginalTracerLine line{};
                                line.p1_x = (*head)[0] - course.camera[0];
                                line.p1_y = (*head)[1] - course.camera[1];
                                line.p2_x = (*tail)[0] - course.camera[0];
                                line.p2_y = (*tail)[1] - course.camera[1];
                                line.layer = static_cast<std::uint8_t>(rendered_shot.layer);
                                // RGB565 channel masks of the Original's 565 tracer format.
                                line.mask_r = 0xF800U;
                                line.mask_g = 0x07E0U;
                                line.mask_b = 0x001FU;
                                line = render::make_original_tracer_format(
                                    line, 0x00FFF080U, 5U, 11U, 6U, 5U, 5U, 0U);
                                render::draw_original_tracer_line(
                                    composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                                    static_cast<std::int32_t>(course.raster.width),
                                    static_cast<std::int32_t>(course.raster.height), 0, line);
                                continue;
                            }
                        }
                        const auto projected = render::project_original_race_world_point(
                            {shot.position.x, shot.position.y, shot.position.z},
                            original_camera_matrix, course_camera_offsets());
                        if (!projected) continue;
                        const int px = (*projected)[0] - course.camera[0];
                        const int py = (*projected)[1] - course.camera[1];
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                const int x = px + dx, y = py + dy;
                                if (x >= 0 && y >= 0 && x < static_cast<int>(course.raster.width) &&
                                    y < static_cast<int>(course.raster.height))
                                    composited_raster_pixels[static_cast<std::size_t>(y) * course.raster.width + x] = 0xffffU;
                            }
                        }
                    }
                    renderer.replace_race_weapon_quads(std::move(deferred_quads));
                    renderer.replace_race_weapon_meshes(std::move(deferred_meshes));
                    // Rear objects use the decoded DAT 357 BM15 banks when available
                    // (0=mine, 1=oil, 2=glue, 3=EMP mine, 4=cluster mine), falling
                    // back to a 3x3 marker only when DAT 357 is unavailable.
                    // The original draws them as type-1 scene sprites through the
                    // blitter whose layer mask applies the course visibility runs
                    // (layer byte 0 gives mask 6, MCR-13 pass V6). Every captured
                    // ground item carries layer 0 (pool +0x15), so the native path
                    // uses the same runs as the Plasma and Quantumtorpedo sprites.
                    const auto composite_rear_sprite = [&](const formats::Bm15SpriteBank& bank,
                            std::size_t frame_index, float wx, float wy, float wz) {
                        if (bank.frames.empty()) return;
                        const auto& sprite = bank.frames[frame_index % bank.frames.size()];
                        const auto projected = render::project_original_race_world_point(
                            {wx, wy, wz}, original_camera_matrix, course_camera_offsets());
                        if (!projected) return;
                        const int left = (*projected)[0] - course.camera[0] + sprite.x_offset;
                        const int top = (*projected)[1] - course.camera[1] + sprite.y_offset;
                        std::optional<render::NativeVisibilityRuns> cover;
                        if (course.visibility) {
                            const auto built = render::build_native_visibility_runs(
                                course.visibility->grid(), {left, top, left + sprite.width, top + sprite.height},
                                course.camera[0], course.camera[1]);
                            if (const auto* runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
                        }
                        (void)render::composite_original_weapon_sprite(
                            composited_raster_pixels, static_cast<std::int32_t>(course.raster.width),
                            static_cast<std::int32_t>(course.raster.height), sprite, bank.palette,
                            left, top, 0U, cover ? &*cover : nullptr);
                    };
                    for (std::size_t mine_idx = 0U; mine_idx < fun_rear_mines.size(); ++mine_idx) {
                        const auto& mine = fun_rear_mines[mine_idx];
                        if (mine.definition >= 0 &&
                            static_cast<std::size_t>(mine.definition) < rear_object_sprite_banks.size() &&
                            rear_object_sprite_banks[static_cast<std::size_t>(mine.definition)]) {
                            const auto& bank = *rear_object_sprite_banks[static_cast<std::size_t>(mine.definition)];
                            const std::size_t frame = mine.animation_frame;
                            composite_rear_sprite(bank, frame, mine.x, mine.y, mine.z);
                            continue;
                        }
                        const auto projected = render::project_original_race_world_point(
                            {mine.x, mine.y, mine.z}, original_camera_matrix, course_camera_offsets());
                        if (!projected) continue;
                        const int px = (*projected)[0] - course.camera[0];
                        const int py = (*projected)[1] - course.camera[1];
                        for (int dy = -1; dy <= 1; ++dy)
                            for (int dx = -1; dx <= 1; ++dx) {
                                const int x = px + dx, y = py + dy;
                                if (x >= 0 && y >= 0 && x < static_cast<int>(course.raster.width) &&
                                    y < static_cast<int>(course.raster.height))
                                    composited_raster_pixels[static_cast<std::size_t>(y) * course.raster.width + x] =
                                        mine.definition == 0 ? 0xf800U : mine.definition == 1 ? 0x4208U :
                                        mine.definition == 2 ? 0x07e0U : 0xf81fU;
                            }
                    }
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
                    sprites.ordinal_suffixes = hud_ordinal_suffixes;
                    sprites.false_start_banner = hud_false_start_banner;
                    sprites.wrong_way_banner = hud_wrong_way_banner;
                    sprites.colon = hud_colon;
                    sprites.status_strip = hud_status_strip;
                    sprites.health_frames = hud_health_frames;
                    sprites.big_digits = hud_big_digits;
                    sprites.small_digits = hud_small_digits;
                    render::TimeTrialHudState hud_state;
                    hud_state.lap = hud_lap;
                    hud_state.time_centis = hud_time_centis;
                    hud_state.best_centis = record_centis;
                    hud_state.time_trial_details_visible = options.time_trial;
                    if (versus_session && versus_player_rank < versus_scene_for_driver.size()) {
                        hud_state.ordinal_place = versus_player_rank;
                        hud_state.ordinal_color565 = render::versus_rank_color565(
                            versus_player_rank, versus_scene_for_driver.size());
                    }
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
                    const auto marker = formats::course_minimap_marker_pixel(
                        active_state.pos_x, active_state.pos_y,
                        course.payload.minimap_world_scale());
                    hud_state.marker_x = marker.x;
                    hud_state.marker_y = marker.y;
                    // FUN_0043c390 skips the marker of a destroyed driver
                    // (+0x795 == 0, 0x43d1bb..0x43d1c3).
                    hud_state.marker_visible = hud_minimap.has_value() &&
                        !hud_display_destroyed && !versus_session;
                    if (std::getenv("MCR_DEBUG_MINIMAP_MARKER") != nullptr) {
                        std::cout << "marker tick=" << active_state.tick
                                  << " x=" << marker.x << " y=" << marker.y
                                  << " pos=" << active_state.pos_x << ','
                                  << active_state.pos_y << '\n';
                    }
                    hud_state.wrong_way_banner_visible = hud_wrong_way_banner_visible;
                    hud_state.false_start_banner_visible =
                        hud_false_start_banner_visible;
                    render::draw_time_trial_hud(full_frame_pixels, full_width,
                                                full_height, sprites, hud_state,
                                                hud_minimap ? &*hud_minimap : nullptr);
                    if (versus_session) {
                        if (fun_hud_weapon_icons)
                            render::hud_draw_fun_front_equipment(
                                full_frame_pixels, full_width, full_height,
                                *fun_hud_weapon_icons, fun_hud_ammo_frames,
                                fun_hud_weapon_ids, fun_hud_ammo);
                        if (fun_hud_rear_icons)
                            render::hud_draw_fun_rear_equipment(
                                full_frame_pixels, full_width, full_height,
                                *fun_hud_rear_icons, fun_hud_ammo_frames,
                                fun_hud_rear_id, fun_hud_rear_ammo);
                        if (fun_hud_extra_icons)
                            render::hud_draw_fun_extra_equipment(
                                full_frame_pixels, full_width, full_height,
                                *fun_hud_extra_icons, fun_hud_ammo_frames,
                                fun_hud_extra_id, fun_hud_extra_ammo);
                    }
                    if (versus_session && hud_minimap) {
                        for (const auto& driver : versus_car_states) {
                            if (!driver.car_active) continue;
                            const auto marker = formats::course_minimap_marker_pixel(
                                driver.pos_x, driver.pos_y,
                                course.payload.minimap_world_scale());
                            render::hud_draw_minimap_marker(
                                full_frame_pixels, full_width, full_height,
                                marker.x, marker.y);
                        }
                    }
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
                // Frontend dialogs use a 640x480 canvas. Unlike Time Trial,
                // the sandbox has no HUD yet, so pad its 460-line race view.
                if (options.sandbox_course && options.frontend_session &&
                    upload_width == 640U && upload_height == 460U) {
                    full_frame_pixels.assign(640U * 480U, 0U);
                    std::copy(composited_raster_pixels.begin(),
                              composited_raster_pixels.end(), full_frame_pixels.begin());
                    if (frontend_pause_font && std::getenv("MCR_DEBUG_FUN_HUD")) {
                        render::FrontendCanvas hud_canvas;
                        std::copy(full_frame_pixels.begin(), full_frame_pixels.end(),
                                  hud_canvas.pixels().begin());
                        auto status = fun_hud_text;
                        if (fun_ground_flag || (fun_flag_carried && fun_capture_mode && fun_capture_line)) {
                            const double target_x = fun_ground_flag ? fun_ground_flag->position.x
                                : (fun_capture_line->start.x + fun_capture_line->end.x) * 0.5;
                            const double target_y = fun_ground_flag ? fun_ground_flag->position.y
                                : (fun_capture_line->start.y + fun_capture_line->end.y) * 0.5;
                            const double dx = target_x - active_state.pos_x;
                            const double dy = target_y - active_state.pos_y;
                            const double forward = dx * std::cos(active_state.yaw) + dy * std::sin(active_state.yaw);
                            const double side = -dx * std::sin(active_state.yaw) + dy * std::cos(active_state.yaw);
                            const char* direction = std::abs(forward) >= std::abs(side)
                                ? (forward >= 0 ? "AHEAD" : "BEHIND")
                                : (side >= 0 ? "LEFT" : "RIGHT");
                            status += " " + std::to_string(static_cast<int>(std::hypot(dx, dy))) +
                                      " " + direction;
                        }
                        hud_canvas.text(*frontend_pause_font, status, 6, 462, 0xffffU);
                        std::copy(hud_canvas.pixels().begin(), hud_canvas.pixels().end(),
                                  full_frame_pixels.begin());
                    }
                    if (hud_minimap) {
                        render::hud_draw_minimap(full_frame_pixels, 640U, 480U, 0, -1, *hud_minimap);
                        if (active_state.car_active) {
                            const auto marker = formats::course_minimap_marker_pixel(
                                active_state.pos_x, active_state.pos_y,
                                course.payload.minimap_world_scale());
                            render::hud_draw_minimap_marker(full_frame_pixels, 640U, 480U, marker.x, marker.y);
                        }
                        if (fun_ground_flag || (fun_flag_carried && frontend_record &&
                                                frontend_record->fun_session &&
                                                frontend_record->fun_session->mode != simulation::FunMode::deathmatch)) {
                            const double fx = fun_ground_flag ? fun_ground_flag->position.x : active_state.pos_x;
                            const double fy = fun_ground_flag ? fun_ground_flag->position.y : active_state.pos_y;
                            const auto flag_marker = formats::course_minimap_marker_pixel(
                                fx, fy, course.payload.minimap_world_scale());
                            render::hud_draw_minimap_flag_marker(
                                full_frame_pixels, 640U, 480U, flag_marker.x, flag_marker.y);
                        }
                    }
                    if (frontend_record && frontend_record->fun_session &&
                        frontend_record->fun_session->participants == 1U &&
                        hud_big_digits[1] && fun_first_suffix)
                        render::hud_draw_fun_solo_rank(full_frame_pixels, 640U, 480U,
                                                       *hud_big_digits[1], *fun_first_suffix);
                    if (hud_status_strip)
                        render::hud_draw_status_strip(full_frame_pixels, 640U, 480U, *hud_status_strip);
                    if (fun_hud_weapon_icons)
                        render::hud_draw_fun_front_equipment(full_frame_pixels, 640U, 480U,
                            *fun_hud_weapon_icons, fun_hud_ammo_frames, fun_hud_weapon_ids, fun_hud_ammo);
                    if (fun_hud_rear_icons)
                        render::hud_draw_fun_rear_equipment(full_frame_pixels, 640U, 480U,
                            *fun_hud_rear_icons, fun_hud_ammo_frames, fun_hud_rear_id, fun_hud_rear_ammo);
                    if (fun_hud_extra_icons)
                        render::hud_draw_fun_extra_equipment(full_frame_pixels, 640U, 480U,
                            *fun_hud_extra_icons, fun_hud_ammo_frames, fun_hud_extra_id, fun_hud_extra_ammo);
                    render::hud_draw_status_health(full_frame_pixels, 640U, 480U, hud_health_frames,
                        static_cast<int>(active_state.current_health), static_cast<int>(orig_params.max_health));
                    const bool keep_flag_mode = frontend_record && frontend_record->fun_session &&
                        frontend_record->fun_session->mode == simulation::FunMode::keep_flag;
                    render::hud_draw_fun_score(full_frame_pixels, 640U, 480U, fun_pts_label,
                                               fun_dot_sprite, hud_small_digits, fun_hud_score,
                                               keep_flag_mode);
                    // FUN_0043be10 (0x43c0d8..0x43c0df): 1-player Fun timer at (500, 44).
                    if (fun_hud_remaining_centis)
                        render::hud_draw_timer(full_frame_pixels, 640U, 480U, 500, 44,
                            *fun_hud_remaining_centis, hud_small_digits, hud_colon);
                    const render::FunBannerSprites banner_sprites{
                        fun_attack_bonus_banner, fun_combo_x_sprite,
                        fun_armor_banner, fun_ammo_banner, hud_small_digits};
                    render::hud_draw_fun_banners(
                        full_frame_pixels, 640U, 480U, banner_sprites, fun_banners);
                    if (std::getenv("MCR_QA_CAPTURE_PRE_HUD") != nullptr) {
                        // Restore the pre-HUD race canvas for differential capture.
                        std::fill(full_frame_pixels.begin(), full_frame_pixels.end(), 0U);
                        std::copy(composited_raster_pixels.begin(),
                                  composited_raster_pixels.end(), full_frame_pixels.begin());
                    }
                    upload_height = 480U;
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
            std::array<double, 2U> airborne_anchor = captured_vehicle_anchor;
            if (const auto subject = camera_subject_origins(active_state)) {
                // The camera follows the target, so the local car is offset by
                // the difference between its own camera origin and the target's.
                airborne_anchor[0] += static_cast<double>((*subject).second[0] - (*subject).first[0]);
                airborne_anchor[1] += static_cast<double>((*subject).second[1] - (*subject).first[1]);
            }
            const auto projection_start = std::chrono::steady_clock::now();
            // Original AsphaltDuell.exe FUN_0040bb80 (0x40bba3) -> 0x423fe5:
            // visual steer byte is quantized with kSlideYawMultiplier (1.3f) and pi,
            // then reconstructed with 2*pi/256, giving an amplification factor
            // of 2.0 / 1.3 (~1.538x) for visual front wheel steering during drift/turn.
            const double visual_wheel_spin = render::original_visual_wheel_angle(active_state.wheel_spin, 2.0);
            const double visual_wheel_steer = render::original_visual_wheel_angle(active_state.visual_steer_angle, 1.3F);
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
                render::original_render_angle(visual_heading),
                visual_wheel_steer, visual_wheel_spin,
                captured_a1_face_orientation_matrix(), captured_a1_light,
                render::original_render_angle(active_state.pitch),
                render::original_render_angle(visual_roll), sample_rows);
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
            if (!apply_race_viewport(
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
                const int centre_x = bounds.x_origin + bounds.width / 4;
                // Bounds height is in sample rows.
                const int rows_height = bounds.height / sample_rows;
                const int centre_y = bounds.y_origin + rows_height / 2;
                hud_arrow_x = static_cast<double>(centre_x);
                hud_arrow_y = static_cast<double>(centre_y);
                hud_arrow_angle = 0.0;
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
                auto visibility_result = render::build_native_visibility_runs(
                    course.visibility->grid(),
                    {bounds.x_origin, bounds.y_origin,
                     bounds.x_origin + bounds.width / 2,
                     bounds.y_origin + rows_height},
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
                // FUN_00423c50 reads the body's per-object span flag after the
                // body pass. Prepare the marker here; render_frame evaluates
                // the native equivalent after visibility-masked body spans
                // have been rasterized.
                hud_arrow_position_valid = hud_active &&
                    frame.race_projection_preview;
            }
            scene_profile.visibility_nanoseconds +=
                elapsed_nanoseconds(visibility_start);

            const auto shadow_start = std::chrono::steady_clock::now();
            const auto shadow_pose = render::original_race_shadow_pose(
                active_state.pitch, active_state.target_pitch,
                active_state.roll, active_state.target_roll,
                active_state.pos_z, active_state.forward_z,
                orig_params.model_contact_anchors
                    ? orig_params.model_contact_anchors->center_offset
                    : 0.0F,
                active_state.ground_z);
            const auto shadow = render::project_native_race_ground_shadow(
                vehicle.payload,
                *vehicle.mesh.native_wheels,
                captured_a1_main_matrix(),
                vehicle.prepared_race_body_source->z_alignment_reference,
                render::original_render_angle(visual_heading),
                shadow_pose.pitch,
                shadow_pose.roll,
                shadow_pose.height_above_ground,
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
                    shadow_vis_mask,
                    // FUN_0044c953 loads metadata word 39 as the course color;
                    // Fun modes honor the profile's shadow setting (Time Trial forces alpha).
                    options.sandbox_course && !options.realistic_car_shadow
                        ? std::optional{render::original_flat_ground_shadow_rgb565(
                              course.payload.metadata_words[39U])}
                        : std::nullopt)) {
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

            // Wheel smoke uses the unsorted pass; projectile smoke joins the
            // depth-sorted type-2 scene list (0x42437c..0x4243c4).
            std::vector<render::NativeSmokeRibbonQuad> smoke_quads;
            std::vector<render::NativeSortedSmoke> sorted_smoke;
            const auto smoke_offsets = course_camera_offsets();
            const render::AffineQueueProjection smoke_queue_projection{
                {original_camera_matrix[0], original_camera_matrix[1], original_camera_matrix[2]},
                original_camera_matrix[3],
                {original_camera_matrix[4], original_camera_matrix[5], original_camera_matrix[6]},
                original_camera_matrix[7], smoke_offsets[0], smoke_offsets[1]};
            const auto body_coordinate = [original_camera_center](double pos, double forward) {
                return static_cast<float>(static_cast<double>(static_cast<float>(pos)) -
                    static_cast<double>(static_cast<float>(forward)) * original_camera_center);
            };
            const auto body_depth = render::project_affine_queue_point_bounded(smoke_queue_projection,
                {body_coordinate(active_state.pos_x, active_state.forward_x),
                 body_coordinate(active_state.pos_y, active_state.forward_y),
                 body_coordinate(active_state.pos_z, active_state.forward_z)});
            std::optional<std::int32_t> smoke_target_depth;
            if (qa_target_view && qa_target_view->car_active) {
                const auto& target = *qa_target_view;
                const auto depth = render::project_affine_queue_point_bounded(smoke_queue_projection,
                    {body_coordinate(target.pos_x, target.forward_x),
                     body_coordinate(target.pos_y, target.forward_y),
                     body_coordinate(target.pos_z, target.forward_z)});
                if (depth) smoke_target_depth = depth.point.depth;
            }
            const auto smoke_positions = active_smoke_pool.scene_sort_positions();
            const std::optional<render::NativeVisibilityGrid> smoke_visibility_grid =
                course.visibility ? std::optional<render::NativeVisibilityGrid>(
                                        course.visibility->grid())
                                  : std::nullopt;
            // The drive loop passes its shared pool here. RaceDrivers reserves
            // four wheel emitters per roster entry, so opponent tire trails use
            // this same ribbon path; their body-relative scene order is open.
            // FUN_00424610 prepends type-2 nodes to the +0x1ac08 list
            // (0x42473f..0x424748), so the wheel trails draw 3, 2, 1, 0.
            for (std::size_t wheel = simulation::OriginalSmokePool::kEmitterCount;
                 wheel-- > 0U;) {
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
                if (wheel >= active_smoke_pool.reserved_emitters() && smoke_positions[wheel]) {
                    const auto& position = *smoke_positions[wheel];
                    const auto depth = render::project_affine_queue_point_bounded(
                        smoke_queue_projection, {position[0], position[1], position[2]});
                    if (depth && body_depth) {
                        // FUN_00423a20 adds 10000 to every projected type-2 key.
                        const auto key = render::original_biased_scene_depth(depth.point.depth);
                        sorted_smoke.push_back({std::move(wheel_quads), key,
                            render::effect_vehicle_draw_phase(key, body_depth.point.depth,
                                                              smoke_target_depth)});
                        continue;
                    }
                }
                smoke_quads.insert(smoke_quads.end(), std::make_move_iterator(wheel_quads.begin()),
                                   std::make_move_iterator(wheel_quads.end()));
            }
            renderer.replace_race_sorted_smoke(std::move(sorted_smoke));
            if (smoke_quads.empty()) {
                renderer.clear_race_smoke_ribbons();
            } else {
                renderer.replace_race_smoke_ribbons(std::move(smoke_quads));
            }
            update_ghost_car();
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
                orig_params = make_vehicle_parameters();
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
        const auto render_frame = [&](std::uint64_t rendered_tick,
                                      bool present_frame = true) {
            fit_frame_to_window();
            update_versus_opponents();
            renderer.draw(camera, frame);
            if (hud_arrow_position_valid && active_race_projection) {
                const auto vehicle_pixels =
                    renderer.read_geometry_coverage_pixels(
                        static_cast<int>(course.raster.width),
                        static_cast<int>(course.raster.height));
                const auto vehicle_spans =
                    renderer.read_visible_geometry_span_count(
                        static_cast<int>(course.raster.width),
                        static_cast<int>(course.raster.height));
                const auto anchor_x = static_cast<int>(std::lround(hud_arrow_x));
                const auto anchor_y = static_cast<int>(std::lround(hud_arrow_y));
                const bool anchor_visible =
                    render::hidden_vehicle_arrow_anchor_visible(
                        anchor_x, anchor_y,
                        static_cast<int>(course.raster.width),
                        static_cast<int>(course.raster.height));
                const bool view_flag =
                    render::hidden_vehicle_arrow_should_draw(
                        vehicle_spans, anchor_visible,
                        hud_explosion_age >= 0);
                hud_arrow_previous_view_flag = view_flag;
                render::hidden_vehicle_arrow_update_pose_cache(
                    hud_arrow_cached_pose, hud_arrow_x, hud_arrow_y,
                    hud_arrow_angle, view_flag, hud_arrow_alpha);
                const double draw_x = hud_arrow_cached_pose.valid
                    ? hud_arrow_cached_pose.center_x : hud_arrow_x;
                const double draw_y = hud_arrow_cached_pose.valid
                    ? hud_arrow_cached_pose.center_y : hud_arrow_y;
                const double draw_heading = hud_arrow_cached_pose.valid
                    ? hud_arrow_cached_pose.heading : hud_arrow_angle;
                const int draw_anchor_x =
                    static_cast<int>(std::lround(draw_x));
                const int draw_anchor_y =
                    static_cast<int>(std::lround(draw_y));
                const bool draw_anchor_visible =
                    render::hidden_vehicle_arrow_anchor_visible(
                        draw_anchor_x, draw_anchor_y,
                        static_cast<int>(course.raster.width),
                        static_cast<int>(course.raster.height));
                hud_arrow_visible =
                    hud_arrow_alpha > 0 && draw_anchor_visible;
                if (hud_arrow_visible && std::getenv("MCR_QA_CAPTURE_PRE_HUD") == nullptr) {
                    const std::size_t overlay_width = course.raster.width;
                    const std::size_t overlay_height =
                        hud_active && course.raster.width == 640U
                            ? 480U : course.raster.height;
                    std::vector<std::uint16_t> overlay(
                        overlay_width * overlay_height, 0U);
                    render::hud_draw_hidden_vehicle_arrow(
                        overlay, overlay_width, overlay_height,
                        draw_x, draw_y, draw_heading);
                    renderer.draw_screen_overlay_rgb565_alpha(
                        overlay_width, overlay_height, overlay,
                        static_cast<std::uint16_t>(hud_arrow_alpha));
                }
                if (std::getenv("MCR_DEBUG_ARROW_DUMP") != nullptr) {
                    std::cout << "arrow tick=" << rendered_tick
                              << " visible=" << (hud_arrow_visible ? 1 : 0)
                              << " view_flag=" << (view_flag ? 1 : 0)
                              << " alpha=" << hud_arrow_alpha
                              << " vehicle_pixels=" << vehicle_pixels
                              << " vehicle_spans=" << vehicle_spans
                              << " anchor=" << draw_anchor_x << ','
                              << draw_anchor_y
                              << " anchor_visible="
                              << (draw_anchor_visible ? 1 : 0)
                              << " angle=" << draw_heading
                              << '\n';
                }
            }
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
            if (present_frame) renderer.present();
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
            original_callbacks.on_versus = [&](const simulation::RaceDrivers& race) {
                if (race.size() < 1U || race.size() > 8U)
                    throw std::runtime_error("unsupported native Versus roster size");
                versus_player_rank = race.rank(0U);
                if (!versus_render_scenes_ready) {
                    versus_scene_for_driver.assign(race.size(), 0U);
                    for (std::size_t i = 1U; i < race.size(); ++i) {
                        const auto model = race.model(i);
                        const auto paint = static_cast<std::int32_t>(race.paint(i));
                        auto existing = std::find_if(
                            versus_vehicle_scenes.begin(), versus_vehicle_scenes.end(),
                            [&](const LoadedVehicle& candidate) {
                                return candidate.model == model &&
                                       candidate.variant == paint;
                            });
                        if (existing == versus_vehicle_scenes.end()) {
                            versus_vehicle_scenes.push_back(load_vehicle(
                                dat_file, index, model, paint, wheel_texture));
                            existing = std::prev(versus_vehicle_scenes.end());
                        }
                        if (!existing->mesh.native_wheels ||
                            !existing->prepared_race_body_source)
                            throw std::runtime_error(
                                "Versus opponent DAT model lacks mode-1 race geometry");
                        versus_scene_for_driver[i] = static_cast<std::size_t>(
                            std::distance(versus_vehicle_scenes.begin(), existing));
                    }
                    std::vector<render::NativeRaceOpponentScene> scenes;
                    scenes.reserve(versus_vehicle_scenes.size());
                    for (const auto& loaded : versus_vehicle_scenes)
                        scenes.push_back({&loaded.mesh, &loaded.material});
                    renderer.replace_race_opponent_scenes(scenes);
                    versus_render_scenes_ready = true;
                }
                versus_car_states.clear();
                versus_car_parameters.clear();
                versus_car_states.reserve(race.size());
                versus_car_parameters.reserve(race.size());
                for (std::size_t i = 0U; i < race.size(); ++i) {
                    versus_car_states.push_back(race.car(i));
                    versus_car_parameters.push_back(race.parameters(i));
                }
                const auto& player_inventory = race.inventory(0U);
                for (std::size_t i = 0U; i < fun_hud_ammo.size(); ++i)
                    fun_hud_ammo[i] = player_inventory.front[i].remaining;
                fun_hud_rear_ammo = player_inventory.rear_remaining;
                fun_hud_extra_ammo = player_inventory.extra_remaining;
                update_versus_opponents();
            };
            original_callbacks.on_fun_score_event = [&](simulation::FunScoreEvent event, std::uint64_t tick) {
                play_sound(event == simulation::FunScoreEvent::capture
                               ? audio::SoundId::flag_capture
                               : audio::SoundId::keep_periodic, tick);
            };
            original_callbacks.on_fun_session = [&](const simulation::FunModeSession& fun) {
                fun_hud_score = fun.score(0);
                fun_banners.attack_bonus_ticks = fun.attack_bonus(0).ticks;
                fun_banners.attack_bonus_combo = fun.attack_bonus(0).combo;
                fun_audio_tick = fun.ticks();
                fun_hud_remaining_centis = fun.limit_kind() == simulation::FunLimitKind::minutes
                    ? std::optional<int>{std::max(0, fun.remaining_ticks()) * 100 / 120}
                    : std::nullopt;
                if (frontend_record != nullptr) frontend_record->fun_standings = fun.standings();
                const char* name = fun.mode() == simulation::FunMode::deathmatch
                    ? "DEATHMATCH" : fun.mode() == simulation::FunMode::capture_flag
                    ? "CAPTURE THE FLAG" : "KEEP THE FLAG";
                fun_hud_text = std::string(name) + "  SCORE " + std::to_string(fun.score(0));
                if (fun.limit_kind() == simulation::FunLimitKind::minutes) {
                    const int seconds = std::max(0, fun.remaining_ticks()) / 120;
                    fun_hud_text += "  TIME " + std::to_string(seconds / 60) + ":" +
                        (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
                } else {
                    fun_hud_text += " / " + std::to_string(fun.score_limit());
                }
                fun_flag_carried = fun.carrier().has_value();
                fun_capture_mode = fun.mode() == simulation::FunMode::capture_flag;
                if (fun.mode() != simulation::FunMode::deathmatch)
                    fun_hud_text += fun_flag_placement_failed ? "  FLAG UNAVAILABLE"
                        : fun_flag_carried && fun_capture_mode ? "  RETURN TO START"
                        : fun_flag_carried ? "  FLAG CARRIED" : "  FIND THE FLAG";
                else
                    fun_hud_text += "  COMBAT UNAVAILABLE";
            };
            original_callbacks.on_fun_world = [&](const simulation::FunFlagWorld& world) {
                fun_ground_flag = world.ground_flag();
                fun_flag_placement_failed = world.placement_failed();
            };
            original_callbacks.on_fun_refill = [&](const simulation::FunRefillWorld& world,
                                                   const simulation::FunRefillState& equipment,
                                                   const simulation::FunRefillWorld::Collected& collected,
                                                   std::span<const simulation::FunRefillPlacement> spawned) {
                fun_refill_items = world.objects();
                for (std::size_t i = 0; i < fun_hud_ammo.size(); ++i)
                    fun_hud_ammo[i] = equipment.front[i].remaining;
                fun_hud_rear_ammo = equipment.rear_remaining;
                fun_hud_extra_ammo = equipment.extra_remaining;
                if (fun_banners.armor_up_ticks > 0) --fun_banners.armor_up_ticks;
                if (fun_banners.ammo_up_ticks > 0) --fun_banners.ammo_up_ticks;
                simulation::CombatCueLog pickup_cues;
                // Contacts are emitted in shared object-dispatch order by on_fun_rear_mines.
                simulation::emit_refill_cues(&pickup_cues, {}, spawned, fun_audio_tick);
                play_cues(pickup_cues.events());
                for (std::size_t i = 0; i < collected.contacts.size(); ++i) {
                    if (i < collected.participants.size() && collected.participants[i] != 0U) continue;
                    if (collected.contacts[i].definition == 9U) fun_banners.armor_up_ticks = 180;
                    if (collected.contacts[i].definition == 10U) fun_banners.ammo_up_ticks = 180;
                }
            };
            original_callbacks.on_fun_refill_objects = [&](const simulation::FunRefillWorld& world) {
                fun_refill_items = world.objects();
            };
            original_callbacks.on_fun_laser_impacts = [&](std::span<const simulation::FunLaserImpactVisual> effects) {
                laser_impact_visuals.assign(effects.begin(), effects.end());
            };
            original_callbacks.on_fun_emp_impacts = [&](std::span<const simulation::FunEmpImpactVisual> effects) {
                emp_impact_visuals.assign(effects.begin(), effects.end());
            };
            original_callbacks.on_fun_qa_target = [&](const simulation::OriginalVehicleState& target,
                                                     const simulation::FunLowHealthLatch& latch) {
                qa_target_view = target;
                qa_target_low_health = latch;
            };
            original_callbacks.on_fun_low_health = [&](const simulation::OriginalVehicleState& state,
                                                       const simulation::FunLowHealthLatch& latch) {
                local_low_health_state = state;
                local_low_health = latch;
            };
            original_callbacks.on_fun_projectiles = [&](std::span<const simulation::FunFrontProjectileWorld::Shot> shots) {
                fun_projectile_shots.clear();
                for (const auto& shot : shots) fun_projectile_shots.push_back(shot);
            };
            original_callbacks.on_fun_combat_cues = [&](std::span<const simulation::CombatCueEvent> events) {
                play_cues(events);
            };
            original_callbacks.on_fun_jumpjet = [&](const simulation::OriginalVehicleState& state) {
                play_sound(audio::SoundId::jumpjet, state.tick ? state.tick - 1U : 0U,
                           std::nullopt, std::array{static_cast<float>(state.pos_x),
                                                    static_cast<float>(state.pos_y)});
            };
            original_callbacks.on_fun_empty_weapon = [&](const simulation::OriginalVehicleState& state) {
                play_sound(audio::SoundId::empty_weapon, fun_audio_tick,
                           std::nullopt, std::array{static_cast<float>(state.pos_x),
                                                    static_cast<float>(state.pos_y)});
            };
            original_callbacks.on_fun_rear_mines = [&](const simulation::FunRearMineWorld& world,
                const simulation::FunRearMineWorld::Update& update,
                const simulation::OriginalVehicleState& car) {
                fun_rear_mines = world.mines();
                // The race tick of this pass, the base the staged flag cue uses (state.tick - 1).
                // on_fun_session sets it only at reset, so it was stale for every later cue.
                fun_audio_tick = car.tick ? car.tick - 1U : 0U;
                if (versus_session) return; // RaceDrivers emits every placement in driver order.
                const std::optional<std::int32_t> placed_definition = update.mine_created && !world.mines().empty()
                    ? std::optional<std::int32_t>(world.mines().back().definition) : std::nullopt;
                simulation::CombatCueLog rear_cues;
                simulation::emit_rear_cues(&rear_cues, update, placed_definition,
                                           std::array{static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)},
                                           fun_audio_tick);
                play_cues(rear_cues.events());
            };
            original_callbacks.on_reset = [&] {
                laser_impact_visuals.clear();
                emp_impact_visuals.clear();
                qa_target_low_health.reset();
                local_low_health_state.reset();
                local_low_health.reset();
                fun_projectile_shots.clear();
                fun_rear_mines.clear();
                loop_controls.reset();
                fun_banners = {};
                loop_slots = {-1, -1, -1, -1};
                if (sound_backend) sound_backend->clear();
                placed = {};
                records.clear();
                hazard_loop.reset();
                hazard_slot = -1;
                tt_lap_count = 0;
                collision_sparks.clear();
                if (ghost_track) ghost_track->begin_race();
                ghost_race_steps = 0U;
                renderer.clear_race_ghost();
            };
            original_callbacks.on_step =
                [&](const simulation::OriginalVehicleState& state,
                    simulation::SkidMarkPool& marks) {
                    last_stepped_state = state;
                    listener = {static_cast<float>(state.pos_x),
                                static_cast<float>(state.pos_y)};
                    for (std::size_t slot = 0U; slot < placed.size(); ++slot) {
                        auto& voice = placed[slot];
                        if (!voice.active || !sound_backend) continue;
                        audio::AudioMixer::Parameters p;
                        p.gain = audio::original_race_voice_gain(
                            audio::original_attenuated_level(
                                voice.level, listener[0], listener[1],
                                voice.x, voice.y),
                            options.master_volume, true);
                        voice.active =
                            sound_backend->update(static_cast<int>(slot), p);
                    }
                    // The race tick counts every step since the race load,
                    // countdown included (`[+0x16d4]`).
                    if (ghost_track) {
                        ghost_track->record(
                            ghost_race_steps++,
                            simulation::encode_ghost_record(state, original_camera_center));
                    }
                    update_collision_sparks(state);
                    update_audio_loops(state, orig_params.nominal_speed);
                    const auto sound_tick = state.tick ? state.tick - 1U : 0U;
                    records.release_finished(sound_tick);
                    // FUN_0040c280: the hazard loop follows the car's alive flag and the cooldown copy.
                    const auto hazard_action = hazard_loop.observe(state.car_active, state.hazard_cooldown);
                    if (sound_backend && hazard_clip < sound_clips.size()) {
                        if (hazard_slot >= 0) {
                            // The loop is at the car, which is the listener (audio::race_hazard_loop).
                            const auto p = audio::race_hazard_loop(options.master_volume);
                            if (hazard_action == simulation::HazardLoopPresenter::Action::stop) {
                                sound_backend->stop(hazard_slot);
                                hazard_slot = -1;
                            } else if (!sound_backend->update(hazard_slot, p)) {
                                hazard_slot = -1;
                            }
                        } else if (hazard_action == simulation::HazardLoopPresenter::Action::start &&
                                   sound_clips[hazard_clip]) {
                            const auto p = audio::race_hazard_loop(options.master_volume);
                            hazard_slot = sound_backend->play(*sound_clips[hazard_clip], p);
                            if (hazard_slot >= 0)
                                placed[static_cast<std::size_t>(hazard_slot)] = {};
                        }
                    }
                    // FUN_0040c9f0: one positional key 362 record per tick while the lap index is below
                    // count - 1 (time trial with more than one lap). Index and count are inferred.
                    if (tt_lap_count > 1) {
                        simulation::CombatCueLog segment_cues;
                        simulation::emit_segment_tracked_cue(
                            &segment_cues, sound_tick,
                            std::array{static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)},
                            tt_segment_index, tt_lap_count);
                        play_cues(segment_cues.events());
                    }
                    if (state.fun_shield_block_position)
                        play_sound(audio::SoundId::shield_block, state.tick ? state.tick - 1U : 0U,
                                   std::nullopt, state.fun_shield_block_position);
                    if (state.barrier_sound_this_tick)
                        play_sound(audio::SoundId::barrier, state.tick ? state.tick - 1U : 0U,
                                   state.barrier_sound_level);
                    for (std::size_t i = 0; i < state.hazard_sound_count; ++i)
                        play_sound(state.hazard_sounds_this_tick[i], state.tick ? state.tick - 1U : 0U);
                    ingest_skid_emissions(state, marks, true);
                };
            original_callbacks.on_session =
                [&](const simulation::TimeTrialSession& session) {
                    for (const auto& event : session.sound_events())
                        play_sound(event.id, event.tick);
                    tt_segment_index = std::max<std::int32_t>(0, session.driver().laps_started);
                    tt_lap_count = session.config().laps;
                    hud_lamps = session.lamps();
                    hud_active = true;
                    hud_explosion_age = session.driver().explosion_age;
                    // The false-start message is independent of
                    // last_hud_event: FUN_0040d380 overwrites that with 7 on
                    // the destroyed pass, while the banner keeps blinking
                    // until the post-green respawn (measured windows in
                    // time_trial_hud.hpp).
                    hud_wrong_way_banner_visible = session.driver().wrong_way &&
                        render::false_start_banner_visible_for(session.countdown_timer() - 2);
                    hud_false_start_banner_visible =
                        session.driver().false_start &&
                        render::false_start_banner_visible_for(
                            // Race tick as sampled: the drawn frame is two
                            // behind the coordinator count. The exact edge
                            // tick was not sampled.
                            session.countdown_timer() - 2);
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
                        fireball_sprite.layer = hud_frozen_state.surface_material;
                        fireball_sprite.active = true;
                    }
                    if (session.driver().explosion_age < 0) {
                        fireball_sprite.active = false;
                    }
                    const bool canonical_a1_destruction =
                        course.resource_id == canonical_course_resource &&
                        vehicle.model == canonical_vehicle_model;
                    if (session.driver().explosion_age == 0 &&
                        canonical_a1_destruction &&
                        !canonical_destruction_active) {
                        canonical_destruction_rng = 0U;
                        const auto spawned =
                            render::spawn_canonical_destruction_burst(
                                canonical_destruction_particles,
                                canonical_destruction_rng,
                                {static_cast<float>(
                                     session.driver().destruction_x),
                                 static_cast<float>(
                                     session.driver().destruction_y),
                                 static_cast<float>(
                                     session.driver().destruction_z),
                                 static_cast<float>(session.driver()
                                                       .destruction_planar_vx),
                                 static_cast<float>(session.driver()
                                                       .destruction_planar_vy),
                                 static_cast<float>(session.driver()
                                                       .destruction_vz),
                                 0U});
                        canonical_destruction_ground_z =
                            static_cast<float>(last_stepped_state.ground_z);
                        canonical_destruction_integrated_age = 0;
                        canonical_destruction_active = true;
                        std::cout << "destruction_burst=canonical-a1 "
                                  << "active=" << spawned
                                  << " rng_state=0x" << std::hex
                                  << canonical_destruction_rng << std::dec
                                  << " seed=0\n";
                    } else if (session.driver().explosion_age > 0 &&
                               canonical_destruction_active) {
                        while (canonical_destruction_integrated_age <
                               session.driver().explosion_age) {
                            for (auto& particle :
                                 canonical_destruction_particles) {
                                render::advance_destruction_particle(
                                    particle,
                                    canonical_destruction_ground_z);
                            }
                            ++canonical_destruction_integrated_age;
                        }
                    }
                    if (session.driver().explosion_age < 0 &&
                        canonical_destruction_active) {
                        canonical_destruction_particles = {};
                        canonical_destruction_integrated_age = -1;
                        canonical_destruction_active = false;
                    }
                    if (session.driver().explosion_age == 0 &&
                        (std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr ||
                         std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr ||
                         std::getenv("MCR_DESTRUCTION_MESHES") != nullptr) &&
                        (particle_textures != std::nullopt ||
                         object_dump_ready ||
                         destruction_assets.has_value())) {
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
            std::uint64_t original_rendered_tick = 0U;
            original_callbacks.render =
                [&](const simulation::OriginalVehicleState& state,
                    const simulation::SkidMarkPool&) {
                    original_rendered_tick = state.tick;
                    // In an original capture with a large RENDER_STRIDE, only
                    // requested capture ticks call FUN_004215c0; its per-player
                    // view flag therefore stays latched between those draws.
                    // Match that cadence for focused differential captures so
                    // the recovered FUN_004201b0 alpha transition is compared
                    // at the same render points. Ordinary viewer runs render
                    // every frame and do not use this QA-only gate.
                    if (std::getenv("MCR_QA_RENDER_ONLY_CAPTURE_TICKS") !=
                            nullptr &&
                        !drive_captures.empty() &&
                        std::none_of(
                            drive_captures.begin(), drive_captures.end(),
                            [&](const DriveCaptureRequest& capture) {
                                return capture.tick == state.tick;
                            })) {
                        return;
                    }
                    render_frame(state.tick);
                };
            if (const char* directory = std::getenv("MCR_QA_RACE_CAPTURE_DIR")) {
                original_callbacks.on_qa_capture =
                    [&, directory = std::filesystem::path(directory)](
                        const simulation::OriginalVehicleState& state,
                        std::uint64_t race, std::uint64_t race_tick) {
                        render_frame(state.tick, false);
                        int width{};
                        int height{};
                        const auto rgba = renderer.read_rgba(width, height);
                        write_ppm(directory / ("race" + std::to_string(race) + "_" +
                                               std::to_string(race_tick) + ".ppm"),
                                  width, height, rgba);
                        if (std::getenv("MCR_QA_FUN_QUANTUM_OCCLUSION") != nullptr ||
                            std::getenv("MCR_QA_FUN_LASER_OCCLUSION") != nullptr ||
                            std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr ||
                            std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr) {
                            std::ofstream trace(directory / ("race" + std::to_string(race) + "_" +
                                               std::to_string(race_tick) + ".txt"));
                            trace << std::setprecision(17) << "tick=" << race_tick
                                  << " camera=" << course.camera[0] << ',' << course.camera[1]
                                  << " vehicle=" << state.pos_x << ',' << state.pos_y << ',' << state.pos_z
                                  << " yaw=" << state.yaw << " shots=" << fun_projectile_shots.size() << '\n';
                            for (const auto& shot : fun_projectile_shots) {
                                const auto p = render::project_original_race_world_point(
                                    {shot.motion.position.x, shot.motion.position.y, shot.motion.position.z},
                                    original_camera_matrix, course_camera_offsets());
                                trace << "weapon=" << shot.weapon_id << " lifetime=" << shot.lifetime
                                      << " layer=" << static_cast<int>(shot.layer)
                                      << " position=" << shot.motion.position.x << ',' << shot.motion.position.y
                                      << ',' << shot.motion.position.z
                                      << " direction=" << shot.motion.direction.x << ',' << shot.motion.direction.y
                                      << ',' << shot.motion.direction.z;
                                if (p) trace << " screen=" << (*p)[0] - course.camera[0]
                                             << ',' << (*p)[1] - course.camera[1];
                                trace << '\n';
                            }
                            if ((std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr ||
                                 std::getenv("MCR_QA_FUN_HOMING_MATCH") != nullptr ||
                                 std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr ||
                                 std::getenv("MCR_QA_FUN_STEEP_MISSILE") != nullptr) && qa_smoke_snapshot) {
                                std::ofstream smoke_trace(directory / ("race" + std::to_string(race) + "_" +
                                    std::to_string(race_tick) + "-smoke.txt"));
                                smoke_trace << std::setprecision(17) << "gate=" << qa_smoke_snapshot->cursor_gate() << '\n';
                                for (std::size_t emitter = 4U; emitter < 10U; ++emitter) {
                                    const auto trail = qa_smoke_snapshot->wheel_trail_puffs(emitter);
                                    for (const auto& puff : trail)
                                        smoke_trace << "emitter=" << emitter << " seq=" << puff.sequence
                                            << " life=" << puff.lifetime << " kind=" << unsigned(puff.kind)
                                            << " layer=" << unsigned(puff.layer) << " position=" << puff.x << ','
                                            << puff.y << ',' << puff.z << " direction=" << puff.dir_x << ','
                                            << puff.dir_y << '\n';
                                }
                            }
                            if (std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr) {
                                for (const auto& effect : emp_depth_trace)
                                    trace << "emp_draw=" << effect[0] << " depth=" << effect[1]
                                          << " vehicle_phase=" << effect[2] << '\n';
                                for (const auto& effect : emp_impact_visuals)
                                    trace << "emp_effect=" << unsigned(effect.effect_id)
                                          << " frame=" << unsigned(effect.frame)
                                          << " layer=" << unsigned(effect.layer)
                                          << " position=" << effect.position[0] << ',' << effect.position[1]
                                          << ',' << effect.position[2] << '\n';
                                for (const auto& effect : laser_impact_visuals)
                                    trace << "laser_impact_frame=" << unsigned(effect.frame)
                                          << " layer=" << unsigned(effect.layer)
                                          << " position=" << effect.position[0] << ',' << effect.position[1]
                                          << ',' << effect.position[2] << '\n';
                            }
                            if (std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr && qa_target_view) {
                                const auto& target = *qa_target_view;
                                trace << "target=" << target.pos_x << ',' << target.pos_y << ',' << target.pos_z
                                      << " forward=" << target.forward_x << ',' << target.forward_y
                                      << " health=" << target.current_health << " active=" << target.car_active
                                      << " respawn=" << target.respawn_timer << '\n';
                                if (qa_target_projection && std::getenv("MCR_QA_FUN_CAPTURE_PROJECTION") != nullptr) {
                                    const auto& projection = *qa_target_projection;
                                    trace << "target_projection=" << projection.bounds.x_origin << ','
                                          << projection.bounds.y_origin << ',' << projection.bounds.width << ','
                                          << projection.bounds.height << " rows=" << projection.vertical_samples << '\n';
                                    for (std::size_t i = 0; i < projection.vertices.size(); ++i) {
                                        const auto& vertex = projection.vertices[i];
                                        trace << "target_vertex=" << i << ',' << vertex.x_16_16 << ','
                                              << vertex.y << ',' << vertex.z_16_16 << '\n';
                                    }
                                }
                                trace << "target_orientation=" << target.yaw << ',' << target.pitch << ','
                                      << target.roll << " drift_roll="
                                      << simulation::original_vehicle_visual_drift_roll(target)
                                      << " steer=" << target.visual_steer_angle
                                      << " spin=" << target.wheel_spin << '\n';
                                if (qa_target_low_health) {
                                    trace << "plume_history_size=" << unsigned(target.low_health_emitter_history_size)
                                          << " cursor=" << qa_target_low_health->particle_cursor() << '\n';
                                    for (std::size_t slot = 0; slot < qa_target_low_health->particles().size(); ++slot) {
                                        const auto& item = qa_target_low_health->particles()[slot];
                                        if (!item.active || !item.velocity_known) continue;
                                        const auto position = simulation::original_low_health_particle_position(
                                            item.age, 120, 13, {}, item.velocity, target.low_health_emitter_history);
                                        if (!position) continue;
                                        const auto point = render::project_original_race_world_point(
                                            {position->position[0], position->position[1], position->position[2]},
                                            original_camera_matrix, course_camera_offsets());
                                        trace << "plume=" << slot << " age=" << item.age
                                              << " frame=" << unsigned(position->frame) << " layer=" << unsigned(item.layer)
                                              << " velocity=" << item.velocity[0] << ',' << item.velocity[1] << ',' << item.velocity[2]
                                              << " position=" << position->position[0] << ',' << position->position[1] << ',' << position->position[2];
                                        if (point) trace << " screen=" << (*point)[0] - course.camera[0] << ',' << (*point)[1] - course.camera[1];
                                        trace << '\n';
                                    }
                                }
                            }
                        }
                    };
            }
            original_callbacks.on_key_down =
                [&](SDL_Keycode key, bool context_change_allowed)
                    -> std::optional<app::OriginalVehicleDriveContext> {
                    if (!handle_context_key(key, context_change_allowed)) {
                        return std::nullopt;
                    }
                    return make_original_context();
                };
            if (options.frontend_session) {
                // The system pointer is never shown by the original.
                (void)SDL_HideCursor();
                original_callbacks.on_pause = [&]() {
                    render_frame(original_rendered_tick, false);
                    // Template 0x8F: initial focus on the default "Ok". Race
                    // audio is silent while the box is open; the finish box,
                    // unlike this one, leaves it playing.
                    if (sound_backend) sound_backend->suspend();
                    if (versus_session || (options.sandbox_course && frontend_record &&
                                           frontend_record->fun_session)) {
                        const auto choice = run_race_dialog(
                            renderer, render::fun_pause_box_buttons, 1,
                            capture_race_canvas(renderer),
                            [&](render::FrontendCanvas& canvas, int focused,
                                int pressed) {
                                render::draw_fun_pause_box(
                                    canvas, frontend_widgets->art(),
                                    *frontend_pause_font, focused, pressed);
                            }, frontend_widgets->pointer);
                        if (sound_backend) sound_backend->resume();
                        if (!choice) return app::NativeDrivePauseChoice::window_closed;
                        return *choice == 0 ? app::NativeDrivePauseChoice::cancel_race
                                            : app::NativeDrivePauseChoice::resume;
                    }
                    const auto choice = run_race_dialog(
                        renderer, render::pause_box_buttons, 2,
                        capture_race_canvas(renderer),
                        [&](render::FrontendCanvas& canvas, int focused,
                            int pressed) {
                            render::draw_pause_box(
                                canvas, frontend_widgets->art(),
                                *frontend_pause_font, focused, pressed);
                        }, frontend_widgets->pointer);
                    if (sound_backend) sound_backend->resume();
                    if (!choice) return app::NativeDrivePauseChoice::window_closed;
                    if (*choice == 0) return app::NativeDrivePauseChoice::restart;
                    if (*choice == 1) return app::NativeDrivePauseChoice::cancel_race;
                    return app::NativeDrivePauseChoice::resume;
                };
                original_callbacks.on_fun_finish = [&]() {
                    // Original Fun modes continue through frontend results.
                    return app::NativeDriveFinishChoice::leave;
                };
                original_callbacks.on_finish = [&](std::int32_t total_ticks) {
                    // Compose under the dialog first: the original's HUD still
                    // shows the previous record there.
                    render_frame(original_rendered_tick, false);
                    const auto frozen = capture_race_canvas(renderer);
                    const auto previous = record_ticks.value_or(0);
                    const bool beaten = simulation::time_trial_record_beaten(
                        previous, total_ticks);
                    if (beaten) {
                        record_ticks = total_ticks;
                        record_centis = static_cast<int>(
                            static_cast<std::int64_t>(total_ticks) * 100 / 120);
                        if (frontend_record != nullptr) {
                            frontend_record->best_ticks = total_ticks;
                            frontend_record->improved = true;
                        }
                    }
                    const std::array buttons{render::yes_no_box_yes,
                                             render::yes_no_box_no};
                    // The original opens this box with "No" focused.
                    const auto choice = run_race_dialog(
                        renderer, buttons, 1, frozen,
                        [&](render::FrontendCanvas& canvas, int focused,
                            int pressed) {
                            render::draw_yes_no_box(
                                canvas, frontend_widgets->art(),
                                *frontend_pause_font,
                                beaten ? "Best time! Race again?"
                                       : "Too slow! Race again?",
                                focused, pressed);
                        }, frontend_widgets->pointer);
                    // Independent of the stored record: only the runs of this
                    // stay compete, and only on "Race again".
                    if (ghost_track && choice && *choice == 0)
                        (void)ghost_track->promote_on_race_again(total_ticks);
                    app::NativeDriveFinishResult result;
                    result.best_record_ticks = record_ticks;
                    result.choice = !choice
                        ? app::NativeDriveFinishChoice::window_closed
                        : (*choice == 0 ? app::NativeDriveFinishChoice::race_again
                                        : app::NativeDriveFinishChoice::leave);
                    return result;
                };
            }
            app::NativeOriginalDriveLoopOptions drive_options;
            drive_options.fun_rng = &process_fun_gameplay_rng();
            drive_options.fun_cosmetic_rng = &process_fun_cosmetic_rng();
            if (frontend_record) drive_options.fun_equipment = frontend_record->fun_equipment;
            if (options.sandbox_course && frontend_record != nullptr) {
                drive_options.fun_session = frontend_record->fun_session;
                if (drive_options.fun_session &&
                    drive_options.fun_session->mode != simulation::FunMode::deathmatch) {
                    std::optional<simulation::FunCaptureLine> line;
                    for (std::size_t i = 0; i < course.payload.checkpoint_segment_count; ++i) {
                        const auto segment = course.payload.checkpoint_segment(i);
                        if (segment && segment->kind == 2U) {
                            line = simulation::FunCaptureLine{
                                {segment->p0.x, segment->p0.y},
                                {segment->p1.x, segment->p1.y}};
                            break;
                        }
                    }
                    fun_capture_line = line;
                    drive_options.fun_capture_line = line;
                    auto candidates = simulation::build_fun_objective_candidates(collision_world);
                    std::cout << "fun_flag_world=candidates=" << candidates.size()
                              << " capture_line=" << (line ? 1 : 0)
                              << " sprite=" << (flag_sprite_bank ? 1 : 0)
                              << " seed=1 approximation=collector_order_and_rng" << std::endl;
                    drive_options.fun_world.emplace(std::move(candidates), line, 1U);
                    drive_options.fun_probe_half_extent =
                        simulation::original_model_start_half_extent(vehicle.payload);
                }
            }
            if (frontend_record != nullptr) {
                drive_options.drive_scancodes = frontend_record->drive_scancodes;
                drive_options.fun_front_scancodes = frontend_record->fun_front_scancodes;
                drive_options.fun_rear_scancode = frontend_record->fun_rear_scancode;
                drive_options.fun_extra_scancode = frontend_record->fun_extra_scancode;
                if (frontend_record->fun_loadout) {
                    drive_options.fun_front_weapon_ids = fun_front_weapon_ids(*frontend_record->fun_loadout);
                    const auto back = frontend_record->fun_loadout->back;
                    const auto extra = frontend_record->fun_loadout->extra;
                    if ((extra.cell == 2U || extra.cell == 3U) && extra.level > 0U &&
                        extra.level <= app::garage_maximum_level)
                        drive_options.fun_extra_id = static_cast<std::int32_t>(extra.cell) - 2;
                    if (back.cell <= 4U && back.level > 0U && back.level <= app::garage_maximum_level)
                        drive_options.fun_rear_weapon_id = back.cell;
                }
                drive_options.fun_model_half_extent =
                    simulation::original_model_start_half_extent(vehicle.payload);
            }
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
            if (versus_session) {
                auto& settings = *frontend_record->versus;
                auto& grid = drive_options.versus_grid;
                if (std::getenv("MCR_QA_VERSUS_LOG")) {
                    constexpr std::array levels{"easy", "medium", "hard"};
                    std::cout << "versus_grid participants=" << 1 + settings.roster.computers.size()
                              << " difficulty=" << levels.at(static_cast<std::size_t>(settings.difficulty))
                              << " laps=" << +settings.laps << " money=" << settings.money << std::endl;
                }
                auto player = simulation::make_race_driver(course.payload, vehicle.payload, settings.start_slots[0], vehicle.model,
                    vehicle.variant, settings.laps, orig_params);
                if (frontend_record->fun_loadout) {
                    const auto& loadout = *frontend_record->fun_loadout;
                    player.front_ids = fun_front_weapon_ids(loadout);
                    player.rear_id = drive_options.fun_rear_weapon_id;
                    player.extra_id = drive_options.fun_extra_id;
                    player.inventory = fun_front_refill_state(loadout);
                    // Versus refills at the first start-line crossing.
                    for (auto& slot : player.inventory.front) slot.remaining = 0;
                    player.inventory.special_remaining = 0;
                    player.inventory.rear_remaining = player.inventory.extra_remaining = 0;
                    fun_apply_ram_booster(player.car, loadout);
                }
                grid.push_back(std::move(player));
                drive_options.versus_navigation = simulation::build_opponent_course_navigation(course.payload, collision_world);
                drive_options.versus_objects_rng = &settings.objects_rng;
                for (const auto& cpu : settings.roster.computers) {
                    auto opponent = load_vehicle(dat_file, index, cpu.model_index,
                                                 static_cast<int>(cpu.paint_variant), wheel_texture);
                    auto starter = cpu;
                    starter.participant_slot = settings.start_slots.at(cpu.participant_slot);
                    grid.push_back(simulation::make_versus_cpu(course.payload, opponent.payload,
                                                               starter, settings.difficulty, settings.laps));
                    versus_vehicle_scenes.push_back(std::move(opponent));
                    if (std::getenv("MCR_QA_VERSUS_LOG"))
                        std::cout << "versus_setup seed=" << settings.seed << " id=" << cpu.participant_slot
                                  << " profile=" << cpu.profile_id << " model=" << cpu.model_index
                                  << " paint=" << cpu.paint_variant << " front=" << cpu.front_ids[0]
                                  << " rear=" << cpu.rear_id << " extra=" << cpu.extra_id << '\n';
                }
                original_callbacks.on_versus_finish = [&](const simulation::RaceDrivers& race) {
                    frontend_record->versus_finish.clear();
                    for (const auto& standing : race.results().result_rows()) {
                        const auto id = standing.participant;
                        const auto award = race.results().award(standing, race.pickup_event(id, false).count);
                        frontend_record->versus_finish.push_back({id, award});
                        frontend_record->versus->start_slots.at(id) = static_cast<std::uint8_t>(standing.place);
                    }
                };
            }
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
                drive_options.time_trial->best_record_ticks = record_ticks;
            }
            // Garage Ram-Booster becomes the local vehicle's collision source flag.
            // Only the car-to-car routine reads it; the solo loop never calls it.
            if (drive_options.fun_session && frontend_record != nullptr &&
                frontend_record->fun_loadout)
                app::fun_apply_ram_booster(original_context.initial_state,
                                           *frontend_record->fun_loadout);
            // Car-to-car pass (MCR-13): on by default in a Fun sandbox session with equipment; the
            // owner's box extents come from the model payload and the mass slot (+0xaa8, nominal
            // speed) from the car's parameters, which include the purchased upgrade levels.
            // MCR_FUN_VEHICLE_COLLISIONS=0 turns it off, =1 forces it on (simulation::
            // fun_vehicle_collisions_requested). A solo car has no pair, so the pass writes nothing.
            const char* collisions_env = std::getenv("MCR_FUN_VEHICLE_COLLISIONS");
            const bool collisions_requested = simulation::fun_vehicle_collisions_requested(collisions_env);
            if (collisions_requested && drive_options.fun_session &&
                drive_options.fun_equipment) {
                drive_options.fun_local_collision =
                    simulation::original_vehicle_collision_inputs(vehicle.payload, orig_params);
                drive_options.fun_vehicle_collisions = drive_options.fun_local_collision.has_value();
                std::cout << "fun_vehicle_collisions=" << (drive_options.fun_vehicle_collisions ? 1 : 0)
                          << std::endl;
            }
            const auto drive_exit = app::run_native_original_drive_loop(
                renderer.window(), std::move(original_context),
                std::move(original_callbacks), std::move(drive_options));
            if (options.frontend_session) {
                using Exit = app::NativeOriginalDriveLoopExit;
                drive_result =
                    drive_exit == Exit::race_cancelled
                        ? app::native_race_frontend_cancelled
                    : drive_exit == Exit::race_finished
                        ? app::native_race_frontend_finished
                        : app::native_race_frontend_window_closed;
            }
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
        fit_frame_to_window();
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

int mcr::app::run_native_race_viewer(int argc, char** argv,
                                     FrontendRaceRecord* record, SDL_Window* window) {
    try {
        return run(parse_options(argc, argv), record, window);
    } catch (const std::exception& error) {
        std::cerr << "mcr_race_viewer: " << error.what() << '\n';
        return 1;
    }
}

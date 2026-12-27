#include "viewer.hpp"
#include "race/scene/projection.hpp"

#include "mcr/app/race_session.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"

#include <SDL3/SDL.h>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

namespace {

std::optional<DialogAssets> prepare_dialogs(const Options &options, DatFile &dat, bool grid_session,
                                            bool has_replay) {
    if (!options.frontend_session) return std::nullopt;
    if (!options.drive_mode || (!options.time_trial && !options.sandbox_course && !grid_session) ||
        has_replay || options.legacy_drive_mode) {
        throw std::invalid_argument("--frontend-session requires an interactive race");
    }
    return load_dialog_assets(dat, options.system_font8_path);
}

std::optional<LoadedVehicle>
load_qa_target(DatFile &dat, const LoadedVehicle &vehicle,
               const std::optional<render::PinnedWheelTexture> &wheel_texture) {
    // The captured two-driver model-4 encounter uses variant 4 for P1.
    // Keep this selection inside the explicit prepared QA fixture.
    std::optional<LoadedVehicle> qa_emp_target_vehicle;
    if (std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr && vehicle.model == 4U)
        qa_emp_target_vehicle = load_vehicle(dat, 4U, 4, wheel_texture);
    // The machine-gun, Laser and standard Missile Originals' stationary P1 is drawn red
    // with the owner's model (variant 4): mcr13-v4-mg-line-c (pass V5),
    // mcr13-r83-original-target and mcr13-v-missile-dump-a. Only with the QA participant.
    else if (std::getenv("MCR_QA_FUN_CONTROLLED_PARTICIPANT") != nullptr &&
             (std::getenv("MCR_QA_FUN_MG_POSE") != nullptr ||
              std::getenv("MCR_QA_FUN_TARGET_DISTANCE") != nullptr ||
              (std::getenv("MCR_QA_FUN_MISSILE_MATCH") != nullptr &&
               std::getenv("MCR_QA_FUN_EMP_IMPACT") != nullptr)))
        qa_emp_target_vehicle = load_vehicle(dat, vehicle.model, 4, wheel_texture);
    return qa_emp_target_vehicle;
}

std::optional<DestructionGeometry>
load_geometry(const std::optional<DestructionAssets> &destruction_assets,
              const LoadedVehicle &vehicle, bool grid_session) {
    std::optional<DestructionGeometry> destruction_geometry;
    if (destruction_assets && (vehicle.model == canonical_vehicle_model || grid_session)) {
        destruction_geometry = build_destruction_geometry(destruction_assets->meshes, vehicle);
        if (!destruction_geometry) {
            throw std::runtime_error("invalid destruction component geometry");
        }
    }
    if (destruction_geometry && vehicle.model == canonical_vehicle_model) {
        std::cout << "destruction_geometry=canonical-a1 "
                     "static_objects=7,8,9 generated_object=10 "
                     "vehicle_groups=1,2,3";
        for (std::size_t group = 1U; group <= 3U; ++group) {
            const auto &mesh = (*destruction_geometry)[10U + group - 5U];
            std::size_t textured_faces = 0U;
            for (const auto &face : mesh.faces) {
                textured_faces += face.texture_selector < 0x80U ? 1U : 0U;
            }
            std::cout << " object=" << mesh.object_index << " faces=" << mesh.faces.size()
                      << " textured=" << textured_faces;
        }
        std::cout << '\n';
    }
    return destruction_geometry;
}

render::SceneState initial_scene(const Options &options, const LoadedCourse &course) {
    auto scene = render::SceneState::canonical_a1();
    // The Championship dispatcher also owns the five lunar resources.
    // Keep the ordinary course selector restricted to the first 35 stages.
    const bool course_selected =
        options.sandbox_course || options.championship_course || options.course_file
            ? (scene.course_resource_id = options.initial_course, true)
            : scene.select_course(options.initial_course);
    if (!course_selected || !scene.select_vehicle_model(options.initial_model) ||
        !scene.vehicle.select_variant(options.initial_variant))
        throw std::runtime_error("initial scene selection is outside verified support");
    // Course resources 3-34 do not have observed original camera values.
    // Retain their DAT-derived navigation starts explicitly as diagnostic state.
    scene.background_raster_camera = course.camera;
    return scene;
}

render::NativeRendererConfig renderer_settings(const Options &options,
                                               SDL_Window *frontend_window) {
    render::NativeRendererConfig renderer_config;
    renderer_config.title = (options.drive_mode || options.legacy_drive_mode)
                                ? "Asphalt Duell - A1 Drive (inferred dynamics)"
                                : "Asphalt Duell - Integrated Race Scene (diagnostic placement)";
    renderer_config.width = options.width;
    renderer_config.height = options.height;
    renderer_config.hidden = options.capture_path.has_value();
    renderer_config.window = frontend_window;
    renderer_config.output = options.output;
    return renderer_config;
}

} // namespace

Playbacks::Playbacks(const Options &options) {
    const auto legacy_replay_path = options.legacy_live_replay_path
                                        ? options.legacy_live_replay_path
                                        : options.legacy_replay_path;
    if (legacy_replay_path) {
        legacy = read_vehicle_replay(*legacy_replay_path);
    }
    const auto original_replay_path = options.original_live_replay_path
                                          ? options.original_live_replay_path
                                          : options.original_replay_path;
    if (original_replay_path) {
        original = read_original_vehicle_replay(*original_replay_path);
    }
}

Viewer::Viewer(const Options &options, FrontendRaceRecord *record, SDL_Window *window,
               ReviewSession *borrowed_review, ReviewFrameWriter *borrowed_review_writer)
    : options(options), frontend_record(record),
      grid_session(record && (record->versus || record->championship || record->circuit ||
                              record->network)),
      playback(options), dat(options.dat_path),
      dialogs(prepare_dialogs(options, dat, grid_session, playback.original.has_value())),
      record_ticks(options.best_record_ticks), record_centis(options.best_time_centis),
      samples(race_sample_grid(options)),
      wheel_texture(load_wheel_texture(options)),
      smoke_noise_table(load_smoke_noise_table(options)),
      weapon_lookup_result(render::load_pinned_weapon_visual_lookup(options.executable_path)),
      weapon_lookup(std::get_if<render::OriginalWeaponVisualLookup>(&weapon_lookup_result)),
      weapon_palettes(render::make_original_weapon_visual_palettes_rgb565()),
      destruction_assets(load_destruction_assets(options)), sprites(dat),
      course(options.course_file ? load_course(*options.course_file, options.initial_course)
                                 : load_course(dat, options.initial_course)),
      vehicle(load_vehicle(dat, options.initial_model, options.initial_variant, wheel_texture)),
      qa_emp_target_vehicle(load_qa_target(dat, vehicle, wheel_texture)),
      destruction_geometry(load_geometry(destruction_assets, vehicle, grid_session)),
      scene(initial_scene(options, course)), renderer(renderer_settings(options, window)),
      sound(dat, options),
      drive_profile_enabled(
          (options.drive_mode || options.legacy_drive_mode) &&
          (options.drive_diagnostics || options.drive_diagnostic_trace_path.has_value())),
      projected_culling_mode(options.projected_culling_mode) {
    if (borrowed_review && borrowed_review_writer) {
        review_session = borrowed_review;
        review_writer = borrowed_review_writer;
    } else if (auto cfg = ReviewConfig::from_env_or_path(options.review_dir)) {
        owned_review_session = std::make_unique<ReviewSession>(std::move(*cfg));
        owned_review_writer = std::make_unique<ReviewFrameWriter>(*owned_review_session);
        review_session = owned_review_session.get();
        review_writer = owned_review_writer.get();
    }
    if (frontend_record != nullptr && frontend_record->best_ticks) {
        record_ticks = frontend_record->best_ticks;
        record_centis = static_cast<int>(static_cast<std::int64_t>(*record_ticks) * 100 / 120);
    }
    renderer.set_race_smoke_noise_table(smoke_noise_table);
    renderer.set_render_profiling_enabled(drive_profile_enabled);
    camera.fit(vehicle.mesh.display_minimum, vehicle.mesh.display_maximum);
    replace_background();
    renderer.replace_scene(vehicle.mesh, vehicle.material);
    if (qa_emp_target_vehicle)
        renderer.replace_race_ghost_scene(qa_emp_target_vehicle->mesh,
                                          qa_emp_target_vehicle->material);
    refresh_race_projection();

    frame.race_viewport_height = static_cast<int>(raster_height);
    frame.width = options.width;
    frame.height = options.height;
    frame.show_texture_atlas = false;
    frame.native_scanline_preview = false;
    frame.race_projection_preview = use_a1_matrix_projection && active_race_projection.has_value();
    frame.backface_culling = frame.race_projection_preview && projected_culling_mode != 0;
    frame.reverse_scanline_winding = frame.race_projection_preview && projected_culling_mode == 2;
    report_state(course, vehicle, renderer.graphics_description(), frame.race_projection_preview,
                 active_race_projection ? &*active_race_projection : nullptr,
                 projected_culling_mode);
}

void Viewer::refresh_race_projection() {
    renderer.clear_race_projection();
    renderer.clear_race_visibility();
    renderer.clear_race_ground_shadow();
    active_race_projection = vehicle.race_projection;
    if (active_race_projection) {
        renderer.replace_race_projection(*active_race_projection, true);
        if (course.visibility) {
            const auto &b = active_race_projection->bounds;
            auto runs = render::build_native_visibility_runs(
                course.visibility->grid(),
                {b.x_origin, b.y_origin, b.x_origin + b.width / 2, b.y_origin + b.height},
                course.camera[0], course.camera[1]);
            const auto *decoded = std::get_if<render::NativeVisibilityRuns>(&runs);
            if (decoded) {
                renderer.replace_race_visibility(*decoded, b.y_origin, 0x6U);
            }
            if (vehicle.prepared_race_body_source && vehicle.mesh.native_wheels) {
                const auto shadow = render::project_native_race_ground_shadow(
                    vehicle.payload, *vehicle.mesh.native_wheels, captured_a1_main_matrix(),
                    vehicle.prepared_race_body_source->z_alignment_reference, 0.0, 0.0, 0.0, 0.0F,
                    captured_a1_viewport_offset_x, captured_a1_viewport_offset_y,
                    static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height));
                (void)submit_projected_ground_shadow(
                    renderer, course.visibility, course.camera, shadow,
                    static_cast<std::int32_t>(raster_width),
                    static_cast<std::int32_t>(raster_height), 0x7U);
            }
        }
    }
}

void Viewer::replace_background() {
    renderer.replace_background_rgb565(course.raster.width, course.raster.height,
                                       course.raster.pixels);
}

void Viewer::replace_vehicle() {
    const auto selected_resource = formats::asphalt_duell_vehicle_model_resource_id(
        scene.vehicle.model_index(), scene.vehicle.variant());
    if (!selected_resource) throw std::runtime_error("selected vehicle resource is unsupported");
    auto next =
        load_vehicle(dat, scene.vehicle.model_index(), scene.vehicle.variant(), wheel_texture);
    renderer.replace_scene(next.mesh, next.material);
    vehicle = std::move(next);
    destruction_geometry = destruction_assets
                               ? build_destruction_geometry(destruction_assets->meshes, vehicle)
                               : std::nullopt;
    refresh_race_projection();
}

void Viewer::replace_course(std::size_t resource_id) {
    auto next = load_course(dat, resource_id);
    renderer.replace_background_rgb565(next.raster.width, next.raster.height, next.raster.pixels);
    course = std::move(next);
    scene.background_raster_camera = course.camera;
    refresh_race_projection();
}

// A window manager may resize or tile the window; captures keep the
// requested size.
void Viewer::fit_frame_to_window() {
    int width = 0;
    int height = 0;
    if (!options.capture_path && SDL_GetWindowSizeInPixels(renderer.window(), &width, &height) &&
        width > 0 && height > 0) {
        frame.width = width;
        frame.height = height;
    }
}

} // namespace mcr::app::race

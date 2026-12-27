#pragma once

#include "effects.hpp"
#include "fleet.hpp"
#include "frame_times.hpp"
#include "hud.hpp"
#include "race/viewer.hpp"

#include "mcr/app/native_drive_loop.hpp"
#include "mcr/app/championship_viewports.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/simulation/ghost_track.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/vehicle_simulation.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mcr::app::race {

using RasterOrigin = std::array<std::int32_t, 2U>;

inline std::uint64_t elapsed_nanoseconds(std::chrono::steady_clock::time_point start) {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now() - start)
                                          .count());
}

class RacePicture;

struct SkidState {
    render::NativeSkidTrails trails;
    std::ofstream log;
    const simulation::SkidMarkPool *cache_pool{};
    std::uint64_t cache_generation{};
    bool background_uploaded{};
    void synchronize(const simulation::SkidMarkPool &active_skid_marks);
};

struct ChampionshipViewportCourse {
    std::array<std::int32_t, 2U> camera{};
    render::AsphaltDuellCourseTileMapRenderCache cache;
    std::optional<render::AsphaltDuellCourseTileMapImage> raster;
};

// State shared by the presentation callbacks and one drive loop. All
// callbacks run synchronously inside run_drive, while the viewer still
// owns the window, DAT file, assets and audio device.
struct DriveScene {
    explicit DriveScene(Viewer &viewer);
    DriveScene(const DriveScene &) = delete;
    DriveScene &operator=(const DriveScene &) = delete;
    ~DriveScene();

    Viewer &viewer;
    std::array<double, 2U> captured_vehicle_anchor{};
    simulation::CourseCollisionWorld collision_world;
    simulation::OriginalVehicleParameters vehicle_parameters;
    float camera_center;
    const std::array<float, 16U> camera_matrix;
    std::optional<simulation::OriginalSmokePool> qa_smoke_snapshot;

    // The legacy loop converts the simplified controls into an independent
    // original-physics state for presentation.
    simulation::OriginalVehicleState legacy_state;
    simulation::SkidMarkPool skid_marks;
    // FUN_00413060/FUN_00413220 drift-smoke pool (kind 1, slip > 30).
    simulation::OriginalSmokePool drift_smoke;

    HudState hud;
    WorldVisuals visuals;
    SkidState skids;
    OpponentFleet fleet;
    std::array<ChampionshipViewportCourse, 8U> championship_courses;
    int viewport_height{static_cast<int>(raster_height)};
    std::size_t viewport_subject_row{};
    DestructionState destruction;
    std::uint64_t fun_audio_tick = 0U;
    // Time Trial ghost of the best run of this stay on the course; only
    // the frontend session has the finish box that promotes a run.
    std::optional<simulation::GhostTrack> ghost_track;
    std::uint64_t ghost_race_steps{};
    simulation::OriginalVehicleState last_stepped_state;
    const simulation::OriginalSmokePool* render_smoke_pool{};
    std::vector<std::uint16_t> composited_raster_pixels;
    std::vector<std::uint16_t> full_frame_pixels;
    NativeDriveSceneProfile scene_profile;

    std::vector<DriveCaptureRequest> drive_captures;
    // Draws the race in Enhanced graphics. Null in Classic.
    std::unique_ptr<RacePicture> picture;
    FrameTimes frame_times;
    void maybe_capture_review_frame(bool allow_periodic, bool force_pause = false,
                                    bool force_finish = false);

    // QA targets use the same mesh as the local car. This is a controlled
    // fixture, not original multiplayer rendering or destruction effects.
    std::optional<simulation::OriginalVehicleState> qa_target_view;
    std::optional<render::NativePickerProjection> qa_target_projection;
    // QA-only diagnostic (default off): frame the controlled target as the
    // Original's P1 split view does, and place the local car at the camera
    // difference. Observed in MCR-13-FULLFRAME-VIEWPORT.md; not x86-verified.
    const bool camera_subject_target = std::getenv("MCR_QA_FUN_CAMERA_SUBJECT") != nullptr;

    simulation::OriginalVehicleParameters make_vehicle_parameters() const;
    simulation::OriginalVehicleState make_course_initial_state() const;
    std::array<float, 2U> course_camera_offsets() const;
    std::optional<RasterOrigin>
    camera_origin_for_state(const simulation::OriginalVehicleState &state) const;
    void prepare_drive_context();
    bool handle_context_key(SDL_Keycode key, bool context_change_allowed);
    void emit_skid(const simulation::SkidMarkSegment &seg, std::uint32_t *rng);
    void ingest_skid_emissions(simulation::SkidMarkPool &active_skid_marks);

    std::optional<std::pair<RasterOrigin, RasterOrigin>>
    camera_subject_origins(const simulation::OriginalVehicleState &local_state) const;
    void update_ghost_car();
    std::optional<std::uint16_t> race_shadow_color() const;
    render::BoundedProjectionResult versus_body_depth(std::size_t i) const;
    void update_versus_opponents();
    void update_versus_opponents(std::size_t subject_row, bool include_subject = false);
    [[nodiscard]] bool uses_player_views() const noexcept;
    void update_championship_view(std::size_t subject_row,
                                  const simulation::OriginalVehicleState& active_state);
    // Show the numbers of one local driver in the shared HUD state.
    void adopt_view_hud(std::size_t subject_row, std::uint64_t rendered_tick);
    void render_player_view(std::size_t subject_row,
                            const app::ChampionshipViewportTarget &viewport,
                            std::uint64_t rendered_tick);

    void update_original_scene(const simulation::OriginalVehicleState &stepped_state,
                               const simulation::SkidMarkPool &active_skid_marks,
                               const simulation::OriginalSmokePool &active_smoke_pool);
    void render_frame(std::uint64_t rendered_tick, bool present_frame = true);
    void report_captures_and_timings() const;

  private:
    void update_classic_scene(const simulation::OriginalVehicleState &stepped_state,
                              const simulation::OriginalVehicleState &active_state);
    void project_vehicle(const simulation::OriginalVehicleState &active_state);
    void project_smoke(const simulation::OriginalVehicleState &active_state,
                       const simulation::OriginalSmokePool &active_smoke_pool);
};

int run_drive(Viewer &viewer);
int run_original(DriveScene &scene);

} // namespace mcr::app::race

#pragma once

#include "audio.hpp"
#include "diagnostics.hpp"
#include "dialogs.hpp"
#include "options.hpp"
#include "review_capture.hpp"
#include "race/assets/course.hpp"
#include "race/assets/dat.hpp"
#include "race/assets/destruction.hpp"
#include "race/assets/sprites.hpp"
#include "race/assets/vehicle.hpp"

#include "mcr/app/native_race_viewer.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/scene_state.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::app::race {

struct Playbacks {
    explicit Playbacks(const Options &options);
    std::optional<simulation::VehicleReplay> legacy;
    std::optional<simulation::OriginalVehicleReplay> original;
};

// One viewer invocation. Loading, selection, the raster and the renderer
// are shared by interactive diagnostics and the two drive loops.
struct Viewer {
    Viewer(const Options &options, FrontendRaceRecord *record, SDL_Window *window,
           ReviewSession *borrowed_review = nullptr,
           ReviewFrameWriter *borrowed_review_writer = nullptr);
    Viewer(const Viewer &) = delete;
    Viewer &operator=(const Viewer &) = delete;

    const Options &options;
    FrontendRaceRecord *const frontend_record;
    const bool grid_session;
    Playbacks playback;
    DatFile dat;
    std::optional<DialogAssets> dialogs;
    std::optional<std::int32_t> record_ticks;
    int record_centis;

    // Race mesh sample grid chosen by the Options "Car Graphics" level.
    const render::SampleGrid samples;
    const std::optional<render::PinnedWheelTexture> wheel_texture;
    const render::PinnedSmokeNoiseTable smoke_noise_table;
    const render::PinnedWeaponVisualResult weapon_lookup_result;
    const render::OriginalWeaponVisualLookup *const weapon_lookup;
    const decltype(render::make_original_weapon_visual_palettes_rgb565()) weapon_palettes;
    const std::optional<DestructionAssets> destruction_assets;
    const RaceSprites sprites;

    LoadedCourse course;
    LoadedVehicle vehicle;
    std::optional<LoadedVehicle> qa_emp_target_vehicle;
    std::optional<DestructionGeometry> destruction_geometry;
    render::SceneState scene;
    render::NativeRenderer renderer;
    RaceAudio sound;
    const bool drive_profile_enabled;
    std::unique_ptr<ReviewSession> owned_review_session;
    std::unique_ptr<ReviewFrameWriter> owned_review_writer;
    ReviewSession *review_session{};
    ReviewFrameWriter *review_writer{};
    render::OrbitCamera camera;
    std::optional<render::NativePickerProjection> active_race_projection;
    render::NativeFrameOptions frame;
    std::int32_t projected_culling_mode;

    void replace_vehicle();
    void replace_course(std::size_t resource_id);
    void fit_frame_to_window();
    int inspect();

  private:
    void refresh_race_projection();
    void replace_background();
    bool use_a1_matrix_projection = true;
};

} // namespace mcr::app::race

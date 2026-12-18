#pragma once

#include "mcr/render/fun_tracer_line.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/presentation.hpp"
#include "mcr/render/race_viewport.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mcr::render {

struct NativeRendererConfig {
    std::string title{"Mini Car Racing - Native Vehicle Viewer"};
    int width{1280};
    int height{800};
    bool hidden{};
    // Optional OpenGL-capable window owned by the caller.
    SDL_Window* window{};
    // How a finished race picture is scaled into the window.
    OutputPolicy output{};
    // Pixels of the offscreen race picture; empty uses its logical size.
    Extent internal{};
};

// Applied synchronously to the resolved RGB565 race surface, after scene
// occlusion and blending. Background pixels are never used as a color key.
using NativeRaceHud = std::function<void(std::vector<std::uint16_t>&, std::size_t)>;

struct NativeFrameOptions {
    // Complete picker projection (project_native_picker_vehicle). The scanline
    // preview then applies the original face gate, light and depth order
    // instead of its diagnostic whole-mesh projection and depth buffer.
    std::optional<NativePickerProjection> picker_vehicle_projection{};
    int width{1280};
    int height{800};
    bool wireframe{};
    bool backface_culling{};
    // Diagnostic alternate for the reconstructed screen-space winding test.
    bool reverse_scanline_winding{};
    bool show_texture_atlas{true};
    bool grayscale_texture_indices{};
    bool show_native_wheels{true};
    // Optional CPU edge/span path backed by FUN_004142e0's recovered integer
    // scan conversion. The GL-triangle view remains available for diagnostics.
    bool native_scanline_preview{};
    // Use the explicit mode-1 source projection installed for a static race
    // replay. This still uses the reconstructed CPU face sampler and does not
    // claim software-renderer parity.
    bool race_projection_preview{};
    // Logical world rows only. A race background can also contain a HUD strip.
    std::optional<int> race_viewport_height{};
    NativeRaceHud race_hud{};
    std::optional<NativeRaceViewport> race_viewport{};
};

// Cumulative renderer timings. CPU durations use steady-clock wall time;
// gpu_draw_call_nanoseconds sums asynchronous GL_TIME_ELAPSED query results
// for completed draw calls only. The completed count lets callers distinguish
// missing asynchronous samples from measured zero-time work.
struct NativeRaceShadow {
    std::vector<NativeProjectedVertex> polygon;
    NativeVisibilityRuns visibility;
    std::int32_t top{};
    std::uint16_t mask{};
    std::optional<std::uint16_t> flat_color;
};

// A second, translucent copy of the loaded car (the Time Trial ghost): same
// mesh and material, no shadow, no effect on the span counters.
struct NativeRaceGhost {
    NativePickerProjection projection;
    std::optional<NativeVisibilityRuns> visibility;
    std::int32_t visibility_top{};
    std::uint16_t visibility_mask{};
    bool over_player{};
    // QA-only controlled participant uses an opaque car; ghosts stay translucent.
    bool opaque{};
    std::optional<NativeRaceShadow> shadow;
};

// Opaque production race opponents. Their model scenes are prepared once per
// race, while only the projected pose and terrain visibility change per tick.
struct NativeRaceOpponentScene {
    const VehicleMesh* mesh{};
    const DiagnosticMaterial* material{};
};

struct NativeRaceOpponent {
    std::size_t scene_index{};
    NativePickerProjection projection;
    std::optional<NativeVisibilityRuns> visibility;
    std::int32_t visibility_top{};
    std::uint16_t visibility_mask{};
    bool over_player{};
    std::int32_t scene_depth{};
    bool viewport_subject{};
};

struct NativeRaceTracer {
    OriginalTracerLine line;
    bool after_car{};
    std::int32_t scene_depth{};
};

// Prepared beam draws with a depth key for the split-screen scene queue.
struct NativeRaceWeaponQuad {
    int width{};
    int height{};
    std::array<OriginalWeaponVisualVertex, 4U> vertices{};
    OriginalWeaponVisualLookup lookup{};
    std::array<std::uint16_t, 32U> palette{};
    std::vector<std::uint8_t> hidden;
    std::int32_t scene_depth{};
};

// Flat type-0 projectile queued relative to the local car.
struct NativeRaceWeaponMesh {
    std::vector<std::array<std::int32_t, 3U>> vertices;
    std::vector<OriginalWeaponMeshFace> faces;
    std::array<std::int32_t, 12U> transform{}, orientation{};
    std::array<std::int32_t, 3U> light{};
    std::array<std::int32_t, 2U> origin{};
    std::optional<NativeVisibilityRuns> visibility;
    std::int32_t visibility_top{};
    std::uint16_t visibility_mask{};
    bool after_car{};
    std::int32_t scene_depth{};
    // The view's race sample grid; the transform is already scaled to it.
    SampleGrid samples{};
};

// Type-0 debris is rasterized per piece. Keep only covered samples so
// the resolve can blend edges against the car or effect below this piece.
struct NativeRaceDebris {
    struct Pixel {
        std::size_t index{};
        std::array<std::uint16_t, 4> samples{};
    };
    std::int32_t scene_depth{};
    bool after_car{};
    std::vector<Pixel> pixels;
    // Level 0: the first sample is written as is, without the resolve.
    bool direct{};
};

// The local car splits the scene queue into two phases. Versus opponents
// and these sprites interleave by signed depth in each phase.
struct NativeRaceEffectSprite {
    // Unflagged type 1 joins the ground list before any sorted vehicle phase.
    static constexpr std::uint8_t ground_phase = 3;

    formats::Bm15SpriteFrame frame;
    std::vector<std::uint16_t> palette;
    std::optional<NativeVisibilityRuns> visibility;
    std::int32_t left{}, top{};
    std::uint8_t layer{};
    std::int32_t scene_depth{};
    std::uint8_t vehicle_phase{};
    std::uint8_t effect_id{};
    bool shadow_palette{};
};

struct NativeSortedSmoke {
    std::vector<NativeSmokeRibbonQuad> quads;
    std::int32_t scene_depth{};
    std::uint8_t vehicle_phase{};
};

struct NativeRenderProfile {
    std::uint64_t draw_frames{};
    std::uint64_t scanline_frames{};
    std::uint64_t scanline_setup_cpu_nanoseconds{};
    std::uint64_t face_raster_cpu_nanoseconds{};
    std::uint64_t scanline_resolve_cpu_nanoseconds{};
    std::uint64_t scanline_texture_upload_cpu_nanoseconds{};
    std::uint64_t scanline_texture_uploads{};
    std::uint64_t draw_call_cpu_nanoseconds{};
    std::uint64_t gpu_draw_call_nanoseconds{};
    std::uint64_t gpu_draw_calls{};
    std::uint64_t gpu_draw_call_samples{};
    std::uint64_t gpu_draw_call_samples_pending{};
    std::uint64_t gpu_draw_call_samples_skipped{};
    bool gpu_draw_timer_queries_available{};
    std::uint64_t present_swap_nanoseconds{};
    std::uint64_t present_calls{};
};

class NativeRenderer {
public:
    explicit NativeRenderer(const NativeRendererConfig& config = {});
    ~NativeRenderer();

    NativeRenderer(const NativeRenderer&) = delete;
    NativeRenderer& operator=(const NativeRenderer&) = delete;
    NativeRenderer(NativeRenderer&&) noexcept;
    NativeRenderer& operator=(NativeRenderer&&) noexcept;

    [[nodiscard]] SDL_Window* window() const noexcept;
    [[nodiscard]] std::string graphics_description() const;
    // Display the decoded course raster behind the vehicle. Pixels remain
    // caller-owned RGB565 data and are uploaded without asset reinterpretation.
    void replace_background_rgb565(std::size_t width, std::size_t height,
                                   std::span<const std::uint16_t> pixels);
    void clear_background();
    // Draw a transparent RGB565 image after the race geometry in the fitted
    // background viewport. A zero pixel is transparent.
    void draw_screen_overlay_rgb565(std::size_t width, std::size_t height,
                                    std::span<const std::uint16_t> pixels);
    // Blend a transparent RGB565 image using the original compositor's
    // 0..256 alpha convention (its channel result is weighted by alpha / 256).
    void draw_screen_overlay_rgb565_alpha(
        std::size_t width, std::size_t height,
        std::span<const std::uint16_t> pixels, std::uint16_t alpha_0_to_256);
    // Draw a premultiplied-independent RGBA overlay at the fitted background
    // viewport. A zero alpha pixel leaves the race frame unchanged.
    // Start a black width x height picture for the overlays that follow. It is
    // centred in the window when presented, whatever size the window has then.
    void begin_letterboxed_frame(std::size_t width, std::size_t height);
    void draw_screen_overlay_rgba(std::size_t width, std::size_t height,
                                  std::span<const std::uint8_t> rgba);
    // Install a mode-1 projection produced from the current mesh's source
    // vertices. Apply viewport offsets/clipping before installing it.
    void replace_race_projection(const NativePickerProjection& projection,
                                 bool viewport_clipping_succeeded);
    void clear_race_projection();
    void replace_race_visibility(NativeVisibilityRuns runs, std::int32_t top,
                                 std::uint16_t mask);
    void clear_race_visibility();
    void replace_race_ground_shadow(NativeRaceShadow shadow);
    void clear_race_ground_shadow();
    void set_race_smoke_noise_table(
        std::span<const std::uint8_t,
                  kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> noise_table);
    void replace_race_smoke_ribbons(std::vector<NativeSmokeRibbonQuad> quads);
    void replace_race_sorted_smoke(std::vector<NativeSortedSmoke> smoke);
    void clear_race_smoke_ribbons();
    void replace_race_ghost(NativeRaceGhost ghost);
    void clear_race_ghost();
    void replace_race_tracers(std::vector<NativeRaceTracer> lines);
    void replace_race_weapon_quads(std::vector<NativeRaceWeaponQuad> quads);
    void replace_race_weapon_meshes(std::vector<NativeRaceWeaponMesh> meshes);
    void replace_race_debris(std::vector<NativeRaceDebris> pieces);
    void replace_race_effect_sprites(std::vector<NativeRaceEffectSprite> sprites);
    void replace_scene(const VehicleMesh& mesh,
                       const DiagnosticMaterial& material);
    // Optional independent material and mesh for the controlled target.
    void replace_race_ghost_scene(const VehicleMesh& mesh,
                                  const DiagnosticMaterial& material);
    void replace_race_opponent_scenes(
        std::span<const NativeRaceOpponentScene> scenes);
    // A projected shadow can intersect the viewport when its car does not.
    void replace_race_opponents(std::vector<NativeRaceOpponent> opponents,
                                std::vector<NativeRaceShadow> shadows = {});
    void draw(const OrbitCamera& camera,
              const NativeFrameOptions& options = {});
    void present();
    // Profiling is opt-in so normal viewer rendering makes no timer calls.
    // Once enabled, measurements accumulate until the renderer is destroyed.
    void set_render_profiling_enabled(bool enabled);
    [[nodiscard]] NativeRenderProfile render_profile();
    // The window's pixels, after output scaling.
    [[nodiscard]] std::vector<std::uint8_t> read_rgba(int& width, int& height);
    // The composed race picture before output scaling, at the internal
    // extent. Independent of the window size; also valid after present().
    [[nodiscard]] std::vector<std::uint8_t> read_picture_rgba(int& width, int& height);
    // Sizes of the current race picture. Pointer input inverts `output`.
    [[nodiscard]] Presentation presentation() const noexcept;
    [[nodiscard]] std::size_t read_geometry_coverage_pixels(int width, int height);
    // Number of horizontally non-empty scanline spans that survive the race
    // visibility mask. This follows the original body's +0x2d0 visibility
    // latch more closely than counting shaded pixel centers.
    [[nodiscard]] std::size_t read_visible_geometry_span_count(int width,
                                                                 int height);
    [[nodiscard]] bool native_viewport_clipping_succeeded() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcr::render

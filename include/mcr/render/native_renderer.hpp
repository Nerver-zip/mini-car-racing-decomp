#pragma once

#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace mcr::render {

struct NativeRendererConfig {
    std::string title{"Mini Car Racing - Native Vehicle Viewer"};
    int width{1280};
    int height{800};
    bool hidden{};
};

struct NativeFrameOptions {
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
    // Install a mode-1 projection produced from the current mesh's source
    // vertices. Apply viewport offsets/clipping before installing it.
    void replace_race_projection(const NativePickerProjection& projection,
                                 bool viewport_clipping_succeeded);
    void clear_race_projection();
    void replace_race_visibility(NativeVisibilityRuns runs, std::int32_t top,
                                 std::uint16_t mask);
    void clear_race_visibility();
    void replace_race_ground_shadow(std::vector<NativeProjectedVertex> polygon,
                                    NativeVisibilityRuns runs, std::int32_t top,
                                    std::uint16_t mask);
    void clear_race_ground_shadow();
    void replace_scene(const VehicleMesh& mesh,
                       const DiagnosticMaterial& material);
    void draw(const OrbitCamera& camera,
              const NativeFrameOptions& options = {});
    void present();
    [[nodiscard]] std::vector<std::uint8_t> read_rgba(int& width, int& height);
    [[nodiscard]] std::size_t read_geometry_coverage_pixels(int width, int height);
    [[nodiscard]] bool native_viewport_clipping_succeeded() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcr::render

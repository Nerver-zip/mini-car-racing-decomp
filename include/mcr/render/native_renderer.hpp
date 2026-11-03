#pragma once

#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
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
    bool show_texture_atlas{true};
    bool grayscale_texture_indices{};
    bool show_native_wheels{true};
    // Optional CPU edge/span path backed by FUN_004142e0's recovered integer
    // scan conversion. The GL-triangle view remains available for diagnostics.
    bool native_scanline_preview{};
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

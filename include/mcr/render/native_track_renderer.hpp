#pragma once

#include "mcr/render/free_camera.hpp"
#include "mcr/render/track_world_mesh.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mcr::render {

struct NativeTrackRendererConfig {
    std::string title{"Asphalt Duell - Native Track World Viewer"};
    int width{1280};
    int height{800};
    bool hidden{};
};

struct NativeTrackFrameOptions {
    int width{1280};
    int height{800};
    bool wireframe{};
    bool show_heightfield{true};
    bool show_course_map_surface{};
    bool show_course_tile_map_overlay{true};
    bool show_triangle_mesh{};
    bool show_course_face_texture{};
    bool show_world_axes{true};
    bool show_course_raster{};
    bool show_course_minimap{};
    bool show_liga_stage_selector{};
    std::size_t selected_course_resource{};
    std::optional<std::array<float, 2U>> course_minimap_marker_uv;
};

class NativeTrackRenderer {
public:
    explicit NativeTrackRenderer(const NativeTrackRendererConfig& config = {});
    ~NativeTrackRenderer();

    NativeTrackRenderer(const NativeTrackRenderer&) = delete;
    NativeTrackRenderer& operator=(const NativeTrackRenderer&) = delete;
    NativeTrackRenderer(NativeTrackRenderer&&) noexcept;
    NativeTrackRenderer& operator=(NativeTrackRenderer&&) noexcept;

    [[nodiscard]] SDL_Window* window() const noexcept;
    [[nodiscard]] std::string graphics_description() const;
    void replace_scene(const TrackWorldMesh& mesh);
    [[nodiscard]] bool replace_scene(
        const TrackWorldMesh& mesh,
        std::size_t tile_texture_width,
        std::size_t tile_texture_height,
        std::span<const std::uint16_t> tile_texture_pixels,
        std::size_t tile_map_width = 0U,
        std::size_t tile_map_height = 0U,
        std::span<const std::uint8_t> tile_cell_coverage = {});
    void replace_course_raster_rgb565(
        std::size_t width, std::size_t height,
        std::span<const std::uint16_t> pixels);
    void replace_course_minimap_rgb565(
        std::size_t width, std::size_t height,
        std::span<const std::uint16_t> pixels);
    void draw(const FreeCamera& camera,
              const NativeTrackFrameOptions& options = {});
    void present();
    [[nodiscard]] std::vector<std::uint8_t> read_rgba(int& width, int& height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcr::render

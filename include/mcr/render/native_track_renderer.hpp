#pragma once

#include "mcr/render/free_camera.hpp"
#include "mcr/render/track_world_mesh.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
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
    bool show_triangle_mesh{true};
    bool show_world_axes{true};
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
    void draw(const FreeCamera& camera,
              const NativeTrackFrameOptions& options = {});
    void present();
    [[nodiscard]] std::vector<std::uint8_t> read_rgba(int& width, int& height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mcr::render

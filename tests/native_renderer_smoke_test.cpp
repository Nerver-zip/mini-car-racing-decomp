#include "mcr/render/native_renderer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>

int main() {
    try {
        mcr::render::NativeRenderer renderer({"MCR renderer smoke", 320, 240, true});
        mcr::render::VehicleMesh mesh;
        mesh.source_vertices = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
        mesh.source_bounds = {{-1, -1, 0}, {1, 1, 0}};
        mesh.display_center = {0.0, 0.0, 0.0};
        mesh.display_scale = 0.5;
        mesh.display_minimum = {-0.5, -0.5, 0.0};
        mesh.display_maximum = {0.5, 0.5, 0.0};
        mesh.triangle_count = 1;
        mesh.triangle_indices = {0, 1, 2};
        mesh.wire_indices = {0, 1, 1, 2, 2, 0};
        mcr::render::VehicleFace face;
        face.vertex_indices = {0, 1, 2, 0};
        face.raw_color_components = {240, 80, 40};
        face.corner_count = 3;
        face.texture_selector = 0xffU;
        mesh.faces.push_back(face);

        mcr::render::OrbitCamera camera;
        camera.fit(mesh.display_minimum, mesh.display_maximum);
        renderer.replace_scene(mesh, {});
        mcr::render::NativeFrameOptions frame;
        frame.width = 320;
        frame.height = 240;
        frame.show_texture_atlas = true;
        renderer.draw(camera, frame);
        const auto covered = renderer.read_geometry_coverage_pixels(frame.width, frame.height);
        int width = 0;
        int height = 0;
        const auto pixels = renderer.read_rgba(width, height);
        std::size_t non_background = 0;
        for (std::size_t i = 0; i + 3U < pixels.size(); i += 4U) {
            if (pixels[i] != 14U || pixels[i + 1U] != 18U || pixels[i + 2U] != 23U)
                ++non_background;
        }
        if (covered < 100U || non_background < 100U) {
            std::cerr << "renderer produced insufficient geometry coverage: depth="
                      << covered << " color=" << non_background << '\n';
            return 1;
        }
        std::cout << renderer.graphics_description() << " depth_pixels=" << covered
                  << " drawable=" << width << 'x' << height << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "native renderer smoke failed: " << error.what() << '\n';
        return 1;
    }
}

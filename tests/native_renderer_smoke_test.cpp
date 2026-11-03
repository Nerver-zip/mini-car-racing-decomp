#include "mcr/render/native_renderer.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numbers>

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

        frame.show_texture_atlas = false;
        frame.native_scanline_preview = true;
        renderer.draw(camera, frame);
        const auto scanline_coverage = renderer.read_geometry_coverage_pixels(
            frame.width, frame.height);
        const auto scanline_pixels = renderer.read_rgba(width, height);
        std::size_t scanline_non_background = 0;
        for (std::size_t i = 0; i + 3U < scanline_pixels.size(); i += 4U) {
            if (scanline_pixels[i] != 14U || scanline_pixels[i + 1U] != 18U ||
                scanline_pixels[i + 2U] != 23U) {
                ++scanline_non_background;
            }
        }
        if (scanline_coverage < 100U || scanline_non_background < 100U) {
            std::cerr << "integer scanline preview produced insufficient geometry: coverage="
                      << scanline_coverage << " color=" << scanline_non_background << '\n';
            return 1;
        }
        frame.native_scanline_preview = false;
        frame.show_texture_atlas = true;

        mcr::render::VehicleMesh wheel_mesh;
        wheel_mesh.source_vertices = {{10, 10, 10}, {11, 10, 10}, {10, 11, 10}};
        wheel_mesh.display_minimum = {-0.5, -0.5, -0.5};
        wheel_mesh.display_maximum = {0.5, 0.5, 0.5};
        wheel_mesh.triangle_count = 1;
        mcr::render::VehicleFace hidden_face;
        hidden_face.vertex_indices = {0, 1, 2, 0};
        hidden_face.corner_count = 3;
        hidden_face.texture_selector = 0xffU;
        wheel_mesh.faces.push_back(hidden_face);
        mcr::render::NativeWheelAssembly native_wheels;
        for (std::size_t wheel_index = 0; wheel_index < 4U; ++wheel_index) {
            const auto wheel_id = static_cast<std::uint8_t>(wheel_index + 1U);
            const auto side_sign = (wheel_id & 1U) != 0U ? -1.0 : 1.0;
            const std::array<double, 3> center{
                side_sign * 0.30,
                wheel_index < 2U ? 0.18 : -0.18,
                0.20,
            };
            native_wheels.wheels[wheel_index].center = center;
            native_wheels.wheels[wheel_index].radius = 0.20 / 256.0;
            native_wheels.wheels[wheel_index].width = 0.08 / 256.0;
            const auto base_vertex = static_cast<std::size_t>(wheel_index * 16U);
            const auto base_face = static_cast<std::size_t>(wheel_index * 13U);
            for (std::size_t segment = 0; segment < 8U; ++segment) {
                const auto angle = static_cast<double>(segment) *
                                   (2.0 * std::numbers::pi_v<double> / 8.0);
                const auto y = 0.20 * std::cos(angle);
                const auto z = 0.20 * (std::sin(angle) + 1.0);
                native_wheels.vertices[base_vertex + segment * 2U] =
                    mcr::render::NativeWheelVertex{
                        {center[0] + side_sign * 0.04, center[1] + y, center[2] + z}, wheel_id};
                native_wheels.vertices[base_vertex + segment * 2U + 1U] =
                    mcr::render::NativeWheelVertex{
                        {center[0] - side_sign * 0.04, center[1] + y, center[2] + z}, wheel_id};
                const auto current = static_cast<std::uint32_t>(segment * 2U);
                const auto next = static_cast<std::uint32_t>(((segment + 1U) % 8U) * 2U);
                native_wheels.faces[base_face + segment] = {
                    {static_cast<std::uint32_t>(base_vertex) + current,
                     static_cast<std::uint32_t>(base_vertex) + current + 1U,
                     static_cast<std::uint32_t>(base_vertex) + next + 1U,
                     static_cast<std::uint32_t>(base_vertex) + next},
                    4U, wheel_id, 0xffU};
            }
            const auto cap_corner = [base_vertex](std::size_t angle_index) {
                return static_cast<std::uint32_t>(base_vertex + angle_index * 2U);
            };
            const std::array<std::array<std::size_t, 3>, 4> cap_triangles{{
                {{0U, 1U, 2U}}, {{2U, 3U, 4U}},
                {{4U, 5U, 6U}}, {{6U, 7U, 0U}},
            }};
            for (std::size_t i = 0; i < cap_triangles.size(); ++i) {
                const auto& triangle = cap_triangles[i];
                native_wheels.faces[base_face + 8U + i] = {
                    {cap_corner(triangle[0]), cap_corner(triangle[1]),
                     cap_corner(triangle[2]), cap_corner(triangle[2])},
                    3U, wheel_id, 0xffU};
            }
            native_wheels.faces[base_face + 12U] = {
                {cap_corner(0U), cap_corner(2U), cap_corner(4U), cap_corner(6U)},
                4U, wheel_id, 0U};
        }
        wheel_mesh.native_wheels = native_wheels;
        renderer.replace_scene(wheel_mesh, {});
        mcr::render::OrbitCamera wheel_camera;
        wheel_camera.fit(wheel_mesh.display_minimum, wheel_mesh.display_maximum);
        wheel_camera.orbit(static_cast<float>((1.57079632679 + 0.72) / 0.006), 0.0F);
        mcr::render::NativeFrameOptions wheel_frame;
        wheel_frame.width = 320;
        wheel_frame.height = 240;
        wheel_frame.show_texture_atlas = false;
        wheel_frame.backface_culling = true;
        renderer.draw(wheel_camera, wheel_frame);
        const auto wheel_coverage = renderer.read_geometry_coverage_pixels(
            wheel_frame.width, wheel_frame.height);
        if (wheel_coverage < 100U) {
            std::cerr << "generated wheel faces were not visible with back-face culling: depth="
                      << wheel_coverage << '\n';
            return 1;
        }

        constexpr float native_angle_step = 0.024543691F;
        auto posed_wheel_mesh = wheel_mesh;
        posed_wheel_mesh.native_wheels = mcr::render::pose_native_wheel_assembly(
            *wheel_mesh.native_wheels, native_angle_step, native_angle_step);
        renderer.replace_scene(posed_wheel_mesh, {});
        wheel_frame.backface_culling = false;
        renderer.draw(wheel_camera, wheel_frame);
        const auto posed_gpu_coverage = renderer.read_geometry_coverage_pixels(
            wheel_frame.width, wheel_frame.height);
        if (posed_gpu_coverage < 100U) {
            std::cerr << "posed generated wheels were not visible in the GPU renderer: depth="
                      << posed_gpu_coverage << '\n';
            return 1;
        }
        wheel_frame.native_scanline_preview = true;
        renderer.draw(wheel_camera, wheel_frame);
        const auto posed_scanline_coverage = renderer.read_geometry_coverage_pixels(
            wheel_frame.width, wheel_frame.height);
        if (posed_scanline_coverage < 100U) {
            std::cerr << "posed generated wheels were not visible in the scanline renderer: depth="
                      << posed_scanline_coverage << '\n';
            return 1;
        }
        std::cout << renderer.graphics_description() << " depth_pixels=" << covered
                  << " native_wheel_depth_pixels=" << wheel_coverage
                  << " posed_wheel_depth_pixels=" << posed_gpu_coverage
                  << " posed_scanline_pixels=" << posed_scanline_coverage
                  << " integer_scanline_pixels=" << scanline_coverage
                  << " drawable=" << width << 'x' << height << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "native renderer smoke failed: " << error.what() << '\n';
        return 1;
    }
}

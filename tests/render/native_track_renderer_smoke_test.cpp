#include "mcr/render/native_track_renderer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>

int main() {
    try {
        mcr::render::NativeTrackRenderer renderer(
            {"MCR native track texture smoke", 320, 240, true});
        mcr::render::TrackWorldMesh mesh;
        mesh.terrain_vertices.resize(4U);
        mesh.terrain_vertices[0U].position = {0.0F, 0.0F, 0.0F};
        mesh.terrain_vertices[1U].position = {1.0F, 0.0F, 0.0F};
        mesh.terrain_vertices[2U].position = {0.0F, 1.0F, 0.0F};
        mesh.terrain_vertices[3U].position = {1.0F, 1.0F, 0.0F};
        mesh.terrain_indices = {0U, 1U, 3U, 0U, 3U, 2U};
        for (auto& vertex : mesh.terrain_vertices) {
            vertex.color = {0.15F, 0.15F, 0.15F};
            vertex.normal = {0.0F, 0.0F, 1.0F};
            vertex.course_tile_texture_coverage = 1.0F;
        }
        mesh.terrain_vertices[0U].course_tile_uv = {0.0F, 0.0F};
        mesh.terrain_vertices[1U].course_tile_uv = {1.0F, 0.0F};
        mesh.terrain_vertices[2U].course_tile_uv = {0.0F, 1.0F};
        mesh.terrain_vertices[3U].course_tile_uv = {1.0F, 1.0F};
        mesh.course_map_vertices = mesh.terrain_vertices;
        mesh.course_map_indices = mesh.terrain_indices;
        for (const auto index : {0U, 1U, 3U, 0U, 3U, 2U}) {
            mesh.triangle_vertices.push_back(mesh.terrain_vertices[index]);
        }

        constexpr std::array<std::uint16_t, 4U> tile_texture{
            0xf800U, 0x07e0U, 0x001fU, 0xffffU};
        if (!renderer.replace_scene(mesh, 2U, 2U, tile_texture)) {
            std::cerr << "native track renderer did not upload the RGB565 tile texture\n";
            return 1;
        }

        mcr::render::FreeCamera camera;
        camera.set_pose({0.5, 0.5, 2.0}, 0.0, -90.0);
        mcr::render::NativeTrackFrameOptions frame;
        frame.width = 320;
        frame.height = 240;
        frame.show_heightfield = false;
        frame.show_course_map_surface = true;
        frame.show_triangle_mesh = false;
        frame.show_world_axes = false;
        renderer.draw(camera, frame);

        int width{};
        int height{};
        const auto pixels = renderer.read_rgba(width, height);
        std::size_t red_pixels{};
        std::size_t green_pixels{};
        std::size_t blue_pixels{};
        std::size_t white_pixels{};
        for (std::size_t i = 0U; i + 3U < pixels.size(); i += 4U) {
            const auto red = pixels[i];
            const auto green = pixels[i + 1U];
            const auto blue = pixels[i + 2U];
            if (red > 140U && green < 45U && blue < 45U) ++red_pixels;
            if (green > 110U && red < 45U && blue < 45U) ++green_pixels;
            if (blue > 110U && red < 45U && green < 45U) ++blue_pixels;
            if (red > 120U && green > 120U && blue > 120U) ++white_pixels;
        }
        if (width != frame.width || height != frame.height ||
            red_pixels < 100U || green_pixels < 100U || blue_pixels < 100U ||
            white_pixels < 100U) {
            std::cerr << "native track texture produced incomplete color coverage: "
                      << red_pixels << '/' << green_pixels << '/' << blue_pixels
                      << '/' << white_pixels << " drawable=" << width << 'x'
                      << height << '\n';
            return 1;
        }

        for (auto& vertex : mesh.triangle_vertices) {
            vertex.course_tile_texture_coverage = 1.0F;
        }
        mesh.triangle_vertices[0U].course_tile_uv = {0.0F, 0.0F};
        mesh.triangle_vertices[1U].course_tile_uv = {1.0F, 0.0F};
        mesh.triangle_vertices[2U].course_tile_uv = {1.0F, 1.0F};
        mesh.triangle_vertices[3U].course_tile_uv = {0.0F, 0.0F};
        mesh.triangle_vertices[4U].course_tile_uv = {1.0F, 1.0F};
        mesh.triangle_vertices[5U].course_tile_uv = {0.0F, 1.0F};
        if (!renderer.replace_scene(mesh, 2U, 2U, tile_texture)) {
            std::cerr << "native track renderer did not retain the face texture\n";
            return 1;
        }
        frame.show_course_map_surface = false;
        frame.show_heightfield = false;
        frame.show_triangle_mesh = true;
        frame.show_course_face_texture = true;
        renderer.draw(camera, frame);
        const auto face_pixels = renderer.read_rgba(width, height);
        std::size_t face_red{};
        std::size_t face_green{};
        std::size_t face_blue{};
        std::size_t face_white{};
        for (std::size_t i = 0U; i + 3U < face_pixels.size(); i += 4U) {
            const auto red = face_pixels[i];
            const auto green = face_pixels[i + 1U];
            const auto blue = face_pixels[i + 2U];
            if (red > 140U && green < 45U && blue < 45U) ++face_red;
            if (green > 110U && red < 45U && blue < 45U) ++face_green;
            if (blue > 110U && red < 45U && green < 45U) ++face_blue;
            if (red > 120U && green > 120U && blue > 120U) ++face_white;
        }
        if (width != frame.width || height != frame.height ||
            face_red < 100U || face_green < 100U || face_blue < 100U ||
            face_white < 100U) {
            std::cerr << "textured DAT-face draw produced incomplete RGB565 coverage: "
                      << face_red << '/' << face_green << '/' << face_blue
                      << '/' << face_white << '\n';
            return 1;
        }
        constexpr std::array<std::uint16_t, 1U> midtone{0x528aU};
        renderer.replace_course_raster_rgb565(1U, 1U, midtone);
        frame.show_course_raster = true;
        renderer.draw(camera, frame);
        const auto raster_pixels = renderer.read_rgba(width, height);
        const auto center = (static_cast<std::size_t>(height / 2) *
                             static_cast<std::size_t>(width) +
                             static_cast<std::size_t>(width / 2)) * 4U;
        if (raster_pixels[center] != 82U || raster_pixels[center + 1U] != 81U ||
            raster_pixels[center + 2U] != 82U) {
            std::cerr << "RGB565 raster midtone was altered during presentation\n";
            return 1;
        }
        std::cout << renderer.graphics_description()
                  << " rgb565_texture_quadrants=" << red_pixels << '/'
                  << green_pixels << '/' << blue_pixels << '/' << white_pixels
                  << " face_texture_quadrants=" << face_red << '/'
                  << face_green << '/' << face_blue << '/' << face_white
                  << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "native track renderer texture smoke failed: "
                  << error.what() << '\n';
        return 1;
    }
}
